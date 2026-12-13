#pragma once

#include "rdm/core/json.hpp"
#include "rdm/core/result.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace rdm::core {

enum class OverwritePolicy : std::uint8_t {
    AutoRename = 0,
    Ask = 1,
    Overwrite = 2,
    Skip = 3
};

enum class ThemeMode : std::uint8_t {
    System = 0,
    Light = 1,
    Dark = 2
};

enum class ProxyMode : std::uint8_t {
    System = 0,
    None = 1,
    ManualHttp = 2,
    ManualSocks5 = 3
};

struct ProxySettings {
    ProxyMode mode{ProxyMode::System};
    std::string host;
    std::uint16_t port{8080};
    std::string username;
    std::string password;
};

struct AppSettings {
    std::string default_download_dir;
    bool organize_by_category{true};
    std::map<std::string, std::string> category_folders;

    int max_simultaneous_downloads{3};
    int default_connections{8};
    std::uint64_t global_speed_limit_bps{0};

    OverwritePolicy overwrite_policy{OverwritePolicy::AutoRename};
    ThemeMode theme_mode{ThemeMode::Dark};

    bool monitor_clipboard{true};
    bool minimize_to_tray{true};
    bool start_minimized{false};
    bool show_notifications{true};

    int max_retries{5};
    int retry_delay_seconds{5};
    int connect_timeout_seconds{20};
    std::string user_agent{"RDM/0.1.0"};

    bool check_updates_on_startup{false};
    ProxySettings proxy;

    [[nodiscard]] JsonObject ToJson() const;
    static AppSettings FromJson(const JsonValue& json, const AppSettings& defaults);
};

[[nodiscard]] Result<AppSettings> LoadSettingsFile(const std::filesystem::path& path,
                                                   const AppSettings& defaults);
[[nodiscard]] Result<void> SaveSettingsFile(const std::filesystem::path& path,
                                            const AppSettings& settings);

}  // namespace rdm::core
