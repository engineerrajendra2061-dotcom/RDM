#pragma once

#include "rdm/core/result.hpp"

#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

namespace rdm::database {

class SqliteStatement {
public:
    SqliteStatement() = default;
    SqliteStatement(sqlite3* db, std::string_view sql);
    ~SqliteStatement();

    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;
    SqliteStatement(SqliteStatement&& other) noexcept;
    SqliteStatement& operator=(SqliteStatement&& other) noexcept;

    [[nodiscard]] bool IsValid() const noexcept { return stmt_ != nullptr; }
    [[nodiscard]] sqlite3_stmt* Raw() const noexcept { return stmt_; }

    rdm::core::Result<void> BindText(int index, std::string_view value);
    rdm::core::Result<void> BindInt64(int index, std::int64_t value);
    rdm::core::Result<void> BindInt(int index, int value);
    rdm::core::Result<void> BindNull(int index);

    // Returns true if SQLITE_ROW, false if SQLITE_DONE
    [[nodiscard]] rdm::core::Result<bool> Step();

    [[nodiscard]] std::string ColumnText(int col) const;
    [[nodiscard]] std::int64_t ColumnInt64(int col) const noexcept;
    [[nodiscard]] int ColumnInt(int col) const noexcept;

private:
    sqlite3* db_{nullptr};
    sqlite3_stmt* stmt_{nullptr};
};

class DatabaseConnection {
public:
    DatabaseConnection() = default;
    ~DatabaseConnection();

    DatabaseConnection(const DatabaseConnection&) = delete;
    DatabaseConnection& operator=(const DatabaseConnection&) = delete;

    [[nodiscard]] rdm::core::Result<void> Open(const std::filesystem::path& db_path);
    void Close() noexcept;
    [[nodiscard]] bool IsOpen() const noexcept { return db_ != nullptr; }

    [[nodiscard]] rdm::core::Result<void> Execute(std::string_view sql);
    [[nodiscard]] rdm::core::Result<SqliteStatement> Prepare(std::string_view sql);
    [[nodiscard]] rdm::core::Result<void> RunInTransaction(
        const std::function<rdm::core::Result<void>()>& fn);

    [[nodiscard]] std::mutex& Mutex() noexcept { return mutex_; }
    [[nodiscard]] sqlite3* Raw() const noexcept { return db_; }
    [[nodiscard]] int LastChangesCount() const noexcept;

private:
    [[nodiscard]] rdm::core::Result<void> ApplyMigrations();

    mutable std::mutex mutex_;
    sqlite3* db_{nullptr};
};

}  // namespace rdm::database
