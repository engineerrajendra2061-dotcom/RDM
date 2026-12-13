#include "ui/widgets/progress_bar_delegate.hpp"

#include "rdm/downloads/download_types.hpp"
#include "ui/models/download_table_model.hpp"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace rdm::ui {

ProgressBarDelegate::ProgressBarDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

void ProgressBarDelegate::paint(QPainter* painter,
                                const QStyleOptionViewItem& option,
                                const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    if (option.state & QStyle::State_Selected) {
        painter->fillRect(option.rect, option.palette.highlight());
    }

    const double pct =
        std::clamp(index.data(DownloadTableModel::kProgressPercentRole).toDouble(), 0.0, 100.0);
    const auto status = static_cast<rdm::downloads::DownloadStatus>(
        index.data(DownloadTableModel::kStatusIntRole).toInt());

    const QRect bar_rect = option.rect.adjusted(10, option.rect.height() / 2 - 4, -52, -(option.rect.height() / 2 - 4));
    const QRect text_rect(bar_rect.right() + 6, option.rect.top(), 42, option.rect.height());

    QPainterPath track_path;
    track_path.addRoundedRect(bar_rect, 3.0, 3.0);
    painter->fillPath(track_path, QColor(51, 65, 85, 110));

    if (pct > 0.0) {
        QColor fill_color(37, 99, 235);  // Cobalt blue
        if (status == rdm::downloads::DownloadStatus::Completed) {
            fill_color = QColor(16, 185, 129);  // Emerald
        } else if (status == rdm::downloads::DownloadStatus::Failed) {
            fill_color = QColor(239, 68, 68);  // Crimson
        } else if (status == rdm::downloads::DownloadStatus::Paused) {
            fill_color = QColor(245, 158, 11);  // Amber
        }

        const int fill_w = std::max(4, static_cast<int>((bar_rect.width() * pct) / 100.0));
        QRect fill_rect(bar_rect.left(), bar_rect.top(), fill_w, bar_rect.height());
        QPainterPath fill_path;
        fill_path.addRoundedRect(fill_rect, 3.0, 3.0);
        painter->fillPath(fill_path, fill_color);
    }

    painter->setPen(option.palette.text().color());
    painter->drawText(text_rect, Qt::AlignRight | Qt::AlignVCenter,
                      QStringLiteral("%1%").arg(pct, 0, 'f', 0));
    painter->restore();
}

}  // namespace rdm::ui
