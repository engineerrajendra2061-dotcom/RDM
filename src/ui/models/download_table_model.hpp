#pragma once

#include "rdm/queue/download_manager.hpp"

#include <QAbstractTableModel>
#include <optional>
#include <string>
#include <vector>

namespace rdm::ui {

class DownloadTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column : int {
        ColFilename = 0,
        ColSize = 1,
        ColDownloaded = 2,
        ColProgress = 3,
        ColSpeed = 4,
        ColRemaining = 5,
        ColStatus = 6,
        ColCategory = 7,
        ColDate = 8,
        ColumnCount = 9
    };

    static constexpr int kDownloadIdRole = Qt::UserRole + 1;
    static constexpr int kProgressPercentRole = Qt::UserRole + 2;
    static constexpr int kStatusIntRole = Qt::UserRole + 3;

    explicit DownloadTableModel(QObject* parent = nullptr);

    void SetRows(std::vector<rdm::queue::DownloadViewRow> rows);
    void UpsertRow(const rdm::queue::DownloadViewRow& row);
    void RemoveById(const std::string& id);

    [[nodiscard]] std::optional<rdm::queue::DownloadViewRow> RowAt(int row_index) const;
    [[nodiscard]] std::string IdAt(int row_index) const;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

private:
    std::vector<rdm::queue::DownloadViewRow> rows_;
};

}  // namespace rdm::ui
