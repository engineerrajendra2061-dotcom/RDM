#pragma once

#include "rdm/core/settings.hpp"
#include "rdm/queue/download_manager.hpp"

#include <QDialog>
#include <vector>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;

namespace rdm::ui {

class BatchDownloadDialog : public QDialog {
    Q_OBJECT

public:
    explicit BatchDownloadDialog(const rdm::core::AppSettings& settings,
                                 QWidget* parent = nullptr);

    [[nodiscard]] std::vector<rdm::queue::AddDownloadRequest> BuildRequests() const;

private slots:
    void OnImportFile();
    void OnAccept();

private:
    rdm::core::AppSettings settings_;
    QPlainTextEdit* urls_edit_{nullptr};
    QLineEdit* dir_edit_{nullptr};
    QCheckBox* start_now_check_{nullptr};
    std::vector<rdm::queue::AddDownloadRequest> requests_;
};

}  // namespace rdm::ui
