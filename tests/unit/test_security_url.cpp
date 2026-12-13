#include "rdm/security/url_validator.hpp"

#include <gtest/gtest.h>

namespace {

TEST(SecurityUrlTest, AcceptsValidHttpAndHttpsUrls) {
    const auto res = rdm::security::ValidateAndParseUrl(
        "  HTTPS://cdn.example.com:8443/releases/my%20app.AppImage?token=1#frag  ");
    ASSERT_TRUE(res.HasValue());
    EXPECT_EQ(res.Value().scheme, "https");
    EXPECT_EQ(res.Value().host, "cdn.example.com");
    ASSERT_TRUE(res.Value().port.has_value());
    EXPECT_EQ(*res.Value().port, 8443);
    EXPECT_EQ(res.Value().path, "/releases/my%20app.AppImage");
    EXPECT_EQ(res.Value().query, "token=1");
    EXPECT_EQ(res.Value().suggested_filename, "my app.AppImage");
}

TEST(SecurityUrlTest, AcceptsIpv6LiteralHost) {
    const auto res = rdm::security::ValidateAndParseUrl("http://[::1]:8080/payload.bin");
    ASSERT_TRUE(res.HasValue());
    EXPECT_EQ(res.Value().host, "::1");
    ASSERT_TRUE(res.Value().port.has_value());
    EXPECT_EQ(*res.Value().port, 8080);
    EXPECT_EQ(res.Value().suggested_filename, "payload.bin");
}

TEST(SecurityUrlTest, RejectsUnsafeSchemesAndControlChars) {
    EXPECT_FALSE(rdm::security::ValidateAndParseUrl("javascript:alert(1)").HasValue());
    EXPECT_FALSE(rdm::security::ValidateAndParseUrl("file:///etc/passwd").HasValue());
    EXPECT_FALSE(rdm::security::ValidateAndParseUrl("https://example.com/\r\nInjected").HasValue());
    EXPECT_FALSE(rdm::security::ValidateAndParseUrl("https:///missing-host").HasValue());
    EXPECT_FALSE(rdm::security::ValidateAndParseUrl("https://example.com:99999/test").HasValue());
}

}  // namespace
