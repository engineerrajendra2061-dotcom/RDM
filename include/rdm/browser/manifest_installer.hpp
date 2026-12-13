#pragma once

#include "rdm/core/result.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace rdm::browser {

enum class BrowserType : std::uint8_t {
    Chrome = 0,
    Chromium = 1,
    Edge = 2,
    Brave = 3,
    Firefox = 4
};

[[nodiscard]] std::string_view BrowserTypeToString(BrowserType browser) noexcept;
[[nodiscard]] std::string_view BrowserDisplayName(BrowserType browser) noexcept;
[[nodiscard]] std::vector<BrowserType> AllSupportedBrowsers();

struct ManifestInstallInfo {
    BrowserType browser{BrowserType::Chrome};
    std::filesystem::path manifest_path;
    std::string registry_key;  // Populated on Windows for Chromium/Firefox HKCU keys
    bool installed{false};
};

[[nodiscard]] std::string BuildNativeManifestJson(
    BrowserType browser,
    const std::filesystem::path& native_host_binary,
    const std::vector<std::string>& chromium_extension_ids = {});

[[nodiscard]] std::filesystem::path FindNativeHostExecutable(
    const std::filesystem::path& app_binary_dir = {});

[[nodiscard]] std::filesystem::path ResolveManifestDirectory(
    BrowserType browser,
    const std::filesystem::path& override_root = {});

[[nodiscard]] rdm::core::Result<ManifestInstallInfo> InstallNativeHostManifest(
    BrowserType browser,
    const std::filesystem::path& native_host_binary,
    const std::vector<std::string>& chromium_extension_ids = {},
    const std::filesystem::path& override_root = {});

[[nodiscard]] rdm::core::Result<void> RemoveNativeHostManifest(
    BrowserType browser,
    const std::filesystem::path& override_root = {});

[[nodiscard]] ManifestInstallInfo InspectNativeHostManifest(
    BrowserType browser,
    const std::filesystem::path& override_root = {});

}  // namespace rdm::browser
