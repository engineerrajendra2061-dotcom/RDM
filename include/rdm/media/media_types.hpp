#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace rdm::media {

enum class MediaSourceType : std::uint8_t {
    DirectMedia = 0,
    HlsPlaylist = 1,
    DashManifest = 2,
    UnsupportedOrProtected = 3
};

struct MediaVariant {
    std::string id;
    std::string label;
    std::string url;
    std::string mime_type;
    std::string codecs;
    int width{0};
    int height{0};
    std::uint64_t bandwidth_bps{0};
    bool is_audio_only{false};
    std::vector<std::string> segment_urls;
};

struct MediaInspectResult {
    MediaSourceType source_type{MediaSourceType::DirectMedia};
    std::string source_url;
    std::string title;
    std::string container_format;
    std::int64_t duration_ms{0};
    bool drm_protected{false};
    std::string status_explanation;
    std::vector<MediaVariant> variants;
};

}  // namespace rdm::media
