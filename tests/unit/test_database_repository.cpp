#include "rdm/core/uuid.hpp"
#include "rdm/database/database_connection.hpp"
#include "rdm/database/download_repository.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

TEST(DatabaseRepositoryTest, UpsertQuerySearchExportAndImport) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_db_unit_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    rdm::database::DatabaseConnection db;
    ASSERT_TRUE(db.Open(dir / "rdm.sqlite").HasValue());
    rdm::database::DownloadRepository repo(db);

    rdm::downloads::DownloadItem item1;
    item1.id = rdm::core::GenerateUuidV4();
    item1.url = "https://example.com/debian.iso";
    item1.destination_dir = dir;
    item1.filename = "debian.iso";
    item1.category = rdm::downloads::FileCategory::Programs;
    item1.total_bytes = 2048;
    item1.downloaded_bytes = 2048;
    item1.status = rdm::downloads::DownloadStatus::Completed;
    item1.created_at = 100;

    rdm::downloads::DownloadSegment seg;
    seg.index = 0;
    seg.start_offset = 0;
    seg.current_offset = 2048;
    seg.end_offset = 2047;
    seg.state = rdm::downloads::SegmentState::Completed;
    item1.segments.push_back(seg);

    ASSERT_TRUE(repo.UpsertDownload(item1).HasValue());

    auto fetched = repo.GetById(item1.id);
    ASSERT_TRUE(fetched.HasValue());
    ASSERT_TRUE(fetched.Value().has_value());
    EXPECT_EQ(fetched.Value()->filename, "debian.iso");
    ASSERT_EQ(fetched.Value()->segments.size(), 1U);

    auto by_url = repo.FindByUrl("https://example.com/debian.iso");
    ASSERT_TRUE(by_url.HasValue());
    ASSERT_TRUE(by_url.Value().has_value());
    EXPECT_EQ(by_url.Value()->id, item1.id);

    auto search = repo.Query("debian", rdm::downloads::DownloadStatus::Completed,
                             rdm::downloads::FileCategory::Programs);
    ASSERT_TRUE(search.HasValue());
    EXPECT_EQ(search.Value().size(), 1U);

    const std::filesystem::path backup = dir / "history.json";
    ASSERT_TRUE(repo.ExportHistoryJson(backup).HasValue());
    EXPECT_EQ(repo.ClearCompleted().Value(), 1);
    EXPECT_TRUE(repo.ListAll().Value().empty());

    const auto imported = repo.ImportHistoryJson(backup);
    ASSERT_TRUE(imported.HasValue());
    EXPECT_EQ(imported.Value(), 1);
    EXPECT_EQ(repo.ListAll().Value().size(), 1U);

    db.Close();
    std::filesystem::remove_all(dir, ec);
}

}  // namespace
