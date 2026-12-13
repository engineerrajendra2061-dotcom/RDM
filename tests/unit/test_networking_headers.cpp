#include "rdm/networking/curl_global.hpp"
#include "rdm/networking/http_headers.hpp"
#include "rdm/networking/rate_limiter.hpp"

#include <gtest/gtest.h>

#include <chrono>

namespace {

TEST(NetworkingHeadersTest, ParsesContentDispositionFilenames) {
    EXPECT_EQ(
        rdm::networking::ParseContentDispositionFilename(
            "attachment; filename=\"Ubuntu 24.04.iso\""),
        "Ubuntu 24.04.iso");

    EXPECT_EQ(
        rdm::networking::ParseContentDispositionFilename(
            "attachment; filename=\"fallback.bin\"; filename*=UTF-8''my%20report%20%281%29.pdf"),
        "my report (1).pdf");

    EXPECT_EQ(
        rdm::networking::ParseContentDispositionFilename(
            "attachment; filename=\"../../etc/evil.sh\""),
        "evil.sh");

    EXPECT_FALSE(
        rdm::networking::ParseContentDispositionFilename("inline").has_value());
}

TEST(NetworkingHeadersTest, ParsesContentRangeHeader) {
    const auto full = rdm::networking::ParseContentRange("bytes 0-1023/4096");
    ASSERT_TRUE(full.has_value());
    EXPECT_EQ(full->start, 0ULL);
    EXPECT_EQ(full->end, 1023ULL);
    EXPECT_EQ(full->total_size, 4096ULL);

    const auto star_total = rdm::networking::ParseContentRange("bytes 100-199/*");
    ASSERT_TRUE(star_total.has_value());
    EXPECT_EQ(star_total->start, 100ULL);
    EXPECT_EQ(star_total->end, 199ULL);
    EXPECT_FALSE(star_total->total_size.has_value());

    const auto star_range = rdm::networking::ParseContentRange("bytes */2048");
    ASSERT_TRUE(star_range.has_value());
    EXPECT_FALSE(star_range->start.has_value());
    EXPECT_EQ(star_range->total_size, 2048ULL);

    EXPECT_FALSE(rdm::networking::ParseContentRange("items 0-5/10").has_value());
}

TEST(NetworkingHeadersTest, NormalizesMimeTypes) {
    EXPECT_EQ(rdm::networking::NormalizeMimeType("Application/JSON; charset=utf-8"),
              "application/json");
    EXPECT_EQ(rdm::networking::NormalizeMimeType("  video/mp4 "), "video/mp4");
}

TEST(NetworkingRateLimiterTest, ReportsCapabilitiesAndThrottles) {
    const auto caps = rdm::networking::CurlGlobalGuard::Instance().Capabilities();
    EXPECT_FALSE(caps.version.empty());
    EXPECT_TRUE(caps.supports_ssl);

    rdm::networking::TokenBucketLimiter limiter(0);
    const auto t0 = std::chrono::steady_clock::now();
    limiter.Throttle(65536);
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0);
    EXPECT_LT(elapsed.count(), 100);
}

}  // namespace
