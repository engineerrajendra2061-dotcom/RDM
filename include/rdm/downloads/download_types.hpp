#pragma once

#include "rdm/core/json.hpp"
#include "rdm/core/result.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace rdm::downloads {

enum class DownloadStatus : std::uint8_t {
    Queued = 0,
    Probing = 1,
    Downloading = 2,
    Paused = 3,
    Verifying = 4,
    Completed = 5,
    Failed = 6,
    Cancelled = 7
};

[[nodiscard]] std::string_view DownloadStatusToString(DownloadStatus status) noexcept;
[[nodiscard]] DownloadStatus DownloadStatusFromString(std::string_view str) noexcept;

enum class SegmentState : std::uint8_t {
    Pending = 0,
    Downloading = 1,
    Completed = 2,
    Failed = 3
};

[[nodiscard]] std::string_view SegmentStateToString(SegmentState state) noexcept;

enum class FileCategory : std::uint8_t {
    Documents = 0,
    Videos = 1,
    Music = 2,
    Programs = 3,
    Archives = 4,
    Images = 5,
    Development = 6,
    Other = 7
};

[[nodiscard]] std::string_view FileCategoryToString(FileCategory category) noexcept;
[[nodiscard]] FileCategory FileCategoryFromString(std::string_view str) noexcept;

struct DownloadSegment {
    std::uint32_t index{0};
    std::uint64_t start_offset{0};
    std::uint64_t current_offset{0};
    std::uint64_t end_offset{0};
    SegmentState state{SegmentState::Pending};

    [[nodiscard]] std::uint64_t BytesDownloaded() const noexcept {
        return (current_offset >= start_offset) ? (current_offset - start_offset) : 0;
    }

    [[nodiscard]] std::uint64_t TotalRangeBytes() const noexcept {
        return (end_offset >= start_offset) ? (end_offset - start_offset + 1) : 0;
    }

    [[nodiscard]] bool IsFinished() const noexcept {
        return state == SegmentState::Completed || current_offset > end_offset;
    }

    [[nodiscard]] rdm::core::JsonObject ToJson() const;
    [[nodiscard]] static rdm::core::Result<DownloadSegment> FromJson(const rdm::core::JsonValue& json);
};

struct DownloadItem {
    std::string id;
    std::string url;
    std::string effective_url;
    std::filesystem::path destination_dir;
    std::string filename;
    std::filesystem::path part_path;
    FileCategory category{FileCategory::Other};
    std::string mime_type;
    std::string etag;
    std::string last_modified;
    std::string expected_sha256;
    std::string actual_sha256;

    std::int64_t total_bytes{-1}; // -1 for unknown size
    std::uint64_t downloaded_bytes{0};

    DownloadStatus status{DownloadStatus::Queued};
    bool supports_ranges{false};
    int max_connections{8};
    std::uint64_t speed_limit_bps{0}; // 0 = unlimited
    int priority{0};

    rdm::core::ErrorCode error_code{rdm::core::ErrorCode::Ok};
    std::string error_message;
    int retry_count{0};

    std::int64_t created_at{0};
    std::int64_t updated_at{0};
    std::int64_t completed_at{0};

    std::vector<DownloadSegment> segments;

    [[nodiscard]] std::filesystem::path FinalFilePath() const {
        return destination_dir / filename;
    }

    [[nodiscard]] rdm::core::JsonObject ToJson() const;
    [[nodiscard]] static rdm::core::Result<DownloadItem> FromJson(const rdm::core::JsonValue& json);
};

}  // namespace rdm::downloads
