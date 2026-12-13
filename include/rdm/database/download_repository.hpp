#pragma once

#include "rdm/core/result.hpp"
#include "rdm/database/database_connection.hpp"
#include "rdm/downloads/download_types.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace rdm::database {

struct ScheduleRecord {
    std::string id;
    std::string name;
    std::string action;  // "start_queue", "pause_all", "start_download"
    std::string target_id;
    std::int64_t trigger_at{0};
    std::int64_t repeat_interval_seconds{0};
    bool enabled{true};
    std::int64_t last_run_at{0};
};

struct DownloadStatistics {
    std::int64_t total_count{0};
    std::int64_t completed_count{0};
    std::int64_t active_count{0};
    std::int64_t queued_count{0};
    std::int64_t paused_count{0};
    std::int64_t failed_count{0};
    std::uint64_t total_bytes_completed{0};
};

class DownloadRepository {
public:
    explicit DownloadRepository(DatabaseConnection& db) noexcept : db_(db) {}

    [[nodiscard]] rdm::core::Result<void> UpsertDownload(
        const rdm::downloads::DownloadItem& item);

    [[nodiscard]] rdm::core::Result<std::optional<rdm::downloads::DownloadItem>> GetById(
        std::string_view id);

    [[nodiscard]] rdm::core::Result<std::optional<rdm::downloads::DownloadItem>> FindByUrl(
        std::string_view url);

    [[nodiscard]] rdm::core::Result<std::vector<rdm::downloads::DownloadItem>> ListAll();

    [[nodiscard]] rdm::core::Result<std::vector<rdm::downloads::DownloadItem>> Query(
        std::string_view search_text = {},
        std::optional<rdm::downloads::DownloadStatus> status_filter = std::nullopt,
        std::optional<rdm::downloads::FileCategory> category_filter = std::nullopt);

    [[nodiscard]] rdm::core::Result<void> DeleteDownload(std::string_view id);
    [[nodiscard]] rdm::core::Result<int> ClearCompleted();
    [[nodiscard]] rdm::core::Result<DownloadStatistics> GetStatistics();

    [[nodiscard]] rdm::core::Result<void> ExportHistoryJson(
        const std::filesystem::path& file_path);
    [[nodiscard]] rdm::core::Result<int> ImportHistoryJson(
        const std::filesystem::path& file_path);

    // Schedules
    [[nodiscard]] rdm::core::Result<void> UpsertSchedule(const ScheduleRecord& schedule);
    [[nodiscard]] rdm::core::Result<std::vector<ScheduleRecord>> ListSchedules();
    [[nodiscard]] rdm::core::Result<void> DeleteSchedule(std::string_view id);

private:
    rdm::core::Result<std::vector<rdm::downloads::DownloadSegment>> LoadSegmentsUnlocked(
        std::string_view download_id);

    DatabaseConnection& db_;
};

}  // namespace rdm::database
