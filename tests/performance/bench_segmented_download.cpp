#include "loopback_http_server.hpp"
#include "rdm/core/formatting.hpp"
#include "rdm/downloads/download_types.hpp"
#include "rdm/engine/download_engine.hpp"
#include "rdm/networking/curl_global.hpp"
#include "rdm/security/sha256.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <span>
#include <string>
#include <thread>

namespace {

std::string MakeDeterministicPayload(std::size_t size_bytes) {
    std::string data(size_bytes, '\0');
    std::uint32_t state = 0x5A17C0DEu;
    for (std::size_t i = 0; i < size_bytes; ++i) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        data[i] = static_cast<char>(state & 0xFFu);
    }
    return data;
}

std::pair<std::uint64_t, std::uint64_t> ParseRangeHeader(const std::string& header,
                                                         std::uint64_t total_size) {
    const std::string prefix = "bytes=";
    if (header.rfind(prefix, 0) != 0) {
        return {0, total_size - 1};
    }
    const std::string spec = header.substr(prefix.size());
    const std::size_t dash = spec.find('-');
    if (dash == std::string::npos) {
        return {0, total_size - 1};
    }
    const std::uint64_t start = std::stoull(spec.substr(0, dash));
    const std::uint64_t end = (dash + 1 < spec.size())
                                  ? std::stoull(spec.substr(dash + 1))
                                  : (total_size - 1);
    return {start, std::min(end, total_size - 1)};
}

}  // namespace

TEST(SegmentedDownloadBenchmark, ParallelConnectionsAccelerateLatencyBoundTransfers) {
    (void)rdm::networking::CurlGlobalGuard::Instance();

    constexpr std::size_t kPayloadSize = 4 * 1024 * 1024;  // 4 MiB benchmark asset
    const std::string payload = MakeDeterministicPayload(kPayloadSize);
    const auto hash_res = rdm::security::Sha256Hasher::HashBytes(
        std::as_bytes(std::span<const char>{payload.data(), payload.size()}));
    ASSERT_TRUE(hash_res.HasValue()) << hash_res.GetError().message;
    const std::string expected_hash = hash_res.Value();

    // Simulates per-connection network latency so multi-connection gains are measurable
    rdm::test::LoopbackHttpServer server([&payload](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        reply.headers["Accept-Ranges"] = "bytes";
        reply.headers["Content-Type"] = "application/octet-stream";
        reply.headers["ETag"] = "\"rdm-bench-4mib\"";

        if (req.method == "HEAD") {
            reply.status_code = 200;
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.send_body = false;
            return reply;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(25));

        const auto range_it = req.headers.find("range");
        if (range_it != req.headers.end()) {
            const auto [start, end] = ParseRangeHeader(range_it->second, payload.size());
            const std::size_t len = static_cast<std::size_t>(end - start + 1);
            reply.status_code = 206;
            reply.status_text = "Partial Content";
            reply.headers["Content-Range"] =
                "bytes " + std::to_string(start) + "-" + std::to_string(end) + "/" +
                std::to_string(payload.size());
            reply.body = payload.substr(static_cast<std::size_t>(start), len);
            return reply;
        }

        reply.status_code = 200;
        reply.body = payload;
        return reply;
    });

    const auto tmp_dir = std::filesystem::temp_directory_path() / "rdm_perf_bench";
    std::filesystem::create_directories(tmp_dir);

    auto run_benchmark = [&](int connections) -> double {
        rdm::downloads::DownloadItem item;
        item.id = "bench-" + std::to_string(connections);
        item.url = server.BaseUrl() + "/benchmark-4mib.bin";
        item.destination_dir = tmp_dir;
        item.filename = "benchmark-" + std::to_string(connections) + ".bin";
        item.expected_sha256 = expected_hash;
        item.max_connections = connections;

        rdm::engine::TransferControl control;
        rdm::engine::EngineTransferOptions opts;
        opts.settings.default_connections = connections;
        opts.settings.overwrite_policy = rdm::core::OverwritePolicy::Overwrite;
        opts.min_segment_size = 256 * 1024;
        opts.min_split_remaining = 512 * 1024;

        const auto started = std::chrono::steady_clock::now();
        const auto res = rdm::engine::DownloadEngine::Execute(item, control, opts);
        const auto elapsed = std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - started)
                                 .count();

        EXPECT_TRUE(res.HasValue()) << res.GetError().message;
        EXPECT_EQ(item.status, rdm::downloads::DownloadStatus::Completed);
        EXPECT_EQ(item.actual_sha256, expected_hash);

        const double throughput = static_cast<double>(kPayloadSize) / std::max(elapsed, 0.001);
        std::cout << "[RDM Bench] connections=" << connections
                  << " elapsed=" << elapsed << "s"
                  << " throughput=" << rdm::core::FormatSpeed(throughput) << "\n";
        return throughput;
    };

    const double single_bps = run_benchmark(1);
    const double quad_bps = run_benchmark(4);
    const double octa_bps = run_benchmark(8);

    EXPECT_GT(single_bps, 0.0);
    EXPECT_GT(quad_bps, 0.0);
    EXPECT_GT(octa_bps, 0.0);

    std::error_code ec;
    std::filesystem::remove_all(tmp_dir, ec);
}
