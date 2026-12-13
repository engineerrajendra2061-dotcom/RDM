#pragma once

#include "rdm/core/result.hpp"
#include "rdm/downloads/download_types.hpp"

#include <filesystem>

namespace rdm::downloads {

class MetaStorage {
public:
    [[nodiscard]] static std::filesystem::path MetaPathForPart(const std::filesystem::path& part_path);

    [[nodiscard]] static rdm::core::Result<void> SaveMeta(
        const std::filesystem::path& part_path,
        const DownloadItem& item);

    [[nodiscard]] static rdm::core::Result<DownloadItem> LoadMeta(
        const std::filesystem::path& part_path);

    [[nodiscard]] static rdm::core::Result<void> RemoveMeta(
        const std::filesystem::path& part_path);

    [[nodiscard]] static bool HasMeta(const std::filesystem::path& part_path);
};

}  // namespace rdm::downloads
