#include "ui/dialogs/about_dialog.hpp"

#include "rdm/core/version.hpp"

#include <QDialogButtonBox>
#include <QLabel>
#include <QVBoxLayout>

namespace rdm::ui {

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("About RDM"));
    resize(440, 260);

    auto* root = new QVBoxLayout(this);
    auto* title = new QLabel(
        QStringLiteral("<h2>RDM — Rapid Download Manager</h2><p>Version %1 (%2)</p>")
            .arg(QString::fromUtf8(rdm::core::kAppVersion.data(),
                                   static_cast<qsizetype>(rdm::core::kAppVersion.size())),
                 QString::fromUtf8(rdm::core::PlatformName().data(),
                                   static_cast<qsizetype>(rdm::core::PlatformName().size()))),
        this);
    root->addWidget(title);

    auto* body = new QLabel(
        QStringLiteral(
            "Native C++20 & Qt 6 Universal Download Manager.\n\n"
            "• Multi-connection HTTP Range acceleration with automatic single-stream fallback\n"
            "• Local SQLite persistence with crash-safe .rdm.part staging & SHA-256 verification\n"
            "• Authorized HLS/DASH inspection with strict DRM compliance\n"
            "• Zero mandatory accounts, zero subscriptions, zero hidden telemetry"),
        this);
    body->setWordWrap(true);
    root->addWidget(body, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);
}

}  // namespace rdm::ui
