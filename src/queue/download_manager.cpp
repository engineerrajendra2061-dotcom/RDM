#include "rdm/queue/download_manager.hpp"

#include "rdm/core/logger.hpp"
#include "rdm/core/uuid.hpp"
#include "rdm/downloads/file_categorizer.hpp"
#include "rdm/downloads/meta_storage.hpp"
#include "rdm/security/filename_sanitizer.hpp"
#include "rdm/security/url_validator.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <limits>

namespace rdm::queue {

namespace {

std::int64_t UnixNow() noexcept {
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

bool IsActiveStatus(rdm::downloads::DownloadStatus status) noexcept {
    return status == rdm::downloads::DownloadStatus::Probing ||
           status == rdm::downloads::DownloadStatus::Downloading ||
           status == rdm::downloads::DownloadStatus::Verifying;
}

}  // namespace

DownloadManager::DownloadManager(rdm::database::DownloadRepository& repository,
                                 rdm::core::AppSettings settings,
                                 rdm::networking::NetworkConfig network_config)
    : repo_(repository),
      settings_(std::move(settings)),
      network_config_(std::move(network_config)),
      global_limiter_(settings_.global_speed_limit_bps) {
    network_config_.proxy = settings_.proxy;
    network_config_.connect_timeout_seconds = settings_.connect_timeout_seconds;
    network_config_.user_agent = settings_.user_agent;
}

DownloadManager::~DownloadManager() {
    Shutdown();
}

void DownloadManager::SetObserver(ManagerObserver observer) {
    std::lock_guard<std::mutex> lock(mutex_);
    observer_ = std::move(observer);
}

void DownloadManager::SetEngineTestOverrides(std::uint64_t min_segment_size,
                                             std::uint64_t min_split_remaining) {
    std::lock_guard<std::mutex> lock(mutex_);
    min_segment_size_ = min_segment_size;
    min_split_remaining_ = min_split_remaining;
}

rdm::core::Result<void> DownloadManager::Initialize() {
    auto list_res = repo_.ListAll();
    if (!list_res) {
        return list_res.GetError();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    items_.clear();
    for (auto& item : list_res.Value()) {
        if (IsActiveStatus(item.status)) {
            // Crash recovery: previously active transfers safely transition to Paused
            if (!item.part_path.empty() &&
                rdm::downloads::MetaStorage::HasMeta(item.part_path)) {
                auto meta = rdm::downloads::MetaStorage::LoadMeta(item.part_path);
                if (meta && !meta.Value().segments.empty()) {
                    item.segments = std::move(meta.Value().segments);
                    item.downloaded_bytes =
                        rdm::engine::SegmentPlanner::ComputeTotalDownloaded(item.segments);
                }
            }
            item.status = rdm::downloads::DownloadStatus::Paused;
            item.updated_at = UnixNow();
            (void)repo_.UpsertDownload(item);
        }
        items_.emplace(item.id, std::move(item));
    }

    DispatchQueueLocked();
    return rdm::core::Result<void>::Ok();
}

void DownloadManager::Shutdown() {
    if (shutting_down_.exchange(true)) {
        ReapFinishedThreads();
        return;
    }

    std::vector<std::shared_ptr<ActiveJob>> jobs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [id, job] : active_jobs_) {
            job->control.RequestPause();
            jobs.push_back(job);
        }
    }

    for (const auto& job : jobs) {
        if (job->worker.joinable()) {
            job->worker.join();
        }
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_jobs_.clear();
    }
    ReapFinishedThreads();
}

void DownloadManager::ReapFinishedThreads() {
    std::vector<std::thread> to_join;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        to_join.swap(retired_threads_);
    }
    for (auto& t : to_join) {
        if (t.joinable()) {
            t.join();
        }
    }
}

void DownloadManager::NotifyAdded(const DownloadViewRow& row) {
    ManagerObserver obs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        obs = observer_;
    }
    if (obs.on_added) {
        obs.on_added(row);
    }
}

void DownloadManager::NotifyUpdated(const DownloadViewRow& row) {
    ManagerObserver obs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        obs = observer_;
    }
    if (obs.on_updated) {
        obs.on_updated(row);
    }
}

