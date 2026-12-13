#include "rdm/downloads/destination_resolver.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace {

using rdm::downloads::DestinationResolver;
using rdm::downloads::FileCategory;
using rdm::core::AppSettings;
using rdm::core::OverwritePolicy;

TEST(DestinationResolverTest, ResolvesCategoryDirectoriesAndSubfolders) {
    const std::filesystem::path temp_base = std::filesystem::temp_directory_path() / "rdm_dest_test_1";
    std::error_code ec;
    std::filesystem::remove_all(temp_base, ec);

    AppSettings settings;
    settings.default_download_dir = temp_base.string();
    settings.organize_by_category = true;

    auto dir_res = DestinationResolver::ResolveTargetDirectory(settings, FileCategory::Videos);
    ASSERT_TRUE(dir_res.HasValue());
    EXPECT_EQ(dir_res.Value().filename(), "Videos");
    EXPECT_TRUE(std::filesystem::exists(dir_res.Value()));

    std::filesystem::remove_all(temp_base, ec);
}

TEST(DestinationResolverTest, AutoRenamesOnCollision) {
    const std::filesystem::path temp_base = std::filesystem::temp_directory_path() / "rdm_dest_test_2";
    std::error_code ec;
    std::filesystem::remove_all(temp_base, ec);
    std::filesystem::create_directories(temp_base, ec);

    AppSettings settings;
    settings.default_download_dir = temp_base.string();
    settings.organize_by_category = false;

    // Create existing files
    {
        std::ofstream(temp_base / "archive.tar.gz") << "1";
        std::ofstream(temp_base / "archive (1).tar.gz") << "2";
    }

    auto res = DestinationResolver::ResolveDestination(
        settings,
        "archive.tar.gz",
        FileCategory::Archives,
        temp_base,
        OverwritePolicy::AutoRename);

    ASSERT_TRUE(res.HasValue());
    EXPECT_EQ(res.Value().filename, "archive (2).tar.gz");
    EXPECT_EQ(res.Value().final_path.filename(), "archive (2).tar.gz");
    EXPECT_EQ(res.Value().part_path.filename(), "archive (2).tar.gz.rdm.part");

    std::filesystem::remove_all(temp_base, ec);
}

TEST(DestinationResolverTest, HandlesSkipPolicy) {
    const std::filesystem::path temp_base = std::filesystem::temp_directory_path() / "rdm_dest_test_3";
    std::error_code ec;
    std::filesystem::remove_all(temp_base, ec);
    std::filesystem::create_directories(temp_base, ec);

    AppSettings settings;
    settings.default_download_dir = temp_base.string();
    settings.organize_by_category = false;

    std::ofstream(temp_base / "report.pdf") << "content";

    auto res = DestinationResolver::ResolveDestination(
        settings,
        "report.pdf",
        FileCategory::Documents,
        temp_base,
        OverwritePolicy::Skip);

    ASSERT_TRUE(res.HasValue());
    EXPECT_TRUE(res.Value().should_skip);

    std::filesystem::remove_all(temp_base, ec);
}

}  // namespace
