#include "rdm/core/logger.hpp"
#include "rdm/core/version.hpp"
#include "rdm/platform/paths.hpp"

#include <iostream>
#include <string_view>

#if defined(RDM_WITH_UI)
#include <QApplication>
#include <QLabel>
#include <QMainWindow>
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
              << "  --check-paths  Print resolved application directories and exit\n";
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
    }

    const auto dirs = rdm::platform::GetAppDirectories();
    rdm::core::Logger::Instance().SetLevel(rdm::core::LogLevel::Info);
    rdm::core::Logger::Instance().SetLogFile(dirs.data_dir / "logs" / "rdm.log");
    rdm::core::Logger::Instance().Log(
        rdm::core::LogLevel::Info,
        "app",
        "Starting " + std::string(rdm::core::kAppName) + " v" +
            std::string(rdm::core::kAppVersion));

#if defined(RDM_WITH_UI)
    QApplication app(argc, argv);
    QApplication::setApplicationName(QString::fromUtf8(rdm::core::kAppShortName.data(),
                                                       static_cast<qsizetype>(rdm::core::kAppShortName.size())));
    QApplication::setApplicationDisplayName(QString::fromUtf8(rdm::core::kAppName.data(),
                                                              static_cast<qsizetype>(rdm::core::kAppName.size())));
    QApplication::setApplicationVersion(QString::fromUtf8(rdm::core::kAppVersion.data(),
                                                          static_cast<qsizetype>(rdm::core::kAppVersion.size())));
    QApplication::setOrganizationDomain(QStringLiteral("rdm.org"));

    QMainWindow main_window;
    main_window.setWindowTitle(QApplication::applicationDisplayName());
    main_window.resize(1120, 720);

    auto* status_banner = new QLabel(
        QStringLiteral("RDM — Rapid Download Manager (Foundation Build v%1)")
            .arg(QApplication::applicationVersion()),
        &main_window);
    status_banner->setAlignment(Qt::AlignCenter);
    main_window.setCentralWidget(status_banner);
    main_window.show();

    return QApplication::exec();
#else
    std::cout << "RDM built in headless mode (RDM_BUILD_UI=OFF). Use --help for options.\n";
    return 0;
#endif
}
