#include "loopback_http_server.hpp"

#include "rdm/networking/http_client.hpp"
#include "rdm/networking/http_prober.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <string>

namespace {

TEST(NetworkingIntegrationTest, ProbesRedirectsDispositionAndRangeSupport) {
    const std::string payload = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        if (req.target == "/redirect-me") {
            reply.status_code = 302;
            reply.status_text = "Found";
            reply.headers["Location"] = "/download/unknown.ext";
            reply.send_body = false;
            return reply;
        }
        if (req.target == "/download/unknown.ext") {
            reply.headers["Accept-Ranges"] = "bytes";
            reply.headers["Content-Type"] = "application/octet-stream";
            reply.headers["Content-Disposition"] =
                "attachment; filename*=UTF-8''release%20package.custombin";
            reply.headers["ETag"] = "\"abc123\"";
            reply.headers["Content-Length"] = std::to_string(payload.size());
            reply.body = payload;
            return reply;
        }
        reply.status_code = 404;
        reply.status_text = "Not Found";
        return reply;
    });

    const auto probe = rdm::networking::HttpProber::Probe(
        server.BaseUrl() + "/redirect-me");
    ASSERT_TRUE(probe.HasValue()) << probe.GetError().message;
    EXPECT_EQ(probe.Value().http_status, 200);
    EXPECT_EQ(probe.Value().redirect_count, 1);
    EXPECT_TRUE(probe.Value().supports_ranges);
    ASSERT_TRUE(probe.Value().content_length.has_value());
    EXPECT_EQ(*probe.Value().content_length, payload.size());
    EXPECT_EQ(probe.Value().suggested_filename, "release package.custombin");
    EXPECT_EQ(probe.Value().content_type, "application/octet-stream");
    EXPECT_EQ(probe.Value().etag, "\"abc123\"");
}

TEST(NetworkingIntegrationTest, FallsBackToRangeGetWhenHeadNotAllowed) {
    const std::string payload = "ABCDEFGHIJ";

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        if (req.method == "HEAD") {
            reply.status_code = 405;
            reply.status_text = "Method Not Allowed";
            reply.send_body = false;
            return reply;
        }
        if (req.target == "/asset.bin") {
            const auto it = req.headers.find("range");
            if (it != req.headers.end() && it->second == "bytes=0-0") {
                reply.status_code = 206;
                reply.status_text = "Partial Content";
                reply.headers["Content-Range"] =
                    "bytes 0-0/" + std::to_string(payload.size());
                reply.headers["Content-Type"] = "application/x-binary";
                reply.body = payload.substr(0, 1);
                return reply;
            }
            reply.body = payload;
            return reply;
        }
        reply.status_code = 404;
        reply.status_text = "Not Found";
        return reply;
    });

    const auto probe = rdm::networking::HttpProber::Probe(
        server.BaseUrl() + "/asset.bin");
    ASSERT_TRUE(probe.HasValue()) << probe.GetError().message;
    EXPECT_EQ(probe.Value().http_status, 206);
    EXPECT_TRUE(probe.Value().supports_ranges);
    ASSERT_TRUE(probe.Value().content_length.has_value());
    EXPECT_EQ(*probe.Value().content_length, payload.size());
    EXPECT_EQ(probe.Value().suggested_filename, "asset.bin");
}

TEST(NetworkingIntegrationTest, HandlesRangeGetAndCancellation) {
    const std::string payload = "0123456789abcdefghijklmnopqrstuvwxyz";

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        const auto it = req.headers.find("range");
        if (it != req.headers.end() && it->second == "bytes=10-19") {
            reply.status_code = 206;
            reply.status_text = "Partial Content";
            reply.headers["Content-Range"] =
                "bytes 10-19/" + std::to_string(payload.size());
            reply.body = payload.substr(10, 10);
            return reply;
        }
        reply.body = payload;
        return reply;
    });

    std::string collected;
    rdm::networking::TransferCallbacks cb;
    cb.on_data = [&](std::span<const std::byte> chunk) {
        collected.append(reinterpret_cast<const char*>(chunk.data()), chunk.size());
        return true;
    };

    const auto dl_res = rdm::networking::HttpClient::DownloadStream(
        server.BaseUrl() + "/file.dat",
        {},
        cb,
        std::make_pair(10ULL, 19ULL),
        "\"etag-v1\"");
    ASSERT_TRUE(dl_res.HasValue()) << dl_res.GetError().message;
    EXPECT_EQ(dl_res.Value(), 206);
    EXPECT_EQ(collected, "abcdefghij");

    // Verify GetText
    const auto text_res = rdm::networking::HttpClient::GetText(
        server.BaseUrl() + "/file.dat");
    ASSERT_TRUE(text_res.HasValue()) << text_res.GetError().message;
    EXPECT_EQ(text_res.Value().body, payload);

    // Verify cancellation
    std::atomic<bool> cancel{true};
    rdm::networking::TransferCallbacks cancel_cb;
    cancel_cb.cancel_flag = &cancel;
    const auto cancel_res = rdm::networking::HttpClient::DownloadStream(
        server.BaseUrl() + "/file.dat",
        {},
        cancel_cb);
    EXPECT_FALSE(cancel_res.HasValue());
    EXPECT_EQ(cancel_res.GetError().code, rdm::core::ErrorCode::Cancelled);
}

}  // namespace