rdm::core::Result<AddDownloadOutcome> DownloadManager::AddDownload(
    const AddDownloadRequest& request) {
    ReapFinishedThreads();

    auto parsed_url = rdm::security::ValidateAndParseUrl(request.url);
    if (!parsed_url) {
        return parsed_url.GetError();
    }

    if (!request.allow_duplicate) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [existing_id, existing] : items_) {
            if (existing.url == parsed_url.Value().normalized_url &&
                existing.status != rdm::downloads::DownloadStatus::Cancelled) {
                AddDownloadOutcome dup;
                dup.item = existing;
                dup.is_duplicate = true;
                return dup;
            }
        }
    }

    rdm::downloads::DownloadItem item;
    item.id = rdm::core::GenerateUuidV4();
    item.url = parsed_url.Value().normalized_url;
    if (!request.filename.empty()) {
        item.filename = rdm::security::SanitizeFilename(request.filename);
    } else if (!parsed_url.Value().suggested_filename.empty()) {
        item.filename = rdm::security::SanitizeFilename(parsed_url.Value().suggested_filename);
    }
    item.destination_dir = request.destination_dir;
    item.expected_sha256 = request.expected_sha256;
    item.category = rdm::downloads::CategorizeFile(item.filename);
    item.speed_limit_bps = request.speed_limit_bps;
    item.priority = request.priority;
    item.created_at = UnixNow();
    item.updated_at = item.created_at;
    item.status = request.start_immediately
                      ? rdm::downloads::DownloadStatus::Queued
                      : rdm::downloads::DownloadStatus::Paused;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        item.max_connections =
            (request.max_connections > 0)
                ? std::clamp(request.max_connections, 1, 16)
                : std::clamp(settings_.default_connections, 1, 16);

        auto db_res = repo_.UpsertDownload(item);
        if (!db_res) {
            return db_res.GetError();
        }
        items_.emplace(item.id, item);
        DispatchQueueLocked();
    }

    DownloadViewRow row{item, 0.0, -1};
    NotifyAdded(row);

    AddDownloadOutcome out;
    out.item = item;
    out.is_duplicate = false;
    return out;
}

rdm::core::Result<std::vector<AddDownloadOutcome>> DownloadManager::AddBatch(
    const std::vector<AddDownloadRequest>& requests) {
    std::vector<AddDownloadOutcome> outcomes;
    outcomes.reserve(requests.size());
    for (const auto& req : requests) {
        auto res = AddDownload(req);
        if (res) {
            outcomes.push_back(std::move(res.Value()));
        }
    }
    return outcomes;
}

void DownloadManager::DispatchQueueLocked() {
    if (shutting_down_.load()) {
        return;
    }

    const int max_active = std::clamp(settings_.max_simultaneous_downloads, 1, 20);
    while (static_cast<int>(active_jobs_.size()) < max_active) {
        std::string best_id;
        int best_priority = -1000000;
        std::int64_t best_created = std::numeric_limits<std::int64_t>::max();

        for (const auto& [id, item] : items_) {
            if (item.status != rdm::downloads::DownloadStatus::Queued) {
                continue;
            }
            if (active_jobs_.find(id) != active_jobs_.end()) {
                continue;
            }
            if (item.priority > best_priority ||
                (item.priority == best_priority && item.created_at < best_created)) {
                best_id = id;
                best_priority = item.priority;
                best_created = item.created_at;
            }
        }

        if (best_id.empty()) {
            break;
        }
        LaunchWorkerLocked(items_.at(best_id));
    }
}

