#include "rdm/downloads/file_categorizer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace rdm::downloads {

namespace {

std::string ToLowerAscii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char ch : input) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

bool HasExtension(std::string_view lower_name, std::string_view ext) {
    if (lower_name.size() < ext.size() + 1) {
        return false;
    }
    if (lower_name.substr(lower_name.size() - ext.size()) == ext) {
        if (lower_name[lower_name.size() - ext.size() - 1] == '.') {
            return true;
        }
    }
    return false;
}

bool MatchesCompoundExtension(std::string_view lower_name, std::string_view compound_ext) {
    if (lower_name.size() < compound_ext.size() + 1) {
        return false;
    }
    if (lower_name.substr(lower_name.size() - compound_ext.size()) == compound_ext) {
        if (lower_name[lower_name.size() - compound_ext.size() - 1] == '.') {
            return true;
        }
    }
    return false;
}

template <std::size_t N>
bool MatchesAnyExtension(std::string_view lower_name, const std::array<std::string_view, N>& list) {
    for (const auto& ext : list) {
        if (HasExtension(lower_name, ext)) {
            return true;
        }
    }
    return false;
}

}  // namespace

FileCategory CategorizeFile(std::string_view filename, std::string_view mime_type) noexcept {
    const std::string lower = ToLowerAscii(filename);

    // 1. Check compound archive extensions first (e.g. .tar.gz, .tar.xz)
    static constexpr std::array<std::string_view, 6> kCompoundArchives = {
        "tar.gz", "tar.bz2", "tar.xz", "tar.zst", "tar.lz4", "tar.lz"
    };
    for (const auto& comp : kCompoundArchives) {
        if (MatchesCompoundExtension(lower, comp)) {
            return FileCategory::Archives;
        }
    }

    // 2. Check categorized extensions
    static constexpr std::array<std::string_view, 13> kDocuments = {
        "pdf", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "txt", "rtf", "csv", "epub", "mobi", "odt"
    };
    if (MatchesAnyExtension(lower, kDocuments)) return FileCategory::Documents;

    static constexpr std::array<std::string_view, 12> kVideos = {
        "mp4", "mkv", "avi", "mov", "wmv", "flv", "webm", "m4v", "mpeg", "mpg", "3gp", "ts"
    };
    if (MatchesAnyExtension(lower, kVideos)) return FileCategory::Videos;

    static constexpr std::array<std::string_view, 10> kMusic = {
        "mp3", "wav", "flac", "aac", "m4a", "ogg", "opus", "wma", "aiff", "alac"
    };
    if (MatchesAnyExtension(lower, kMusic)) return FileCategory::Music;

    static constexpr std::array<std::string_view, 11> kPrograms = {
        "exe", "msi", "msix", "appx", "deb", "rpm", "appimage", "iso", "img", "dmg", "apk"
    };
    if (MatchesAnyExtension(lower, kPrograms)) return FileCategory::Programs;

    static constexpr std::array<std::string_view, 14> kArchives = {
        "zip", "rar", "7z", "tar", "gz", "bz2", "xz", "zst", "tgz", "tbz2", "txz", "lz", "lzma", "cab"
    };
    if (MatchesAnyExtension(lower, kArchives)) return FileCategory::Archives;

    static constexpr std::array<std::string_view, 10> kImages = {
        "jpg", "jpeg", "png", "gif", "webp", "svg", "bmp", "tiff", "ico", "avif"
    };
    if (MatchesAnyExtension(lower, kImages)) return FileCategory::Images;

    static constexpr std::array<std::string_view, 21> kDevelopment = {
        "html", "htm", "css", "js", "mjs", "cjs", "json", "xml", "yaml", "yml",
        "sql", "py", "cpp", "c", "h", "hpp", "cc", "cxx", "java", "rs", "go"
    };
    if (MatchesAnyExtension(lower, kDevelopment)) return FileCategory::Development;

    // 3. Fallback to MIME type if filename extension was unrecognized or absent
    if (!mime_type.empty()) {
        const std::string lower_mime = ToLowerAscii(mime_type);
        const auto has_mime = [&](std::string_view token) {
            return lower_mime.find(token) != std::string::npos;
        };
        if (lower_mime.starts_with("video/")) return FileCategory::Videos;
        if (lower_mime.starts_with("audio/")) return FileCategory::Music;
        if (lower_mime.starts_with("image/")) return FileCategory::Images;
        if (lower_mime.starts_with("text/html") ||
            lower_mime.starts_with("text/css") ||
            lower_mime.starts_with("text/javascript") ||
            lower_mime.starts_with("application/json") ||
            lower_mime.starts_with("application/xml")) {
            return FileCategory::Development;
        }
        if (lower_mime.starts_with("text/") ||
            lower_mime == "application/pdf" ||
            has_mime("officedocument") ||
            has_mime("msword") ||
            has_mime("ms-excel")) {
            return FileCategory::Documents;
        }
        if (has_mime("zip") ||
            has_mime("compressed") ||
            has_mime("tar") ||
            has_mime("7z") ||
            has_mime("archive")) {
            return FileCategory::Archives;
        }
        if (lower_mime == "application/x-msdos-program" ||
            lower_mime == "application/x-debian-package" ||
            lower_mime == "application/x-rpm" ||
            lower_mime == "application/vnd.android.package-archive") {
            return FileCategory::Programs;
        }
    }

    return FileCategory::Other;
}

std::string_view GetCategoryDefaultSubfolder(FileCategory category) noexcept {
    switch (category) {
        case FileCategory::Documents: return "Documents";
        case FileCategory::Videos: return "Videos";
        case FileCategory::Music: return "Music";
        case FileCategory::Programs: return "Programs";
        case FileCategory::Archives: return "Archives";
        case FileCategory::Images: return "Images";
        case FileCategory::Development: return "Development";
        case FileCategory::Other: return "Other";
    }
    return "Other";
}

}  // namespace rdm::downloads
