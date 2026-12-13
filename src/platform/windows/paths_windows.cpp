#include "rdm/platform/paths.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <shlobj.h>
#include <windows.h>

#include <cstdlib>

namespace rdm::platform {

namespace {

std::filesystem::path GetKnownFolderOr(REFKNOWNFOLDERID folder_id,
                                       const std::filesystem::path& fallback) {
    PWSTR raw_path = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(folder_id, KF_FLAG_DEFAULT, nullptr, &raw_path);
    if (SUCCEEDED(hr) && raw_path != nullptr) {
        std::filesystem::path result(raw_path);
        CoTaskMemFree(raw_path);
        return result;
    }
    if (raw_path != nullptr) {
        CoTaskMemFree(raw_path);
    }
    return fallback;
}

}  // namespace

AppDirectories GetAppDirectories() {
    const std::filesystem::path profile = []() {
        if (const char* up = std::getenv("USERPROFILE"); up != nullptr && up[0] != '\0') {
            return std::filesystem::path(up);
        }
        return std::filesystem::temp_directory_path();
    }();

    const std::filesystem::path roaming =
        GetKnownFolderOr(FOLDERID_RoamingAppData, profile / "AppData" / "Roaming");
    const std::filesystem::path local =
        GetKnownFolderOr(FOLDERID_LocalAppData, profile / "AppData" / "Local");
    const std::filesystem::path downloads =
        GetKnownFolderOr(FOLDERID_Downloads, profile / "Downloads");

    AppDirectories dirs;
    dirs.config_dir = roaming / "RDM";
    dirs.data_dir = local / "RDM";
    dirs.cache_dir = local / "RDM" / "Cache";
    dirs.downloads_dir = downloads;
    return dirs;
}

}  // namespace rdm::platform
