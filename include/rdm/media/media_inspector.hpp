#pragma once

#include "rdm/core/result.hpp"
#include "rdm/engine/download_engine.hpp"
#include "rdm/media/media_types.hpp"
#include "rdm/networking/network_config.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string_view>

namespace rdm::media {

class MediaInspector {
public:
    [[nodiscard]] static rdm::core::Result<MediaInspectResult> InspectUrl(
        std::string_view url,
        const rdm::networking::NetworkConfig& config = {});

    [[nodiscard]] static rdm::core::Result<std::uint64_t> DownloadSegmentsToFile(
        const MediaVariant& variant,
        const std::filesystem::path& output_file,
        rdm::engine::TransferControl& control,
        const rdm::networking::NetworkConfig& config = {},
        const std::function<void(std::size_t done_segments,
                                 std::size_t total_segments,
                                 std::uint64_t bytes_written)>& on_progress = {});
};

}  // namespace rdm::media
