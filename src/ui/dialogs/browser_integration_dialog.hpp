#pragma once

#include <QDialog>

class QLineEdit;
class QTableWidget;

namespace rdm::ui {

class BrowserIntegrationDialog : public QDialog {
    Q_OBJECT

public:
    explicit BrowserIntegrationDialog(QWidget* parent = nullptr);

private slots:
    void OnInstallAll();
    void RefreshStatus();

private:
    QLineEdit* ext_id_edit_{nullptr};
    QTableWidget* table_{nullptr};
};

}  // namespace rdm::ui
