#include "rdm/browser/manifest_installer.hpp"

#include "rdm/browser/native_messaging.hpp"
#include "rdm/core/json.hpp"
#include "rdm/platform/paths.hpp"

#include <cstdlib>
#include <fstream>
#include <string>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace rdm::browser {

using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonArray;
using rdm::core::JsonObject;
using rdm::core::JsonValue;
using rdm::core::Result;

namespace {

constexpr const char* kDefaultChromiumOrigin = "chrome-extension://rdmcompanionextensionid00000000/";

std::string ManifestFileName() {
    return std::string(kNativeHostName) + ".json";
}

std::string RegistryKeyForBrowser(BrowserType browser) {
    const std::string suffix = std::string("\\NativeMessagingHosts\\") + kNativeHostName;
    switch (browser) {
        case BrowserType::Chrome:
            return "Software\\Google\\Chrome" + suffix;
        case BrowserType::Chromium:
            return "Software\\Chromium" + suffix;
        case BrowserType::Edge:
            return "Software\\Microsoft\\Edge" + suffix;
        case BrowserType::Brave:
            return "Software\\BraveSoftware\\Brave-Browser" + suffix;
        case BrowserType::Firefox:
            return "Software\\Mozilla" + suffix;
    }
    return {};
}

#if defined(_WIN32)
std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_UTF8, 0, s.data(),
                                             static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}
#endif

}  // namespace

std::string_view BrowserTypeToString(BrowserType browser) noexcept {
    switch (browser) {
        case BrowserType::Chrome:
            return "chrome";
        case BrowserType::Chromium:
            return "chromium";
        case BrowserType::Edge:
            return "edge";
        case BrowserType::Brave:
            return "brave";
        case BrowserType::Firefox:
            return "firefox";
    }
    return "chrome";
}

std::string_view BrowserDisplayName(BrowserType browser) noexcept {
    switch (browser) {
        case BrowserType::Chrome:
            return "Google Chrome";
        case BrowserType::Chromium:
            return "Chromium";
        case BrowserType::Edge:
            return "Microsoft Edge";
        case BrowserType::Brave:
            return "Brave";
        case BrowserType::Firefox:
            return "Mozilla Firefox";
    }
    return "Browser";
}

std::vector<BrowserType> AllSupportedBrowsers() {
    return {
        BrowserType::Chrome,
        BrowserType::Chromium,
        BrowserType::Edge,
        BrowserType::Brave,
        BrowserType::Firefox,
    };
}

std::string BuildNativeManifestJson(BrowserType browser,
                                    const std::filesystem::path& native_host_binary,
                                    const std::vector<std::string>& chromium_extension_ids) {
    JsonObject root;
    root["name"] = JsonValue(std::string(kNativeHostName));
    root["description"] = JsonValue(std::string("RDM — Rapid Download Manager Native Messaging Host"));
    root["path"] = JsonValue(native_host_binary.string());
    root["type"] = JsonValue(std::string("stdio"));

    if (browser == BrowserType::Firefox) {
        JsonArray allowed;
        allowed.emplace_back(std::string(kFirefoxExtensionId));
        root["allowed_extensions"] = JsonValue(std::move(allowed));
    } else {
        JsonArray origins;
        if (chromium_extension_ids.empty()) {
            origins.emplace_back(std::string(kDefaultChromiumOrigin));
        } else {
            for (const auto& raw_id : chromium_extension_ids) {
                if (raw_id.empty()) {
                    continue;
                }
                if (raw_id.rfind("chrome-extension://", 0) == 0) {
                    origins.emplace_back(raw_id.back() == '/' ? raw_id : raw_id + "/");
                } else {
                    origins.emplace_back("chrome-extension://" + raw_id + "/");
                }
            }
            if (origins.empty()) {
                origins.emplace_back(std::string(kDefaultChromiumOrigin));
            }
        }
        root["allowed_origins"] = JsonValue(std::move(origins));
    }

    return JsonValue(std::move(root)).Dump(2) + "\n";
}

std::filesystem::path FindNativeHostExecutable(const std::filesystem::path& app_binary_dir) {
    std::error_code ec;
#if defined(_WIN32)
    constexpr const char* kBinName = "rdm-native-host.exe";
#else
    constexpr const char* kBinName = "rdm-native-host";
#endif

    if (!app_binary_dir.empty()) {
        const auto sibling = app_binary_dir / kBinName;
        if (std::filesystem::exists(sibling, ec)) {
            return sibling;
        }
    }

#if !defined(_WIN32)
    const auto self_exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec && self_exe.has_parent_path()) {
        const auto direct = self_exe.parent_path() / kBinName;
        if (std::filesystem::exists(direct, ec)) {
            return direct;
        }
        const auto browser_subdir = self_exe.parent_path().parent_path() / "browser" / kBinName;
        if (std::filesystem::exists(browser_subdir, ec)) {
            return browser_subdir;
        }
    }
    if (std::filesystem::exists(std::filesystem::path("/usr/bin") / kBinName, ec)) {
        return std::filesystem::path("/usr/bin") / kBinName;
    }
    if (std::filesystem::exists(std::filesystem::path("/usr/local/bin") / kBinName, ec)) {
        return std::filesystem::path("/usr/local/bin") / kBinName;
    }
