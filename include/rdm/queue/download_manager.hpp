#pragma once

#include "rdm/core/result.hpp"
#include "rdm/core/settings.hpp"
#include "rdm/database/download_repository.hpp"
#include "rdm/downloads/download_types.hpp"
#include "rdm/engine/download_engine.hpp"
#include "rdm/networking/network_config.hpp"
#include "rdm/networking/rate_limiter.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace rdm::queue {

struct AddDownloadRequest {
    std::string url;
    std::filesystem::path destination_dir;
    std::string filename;
    std::string expected_sha256;
    int max_connections{0};  // 0 = use settings.default_connections
    std::uint64_t speed_limit_bps{0};
    int priority{0};
    bool start_immediately{true};
    bool allow_duplicate{false};
};

struct AddDownloadOutcome {
    rdm::downloads::DownloadItem item;
    bool is_duplicate{false};
};

struct DownloadViewRow {
    rdm::downloads::DownloadItem item;
    double speed_bps{0.0};
    std::int64_t eta_seconds{-1};
};

struct GlobalRuntimeStats {
    double total_speed_bps{0.0};
    int active_count{0};
    int queued_count{0};
    int completed_count{0};
    int paused_count{0};
    int failed_count{0};
    std::uint64_t total_downloaded_bytes{0};
};

struct ManagerObserver {
    std::function<void(const DownloadViewRow& row)> on_added;
    std::function<void(const DownloadViewRow& row)> on_updated;
    std::function<void(const std::string& id)> on_removed;
    std::function<void(const rdm::downloads::DownloadItem& item)> on_completed;
    std::function<void(const rdm::downloads::DownloadItem& item)> on_failed;
};

class DownloadManager {
public:
    DownloadManager(rdm::database::DownloadRepository& repository,
                    rdm::core::AppSettings settings,
                    rdm::networking::NetworkConfig network_config = {});
    ~DownloadManager();

    DownloadManager(const DownloadManager&) = delete;
    DownloadManager& operator=(const DownloadManager&) = delete;

    void SetObserver(ManagerObserver observer);
    void SetEngineTestOverrides(std::uint64_t min_segment_size,
                                std::uint64_t min_split_remaining);

    // Loads saved downloads from SQLite and recovers any interrupted transfers to Paused.
    [[nodiscard]] rdm::core::Result<void> Initialize();
    void Shutdown();

    [[nodiscard]] rdm::core::Result<AddDownloadOutcome> AddDownload(
        const AddDownloadRequest& request);

    [[nodiscard]] rdm::core::Result<std::vector<AddDownloadOutcome>> AddBatch(
        const std::vector<AddDownloadRequest>& requests);

    [[nodiscard]] rdm::core::Result<void> PauseDownload(std::string_view id);
    [[nodiscard]] rdm::core::Result<void> ResumeDownload(std::string_view id);
    [[nodiscard]] rdm::core::Result<void> CancelDownload(std::string_view id);
    [[nodiscard]] rdm::core::Result<void> RetryDownload(std::string_view id);
    [[nodiscard]] rdm::core::Result<void> DeleteDownload(std::string_view id,
                                                         bool delete_file_on_disk = false);

    void PauseAll();
    void ResumeAll();
    void StartQueue();
    [[nodiscard]] int ClearCompleted();

    [[nodiscard]] rdm::core::Result<void> SetPriority(std::string_view id, int priority);
    [[nodiscard]] rdm::core::Result<void> SetSpeedLimit(std::string_view id,
                                                        std::uint64_t bytes_per_second);

    void UpdateSettings(const rdm::core::AppSettings& settings);
    [[nodiscard]] rdm::core::AppSettings CurrentSettings() const;

    [[nodiscard]] std::optional<DownloadViewRow> GetDownload(std::string_view id) const;
    [[nodiscard]] std::vector<DownloadViewRow> ListDownloads(
        std::string_view search_text = {},
        std::optional<rdm::downloads::DownloadStatus> status_filter = std::nullopt,
        std::optional<rdm::downloads::FileCategory> category_filter = std::nullopt) const;
    [[nodiscard]] GlobalRuntimeStats GetGlobalStats() const;

private:
    struct ActiveJob {
        std::string id;
        rdm::engine::TransferControl control;
        std::atomic<double> speed_bps{0.0};
        std::atomic<std::int64_t> eta_seconds{-1};
        std::thread worker;
    };

    void DispatchQueueLocked();
    void LaunchWorkerLocked(const rdm::downloads::DownloadItem& item);
    void ReapFinishedThreads();
    void NotifyAdded(const DownloadViewRow& row);
    void NotifyUpdated(const DownloadViewRow& row);

    rdm::database::DownloadRepository& repo_;
    mutable std::mutex mutex_;
    rdm::core::AppSettings settings_;
    rdm::networking::NetworkConfig network_config_;
    rdm::networking::TokenBucketLimiter global_limiter_;
    ManagerObserver observer_;

    std::uint64_t min_segment_size_{rdm::engine::SegmentPlanner::kDefaultMinSegmentSize};
    std::uint64_t min_split_remaining_{rdm::engine::SegmentPlanner::kDefaultMinSplitRemaining};

    std::unordered_map<std::string, rdm::downloads::DownloadItem> items_;
    std::unordered_map<std::string, std::shared_ptr<ActiveJob>> active_jobs_;
    std::vector<std::thread> retired_threads_;
    std::atomic<bool> shutting_down_{false};
};

}  // namespace rdm::queue
