#include "rdm/engine/download_engine.hpp"

#include "rdm/core/logger.hpp"
#include "rdm/core/speed_meter.hpp"
#include "rdm/downloads/destination_resolver.hpp"
#include "rdm/downloads/file_categorizer.hpp"
#include "rdm/downloads/meta_storage.hpp"
#include "rdm/networking/curl_easy.hpp"
#include "rdm/networking/curl_global.hpp"
#include "rdm/networking/http_client.hpp"
#include "rdm/networking/http_prober.hpp"
#include "rdm/platform/file_ops.hpp"
#include "rdm/security/sha256.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace rdm::engine {

namespace {

std::int64_t UnixNowSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

bool IsRetryableError(const rdm::core::Error& err) noexcept {
    return err.code == rdm::core::ErrorCode::NetworkError ||
           err.code == rdm::core::ErrorCode::Timeout;
}

void UpdateStatus(rdm::downloads::DownloadItem& item,
                  rdm::downloads::DownloadStatus status,
                  const EngineCallbacks& callbacks) {
    item.status = status;
    item.updated_at = UnixNowSeconds();
    if (callbacks.on_status_changed) {
        callbacks.on_status_changed(item);
    }
}

struct MultiSegmentCtx {
    rdm::downloads::DownloadItem* item{nullptr};
    std::size_t segment_index{0};
    rdm::platform::PositionalFile* file{nullptr};
    TransferControl* control{nullptr};
    rdm::networking::TokenBucketLimiter* global_limiter{nullptr};
    rdm::core::SpeedMeter* speed_meter{nullptr};
    bool range_requested{false};
    bool intentional_stop{false};
    bool fallback_single_stream{false};
    bool io_error{false};
    std::string io_error_msg;
    std::string range_header_str;
    std::unique_ptr<rdm::networking::CurlEasyHandle> easy;
};

std::size_t MultiWriteCallback(char* ptr,
                               std::size_t size,
                               std::size_t nmemb,
                               void* userdata) {
    const std::size_t incoming = size * nmemb;
    auto* ctx = static_cast<MultiSegmentCtx*>(userdata);

    if (ctx->control->ShouldStop()) {
        return 0;
    }

    long http_code = 0;
    curl_easy_getinfo(ctx->easy->Raw(), CURLINFO_RESPONSE_CODE, &http_code);
    if (ctx->range_requested && http_code == 200) {
        ctx->fallback_single_stream = true;
        return 0;
    }
    if (http_code >= 400) {
        return 0;
    }

    auto& seg = ctx->item->segments[ctx->segment_index];
    if (seg.current_offset > seg.end_offset) {
        seg.state = rdm::downloads::SegmentState::Completed;
        ctx->intentional_stop = true;
        return 0;
    }

    const std::uint64_t remaining = seg.end_offset - seg.current_offset + 1;
    const std::size_t to_write =
        static_cast<std::size_t>(std::min<std::uint64_t>(incoming, remaining));

    if (to_write > 0) {
        std::atomic<bool> stop_flag{ctx->control->ShouldStop()};
        ctx->control->PerDownloadLimiter().Throttle(to_write, &stop_flag);
        if (ctx->global_limiter != nullptr) {
            ctx->global_limiter->Throttle(to_write, &stop_flag);
        }
        if (ctx->control->ShouldStop()) {
            return 0;
        }

        const auto* byte_ptr = reinterpret_cast<const std::byte*>(ptr);
        auto write_res = ctx->file->WriteAt(
            seg.current_offset,
            std::span<const std::byte>(byte_ptr, to_write));
        if (!write_res) {
            ctx->io_error = true;
            ctx->io_error_msg = write_res.GetError().message;
            return 0;
        }

        seg.current_offset += to_write;
        ctx->speed_meter->RecordBytes(to_write);
    }

    if (seg.current_offset > seg.end_offset) {
        seg.state = rdm::downloads::SegmentState::Completed;
        if (to_write < incoming) {
            // Segment end was reached (possibly shortened by dynamic splitting)
            ctx->intentional_stop = true;
            return 0;
        }
    }

    return incoming;
}

class CurlMultiGuard {
public:
    CurlMultiGuard() : handle_(curl_multi_init()) {}
    ~CurlMultiGuard() {
        if (handle_ != nullptr) {
            curl_multi_cleanup(handle_);
            handle_ = nullptr;
        }
    }
    CurlMultiGuard(const CurlMultiGuard&) = delete;
    CurlMultiGuard& operator=(const CurlMultiGuard&) = delete;

