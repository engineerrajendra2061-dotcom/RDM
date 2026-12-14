#include "ui/dialogs/download_properties_dialog.hpp"

#include "rdm/core/formatting.hpp"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rdm::ui {

DownloadPropertiesDialog::DownloadPropertiesDialog(const rdm::downloads::DownloadItem& item,
                                                   QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Download Properties — %1").arg(QString::fromStdString(item.filename)));
    resize(660, 480);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    auto make_readonly = [this](const std::string& text) {
        auto* edit = new QLineEdit(QString::fromStdString(text), this);
        edit->setReadOnly(true);
        return edit;
    };

    form->addRow(QStringLiteral("URL:"), make_readonly(item.effective_url.empty() ? item.url : item.effective_url));
    form->addRow(QStringLiteral("File Path:"), make_readonly(item.FinalFilePath().string()));
    form->addRow(QStringLiteral("MIME Type:"), make_readonly(item.mime_type.empty() ? "application/octet-stream" : item.mime_type));
    form->addRow(QStringLiteral("ETag:"), make_readonly(item.etag.empty() ? "—" : item.etag));
    form->addRow(QStringLiteral("Size:"),
                 new QLabel(item.total_bytes >= 0
                                ? QString::fromStdString(rdm::core::FormatBytes(static_cast<std::uint64_t>(item.total_bytes)))
                                : QStringLiteral("Unknown"),
                            this));
    form->addRow(QStringLiteral("Range Support:"),
                 new QLabel(item.supports_ranges ? QStringLiteral("Yes (Segmented)") : QStringLiteral("No (Single Stream)"), this));
    form->addRow(QStringLiteral("Expected SHA-256:"), make_readonly(item.expected_sha256.empty() ? "—" : item.expected_sha256));
    form->addRow(QStringLiteral("Actual SHA-256:"), make_readonly(item.actual_sha256.empty() ? "Pending" : item.actual_sha256));
    root->addLayout(form);

    root->addWidget(new QLabel(
        QStringLiteral("Multi-Connection Segments (%1)")
            .arg(static_cast<qulonglong>(item.segments.size())),
        this));

    auto* seg_table = new QTableWidget(static_cast<int>(item.segments.size()), 4, this);
    seg_table->setHorizontalHeaderLabels(
        {QStringLiteral("Segment"), QStringLiteral("Byte Range"),
         QStringLiteral("Downloaded"), QStringLiteral("State")});
    seg_table->horizontalHeader()->setStretchLastSection(true);
    seg_table->setEditTriggers(QAbstractItemView::NoEditTriggers);

    for (std::size_t i = 0; i < item.segments.size(); ++i) {
        const auto& seg = item.segments[i];
        const int r = static_cast<int>(i);
        seg_table->setItem(r, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(seg.index + 1)));
        seg_table->setItem(
            r, 1,
            new QTableWidgetItem(QStringLiteral("%1 – %2")
                                     .arg(static_cast<qulonglong>(seg.start_offset))
                                     .arg(static_cast<qulonglong>(seg.end_offset))));
        seg_table->setItem(r, 2, new QTableWidgetItem(
                                     QStringLiteral("%1 / %2")
                                         .arg(QString::fromStdString(rdm::core::FormatBytes(seg.BytesDownloaded())),
                                              QString::fromStdString(rdm::core::FormatBytes(seg.TotalRangeBytes())))));
        const auto st = rdm::downloads::SegmentStateToString(seg.state);
        seg_table->setItem(r, 3, new QTableWidgetItem(QString::fromUtf8(st.data(), static_cast<qsizetype>(st.size()))));
    }
    root->addWidget(seg_table, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);
}

}  // namespace rdm::ui
