#include "rdm/core/json.hpp"

#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace rdm::core {

namespace {

int HexValue(char ch) noexcept {
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return -1;
}

void AppendUtf8(std::uint32_t codepoint, std::string& out) {
    if (codepoint <= 0x7FU) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | ((codepoint >> 6) & 0x1FU)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else if (codepoint <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | ((codepoint >> 12) & 0x0FU)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | ((codepoint >> 18) & 0x07U)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((codepoint >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (codepoint & 0x3FU)));
    }
}

void EscapeJsonString(std::string_view input, std::string& out) {
    out.push_back('"');
    for (char raw : input) {
        const auto ch = static_cast<unsigned char>(raw);
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20U) {
                    std::ostringstream oss;
                    oss << "\\u00" << std::hex << std::setw(2) << std::setfill('0')
                        << static_cast<unsigned int>(ch);
                    out += oss.str();
                } else {
                    out.push_back(raw);
                }
                break;
        }
    }
    out.push_back('"');
}

void DumpImpl(const JsonValue& val, int indent, int depth, std::string& out) {
    if (val.IsNull()) {
        out += "null";
    } else if (val.IsBool()) {
        out += val.AsBool() ? "true" : "false";
    } else if (val.IsInt()) {
        std::array<char, 32> buf{};
        const auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), val.AsInt());
        if (ec == std::errc{}) {
            out.append(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
        } else {
            out += "0";
        }
    } else if (val.IsDouble()) {
        const double num = val.AsDouble();
        if (!std::isfinite(num)) {
            out += "null";
            return;
        }
        std::array<char, 64> buf{};
        const auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), num);
        if (ec == std::errc{}) {
            out.append(buf.data(), static_cast<std::size_t>(ptr - buf.data()));
        } else {
            out += "0.0";
        }
    } else if (val.IsString()) {
        EscapeJsonString(val.AsString(), out);
    } else if (val.IsArray()) {
        const auto& arr = val.AsArray();
        if (arr.empty()) {
            out += "[]";
            return;
        }
        out.push_back('[');
        for (std::size_t i = 0; i < arr.size(); ++i) {
            if (i > 0) {
                out.push_back(',');
            }
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<std::size_t>((depth + 1) * indent), ' ');
            }
            DumpImpl(arr[i], indent, depth + 1, out);
        }
        if (indent >= 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(depth * indent), ' ');
        }
        out.push_back(']');
    } else if (val.IsObject()) {
        const auto& obj = val.AsObject();
        if (obj.empty()) {
            out += "{}";
            return;
        }
        out.push_back('{');
        bool first = true;
        for (const auto& [key, child] : obj) {
            if (!first) {
                out.push_back(',');
            }
            first = false;
            if (indent >= 0) {
                out.push_back('\n');
                out.append(static_cast<std::size_t>((depth + 1) * indent), ' ');
            }
            EscapeJsonString(key, out);
            out.push_back(':');
            if (indent >= 0) {
                out.push_back(' ');
            }
            DumpImpl(child, indent, depth + 1, out);
        }
        if (indent >= 0) {
            out.push_back('\n');
            out.append(static_cast<std::size_t>(depth * indent), ' ');
        }
        out.push_back('}');
    }
}

class JsonParser {
public:
    JsonParser(std::string_view input, std::size_t max_depth) noexcept
        : input_(input), max_depth_(max_depth) {}

