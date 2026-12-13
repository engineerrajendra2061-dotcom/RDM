#include "rdm/core/logger.hpp"
#include "rdm/core/settings.hpp"
#include "rdm/core/version.hpp"
#include "rdm/database/database_connection.hpp"
#include "rdm/database/download_repository.hpp"
#include "rdm/networking/curl_global.hpp"
#include "rdm/platform/paths.hpp"
#include "rdm/queue/download_manager.hpp"
#include "rdm/scheduler/scheduler_service.hpp"

#include <iostream>
#include <string_view>

#if defined(RDM_WITH_UI)
#include "ui/themes/theme_manager.hpp"
#include "ui/windows/main_window.hpp"

#include <QApplication>
#endif

namespace {

void PrintVersion() {
    std::cout << rdm::core::kAppName << " v" << rdm::core::kAppVersion
              << " (" << rdm::core::PlatformName() << ")\n";
}

void PrintHelp() {
    std::cout << rdm::core::kAppName << " v" << rdm::core::kAppVersion << "\n"
              << "Usage: rdm [options]\n"
              << "Options:\n"
              << "  --version      Print application version and exit\n"
              << "  --help         Print this help message and exit\n"
              << "  --check-paths  Print resolved application directories and exit\n"
              << "  --minimized    Start minimized to system tray\n";
}

void PrintPaths() {
    const auto dirs = rdm::platform::GetAppDirectories();
    std::cout << "config_dir=" << dirs.config_dir.string() << "\n"
              << "data_dir=" << dirs.data_dir.string() << "\n"
              << "cache_dir=" << dirs.cache_dir.string() << "\n"
              << "downloads_dir=" << dirs.downloads_dir.string() << "\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    bool start_minimized_arg = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--version" || arg == "-v") {
            PrintVersion();
            return 0;
        }
        if (arg == "--help" || arg == "-h") {
            PrintHelp();
            return 0;
        }
        if (arg == "--check-paths") {
            PrintPaths();
            return 0;
        }
        if (arg == "--minimized") {
            start_minimized_arg = true;
        }
    }

    const auto dirs = rdm::platform::GetAppDirectories();
    rdm::core::Logger::Instance().SetLevel(rdm::core::LogLevel::Info);
    rdm::core::Logger::Instance().SetLogFile(dirs.data_dir / "logs" / "rdm.log");
    rdm::core::Logger::Instance().Log(
        rdm::core::LogLevel::Info,
        "app",
        "Starting " + std::string(rdm::core::kAppName) + " v" +
            std::string(rdm::core::kAppVersion));

    (void)rdm::networking::CurlGlobalGuard::Instance();

    rdm::core::AppSettings defaults;
    defaults.default_download_dir = dirs.downloads_dir.string();
    const auto settings_path = dirs.config_dir / "settings.json";
    auto settings_res = rdm::core::LoadSettingsFile(settings_path, defaults);
    rdm::core::AppSettings settings = settings_res.HasValue() ? settings_res.Value() : defaults;

    rdm::database::DatabaseConnection db;
    auto db_res = db.Open(dirs.data_dir / "rdm.db");
    if (!db_res) {
        std::cerr << "Failed to open SQLite database: " << db_res.GetError().message << "\n";
        return 1;
    }

    rdm::database::DownloadRepository repository(db);
    rdm::queue::DownloadManager manager(repository, settings);
    if (auto init_res = manager.Initialize(); !init_res) {
        rdm::core::Logger::Instance().Log(
            rdm::core::LogLevel::Warn, "app",
            "DownloadManager recovery warning: " + init_res.GetError().message);
    }

    rdm::scheduler::SchedulerService scheduler(repository, manager);
    scheduler.Start();

#if defined(RDM_WITH_UI)
    QApplication app(argc, argv);
    Q_INIT_RESOURCE(rdm_resources);
    QApplication::setApplicationName(QString::fromUtf8(
        rdm::core::kAppShortName.data(), static_cast<qsizetype>(rdm::core::kAppShortName.size())));
    QApplication::setApplicationDisplayName(QString::fromUtf8(
        rdm::core::kAppName.data(), static_cast<qsizetype>(rdm::core::kAppName.size())));
    QApplication::setApplicationVersion(QString::fromUtf8(
        rdm::core::kAppVersion.data(), static_cast<qsizetype>(rdm::core::kAppVersion.size())));
    QApplication::setOrganizationDomain(QStringLiteral("rdm.org"));

    rdm::ui::ThemeManager::ApplyTheme(app, settings.theme_mode);

    rdm::ui::MainWindow main_window(repository, manager, scheduler, settings, settings_path);
    if (!start_minimized_arg && !settings.start_minimized) {
        main_window.show();
    }

    const int rc = QApplication::exec();
    scheduler.Stop();
    manager.Shutdown();
    return rc;
#else
    (void)start_minimized_arg;
    std::cout << "RDM built in headless mode (RDM_BUILD_UI=OFF). Use --help for options.\n";
    scheduler.Stop();
    manager.Shutdown();
    return 0;
#endif
}
