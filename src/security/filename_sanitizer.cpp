#include "rdm/security/filename_sanitizer.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <string>

namespace rdm::security {

namespace {

bool IsReservedWindowsName(std::string_view stem) {
    constexpr std::array<std::string_view, 22> kReserved = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};

    std::string upper;
    upper.reserve(stem.size());
    for (char ch : stem) {
        upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
    }
    return std::find(kReserved.begin(), kReserved.end(), upper) != kReserved.end();
}

bool IsForbiddenFilenameChar(unsigned char ch) {
    if (ch < 0x20U || ch == 0x7FU) {
        return true;
    }
    switch (ch) {
        case '<':
        case '>':
        case ':':
        case '"':
        case '/':
        case '\\':
        case '|':
        case '?':
        case '*':
            return true;
        default:
            return false;
    }
}

}  // namespace

std::string SanitizeFilename(std::string_view raw_name, std::string_view fallback) {
    // Strip any directory prefix sent by remote headers or URLs
    const std::size_t last_fwd = raw_name.rfind('/');
    const std::size_t last_bwd = raw_name.rfind('\\');
    std::size_t cut = std::string_view::npos;
    if (last_fwd != std::string_view::npos && last_bwd != std::string_view::npos) {
        cut = std::max(last_fwd, last_bwd);
    } else if (last_fwd != std::string_view::npos) {
        cut = last_fwd;
    } else if (last_bwd != std::string_view::npos) {
        cut = last_bwd;
    }
    if (cut != std::string_view::npos) {
        raw_name.remove_prefix(cut + 1);
    }

    std::string sanitized;
    sanitized.reserve(raw_name.size());
    for (char ch : raw_name) {
        const auto u = static_cast<unsigned char>(ch);
        if (IsForbiddenFilenameChar(u)) {
            sanitized.push_back('_');
        } else {
            sanitized.push_back(ch);
        }
    }

    while (!sanitized.empty() &&
           (sanitized.front() == ' ' || sanitized.front() == '.')) {
        sanitized.erase(sanitized.begin());
    }
    while (!sanitized.empty() &&
           (sanitized.back() == ' ' || sanitized.back() == '.')) {
        sanitized.pop_back();
    }

    if (sanitized.empty() || sanitized == "." || sanitized == "..") {
        sanitized = std::string(fallback.empty() ? "download.bin" : fallback);
    }

    const std::size_t dot_pos = sanitized.find('.');
    const std::string_view stem =
        (dot_pos == std::string::npos) ? std::string_view(sanitized)
                                       : std::string_view(sanitized).substr(0, dot_pos);
    if (IsReservedWindowsName(stem)) {
        sanitized.insert(0, "_");
    }

    constexpr std::size_t kMaxFilenameBytes = 200;
    if (sanitized.size() > kMaxFilenameBytes) {
        const std::size_t ext_pos = sanitized.rfind('.');
        if (ext_pos != std::string::npos && sanitized.size() - ext_pos <= 24) {
            const std::string ext = sanitized.substr(ext_pos);
            sanitized.resize(kMaxFilenameBytes - ext.size());
            sanitized += ext;
        } else {
            sanitized.resize(kMaxFilenameBytes);
        }
    }

    return sanitized;
}

rdm::core::Result<std::filesystem::path> ResolveConfinedPath(
    const std::filesystem::path& base_directory,
    std::string_view raw_filename) {
    if (base_directory.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::UnsafePath,
            "Destination base directory cannot be empty."};
    }

    const std::string clean_name = SanitizeFilename(raw_filename);
    const std::filesystem::path normalized_base = base_directory.lexically_normal();
    const std::filesystem::path candidate = (normalized_base / clean_name).lexically_normal();
    const std::filesystem::path rel = candidate.lexically_relative(normalized_base);

    if (rel.empty() || rel.is_absolute()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::UnsafePath,
            "Resolved path escaped destination directory."};
    }
    for (const auto& part : rel) {
        if (part == "..") {
            return rdm::core::Error{
                rdm::core::ErrorCode::UnsafePath,
                "Path traversal segment detected in resolved path."};
        }
    }

    return candidate;
}

}  // namespace rdm::security
