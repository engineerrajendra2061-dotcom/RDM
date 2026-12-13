#include "rdm/platform/paths.hpp"

#include <cstdlib>
#include <pwd.h>
#include <string>
#include <unistd.h>

namespace rdm::platform {

namespace {

std::filesystem::path GetHomeDir() {
    if (const char* env_home = std::getenv("HOME"); env_home != nullptr && env_home[0] != '\0') {
        return std::filesystem::path(env_home);
    }
    if (const passwd* pw = getpwuid(getuid()); pw != nullptr && pw->pw_dir != nullptr) {
        return std::filesystem::path(pw->pw_dir);
    }
    return std::filesystem::temp_directory_path();
}

std::filesystem::path EnvDirOrFallback(const char* env_var, const std::filesystem::path& fallback) {
    if (const char* val = std::getenv(env_var); val != nullptr && val[0] != '\0') {
        return std::filesystem::path(val);
    }
    return fallback;
}

}  // namespace

AppDirectories GetAppDirectories() {
    const std::filesystem::path home = GetHomeDir();

    AppDirectories dirs;
    dirs.config_dir = EnvDirOrFallback("XDG_CONFIG_HOME", home / ".config") / "RDM";
    dirs.data_dir = EnvDirOrFallback("XDG_DATA_HOME", home / ".local" / "share") / "RDM";
    dirs.cache_dir = EnvDirOrFallback("XDG_CACHE_HOME", home / ".cache") / "RDM";
    dirs.downloads_dir = EnvDirOrFallback("XDG_DOWNLOAD_DIR", home / "Downloads");
    return dirs;
}

}  // namespace rdm::platform
