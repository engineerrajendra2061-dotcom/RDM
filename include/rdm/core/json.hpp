#pragma once

#include "rdm/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace rdm::core {

class JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue, std::less<>>;

class JsonValue {
public:
    using Storage = std::variant<
        std::nullptr_t,
        bool,
        std::int64_t,
        double,
        std::string,
        JsonArray,
        JsonObject>;

    JsonValue() : value_(nullptr) {}
    JsonValue(std::nullptr_t) : value_(nullptr) {}
    JsonValue(bool value) : value_(value) {}
    JsonValue(int value) : value_(static_cast<std::int64_t>(value)) {}
    JsonValue(std::int64_t value) : value_(value) {}
    JsonValue(std::uint64_t value)
        : value_(static_cast<std::int64_t>(value)) {}
    JsonValue(double value) : value_(value) {}
    JsonValue(const char* value) : value_(std::string(value != nullptr ? value : "")) {}
    JsonValue(std::string value) : value_(std::move(value)) {}
    JsonValue(JsonArray value) : value_(std::move(value)) {}
    JsonValue(JsonObject value) : value_(std::move(value)) {}

    [[nodiscard]] bool IsNull() const noexcept { return std::holds_alternative<std::nullptr_t>(value_); }
    [[nodiscard]] bool IsBool() const noexcept { return std::holds_alternative<bool>(value_); }
    [[nodiscard]] bool IsInt() const noexcept { return std::holds_alternative<std::int64_t>(value_); }
    [[nodiscard]] bool IsDouble() const noexcept { return std::holds_alternative<double>(value_); }
    [[nodiscard]] bool IsNumber() const noexcept { return IsInt() || IsDouble(); }
    [[nodiscard]] bool IsString() const noexcept { return std::holds_alternative<std::string>(value_); }
    [[nodiscard]] bool IsArray() const noexcept { return std::holds_alternative<JsonArray>(value_); }
    [[nodiscard]] bool IsObject() const noexcept { return std::holds_alternative<JsonObject>(value_); }

    [[nodiscard]] bool AsBool(bool fallback = false) const noexcept;
    [[nodiscard]] std::int64_t AsInt(std::int64_t fallback = 0) const noexcept;
    [[nodiscard]] double AsDouble(double fallback = 0.0) const noexcept;
    [[nodiscard]] const std::string& AsString() const;
    [[nodiscard]] std::string AsStringOr(std::string_view fallback) const;
    [[nodiscard]] const JsonArray& AsArray() const;
    [[nodiscard]] const JsonObject& AsObject() const;
    [[nodiscard]] JsonObject& MutableObject();
    [[nodiscard]] JsonArray& MutableArray();

    [[nodiscard]] const JsonValue* Find(std::string_view key) const noexcept;
    [[nodiscard]] std::string Dump(int indent = -1) const;

    [[nodiscard]] static Result<JsonValue> Parse(std::string_view input,
                                                 std::size_t max_depth = 64);

private:
    Storage value_;
};

}  // namespace rdm::core
