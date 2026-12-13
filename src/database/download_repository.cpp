#include "rdm/database/download_repository.hpp"

#include "rdm/core/json.hpp"
#include "rdm/downloads/file_categorizer.hpp"
#include "rdm/platform/file_ops.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace rdm::database {

namespace {

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

rdm::downloads::DownloadItem ReadDownloadRow(const SqliteStatement& stmt) {
    rdm::downloads::DownloadItem item;
    item.id = stmt.ColumnText(0);
    item.url = stmt.ColumnText(1);
    item.effective_url = stmt.ColumnText(2);
    item.destination_dir = stmt.ColumnText(3);
    item.filename = stmt.ColumnText(4);
    item.part_path = stmt.ColumnText(5);
    item.category = rdm::downloads::FileCategoryFromString(stmt.ColumnText(6));
    item.mime_type = stmt.ColumnText(7);
    item.etag = stmt.ColumnText(8);
    item.last_modified = stmt.ColumnText(9);
    item.expected_sha256 = stmt.ColumnText(10);
    item.actual_sha256 = stmt.ColumnText(11);
    item.total_bytes = stmt.ColumnInt64(12);
    item.downloaded_bytes = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stmt.ColumnInt64(13)));
    item.status = static_cast<rdm::downloads::DownloadStatus>(stmt.ColumnInt(14));
    item.supports_ranges = stmt.ColumnInt(15) != 0;
    item.max_connections = stmt.ColumnInt(16);
    item.speed_limit_bps = static_cast<std::uint64_t>(std::max<std::int64_t>(0, stmt.ColumnInt64(17)));
    item.priority = stmt.ColumnInt(18);
    item.error_code = static_cast<rdm::core::ErrorCode>(stmt.ColumnInt(19));
    item.error_message = stmt.ColumnText(20);
    item.retry_count = stmt.ColumnInt(21);
    item.created_at = stmt.ColumnInt64(22);
    item.updated_at = stmt.ColumnInt64(23);
    item.completed_at = stmt.ColumnInt64(24);
    return item;
}

constexpr const char* kSelectDownloadCols =
    "SELECT id, url, effective_url, destination_dir, filename, part_path, category, "
    "mime_type, etag, last_modified, expected_sha256, actual_sha256, total_bytes, "
    "downloaded_bytes, status, supports_ranges, max_connections, speed_limit_bps, "
    "priority, error_code, error_message, retry_count, created_at, updated_at, completed_at "
    "FROM downloads";

}  // namespace

