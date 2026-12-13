#pragma once

#include "rdm/browser/ipc_transport.hpp"
#include "rdm/core/settings.hpp"
#include "rdm/database/download_repository.hpp"
#include "rdm/downloads/download_types.hpp"
#include "rdm/queue/download_manager.hpp"
#include "rdm/scheduler/scheduler_service.hpp"
#include "ui/models/download_table_model.hpp"

#include <QMainWindow>
#include <QSystemTrayIcon>
#include <filesystem>
#include <optional>
#include <string>

class QCloseEvent;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QTableView;
class QTimer;

namespace rdm::ui {

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(rdm::database::DownloadRepository& repository,
               rdm::queue::DownloadManager& manager,
               rdm::scheduler::SchedulerService& scheduler,
               rdm::core::AppSettings settings,
               std::filesystem::path settings_path,
               QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void OnAddDownload(const QString& prefill_url = {});
    void OnAddBatch();
    void OnOpenMediaInspector();
    void OnOpenScheduler();
    void OnOpenBrowserIntegration();
    void OnOpenSettings();
    void OnOpenAbout();

    void OnPauseSelected();
    void OnResumeSelected();
    void OnRetrySelected();
    void OnCancelSelected();
    void OnDeleteSelected();
    void OnOpenSelectedFile();
    void OnOpenSelectedFolder();
    void OnShowProperties();

    void OnPauseAll();
    void OnResumeAll();
    void OnClearCompleted();
    void OnExportHistory();
    void OnImportHistory();

    void OnSidebarItemChanged(QListWidgetItem* current, QListWidgetItem* previous);
    void OnSearchTextChanged(const QString& text);
    void OnTableContextMenu(const QPoint& pos);
    void OnClipboardChanged();
    void OnTrayActivated(QSystemTrayIcon::ActivationReason reason);
    void RefreshTable();
    void RefreshStatusBar();

private:
    void SetupMenuBar();
    void SetupToolBar();
    void SetupCentralLayout();
    void SetupStatusBar();
    void SetupSystemTray();
    void StartBrowserIpcServer();
    void WireManagerObserver();

    [[nodiscard]] std::optional<std::string> SelectedDownloadId() const;
    void ShowTrayNotice(const QString& title, const QString& message);
    void AddUrlFromExternal(const QString& url, const QString& suggested_filename = {});

    rdm::database::DownloadRepository& repository_;
    rdm::queue::DownloadManager& manager_;
    rdm::scheduler::SchedulerService& scheduler_;
    rdm::core::AppSettings settings_;
    std::filesystem::path settings_path_;

    DownloadTableModel* table_model_{nullptr};
    QListWidget* sidebar_{nullptr};
    QTableView* table_view_{nullptr};
    QLineEdit* search_edit_{nullptr};

    QLabel* speed_label_{nullptr};
    QLabel* active_label_{nullptr};
    QLabel* total_label_{nullptr};
    QLabel* ipc_label_{nullptr};

    QSystemTrayIcon* tray_icon_{nullptr};
    QMenu* tray_menu_{nullptr};
    QTimer* refresh_timer_{nullptr};

    std::optional<rdm::downloads::DownloadStatus> status_filter_;
    std::optional<rdm::downloads::FileCategory> category_filter_;
    std::string search_text_;
    QString last_clipboard_url_;
    bool force_quit_{false};

    rdm::browser::IpcServer ipc_server_;
};

}  // namespace rdm::ui
