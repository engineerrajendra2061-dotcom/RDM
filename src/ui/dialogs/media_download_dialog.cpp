#include "ui/dialogs/media_download_dialog.hpp"

#include "rdm/media/media_inspector.hpp"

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

MediaDownloadDialog::MediaDownloadDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Media Inspector (Direct / HLS / DASH)"));
    resize(660, 420);

    auto* root = new QVBoxLayout(this);

    auto* row = new QHBoxLayout();
    url_edit_ = new QLineEdit(this);
    url_edit_->setPlaceholderText(QStringLiteral("https://example.org/stream/master.m3u8 or manifest.mpd"));
    auto* inspect_btn = new QPushButton(QStringLiteral("Inspect"), this);
    inspect_btn->setObjectName(QStringLiteral("primaryButton"));
    connect(inspect_btn, &QPushButton::clicked, this, &MediaDownloadDialog::OnInspect);
    row->addWidget(url_edit_, 1);
    row->addWidget(inspect_btn);
    root->addLayout(row);

    status_label_ = new QLabel(
        QStringLiteral("Inspects authorized unencrypted direct media, HLS (.m3u8), and DASH (.mpd) streams. DRM streams are rejected."),
        this);
    status_label_->setWordWrap(true);
    root->addWidget(status_label_);

    table_ = new QTableWidget(0, 4, this);
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("Quality / Label"), QStringLiteral("Codecs / MIME"),
         QStringLiteral("Bitrate"), QStringLiteral("Resolved URL")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(table_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* ok_btn = buttons->button(QDialogButtonBox::Ok)) {
        ok_btn->setText(QStringLiteral("Queue Selected Variant"));
        ok_btn->setObjectName(QStringLiteral("primaryButton"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &MediaDownloadDialog::OnAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
}

void MediaDownloadDialog::OnInspect() {
    table_->setRowCount(0);
    last_result_.reset();
    const std::string raw_url = url_edit_->text().trimmed().toStdString();
    auto res = rdm::media::MediaInspector::InspectUrl(raw_url);
    if (!res) {
        status_label_->setText(QString::fromStdString(res.GetError().message));
        return;
    }

    last_result_ = std::move(res.Value());
    status_label_->setText(QString::fromStdString(last_result_->status_explanation));

    const auto& variants = last_result_->variants;
    table_->setRowCount(static_cast<int>(variants.size()));
    for (std::size_t i = 0; i < variants.size(); ++i) {
        const auto& v = variants[i];
        const int r = static_cast<int>(i);
        table_->setItem(r, 0, new QTableWidgetItem(QString::fromStdString(v.label)));
        table_->setItem(r, 1, new QTableWidgetItem(QString::fromStdString(v.codecs.empty() ? v.mime_type : v.codecs)));
        table_->setItem(r, 2, new QTableWidgetItem(
                                  v.bandwidth_bps > 0
                                      ? QStringLiteral("%1 kbps").arg(v.bandwidth_bps / 1000ULL)
                                      : QStringLiteral("—")));
        table_->setItem(r, 3, new QTableWidgetItem(QString::fromStdString(v.url)));
    }
    if (!variants.empty()) {
        table_->selectRow(0);
    }
}

void MediaDownloadDialog::OnAccept() {
    const int row = table_->currentRow();
    if (!last_result_.has_value() || row < 0 ||
        static_cast<std::size_t>(row) >= last_result_->variants.size()) {
        QMessageBox::warning(this, QStringLiteral("No Variant Selected"),
                             QStringLiteral("Inspect a stream and select a variant first."));
        return;
    }
    selected_variant_ = last_result_->variants[static_cast<std::size_t>(row)];
    accept();
}

std::optional<rdm::media::MediaVariant> MediaDownloadDialog::SelectedVariant() const {
    return selected_variant_;
}

}  // namespace rdm::ui
