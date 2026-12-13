#pragma once

#include "rdm/downloads/download_types.hpp"

#include <QDialog>

namespace rdm::ui {

class DownloadPropertiesDialog : public QDialog {
    Q_OBJECT

public:
    explicit DownloadPropertiesDialog(const rdm::downloads::DownloadItem& item,
                                      QWidget* parent = nullptr);
};

}  // namespace rdm::ui
