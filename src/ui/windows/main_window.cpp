#include "ui/windows/main_window.hpp"

#include "rdm/core/formatting.hpp"
#include "rdm/core/logger.hpp"
#include "rdm/core/version.hpp"
#include "rdm/security/url_validator.hpp"
#include "ui/dialogs/about_dialog.hpp"
#include "ui/dialogs/add_download_dialog.hpp"
#include "ui/dialogs/batch_download_dialog.hpp"
#include "ui/dialogs/browser_integration_dialog.hpp"
#include "ui/dialogs/download_properties_dialog.hpp"
#include "ui/dialogs/media_download_dialog.hpp"
#include "ui/dialogs/scheduler_dialog.hpp"
#include "ui/dialogs/settings_dialog.hpp"
#include "ui/themes/theme_manager.hpp"
#include "ui/widgets/progress_bar_delegate.hpp"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMetaObject>
#include <QMimeData>
#include <QSplitter>
#include <QStatusBar>
#include <QTableView>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>

namespace rdm::ui {

namespace {

constexpr int kFilterKindRole = Qt::UserRole + 10;
constexpr int kFilterValueRole = Qt::UserRole + 11;

enum SidebarFilterKind : int {
    FilterAll = 0,
    FilterStatus = 1,
    FilterCategory = 2
};

}  // namespace

MainWindow::MainWindow(rdm::database::DownloadRepository& repository,
                       rdm::queue::DownloadManager& manager,
                       rdm::scheduler::SchedulerService& scheduler,
                       rdm::core::AppSettings settings,
                       std::filesystem::path settings_path,
                       QWidget* parent)
    : QMainWindow(parent),
      repository_(repository),
      manager_(manager),
      scheduler_(scheduler),
      settings_(std::move(settings)),
      settings_path_(std::move(settings_path)) {
    setWindowTitle(QStringLiteral("RDM — Rapid Download Manager"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/rdm.svg")));
    resize(1240, 760);
    setMinimumSize(920, 560);
    setAcceptDrops(true);

    SetupMenuBar();
    SetupToolBar();
    SetupCentralLayout();
    SetupStatusBar();
    SetupSystemTray();
    WireManagerObserver();
    StartBrowserIpcServer();

    if (auto* clipboard = QApplication::clipboard()) {
        connect(clipboard, &QClipboard::dataChanged, this, &MainWindow::OnClipboardChanged);
    }

    refresh_timer_ = new QTimer(this);
    refresh_timer_->setInterval(500);
    connect(refresh_timer_, &QTimer::timeout, this, &MainWindow::RefreshStatusBar);
    refresh_timer_->start();

    RefreshTable();
    RefreshStatusBar();
}

MainWindow::~MainWindow() {
    ipc_server_.Stop();
    manager_.SetObserver({});
}

void MainWindow::SetupMenuBar() {
    auto* file_menu = menuBar()->addMenu(QStringLiteral("&File"));
    file_menu->addAction(QStringLiteral("&Add Download..."), QKeySequence(QStringLiteral("Ctrl+N")),
                         this, [this]() { OnAddDownload(); });
    file_menu->addAction(QStringLiteral("Add &Batch..."), QKeySequence(QStringLiteral("Ctrl+B")),
                         this, &MainWindow::OnAddBatch);
    file_menu->addSeparator();
    file_menu->addAction(QStringLiteral("&Export History (JSON)..."), this,
                         &MainWindow::OnExportHistory);
    file_menu->addAction(QStringLiteral("&Import History (JSON)..."), this,
                         &MainWindow::OnImportHistory);
    file_menu->addSeparator();
    file_menu->addAction(QStringLiteral("&Quit"), QKeySequence::Quit, this, [this]() {
        force_quit_ = true;
        close();
    });

    auto* downloads_menu = menuBar()->addMenu(QStringLiteral("&Downloads"));
    downloads_menu->addAction(QStringLiteral("&Pause Selected"), this, &MainWindow::OnPauseSelected);
    downloads_menu->addAction(QStringLiteral("&Resume Selected"), this, &MainWindow::OnResumeSelected);
    downloads_menu->addAction(QStringLiteral("Re&try Selected"), this, &MainWindow::OnRetrySelected);
    downloads_menu->addAction(QStringLiteral("&Cancel Selected"), this, &MainWindow::OnCancelSelected);
    downloads_menu->addSeparator();
    downloads_menu->addAction(QStringLiteral("Pause &All"), this, &MainWindow::OnPauseAll);
    downloads_menu->addAction(QStringLiteral("Resume A&ll"), this, &MainWindow::OnResumeAll);
    downloads_menu->addAction(QStringLiteral("Clear &Completed"), this, &MainWindow::OnClearCompleted);

    auto* tools_menu = menuBar()->addMenu(QStringLiteral("&Tools"));
    tools_menu->addAction(QStringLiteral("&Media Stream Inspector..."), this,
                          &MainWindow::OnOpenMediaInspector);
    tools_menu->addAction(QStringLiteral("Download &Scheduler..."), this,
                          &MainWindow::OnOpenScheduler);
    tools_menu->addAction(QStringLiteral("&Browser Integration..."), this,
                          &MainWindow::OnOpenBrowserIntegration);
    tools_menu->addSeparator();
    tools_menu->addAction(QStringLiteral("&Settings..."), QKeySequence::Preferences, this,
                          &MainWindow::OnOpenSettings);

    auto* help_menu = menuBar()->addMenu(QStringLiteral("&Help"));
    help_menu->addAction(QStringLiteral("&About RDM..."), this, &MainWindow::OnOpenAbout);
}

void MainWindow::SetupToolBar() {
    auto* toolbar = addToolBar(QStringLiteral("Main Toolbar"));
    toolbar->setMovable(false);

    toolbar->addAction(QStringLiteral("+ Add Download"), this, [this]() { OnAddDownload(); });
    toolbar->addAction(QStringLiteral("Add Batch"), this, &MainWindow::OnAddBatch);
    toolbar->addSeparator();
    toolbar->addAction(QStringLiteral("Resume"), this, &MainWindow::OnResumeSelected);
    toolbar->addAction(QStringLiteral("Pause"), this, &MainWindow::OnPauseSelected);
    toolbar->addAction(QStringLiteral("Delete"), this, &MainWindow::OnDeleteSelected);
    toolbar->addSeparator();
    toolbar->addAction(QStringLiteral("Media"), this, &MainWindow::OnOpenMediaInspector);
    toolbar->addAction(QStringLiteral("Scheduler"), this, &MainWindow::OnOpenScheduler);
    toolbar->addAction(QStringLiteral("Browsers"), this, &MainWindow::OnOpenBrowserIntegration);
    toolbar->addAction(QStringLiteral("Settings"), this, &MainWindow::OnOpenSettings);
    toolbar->addSeparator();

    search_edit_ = new QLineEdit(this);
    search_edit_->setPlaceholderText(QStringLiteral("Search filename or URL..."));
    search_edit_->setClearButtonEnabled(true);
    search_edit_->setMaximumWidth(280);
    connect(search_edit_, &QLineEdit::textChanged, this, &MainWindow::OnSearchTextChanged);
    toolbar->addWidget(search_edit_);
}

void MainWindow::SetupCentralLayout() {
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    sidebar_ = new QListWidget(splitter);
    sidebar_->setObjectName(QStringLiteral("sidebar"));
    sidebar_->setMinimumWidth(190);
    sidebar_->setMaximumWidth(260);

    auto add_sidebar_entry = [this](const QString& label, SidebarFilterKind kind, int val) {
        auto* item = new QListWidgetItem(label, sidebar_);
        item->setData(kFilterKindRole, static_cast<int>(kind));
        item->setData(kFilterValueRole, val);
    };

    add_sidebar_entry(QStringLiteral("All Downloads"), FilterAll, 0);
    add_sidebar_entry(QStringLiteral("Downloading"), FilterStatus,
                      static_cast<int>(rdm::downloads::DownloadStatus::Downloading));
    add_sidebar_entry(QStringLiteral("Completed"), FilterStatus,
                      static_cast<int>(rdm::downloads::DownloadStatus::Completed));
    add_sidebar_entry(QStringLiteral("Queued"), FilterStatus,
                      static_cast<int>(rdm::downloads::DownloadStatus::Queued));
    add_sidebar_entry(QStringLiteral("Paused"), FilterStatus,
                      static_cast<int>(rdm::downloads::DownloadStatus::Paused));
    add_sidebar_entry(QStringLiteral("Failed"), FilterStatus,
                      static_cast<int>(rdm::downloads::DownloadStatus::Failed));

    auto* sep = new QListWidgetItem(QStringLiteral("─── Categories ───"), sidebar_);
    sep->setFlags(Qt::NoItemFlags);

    add_sidebar_entry(QStringLiteral("Documents"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Documents));
    add_sidebar_entry(QStringLiteral("Videos"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Videos));
    add_sidebar_entry(QStringLiteral("Music"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Music));
    add_sidebar_entry(QStringLiteral("Programs"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Programs));
    add_sidebar_entry(QStringLiteral("Archives"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Archives));
    add_sidebar_entry(QStringLiteral("Images"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Images));
    add_sidebar_entry(QStringLiteral("Development"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Development));
    add_sidebar_entry(QStringLiteral("Other"), FilterCategory,
                      static_cast<int>(rdm::downloads::FileCategory::Other));

    sidebar_->setCurrentRow(0);
    connect(sidebar_, &QListWidget::currentItemChanged, this, &MainWindow::OnSidebarItemChanged);

    table_model_ = new DownloadTableModel(this);
    table_view_ = new QTableView(splitter);
    table_view_->setModel(table_model_);
    table_view_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_view_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_view_->setAlternatingRowColors(true);
    table_view_->setShowGrid(false);
    table_view_->verticalHeader()->setVisible(false);
    table_view_->verticalHeader()->setDefaultSectionSize(34);
    table_view_->horizontalHeader()->setStretchLastSection(true);
    table_view_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table_view_->setColumnWidth(DownloadTableModel::ColFilename, 260);
    table_view_->setColumnWidth(DownloadTableModel::ColSize, 92);
    table_view_->setColumnWidth(DownloadTableModel::ColDownloaded, 96);
    table_view_->setColumnWidth(DownloadTableModel::ColProgress, 140);
    table_view_->setColumnWidth(DownloadTableModel::ColSpeed, 100);
    table_view_->setColumnWidth(DownloadTableModel::ColRemaining, 86);
    table_view_->setColumnWidth(DownloadTableModel::ColStatus, 96);
    table_view_->setColumnWidth(DownloadTableModel::ColCategory, 96);

    table_view_->setItemDelegateForColumn(DownloadTableModel::ColProgress,
                                          new ProgressBarDelegate(table_view_));
    table_view_->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(table_view_, &QTableView::customContextMenuRequested, this,
            &MainWindow::OnTableContextMenu);
    connect(table_view_, &QTableView::doubleClicked, this, [this](const QModelIndex&) {
        OnShowProperties();
    });

    splitter->addWidget(sidebar_);
    splitter->addWidget(table_view_);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({210, 1030});

    setCentralWidget(splitter);
}

void MainWindow::SetupStatusBar() {
    speed_label_ = new QLabel(QStringLiteral("Speed: 0 B/s"), this);
    active_label_ = new QLabel(QStringLiteral("Active: 0"), this);
    total_label_ = new QLabel(QStringLiteral("Downloaded: 0 B"), this);
    ipc_label_ = new QLabel(QStringLiteral("Browser IPC: Idle"), this);

    statusBar()->addWidget(speed_label_, 1);
    statusBar()->addWidget(active_label_, 1);
    statusBar()->addWidget(total_label_, 1);
    statusBar()->addPermanentWidget(ipc_label_);
}

void MainWindow::SetupSystemTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }

    tray_menu_ = new QMenu(this);
    tray_menu_->addAction(QStringLiteral("Show RDM"), this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    tray_menu_->addAction(QStringLiteral("Add Download..."), this, [this]() {
        showNormal();
        OnAddDownload();
    });
    tray_menu_->addSeparator();
    tray_menu_->addAction(QStringLiteral("Pause All"), this, &MainWindow::OnPauseAll);
    tray_menu_->addAction(QStringLiteral("Resume All"), this, &MainWindow::OnResumeAll);
    tray_menu_->addSeparator();
    tray_menu_->addAction(QStringLiteral("Quit RDM"), this, [this]() {
        force_quit_ = true;
        close();
    });

    tray_icon_ = new QSystemTrayIcon(QIcon(QStringLiteral(":/icons/rdm.svg")), this);
    tray_icon_->setToolTip(QStringLiteral("RDM — Rapid Download Manager"));
    tray_icon_->setContextMenu(tray_menu_);
    connect(tray_icon_, &QSystemTrayIcon::activated, this, &MainWindow::OnTrayActivated);
    tray_icon_->show();
}

void MainWindow::WireManagerObserver() {
    rdm::queue::ManagerObserver observer;
    observer.on_added = [this](const rdm::queue::DownloadViewRow&) {
        QMetaObject::invokeMethod(this, [this]() { RefreshTable(); }, Qt::QueuedConnection);
    };
    observer.on_updated = [this](const rdm::queue::DownloadViewRow& row) {
        QMetaObject::invokeMethod(
            this,
            [this, row]() {
                if (!status_filter_.has_value() && !category_filter_.has_value() &&
                    search_text_.empty()) {
                    table_model_->UpsertRow(row);
                } else {
                    RefreshTable();
                }
            },
            Qt::QueuedConnection);
    };
    observer.on_removed = [this](const std::string& id) {
        QMetaObject::invokeMethod(
            this, [this, id]() { table_model_->RemoveById(id); }, Qt::QueuedConnection);
    };
    observer.on_completed = [this](const rdm::downloads::DownloadItem& item) {
        const QString name = QString::fromStdString(item.filename);
        QMetaObject::invokeMethod(
            this,
            [this, name]() {
                ShowTrayNotice(QStringLiteral("Download Completed"), name);
                RefreshTable();
                RefreshStatusBar();
            },
            Qt::QueuedConnection);
    };
    observer.on_failed = [this](const rdm::downloads::DownloadItem& item) {
        const QString name = QString::fromStdString(item.filename);
        const QString err = QString::fromStdString(item.error_message);
        QMetaObject::invokeMethod(
            this,
            [this, name, err]() {
                ShowTrayNotice(QStringLiteral("Download Failed"),
                               QStringLiteral("%1: %2").arg(name, err));
                RefreshTable();
                RefreshStatusBar();
            },
            Qt::QueuedConnection);
    };
    manager_.SetObserver(std::move(observer));
}

void MainWindow::StartBrowserIpcServer() {
    const std::string endpoint = rdm::browser::DefaultIpcEndpoint();
    auto res = ipc_server_.Start(
        endpoint, [this](const rdm::browser::IpcRequest& req) -> rdm::browser::IpcResponse {
            rdm::browser::IpcResponse resp;
            if (req.command == "ping") {
                resp.ok = true;
                resp.data["version"] = std::string(rdm::core::kAppVersion);
                return resp;
            }
            if (req.command == "status") {
                const auto stats = manager_.GetGlobalStats();
                resp.ok = true;
                resp.data["active"] = stats.active_count;
                resp.data["queued"] = stats.queued_count;
                resp.data["speed_bps"] = stats.total_speed_bps;
                return resp;
            }
            if (req.command == "add_download") {
                const auto* url_val = rdm::core::JsonValue(req.payload).Find("url");
                if (url_val == nullptr || !url_val->IsString()) {
                    resp.ok = false;
                    resp.error = "Missing url field";
                    return resp;
                }
                const QString url = QString::fromStdString(url_val->AsString());
                QString filename;
                if (const auto* fn_val = rdm::core::JsonValue(req.payload).Find("filename");
                    fn_val != nullptr && fn_val->IsString()) {
                    filename = QString::fromStdString(fn_val->AsString());
                }
                QMetaObject::invokeMethod(
                    this,
                    [this, url, filename]() { AddUrlFromExternal(url, filename); },
                    Qt::QueuedConnection);
                resp.ok = true;
                resp.data["accepted"] = true;
                return resp;
            }
            resp.ok = false;
            resp.error = "Unknown IPC command: " + req.command;
            return resp;
        });

    if (res.ok()) {
        ipc_label_->setText(QStringLiteral("Browser IPC: Ready"));
    } else {
        ipc_label_->setText(QStringLiteral("Browser IPC: Offline"));
        rdm::core::Logger::Instance().Log(
            rdm::core::LogLevel::Warning, "ui",
            "Browser IPC failed to start: " + res.error().message);
    }
}

void MainWindow::AddUrlFromExternal(const QString& url, const QString& suggested_filename) {
    rdm::queue::AddDownloadRequest req;
    req.url = url.toStdString();
    req.destination_dir = settings_.default_download_dir;
    req.filename = suggested_filename.toStdString();
    req.max_connections = settings_.default_connections;
    req.start_immediately = true;
    auto res = manager_.AddDownload(req);
    if (!res.ok()) {
        ShowTrayNotice(QStringLiteral("Browser Capture Rejected"),
                       QString::fromStdString(res.error().message));
        return;
    }
    if (res.value().is_duplicate) {
        ShowTrayNotice(QStringLiteral("Duplicate URL"),
                       QStringLiteral("Already tracked: %1")
                           .arg(QString::fromStdString(res.value().item.filename)));
    } else {
        ShowTrayNotice(QStringLiteral("Download Queued"),
                       QString::fromStdString(res.value().item.filename));
    }
    RefreshTable();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!force_quit_ && settings_.minimize_to_tray && tray_icon_ != nullptr &&
        tray_icon_->isVisible()) {
        hide();
        ShowTrayNotice(QStringLiteral("RDM is still running"),
                       QStringLiteral("Minimized to the system tray. Active downloads continue."));
        event->ignore();
        return;
    }
    ipc_server_.Stop();
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls() || event->mimeData()->hasText()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    QString dropped_url;
    if (event->mimeData()->hasUrls() && !event->mimeData()->urls().isEmpty()) {
        dropped_url = event->mimeData()->urls().first().toString();
    } else if (event->mimeData()->hasText()) {
        dropped_url = event->mimeData()->text().trimmed();
    }
    if (!dropped_url.isEmpty() &&
        rdm::security::ValidateDownloadUrl(dropped_url.toStdString()).ok()) {
        OnAddDownload(dropped_url);
        event->acceptProposedAction();
    }
}

void MainWindow::OnAddDownload(const QString& prefill_url) {
    AddDownloadDialog dialog(settings_, prefill_url, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto req = dialog.BuildRequest();
    if (!req.has_value()) {
        return;
    }
    auto res = manager_.AddDownload(*req);
    if (!res.ok()) {
        QMessageBox::warning(this, QStringLiteral("Add Download Failed"),
                             QString::fromStdString(res.error().message));
        return;
    }
    if (res.value().is_duplicate) {
        const auto choice = QMessageBox::question(
            this, QStringLiteral("Duplicate Download Detected"),
            QStringLiteral("This URL is already in your download list (%1). Download again anyway?")
                .arg(QString::fromStdString(res.value().item.filename)));
        if (choice == QMessageBox::Yes) {
            auto dup_req = *req;
            dup_req.allow_duplicate = true;
            (void)manager_.AddDownload(dup_req);
        }
    }
    RefreshTable();
}

void MainWindow::OnAddBatch() {
    BatchDownloadDialog dialog(settings_, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto requests = dialog.BuildRequests();
    if (requests.empty()) {
        return;
    }
    auto res = manager_.AddBatch(requests);
    if (!res.ok()) {
        QMessageBox::warning(this, QStringLiteral("Batch Add Failed"),
                             QString::fromStdString(res.error().message));
    }
    RefreshTable();
}

void MainWindow::OnOpenMediaInspector() {
    MediaDownloadDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto variant = dialog.SelectedVariant();
    if (!variant.has_value()) {
        return;
    }
    OnAddDownload(QString::fromStdString(variant->url));
}

void MainWindow::OnOpenScheduler() {
    SchedulerDialog dialog(scheduler_, this);
    dialog.exec();
}

void MainWindow::OnOpenBrowserIntegration() {
    BrowserIntegrationDialog dialog(this);
    dialog.exec();
}

void MainWindow::OnOpenSettings() {
    SettingsDialog dialog(settings_, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    settings_ = dialog.UpdatedSettings();
    manager_.UpdateSettings(settings_);
    if (auto* app = qobject_cast<QApplication*>(QApplication::instance())) {
        ThemeManager::ApplyTheme(*app, settings_.theme_mode);
    }
    auto save_res = rdm::core::SaveSettingsFile(settings_path_, settings_);
    if (!save_res.ok()) {
        QMessageBox::warning(this, QStringLiteral("Save Settings"),
                             QString::fromStdString(save_res.error().message));
    }
}

void MainWindow::OnOpenAbout() {
    AboutDialog dialog(this);
    dialog.exec();
}

std::optional<std::string> MainWindow::SelectedDownloadId() const {
    const auto index = table_view_->currentIndex();
    if (!index.isValid()) {
        return std::nullopt;
    }
    const std::string id = table_model_->IdAt(index.row());
    if (id.empty()) {
        return std::nullopt;
    }
    return id;
}

void MainWindow::OnPauseSelected() {
    if (const auto id = SelectedDownloadId()) {
        (void)manager_.PauseDownload(*id);
        RefreshTable();
    }
}

void MainWindow::OnResumeSelected() {
    if (const auto id = SelectedDownloadId()) {
        (void)manager_.ResumeDownload(*id);
        RefreshTable();
    }
}

void MainWindow::OnRetrySelected() {
    if (const auto id = SelectedDownloadId()) {
        (void)manager_.RetryDownload(*id);
        RefreshTable();
    }
}

void MainWindow::OnCancelSelected() {
    if (const auto id = SelectedDownloadId()) {
        (void)manager_.CancelDownload(*id);
        RefreshTable();
    }
}

void MainWindow::OnDeleteSelected() {
    const auto id = SelectedDownloadId();
    if (!id.has_value()) {
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Remove Download"),
        QStringLiteral("Remove the selected entry from RDM?"),
        QMessageBox::Yes | QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        (void)manager_.DeleteDownload(*id, false);
        RefreshTable();
    }
}

void MainWindow::OnOpenSelectedFile() {
    const auto id = SelectedDownloadId();
    if (!id.has_value()) {
        return;
    }
    const auto row = manager_.GetDownload(*id);
    if (row.has_value()) {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(QString::fromStdString(row->item.FinalFilePath().string())));
    }
}

void MainWindow::OnOpenSelectedFolder() {
    const auto id = SelectedDownloadId();
    if (!id.has_value()) {
        return;
    }
    const auto row = manager_.GetDownload(*id);
    if (row.has_value()) {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(QString::fromStdString(row->item.destination_dir.string())));
    }
}

void MainWindow::OnShowProperties() {
    const auto id = SelectedDownloadId();
    if (!id.has_value()) {
        return;
    }
    const auto row = manager_.GetDownload(*id);
    if (!row.has_value()) {
        return;
    }
    DownloadPropertiesDialog dialog(row->item, this);
    dialog.exec();
}

void MainWindow::OnPauseAll() {
    manager_.PauseAll();
    RefreshTable();
}

void MainWindow::OnResumeAll() {
    manager_.ResumeAll();
    RefreshTable();
}

void MainWindow::OnClearCompleted() {
    const int removed = manager_.ClearCompleted();
    statusBar()->showMessage(
        QStringLiteral("Cleared %1 completed download(s).").arg(removed), 3000);
    RefreshTable();
}

void MainWindow::OnExportHistory() {
    const QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Export Download History"), QStringLiteral("rdm-history.json"),
        QStringLiteral("JSON Files (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    const auto res = repository_.ExportHistoryJson(path.toStdString());
    if (!res.ok()) {
        QMessageBox::warning(this, QStringLiteral("Export Failed"),
                             QString::fromStdString(res.error().message));
    } else {
        statusBar()->showMessage(QStringLiteral("History exported successfully."), 3000);
    }
}

void MainWindow::OnImportHistory() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import Download History"), {},
        QStringLiteral("JSON Files (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    const auto res = repository_.ImportHistoryJson(path.toStdString());
    if (!res.ok()) {
        QMessageBox::warning(this, QStringLiteral("Import Failed"),
                             QString::fromStdString(res.error().message));
    } else {
        (void)manager_.Initialize();
        RefreshTable();
        statusBar()->showMessage(
            QStringLiteral("Imported %1 record(s).").arg(res.value()), 4000);
    }
}

void MainWindow::OnSidebarItemChanged(QListWidgetItem* current, QListWidgetItem*) {
    if (current == nullptr || !(current->flags() & Qt::ItemIsSelectable)) {
        return;
    }
    const auto kind = static_cast<SidebarFilterKind>(current->data(kFilterKindRole).toInt());
    const int value = current->data(kFilterValueRole).toInt();

    status_filter_.reset();
    category_filter_.reset();
    if (kind == FilterStatus) {
        status_filter_ = static_cast<rdm::downloads::DownloadStatus>(value);
    } else if (kind == FilterCategory) {
        category_filter_ = static_cast<rdm::downloads::FileCategory>(value);
    }
    RefreshTable();
}

void MainWindow::OnSearchTextChanged(const QString& text) {
    search_text_ = text.trimmed().toStdString();
    RefreshTable();
}

void MainWindow::OnTableContextMenu(const QPoint& pos) {
    if (!SelectedDownloadId().has_value()) {
        return;
    }
    QMenu menu(this);
    menu.addAction(QStringLiteral("Resume"), this, &MainWindow::OnResumeSelected);
    menu.addAction(QStringLiteral("Pause"), this, &MainWindow::OnPauseSelected);
    menu.addAction(QStringLiteral("Retry"), this, &MainWindow::OnRetrySelected);
    menu.addAction(QStringLiteral("Cancel"), this, &MainWindow::OnCancelSelected);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Open File"), this, &MainWindow::OnOpenSelectedFile);
    menu.addAction(QStringLiteral("Open Containing Folder"), this, &MainWindow::OnOpenSelectedFolder);
    menu.addAction(QStringLiteral("Properties..."), this, &MainWindow::OnShowProperties);
    menu.addSeparator();
    menu.addAction(QStringLiteral("Delete"), this, &MainWindow::OnDeleteSelected);
    menu.exec(table_view_->viewport()->mapToGlobal(pos));
}

void MainWindow::OnClipboardChanged() {
    if (!settings_.monitor_clipboard) {
        return;
    }
    const auto* clipboard = QApplication::clipboard();
    if (clipboard == nullptr) {
        return;
    }
    const QString text = clipboard->text().trimmed();
    if (text.isEmpty() || text == last_clipboard_url_ || text.contains('\n')) {
        return;
    }
    if (rdm::security::ValidateDownloadUrl(text.toStdString()).ok()) {
        last_clipboard_url_ = text;
        ShowTrayNotice(QStringLiteral("Downloadable URL Copied"),
                       QStringLiteral("Click Add Download to capture: %1").arg(text.left(80)));
    }
}

void MainWindow::OnTrayActivated(QSystemTrayIcon::ActivationReason reason) {
    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
        if (isVisible()) {
            hide();
        } else {
            showNormal();
            raise();
            activateWindow();
        }
    }
}

void MainWindow::RefreshTable() {
    auto rows = manager_.ListDownloads(search_text_, status_filter_, category_filter_);
    table_model_->SetRows(std::move(rows));
}

void MainWindow::RefreshStatusBar() {
    const auto stats = manager_.GetGlobalStats();
    speed_label_->setText(
        QStringLiteral("Speed: %1")
            .arg(QString::fromStdString(rdm::core::FormatSpeed(stats.total_speed_bps))));
    active_label_->setText(
        QStringLiteral("Active: %1  |  Queued: %2").arg(stats.active_count).arg(stats.queued_count));
    total_label_->setText(
        QStringLiteral("Downloaded: %1")
            .arg(QString::fromStdString(rdm::core::FormatBytes(stats.total_downloaded_bytes))));
}

void MainWindow::ShowTrayNotice(const QString& title, const QString& message) {
    if (settings_.show_notifications && tray_icon_ != nullptr && tray_icon_->isVisible()) {
        tray_icon_->showMessage(title, message, QSystemTrayIcon::Information, 3500);
    }
}

}  // namespace rdm::ui
