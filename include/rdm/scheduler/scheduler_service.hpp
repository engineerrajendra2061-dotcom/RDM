#pragma once

#include "rdm/core/result.hpp"
#include "rdm/database/download_repository.hpp"
#include "rdm/queue/download_manager.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string_view>
#include <thread>
#include <vector>

namespace rdm::scheduler {

class SchedulerService {
public:
    SchedulerService(rdm::database::DownloadRepository& repository,
                     rdm::queue::DownloadManager& manager);
    ~SchedulerService();

    SchedulerService(const SchedulerService&) = delete;
    SchedulerService& operator=(const SchedulerService&) = delete;

    void Start();
    void Stop();

    [[nodiscard]] rdm::core::Result<void> AddOrUpdateSchedule(
        rdm::database::ScheduleRecord record);
    [[nodiscard]] rdm::core::Result<void> RemoveSchedule(std::string_view id);
    [[nodiscard]] rdm::core::Result<std::vector<rdm::database::ScheduleRecord>> ListSchedules();

    // Executes any schedules whose trigger_at <= now_epoch_sec (also callable directly in tests).
    int ProcessDueSchedules(std::int64_t now_epoch_sec);

private:
    void RunLoop();
    void ExecuteScheduleAction(const rdm::database::ScheduleRecord& rec);

    rdm::database::DownloadRepository& repo_;
    rdm::queue::DownloadManager& manager_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::atomic<bool> running_{false};
    std::thread worker_;
};

}  // namespace rdm::scheduler
