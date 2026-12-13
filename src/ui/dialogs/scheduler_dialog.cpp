#include "ui/dialogs/scheduler_dialog.hpp"

#include "rdm/core/uuid.hpp"

#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rdm::ui {

SchedulerDialog::SchedulerDialog(rdm::scheduler::SchedulerService& scheduler, QWidget* parent)
    : QDialog(parent), scheduler_(scheduler) {
    setWindowTitle(QStringLiteral("Download Scheduler"));
    resize(660, 440);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    name_edit_ = new QLineEdit(this);
    name_edit_->setPlaceholderText(QStringLiteral("Nightly Queue Start"));
    form->addRow(QStringLiteral("Schedule Name:"), name_edit_);

    action_combo_ = new QComboBox(this);
    action_combo_->addItem(QStringLiteral("Start Queue"), QStringLiteral("start_queue"));
    action_combo_->addItem(QStringLiteral("Pause All"), QStringLiteral("pause_all"));
    form->addRow(QStringLiteral("Action:"), action_combo_);

    trigger_edit_ = new QDateTimeEdit(QDateTime::currentDateTime().addSecs(3600), this);
    trigger_edit_->setCalendarPopup(true);
    form->addRow(QStringLiteral("Next Trigger:"), trigger_edit_);

    repeat_hours_spin_ = new QSpinBox(this);
    repeat_hours_spin_->setRange(0, 720);
    repeat_hours_spin_->setValue(24);
    repeat_hours_spin_->setSuffix(QStringLiteral(" hours (0 = one-shot)"));
    form->addRow(QStringLiteral("Repeat Every:"), repeat_hours_spin_);

    root->addLayout(form);

    auto* actions = new QHBoxLayout();
    auto* add_btn = new QPushButton(QStringLiteral("Add Schedule"), this);
    add_btn->setObjectName(QStringLiteral("primaryButton"));
    auto* del_btn = new QPushButton(QStringLiteral("Remove Selected"), this);
    connect(add_btn, &QPushButton::clicked, this, &SchedulerDialog::OnAddSchedule);
    connect(del_btn, &QPushButton::clicked, this, &SchedulerDialog::OnRemoveSelected);
    actions->addWidget(add_btn);
    actions->addWidget(del_btn);
    actions->addStretch(1);
    root->addLayout(actions);

    table_ = new QTableWidget(0, 4, this);
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("Name"), QStringLiteral("Action"),
         QStringLiteral("Trigger Time"), QStringLiteral("Repeat")});
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(table_, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);

    RefreshList();
}

void SchedulerDialog::OnAddSchedule() {
    const QString name = name_edit_->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("Missing Name"),
                             QStringLiteral("Enter a name for the schedule."));
        return;
    }

    rdm::database::ScheduleRecord rec;
    rec.id = rdm::core::GenerateUuidV4();
    rec.name = name.toStdString();
    rec.action = action_combo_->currentData().toString().toStdString();
    rec.trigger_at = trigger_edit_->dateTime().toSecsSinceEpoch();
    rec.repeat_interval_seconds = static_cast<std::int64_t>(repeat_hours_spin_->value()) * 3600LL;
    rec.enabled = true;

    auto res = scheduler_.AddOrUpdateSchedule(std::move(rec));
    if (!res) {
        QMessageBox::warning(this, QStringLiteral("Error"),
                             QString::fromStdString(res.GetError().message));
        return;
    }
    name_edit_->clear();
    RefreshList();
}

void SchedulerDialog::OnRemoveSelected() {
    const int row = table_->currentRow();
    if (row < 0) {
        return;
    }
    const auto* item = table_->item(row, 0);
    if (item == nullptr) {
        return;
    }
    const std::string id = item->data(Qt::UserRole).toString().toStdString();
    (void)scheduler_.RemoveSchedule(id);
    RefreshList();
}

void SchedulerDialog::RefreshList() {
    table_->setRowCount(0);
    auto list = scheduler_.ListSchedules();
    if (!list) {
        return;
    }
    for (const auto& rec : list.Value()) {
        const int r = table_->rowCount();
        table_->insertRow(r);
        auto* name_item = new QTableWidgetItem(QString::fromStdString(rec.name));
        name_item->setData(Qt::UserRole, QString::fromStdString(rec.id));
        table_->setItem(r, 0, name_item);
        table_->setItem(r, 1, new QTableWidgetItem(QString::fromStdString(rec.action)));
        table_->setItem(r, 2, new QTableWidgetItem(
                                  QDateTime::fromSecsSinceEpoch(rec.trigger_at)
                                      .toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
        table_->setItem(
            r, 3,
            new QTableWidgetItem(
                rec.repeat_interval_seconds > 0
                    ? QStringLiteral("Every %1h")
                          .arg(static_cast<qlonglong>(rec.repeat_interval_seconds / 3600))
                    : QStringLiteral("One-shot")));
    }
}

}  // namespace rdm::ui
