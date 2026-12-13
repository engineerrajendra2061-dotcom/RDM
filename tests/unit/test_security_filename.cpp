#include "rdm/security/filename_sanitizer.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

TEST(SecurityFilenameTest, StripsTraversalAndDangerousChars) {
    EXPECT_EQ(rdm::security::SanitizeFilename("../../etc/passwd"), "passwd");
    EXPECT_EQ(rdm::security::SanitizeFilename("C:\\Windows\\System32\\evil?.exe"), "evil_.exe");
    EXPECT_EQ(rdm::security::SanitizeFilename("..."), "download.bin");
    EXPECT_EQ(rdm::security::SanitizeFilename(""), "download.bin");
}

TEST(SecurityFilenameTest, ProtectsWindowsReservedNames) {
    EXPECT_EQ(rdm::security::SanitizeFilename("CON"), "_CON");
    EXPECT_EQ(rdm::security::SanitizeFilename("nul.txt"), "_nul.txt");
    EXPECT_EQ(rdm::security::SanitizeFilename("com1.tar.gz"), "_com1.tar.gz");
}

TEST(SecurityFilenameTest, ConfinesPathInsideDestinationDirectory) {
    const std::filesystem::path base = std::filesystem::temp_directory_path() / "rdm_dest_test";
    const auto ok_res = rdm::security::ResolveConfinedPath(base, "archive.tar.zst");
    ASSERT_TRUE(ok_res.HasValue());
    EXPECT_EQ(ok_res.Value().filename(), "archive.tar.zst");
    EXPECT_EQ(ok_res.Value().parent_path(), base.lexically_normal());

    const auto traversal_res = rdm::security::ResolveConfinedPath(base, "../../../escape.bin");
    ASSERT_TRUE(traversal_res.HasValue());
    EXPECT_EQ(traversal_res.Value().parent_path(), base.lexically_normal());
    EXPECT_EQ(traversal_res.Value().filename(), "escape.bin");
}

}  // namespace