void DownloadManager::LaunchWorkerLocked(const rdm::downloads::DownloadItem& item) {
    auto job = std::make_shared<ActiveJob>();
    job->id = item.id;

    rdm::downloads::DownloadItem local_item = item;
    rdm::engine::EngineTransferOptions opts;
    opts.settings = settings_;
    opts.network = network_config_;
    opts.global_rate_limiter = &global_limiter_;
    opts.min_segment_size = min_segment_size_;
    opts.min_split_remaining = min_split_remaining_;

    active_jobs_.emplace(item.id, job);

    job->worker = std::thread([this, job, local_item = std::move(local_item), opts]() mutable {
        rdm::engine::EngineCallbacks cb;
        cb.on_progress = [this, &job](const rdm::downloads::DownloadItem& snap,
                                      double bps,
                                      std::int64_t eta) {
            job->speed_bps.store(bps, std::memory_order_relaxed);
            job->eta_seconds.store(eta, std::memory_order_relaxed);
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (auto it = items_.find(snap.id); it != items_.end()) {
                    it->second = snap;
                }
            }
            NotifyUpdated(DownloadViewRow{snap, bps, eta});
        };

        cb.on_checkpoint = [this](const rdm::downloads::DownloadItem& snap) {
            (void)repo_.UpsertDownload(snap);
        };

        cb.on_status_changed = [this, &job](const rdm::downloads::DownloadItem& snap) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (auto it = items_.find(snap.id); it != items_.end()) {
                    it->second = snap;
                }
            }
            (void)repo_.UpsertDownload(snap);
            NotifyUpdated(DownloadViewRow{
                snap,
                job->speed_bps.load(std::memory_order_relaxed),
                job->eta_seconds.load(std::memory_order_relaxed)});
        };

        auto exec_res = rdm::engine::DownloadEngine::Execute(
            local_item, job->control, opts, cb);

        ManagerObserver obs_copy;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (auto it = items_.find(local_item.id); it != items_.end()) {
                it->second = local_item;
            }
            (void)repo_.UpsertDownload(local_item);

            if (auto jit = active_jobs_.find(local_item.id); jit != active_jobs_.end()) {
                if (!shutting_down_.load() && jit->second->worker.joinable()) {
                    retired_threads_.push_back(std::move(jit->second->worker));
                }
                active_jobs_.erase(jit);
            }
            obs_copy = observer_;
            if (!shutting_down_.load()) {
                DispatchQueueLocked();
            }
        }

        const DownloadViewRow final_row{local_item, 0.0, 0};
        if (obs_copy.on_updated) {
            obs_copy.on_updated(final_row);
        }
        if (exec_res && local_item.status == rdm::downloads::DownloadStatus::Completed &&
            obs_copy.on_completed) {
            obs_copy.on_completed(local_item);
        } else if (!exec_res && local_item.status == rdm::downloads::DownloadStatus::Failed &&
                   obs_copy.on_failed) {
            obs_copy.on_failed(local_item);
        }
    });
}

rdm::core::Result<void> DownloadManager::PauseDownload(std::string_view id) {
    ReapFinishedThreads();
    std::optional<DownloadViewRow> notify_row;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key(id);
        auto it = items_.find(key);
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }

        if (auto jit = active_jobs_.find(key); jit != active_jobs_.end()) {
            jit->second->control.RequestPause();
            return rdm::core::Result<void>::Ok();
        }

        if (it->second.status == rdm::downloads::DownloadStatus::Queued) {
            it->second.status = rdm::downloads::DownloadStatus::Paused;
            it->second.updated_at = UnixNow();
            (void)repo_.UpsertDownload(it->second);
            notify_row = DownloadViewRow{it->second, 0.0, -1};
        }
    }
    if (notify_row.has_value()) {
        NotifyUpdated(*notify_row);
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> DownloadManager::ResumeDownload(std::string_view id) {
    ReapFinishedThreads();
    std::optional<DownloadViewRow> notify_row;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key(id);
        auto it = items_.find(key);
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }
        if (it->second.status == rdm::downloads::DownloadStatus::Completed) {
            return rdm::core::Result<void>::Ok();
        }
        if (active_jobs_.find(key) != active_jobs_.end()) {
            return rdm::core::Result<void>::Ok();
        }

        it->second.status = rdm::downloads::DownloadStatus::Queued;
        it->second.error_code = rdm::core::ErrorCode::Ok;
        it->second.error_message.clear();
        it->second.updated_at = UnixNow();
        (void)repo_.UpsertDownload(it->second);
        notify_row = DownloadViewRow{it->second, 0.0, -1};
        DispatchQueueLocked();
    }
    if (notify_row.has_value()) {
        NotifyUpdated(*notify_row);
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> DownloadManager::CancelDownload(std::string_view id) {
    ReapFinishedThreads();
    std::optional<DownloadViewRow> notify_row;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key(id);
        auto it = items_.find(key);
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }
        if (auto jit = active_jobs_.find(key); jit != active_jobs_.end()) {
            jit->second->control.RequestCancel();
            return rdm::core::Result<void>::Ok();
        }
        if (!it->second.part_path.empty()) {
            std::error_code ec;
            std::filesystem::remove(it->second.part_path, ec);
            (void)rdm::downloads::MetaStorage::RemoveMeta(it->second.part_path);
        }
        it->second.status = rdm::downloads::DownloadStatus::Cancelled;
        it->second.updated_at = UnixNow();
        (void)repo_.UpsertDownload(it->second);
        notify_row = DownloadViewRow{it->second, 0.0, -1};
    }
    if (notify_row.has_value()) {
        NotifyUpdated(*notify_row);
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> DownloadManager::RetryDownload(std::string_view id) {
    return ResumeDownload(id);
}

rdm::core::Result<void> DownloadManager::DeleteDownload(std::string_view id,
                                                        bool delete_file_on_disk) {
    ReapFinishedThreads();
    std::shared_ptr<ActiveJob> job_to_wait;
    std::string key(id);
    std::filesystem::path final_path;
    std::filesystem::path part_path;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = items_.find(key);
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }
        final_path = it->second.FinalFilePath();
        part_path = it->second.part_path;
        if (auto jit = active_jobs_.find(key); jit != active_jobs_.end()) {
            jit->second->control.RequestCancel();
            job_to_wait = jit->second;
        }
    }

    if (job_to_wait && job_to_wait->worker.joinable()) {
        job_to_wait->worker.join();
    }

    ManagerObserver obs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_jobs_.erase(key);
        items_.erase(key);
        (void)repo_.DeleteDownload(key);
        obs = observer_;
        DispatchQueueLocked();
    }

    std::error_code ec;
    if (!part_path.empty()) {
        std::filesystem::remove(part_path, ec);
        (void)rdm::downloads::MetaStorage::RemoveMeta(part_path);
    }
    if (delete_file_on_disk && !final_path.empty()) {
        std::filesystem::remove(final_path, ec);
    }

    if (obs.on_removed) {
        obs.on_removed(key);
    }
    return rdm::core::Result<void>::Ok();
}