    Result<JsonValue> ParseRoot() {
        SkipWhitespace();
        auto val = ParseValue(0);
        if (!val) {
            return val.GetError();
        }
        SkipWhitespace();
        if (pos_ != input_.size()) {
            return Error{ErrorCode::InvalidArgument, "Trailing characters after JSON value."};
        }
        return val;
    }

private:
    void SkipWhitespace() noexcept {
        while (pos_ < input_.size()) {
            const char ch = input_[pos_];
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    Result<JsonValue> ParseValue(std::size_t depth) {
        if (depth > max_depth_) {
            return Error{ErrorCode::InvalidArgument, "JSON nesting exceeds maximum depth."};
        }
        SkipWhitespace();
        if (pos_ >= input_.size()) {
            return Error{ErrorCode::InvalidArgument, "Unexpected end of JSON input."};
        }

        const char ch = input_[pos_];
        if (ch == '{') {
            return ParseObject(depth + 1);
        }
        if (ch == '[') {
            return ParseArray(depth + 1);
        }
        if (ch == '"') {
            auto str_res = ParseString();
            if (!str_res) {
                return str_res.GetError();
            }
            return JsonValue(std::move(str_res.Value()));
        }
        if (ch == 't') {
            return ConsumeLiteral("true", true);
        }
        if (ch == 'f') {
            return ConsumeLiteral("false", false);
        }
        if (ch == 'n') {
            return ConsumeLiteral("null", nullptr);
        }
        if (ch == '-' || (ch >= '0' && ch <= '9')) {
            return ParseNumber();
        }
        return Error{ErrorCode::InvalidArgument, "Invalid token in JSON input."};
    }

    template <typename T>
    Result<JsonValue> ConsumeLiteral(std::string_view lit, T&& val) {
        if (input_.substr(pos_, lit.size()) != lit) {
            return Error{ErrorCode::InvalidArgument, "Malformed JSON literal."};
        }
        pos_ += lit.size();
        return JsonValue(std::forward<T>(val));
    }

    Result<std::uint16_t> ParseHex4() {
        if (pos_ + 4 > input_.size()) {
            return Error{ErrorCode::InvalidArgument, "Truncated unicode escape in JSON string."};
        }
        std::uint16_t code = 0;
        for (int i = 0; i < 4; ++i) {
            const int hv = HexValue(input_[pos_++]);
            if (hv < 0) {
                return Error{ErrorCode::InvalidArgument, "Invalid hex digit in unicode escape."};
            }
            code = static_cast<std::uint16_t>((code << 4) | static_cast<std::uint16_t>(hv));
        }
        return code;
    }

    Result<std::string> ParseString() {
        if (pos_ >= input_.size() || input_[pos_] != '"') {
            return Error{ErrorCode::InvalidArgument, "Expected '\"' at start of JSON string."};
        }
        ++pos_;
        std::string out;
        while (pos_ < input_.size()) {
            const char raw = input_[pos_++];
            const auto uch = static_cast<unsigned char>(raw);
            if (raw == '"') {
                return out;
            }
            if (uch < 0x20U) {
                return Error{ErrorCode::InvalidArgument, "Unescaped control char in JSON string."};
            }
            if (raw != '\\') {
                out.push_back(raw);
                continue;
            }
            if (pos_ >= input_.size()) {
                return Error{ErrorCode::InvalidArgument, "Unterminated escape in JSON string."};
            }
            const char esc = input_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    auto u1 = ParseHex4();
                    if (!u1) {
                        return u1.GetError();
                    }
                    std::uint32_t cp = u1.Value();
                    if (cp >= 0xD800U && cp <= 0xDBFFU) {
                        if (pos_ + 2 <= input_.size() &&
                            input_[pos_] == '\\' && input_[pos_ + 1] == 'u') {
                            pos_ += 2;
                            auto u2 = ParseHex4();
                            if (!u2) {
                                return u2.GetError();
                            }
                            const std::uint32_t low = u2.Value();
                            if (low < 0xDC00U || low > 0xDFFFU) {
                                return Error{ErrorCode::InvalidArgument,
                                             "Invalid UTF-16 low surrogate in JSON."};
                            }
                            cp = 0x10000U + (((cp - 0xD800U) << 10) | (low - 0xDC00U));
                        } else {
                            return Error{ErrorCode::InvalidArgument,
                                         "Unpaired UTF-16 high surrogate in JSON."};
                        }
                    } else if (cp >= 0xDC00U && cp <= 0xDFFFU) {
                        return Error{ErrorCode::InvalidArgument,
                                     "Unpaired UTF-16 low surrogate in JSON."};
                    }
                    AppendUtf8(cp, out);
                    break;
                }
                default:
                    return Error{ErrorCode::InvalidArgument, "Invalid escape sequence in JSON."};
            }
        }
        return Error{ErrorCode::InvalidArgument, "Unterminated JSON string."};
    }

