#pragma once

#include "rdm/media/media_types.hpp"

#include <QDialog>
#include <optional>

class QLabel;
class QLineEdit;
class QTableWidget;

namespace rdm::ui {

class MediaDownloadDialog : public QDialog {
    Q_OBJECT

public:
    explicit MediaDownloadDialog(QWidget* parent = nullptr);

    [[nodiscard]] std::optional<rdm::media::MediaVariant> SelectedVariant() const;

private slots:
    void OnInspect();
    void OnAccept();

private:
    QLineEdit* url_edit_{nullptr};
    QLabel* status_label_{nullptr};
    QTableWidget* table_{nullptr};
    std::optional<rdm::media::MediaInspectResult> last_result_;
    std::optional<rdm::media::MediaVariant> selected_variant_;
};

}  // namespace rdm::ui
