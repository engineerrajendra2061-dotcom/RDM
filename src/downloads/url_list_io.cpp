#include "rdm/downloads/url_list_io.hpp"

#include "rdm/core/json.hpp"
#include "rdm/platform/file_ops.hpp"
#include "rdm/security/url_validator.hpp"

#include <fstream>
#include <sstream>

namespace rdm::downloads {

namespace {

std::string_view TrimWhitespace(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

}  // namespace

rdm::core::Result<std::vector<BatchUrlEntry>> UrlListIo::ParseTextLines(std::string_view content) {
    std::vector<BatchUrlEntry> result;
    std::istringstream stream{std::string(content)};
    std::string line;

    while (std::getline(stream, line)) {
        std::string_view trimmed = TrimWhitespace(line);
        if (trimmed.empty() || trimmed.front() == '#') {
            continue; // Skip comments and empty lines
        }

        auto valid = rdm::security::ValidateAndParseUrl(trimmed);
        if (valid) {
            BatchUrlEntry entry;
            entry.url = valid.Value().normalized_url;
            entry.suggested_filename = valid.Value().suggested_filename;
            result.push_back(std::move(entry));
        }
    }

    return result;
}

rdm::core::Result<std::vector<BatchUrlEntry>> UrlListIo::ParseJson(std::string_view json_content) {
    auto parsed = rdm::core::JsonValue::Parse(json_content);
    if (!parsed) {
        return parsed.GetError();
    }

    std::vector<BatchUrlEntry> result;
    const auto& root = parsed.Value();

    if (root.IsArray()) {
        for (const auto& item : root.AsArray()) {
            if (item.IsString()) {
                auto valid = rdm::security::ValidateAndParseUrl(item.AsString());
                if (valid) {
                    BatchUrlEntry entry;
                    entry.url = valid.Value().normalized_url;
                    entry.suggested_filename = valid.Value().suggested_filename;
                    result.push_back(std::move(entry));
                }
            } else if (item.IsObject()) {
                const auto* url_val = item.Find("url");
                if (url_val && url_val->IsString()) {
                    auto valid = rdm::security::ValidateAndParseUrl(url_val->AsString());
                    if (valid) {
                        BatchUrlEntry entry;
                        entry.url = valid.Value().normalized_url;
                        const auto* fn = item.Find("filename");
                        if (fn && fn->IsString() && !fn->AsString().empty()) {
                            entry.suggested_filename = fn->AsString();
                        } else {
                            entry.suggested_filename = valid.Value().suggested_filename;
                        }
                        result.push_back(std::move(entry));
                    }
                }
            }
        }
    }

    return result;
}

rdm::core::Result<std::vector<BatchUrlEntry>> UrlListIo::ImportFromFile(const std::filesystem::path& file_path) {
    std::ifstream file(file_path, std::ios::binary);
    if (!file.is_open()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Could not open file: " + file_path.string()
        };
    }

    std::ostringstream ss;
    ss << file.rdbuf();
    const std::string content = ss.str();

    // Check extension
    if (file_path.extension() == ".json") {
        return ParseJson(content);
    }
    return ParseTextLines(content);
}

rdm::core::Result<void> UrlListIo::ExportToTextFile(
    const std::filesystem::path& file_path,
    const std::vector<std::string>& urls) {
    const std::filesystem::path tmp_path = file_path.string() + ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::trunc);
        if (!out.is_open()) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to open file for writing: " + tmp_path.string()
            };
        }
        for (const auto& url : urls) {
            out << url << "\n";
        }
        if (!out.good()) {
            return rdm::core::Error{rdm::core::ErrorCode::IoError, "Write error during text export"};
        }
    }
    return rdm::platform::AtomicReplaceFile(tmp_path, file_path);
}

rdm::core::Result<void> UrlListIo::ExportToJsonFile(
    const std::filesystem::path& file_path,
    const std::vector<BatchUrlEntry>& entries) {
    const std::filesystem::path tmp_path = file_path.string() + ".tmp";
    {
        std::ofstream out(tmp_path, std::ios::trunc);
        if (!out.is_open()) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to open file for writing: " + tmp_path.string()
            };
        }
        rdm::core::JsonArray arr;
        arr.reserve(entries.size());
        for (const auto& e : entries) {
            rdm::core::JsonObject obj;
            obj.emplace("url", rdm::core::JsonValue(e.url));
            if (!e.suggested_filename.empty()) {
                obj.emplace("filename", rdm::core::JsonValue(e.suggested_filename));
            }
            arr.emplace_back(std::move(obj));
        }
        const std::string text = rdm::core::JsonValue(std::move(arr)).Dump(2) + "\n";
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out.good()) {
            return rdm::core::Error{rdm::core::ErrorCode::IoError, "Write error during JSON export"};
        }
    }
    return rdm::platform::AtomicReplaceFile(tmp_path, file_path);
}

}  // namespace rdm::downloads