    Result<JsonValue> ParseNumber() {
        const std::size_t start = pos_;
        if (input_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
            return Error{ErrorCode::InvalidArgument, "Malformed JSON number."};
        }
        if (input_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }
        bool is_float = false;
        if (pos_ < input_.size() && input_[pos_] == '.') {
            is_float = true;
            ++pos_;
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                return Error{ErrorCode::InvalidArgument, "Malformed fractional JSON number."};
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }
        if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
            is_float = true;
            ++pos_;
            if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
                ++pos_;
            }
            if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                return Error{ErrorCode::InvalidArgument, "Malformed exponent in JSON number."};
            }
            while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
                ++pos_;
            }
        }

        const std::string_view token = input_.substr(start, pos_ - start);
        if (!is_float) {
            std::int64_t val = 0;
            const auto [ptr, ec] =
                std::from_chars(token.data(), token.data() + token.size(), val);
            if (ec == std::errc{} && ptr == token.data() + token.size()) {
                return JsonValue(val);
            }
        }

        double dval = 0.0;
        const auto [ptr, ec] =
            std::from_chars(token.data(), token.data() + token.size(), dval);
        if (ec != std::errc{} || ptr != token.data() + token.size() || !std::isfinite(dval)) {
            return Error{ErrorCode::InvalidArgument, "Numeric overflow in JSON number."};
        }
        return JsonValue(dval);
    }

    Result<JsonValue> ParseArray(std::size_t depth) {
        ++pos_;  // '['
        SkipWhitespace();
        JsonArray arr;
        if (pos_ < input_.size() && input_[pos_] == ']') {
            ++pos_;
            return JsonValue(std::move(arr));
        }

        while (true) {
            auto elem = ParseValue(depth);
            if (!elem) {
                return elem.GetError();
            }
            arr.push_back(std::move(elem.Value()));
            SkipWhitespace();
            if (pos_ >= input_.size()) {
                return Error{ErrorCode::InvalidArgument, "Unterminated JSON array."};
            }
            if (input_[pos_] == ']') {
                ++pos_;
                return JsonValue(std::move(arr));
            }
            if (input_[pos_] != ',') {
                return Error{ErrorCode::InvalidArgument, "Expected ',' or ']' in JSON array."};
            }
            ++pos_;
        }
    }

    Result<JsonValue> ParseObject(std::size_t depth) {
        ++pos_;  // '{'
        SkipWhitespace();
        JsonObject obj;
        if (pos_ < input_.size() && input_[pos_] == '}') {
            ++pos_;
            return JsonValue(std::move(obj));
        }

        while (true) {
            SkipWhitespace();
            auto key = ParseString();
            if (!key) {
                return key.GetError();
            }
            SkipWhitespace();
            if (pos_ >= input_.size() || input_[pos_] != ':') {
                return Error{ErrorCode::InvalidArgument, "Expected ':' after JSON object key."};
            }
            ++pos_;
            auto val = ParseValue(depth);
            if (!val) {
                return val.GetError();
            }
            obj.insert_or_assign(std::move(key.Value()), std::move(val.Value()));
            SkipWhitespace();
            if (pos_ >= input_.size()) {
                return Error{ErrorCode::InvalidArgument, "Unterminated JSON object."};
            }
            if (input_[pos_] == '}') {
                ++pos_;
                return JsonValue(std::move(obj));
            }
            if (input_[pos_] != ',') {
                return Error{ErrorCode::InvalidArgument, "Expected ',' or '}' in JSON object."};
            }
            ++pos_;
        }
    }

    std::string_view input_;
    std::size_t pos_{0};
    std::size_t max_depth_{64};
};

}  // namespace

bool JsonValue::AsBool(bool fallback) const noexcept {
    if (const auto* ptr = std::get_if<bool>(&value_)) {
        return *ptr;
    }
    return fallback;
}

std::int64_t JsonValue::AsInt(std::int64_t fallback) const noexcept {
    if (const auto* ptr = std::get_if<std::int64_t>(&value_)) {
        return *ptr;
    }
    if (const auto* dptr = std::get_if<double>(&value_)) {
        if (std::isfinite(*dptr)) {
            return static_cast<std::int64_t>(*dptr);
        }
    }
    return fallback;
}

double JsonValue::AsDouble(double fallback) const noexcept {
    if (const auto* ptr = std::get_if<double>(&value_)) {
        return *ptr;
    }
    if (const auto* iptr = std::get_if<std::int64_t>(&value_)) {
        return static_cast<double>(*iptr);
    }
    return fallback;
}

const std::string& JsonValue::AsString() const {
    static const std::string kEmpty;
    if (const auto* ptr = std::get_if<std::string>(&value_)) {
        return *ptr;
    }
    return kEmpty;
}

std::string JsonValue::AsStringOr(std::string_view fallback) const {
    if (const auto* ptr = std::get_if<std::string>(&value_)) {
        return *ptr;
    }
    return std::string(fallback);
}

const JsonArray& JsonValue::AsArray() const {
    static const JsonArray kEmpty;
    if (const auto* ptr = std::get_if<JsonArray>(&value_)) {
        return *ptr;
    }
    return kEmpty;
}

const JsonObject& JsonValue::AsObject() const {
    static const JsonObject kEmpty;
    if (const auto* ptr = std::get_if<JsonObject>(&value_)) {
        return *ptr;
    }
    return kEmpty;
}

JsonObject& JsonValue::MutableObject() {
    if (!IsObject()) {
        value_ = JsonObject{};
    }
    return std::get<JsonObject>(value_);
}

JsonArray& JsonValue::MutableArray() {
    if (!IsArray()) {
        value_ = JsonArray{};
    }
    return std::get<JsonArray>(value_);
}

const JsonValue* JsonValue::Find(std::string_view key) const noexcept {
    const auto* obj = std::get_if<JsonObject>(&value_);
    if (obj == nullptr) {
        return nullptr;
    }
    const auto it = obj->find(key);
    if (it == obj->end()) {
        return nullptr;
    }
    return &it->second;
}

std::string JsonValue::Dump(int indent) const {
    std::string out;
    DumpImpl(*this, indent, 0, out);
    return out;
}

Result<JsonValue> JsonValue::Parse(std::string_view input, std::size_t max_depth) {
    JsonParser parser(input, max_depth);
    return parser.ParseRoot();
}

}  // namespace rdm::core
