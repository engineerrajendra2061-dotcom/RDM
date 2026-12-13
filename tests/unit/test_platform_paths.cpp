#include "rdm/platform/paths.hpp"

#include <gtest/gtest.h>

namespace {

TEST(PlatformPathsTest, ResolvesNonEmptyStandardDirectories) {
    const auto dirs = rdm::platform::GetAppDirectories();
    EXPECT_FALSE(dirs.config_dir.empty());
    EXPECT_FALSE(dirs.data_dir.empty());
    EXPECT_FALSE(dirs.cache_dir.empty());
    EXPECT_FALSE(dirs.downloads_dir.empty());
}

}  // namespace
