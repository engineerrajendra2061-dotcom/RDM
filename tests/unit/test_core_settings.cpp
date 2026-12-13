#include "rdm/core/settings.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

TEST(CoreSettingsTest, SavesAndLoadsAtomically) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_settings_unit_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    rdm::core::AppSettings defaults;
    defaults.default_download_dir = "/tmp/downloads";

    rdm::core::AppSettings modified = defaults;
    modified.max_simultaneous_downloads = 5;
    modified.default_connections = 12;
    modified.global_speed_limit_bps = 1048576ULL;
    modified.overwrite_policy = rdm::core::OverwritePolicy::Overwrite;
    modified.theme_mode = rdm::core::ThemeMode::Light;
    modified.proxy.mode = rdm::core::ProxyMode::ManualHttp;
    modified.proxy.host = "127.0.0.1";
    modified.proxy.port = 8888;

    const std::filesystem::path file = dir / "settings.json";
    const auto save_res = rdm::core::SaveSettingsFile(file, modified);
    ASSERT_TRUE(save_res.HasValue());

    const auto load_res = rdm::core::LoadSettingsFile(file, defaults);
    std::filesystem::remove_all(dir, ec);

    ASSERT_TRUE(load_res.HasValue());
    EXPECT_EQ(load_res.Value().max_simultaneous_downloads, 5);
    EXPECT_EQ(load_res.Value().default_connections, 12);
    EXPECT_EQ(load_res.Value().global_speed_limit_bps, 1048576ULL);
    EXPECT_EQ(load_res.Value().overwrite_policy, rdm::core::OverwritePolicy::Overwrite);
    EXPECT_EQ(load_res.Value().theme_mode, rdm::core::ThemeMode::Light);
    EXPECT_EQ(load_res.Value().proxy.mode, rdm::core::ProxyMode::ManualHttp);
    EXPECT_EQ(load_res.Value().proxy.host, "127.0.0.1");
    EXPECT_EQ(load_res.Value().proxy.port, 8888);
}

}  // namespace