rdm::core::Result<std::vector<rdm::downloads::DownloadSegment>>
DownloadRepository::LoadSegmentsUnlocked(std::string_view download_id) {
    auto stmt_res = db_.Prepare(
        "SELECT segment_index, start_offset, current_offset, end_offset, state "
        "FROM download_segments WHERE download_id = ?1 ORDER BY segment_index ASC;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    auto& stmt = stmt_res.Value();
    auto bind_res = stmt.BindText(1, download_id);
    if (!bind_res) {
        return bind_res.GetError();
    }

    std::vector<rdm::downloads::DownloadSegment> segs;
    while (true) {
        auto step_res = stmt.Step();
        if (!step_res) {
            return step_res.GetError();
        }
        if (!step_res.Value()) {
            break;
        }
        rdm::downloads::DownloadSegment seg;
        seg.index = static_cast<std::uint32_t>(stmt.ColumnInt(0));
        seg.start_offset = static_cast<std::uint64_t>(stmt.ColumnInt64(1));
        seg.current_offset = static_cast<std::uint64_t>(stmt.ColumnInt64(2));
        seg.end_offset = static_cast<std::uint64_t>(stmt.ColumnInt64(3));
        seg.state = static_cast<rdm::downloads::SegmentState>(stmt.ColumnInt(4));
        segs.push_back(seg);
    }
    return segs;
}

rdm::core::Result<void> DownloadRepository::UpsertDownload(
    const rdm::downloads::DownloadItem& item) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    return db_.RunInTransaction([&]() -> rdm::core::Result<void> {
        auto stmt_res = db_.Prepare(
            "INSERT INTO downloads ("
            "  id, url, effective_url, destination_dir, filename, part_path, category,"
            "  mime_type, etag, last_modified, expected_sha256, actual_sha256, total_bytes,"
            "  downloaded_bytes, status, supports_ranges, max_connections, speed_limit_bps,"
            "  priority, error_code, error_message, retry_count, created_at, updated_at, completed_at"
            ") VALUES ("
            "  ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15, ?16, ?17, ?18, ?19, ?20, ?21, ?22, ?23, ?24, ?25"
            ") ON CONFLICT(id) DO UPDATE SET "
            "  url=excluded.url, effective_url=excluded.effective_url,"
            "  destination_dir=excluded.destination_dir, filename=excluded.filename,"
            "  part_path=excluded.part_path, category=excluded.category,"
            "  mime_type=excluded.mime_type, etag=excluded.etag, last_modified=excluded.last_modified,"
            "  expected_sha256=excluded.expected_sha256, actual_sha256=excluded.actual_sha256,"
            "  total_bytes=excluded.total_bytes, downloaded_bytes=excluded.downloaded_bytes,"
            "  status=excluded.status, supports_ranges=excluded.supports_ranges,"
            "  max_connections=excluded.max_connections, speed_limit_bps=excluded.speed_limit_bps,"
            "  priority=excluded.priority, error_code=excluded.error_code,"
            "  error_message=excluded.error_message, retry_count=excluded.retry_count,"
            "  updated_at=excluded.updated_at, completed_at=excluded.completed_at;");
        if (!stmt_res) {
            return stmt_res.GetError();
        }
        auto& st = stmt_res.Value();
        (void)st.BindText(1, item.id);
        (void)st.BindText(2, item.url);
        (void)st.BindText(3, item.effective_url);
        (void)st.BindText(4, item.destination_dir.string());
        (void)st.BindText(5, item.filename);
        (void)st.BindText(6, item.part_path.string());
        (void)st.BindText(7, rdm::downloads::FileCategoryToString(item.category));
        (void)st.BindText(8, item.mime_type);
        (void)st.BindText(9, item.etag);
        (void)st.BindText(10, item.last_modified);
        (void)st.BindText(11, item.expected_sha256);
        (void)st.BindText(12, item.actual_sha256);
        (void)st.BindInt64(13, item.total_bytes);
        (void)st.BindInt64(14, static_cast<std::int64_t>(item.downloaded_bytes));
        (void)st.BindInt(15, static_cast<int>(item.status));
        (void)st.BindInt(16, item.supports_ranges ? 1 : 0);
        (void)st.BindInt(17, item.max_connections);
        (void)st.BindInt64(18, static_cast<std::int64_t>(item.speed_limit_bps));
        (void)st.BindInt(19, item.priority);
        (void)st.BindInt(20, static_cast<int>(item.error_code));
        (void)st.BindText(21, item.error_message);
        (void)st.BindInt(22, item.retry_count);
        (void)st.BindInt64(23, item.created_at);
        (void)st.BindInt64(24, item.updated_at);
        (void)st.BindInt64(25, item.completed_at);

        auto step_res = st.Step();
        if (!step_res) {
            return step_res.GetError();
        }

        // Replace segment records
        auto del_seg_res = db_.Prepare("DELETE FROM download_segments WHERE download_id = ?1;");
        if (!del_seg_res) {
            return del_seg_res.GetError();
        }
        (void)del_seg_res.Value().BindText(1, item.id);
        auto del_step = del_seg_res.Value().Step();
        if (!del_step) {
            return del_step.GetError();
        }

        for (const auto& seg : item.segments) {
            auto ins_seg_res = db_.Prepare(
                "INSERT INTO download_segments "
                "(download_id, segment_index, start_offset, current_offset, end_offset, state) "
                "VALUES (?1, ?2, ?3, ?4, ?5, ?6);");
            if (!ins_seg_res) {
                return ins_seg_res.GetError();
            }
            auto& seg_st = ins_seg_res.Value();
            (void)seg_st.BindText(1, item.id);
            (void)seg_st.BindInt(2, static_cast<int>(seg.index));
            (void)seg_st.BindInt64(3, static_cast<std::int64_t>(seg.start_offset));
            (void)seg_st.BindInt64(4, static_cast<std::int64_t>(seg.current_offset));
            (void)seg_st.BindInt64(5, static_cast<std::int64_t>(seg.end_offset));
            (void)seg_st.BindInt(6, static_cast<int>(seg.state));
            auto ins_step = seg_st.Step();
            if (!ins_step) {
                return ins_step.GetError();
            }
        }

        return rdm::core::Result<void>::Ok();
    });
}

rdm::core::Result<std::optional<rdm::downloads::DownloadItem>>
DownloadRepository::GetById(std::string_view id) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    const std::string sql = std::string(kSelectDownloadCols) + " WHERE id = ?1 LIMIT 1;";
    auto stmt_res = db_.Prepare(sql);
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    (void)stmt_res.Value().BindText(1, id);
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    if (!step_res.Value()) {
        return std::optional<rdm::downloads::DownloadItem>(std::nullopt);
    }

    auto item = ReadDownloadRow(stmt_res.Value());
    auto seg_res = LoadSegmentsUnlocked(item.id);
    if (!seg_res) {
        return seg_res.GetError();
    }
    item.segments = std::move(seg_res.Value());
    return std::optional<rdm::downloads::DownloadItem>(std::move(item));
}

