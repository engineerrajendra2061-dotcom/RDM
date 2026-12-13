#include "rdm/networking/http_headers.hpp"

#include "rdm/security/filename_sanitizer.hpp"

#include <cctype>
#include <charconv>
#include <vector>

namespace rdm::networking {

namespace {

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string_view TrimAscii(std::string_view input) {
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front()))) {
        input.remove_prefix(1);
    }
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back()))) {
        input.remove_suffix(1);
    }
    return input;
}

bool StartsWithIgnoreCase(std::string_view input, std::string_view prefix) {
    if (input.size() < prefix.size()) {
        return false;
    }
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(input[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

int HexDigit(char ch) noexcept {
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

std::string PercentDecode(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '%' && i + 2 < input.size()) {
            const int hi = HexDigit(input[i + 1]);
            const int lo = HexDigit(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                const auto val = static_cast<unsigned char>((hi << 4) | lo);
                if (val == '/' || val == '\\' || val < 0x20U || val == 0x7FU) {
                    out.push_back('_');
                } else {
                    out.push_back(static_cast<char>(val));
                }
                i += 2;
                continue;
            }
        }
        out.push_back(input[i]);
    }
    return out;
}

std::vector<std::string_view> SplitSemicolonRespectingQuotes(std::string_view input) {
    std::vector<std::string_view> parts;
    bool in_quotes = false;
    bool escaped = false;
    std::size_t start = 0;

    for (std::size_t i = 0; i < input.size(); ++i) {
        const char ch = input[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (ch == '\\' && in_quotes) {
            escaped = true;
            continue;
        }
        if (ch == '"') {
            in_quotes = !in_quotes;
            continue;
        }
        if (ch == ';' && !in_quotes) {
            parts.push_back(input.substr(start, i - start));
            start = i + 1;
        }
    }
    parts.push_back(input.substr(start));
    return parts;
}

std::string UnquoteValue(std::string_view value) {
    value = TrimAscii(value);
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value.remove_prefix(1);
        value.remove_suffix(1);
        std::string out;
        out.reserve(value.size());
        bool esc = false;
        for (char ch : value) {
            if (esc) {
                out.push_back(ch);
                esc = false;
            } else if (ch == '\\') {
                esc = true;
            } else {
                out.push_back(ch);
            }
        }
        return out;
    }
    return std::string(value);
}

}  // namespace

std::optional<std::string> ParseContentDispositionFilename(std::string_view header_value) {
    const auto parts = SplitSemicolonRespectingQuotes(header_value);
    std::optional<std::string> extended_name;
    std::optional<std::string> regular_name;

    for (std::string_view raw_part : parts) {
        const std::string_view part = TrimAscii(raw_part);
        const std::size_t eq_pos = part.find('=');
        if (eq_pos == std::string_view::npos) {
            continue;
        }

        const std::string key = ToLowerAscii(TrimAscii(part.substr(0, eq_pos)));
        const std::string_view val = TrimAscii(part.substr(eq_pos + 1));

        if (key == "filename*") {
            std::string raw = UnquoteValue(val);
            const std::size_t first_quote = raw.find('\'');
            if (first_quote != std::string::npos) {
                const std::size_t second_quote = raw.find('\'', first_quote + 1);
                if (second_quote != std::string::npos) {
                    const std::string decoded =
                        PercentDecode(std::string_view(raw).substr(second_quote + 1));
                    if (!decoded.empty()) {
                        extended_name = rdm::security::SanitizeFilename(decoded);
                    }
                }
            } else if (!raw.empty()) {
                extended_name = rdm::security::SanitizeFilename(PercentDecode(raw));
            }
        } else if (key == "filename") {
            const std::string unquoted = UnquoteValue(val);
            if (!unquoted.empty()) {
                regular_name = rdm::security::SanitizeFilename(unquoted);
            }
        }
    }

    if (extended_name.has_value()) {
        return extended_name;
    }
    return regular_name;
}

std::optional<ContentRangeInfo> ParseContentRange(std::string_view header_value) {
    std::string_view text = TrimAscii(header_value);
    if (!StartsWithIgnoreCase(text, "bytes ")) {
        return std::nullopt;
    }
    text = TrimAscii(text.substr(6));

    const std::size_t slash_pos = text.find('/');
    if (slash_pos == std::string_view::npos) {
        return std::nullopt;
    }

    const std::string_view range_part = TrimAscii(text.substr(0, slash_pos));
    const std::string_view total_part = TrimAscii(text.substr(slash_pos + 1));

    ContentRangeInfo info;
    if (total_part != "*") {
        std::uint64_t total = 0;
        const auto [ptr, ec] =
            std::from_chars(total_part.data(), total_part.data() + total_part.size(), total);
        if (ec != std::errc{} || ptr != total_part.data() + total_part.size()) {
            return std::nullopt;
        }
        info.total_size = total;
    }

    if (range_part != "*") {
        const std::size_t dash_pos = range_part.find('-');
        if (dash_pos == std::string_view::npos) {
            return std::nullopt;
        }
        const std::string_view start_str = TrimAscii(range_part.substr(0, dash_pos));
        const std::string_view end_str = TrimAscii(range_part.substr(dash_pos + 1));
        std::uint64_t start_v = 0;
        std::uint64_t end_v = 0;
        const auto [p1, e1] =
            std::from_chars(start_str.data(), start_str.data() + start_str.size(), start_v);
        const auto [p2, e2] =
            std::from_chars(end_str.data(), end_str.data() + end_str.size(), end_v);
        if (e1 != std::errc{} || p1 != start_str.data() + start_str.size() ||
            e2 != std::errc{} || p2 != end_str.data() + end_str.size() ||
            start_v > end_v) {
            return std::nullopt;
        }
        info.start = start_v;
        info.end = end_v;
    }

    return info;
}

std::string NormalizeMimeType(std::string_view content_type) {
    const std::size_t semi = content_type.find(';');
    const std::string_view base =
        (semi != std::string_view::npos) ? content_type.substr(0, semi) : content_type;
    return ToLowerAscii(TrimAscii(base));
}

}  // namespace rdm::networking