    [[nodiscard]] CURLM* Raw() const noexcept { return handle_; }

private:
    CURLM* handle_{nullptr};
};

rdm::core::Result<void> RunSegmentedTransfer(
    rdm::downloads::DownloadItem& item,
    rdm::platform::PositionalFile& part_file,
    TransferControl& control,
    const EngineTransferOptions& options,
    const EngineCallbacks& callbacks,
    rdm::core::SpeedMeter& speed_meter,
    bool& out_need_single_stream_fallback) {
    out_need_single_stream_fallback = false;
    (void)rdm::networking::CurlGlobalGuard::Instance();

    CurlMultiGuard multi;
    if (multi.Raw() == nullptr) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "Failed to initialize curl_multi handle."};
    }

    const int max_conn = std::clamp(item.max_connections, 1, 16);
    std::vector<std::unique_ptr<MultiSegmentCtx>> active_contexts;
    std::vector<std::unique_ptr<MultiSegmentCtx>> retired_contexts;

    auto launch_segment = [&](std::size_t seg_idx) -> rdm::core::Result<void> {
        auto& seg = item.segments[seg_idx];
        if (seg.IsFinished()) {
            seg.state = rdm::downloads::SegmentState::Completed;
            return rdm::core::Result<void>::Ok();
        }

        auto ctx = std::make_unique<MultiSegmentCtx>();
        ctx->item = &item;
        ctx->segment_index = seg_idx;
        ctx->file = &part_file;
        ctx->control = &control;
        ctx->global_limiter = options.global_rate_limiter;
        ctx->speed_meter = &speed_meter;
        ctx->range_requested = true;
        ctx->easy = std::make_unique<rdm::networking::CurlEasyHandle>();

        const std::string& target_url =
            item.effective_url.empty() ? item.url : item.effective_url;
        auto cfg_res = ctx->easy->ApplyConfig(options.network, target_url);
        if (!cfg_res) {
            return cfg_res.GetError();
        }

        ctx->range_header_str =
            std::to_string(seg.current_offset) + "-" + std::to_string(seg.end_offset);

        CURL* raw = ctx->easy->Raw();
        curl_easy_setopt(raw, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(raw, CURLOPT_RANGE, ctx->range_header_str.c_str());
        curl_easy_setopt(raw, CURLOPT_WRITEFUNCTION, &MultiWriteCallback);
        curl_easy_setopt(raw, CURLOPT_WRITEDATA, ctx.get());
        curl_easy_setopt(raw, CURLOPT_PRIVATE, ctx.get());

        const CURLMcode mc = curl_multi_add_handle(multi.Raw(), raw);
        if (mc != CURLM_OK) {
            return rdm::core::Error{
                rdm::core::ErrorCode::NetworkError,
                std::string("curl_multi_add_handle failed: ") + curl_multi_strerror(mc)};
        }

        seg.state = rdm::downloads::SegmentState::Downloading;
        active_contexts.push_back(std::move(ctx));
        return rdm::core::Result<void>::Ok();
    };

    auto launch_pending_up_to_limit = [&]() -> rdm::core::Result<void> {
        for (std::size_t i = 0;
             i < item.segments.size() &&
             static_cast<int>(active_contexts.size()) < max_conn;
             ++i) {
            if (item.segments[i].state == rdm::downloads::SegmentState::Pending ||
                item.segments[i].state == rdm::downloads::SegmentState::Failed) {
                auto res = launch_segment(i);
                if (!res) {
                    return res.GetError();
                }
            }
        }
        if (options.allow_dynamic_splitting) {
            while (static_cast<int>(active_contexts.size()) < max_conn) {
                const auto split_idx = SegmentPlanner::TrySplitLargestSegment(
                    item.segments, options.min_split_remaining);
                if (!split_idx.has_value()) {
                    break;
                }
                auto res = launch_segment(*split_idx);
                if (!res) {
                    return res.GetError();
                }
            }
        }
        return rdm::core::Result<void>::Ok();
    };

    auto init_res = launch_pending_up_to_limit();
    if (!init_res) {
        for (auto& ctx : active_contexts) {
            curl_multi_remove_handle(multi.Raw(), ctx->easy->Raw());
        }
        return init_res.GetError();
    }

    auto last_report = std::chrono::steady_clock::now();
    auto last_checkpoint = std::chrono::steady_clock::now();
    std::optional<rdm::core::Error> fatal_error;

    int still_running = 0;
    while (!active_contexts.empty() && !control.ShouldStop() && !fatal_error.has_value()) {
        const CURLMcode pmc = curl_multi_perform(multi.Raw(), &still_running);
        if (pmc != CURLM_OK) {
            fatal_error = rdm::core::Error{
                rdm::core::ErrorCode::NetworkError,
                std::string("curl_multi_perform failed: ") + curl_multi_strerror(pmc)};
            break;
        }

        int msgs_left = 0;
        while (CURLMsg* msg = curl_multi_info_read(multi.Raw(), &msgs_left)) {
            if (msg->msg != CURLMSG_DONE) {
                continue;
            }
            MultiSegmentCtx* done_ctx = nullptr;
            curl_easy_getinfo(msg->easy_handle, CURLINFO_PRIVATE, &done_ctx);
            const CURLcode easy_rc = msg->data.result;

            long http_code = 0;
            curl_easy_getinfo(msg->easy_handle, CURLINFO_RESPONSE_CODE, &http_code);

            curl_multi_remove_handle(multi.Raw(), msg->easy_handle);

            // Move context out of active_contexts
            std::unique_ptr<MultiSegmentCtx> owned_ctx;
            for (auto it = active_contexts.begin(); it != active_contexts.end(); ++it) {
                if (it->get() == done_ctx) {
                    owned_ctx = std::move(*it);
                    active_contexts.erase(it);
                    break;
                }
            }
            if (!owned_ctx) {
                continue;
            }

            auto& seg = item.segments[owned_ctx->segment_index];
            if (owned_ctx->fallback_single_stream) {
                out_need_single_stream_fallback = true;
                retired_contexts.push_back(std::move(owned_ctx));
                break;
            }
            if (owned_ctx->io_error) {
                fatal_error = rdm::core::Error{
                    rdm::core::ErrorCode::IoError, owned_ctx->io_error_msg};
                retired_contexts.push_back(std::move(owned_ctx));
                break;
            }
            if (control.ShouldStop()) {
                if (!seg.IsFinished()) {
                    seg.state = rdm::downloads::SegmentState::Pending;
                }
                retired_contexts.push_back(std::move(owned_ctx));
                break;
            }

            if (owned_ctx->intentional_stop ||
                (easy_rc == CURLE_OK && http_code < 400)) {
                if (seg.current_offset > seg.end_offset) {
                    seg.state = rdm::downloads::SegmentState::Completed;
                } else {
                    // Server closed slightly early; keep remaining as pending
                    seg.state = rdm::downloads::SegmentState::Pending;
                }
            } else {
                seg.state = rdm::downloads::SegmentState::Failed;
                fatal_error = rdm::networking::MapCurlCodeToError(easy_rc, http_code);
            }

            retired_contexts.push_back(std::move(owned_ctx));
        }

        if (out_need_single_stream_fallback || fatal_error.has_value() || control.ShouldStop()) {
            break;
        }

        auto refill_res = launch_pending_up_to_limit();
        if (!refill_res) {
            fatal_error = refill_res.GetError();
            break;
        }

        const auto now = std::chrono::steady_clock::now();
        item.downloaded_bytes = SegmentPlanner::ComputeTotalDownloaded(item.segments);
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_report).count() >= 150) {
            const double bps = speed_meter.BytesPerSecond();
            const std::uint64_t remaining =
                (item.total_bytes > 0 &&
                 static_cast<std::uint64_t>(item.total_bytes) > item.downloaded_bytes)
                    ? (static_cast<std::uint64_t>(item.total_bytes) - item.downloaded_bytes)
                    : 0;
            const std::int64_t eta = speed_meter.EstimateRemainingSeconds(remaining);
            if (callbacks.on_progress) {
                callbacks.on_progress(item, bps, eta);
            }
            last_report = now;
        }

        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_checkpoint).count() >= 500) {
            item.updated_at = UnixNowSeconds();
            (void)rdm::downloads::MetaStorage::SaveMeta(item.part_path, item);
            if (callbacks.on_checkpoint) {
                callbacks.on_checkpoint(item);
            }
            last_checkpoint = now;
        }

        if (still_running > 0) {
            int numfds = 0;
            curl_multi_poll(multi.Raw(), nullptr, 0, 50, &numfds);
        }
    }

    // Remove any remaining handles cleanly
    for (auto& ctx : active_contexts) {
        curl_multi_remove_handle(multi.Raw(), ctx->easy->Raw());
        auto& seg = item.segments[ctx->segment_index];
        if (!seg.IsFinished() && seg.state == rdm::downloads::SegmentState::Downloading) {
            seg.state = rdm::downloads::SegmentState::Pending;
        }
    }
    item.downloaded_bytes = SegmentPlanner::ComputeTotalDownloaded(item.segments);

    if (out_need_single_stream_fallback) {
        return rdm::core::Result<void>::Ok();
    }
    if (control.IsCancelled()) {
        return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Download cancelled by user."};
    }
    if (control.IsPaused()) {
        return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Download paused by user."};
    }
    if (fatal_error.has_value()) {
        return *fatal_error;
    }

    if (!SegmentPlanner::AllSegmentsCompleted(item.segments)) {
        return rdm::core::Error{
            rdm::core::ErrorCode::NetworkError,
            "Transfer ended before all segments completed."};
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> RunSingleStreamTransfer(
    rdm::downloads::DownloadItem& item,
    rdm::platform::PositionalFile& part_file,
    TransferControl& control,
    const EngineTransferOptions& options,
    const EngineCallbacks& callbacks,
    rdm::core::SpeedMeter& speed_meter) {
    std::uint64_t offset = 0;
    std::optional<std::pair<std::uint64_t, std::uint64_t>> range;
    if (item.supports_ranges && item.total_bytes > 0 && !item.segments.empty()) {
        offset = item.segments.front().current_offset;
        if (offset < static_cast<std::uint64_t>(item.total_bytes)) {
            range = std::make_pair(offset, static_cast<std::uint64_t>(item.total_bytes) - 1);
        } else {
            return rdm::core::Result<void>::Ok();
        }
    } else {
        item.segments.clear();
        rdm::downloads::DownloadSegment single;
        single.index = 0;
        single.start_offset = 0;
        single.current_offset = 0;
        single.end_offset =
            (item.total_bytes > 0) ? static_cast<std::uint64_t>(item.total_bytes) - 1 : 0;
        single.state = rdm::downloads::SegmentState::Downloading;
        item.segments.push_back(single);
        (void)part_file.Preallocate(0);
    }

    std::atomic<bool> cancel_bridge{control.ShouldStop()};
    std::optional<rdm::core::Error> io_error;
    auto last_report = std::chrono::steady_clock::now();

    rdm::networking::TransferCallbacks cb;
    cb.cancel_flag = &cancel_bridge;
    cb.rate_limiter = &control.PerDownloadLimiter();
    cb.global_rate_limiter = options.global_rate_limiter;
    cb.on_data = [&](std::span<const std::byte> chunk) {
        if (control.ShouldStop()) {
            cancel_bridge.store(true, std::memory_order_relaxed);
            return false;
        }
        auto wres = part_file.WriteAt(offset, chunk);
        if (!wres) {
            io_error = wres.GetError();
            return false;
        }
        offset += chunk.size();
        item.downloaded_bytes = offset;
        if (!item.segments.empty()) {
            item.segments.front().current_offset = offset;
        }
        speed_meter.RecordBytes(chunk.size());
        return true;
    };
    cb.on_progress = [&](std::uint64_t /*dl*/, std::optional<std::uint64_t> total) {
        if (control.ShouldStop()) {
            cancel_bridge.store(true, std::memory_order_relaxed);
            return;
        }
        if (total.has_value() && item.total_bytes <= 0) {
            item.total_bytes = static_cast<std::int64_t>(*total);
        }
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - last_report).count() >= 150) {
            const double bps = speed_meter.BytesPerSecond();
            const std::uint64_t rem =
                (item.total_bytes > 0 &&
                 static_cast<std::uint64_t>(item.total_bytes) > offset)
                    ? (static_cast<std::uint64_t>(item.total_bytes) - offset)
                    : 0;
            if (callbacks.on_progress) {
                callbacks.on_progress(item, bps, speed_meter.EstimateRemainingSeconds(rem));
            }
            last_report = now;
        }
    };

    const std::string& target_url =
        item.effective_url.empty() ? item.url : item.effective_url;
    const std::string if_range =
        !item.etag.empty() ? item.etag : item.last_modified;
    auto stream_res = rdm::networking::HttpClient::DownloadStream(
        target_url, options.network, cb, range, if_range);

    if (io_error.has_value()) {
        return *io_error;
    }
    if (control.ShouldStop()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::Cancelled,
            control.IsCancelled() ? "Download cancelled." : "Download paused."};
    }
    if (!stream_res) {
        return stream_res.GetError();
    }

    if (!item.segments.empty()) {
        item.segments.front().state = rdm::downloads::SegmentState::Completed;
        if (item.total_bytes < 0) {
            item.total_bytes = static_cast<std::int64_t>(offset);
            item.segments.front().end_offset = (offset > 0) ? (offset - 1) : 0;
        }
    }
    item.downloaded_bytes = offset;
    return rdm::core::Result<void>::Ok();
}

}  // namespace

