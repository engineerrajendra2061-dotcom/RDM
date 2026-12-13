#include "loopback_http_server.hpp"

#include "rdm/core/uuid.hpp"
#include "rdm/downloads/meta_storage.hpp"
#include "rdm/engine/download_engine.hpp"
#include "rdm/networking/http_headers.hpp"
#include "rdm/security/sha256.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace {

std::string MakeDeterministicPayload(std::size_t size_bytes) {
    std::string data;
    data.resize(size_bytes);
    for (std::size_t i = 0; i < size_bytes; ++i) {
        data[i] = static_cast<char>('A' + (i % 26));
    }
    return data;
}

TEST(EngineIntegrationTest, SegmentedDownloadAndSha256Verification) {
    const std::string payload = MakeDeterministicPayload(256 * 1024);
    const auto expected_hash = rdm::security::Sha256Hasher::HashBytes(
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(payload.data()),
                                   payload.size()));
    ASSERT_TRUE(expected_hash.HasValue());

    std::atomic<int> range_requests{0};
    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        reply.headers["Accept-Ranges"] = "bytes";
        reply.headers["Content-Type"] = "application/x-unknown-custom";
        reply.headers["ETag"] = "\"v1-seg\"";

        if (req.method == "HEAD") {
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.send_body = false;
            return reply;
        }
        const auto it = req.headers.find("range");
        if (it != req.headers.end()) {
            ++range_requests;
            std::string_view val(it->second);
            if (val.starts_with("bytes=")) {
                val.remove_prefix(6);
            }
            const auto dash = val.find('-');
            const std::size_t start = std::stoull(std::string(val.substr(0, dash)));
            const std::size_t end = std::stoull(std::string(val.substr(dash + 1)));
            reply.status_code = 206;
            reply.status_text = "Partial Content";
            reply.headers["Content-Range"] =
                "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" +
                std::to_string(payload.size());
            reply.body = payload.substr(start, end - start + 1);
            return reply;
        }
        reply.body = payload;
        return reply;
    });

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_engine_seg_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    rdm::downloads::DownloadItem item;
    item.id = rdm::core::GenerateUuidV4();
    item.url = server.BaseUrl() + "/firmware.custombin";
    item.destination_dir = dir;
    item.max_connections = 4;
    item.expected_sha256 = expected_hash.Value();

    rdm::engine::EngineTransferOptions opts;
    opts.settings.default_download_dir = dir.string();
    opts.settings.organize_by_category = false;
    opts.min_segment_size = 16 * 1024;
    opts.min_split_remaining = 8 * 1024;

    rdm::engine::TransferControl control;
    const auto res = rdm::engine::DownloadEngine::Execute(item, control, opts);
    ASSERT_TRUE(res.HasValue()) << res.GetError().message;
    EXPECT_EQ(item.status, rdm::downloads::DownloadStatus::Completed);
    EXPECT_GE(range_requests.load(), 4);
    EXPECT_EQ(item.actual_sha256, expected_hash.Value());
    EXPECT_TRUE(std::filesystem::exists(item.FinalFilePath()));
    EXPECT_FALSE(std::filesystem::exists(item.part_path));
    EXPECT_FALSE(rdm::downloads::MetaStorage::HasMeta(item.part_path));
    EXPECT_EQ(std::filesystem::file_size(item.FinalFilePath()), payload.size());

    std::filesystem::remove_all(dir, ec);
}

TEST(EngineIntegrationTest, FallsBackToSingleStreamWhenRangesUnsupported) {
    const std::string payload = MakeDeterministicPayload(64 * 1024);

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        reply.headers["Content-Type"] = "application/octet-stream";
        if (req.method == "HEAD") {
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.send_body = false;
            return reply;
        }
        reply.body = payload;
        return reply;
    });

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_engine_fallback_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    rdm::downloads::DownloadItem item;
    item.id = rdm::core::GenerateUuidV4();
    item.url = server.BaseUrl() + "/blob_without_extension";
    item.destination_dir = dir;
    item.max_connections = 8;

    rdm::engine::EngineTransferOptions opts;
    opts.settings.default_download_dir = dir.string();
    opts.settings.organize_by_category = false;
    opts.min_segment_size = 4096;

    rdm::engine::TransferControl control;
    const auto res = rdm::engine::DownloadEngine::Execute(item, control, opts);
    ASSERT_TRUE(res.HasValue()) << res.GetError().message;
    EXPECT_EQ(item.status, rdm::downloads::DownloadStatus::Completed);
    EXPECT_FALSE(item.supports_ranges);
    EXPECT_EQ(std::filesystem::file_size(item.FinalFilePath()), payload.size());

    std::filesystem::remove_all(dir, ec);
}

