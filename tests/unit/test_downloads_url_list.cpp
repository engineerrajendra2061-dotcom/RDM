#include "rdm/downloads/url_list_io.hpp"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

using rdm::downloads::UrlListIo;

TEST(UrlListIoTest, ParsesTextLinesWithCommentsAndWhitespace) {
    const std::string text = R"(
# Download list
https://example.com/file1.zip
  http://example.org/image.png

# Another comment
https://cdn.example.com/installer.exe
invalid://url
)";

    auto res = UrlListIo::ParseTextLines(text);
    ASSERT_TRUE(res.HasValue());
    EXPECT_EQ(res.Value().size(), 3U);
    EXPECT_EQ(res.Value()[0].url, "https://example.com/file1.zip");
    EXPECT_EQ(res.Value()[0].suggested_filename, "file1.zip");
    EXPECT_EQ(res.Value()[1].url, "http://example.org/image.png");
    EXPECT_EQ(res.Value()[1].suggested_filename, "image.png");
    EXPECT_EQ(res.Value()[2].url, "https://cdn.example.com/installer.exe");
    EXPECT_EQ(res.Value()[2].suggested_filename, "installer.exe");
}

TEST(UrlListIoTest, ParsesJsonArrayOfStringsAndObjects) {
    const std::string json_str = R"([
        "https://example.com/auto.iso",
        {
            "url": "https://example.com/custom.bin",
            "filename": "my_custom_name.bin"
        }
    ])";

    auto res = UrlListIo::ParseJson(json_str);
    ASSERT_TRUE(res.HasValue());
    ASSERT_EQ(res.Value().size(), 2U);
    EXPECT_EQ(res.Value()[0].url, "https://example.com/auto.iso");
    EXPECT_EQ(res.Value()[0].suggested_filename, "auto.iso");
    EXPECT_EQ(res.Value()[1].url, "https://example.com/custom.bin");
    EXPECT_EQ(res.Value()[1].suggested_filename, "my_custom_name.bin");
}

TEST(UrlListIoTest, ExportsAndImportsRoundTrip) {
    const std::filesystem::path temp_dir = std::filesystem::temp_directory_path() / "rdm_url_io_test";
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::filesystem::create_directories(temp_dir, ec);

    const std::filesystem::path text_file = temp_dir / "urls.txt";
    const std::vector<std::string> urls = {
        "https://example.com/doc1.pdf",
        "https://example.com/video.mp4"
    };

    ASSERT_TRUE(UrlListIo::ExportToTextFile(text_file, urls).HasValue());
    auto imported_txt = UrlListIo::ImportFromFile(text_file);
    ASSERT_TRUE(imported_txt.HasValue());
    ASSERT_EQ(imported_txt.Value().size(), 2U);
    EXPECT_EQ(imported_txt.Value()[0].url, urls[0]);
    EXPECT_EQ(imported_txt.Value()[1].url, urls[1]);

    const std::filesystem::path json_file = temp_dir / "urls.json";
    ASSERT_TRUE(UrlListIo::ExportToJsonFile(json_file, imported_txt.Value()).HasValue());
    auto imported_json = UrlListIo::ImportFromFile(json_file);
    ASSERT_TRUE(imported_json.HasValue());
    ASSERT_EQ(imported_json.Value().size(), 2U);
    EXPECT_EQ(imported_json.Value()[0].url, urls[0]);
    EXPECT_EQ(imported_json.Value()[1].url, urls[1]);

    std::filesystem::remove_all(temp_dir, ec);
}

}  // namespace
