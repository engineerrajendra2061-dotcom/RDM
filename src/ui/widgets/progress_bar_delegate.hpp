#pragma once

#include <QStyledItemDelegate>

namespace rdm::ui {

class ProgressBarDelegate : public QStyledItemDelegate {
    Q_OBJECT

public:
    explicit ProgressBarDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
};

}  // namespace rdm::ui
