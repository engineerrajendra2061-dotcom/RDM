#include "rdm/downloads/destination_resolver.hpp"

#include "rdm/downloads/file_categorizer.hpp"
#include "rdm/platform/paths.hpp"
#include "rdm/security/filename_sanitizer.hpp"

namespace rdm::downloads {

rdm::core::Result<std::filesystem::path> DestinationResolver::ResolveTargetDirectory(
    const rdm::core::AppSettings& settings,
    FileCategory category,
    const std::filesystem::path& user_specified_dir) {
    std::filesystem::path base = user_specified_dir;
    if (base.empty()) {
        if (!settings.default_download_dir.empty()) {
            base = settings.default_download_dir;
        } else {
            base = rdm::platform::GetAppDirectories().downloads_dir;
        }
    }

    if (settings.organize_by_category) {
        const std::string cat_key = std::string(FileCategoryToString(category));
        const auto it = settings.category_folders.find(cat_key);
        if (it != settings.category_folders.end() && !it->second.empty()) {
            std::filesystem::path cat_path(it->second);
            if (cat_path.is_absolute()) {
                base = cat_path;
            } else {
                base = base / cat_path;
            }
        } else {
            base = base / GetCategoryDefaultSubfolder(category);
        }
    }

    std::error_code ec;
    std::filesystem::create_directories(base, ec);
    if (ec) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Failed to create target download directory: " + ec.message()
        };
    }

    return base.lexically_normal();
}

std::string DestinationResolver::MakeUniqueFilename(
    const std::filesystem::path& directory,
    std::string_view filename) {
    const std::string sanitized = rdm::security::SanitizeFilename(filename);
    const std::filesystem::path target = directory / sanitized;

    std::error_code ec;
    if (!std::filesystem::exists(target, ec)) {
        return sanitized;
    }

    // Split stem and extension, recognizing compound extensions like .tar.gz
    std::string stem = sanitized;
    std::string ext;

    static constexpr std::string_view kCompounds[] = {
        ".tar.gz", ".tar.bz2", ".tar.xz", ".tar.zst"
    };
    bool found_compound = false;
    for (auto c : kCompounds) {
        if (sanitized.size() > c.size() &&
            sanitized.compare(sanitized.size() - c.size(), c.size(), c) == 0) {
            stem = sanitized.substr(0, sanitized.size() - c.size());
            ext = std::string(c);
            found_compound = true;
            break;
        }
    }

    if (!found_compound) {
        const auto dot = sanitized.rfind('.');
        if (dot != std::string::npos && dot > 0) {
            stem = sanitized.substr(0, dot);
            ext = sanitized.substr(dot);
        }
    }

    int counter = 1;
    while (counter < 100000) {
        const std::string candidate = stem + " (" + std::to_string(counter) + ")" + ext;
        if (!std::filesystem::exists(directory / candidate, ec)) {
            return candidate;
        }
        ++counter;
    }
    return sanitized;
}

rdm::core::Result<ResolvedDestination> DestinationResolver::ResolveDestination(
    const rdm::core::AppSettings& settings,
    std::string_view raw_filename,
    FileCategory category,
    const std::filesystem::path& user_specified_dir,
    rdm::core::OverwritePolicy policy_override) {
    auto target_dir_res = ResolveTargetDirectory(settings, category, user_specified_dir);
    if (!target_dir_res) {
        return target_dir_res.GetError();
    }
    const std::filesystem::path target_dir = target_dir_res.Value();

    std::string clean_name = rdm::security::SanitizeFilename(raw_filename);
    std::filesystem::path candidate = target_dir / clean_name;

    ResolvedDestination result;
    result.target_directory = target_dir;
    result.should_skip = false;

    std::error_code ec;
    if (std::filesystem::exists(candidate, ec)) {
        switch (policy_override) {
            case rdm::core::OverwritePolicy::Skip:
                result.should_skip = true;
                break;
            case rdm::core::OverwritePolicy::AutoRename:
                clean_name = MakeUniqueFilename(target_dir, clean_name);
                candidate = target_dir / clean_name;
                break;
            case rdm::core::OverwritePolicy::Overwrite:
            case rdm::core::OverwritePolicy::Ask:
                // Keep target filename for overwrite
                break;
        }
    }

    auto confined = rdm::security::ResolveConfinedPath(target_dir, clean_name);
    if (!confined) {
        return confined.GetError();
    }

    result.filename = clean_name;
    result.final_path = confined.Value();
    result.part_path = target_dir / (clean_name + ".rdm.part");

    return result;
}

}  // namespace rdm::downloads
