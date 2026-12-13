#pragma once

#include <string_view>

namespace rdm::core {

inline constexpr std::string_view kAppName = "RDM - Rapid Download Manager";
inline constexpr std::string_view kAppShortName = "RDM";
inline constexpr std::string_view kAppId = "org.rdm.RapidDownloadManager";
inline constexpr std::string_view kAppVersion = "0.1.0";
inline constexpr int kAppVersionMajor = 0;
inline constexpr int kAppVersionMinor = 1;
inline constexpr int kAppVersionPatch = 0;

[[nodiscard]] inline constexpr std::string_view PlatformName() noexcept {
#if defined(_WIN32)
    return "Windows";
#elif defined(__linux__)
    return "Linux";
#else
    return "Unknown";
#endif
}

}  // namespace rdm::core
