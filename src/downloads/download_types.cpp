#include "rdm/downloads/download_types.hpp"

#include <algorithm>

namespace rdm::downloads {

std::string_view DownloadStatusToString(DownloadStatus status) noexcept {
    switch (status) {
        case DownloadStatus::Queued: return "queued";
        case DownloadStatus::Probing: return "probing";
        case DownloadStatus::Downloading: return "downloading";
        case DownloadStatus::Paused: return "paused";
        case DownloadStatus::Verifying: return "verifying";
        case DownloadStatus::Completed: return "completed";
        case DownloadStatus::Failed: return "failed";
        case DownloadStatus::Cancelled: return "cancelled";
    }
    return "queued";
}

DownloadStatus DownloadStatusFromString(std::string_view str) noexcept {
    if (str == "probing") return DownloadStatus::Probing;
    if (str == "downloading") return DownloadStatus::Downloading;
    if (str == "paused") return DownloadStatus::Paused;
    if (str == "verifying") return DownloadStatus::Verifying;
    if (str == "completed") return DownloadStatus::Completed;
    if (str == "failed") return DownloadStatus::Failed;
    if (str == "cancelled") return DownloadStatus::Cancelled;
    return DownloadStatus::Queued;
}

std::string_view SegmentStateToString(SegmentState state) noexcept {
    switch (state) {
        case SegmentState::Pending: return "pending";
        case SegmentState::Downloading: return "downloading";
        case SegmentState::Completed: return "completed";
        case SegmentState::Failed: return "failed";
    }
    return "pending";
}

std::string_view FileCategoryToString(FileCategory category) noexcept {
    switch (category) {
        case FileCategory::Documents: return "documents";
        case FileCategory::Videos: return "videos";
        case FileCategory::Music: return "music";
        case FileCategory::Programs: return "programs";
        case FileCategory::Archives: return "archives";
        case FileCategory::Images: return "images";
        case FileCategory::Development: return "development";
        case FileCategory::Other: return "other";
    }
    return "other";
}

FileCategory FileCategoryFromString(std::string_view str) noexcept {
    if (str == "documents") return FileCategory::Documents;
    if (str == "videos") return FileCategory::Videos;
    if (str == "music") return FileCategory::Music;
    if (str == "programs") return FileCategory::Programs;
    if (str == "archives") return FileCategory::Archives;
    if (str == "images") return FileCategory::Images;
    if (str == "development") return FileCategory::Development;
    return FileCategory::Other;
}

rdm::core::JsonObject DownloadSegment::ToJson() const {
    rdm::core::JsonObject obj;
    obj.emplace("index", rdm::core::JsonValue(static_cast<std::int64_t>(index)));
    obj.emplace("start_offset", rdm::core::JsonValue(static_cast<std::int64_t>(start_offset)));
    obj.emplace("current_offset", rdm::core::JsonValue(static_cast<std::int64_t>(current_offset)));
    obj.emplace("end_offset", rdm::core::JsonValue(static_cast<std::int64_t>(end_offset)));
    obj.emplace("state", rdm::core::JsonValue(std::string(SegmentStateToString(state))));
    return obj;
}

rdm::core::Result<DownloadSegment> DownloadSegment::FromJson(const rdm::core::JsonValue& json) {
    if (!json.IsObject()) {
        return rdm::core::Error{rdm::core::ErrorCode::InvalidArgument, "Invalid JSON object for segment"};
    }
    DownloadSegment seg;
    if (const auto* val = json.Find("index"); val && val->IsNumber()) {
        seg.index = static_cast<std::uint32_t>(val->AsInt());
    }
    if (const auto* val = json.Find("start_offset"); val && val->IsNumber()) {
        seg.start_offset = static_cast<std::uint64_t>(std::max<std::int64_t>(0, val->AsInt()));
    }
    if (const auto* val = json.Find("current_offset"); val && val->IsNumber()) {
        seg.current_offset = static_cast<std::uint64_t>(std::max<std::int64_t>(0, val->AsInt()));
    }
    if (const auto* val = json.Find("end_offset"); val && val->IsNumber()) {
        seg.end_offset = static_cast<std::uint64_t>(std::max<std::int64_t>(0, val->AsInt()));
    }
    if (const auto* val = json.Find("state"); val && val->IsString()) {
        const std::string s = val->AsString();
        if (s == "downloading") seg.state = SegmentState::Downloading;
        else if (s == "completed") seg.state = SegmentState::Completed;
        else if (s == "failed") seg.state = SegmentState::Failed;
        else seg.state = SegmentState::Pending;
    }
    return seg;
}

rdm::core::JsonObject DownloadItem::ToJson() const {
    rdm::core::JsonObject obj;
    obj.emplace("id", rdm::core::JsonValue(id));
    obj.emplace("url", rdm::core::JsonValue(url));
    obj.emplace("effective_url", rdm::core::JsonValue(effective_url));
    obj.emplace("destination_dir", rdm::core::JsonValue(destination_dir.string()));
    obj.emplace("filename", rdm::core::JsonValue(filename));
    obj.emplace("part_path", rdm::core::JsonValue(part_path.string()));
    obj.emplace("category", rdm::core::JsonValue(std::string(FileCategoryToString(category))));
    obj.emplace("mime_type", rdm::core::JsonValue(mime_type));
    obj.emplace("etag", rdm::core::JsonValue(etag));
    obj.emplace("last_modified", rdm::core::JsonValue(last_modified));
    obj.emplace("expected_sha256", rdm::core::JsonValue(expected_sha256));
    obj.emplace("actual_sha256", rdm::core::JsonValue(actual_sha256));
    obj.emplace("total_bytes", rdm::core::JsonValue(total_bytes));
    obj.emplace("downloaded_bytes", rdm::core::JsonValue(static_cast<std::int64_t>(downloaded_bytes)));
    obj.emplace("status", rdm::core::JsonValue(std::string(DownloadStatusToString(status))));
    obj.emplace("supports_ranges", rdm::core::JsonValue(supports_ranges));
    obj.emplace("max_connections", rdm::core::JsonValue(max_connections));
    obj.emplace("speed_limit_bps", rdm::core::JsonValue(static_cast<std::int64_t>(speed_limit_bps)));
    obj.emplace("priority", rdm::core::JsonValue(priority));
    obj.emplace("error_code", rdm::core::JsonValue(static_cast<int>(error_code)));
    obj.emplace("error_message", rdm::core::JsonValue(error_message));
    obj.emplace("retry_count", rdm::core::JsonValue(retry_count));
    obj.emplace("created_at", rdm::core::JsonValue(created_at));
    obj.emplace("updated_at", rdm::core::JsonValue(updated_at));
    obj.emplace("completed_at", rdm::core::JsonValue(completed_at));

    rdm::core::JsonArray seg_arr;
    seg_arr.reserve(segments.size());
    for (const auto& s : segments) {
        seg_arr.emplace_back(s.ToJson());
    }
    obj.emplace("segments", rdm::core::JsonValue(std::move(seg_arr)));
    return obj;
}

rdm::core::Result<DownloadItem> DownloadItem::FromJson(const rdm::core::JsonValue& json) {
    if (!json.IsObject()) {
        return rdm::core::Error{rdm::core::ErrorCode::InvalidArgument, "Invalid JSON object for DownloadItem"};
    }
    DownloadItem item;
    if (const auto* val = json.Find("id"); val && val->IsString()) item.id = val->AsString();
    if (const auto* val = json.Find("url"); val && val->IsString()) item.url = val->AsString();
    if (const auto* val = json.Find("effective_url"); val && val->IsString()) item.effective_url = val->AsString();
    if (const auto* val = json.Find("destination_dir"); val && val->IsString()) item.destination_dir = val->AsString();
    if (const auto* val = json.Find("filename"); val && val->IsString()) item.filename = val->AsString();
    if (const auto* val = json.Find("part_path"); val && val->IsString()) item.part_path = val->AsString();
    if (const auto* val = json.Find("category"); val && val->IsString()) item.category = FileCategoryFromString(val->AsString());
    if (const auto* val = json.Find("mime_type"); val && val->IsString()) item.mime_type = val->AsString();
    if (const auto* val = json.Find("etag"); val && val->IsString()) item.etag = val->AsString();
    if (const auto* val = json.Find("last_modified"); val && val->IsString()) item.last_modified = val->AsString();
    if (const auto* val = json.Find("expected_sha256"); val && val->IsString()) item.expected_sha256 = val->AsString();
    if (const auto* val = json.Find("actual_sha256"); val && val->IsString()) item.actual_sha256 = val->AsString();
    if (const auto* val = json.Find("total_bytes"); val && val->IsNumber()) item.total_bytes = val->AsInt();
    if (const auto* val = json.Find("downloaded_bytes"); val && val->IsNumber()) item.downloaded_bytes = static_cast<std::uint64_t>(std::max<std::int64_t>(0, val->AsInt()));
    if (const auto* val = json.Find("status"); val && val->IsString()) item.status = DownloadStatusFromString(val->AsString());
    if (const auto* val = json.Find("supports_ranges"); val && val->IsBool()) item.supports_ranges = val->AsBool();
    if (const auto* val = json.Find("max_connections"); val && val->IsNumber()) item.max_connections = static_cast<int>(val->AsInt());
    if (const auto* val = json.Find("speed_limit_bps"); val && val->IsNumber()) item.speed_limit_bps = static_cast<std::uint64_t>(std::max<std::int64_t>(0, val->AsInt()));
    if (const auto* val = json.Find("priority"); val && val->IsNumber()) item.priority = static_cast<int>(val->AsInt());
    if (const auto* val = json.Find("error_code"); val && val->IsNumber()) item.error_code = static_cast<rdm::core::ErrorCode>(val->AsInt());
    if (const auto* val = json.Find("error_message"); val && val->IsString()) item.error_message = val->AsString();
    if (const auto* val = json.Find("retry_count"); val && val->IsNumber()) item.retry_count = static_cast<int>(val->AsInt());
    if (const auto* val = json.Find("created_at"); val && val->IsNumber()) item.created_at = val->AsInt();
    if (const auto* val = json.Find("updated_at"); val && val->IsNumber()) item.updated_at = val->AsInt();
    if (const auto* val = json.Find("completed_at"); val && val->IsNumber()) item.completed_at = val->AsInt();

    if (const auto* segs = json.Find("segments"); segs && segs->IsArray()) {
        for (const auto& s_val : segs->AsArray()) {
            auto s_res = DownloadSegment::FromJson(s_val);
            if (s_res) {
                item.segments.push_back(s_res.Value());
            }
        }
    }
    return item;
}

}  // namespace rdm::downloads
