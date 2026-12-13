#pragma once

#include "rdm/downloads/download_types.hpp"

#include <string_view>

namespace rdm::downloads {

[[nodiscard]] FileCategory CategorizeFile(std::string_view filename,
                                          std::string_view mime_type = "") noexcept;

[[nodiscard]] std::string_view GetCategoryDefaultSubfolder(FileCategory category) noexcept;

}  // namespace rdm::downloads
