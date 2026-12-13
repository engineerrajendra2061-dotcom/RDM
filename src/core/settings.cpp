#include "rdm/core/settings.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace rdm::core {

JsonObject AppSettings::ToJson() const {
    JsonObject cat_obj;
    for (const auto& [cat, dir] : category_folders) {
        cat_obj.emplace(cat, JsonValue(dir));
    }

    JsonObject proxy_obj;
    proxy_obj.emplace("mode", JsonValue(static_cast<int>(proxy.mode)));
    proxy_obj.emplace("host", JsonValue(proxy.host));
    proxy_obj.emplace("port", JsonValue(static_cast<int>(proxy.port)));
    proxy_obj.emplace("username", JsonValue(proxy.username));
    proxy_obj.emplace("password", JsonValue(proxy.password));

    JsonObject obj;
    obj.emplace("default_download_dir", JsonValue(default_download_dir));
    obj.emplace("organize_by_category", JsonValue(organize_by_category));
    obj.emplace("category_folders", JsonValue(std::move(cat_obj)));
    obj.emplace("max_simultaneous_downloads", JsonValue(max_simultaneous_downloads));
    obj.emplace("default_connections", JsonValue(default_connections));
    obj.emplace("global_speed_limit_bps", JsonValue(global_speed_limit_bps));
    obj.emplace("overwrite_policy", JsonValue(static_cast<int>(overwrite_policy)));
    obj.emplace("theme_mode", JsonValue(static_cast<int>(theme_mode)));
    obj.emplace("monitor_clipboard", JsonValue(monitor_clipboard));
    obj.emplace("minimize_to_tray", JsonValue(minimize_to_tray));
    obj.emplace("start_minimized", JsonValue(start_minimized));
    obj.emplace("show_notifications", JsonValue(show_notifications));
    obj.emplace("max_retries", JsonValue(max_retries));
    obj.emplace("retry_delay_seconds", JsonValue(retry_delay_seconds));
    obj.emplace("connect_timeout_seconds", JsonValue(connect_timeout_seconds));
    obj.emplace("user_agent", JsonValue(user_agent));
    obj.emplace("check_updates_on_startup", JsonValue(check_updates_on_startup));
    obj.emplace("proxy", JsonValue(std::move(proxy_obj)));
    return obj;
}

AppSettings AppSettings::FromJson(const JsonValue& json, const AppSettings& defaults) {
    AppSettings out = defaults;
    if (!json.IsObject()) {
        return out;
    }

    auto get_str = [&](std::string_view key, std::string& target) {
        if (const auto* val = json.Find(key); val != nullptr && val->IsString()) {
            target = val->AsString();
        }
    };
    auto get_bool = [&](std::string_view key, bool& target) {
        if (const auto* val = json.Find(key); val != nullptr && val->IsBool()) {
            target = val->AsBool();
        }
    };
    auto get_int = [&](std::string_view key, int min_v, int max_v, int& target) {
        if (const auto* val = json.Find(key); val != nullptr && val->IsNumber()) {
            target = std::clamp(static_cast<int>(val->AsInt()), min_v, max_v);
        }
    };

    get_str("default_download_dir", out.default_download_dir);
    get_bool("organize_by_category", out.organize_by_category);

    if (const auto* cats = json.Find("category_folders"); cats != nullptr && cats->IsObject()) {
        for (const auto& [k, v] : cats->AsObject()) {
            if (v.IsString()) {
                out.category_folders[k] = v.AsString();
            }
        }
    }

    get_int("max_simultaneous_downloads", 1, 20, out.max_simultaneous_downloads);
    get_int("default_connections", 1, 16, out.default_connections);

    if (const auto* lim = json.Find("global_speed_limit_bps"); lim != nullptr && lim->IsNumber()) {
        out.global_speed_limit_bps = static_cast<std::uint64_t>(std::max<std::int64_t>(0, lim->AsInt()));
    }

    if (const auto* ov = json.Find("overwrite_policy"); ov != nullptr && ov->IsNumber()) {
        const int raw = std::clamp(static_cast<int>(ov->AsInt()), 0, 3);
        out.overwrite_policy = static_cast<OverwritePolicy>(raw);
    }
    if (const auto* th = json.Find("theme_mode"); th != nullptr && th->IsNumber()) {
        const int raw = std::clamp(static_cast<int>(th->AsInt()), 0, 2);
        out.theme_mode = static_cast<ThemeMode>(raw);
    }

    get_bool("monitor_clipboard", out.monitor_clipboard);
    get_bool("minimize_to_tray", out.minimize_to_tray);
    get_bool("start_minimized", out.start_minimized);
    get_bool("show_notifications", out.show_notifications);
    get_int("max_retries", 0, 50, out.max_retries);
    get_int("retry_delay_seconds", 1, 300, out.retry_delay_seconds);
    get_int("connect_timeout_seconds", 3, 180, out.connect_timeout_seconds);
    get_str("user_agent", out.user_agent);
    get_bool("check_updates_on_startup", out.check_updates_on_startup);

    if (const auto* pr = json.Find("proxy"); pr != nullptr && pr->IsObject()) {
        if (const auto* m = pr->Find("mode"); m != nullptr && m->IsNumber()) {
            out.proxy.mode = static_cast<ProxyMode>(std::clamp(static_cast<int>(m->AsInt()), 0, 3));
        }
        if (const auto* h = pr->Find("host"); h != nullptr && h->IsString()) {
            out.proxy.host = h->AsString();
        }
        if (const auto* p = pr->Find("port"); p != nullptr && p->IsNumber()) {
            out.proxy.port = static_cast<std::uint16_t>(std::clamp<std::int64_t>(p->AsInt(), 1, 65535));
        }
        if (const auto* u = pr->Find("username"); u != nullptr && u->IsString()) {
            out.proxy.username = u->AsString();
        }
        if (const auto* pw = pr->Find("password"); pw != nullptr && pw->IsString()) {
            out.proxy.password = pw->AsString();
        }
    }

    return out;
}

Result<AppSettings> LoadSettingsFile(const std::filesystem::path& path,
                                     const AppSettings& defaults) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return defaults;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return Error{ErrorCode::IoError, "Failed to open settings file: " + path.string()};
    }

    std::ostringstream oss;
    oss << in.rdbuf();
    auto parsed = JsonValue::Parse(oss.str());
    if (!parsed) {
        return parsed.GetError();
    }
    return AppSettings::FromJson(parsed.Value(), defaults);
}

Result<void> SaveSettingsFile(const std::filesystem::path& path,
                              const AppSettings& settings) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return Error{ErrorCode::IoError,
                         "Failed to create settings directory: " + ec.message()};
        }
    }

    const std::filesystem::path tmp_path = path.string() + ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return Error{ErrorCode::IoError,
                         "Failed to write settings file: " + tmp_path.string()};
        }
        const std::string text = JsonValue(settings.ToJson()).Dump(2) + "\n";
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out.good()) {
            return Error{ErrorCode::IoError, "Write error while saving settings."};
        }
    }

    std::filesystem::rename(tmp_path, path, ec);
    if (ec) {
        std::filesystem::remove(tmp_path, ec);
        return Error{ErrorCode::IoError,
                     "Atomic rename failed while saving settings: " + ec.message()};
    }
    return Result<void>::Ok();
}

}  // namespace rdm::core
