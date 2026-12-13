#pragma once

#include "rdm/core/result.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace rdm::security {

[[nodiscard]] std::string SanitizeFilename(
    std::string_view raw_name,
    std::string_view fallback = "download.bin");

[[nodiscard]] rdm::core::Result<std::filesystem::path> ResolveConfinedPath(
    const std::filesystem::path& base_directory,
    std::string_view raw_filename);

}  // namespace rdm::security
