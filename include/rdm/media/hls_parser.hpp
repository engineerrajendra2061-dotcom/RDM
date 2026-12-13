#pragma once

#include "rdm/core/result.hpp"
#include "rdm/media/media_types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace rdm::media {

class HlsParser {
public:
    [[nodiscard]] static rdm::core::Result<MediaInspectResult> ParsePlaylist(
        std::string_view base_url,
        std::string_view m3u8_content);

    [[nodiscard]] static std::string ResolveRelativeUrl(
        std::string_view base_url,
        std::string_view ref);
};

}  // namespace rdm::media
