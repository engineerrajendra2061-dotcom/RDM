#include "ui/dialogs/batch_download_dialog.hpp"

#include "rdm/downloads/url_list_io.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace rdm::ui {

BatchDownloadDialog::BatchDownloadDialog(const rdm::core::AppSettings& settings, QWidget* parent)
    : QDialog(parent), settings_(settings) {
    setWindowTitle(QStringLiteral("Batch Download Import"));
    resize(600, 400);

    auto* root = new QVBoxLayout(this);

    auto* header_row = new QHBoxLayout();
    header_row->addWidget(new QLabel(QStringLiteral("URLs (one per line, # comments ignored):"), this));
    header_row->addStretch(1);
    auto* import_btn = new QPushButton(QStringLiteral("Import from File..."), this);
    connect(import_btn, &QPushButton::clicked, this, &BatchDownloadDialog::OnImportFile);
    header_row->addWidget(import_btn);
    root->addLayout(header_row);

    urls_edit_ = new QPlainTextEdit(this);
    urls_edit_->setPlaceholderText(QStringLiteral("https://example.com/file1.zip\nhttps://example.com/file2.iso"));
    root->addWidget(urls_edit_, 1);

    auto* dir_row = new QHBoxLayout();
    dir_row->addWidget(new QLabel(QStringLiteral("Destination:"), this));
    dir_edit_ = new QLineEdit(QString::fromStdString(settings_.default_download_dir), this);
    dir_row->addWidget(dir_edit_, 1);
    root->addLayout(dir_row);

    start_now_check_ = new QCheckBox(QStringLiteral("Start batch immediately"), this);
    start_now_check_->setChecked(true);
    root->addWidget(start_now_check_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* ok_btn = buttons->button(QDialogButtonBox::Ok)) {
        ok_btn->setText(QStringLiteral("Import Batch"));
        ok_btn->setObjectName(QStringLiteral("primaryButton"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &BatchDownloadDialog::OnAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void BatchDownloadDialog::OnImportFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Import URL List"), QString(),
        QStringLiteral("URL Lists (*.txt *.json);;All Files (*)"));
    if (path.isEmpty()) {
        return;
    }

    auto parsed = rdm::downloads::UrlListIo::ImportFromFile(std::filesystem::path(path.toStdString()));
    if (!parsed) {
        QMessageBox::warning(this, QStringLiteral("Import Failed"),
                             QString::fromStdString(parsed.GetError().message));
        return;
    }

    QStringList lines;
    for (const auto& entry : parsed.Value()) {
        lines.push_back(QString::fromStdString(entry.url));
    }
    urls_edit_->setPlainText(lines.join(QLatin1Char('\n')));
}

void BatchDownloadDialog::OnAccept() {
    auto parsed = rdm::downloads::UrlListIo::ParseTextLines(urls_edit_->toPlainText().toStdString());
    if (!parsed || parsed.Value().empty()) {
        QMessageBox::warning(this, QStringLiteral("No Valid URLs"),
                             QStringLiteral("Enter at least one valid HTTP, HTTPS, or FTP URL."));
        return;
    }

    requests_.clear();
    const std::filesystem::path dest(dir_edit_->text().trimmed().toStdString());
    for (const auto& entry : parsed.Value()) {
        rdm::queue::AddDownloadRequest req;
        req.url = entry.url;
        req.filename = entry.suggested_filename;
        req.destination_dir = dest;
        req.max_connections = settings_.default_connections;
        req.start_immediately = start_now_check_->isChecked();
        requests_.push_back(std::move(req));
    }
    accept();
}

std::vector<rdm::queue::AddDownloadRequest> BatchDownloadDialog::BuildRequests() const {
    return requests_;
}

}  // namespace rdm::ui