void DownloadManager::PauseAll() {
    std::vector<DownloadViewRow> updated;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [id, job] : active_jobs_) {
            job->control.RequestPause();
        }
        for (auto& [id, item] : items_) {
            if (item.status == rdm::downloads::DownloadStatus::Queued) {
                item.status = rdm::downloads::DownloadStatus::Paused;
                item.updated_at = UnixNow();
                (void)repo_.UpsertDownload(item);
                updated.push_back(DownloadViewRow{item, 0.0, -1});
            }
        }
    }
    for (const auto& row : updated) {
        NotifyUpdated(row);
    }
}

void DownloadManager::ResumeAll() {
    std::vector<DownloadViewRow> updated;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& [id, item] : items_) {
            if (item.status == rdm::downloads::DownloadStatus::Paused ||
                item.status == rdm::downloads::DownloadStatus::Failed) {
                item.status = rdm::downloads::DownloadStatus::Queued;
                item.error_code = rdm::core::ErrorCode::Ok;
                item.error_message.clear();
                item.updated_at = UnixNow();
                (void)repo_.UpsertDownload(item);
                updated.push_back(DownloadViewRow{item, 0.0, -1});
            }
        }
        DispatchQueueLocked();
    }
    for (const auto& row : updated) {
        NotifyUpdated(row);
    }
}

void DownloadManager::StartQueue() {
    ResumeAll();
}

int DownloadManager::ClearCompleted() {
    std::vector<std::string> removed_ids;
    ManagerObserver obs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = items_.begin(); it != items_.end();) {
            if (it->second.status == rdm::downloads::DownloadStatus::Completed ||
                it->second.status == rdm::downloads::DownloadStatus::Cancelled) {
                removed_ids.push_back(it->first);
                (void)repo_.DeleteDownload(it->first);
                it = items_.erase(it);
            } else {
                ++it;
            }
        }
        obs = observer_;
    }
    if (obs.on_removed) {
        for (const auto& id : removed_ids) {
            obs.on_removed(id);
        }
    }
    return static_cast<int>(removed_ids.size());
}

rdm::core::Result<void> DownloadManager::SetPriority(std::string_view id, int priority) {
    std::optional<DownloadViewRow> row;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = items_.find(std::string(id));
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }
        it->second.priority = priority;
        it->second.updated_at = UnixNow();
        (void)repo_.UpsertDownload(it->second);
        row = DownloadViewRow{it->second, 0.0, -1};
    }
    if (row.has_value()) {
        NotifyUpdated(*row);
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> DownloadManager::SetSpeedLimit(std::string_view id,
                                                       std::uint64_t bytes_per_second) {
    std::optional<DownloadViewRow> row;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const std::string key(id);
        auto it = items_.find(key);
        if (it == items_.end()) {
            return rdm::core::Error{rdm::core::ErrorCode::NotFound, "Download not found."};
        }
        it->second.speed_limit_bps = bytes_per_second;
        it->second.updated_at = UnixNow();
        (void)repo_.UpsertDownload(it->second);
        if (auto jit = active_jobs_.find(key); jit != active_jobs_.end()) {
            jit->second->control.PerDownloadLimiter().SetRateBytesPerSecond(bytes_per_second);
        }
        row = DownloadViewRow{it->second, 0.0, -1};
    }
    if (row.has_value()) {
        NotifyUpdated(*row);
    }
    return rdm::core::Result<void>::Ok();
}

