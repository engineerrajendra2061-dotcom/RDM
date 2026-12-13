#pragma once

#include "rdm/core/result.hpp"
#include "rdm/core/settings.hpp"
#include "rdm/downloads/download_types.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace rdm::downloads {

struct ResolvedDestination {
    std::filesystem::path target_directory;
    std::string filename;
    std::filesystem::path final_path;
    std::filesystem::path part_path;
    bool should_skip{false};
};

class DestinationResolver {
public:
    [[nodiscard]] static rdm::core::Result<std::filesystem::path> ResolveTargetDirectory(
        const rdm::core::AppSettings& settings,
        FileCategory category,
        const std::filesystem::path& user_specified_dir = {});

    [[nodiscard]] static rdm::core::Result<ResolvedDestination> ResolveDestination(
        const rdm::core::AppSettings& settings,
        std::string_view raw_filename,
        FileCategory category,
        const std::filesystem::path& user_specified_dir = {},
        rdm::core::OverwritePolicy policy_override = rdm::core::OverwritePolicy::AutoRename);

    [[nodiscard]] static std::string MakeUniqueFilename(
        const std::filesystem::path& directory,
        std::string_view filename);
};

}  // namespace rdm::downloads
