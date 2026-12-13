#include "rdm/scheduler/scheduler_service.hpp"

#include "rdm/core/logger.hpp"
#include "rdm/core/uuid.hpp"

#include <chrono>

namespace rdm::scheduler {

namespace {

std::int64_t UnixNowSeconds() noexcept {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

}  // namespace

SchedulerService::SchedulerService(rdm::database::DownloadRepository& repository,
                                   rdm::queue::DownloadManager& manager)
    : repo_(repository), manager_(manager) {}

SchedulerService::~SchedulerService() {
    Stop();
}

void SchedulerService::Start() {
    if (running_.exchange(true)) {
        return;
    }
    worker_ = std::thread([this]() { RunLoop(); });
}

void SchedulerService::Stop() {
    if (!running_.exchange(false)) {
        return;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

rdm::core::Result<void> SchedulerService::AddOrUpdateSchedule(
    rdm::database::ScheduleRecord record) {
    if (record.id.empty()) {
        record.id = rdm::core::GenerateUuidV4();
    }
    if (record.name.empty()) {
        return rdm::core::Error{rdm::core::ErrorCode::InvalidArgument, "Schedule name is required."};
    }
    if (record.action != "start_queue" &&
        record.action != "pause_all" &&
        record.action != "start_download") {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "Unsupported schedule action: " + record.action};
    }

    auto res = repo_.UpsertSchedule(record);
    cv_.notify_all();
    return res;
}

rdm::core::Result<void> SchedulerService::RemoveSchedule(std::string_view id) {
    auto res = repo_.DeleteSchedule(id);
    cv_.notify_all();
    return res;
}

rdm::core::Result<std::vector<rdm::database::ScheduleRecord>> SchedulerService::ListSchedules() {
    return repo_.ListSchedules();
}

void SchedulerService::ExecuteScheduleAction(const rdm::database::ScheduleRecord& rec) {
    rdm::core::Logger::Instance().Log(
        rdm::core::LogLevel::Info,
        "scheduler",
        "Triggering schedule '" + rec.name + "' (" + rec.action + ")");

    if (rec.action == "start_queue") {
        manager_.StartQueue();
    } else if (rec.action == "pause_all") {
        manager_.PauseAll();
    } else if (rec.action == "start_download" && !rec.target_id.empty()) {
        (void)manager_.ResumeDownload(rec.target_id);
    }
}

int SchedulerService::ProcessDueSchedules(std::int64_t now_epoch_sec) {
    auto list_res = repo_.ListSchedules();
    if (!list_res) {
        return 0;
    }

    int fired = 0;
    for (auto rec : list_res.Value()) {
        if (!rec.enabled || rec.trigger_at > now_epoch_sec) {
            continue;
        }
        ExecuteScheduleAction(rec);
        rec.last_run_at = now_epoch_sec;
        if (rec.repeat_interval_seconds > 0) {
            while (rec.trigger_at <= now_epoch_sec) {
                rec.trigger_at += rec.repeat_interval_seconds;
            }
        } else {
            rec.enabled = false;
        }
        (void)repo_.UpsertSchedule(rec);
        ++fired;
    }
    return fired;
}

void SchedulerService::RunLoop() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (running_.load()) {
        lock.unlock();
        (void)ProcessDueSchedules(UnixNowSeconds());
        lock.lock();
        cv_.wait_for(lock, std::chrono::seconds(1), [this]() { return !running_.load(); });
    }
}

}  // namespace rdm::scheduler