void DownloadManager::UpdateSettings(const rdm::core::AppSettings& settings) {
    std::lock_guard<std::mutex> lock(mutex_);
    settings_ = settings;
    global_limiter_.SetRateBytesPerSecond(settings_.global_speed_limit_bps);
    network_config_.proxy = settings_.proxy;
    network_config_.connect_timeout_seconds = settings_.connect_timeout_seconds;
    network_config_.user_agent = settings_.user_agent;
    DispatchQueueLocked();
}

rdm::core::AppSettings DownloadManager::CurrentSettings() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return settings_;
}

std::optional<DownloadViewRow> DownloadManager::GetDownload(std::string_view id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key(id);
    auto it = items_.find(key);
    if (it == items_.end()) {
        return std::nullopt;
    }
    DownloadViewRow row;
    row.item = it->second;
    if (auto jit = active_jobs_.find(key); jit != active_jobs_.end()) {
        row.speed_bps = jit->second->speed_bps.load(std::memory_order_relaxed);
        row.eta_seconds = jit->second->eta_seconds.load(std::memory_order_relaxed);
    }
    return row;
}

std::vector<DownloadViewRow> DownloadManager::ListDownloads(
    std::string_view search_text,
    std::optional<rdm::downloads::DownloadStatus> status_filter,
    std::optional<rdm::downloads::FileCategory> category_filter) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string lower_q = ToLowerAscii(search_text);
    std::vector<DownloadViewRow> out;
    out.reserve(items_.size());

    for (const auto& [id, item] : items_) {
        if (status_filter.has_value() && item.status != *status_filter) {
            continue;
        }
        if (category_filter.has_value() && item.category != *category_filter) {
            continue;
        }
        if (!lower_q.empty()) {
            const bool match_name =
                ToLowerAscii(item.filename).find(lower_q) != std::string::npos;
            const bool match_url =
                ToLowerAscii(item.url).find(lower_q) != std::string::npos;
            if (!match_name && !match_url) {
                continue;
            }
        }
        DownloadViewRow row;
        row.item = item;
        if (auto jit = active_jobs_.find(id); jit != active_jobs_.end()) {
            row.speed_bps = jit->second->speed_bps.load(std::memory_order_relaxed);
            row.eta_seconds = jit->second->eta_seconds.load(std::memory_order_relaxed);
        }
        out.push_back(std::move(row));
    }

    std::sort(out.begin(), out.end(), [](const DownloadViewRow& a, const DownloadViewRow& b) {
        if (a.item.created_at != b.item.created_at) {
            return a.item.created_at > b.item.created_at;
        }
        return a.item.id < b.item.id;
    });

    return out;
}

GlobalRuntimeStats DownloadManager::GetGlobalStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    GlobalRuntimeStats stats;
    for (const auto& [id, item] : items_) {
        stats.total_downloaded_bytes += item.downloaded_bytes;
        switch (item.status) {
            case rdm::downloads::DownloadStatus::Probing:
            case rdm::downloads::DownloadStatus::Downloading:
            case rdm::downloads::DownloadStatus::Verifying:
                ++stats.active_count;
                break;
            case rdm::downloads::DownloadStatus::Queued:
                ++stats.queued_count;
                break;
            case rdm::downloads::DownloadStatus::Completed:
                ++stats.completed_count;
                break;
            case rdm::downloads::DownloadStatus::Paused:
                ++stats.paused_count;
                break;
            case rdm::downloads::DownloadStatus::Failed:
                ++stats.failed_count;
                break;
            default:
                break;
        }
        if (auto jit = active_jobs_.find(id); jit != active_jobs_.end()) {
            stats.total_speed_bps += jit->second->speed_bps.load(std::memory_order_relaxed);
        }
    }
    return stats;
}

}  // namespace rdm::queue
