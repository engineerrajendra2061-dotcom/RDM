#include "rdm/security/url_validator.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace rdm::security {

namespace {

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string_view TrimAsciiWhitespace(std::string_view input) {
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front()))) {
        input.remove_prefix(1);
    }
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back()))) {
        input.remove_suffix(1);
    }
    return input;
}

bool ContainsControlOrNewline(std::string_view input) {
    for (char ch : input) {
        const auto u = static_cast<unsigned char>(ch);
        if (u < 0x20U || u == 0x7FU) {
            return true;
        }
    }
    return false;
}

int HexDigitValue(char ch) {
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

std::string PercentDecodeLeaf(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == '%' && i + 2 < input.size()) {
            const int hi = HexDigitValue(input[i + 1]);
            const int lo = HexDigitValue(input[i + 2]);
            if (hi >= 0 && lo >= 0) {
                const auto decoded = static_cast<unsigned char>((hi << 4) | lo);
                if (decoded >= 0x20U && decoded != 0x7FU && decoded != '/' && decoded != '\\') {
                    out.push_back(static_cast<char>(decoded));
                } else {
                    out.push_back('_');
                }
                i += 2;
                continue;
            }
        }
        out.push_back(input[i]);
    }
    return out;
}

}  // namespace

rdm::core::Result<ParsedUrl> ValidateAndParseUrl(
    std::string_view raw_url,
    const UrlValidationOptions& options) {
    const std::string_view trimmed = TrimAsciiWhitespace(raw_url);
    if (trimmed.empty()) {
        return rdm::core::Error{rdm::core::ErrorCode::InvalidUrl, "URL is empty."};
    }

    if (ContainsControlOrNewline(trimmed)) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidUrl,
            "URL contains forbidden control characters."};
    }

    const std::size_t scheme_pos = trimmed.find("://");
    if (scheme_pos == std::string_view::npos || scheme_pos == 0) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidUrl,
            "URL is missing a valid scheme separator (://)."};
    }

    const std::string scheme = ToLowerAscii(trimmed.substr(0, scheme_pos));
    bool scheme_allowed = false;
    if (scheme == "http") {
        scheme_allowed = options.allow_http;
    } else if (scheme == "https") {
        scheme_allowed = options.allow_https;
    } else if (scheme == "ftp") {
        scheme_allowed = options.allow_ftp;
    }

    if (!scheme_allowed) {
        return rdm::core::Error{
            rdm::core::ErrorCode::UnsupportedProtocol,
            "Unsupported or disallowed URL scheme: " + scheme};
    }

    const std::string_view rest = trimmed.substr(scheme_pos + 3);
    const std::size_t slash_pos = rest.find('/');
    const std::size_t query_pos = rest.find('?');
    const std::size_t frag_pos = rest.find('#');
    const std::size_t authority_end = std::min({slash_pos, query_pos, frag_pos, rest.size()});

    std::string_view authority = rest.substr(0, authority_end);
    if (authority.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidUrl,
            "URL authority/host is empty."};
    }

    // Strip userinfo if present when extracting host/port
    const std::size_t at_pos = authority.rfind('@');
    std::string_view host_port =
        (at_pos != std::string_view::npos) ? authority.substr(at_pos + 1) : authority;
    if (host_port.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidUrl,
            "URL host is empty."};
    }

    std::string host;
    std::optional<std::uint16_t> port;

    if (host_port.front() == '[') {
        const std::size_t close_bracket = host_port.find(']');
        if (close_bracket == std::string_view::npos || close_bracket <= 1) {
            return rdm::core::Error{
                rdm::core::ErrorCode::InvalidUrl,
                "Malformed IPv6 host literal in URL."};
        }
        host = std::string(host_port.substr(1, close_bracket - 1));
        const std::string_view after_bracket = host_port.substr(close_bracket + 1);
        if (!after_bracket.empty()) {
            if (after_bracket.front() != ':' || after_bracket.size() == 1) {
                return rdm::core::Error{
                    rdm::core::ErrorCode::InvalidUrl,
                    "Malformed port in IPv6 URL authority."};
            }
            std::uint16_t parsed_port = 0;
            const char* begin = after_bracket.data() + 1;
            const char* end = after_bracket.data() + after_bracket.size();
            const auto [ptr, ec] = std::from_chars(begin, end, parsed_port);
            if (ec != std::errc{} || ptr != end || parsed_port == 0) {
                return rdm::core::Error{
                    rdm::core::ErrorCode::InvalidUrl,
                    "Invalid TCP port in URL."};
            }
            port = parsed_port;
        }
    } else {
        const std::size_t colon_pos = host_port.rfind(':');
        if (colon_pos != std::string_view::npos) {
            host = std::string(host_port.substr(0, colon_pos));
            const std::string_view port_str = host_port.substr(colon_pos + 1);
            if (port_str.empty()) {
                return rdm::core::Error{
                    rdm::core::ErrorCode::InvalidUrl,
                    "Empty TCP port after ':' in URL."};
            }
            std::uint16_t parsed_port = 0;
            const char* begin = port_str.data();
            const char* end = port_str.data() + port_str.size();
            const auto [ptr, ec] = std::from_chars(begin, end, parsed_port);
            if (ec != std::errc{} || ptr != end || parsed_port == 0) {
                return rdm::core::Error{
                    rdm::core::ErrorCode::InvalidUrl,
                    "Invalid TCP port in URL."};
            }
            port = parsed_port;
        } else {
            host = std::string(host_port);
        }
    }

    if (host.empty() || host.find_first_of(" \t") != std::string::npos) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidUrl,
            "Invalid hostname in URL."};
    }

    const std::string_view suffix = rest.substr(authority_end);
    const std::size_t suffix_frag = suffix.find('#');
    const std::string_view without_fragment =
        (suffix_frag != std::string_view::npos) ? suffix.substr(0, suffix_frag) : suffix;

    const std::size_t suffix_query = without_fragment.find('?');
    std::string path =
        (suffix_query != std::string_view::npos)
            ? std::string(without_fragment.substr(0, suffix_query))
            : std::string(without_fragment);
    if (path.empty()) {
        path = "/";
    }

    std::string query;
    if (suffix_query != std::string_view::npos) {
        query = std::string(without_fragment.substr(suffix_query + 1));
    }

    std::string suggested;
    const std::size_t last_slash = path.rfind('/');
    if (last_slash != std::string::npos && last_slash + 1 < path.size()) {
        suggested = PercentDecodeLeaf(std::string_view(path).substr(last_slash + 1));
    }

    ParsedUrl parsed;
    parsed.normalized_url = scheme + "://" + std::string(rest.substr(0, authority_end)) +
                            std::string(without_fragment);
    parsed.scheme = scheme;
    parsed.host = std::move(host);
    parsed.port = port;
    parsed.path = std::move(path);
    parsed.query = std::move(query);
    parsed.suggested_filename = std::move(suggested);
    return parsed;
}

}  // namespace rdm::security
