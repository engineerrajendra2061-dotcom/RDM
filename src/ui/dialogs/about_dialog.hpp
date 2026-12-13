#pragma once

#include <QDialog>

namespace rdm::ui {

class AboutDialog : public QDialog {
    Q_OBJECT

public:
    explicit AboutDialog(QWidget* parent = nullptr);
};

}  // namespace rdm::ui