rdm::core::Result<std::optional<rdm::downloads::DownloadItem>>
DownloadRepository::FindByUrl(std::string_view url) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    const std::string sql =
        std::string(kSelectDownloadCols) +
        " WHERE url = ?1 OR effective_url = ?1 ORDER BY created_at DESC LIMIT 1;";
    auto stmt_res = db_.Prepare(sql);
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    (void)stmt_res.Value().BindText(1, url);
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    if (!step_res.Value()) {
        return std::optional<rdm::downloads::DownloadItem>(std::nullopt);
    }

    auto item = ReadDownloadRow(stmt_res.Value());
    auto seg_res = LoadSegmentsUnlocked(item.id);
    if (!seg_res) {
        return seg_res.GetError();
    }
    item.segments = std::move(seg_res.Value());
    return std::optional<rdm::downloads::DownloadItem>(std::move(item));
}

rdm::core::Result<std::vector<rdm::downloads::DownloadItem>> DownloadRepository::ListAll() {
    return Query();
}

rdm::core::Result<std::vector<rdm::downloads::DownloadItem>> DownloadRepository::Query(
    std::string_view search_text,
    std::optional<rdm::downloads::DownloadStatus> status_filter,
    std::optional<rdm::downloads::FileCategory> category_filter) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    const std::string sql =
        std::string(kSelectDownloadCols) + " ORDER BY created_at DESC;";
    auto stmt_res = db_.Prepare(sql);
    if (!stmt_res) {
        return stmt_res.GetError();
    }

    const std::string lower_query = ToLowerAscii(search_text);
    std::vector<rdm::downloads::DownloadItem> items;

    while (true) {
        auto step_res = stmt_res.Value().Step();
        if (!step_res) {
            return step_res.GetError();
        }
        if (!step_res.Value()) {
            break;
        }
        auto item = ReadDownloadRow(stmt_res.Value());

        if (status_filter.has_value() && item.status != *status_filter) {
            continue;
        }
        if (category_filter.has_value() && item.category != *category_filter) {
            continue;
        }
        if (!lower_query.empty()) {
            const bool match_name =
                ToLowerAscii(item.filename).find(lower_query) != std::string::npos;
            const bool match_url =
                ToLowerAscii(item.url).find(lower_query) != std::string::npos;
            if (!match_name && !match_url) {
                continue;
            }
        }
        items.push_back(std::move(item));
    }

    for (auto& item : items) {
        auto seg_res = LoadSegmentsUnlocked(item.id);
        if (!seg_res) {
            return seg_res.GetError();
        }
        item.segments = std::move(seg_res.Value());
    }

    return items;
}

rdm::core::Result<void> DownloadRepository::DeleteDownload(std::string_view id) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare("DELETE FROM downloads WHERE id = ?1;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    (void)stmt_res.Value().BindText(1, id);
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<int> DownloadRepository::ClearCompleted() {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare("DELETE FROM downloads WHERE status = ?1;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    (void)stmt_res.Value().BindInt(
        1, static_cast<int>(rdm::downloads::DownloadStatus::Completed));
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    return db_.LastChangesCount();
}

rdm::core::Result<DownloadStatistics> DownloadRepository::GetStatistics() {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare(
        "SELECT status, COUNT(*), COALESCE(SUM(downloaded_bytes), 0) "
        "FROM downloads GROUP BY status;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }

    DownloadStatistics stats;
    while (true) {
        auto step_res = stmt_res.Value().Step();
        if (!step_res) {
            return step_res.GetError();
        }
        if (!step_res.Value()) {
            break;
        }
        const auto st = static_cast<rdm::downloads::DownloadStatus>(stmt_res.Value().ColumnInt(0));
        const std::int64_t cnt = stmt_res.Value().ColumnInt64(1);
        const std::uint64_t bytes =
            static_cast<std::uint64_t>(std::max<std::int64_t>(0, stmt_res.Value().ColumnInt64(2)));
        stats.total_count += cnt;
        switch (st) {
            case rdm::downloads::DownloadStatus::Completed:
                stats.completed_count += cnt;
                stats.total_bytes_completed += bytes;
                break;
            case rdm::downloads::DownloadStatus::Probing:
            case rdm::downloads::DownloadStatus::Downloading:
            case rdm::downloads::DownloadStatus::Verifying:
                stats.active_count += cnt;
                break;
            case rdm::downloads::DownloadStatus::Queued:
                stats.queued_count += cnt;
                break;
            case rdm::downloads::DownloadStatus::Paused:
                stats.paused_count += cnt;
                break;
            case rdm::downloads::DownloadStatus::Failed:
                stats.failed_count += cnt;
                break;
            default:
                break;
        }
    }
    return stats;
}

rdm::core::Result<void> DownloadRepository::ExportHistoryJson(
    const std::filesystem::path& file_path) {
    auto list_res = ListAll();
    if (!list_res) {
        return list_res.GetError();
    }

    rdm::core::JsonArray arr;
    arr.reserve(list_res.Value().size());
    for (const auto& item : list_res.Value()) {
        arr.emplace_back(item.ToJson());
    }

    rdm::core::JsonObject root;
    root.emplace("schema", rdm::core::JsonValue("rdm-history-v1"));
    root.emplace("downloads", rdm::core::JsonValue(std::move(arr)));

    const std::filesystem::path tmp_path = file_path.string() + ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to open export path: " + tmp_path.string()};
        }
        const std::string text = rdm::core::JsonValue(std::move(root)).Dump(2) + "\n";
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out.good()) {
            return rdm::core::Error{rdm::core::ErrorCode::IoError, "Write failed during history export."};
        }
    }
    return rdm::platform::AtomicReplaceFile(tmp_path, file_path);
}

