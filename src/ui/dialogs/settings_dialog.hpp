#pragma once

#include "rdm/core/settings.hpp"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QSpinBox;

namespace rdm::ui {

class SettingsDialog : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const rdm::core::AppSettings& current, QWidget* parent = nullptr);

    [[nodiscard]] rdm::core::AppSettings UpdatedSettings() const;

private:
    rdm::core::AppSettings settings_;
    QLineEdit* download_dir_edit_{nullptr};
    QCheckBox* organize_by_cat_check_{nullptr};
    QSpinBox* max_simultaneous_spin_{nullptr};
    QSpinBox* default_conns_spin_{nullptr};
    QSpinBox* global_speed_spin_{nullptr};
    QComboBox* overwrite_combo_{nullptr};
    QComboBox* theme_combo_{nullptr};
    QCheckBox* clipboard_check_{nullptr};
    QCheckBox* tray_check_{nullptr};
    QCheckBox* notifications_check_{nullptr};
    QLineEdit* user_agent_edit_{nullptr};
    QComboBox* proxy_mode_combo_{nullptr};
    QLineEdit* proxy_host_edit_{nullptr};
    QSpinBox* proxy_port_spin_{nullptr};
};

}  // namespace rdm::ui
