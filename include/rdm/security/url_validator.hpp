#pragma once

#include "rdm/core/result.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rdm::security {

struct ParsedUrl {
    std::string normalized_url;
    std::string scheme;
    std::string host;
    std::optional<std::uint16_t> port;
    std::string path;
    std::string query;
    std::string suggested_filename;
};

struct UrlValidationOptions {
    bool allow_http{true};
    bool allow_https{true};
    bool allow_ftp{true};
};

[[nodiscard]] rdm::core::Result<ParsedUrl> ValidateAndParseUrl(
    std::string_view raw_url,
    const UrlValidationOptions& options = {});

}  // namespace rdm::security
