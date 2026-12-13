#pragma once

#include "rdm/scheduler/scheduler_service.hpp"

#include <QDialog>

class QComboBox;
class QDateTimeEdit;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace rdm::ui {

class SchedulerDialog : public QDialog {
    Q_OBJECT

public:
    explicit SchedulerDialog(rdm::scheduler::SchedulerService& scheduler, QWidget* parent = nullptr);

private slots:
    void OnAddSchedule();
    void OnRemoveSelected();
    void RefreshList();

private:
    rdm::scheduler::SchedulerService& scheduler_;
    QLineEdit* name_edit_{nullptr};
    QComboBox* action_combo_{nullptr};
    QDateTimeEdit* trigger_edit_{nullptr};
    QSpinBox* repeat_hours_spin_{nullptr};
    QTableWidget* table_{nullptr};
};

}  // namespace rdm::ui
