#include "rdm/database/database_connection.hpp"

#include <sqlite3.h>

#include <utility>

namespace rdm::database {

namespace {

rdm::core::Error SqliteErr(sqlite3* db, const std::string& context) {
    const char* msg = (db != nullptr) ? sqlite3_errmsg(db) : "null sqlite3 handle";
    return rdm::core::Error{
        rdm::core::ErrorCode::DatabaseError,
        context + ": " + (msg != nullptr ? msg : "unknown error")};
}

}  // namespace

SqliteStatement::SqliteStatement(sqlite3* db, std::string_view sql) : db_(db) {
    if (db_ != nullptr) {
        if (sqlite3_prepare_v2(
                db_, sql.data(), static_cast<int>(sql.size()), &stmt_, nullptr) != SQLITE_OK) {
            stmt_ = nullptr;
        }
    }
}

SqliteStatement::~SqliteStatement() {
    if (stmt_ != nullptr) {
        sqlite3_finalize(stmt_);
        stmt_ = nullptr;
    }
}

SqliteStatement::SqliteStatement(SqliteStatement&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)),
      stmt_(std::exchange(other.stmt_, nullptr)) {}

SqliteStatement& SqliteStatement::operator=(SqliteStatement&& other) noexcept {
    if (this != &other) {
        if (stmt_ != nullptr) {
            sqlite3_finalize(stmt_);
        }
        db_ = std::exchange(other.db_, nullptr);
        stmt_ = std::exchange(other.stmt_, nullptr);
    }
    return *this;
}

