#include "rdm/media/media_inspector.hpp"

#include "rdm/media/dash_parser.hpp"
#include "rdm/media/hls_parser.hpp"
#include "rdm/networking/http_client.hpp"
#include "rdm/networking/http_prober.hpp"
#include "rdm/platform/file_ops.hpp"

#include <cctype>
#include <string>

namespace rdm::media {

namespace {

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

bool EndsWithIgnoreCase(std::string_view text, std::string_view suffix) {
    const std::string lt = ToLowerAscii(text);
    const std::string ls = ToLowerAscii(suffix);
    return lt.size() >= ls.size() && lt.compare(lt.size() - ls.size(), ls.size(), ls) == 0;
}

}  // namespace

rdm::core::Result<MediaInspectResult> MediaInspector::InspectUrl(
    std::string_view url,
    const rdm::networking::NetworkConfig& config) {
    auto probe_res = rdm::networking::HttpProber::Probe(url, config);
    if (!probe_res) {
        return probe_res.GetError();
    }

    const auto& probe = probe_res.Value();
    const std::string mime = ToLowerAscii(probe.content_type);
    const std::string lower_url = ToLowerAscii(probe.final_url);

    const bool is_hls =
        mime == "application/vnd.apple.mpegurl" ||
        mime == "application/x-mpegurl" ||
        EndsWithIgnoreCase(probe.suggested_filename, ".m3u8") ||
        lower_url.find(".m3u8") != std::string::npos;

    if (is_hls) {
        auto text_res = rdm::networking::HttpClient::GetText(probe.final_url, config);
        if (!text_res) {
            return text_res.GetError();
        }
        return HlsParser::ParsePlaylist(text_res.Value().final_url, text_res.Value().body);
    }

    const bool is_dash =
        mime == "application/dash+xml" ||
        EndsWithIgnoreCase(probe.suggested_filename, ".mpd") ||
        lower_url.find(".mpd") != std::string::npos;

    if (is_dash) {
        auto text_res = rdm::networking::HttpClient::GetText(probe.final_url, config);
        if (!text_res) {
            return text_res.GetError();
        }
        return DashParser::ParseManifest(text_res.Value().final_url, text_res.Value().body);
    }

    if (mime.starts_with("text/html")) {
        MediaInspectResult unsupported;
        unsupported.source_type = MediaSourceType::UnsupportedOrProtected;
        unsupported.source_url = probe.final_url;
        unsupported.title = probe.suggested_filename;
        unsupported.drm_protected = false;
        unsupported.status_explanation =
            "This URL serves an HTML web page rather than an authorized direct media stream "
            "or HLS/DASH manifest. RDM does not bypass platform access controls, paywalls, or DRM.";
        return unsupported;
    }

    MediaInspectResult direct;
    direct.source_type = MediaSourceType::DirectMedia;
    direct.source_url = probe.final_url;
    direct.title = probe.suggested_filename;
    direct.container_format = mime.empty() ? "media" : mime;
    direct.status_explanation = "Direct downloadable media stream.";

    MediaVariant var;
    var.id = "direct";
    var.label = probe.suggested_filename;
    var.url = probe.final_url;
    var.mime_type = mime;
    var.is_audio_only = mime.starts_with("audio/");
    direct.variants.push_back(std::move(var));

    return direct;
}

rdm::core::Result<std::uint64_t> MediaInspector::DownloadSegmentsToFile(
    const MediaVariant& variant,
    const std::filesystem::path& output_file,
    rdm::engine::TransferControl& control,
    const rdm::networking::NetworkConfig& config,
    const std::function<void(std::size_t done_segments,
                             std::size_t total_segments,
                             std::uint64_t bytes_written)>& on_progress) {
    if (variant.segment_urls.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "MediaVariant contains no segment URLs."};
    }

    const std::filesystem::path part_path = output_file.string() + ".rdm.part";
    rdm::platform::PositionalFile out_file;
    auto open_res = out_file.OpenReadWrite(part_path);
    if (!open_res) {
        return open_res.GetError();
    }

    std::uint64_t offset = 0;
    std::atomic<bool> cancel_bridge{false};

    for (std::size_t i = 0; i < variant.segment_urls.size(); ++i) {
        if (control.ShouldStop()) {
            out_file.Close();
            std::error_code ec;
            std::filesystem::remove(part_path, ec);
            return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Media download stopped."};
        }

        std::optional<rdm::core::Error> io_err;
        rdm::networking::TransferCallbacks cb;
        cb.cancel_flag = &cancel_bridge;
        cb.rate_limiter = &control.PerDownloadLimiter();
        cb.on_data = [&](std::span<const std::byte> chunk) {
            if (control.ShouldStop()) {
                cancel_bridge.store(true, std::memory_order_relaxed);
                return false;
            }
            auto wres = out_file.WriteAt(offset, chunk);
            if (!wres) {
                io_err = wres.GetError();
                return false;
            }
            offset += chunk.size();
            return true;
        };

        auto dl_res = rdm::networking::HttpClient::DownloadStream(
            variant.segment_urls[i], config, cb);
        if (io_err.has_value()) {
            out_file.Close();
            return *io_err;
        }
        if (!dl_res) {
            out_file.Close();
            return dl_res.GetError();
        }
        if (on_progress) {
            on_progress(i + 1, variant.segment_urls.size(), offset);
        }
    }

    auto flush_res = out_file.Flush();
    out_file.Close();
    if (!flush_res) {
        return flush_res.GetError();
    }

    auto rep_res = rdm::platform::AtomicReplaceFile(part_path, output_file);
    if (!rep_res) {
        return rep_res.GetError();
    }
    return offset;
}

}  // namespace rdm::media
