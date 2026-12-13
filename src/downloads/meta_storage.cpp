#include "rdm/downloads/meta_storage.hpp"

#include "rdm/core/json.hpp"
#include "rdm/platform/file_ops.hpp"

#include <fstream>
#include <sstream>

namespace rdm::downloads {

std::filesystem::path MetaStorage::MetaPathForPart(const std::filesystem::path& part_path) {
    return std::filesystem::path(part_path.string() + ".meta");
}

bool MetaStorage::HasMeta(const std::filesystem::path& part_path) {
    std::error_code ec;
    return std::filesystem::exists(MetaPathForPart(part_path), ec);
}

rdm::core::Result<void> MetaStorage::SaveMeta(
    const std::filesystem::path& part_path,
    const DownloadItem& item) {
    const std::filesystem::path meta_path = MetaPathForPart(part_path);
    const std::filesystem::path temp_meta = meta_path.string() + ".tmp";

    std::error_code ec;
    if (meta_path.has_parent_path()) {
        std::filesystem::create_directories(meta_path.parent_path(), ec);
        if (ec) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to create directory for metadata: " + ec.message()
            };
        }
    }

    {
        std::ofstream out(temp_meta, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to open temp metadata file for writing: " + temp_meta.string()
            };
        }
        const std::string serialized = rdm::core::JsonValue(item.ToJson()).Dump(2);
        out.write(serialized.data(), static_cast<std::streamsize>(serialized.size()));
        if (!out.good()) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to write metadata content"
            };
        }
    }

    return rdm::platform::AtomicReplaceFile(temp_meta, meta_path);
}

rdm::core::Result<DownloadItem> MetaStorage::LoadMeta(const std::filesystem::path& part_path) {
    const std::filesystem::path meta_path = MetaPathForPart(part_path);
    std::error_code ec;
    if (!std::filesystem::exists(meta_path, ec)) {
        return rdm::core::Error{
            rdm::core::ErrorCode::NotFound,
            "Metadata file does not exist: " + meta_path.string()
        };
    }

    std::ifstream in(meta_path, std::ios::binary);
    if (!in.is_open()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Failed to open metadata file: " + meta_path.string()
        };
    }

    std::ostringstream ss;
    ss << in.rdbuf();

    auto json_res = rdm::core::JsonValue::Parse(ss.str());
    if (!json_res) {
        return json_res.GetError();
    }

    return DownloadItem::FromJson(json_res.Value());
}

rdm::core::Result<void> MetaStorage::RemoveMeta(const std::filesystem::path& part_path) {
    const std::filesystem::path meta_path = MetaPathForPart(part_path);
    std::error_code ec;
    std::filesystem::remove(meta_path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Failed to delete metadata file: " + ec.message()
        };
    }
    return rdm::core::Result<void>::Ok();
}

}  // namespace rdm::downloads