TEST(EngineIntegrationTest, PauseAndResumePreservesPartialDataWithoutCorruption) {
    const std::string payload = MakeDeterministicPayload(256 * 1024);
    const auto expected_hash = rdm::security::Sha256Hasher::HashBytes(
        std::span<const std::byte>(reinterpret_cast<const std::byte*>(payload.data()),
                                   payload.size()));
    ASSERT_TRUE(expected_hash.HasValue());

    std::atomic<bool> throttle_server{true};
    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        reply.headers["Accept-Ranges"] = "bytes";
        reply.headers["ETag"] = "\"resume-etag\"";
        if (req.method == "HEAD") {
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.send_body = false;
            return reply;
        }
        const auto it = req.headers.find("range");
        if (it != req.headers.end()) {
            if (throttle_server.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(80));
            }
            std::string_view val(it->second);
            if (val.starts_with("bytes=")) {
                val.remove_prefix(6);
            }
            const auto dash = val.find('-');
            const std::size_t start = std::stoull(std::string(val.substr(0, dash)));
            const std::size_t end = std::stoull(std::string(val.substr(dash + 1)));
            reply.status_code = 206;
            reply.status_text = "Partial Content";
            reply.headers["Content-Range"] =
                "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" +
                std::to_string(payload.size());
            reply.body = payload.substr(start, end - start + 1);
            return reply;
        }
        reply.body = payload;
        return reply;
    });

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_engine_resume_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    rdm::downloads::DownloadItem item;
    item.id = rdm::core::GenerateUuidV4();
    item.url = server.BaseUrl() + "/package.iso";
    item.destination_dir = dir;
    item.max_connections = 4;

    rdm::engine::EngineTransferOptions opts;
    opts.settings.default_download_dir = dir.string();
    opts.settings.organize_by_category = false;
    opts.min_segment_size = 16 * 1024;
    opts.min_split_remaining = 8 * 1024;

    rdm::engine::TransferControl control;
    std::thread pause_trigger([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        control.RequestPause();
    });
    const auto pause_res = rdm::engine::DownloadEngine::Execute(item, control, opts);
    pause_trigger.join();

    ASSERT_FALSE(pause_res.HasValue());
    EXPECT_EQ(item.status, rdm::downloads::DownloadStatus::Paused);
    EXPECT_TRUE(rdm::downloads::MetaStorage::HasMeta(item.part_path));

    // Reload from sidecar metadata (simulating application restart)
    auto reloaded = rdm::downloads::MetaStorage::LoadMeta(item.part_path);
    ASSERT_TRUE(reloaded.HasValue());
    throttle_server.store(false);
    control.Reset();

    const auto resume_res =
        rdm::engine::DownloadEngine::Execute(reloaded.Value(), control, opts);
    ASSERT_TRUE(resume_res.HasValue()) << resume_res.GetError().message;
    EXPECT_EQ(reloaded.Value().status, rdm::downloads::DownloadStatus::Completed);
    EXPECT_EQ(reloaded.Value().actual_sha256, expected_hash.Value());

    std::filesystem::remove_all(dir, ec);
}

TEST(EngineIntegrationTest, RejectsChecksumMismatchWithoutOverwritingDestination) {
    const std::string payload = MakeDeterministicPayload(32 * 1024);

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        if (req.method == "HEAD") {
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.send_body = false;
            return reply;
        }
        reply.body = payload;
        return reply;
    });

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_engine_sha_fail_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);

    rdm::downloads::DownloadItem item;
    item.id = rdm::core::GenerateUuidV4();
    item.url = server.BaseUrl() + "/bad_hash.bin";
    item.destination_dir = dir;
    item.expected_sha256 = "0000000000000000000000000000000000000000000000000000000000000000";

    rdm::engine::EngineTransferOptions opts;
    opts.settings.default_download_dir = dir.string();
    opts.settings.organize_by_category = false;

    rdm::engine::TransferControl control;
    const auto res = rdm::engine::DownloadEngine::Execute(item, control, opts);
    ASSERT_FALSE(res.HasValue());
    EXPECT_EQ(res.GetError().code, rdm::core::ErrorCode::ChecksumMismatch);
    EXPECT_EQ(item.status, rdm::downloads::DownloadStatus::Failed);
    EXPECT_FALSE(std::filesystem::exists(item.FinalFilePath()));

    std::filesystem::remove_all(dir, ec);
}

}  // namespace
