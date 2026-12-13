#include "ui/dialogs/browser_integration_dialog.hpp"

#include "rdm/browser/manifest_installer.hpp"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rdm::ui {

BrowserIntegrationDialog::BrowserIntegrationDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Browser Integration (Native Messaging)"));
    resize(660, 400);

    auto* root = new QVBoxLayout(this);
    auto* intro = new QLabel(
        QStringLiteral("Register RDM Native Messaging manifests for Chrome, Edge, Chromium, Brave, and Firefox. "
                       "No administrator privileges are required for per-user registration."),
        this);
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto* ext_row = new QHBoxLayout();
    ext_row->addWidget(new QLabel(QStringLiteral("Chromium Extension ID (optional):"), this));
    ext_id_edit_ = new QLineEdit(this);
    ext_id_edit_->setPlaceholderText(QStringLiteral("32-character extension ID from chrome://extensions"));
    ext_row->addWidget(ext_id_edit_, 1);
    auto* install_btn = new QPushButton(QStringLiteral("Register Supported Browsers"), this);
    install_btn->setObjectName(QStringLiteral("primaryButton"));
    connect(install_btn, &QPushButton::clicked, this, &BrowserIntegrationDialog::OnInstallAll);
    ext_row->addWidget(install_btn);
    root->addLayout(ext_row);

    table_ = new QTableWidget(0, 3, this);
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("Browser"), QStringLiteral("Status"), QStringLiteral("Manifest Path")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(table_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    RefreshStatus();
}

void BrowserIntegrationDialog::OnInstallAll() {
    const std::filesystem::path app_dir(QCoreApplication::applicationDirPath().toStdString());
    const std::filesystem::path host_exe = rdm::browser::FindNativeHostExecutable(app_dir);

    std::vector<std::string> ids;
    const QString custom_id = ext_id_edit_->text().trimmed();
    if (!custom_id.isEmpty()) {
        ids.push_back(custom_id.toStdString());
    }

    int ok_count = 0;
    for (const auto browser : rdm::browser::AllSupportedBrowsers()) {
        if (rdm::browser::InstallNativeHostManifest(browser, host_exe, ids)) {
            ++ok_count;
        }
    }
    RefreshStatus();
    QMessageBox::information(
        this, QStringLiteral("Browser Integration"),
        QStringLiteral("Registered Native Messaging host for %1 browser(s).").arg(ok_count));
}

void BrowserIntegrationDialog::RefreshStatus() {
    const auto browsers = rdm::browser::AllSupportedBrowsers();
    table_->setRowCount(static_cast<int>(browsers.size()));
    for (std::size_t i = 0; i < browsers.size(); ++i) {
        const auto info = rdm::browser::InspectNativeHostManifest(browsers[i]);
        const auto name = rdm::browser::BrowserDisplayName(browsers[i]);
        const int r = static_cast<int>(i);
        table_->setItem(r, 0, new QTableWidgetItem(QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()))));
        table_->setItem(r, 1, new QTableWidgetItem(info.installed ? QStringLiteral("Registered") : QStringLiteral("Not Registered")));
        table_->setItem(r, 2, new QTableWidgetItem(QString::fromStdString(info.manifest_path.string())));
    }
}

}  // namespace rdm::ui
