#include "rdm/core/json.hpp"

#include <gtest/gtest.h>

#include <string>

namespace {

using rdm::core::JsonArray;
using rdm::core::JsonObject;
using rdm::core::JsonValue;

TEST(CoreJsonTest, ParsesAndSerializesRoundTrip) {
    const std::string raw = R"({
        "name": "RDM\nManager",
        "version": 2,
        "ratio": 1.5,
        "enabled": true,
        "extra": null,
        "tags": ["fast", "cpp20", "\uD83D\uDE80"]
    })";

    const auto parsed = JsonValue::Parse(raw);
    ASSERT_TRUE(parsed.HasValue());
    ASSERT_TRUE(parsed.Value().IsObject());

    const JsonValue& root = parsed.Value();
    EXPECT_EQ(root.Find("name")->AsString(), "RDM\nManager");
    EXPECT_EQ(root.Find("version")->AsInt(), 2);
    EXPECT_DOUBLE_EQ(root.Find("ratio")->AsDouble(), 1.5);
    EXPECT_TRUE(root.Find("enabled")->AsBool());
    EXPECT_TRUE(root.Find("extra")->IsNull());
    ASSERT_TRUE(root.Find("tags")->IsArray());
    EXPECT_EQ(root.Find("tags")->AsArray().size(), 3U);
    EXPECT_EQ(root.Find("tags")->AsArray()[2].AsString(), "\xF0\x9F\x9A\x80");

    const std::string dumped = root.Dump(2);
    const auto reparsed = JsonValue::Parse(dumped);
    ASSERT_TRUE(reparsed.HasValue());
    EXPECT_EQ(reparsed.Value().Find("name")->AsString(), "RDM\nManager");
}

TEST(CoreJsonTest, RejectsMalformedAndDeeplyNestedJson) {
    EXPECT_FALSE(JsonValue::Parse("").HasValue());
    EXPECT_FALSE(JsonValue::Parse("{bad}").HasValue());
    EXPECT_FALSE(JsonValue::Parse("123 trailing").HasValue());
    EXPECT_FALSE(JsonValue::Parse("\"\\uD800\"").HasValue());

    std::string deep(100, '[');
    deep += std::string(100, ']');
    EXPECT_FALSE(JsonValue::Parse(deep, 32).HasValue());
}

}  // namespace
