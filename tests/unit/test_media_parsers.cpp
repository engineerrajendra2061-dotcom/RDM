#include "rdm/media/dash_parser.hpp"
#include "rdm/media/hls_parser.hpp"

#include <gtest/gtest.h>

namespace {

TEST(MediaParserTest, ParsesUnencryptedHlsMasterAndMediaPlaylists) {
    const std::string master = R"(#EXTM3U
#EXT-X-STREAM-INF:BANDWIDTH=2500000,RESOLUTION=1280x720,CODECS="avc1.4d401f,mp4a.40.2"
720p/stream.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=800000,RESOLUTION=640x360
360p/stream.m3u8
)";

    const auto res = rdm::media::HlsParser::ParsePlaylist(
        "https://cdn.example.com/live/master.m3u8", master);
    ASSERT_TRUE(res.HasValue());
    EXPECT_EQ(res.Value().source_type, rdm::media::MediaSourceType::HlsPlaylist);
    ASSERT_EQ(res.Value().variants.size(), 2U);
    EXPECT_EQ(res.Value().variants[0].label, "1280x720");
    EXPECT_EQ(res.Value().variants[0].bandwidth_bps, 2500000ULL);
    EXPECT_EQ(res.Value().variants[0].url, "https://cdn.example.com/live/720p/stream.m3u8");

    const std::string media_pl = R"(#EXTM3U
#EXTINF:5.0,
seg1.ts
#EXTINF:4.5,
/abs/seg2.ts
)";
    const auto media_res = rdm::media::HlsParser::ParsePlaylist(
        "https://cdn.example.com/live/720p/stream.m3u8", media_pl);
    ASSERT_TRUE(media_res.HasValue());
    ASSERT_EQ(media_res.Value().variants.size(), 1U);
    EXPECT_EQ(media_res.Value().duration_ms, 9500);
    ASSERT_EQ(media_res.Value().variants[0].segment_urls.size(), 2U);
    EXPECT_EQ(media_res.Value().variants[0].segment_urls[0],
              "https://cdn.example.com/live/720p/seg1.ts");
    EXPECT_EQ(media_res.Value().variants[0].segment_urls[1],
              "https://cdn.example.com/abs/seg2.ts");
}

TEST(MediaParserTest, RejectsEncryptedDrmHlsAndDashManifests) {
    const std::string encrypted_hls = R"(#EXTM3U
#EXT-X-KEY:METHOD=SAMPLE-AES,URI="skd://keyserver.example.com"
#EXTINF:6.0,
seg1.ts
)";
    const auto hls_res = rdm::media::HlsParser::ParsePlaylist(
        "https://cdn.example.com/protected.m3u8", encrypted_hls);
    EXPECT_FALSE(hls_res.HasValue());
    EXPECT_EQ(hls_res.GetError().code, rdm::core::ErrorCode::DrmProtected);

    const std::string drm_mpd = R"(<?xml version="1.0"?>
<MPD type="static">
  <Period>
    <AdaptationSet mimeType="video/mp4">
      <ContentProtection schemeIdUri="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed"/>
      <Representation id="1" width="1920" height="1080" bandwidth="5000000">
        <BaseURL>video.mp4</BaseURL>
      </Representation>
    </AdaptationSet>
  </Period>
</MPD>)";
    const auto dash_res = rdm::media::DashParser::ParseManifest(
        "https://cdn.example.com/manifest.mpd", drm_mpd);
    EXPECT_FALSE(dash_res.HasValue());
    EXPECT_EQ(dash_res.GetError().code, rdm::core::ErrorCode::DrmProtected);
}

TEST(MediaParserTest, ParsesUnencryptedDashManifest) {
    const std::string clear_mpd = R"(<?xml version="1.0"?>
<MPD type="static">
  <Period>
    <AdaptationSet>
      <Representation id="v1" mimeType="video/mp4" codecs="avc1.640028" width="1920" height="1080" bandwidth="4500000">
        <BaseURL>1080p.mp4</BaseURL>
      </Representation>
      <Representation id="a1" mimeType="audio/mp4" codecs="mp4a.40.2" bandwidth="128000">
        <BaseURL>audio.m4a</BaseURL>
      </Representation>
    </AdaptationSet>
  </Period>
</MPD>)";

    const auto res = rdm::media::DashParser::ParseManifest(
        "https://cdn.example.com/vod/manifest.mpd", clear_mpd);
    ASSERT_TRUE(res.HasValue());
    ASSERT_EQ(res.Value().variants.size(), 2U);
    EXPECT_EQ(res.Value().variants[0].label, "1920x1080");
    EXPECT_EQ(res.Value().variants[0].url, "https://cdn.example.com/vod/1080p.mp4");
    EXPECT_TRUE(res.Value().variants[1].is_audio_only);
    EXPECT_EQ(res.Value().variants[1].url, "https://cdn.example.com/vod/audio.m4a");
}

}  // namespace
