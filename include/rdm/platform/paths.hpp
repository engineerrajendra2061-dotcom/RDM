#pragma once

#include <filesystem>

namespace rdm::platform {

struct AppDirectories {
    std::filesystem::path config_dir;
    std::filesystem::path data_dir;
    std::filesystem::path cache_dir;
    std::filesystem::path downloads_dir;
};

[[nodiscard]] AppDirectories GetAppDirectories();

}  // namespace rdm::platform
