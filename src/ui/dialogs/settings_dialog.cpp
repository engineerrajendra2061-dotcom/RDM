#include "ui/dialogs/settings_dialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace rdm::ui {

SettingsDialog::SettingsDialog(const rdm::core::AppSettings& current, QWidget* parent)
    : QDialog(parent), settings_(current) {
    setWindowTitle(QStringLiteral("RDM Settings"));
    resize(560, 420);

    auto* root = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);

    // General & Storage Tab
    auto* general_page = new QWidget(this);
    auto* general_form = new QFormLayout(general_page);

    auto* dir_row = new QHBoxLayout();
    download_dir_edit_ = new QLineEdit(QString::fromStdString(settings_.default_download_dir), this);
    auto* browse_btn = new QPushButton(QStringLiteral("Browse..."), this);
    connect(browse_btn, &QPushButton::clicked, this, [this]() {
        const QString d = QFileDialog::getExistingDirectory(
            this, QStringLiteral("Default Download Folder"), download_dir_edit_->text());
        if (!d.isEmpty()) {
            download_dir_edit_->setText(d);
        }
    });
    dir_row->addWidget(download_dir_edit_, 1);
    dir_row->addWidget(browse_btn);
    general_form->addRow(QStringLiteral("Default Folder:"), dir_row);

    organize_by_cat_check_ = new QCheckBox(QStringLiteral("Organize files into category subfolders"), this);
    organize_by_cat_check_->setChecked(settings_.organize_by_category);
    general_form->addRow(QString(), organize_by_cat_check_);

    overwrite_combo_ = new QComboBox(this);
    overwrite_combo_->addItems({QStringLiteral("Auto-Rename"), QStringLiteral("Ask"),
                                QStringLiteral("Overwrite"), QStringLiteral("Skip")});
    overwrite_combo_->setCurrentIndex(static_cast<int>(settings_.overwrite_policy));
    general_form->addRow(QStringLiteral("Duplicate Policy:"), overwrite_combo_);

    theme_combo_ = new QComboBox(this);
    theme_combo_->addItems({QStringLiteral("System"), QStringLiteral("Light"), QStringLiteral("Dark")});
    theme_combo_->setCurrentIndex(static_cast<int>(settings_.theme_mode));
    general_form->addRow(QStringLiteral("Theme:"), theme_combo_);

    clipboard_check_ = new QCheckBox(QStringLiteral("Monitor clipboard for download URLs"), this);
    clipboard_check_->setChecked(settings_.monitor_clipboard);
    general_form->addRow(QString(), clipboard_check_);

    tray_check_ = new QCheckBox(QStringLiteral("Minimize to system tray"), this);
    tray_check_->setChecked(settings_.minimize_to_tray);
    general_form->addRow(QString(), tray_check_);

    notifications_check_ = new QCheckBox(QStringLiteral("Show download completion notifications"), this);
    notifications_check_->setChecked(settings_.show_notifications);
    general_form->addRow(QString(), notifications_check_);

    tabs->addTab(general_page, QStringLiteral("General"));

    // Connections & Network Tab
    auto* net_page = new QWidget(this);
    auto* net_form = new QFormLayout(net_page);

    max_simultaneous_spin_ = new QSpinBox(this);
    max_simultaneous_spin_->setRange(1, 10);
    max_simultaneous_spin_->setValue(settings_.max_simultaneous_downloads);
    net_form->addRow(QStringLiteral("Max Simultaneous Downloads:"), max_simultaneous_spin_);

    default_conns_spin_ = new QSpinBox(this);
    default_conns_spin_->setRange(1, 16);
    default_conns_spin_->setValue(settings_.default_connections);
    net_form->addRow(QStringLiteral("Default Segments per File:"), default_conns_spin_);

    global_speed_spin_ = new QSpinBox(this);
    global_speed_spin_->setRange(0, 1000000);
    global_speed_spin_->setSuffix(QStringLiteral(" KiB/s (0 = unlimited)"));
    global_speed_spin_->setValue(static_cast<int>(settings_.global_speed_limit_bps / 1024ULL));
    net_form->addRow(QStringLiteral("Global Speed Limit:"), global_speed_spin_);

    user_agent_edit_ = new QLineEdit(QString::fromStdString(settings_.user_agent), this);
    net_form->addRow(QStringLiteral("User-Agent:"), user_agent_edit_);

    proxy_mode_combo_ = new QComboBox(this);
    proxy_mode_combo_->addItems({QStringLiteral("System"), QStringLiteral("None"),
                                 QStringLiteral("Manual HTTP"), QStringLiteral("Manual SOCKS5")});
    proxy_mode_combo_->setCurrentIndex(static_cast<int>(settings_.proxy.mode));
    net_form->addRow(QStringLiteral("Proxy Mode:"), proxy_mode_combo_);

    proxy_host_edit_ = new QLineEdit(QString::fromStdString(settings_.proxy.host), this);
    net_form->addRow(QStringLiteral("Proxy Host:"), proxy_host_edit_);

    proxy_port_spin_ = new QSpinBox(this);
    proxy_port_spin_->setRange(1, 65535);
    proxy_port_spin_->setValue(settings_.proxy.port);
    net_form->addRow(QStringLiteral("Proxy Port:"), proxy_port_spin_);

    tabs->addTab(net_page, QStringLiteral("Network & Engine"));
    root->addWidget(tabs, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    if (auto* save_btn = buttons->button(QDialogButtonBox::Save)) {
        save_btn->setObjectName(QStringLiteral("primaryButton"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

rdm::core::AppSettings SettingsDialog::UpdatedSettings() const {
    rdm::core::AppSettings out = settings_;
    out.default_download_dir = download_dir_edit_->text().trimmed().toStdString();
    out.organize_by_category = organize_by_cat_check_->isChecked();
    out.overwrite_policy = static_cast<rdm::core::OverwritePolicy>(overwrite_combo_->currentIndex());
    out.theme_mode = static_cast<rdm::core::ThemeMode>(theme_combo_->currentIndex());
    out.monitor_clipboard = clipboard_check_->isChecked();
    out.minimize_to_tray = tray_check_->isChecked();
    out.show_notifications = notifications_check_->isChecked();
    out.max_simultaneous_downloads = max_simultaneous_spin_->value();
    out.default_connections = default_conns_spin_->value();
    out.global_speed_limit_bps = static_cast<std::uint64_t>(global_speed_spin_->value()) * 1024ULL;
    out.user_agent = user_agent_edit_->text().trimmed().toStdString();
    out.proxy.mode = static_cast<rdm::core::ProxyMode>(proxy_mode_combo_->currentIndex());
    out.proxy.host = proxy_host_edit_->text().trimmed().toStdString();
    out.proxy.port = static_cast<std::uint16_t>(proxy_port_spin_->value());
    return out;
}

}  // namespace rdm::ui
