#include "rdm/core/formatting.hpp"

#include <gtest/gtest.h>

namespace {

TEST(CoreFormattingTest, FormatsByteUnits) {
    EXPECT_EQ(rdm::core::FormatBytes(0), "0 B");
    EXPECT_EQ(rdm::core::FormatBytes(512), "512 B");
    EXPECT_EQ(rdm::core::FormatBytes(1024), "1.00 KiB");
    EXPECT_EQ(rdm::core::FormatBytes(1024ULL * 1024ULL), "1.00 MiB");
    EXPECT_EQ(rdm::core::FormatBytes(150ULL * 1024ULL * 1024ULL), "150.0 MiB");
}

TEST(CoreFormattingTest, FormatsSpeed) {
    EXPECT_EQ(rdm::core::FormatSpeed(0.0), "0 B/s");
    EXPECT_EQ(rdm::core::FormatSpeed(-10.0), "0 B/s");
    EXPECT_EQ(rdm::core::FormatSpeed(2048.0), "2.00 KiB/s");
}

TEST(CoreFormattingTest, FormatsDuration) {
    EXPECT_EQ(rdm::core::FormatDuration(-1), "--");
    EXPECT_EQ(rdm::core::FormatDuration(0), "0:00");
    EXPECT_EQ(rdm::core::FormatDuration(65), "1:05");
    EXPECT_EQ(rdm::core::FormatDuration(3661), "1:01:01");
}

}  // namespace