#endif

    return std::filesystem::path(kBinName);
}

std::filesystem::path ResolveManifestDirectory(BrowserType browser,
                                               const std::filesystem::path& override_root) {
    if (!override_root.empty()) {
        return override_root / std::string(BrowserTypeToString(browser));
    }

#if defined(_WIN32)
    const auto dirs = rdm::platform::GetAppDirectories();
    return dirs.data_dir / "native-messaging" / std::string(BrowserTypeToString(browser));
#else
    std::filesystem::path home;
    if (const char* home_env = std::getenv("HOME"); home_env != nullptr && home_env[0] != '\0') {
        home = std::filesystem::path(home_env);
    } else {
        home = rdm::platform::GetAppDirectories().config_dir.parent_path();
    }

    switch (browser) {
        case BrowserType::Chrome:
            return home / ".config/google-chrome/NativeMessagingHosts";
        case BrowserType::Chromium:
            return home / ".config/chromium/NativeMessagingHosts";
        case BrowserType::Edge:
            return home / ".config/microsoft-edge/NativeMessagingHosts";
        case BrowserType::Brave:
            return home / ".config/BraveSoftware/Brave-Browser/NativeMessagingHosts";
        case BrowserType::Firefox:
            return home / ".mozilla/native-messaging-hosts";
    }
    return home / ".config/google-chrome/NativeMessagingHosts";
#endif
}

Result<ManifestInstallInfo> InstallNativeHostManifest(
    BrowserType browser,
    const std::filesystem::path& native_host_binary,
    const std::vector<std::string>& chromium_extension_ids,
    const std::filesystem::path& override_root) {
    if (native_host_binary.empty()) {
        return Error{ErrorCode::InvalidArgument, "Native host binary path cannot be empty."};
    }

    const auto target_dir = ResolveManifestDirectory(browser, override_root);
    std::error_code ec;
    std::filesystem::create_directories(target_dir, ec);
    if (ec) {
        return Error{ErrorCode::IoError,
                     "Failed to create manifest directory: " + ec.message()};
    }

    const auto manifest_path = target_dir / ManifestFileName();
    const std::string content = BuildNativeManifestJson(browser, native_host_binary, chromium_extension_ids);

    std::ofstream out(manifest_path, std::ios::binary | std::ios::trunc);
    if (!out) {
        return Error{ErrorCode::IoError,
                     "Failed to write Native Messaging manifest: " + manifest_path.string()};
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) {
        return Error{ErrorCode::IoError,
                     "Failed to flush Native Messaging manifest: " + manifest_path.string()};
    }

    ManifestInstallInfo info;
    info.browser = browser;
    info.manifest_path = manifest_path;
    info.registry_key = RegistryKeyForBrowser(browser);
    info.installed = true;

#if defined(_WIN32)
    if (override_root.empty() && !info.registry_key.empty()) {
        HKEY hkey = nullptr;
        const std::wstring wide_key = Utf8ToWide(info.registry_key);
        const LONG status = ::RegCreateKeyExW(HKEY_CURRENT_USER, wide_key.c_str(), 0, nullptr,
                                              REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &hkey, nullptr);
        if (status == ERROR_SUCCESS) {
            const std::wstring wide_path = manifest_path.wstring();
            const DWORD byte_len = static_cast<DWORD>((wide_path.size() + 1) * sizeof(wchar_t));
            ::RegSetValueExW(hkey, nullptr, 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(wide_path.c_str()), byte_len);
            ::RegCloseKey(hkey);
        } else {
            return Error{ErrorCode::PermissionDenied,
                         "Manifest written, but HKCU registry registration failed."};
        }
    }
#endif

    return info;
}

Result<void> RemoveNativeHostManifest(BrowserType browser,
                                      const std::filesystem::path& override_root) {
    const auto manifest_path = ResolveManifestDirectory(browser, override_root) / ManifestFileName();
    std::error_code ec;
    if (std::filesystem::exists(manifest_path, ec)) {
        std::filesystem::remove(manifest_path, ec);
        if (ec) {
            return Error{ErrorCode::IoError, "Failed to remove manifest: " + ec.message()};
        }
    }

#if defined(_WIN32)
    if (override_root.empty()) {
        const std::wstring wide_key = Utf8ToWide(RegistryKeyForBrowser(browser));
        (void)::RegDeleteTreeW(HKEY_CURRENT_USER, wide_key.c_str());
    }
#endif

    return Result<void>::Ok();
}

ManifestInstallInfo InspectNativeHostManifest(BrowserType browser,
                                              const std::filesystem::path& override_root) {
    ManifestInstallInfo info;
    info.browser = browser;
    info.manifest_path = ResolveManifestDirectory(browser, override_root) / ManifestFileName();
    info.registry_key = RegistryKeyForBrowser(browser);
    std::error_code ec;
    info.installed = std::filesystem::is_regular_file(info.manifest_path, ec);
    return info;
}

}  // namespace rdm::browser