rdm::core::Result<void> SqliteStatement::BindText(int index, std::string_view value) {
    if (stmt_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Invalid SQLite statement."};
    }
    const int rc = sqlite3_bind_text(
        stmt_, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        return SqliteErr(db_, "sqlite3_bind_text");
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> SqliteStatement::BindInt64(int index, std::int64_t value) {
    if (stmt_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Invalid SQLite statement."};
    }
    const int rc = sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value));
    if (rc != SQLITE_OK) {
        return SqliteErr(db_, "sqlite3_bind_int64");
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> SqliteStatement::BindInt(int index, int value) {
    if (stmt_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Invalid SQLite statement."};
    }
    const int rc = sqlite3_bind_int(stmt_, index, value);
    if (rc != SQLITE_OK) {
        return SqliteErr(db_, "sqlite3_bind_int");
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> SqliteStatement::BindNull(int index) {
    if (stmt_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Invalid SQLite statement."};
    }
    const int rc = sqlite3_bind_null(stmt_, index);
    if (rc != SQLITE_OK) {
        return SqliteErr(db_, "sqlite3_bind_null");
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<bool> SqliteStatement::Step() {
    if (stmt_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Invalid SQLite statement."};
    }
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return true;
    }
    if (rc == SQLITE_DONE) {
        return false;
    }
    return SqliteErr(db_, "sqlite3_step");
}

std::string SqliteStatement::ColumnText(int col) const {
    if (stmt_ == nullptr) {
        return {};
    }
    const unsigned char* raw = sqlite3_column_text(stmt_, col);
    if (raw == nullptr) {
        return {};
    }
    const int len = sqlite3_column_bytes(stmt_, col);
    return std::string(reinterpret_cast<const char*>(raw), static_cast<std::size_t>(len));
}

std::int64_t SqliteStatement::ColumnInt64(int col) const noexcept {
    return (stmt_ != nullptr) ? static_cast<std::int64_t>(sqlite3_column_int64(stmt_, col)) : 0;
}

int SqliteStatement::ColumnInt(int col) const noexcept {
    return (stmt_ != nullptr) ? sqlite3_column_int(stmt_, col) : 0;
}

DatabaseConnection::~DatabaseConnection() {
    Close();
}

rdm::core::Result<void> DatabaseConnection::Open(const std::filesystem::path& db_path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ != nullptr) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }

    if (db_path != ":memory:" && db_path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(db_path.parent_path(), ec);
        if (ec) {
            return rdm::core::Error{
                rdm::core::ErrorCode::DatabaseError,
                "Failed to create database directory: " + ec.message()};
        }
    }

    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const std::string path_str = db_path.string();
    if (sqlite3_open_v2(path_str.c_str(), &db_, flags, nullptr) != SQLITE_OK) {
        const auto err = SqliteErr(db_, "sqlite3_open_v2");
        if (db_ != nullptr) {
            sqlite3_close_v2(db_);
            db_ = nullptr;
        }
        return err;
    }

    const char* pragmas =
        "PRAGMA journal_mode = WAL;"
        "PRAGMA synchronous = NORMAL;"
        "PRAGMA foreign_keys = ON;"
        "PRAGMA busy_timeout = 5000;";
    char* errmsg = nullptr;
    if (sqlite3_exec(db_, pragmas, nullptr, nullptr, &errmsg) != SQLITE_OK) {
        std::string msg = (errmsg != nullptr) ? errmsg : "pragma failure";
        sqlite3_free(errmsg);
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, msg};
    }

    return ApplyMigrations();
}

void DatabaseConnection::Close() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (db_ != nullptr) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

rdm::core::Result<void> DatabaseConnection::Execute(std::string_view sql) {
    if (db_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Database not open."};
    }
    char* errmsg = nullptr;
    const std::string copy(sql);
    if (sqlite3_exec(db_, copy.c_str(), nullptr, nullptr, &errmsg) != SQLITE_OK) {
        std::string msg = (errmsg != nullptr) ? errmsg : "sqlite3_exec error";
        sqlite3_free(errmsg);
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, msg};
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<SqliteStatement> DatabaseConnection::Prepare(std::string_view sql) {
    if (db_ == nullptr) {
        return rdm::core::Error{rdm::core::ErrorCode::DatabaseError, "Database not open."};
    }
    SqliteStatement stmt(db_, sql);
    if (!stmt.IsValid()) {
        return SqliteErr(db_, "sqlite3_prepare_v2");
    }
    return stmt;
}

int DatabaseConnection::LastChangesCount() const noexcept {
    return (db_ != nullptr) ? sqlite3_changes(db_) : 0;
}

rdm::core::Result<void> DatabaseConnection::RunInTransaction(
    const std::function<rdm::core::Result<void>()>& fn) {
    auto begin_res = Execute("BEGIN IMMEDIATE;");
    if (!begin_res) {
        return begin_res.GetError();
    }
    auto body_res = fn();
    if (!body_res) {
        (void)Execute("ROLLBACK;");
        return body_res.GetError();
    }
    return Execute("COMMIT;");
}

rdm::core::Result<void> DatabaseConnection::ApplyMigrations() {
    auto mig_table_res = Execute(
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "  version INTEGER PRIMARY KEY,"
        "  applied_at TEXT NOT NULL"
        ");");
    if (!mig_table_res) {
        return mig_table_res.GetError();
    }

    auto stmt_res = Prepare("SELECT COALESCE(MAX(version), 0) FROM schema_migrations;");
    if (!stmt_res) {
        return stmt_res.GetError();
    }
    auto step_res = stmt_res.Value().Step();
    if (!step_res) {
        return step_res.GetError();
    }
    const int current_version = step_res.Value() ? stmt_res.Value().ColumnInt(0) : 0;

    if (current_version < 1) {
        const char* v1_sql = R"SQL(
            CREATE TABLE IF NOT EXISTS downloads (
                id TEXT PRIMARY KEY,
                url TEXT NOT NULL,
                effective_url TEXT NOT NULL DEFAULT '',
                destination_dir TEXT NOT NULL,
                filename TEXT NOT NULL,
                part_path TEXT NOT NULL DEFAULT '',
                category TEXT NOT NULL DEFAULT 'other',
                mime_type TEXT NOT NULL DEFAULT '',
                etag TEXT NOT NULL DEFAULT '',
                last_modified TEXT NOT NULL DEFAULT '',
                expected_sha256 TEXT NOT NULL DEFAULT '',
                actual_sha256 TEXT NOT NULL DEFAULT '',
                total_bytes INTEGER NOT NULL DEFAULT -1,
                downloaded_bytes INTEGER NOT NULL DEFAULT 0,
                status INTEGER NOT NULL DEFAULT 0,
                supports_ranges INTEGER NOT NULL DEFAULT 0,
                max_connections INTEGER NOT NULL DEFAULT 8,
                speed_limit_bps INTEGER NOT NULL DEFAULT 0,
                priority INTEGER NOT NULL DEFAULT 0,
                error_code INTEGER NOT NULL DEFAULT 0,
                error_message TEXT NOT NULL DEFAULT '',
                retry_count INTEGER NOT NULL DEFAULT 0,
                created_at INTEGER NOT NULL DEFAULT 0,
                updated_at INTEGER NOT NULL DEFAULT 0,
                completed_at INTEGER NOT NULL DEFAULT 0
            );
            CREATE INDEX IF NOT EXISTS idx_downloads_status ON downloads(status);
            CREATE INDEX IF NOT EXISTS idx_downloads_category ON downloads(category);
            CREATE INDEX IF NOT EXISTS idx_downloads_created ON downloads(created_at);

            CREATE TABLE IF NOT EXISTS download_segments (
                download_id TEXT NOT NULL REFERENCES downloads(id) ON DELETE CASCADE,
                segment_index INTEGER NOT NULL,
                start_offset INTEGER NOT NULL,
                current_offset INTEGER NOT NULL,
                end_offset INTEGER NOT NULL,
                state INTEGER NOT NULL,
                PRIMARY KEY (download_id, segment_index)
            );

            CREATE TABLE IF NOT EXISTS schedules (
                id TEXT PRIMARY KEY,
                name TEXT NOT NULL,
                action TEXT NOT NULL,
                target_id TEXT NOT NULL DEFAULT '',
                trigger_at INTEGER NOT NULL,
                repeat_interval_seconds INTEGER NOT NULL DEFAULT 0,
                enabled INTEGER NOT NULL DEFAULT 1,
                last_run_at INTEGER NOT NULL DEFAULT 0
            );

            CREATE TABLE IF NOT EXISTS settings (
                key TEXT PRIMARY KEY,
                value TEXT NOT NULL
            );

            CREATE TABLE IF NOT EXISTS media_metadata (
                download_id TEXT PRIMARY KEY REFERENCES downloads(id) ON DELETE CASCADE,
                container_format TEXT NOT NULL DEFAULT '',
                video_codec TEXT NOT NULL DEFAULT '',
                audio_codec TEXT NOT NULL DEFAULT '',
                duration_ms INTEGER NOT NULL DEFAULT 0,
                width INTEGER NOT NULL DEFAULT 0,
                height INTEGER NOT NULL DEFAULT 0,
                source_type TEXT NOT NULL DEFAULT 'direct'
            );

            INSERT INTO schema_migrations (version, applied_at)
            VALUES (1, datetime('now'));
        )SQL";

        auto tx_res = RunInTransaction([&]() { return Execute(v1_sql); });
        if (!tx_res) {
            return tx_res.GetError();
        }
    }

    return rdm::core::Result<void>::Ok();
}

}  // namespace rdm::database
