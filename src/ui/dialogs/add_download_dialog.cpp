#include "ui/dialogs/add_download_dialog.hpp"

#include "rdm/core/formatting.hpp"
#include "rdm/networking/http_prober.hpp"
#include "rdm/security/url_validator.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rdm::ui {

AddDownloadDialog::AddDownloadDialog(const rdm::core::AppSettings& settings,
                                     const QString& initial_url,
                                     QWidget* parent)
    : QDialog(parent), settings_(settings) {
    setWindowTitle(QStringLiteral("Add Download"));
    resize(580, 340);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto* url_row = new QHBoxLayout();
    url_edit_ = new QLineEdit(initial_url, this);
    url_edit_->setPlaceholderText(QStringLiteral("https://example.com/archive.tar.gz"));
    auto* probe_btn = new QPushButton(QStringLiteral("Probe URL"), this);
    connect(probe_btn, &QPushButton::clicked, this, &AddDownloadDialog::OnProbeUrl);
    url_row->addWidget(url_edit_, 1);
    url_row->addWidget(probe_btn);
    form->addRow(QStringLiteral("Download URL:"), url_row);

    probe_status_label_ = new QLabel(QStringLiteral("Enter a URL and optionally probe metadata."), this);
    probe_status_label_->setWordWrap(true);
    form->addRow(QStringLiteral("Probe Status:"), probe_status_label_);

    filename_edit_ = new QLineEdit(this);
    filename_edit_->setPlaceholderText(QStringLiteral("Auto-detected from Content-Disposition or URL"));
    form->addRow(QStringLiteral("Save As:"), filename_edit_);

    auto* dir_row = new QHBoxLayout();
    dir_edit_ = new QLineEdit(QString::fromStdString(settings_.default_download_dir), this);
    auto* browse_btn = new QPushButton(QStringLiteral("Browse..."), this);
    connect(browse_btn, &QPushButton::clicked, this, &AddDownloadDialog::OnBrowseFolder);
    dir_row->addWidget(dir_edit_, 1);
    dir_row->addWidget(browse_btn);
    form->addRow(QStringLiteral("Destination:"), dir_row);

    connections_spin_ = new QSpinBox(this);
    connections_spin_->setRange(1, 16);
    connections_spin_->setValue(settings_.default_connections);
    form->addRow(QStringLiteral("Parallel Segments:"), connections_spin_);

    speed_limit_spin_ = new QSpinBox(this);
    speed_limit_spin_->setRange(0, 1000000);
    speed_limit_spin_->setSuffix(QStringLiteral(" KiB/s (0 = unlimited)"));
    form->addRow(QStringLiteral("Speed Limit:"), speed_limit_spin_);

    sha256_edit_ = new QLineEdit(this);
    sha256_edit_->setPlaceholderText(QStringLiteral("Optional 64-character SHA-256 hex digest"));
    form->addRow(QStringLiteral("Expected SHA-256:"), sha256_edit_);

    start_now_check_ = new QCheckBox(QStringLiteral("Start download immediately"), this);
    start_now_check_->setChecked(true);
    form->addRow(QString(), start_now_check_);

    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* ok_btn = buttons->button(QDialogButtonBox::Ok)) {
        ok_btn->setText(QStringLiteral("Add Download"));
        ok_btn->setObjectName(QStringLiteral("primaryButton"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &AddDownloadDialog::OnAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void AddDownloadDialog::OnProbeUrl() {
    const std::string raw = url_edit_->text().trimmed().toStdString();
    auto parsed = rdm::security::ValidateAndParseUrl(raw);
    if (!parsed) {
        probe_status_label_->setText(QString::fromStdString(parsed.GetError().message));
        return;
    }

    rdm::networking::NetworkConfig net_cfg;
    net_cfg.user_agent = settings_.user_agent;
    net_cfg.connect_timeout_seconds = settings_.connect_timeout_seconds;

    probe_status_label_->setText(QStringLiteral("Probing server..."));
    auto result = rdm::networking::HttpProber::Probe(parsed.Value().normalized_url, net_cfg);
    if (!result) {
        probe_status_label_->setText(QString::fromStdString("Probe failed: " + result.GetError().message));
        return;
    }

    const auto& info = result.Value();
    if (!info.suggested_filename.empty() && filename_edit_->text().trimmed().isEmpty()) {
        filename_edit_->setText(QString::fromStdString(info.suggested_filename));
    }

    const QString size_text = info.content_length.has_value()
                                  ? QString::fromStdString(rdm::core::FormatBytes(*info.content_length))
                                  : QStringLiteral("Unknown size");
    const QString range_text =
        info.supports_ranges ? QStringLiteral("HTTP Range supported") : QStringLiteral("Single stream only");
    probe_status_label_->setText(QStringLiteral("HTTP %1 · %2 · %3")
                                     .arg(static_cast<qlonglong>(info.http_status))
                                     .arg(size_text, range_text));
}

void AddDownloadDialog::OnBrowseFolder() {
    const QString chosen = QFileDialog::getExistingDirectory(
        this, QStringLiteral("Select Download Folder"), dir_edit_->text());
    if (!chosen.isEmpty()) {
        dir_edit_->setText(chosen);
    }
}

void AddDownloadDialog::OnAccept() {
    const std::string raw = url_edit_->text().trimmed().toStdString();
    auto parsed = rdm::security::ValidateAndParseUrl(raw);
    if (!parsed) {
        QMessageBox::warning(this, QStringLiteral("Invalid URL"),
                             QString::fromStdString(parsed.GetError().message));
        return;
    }

    rdm::queue::AddDownloadRequest req;
    req.url = parsed.Value().normalized_url;
    req.destination_dir = std::filesystem::path(dir_edit_->text().trimmed().toStdString());
    req.filename = filename_edit_->text().trimmed().toStdString();
    req.expected_sha256 = sha256_edit_->text().trimmed().toStdString();
    req.max_connections = connections_spin_->value();
    req.speed_limit_bps = static_cast<std::uint64_t>(speed_limit_spin_->value()) * 1024ULL;
    req.start_immediately = start_now_check_->isChecked();
    built_request_ = std::move(req);
    accept();
}

std::optional<rdm::queue::AddDownloadRequest> AddDownloadDialog::BuildRequest() const {
    return built_request_;
}

}  // namespace rdm::ui
