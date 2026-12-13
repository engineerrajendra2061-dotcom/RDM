#include "rdm/downloads/meta_storage.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using rdm::downloads::MetaStorage;
using rdm::downloads::DownloadItem;
using rdm::downloads::DownloadSegment;
using rdm::downloads::SegmentState;
using rdm::downloads::DownloadStatus;

TEST(MetaStorageTest, RoundTripsDownloadMetadata) {
    const std::filesystem::path temp_dir = std::filesystem::temp_directory_path() / "rdm_meta_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::filesystem::create_directories(temp_dir, ec);

    const std::filesystem::path part_path = temp_dir / "large_file.iso.rdm.part";

    DownloadItem item;
    item.id = "test-uuid-1234";
    item.url = "https://example.com/large_file.iso";
    item.filename = "large_file.iso";
    item.destination_dir = temp_dir;
    item.part_path = part_path;
    item.total_bytes = 1048576;
    item.downloaded_bytes = 524288;
    item.status = DownloadStatus::Downloading;
    item.supports_ranges = true;
    item.etag = "\"12345\"";

    DownloadSegment seg0;
    seg0.index = 0;
    seg0.start_offset = 0;
    seg0.current_offset = 524288;
    seg0.end_offset = 524287;
    seg0.state = SegmentState::Completed;
    item.segments.push_back(seg0);

    DownloadSegment seg1;
    seg1.index = 1;
    seg1.start_offset = 524288;
    seg1.current_offset = 524288;
    seg1.end_offset = 1048575;
    seg1.state = SegmentState::Downloading;
    item.segments.push_back(seg1);

    ASSERT_TRUE(MetaStorage::SaveMeta(part_path, item).HasValue());
    EXPECT_TRUE(MetaStorage::HasMeta(part_path));

    auto loaded_res = MetaStorage::LoadMeta(part_path);
    ASSERT_TRUE(loaded_res.HasValue());

    const auto& loaded = loaded_res.Value();
    EXPECT_EQ(loaded.id, item.id);
    EXPECT_EQ(loaded.url, item.url);
    EXPECT_EQ(loaded.total_bytes, 1048576);
    EXPECT_EQ(loaded.etag, "\"12345\"");
    ASSERT_EQ(loaded.segments.size(), 2U);
    EXPECT_EQ(loaded.segments[0].current_offset, 524288ULL);
    EXPECT_EQ(loaded.segments[0].state, SegmentState::Completed);
    EXPECT_EQ(loaded.segments[1].state, SegmentState::Downloading);

    ASSERT_TRUE(MetaStorage::RemoveMeta(part_path).HasValue());
    EXPECT_FALSE(MetaStorage::HasMeta(part_path));

    std::filesystem::remove_all(temp_dir, ec);
}

}  // namespace