rdm::core::Result<int> DownloadRepository::ImportHistoryJson(
    const std::filesystem::path& file_path) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in.is_open()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Failed to open backup file: " + file_path.string()};
    }
    std::ostringstream oss;
    oss << in.rdbuf();

    auto parsed = rdm::core::JsonValue::Parse(oss.str());
    if (!parsed) {
        return parsed.GetError();
    }

    const auto* arr_ptr = parsed.Value().Find("downloads");
    if (arr_ptr == nullptr || !arr_ptr->IsArray()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "Backup JSON missing 'downloads' array."};
    }

    int count = 0;
    for (const auto& entry : arr_ptr->AsArray()) {
        auto item_res = rdm::downloads::DownloadItem::FromJson(entry);
        if (item_res && !item_res.Value().id.empty() && !item_res.Value().url.empty()) {
            auto up = UpsertDownload(item_res.Value());
            if (up) {
                ++count;
            }
        }
    }
    return count;
}

rdm::core::Result<void> DownloadRepository::UpsertSchedule(const ScheduleRecord& schedule) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare(
        "INSERT INTO schedules (id, name, action, target_id, trigger_at, repeat_interval_seconds, enabled, last_run_at) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8) "
        "ON CONFLICT(id) DO UPDATE SET "
        "  name=excluded.name, action=excluded.action, target_id=excluded.target_id,"
        "  trigger_at=excluded.trigger_at, repeat_interval_seconds=excluded.repeat_interval_seconds,"
        "  enabled=excluded.enabled, last_run_at=excluded.last_run_at;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    auto& st = stmt_res.Value();
    (void)st.BindText(1, schedule.id);
    (void)st.BindText(2, schedule.name);
    (void)st.BindText(3, schedule.action);
    (void)st.BindText(4, schedule.target_id);
    (void)st.BindInt64(5, schedule.trigger_at);
    (void)st.BindInt64(6, schedule.repeat_interval_seconds);
    (void)st.BindInt(7, schedule.enabled ? 1 : 0);
    (void)st.BindInt64(8, schedule.last_run_at);
    auto step_res = st.Step();
    if (!step_res) {
        return step_res.GetError();
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<std::vector<ScheduleRecord>> DownloadRepository::ListSchedules() {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare(
        "SELECT id, name, action, target_id, trigger_at, repeat_interval_seconds, enabled, last_run_at "
        "FROM schedules ORDER BY trigger_at ASC;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    std::vector<ScheduleRecord> out;
    while (true) {
        auto step_res = stmt_res.Value().Step();
        if (!step_res) {
            return step_res.GetError();
        }
        if (!step_res.Value()) {
            break;
        }
        ScheduleRecord rec;
        rec.id = stmt_res.Value().ColumnText(0);
        rec.name = stmt_res.Value().ColumnText(1);
        rec.action = stmt_res.Value().ColumnText(2);
        rec.target_id = stmt_res.Value().ColumnText(3);
        rec.trigger_at = stmt_res.Value().ColumnInt64(4);
        rec.repeat_interval_seconds = stmt_res.Value().ColumnInt64(5);
        rec.enabled = stmt_res.Value().ColumnInt(6) != 0;
        rec.last_run_at = stmt_res.Value().ColumnInt64(7);
        out.push_back(std::move(rec));
    }
    return out;
}

rdm::core::Result<void> DownloadRepository::DeleteSchedule(std::string_view id) {
    std::lock_guard<std::mutex> lock(db_.Mutex());
    auto stmt_res = db_.Prepare("DELETE FROM schedules WHERE id = ?1;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    (void)stmt_res.Value().BindText(1, id);
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    return rdm::core::Result<void>::Ok();
}

}  // namespace rdm::database
