#include "loopback_http_server.hpp"

#include "rdm/database/database_connection.hpp"
#include "rdm/database/download_repository.hpp"
#include "rdm/queue/download_manager.hpp"
#include "rdm/scheduler/scheduler_service.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace {

TEST(QueueAndSchedulerIntegrationTest, BatchPrioritizationConcurrencyAndScheduler) {
    const std::string payload_a(16384, 'A');
    const std::string payload_b(16384, 'B');

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        reply.headers["Accept-Ranges"] = "bytes";
        const std::string& body = (req.target == "/a.bin") ? payload_a : payload_b;
        if (req.method == "HEAD") {
            reply.headers["Content-Length"] = std::to_string(body.size());
            reply.send_body = false;
            return reply;
        }
        reply.body = body;
        return reply;
    });

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_queue_sched_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    rdm::database::DatabaseConnection db;
    ASSERT_TRUE(db.Open(dir / "rdm.sqlite").HasValue());
    rdm::database::DownloadRepository repo(db);

    rdm::core::AppSettings settings;
    settings.default_download_dir = (dir / "dl").string();
    settings.organize_by_category = false;
    settings.max_simultaneous_downloads = 2;
    settings.default_connections = 2;

    rdm::queue::DownloadManager manager(repo, settings);
    manager.SetEngineTestOverrides(4096, 2048);
    ASSERT_TRUE(manager.Initialize().HasValue());

    // Add paused download and trigger via scheduler
    rdm::queue::AddDownloadRequest req_paused;
    req_paused.url = server.BaseUrl() + "/a.bin";
    req_paused.start_immediately = false;
    req_paused.priority = 10;
    auto paused_res = manager.AddDownload(req_paused);
    ASSERT_TRUE(paused_res.HasValue());
    EXPECT_EQ(paused_res.Value().item.status, rdm::downloads::DownloadStatus::Paused);

    // Duplicate detection check
    auto dup_res = manager.AddDownload(req_paused);
    ASSERT_TRUE(dup_res.HasValue());
    EXPECT_TRUE(dup_res.Value().is_duplicate);

    // Batch add active item
    rdm::queue::AddDownloadRequest req_b;
    req_b.url = server.BaseUrl() + "/b.bin";
    req_b.start_immediately = true;
    auto batch_res = manager.AddBatch({req_b});
    ASSERT_TRUE(batch_res.HasValue());
    ASSERT_EQ(batch_res.Value().size(), 1U);

    // Trigger paused item via scheduler
    rdm::scheduler::SchedulerService scheduler(repo, manager);
    rdm::database::ScheduleRecord sched;
    sched.name = "Start queued";
    sched.action = "start_queue";
    sched.trigger_at = 1000;
    sched.enabled = true;
    ASSERT_TRUE(scheduler.AddOrUpdateSchedule(sched).HasValue());
    EXPECT_EQ(scheduler.ProcessDueSchedules(1005), 1);

    // Wait up to 5 seconds for both downloads to complete
    for (int i = 0; i < 100; ++i) {
        const auto stats = manager.GetGlobalStats();
        if (stats.completed_count == 2) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    const auto final_stats = manager.GetGlobalStats();
    EXPECT_EQ(final_stats.completed_count, 2);
    EXPECT_EQ(final_stats.total_downloaded_bytes, 32768ULL);

    manager.Shutdown();
    db.Close();
    std::filesystem::remove_all(dir, ec);
}

}  // namespace