rdm::core::Result<void> DownloadEngine::Execute(
    rdm::downloads::DownloadItem& item,
    TransferControl& control,
    const EngineTransferOptions& options,
    const EngineCallbacks& callbacks) {
    if (item.speed_limit_bps > 0) {
        control.PerDownloadLimiter().SetRateBytesPerSecond(item.speed_limit_bps);
    }

    const int max_attempts = std::max(0, options.settings.max_retries) + 1;

    for (int attempt = 0; attempt < max_attempts; ++attempt) {
        if (control.ShouldStop()) {
            UpdateStatus(item,
                         control.IsCancelled() ? rdm::downloads::DownloadStatus::Cancelled
                                               : rdm::downloads::DownloadStatus::Paused,
                         callbacks);
            return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Stopped before start."};
        }

        UpdateStatus(item, rdm::downloads::DownloadStatus::Probing, callbacks);

        auto probe_res = rdm::networking::HttpProber::Probe(item.url, options.network);
        if (!probe_res) {
            if (IsRetryableError(probe_res.GetError()) && attempt + 1 < max_attempts) {
                ++item.retry_count;
                const int delay_ms = options.settings.retry_delay_seconds * 1000;
                for (int slept = 0; slept < delay_ms && !control.ShouldStop(); slept += 100) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                }
                continue;
            }
            item.error_code = probe_res.GetError().code;
            item.error_message = probe_res.GetError().message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return probe_res.GetError();
        }

        const auto& probe = probe_res.Value();
        const std::int64_t probed_size =
            probe.content_length.has_value()
                ? static_cast<std::int64_t>(*probe.content_length)
                : -1;

        // Detect if an existing partial transfer is invalidated by server file change
        bool can_resume_existing = false;
        std::error_code ec;
        if (!item.part_path.empty() &&
            std::filesystem::exists(item.part_path, ec) &&
            !item.segments.empty() &&
            probe.supports_ranges &&
            probed_size > 0 &&
            probed_size == item.total_bytes) {
            const bool etag_ok =
                item.etag.empty() || probe.etag.empty() || item.etag == probe.etag;
            const bool mtime_ok =
                item.last_modified.empty() || probe.last_modified.empty() ||
                item.last_modified == probe.last_modified;
            can_resume_existing = etag_ok && mtime_ok;
        }

        item.effective_url = probe.final_url;
        item.mime_type = probe.content_type;
        item.etag = probe.etag;
        item.last_modified = probe.last_modified;
        item.supports_ranges = probe.supports_ranges;
        item.total_bytes = probed_size;

        if (item.filename.empty()) {
            item.filename = probe.suggested_filename;
        }
        item.category = rdm::downloads::CategorizeFile(item.filename, item.mime_type);

        if (item.destination_dir.empty() || item.part_path.empty()) {
            auto dest_res = rdm::downloads::DestinationResolver::ResolveDestination(
                options.settings,
                item.filename,
                item.category,
                item.destination_dir,
                options.settings.overwrite_policy);
            if (!dest_res) {
                item.error_code = dest_res.GetError().code;
                item.error_message = dest_res.GetError().message;
                UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
                return dest_res.GetError();
            }
            if (dest_res.Value().should_skip) {
                UpdateStatus(item, rdm::downloads::DownloadStatus::Completed, callbacks);
                return rdm::core::Result<void>::Ok();
            }
            item.destination_dir = dest_res.Value().target_directory;
            item.filename = dest_res.Value().filename;
            item.part_path = dest_res.Value().part_path;
        }

        if (!can_resume_existing) {
            item.segments.clear();
            item.downloaded_bytes = 0;
        }

        // Check available disk space when size is known
        if (item.total_bytes > 0) {
            auto space_res = rdm::platform::GetAvailableDiskSpace(item.destination_dir);
            if (space_res && space_res.Value() < static_cast<std::uint64_t>(item.total_bytes)) {
                rdm::core::Error space_err{
                    rdm::core::ErrorCode::IoError,
                    "Insufficient disk space in destination directory."};
                item.error_code = space_err.code;
                item.error_message = space_err.message;
                UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
                return space_err;
            }
        }

        rdm::platform::PositionalFile part_file;
        auto open_res = part_file.OpenReadWrite(item.part_path);
        if (!open_res) {
            item.error_code = open_res.GetError().code;
            item.error_message = open_res.GetError().message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return open_res.GetError();
        }

        if (!can_resume_existing && item.total_bytes >= 0) {
            auto prealloc_res =
                part_file.Preallocate(static_cast<std::uint64_t>(item.total_bytes));
            if (!prealloc_res) {
                item.error_code = prealloc_res.GetError().code;
                item.error_message = prealloc_res.GetError().message;
                UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
                return prealloc_res.GetError();
            }
        }

        UpdateStatus(item, rdm::downloads::DownloadStatus::Downloading, callbacks);
        rdm::core::SpeedMeter speed_meter;

        if (item.total_bytes == 0) {
            item.downloaded_bytes = 0;
        } else {
            const bool use_segmented =
                item.supports_ranges &&
                item.total_bytes > 0 &&
                static_cast<std::uint64_t>(item.total_bytes) >= options.min_segment_size * 2 &&
                item.max_connections > 1;

            rdm::core::Result<void> transfer_res = rdm::core::Result<void>::Ok();
            if (use_segmented) {
                if (item.segments.empty()) {
                    item.segments = SegmentPlanner::PlanInitialSegments(
                        static_cast<std::uint64_t>(item.total_bytes),
                        item.max_connections,
                        options.min_segment_size);
                }
                (void)rdm::downloads::MetaStorage::SaveMeta(item.part_path, item);

                bool fallback_single = false;
                transfer_res = RunSegmentedTransfer(
                    item, part_file, control, options, callbacks, speed_meter, fallback_single);

                if (fallback_single && !control.ShouldStop()) {
                    rdm::core::Logger::Instance().Log(
                        rdm::core::LogLevel::Warn,
                        "engine",
                        "Server returned 200 for Range request; falling back to single stream.");
                    item.supports_ranges = false;
                    item.segments.clear();
                    item.downloaded_bytes = 0;
                    transfer_res = RunSingleStreamTransfer(
                        item, part_file, control, options, callbacks, speed_meter);
                }
            } else {
                transfer_res = RunSingleStreamTransfer(
                    item, part_file, control, options, callbacks, speed_meter);
            }

            if (!transfer_res) {
                (void)part_file.Flush();
                part_file.Close();

                if (control.IsCancelled()) {
                    std::filesystem::remove(item.part_path, ec);
                    (void)rdm::downloads::MetaStorage::RemoveMeta(item.part_path);
                    item.error_code = rdm::core::ErrorCode::Cancelled;
                    item.error_message = "Cancelled";
                    UpdateStatus(item, rdm::downloads::DownloadStatus::Cancelled, callbacks);
                    return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Cancelled"};
                }
                if (control.IsPaused()) {
                    (void)rdm::downloads::MetaStorage::SaveMeta(item.part_path, item);
                    if (callbacks.on_checkpoint) {
                        callbacks.on_checkpoint(item);
                    }
                    UpdateStatus(item, rdm::downloads::DownloadStatus::Paused, callbacks);
                    return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Paused"};
                }
                if (IsRetryableError(transfer_res.GetError()) && attempt + 1 < max_attempts) {
                    (void)rdm::downloads::MetaStorage::SaveMeta(item.part_path, item);
                    ++item.retry_count;
                    const int delay_ms = options.settings.retry_delay_seconds * 1000;
                    for (int slept = 0; slept < delay_ms && !control.ShouldStop(); slept += 100) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                    continue;
                }

                (void)rdm::downloads::MetaStorage::SaveMeta(item.part_path, item);
                item.error_code = transfer_res.GetError().code;
                item.error_message = transfer_res.GetError().message;
                UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
                return transfer_res.GetError();
            }
        }

        // Flush and verify integrity
        auto flush_res = part_file.Flush();
        part_file.Close();
        if (!flush_res) {
            item.error_code = flush_res.GetError().code;
            item.error_message = flush_res.GetError().message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return flush_res.GetError();
        }

        UpdateStatus(item, rdm::downloads::DownloadStatus::Verifying, callbacks);

        auto hash_res = rdm::security::Sha256Hasher::HashFile(item.part_path);
        if (!hash_res) {
            item.error_code = hash_res.GetError().code;
            item.error_message = hash_res.GetError().message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return hash_res.GetError();
        }
        item.actual_sha256 = hash_res.Value();

        if (!item.expected_sha256.empty() &&
            ToLowerAscii(item.expected_sha256) != ToLowerAscii(item.actual_sha256)) {
            rdm::core::Error mismatch{
                rdm::core::ErrorCode::ChecksumMismatch,
                "SHA-256 verification failed. Expected " + item.expected_sha256 +
                    " but got " + item.actual_sha256};
            item.error_code = mismatch.code;
            item.error_message = mismatch.message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return mismatch;
        }

        const std::filesystem::path final_path = item.FinalFilePath();
        auto replace_res = rdm::platform::AtomicReplaceFile(item.part_path, final_path);
        if (!replace_res) {
            item.error_code = replace_res.GetError().code;
            item.error_message = replace_res.GetError().message;
            UpdateStatus(item, rdm::downloads::DownloadStatus::Failed, callbacks);
            return replace_res.GetError();
        }
        (void)rdm::downloads::MetaStorage::RemoveMeta(item.part_path);

        item.error_code = rdm::core::ErrorCode::Ok;
        item.error_message.clear();
        item.completed_at = UnixNowSeconds();
        if (callbacks.on_progress) {
            callbacks.on_progress(item, speed_meter.BytesPerSecond(), 0);
        }
        UpdateStatus(item, rdm::downloads::DownloadStatus::Completed, callbacks);
        return rdm::core::Result<void>::Ok();
    }

    return rdm::core::Error{
        rdm::core::ErrorCode::NetworkError,
        "Exhausted retry attempts."};
}

}  // namespace rdm::engine
