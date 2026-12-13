#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rdm::networking {

struct ContentRangeInfo {
    std::optional<std::uint64_t> start;
    std::optional<std::uint64_t> end;
    std::optional<std::uint64_t> total_size;
};

[[nodiscard]] std::optional<std::string> ParseContentDispositionFilename(
    std::string_view header_value);

[[nodiscard]] std::optional<ContentRangeInfo> ParseContentRange(
    std::string_view header_value);

[[nodiscard]] std::string NormalizeMimeType(std::string_view content_type);

}  // namespace rdm::networking
