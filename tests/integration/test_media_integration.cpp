#include "loopback_http_server.hpp"

#include "rdm/media/media_inspector.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

TEST(MediaIntegrationTest, InspectsAndDownloadsAuthorizedHlsPlaylist) {
    const std::string seg1 = "SEGMENT_ONE_DATA_";
    const std::string seg2 = "SEGMENT_TWO_DATA";
    const std::string m3u8 = "#EXTM3U\n#EXTINF:2.0,\nseg1.ts\n#EXTINF:2.0,\nseg2.ts\n";

    rdm::test::LoopbackHttpServer server([&](const rdm::test::HttpRequest& req) {
        rdm::test::HttpTestReply reply;
        if (req.target == "/video/playlist.m3u8") {
            reply.headers["Content-Type"] = "application/vnd.apple.mpegurl";
            reply.body = m3u8;
            return reply;
        }
        if (req.target == "/video/seg1.ts") {
            reply.headers["Content-Type"] = "video/mp2t";
            reply.body = seg1;
            return reply;
        }
        if (req.target == "/video/seg2.ts") {
            reply.headers["Content-Type"] = "video/mp2t";
            reply.body = seg2;
            return reply;
        }
        if (req.target == "/page.html") {
            reply.headers["Content-Type"] = "text/html; charset=utf-8";
            reply.body = "<html><body>Watch video</body></html>";
            return reply;
        }
        reply.status_code = 404;
        reply.status_text = "Not Found";
        return reply;
    });

    // HTML page returns clear unsupported explanation
    const auto html_res = rdm::media::MediaInspector::InspectUrl(server.BaseUrl() + "/page.html");
    ASSERT_TRUE(html_res.HasValue());
    EXPECT_EQ(html_res.Value().source_type, rdm::media::MediaSourceType::UnsupportedOrProtected);
    EXPECT_FALSE(html_res.Value().status_explanation.empty());

    // Valid HLS playlist inspects and downloads segments
    const auto hls_res = rdm::media::MediaInspector::InspectUrl(
        server.BaseUrl() + "/video/playlist.m3u8");
    ASSERT_TRUE(hls_res.HasValue()) << hls_res.GetError().message;
    EXPECT_EQ(hls_res.Value().source_type, rdm::media::MediaSourceType::HlsPlaylist);
    ASSERT_EQ(hls_res.Value().variants.size(), 1U);

    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_media_integ_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    const std::filesystem::path out_file = dir / "stream.ts";
    rdm::engine::TransferControl control;
    const auto dl_res = rdm::media::MediaInspector::DownloadSegmentsToFile(
        hls_res.Value().variants[0], out_file, control);
    ASSERT_TRUE(dl_res.HasValue()) << dl_res.GetError().message;
    EXPECT_EQ(dl_res.Value(), seg1.size() + seg2.size());

    {
        std::ifstream in(out_file, std::ios::binary);
        std::ostringstream oss;
        oss << in.rdbuf();
        EXPECT_EQ(oss.str(), seg1 + seg2);
    }

    std::filesystem::remove_all(dir, ec);
}

}  // namespace
