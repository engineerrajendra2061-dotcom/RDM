#pragma once

#include "rdm/core/result.hpp"
#include "rdm/media/media_types.hpp"

#include <string_view>

namespace rdm::media {

class DashParser {
public:
    [[nodiscard]] static rdm::core::Result<MediaInspectResult> ParseManifest(
        std::string_view base_url,
        std::string_view mpd_content);
};

}  // namespace rdm::media
