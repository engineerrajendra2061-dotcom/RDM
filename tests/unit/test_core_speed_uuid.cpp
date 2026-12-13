#include "rdm/core/speed_meter.hpp"
#include "rdm/core/uuid.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <set>

namespace {

TEST(CoreUuidTest, GeneratesUniqueValidUuidV4) {
    std::set<std::string> seen;
    for (int i = 0; i < 64; ++i) {
        const std::string id = rdm::core::GenerateUuidV4();
        ASSERT_EQ(id.size(), 36U);
        EXPECT_EQ(id[8], '-');
        EXPECT_EQ(id[13], '-');
        EXPECT_EQ(id[14], '4');
        EXPECT_EQ(id[18], '-');
        EXPECT_TRUE(id[19] == '8' || id[19] == '9' || id[19] == 'a' || id[19] == 'b');
        EXPECT_EQ(id[23], '-');
        EXPECT_TRUE(seen.insert(id).second);
    }
}

TEST(CoreSpeedMeterTest, ComputesSpeedAndEta) {
    rdm::core::SpeedMeter meter(1.0);
    const auto t0 = std::chrono::steady_clock::now();
    meter.RecordBytes(0, t0);
    meter.RecordBytes(1024ULL * 1024ULL, t0 + std::chrono::milliseconds(1000));

    EXPECT_NEAR(meter.BytesPerSecond(), 1048576.0, 1024.0);
    EXPECT_EQ(meter.EstimateRemainingSeconds(2097152ULL), 2);
    EXPECT_EQ(meter.EstimateRemainingSeconds(0), 0);
}

}  // namespace
