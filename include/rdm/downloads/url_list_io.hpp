#pragma once

#include "rdm/core/result.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace rdm::downloads {

struct BatchUrlEntry {
    std::string url;
    std::string suggested_filename;
};

class UrlListIo {
public:
    [[nodiscard]] static rdm::core::Result<std::vector<BatchUrlEntry>> ImportFromFile(
        const std::filesystem::path& file_path);

    [[nodiscard]] static rdm::core::Result<std::vector<BatchUrlEntry>> ParseTextLines(
        std::string_view content);

    [[nodiscard]] static rdm::core::Result<std::vector<BatchUrlEntry>> ParseJson(
        std::string_view json_content);

    [[nodiscard]] static rdm::core::Result<void> ExportToTextFile(
        const std::filesystem::path& file_path,
        const std::vector<std::string>& urls);

    [[nodiscard]] static rdm::core::Result<void> ExportToJsonFile(
        const std::filesystem::path& file_path,
        const std::vector<BatchUrlEntry>& entries);
};

}  // namespace rdm::downloads
