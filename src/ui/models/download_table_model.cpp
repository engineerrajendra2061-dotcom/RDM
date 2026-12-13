#include "ui/models/download_table_model.hpp"

#include "rdm/core/formatting.hpp"

#include <QDateTime>
#include <algorithm>

namespace rdm::ui {

DownloadTableModel::DownloadTableModel(QObject* parent) : QAbstractTableModel(parent) {}

void DownloadTableModel::SetRows(std::vector<rdm::queue::DownloadViewRow> rows) {
    beginResetModel();
    rows_ = std::move(rows);
    endResetModel();
}

void DownloadTableModel::UpsertRow(const rdm::queue::DownloadViewRow& row) {
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].item.id == row.item.id) {
            rows_[i] = row;
            const int r = static_cast<int>(i);
            emit dataChanged(index(r, 0), index(r, ColumnCount - 1));
            return;
        }
    }
    const int insert_at = 0;
    beginInsertRows(QModelIndex(), insert_at, insert_at);
    rows_.insert(rows_.begin(), row);
    endInsertRows();
}

void DownloadTableModel::RemoveById(const std::string& id) {
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (rows_[i].item.id == id) {
            const int r = static_cast<int>(i);
            beginRemoveRows(QModelIndex(), r, r);
            rows_.erase(rows_.begin() + static_cast<std::ptrdiff_t>(i));
            endRemoveRows();
            return;
        }
    }
}

std::optional<rdm::queue::DownloadViewRow> DownloadTableModel::RowAt(int row_index) const {
    if (row_index < 0 || static_cast<std::size_t>(row_index) >= rows_.size()) {
        return std::nullopt;
    }
    return rows_[static_cast<std::size_t>(row_index)];
}

std::string DownloadTableModel::IdAt(int row_index) const {
    if (row_index < 0 || static_cast<std::size_t>(row_index) >= rows_.size()) {
        return {};
    }
    return rows_[static_cast<std::size_t>(row_index)].item.id;
}

int DownloadTableModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

int DownloadTableModel::columnCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant DownloadTableModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= rows_.size()) {
        return {};
    }

    const auto& row = rows_[static_cast<std::size_t>(index.row())];
    const auto& item = row.item;

    if (role == kDownloadIdRole) {
        return QString::fromStdString(item.id);
    }
    if (role == kStatusIntRole) {
        return static_cast<int>(item.status);
    }
    if (role == kProgressPercentRole) {
        if (item.status == rdm::downloads::DownloadStatus::Completed) {
            return 100.0;
        }
        if (item.total_bytes > 0) {
            const double pct = (100.0 * static_cast<double>(item.downloaded_bytes)) /
                               static_cast<double>(item.total_bytes);
            return std::clamp(pct, 0.0, 100.0);
        }
        return 0.0;
    }

    if (role == Qt::TextAlignmentRole) {
        if (index.column() == ColSize || index.column() == ColDownloaded ||
            index.column() == ColSpeed || index.column() == ColRemaining) {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if (role != Qt::DisplayRole) {
        return {};
    }

    switch (index.column()) {
        case ColFilename:
            return QString::fromStdString(item.filename);
        case ColSize:
            return item.total_bytes >= 0
                       ? QString::fromStdString(rdm::core::FormatBytes(
                             static_cast<std::uint64_t>(item.total_bytes)))
                       : QStringLiteral("Unknown");
        case ColDownloaded:
            return QString::fromStdString(rdm::core::FormatBytes(item.downloaded_bytes));
        case ColProgress: {
            const double pct = data(index, kProgressPercentRole).toDouble();
            return QStringLiteral("%1%").arg(pct, 0, 'f', 1);
        }
        case ColSpeed:
            return row.speed_bps > 0.0
                       ? QString::fromStdString(rdm::core::FormatSpeed(row.speed_bps))
                       : QStringLiteral("—");
        case ColRemaining:
            return row.eta_seconds >= 0
                       ? QString::fromStdString(rdm::core::FormatDuration(row.eta_seconds))
                       : QStringLiteral("—");
        case ColStatus: {
            const auto s = rdm::downloads::DownloadStatusToString(item.status);
            return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
        }
        case ColCategory: {
            const auto c = rdm::downloads::FileCategoryToString(item.category);
            return QString::fromUtf8(c.data(), static_cast<qsizetype>(c.size()));
        }
        case ColDate:
            return item.created_at > 0
                       ? QDateTime::fromSecsSinceEpoch(item.created_at)
                             .toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                       : QStringLiteral("—");
        default:
            return {};
    }
}

QVariant DownloadTableModel::headerData(int section,
                                        Qt::Orientation orientation,
                                        int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }
    switch (section) {
        case ColFilename: return QStringLiteral("Filename");
        case ColSize: return QStringLiteral("Size");
        case ColDownloaded: return QStringLiteral("Downloaded");
        case ColProgress: return QStringLiteral("Progress");
        case ColSpeed: return QStringLiteral("Speed");
        case ColRemaining: return QStringLiteral("Remaining");
        case ColStatus: return QStringLiteral("Status");
        case ColCategory: return QStringLiteral("Category");
        case ColDate: return QStringLiteral("Date");
        default: return {};
    }
}

}  // namespace rdm::ui
