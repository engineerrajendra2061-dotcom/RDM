#pragma once

#include "rdm/core/settings.hpp"
#include "rdm/queue/download_manager.hpp"

#include <QDialog>
#include <optional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace rdm::ui {

class AddDownloadDialog : public QDialog {
    Q_OBJECT

public:
    explicit AddDownloadDialog(const rdm::core::AppSettings& settings,
                               const QString& initial_url = {},
                               QWidget* parent = nullptr);

    [[nodiscard]] std::optional<rdm::queue::AddDownloadRequest> BuildRequest() const;

private slots:
    void OnProbeUrl();
    void OnBrowseFolder();
    void OnAccept();

private:
    rdm::core::AppSettings settings_;
    QLineEdit* url_edit_{nullptr};
    QLineEdit* filename_edit_{nullptr};
    QLineEdit* dir_edit_{nullptr};
    QLineEdit* sha256_edit_{nullptr};
    QSpinBox* connections_spin_{nullptr};
    QSpinBox* speed_limit_spin_{nullptr};
    QCheckBox* start_now_check_{nullptr};
    QLabel* probe_status_label_{nullptr};
    std::optional<rdm::queue::AddDownloadRequest> built_request_;
};

}  // namespace rdm::ui
