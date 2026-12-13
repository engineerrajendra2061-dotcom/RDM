#include "rdm/downloads/file_categorizer.hpp"

#include <gtest/gtest.h>

namespace {

using rdm::downloads::FileCategory;
using rdm::downloads::CategorizeFile;

TEST(FileCategorizerTest, CorrectlyCategorizesDocuments) {
    EXPECT_EQ(CategorizeFile("document.pdf"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("thesis.docx"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("table.XLSX"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("slides.pptx"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("notes.txt"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("book.epub"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("data.csv"), FileCategory::Documents);
}

TEST(FileCategorizerTest, CorrectlyCategorizesMedia) {
    EXPECT_EQ(CategorizeFile("movie.mp4"), FileCategory::Videos);
    EXPECT_EQ(CategorizeFile("clip.mkv"), FileCategory::Videos);
    EXPECT_EQ(CategorizeFile("stream.webm"), FileCategory::Videos);
    EXPECT_EQ(CategorizeFile("song.mp3"), FileCategory::Music);
    EXPECT_EQ(CategorizeFile("track.flac"), FileCategory::Music);
    EXPECT_EQ(CategorizeFile("audio.opus"), FileCategory::Music);
}

TEST(FileCategorizerTest, CorrectlyCategorizesSoftwareAndArchives) {
    EXPECT_EQ(CategorizeFile("setup.exe"), FileCategory::Programs);
    EXPECT_EQ(CategorizeFile("installer.msi"), FileCategory::Programs);
    EXPECT_EQ(CategorizeFile("package.deb"), FileCategory::Programs);
    EXPECT_EQ(CategorizeFile("app.AppImage"), FileCategory::Programs);
    EXPECT_EQ(CategorizeFile("system.iso"), FileCategory::Programs);

    EXPECT_EQ(CategorizeFile("bundle.zip"), FileCategory::Archives);
    EXPECT_EQ(CategorizeFile("archive.7z"), FileCategory::Archives);
    EXPECT_EQ(CategorizeFile("backup.tar.gz"), FileCategory::Archives);
    EXPECT_EQ(CategorizeFile("source.tar.xz"), FileCategory::Archives);
    EXPECT_EQ(CategorizeFile("data.tar.zst"), FileCategory::Archives);
}

TEST(FileCategorizerTest, CorrectlyCategorizesImagesAndDev) {
    EXPECT_EQ(CategorizeFile("photo.jpg"), FileCategory::Images);
    EXPECT_EQ(CategorizeFile("icon.svg"), FileCategory::Images);
    EXPECT_EQ(CategorizeFile("graphic.webp"), FileCategory::Images);

    EXPECT_EQ(CategorizeFile("index.html"), FileCategory::Development);
    EXPECT_EQ(CategorizeFile("script.py"), FileCategory::Development);
    EXPECT_EQ(CategorizeFile("main.cpp"), FileCategory::Development);
    EXPECT_EQ(CategorizeFile("config.json"), FileCategory::Development);
}

TEST(FileCategorizerTest, HandlesUnknownAndFallsBackToMime) {
    EXPECT_EQ(CategorizeFile("unknown_binary"), FileCategory::Other);
    EXPECT_EQ(CategorizeFile("custom.xyz123"), FileCategory::Other);

    // Mime fallback
    EXPECT_EQ(CategorizeFile("blob", "video/mp4"), FileCategory::Videos);
    EXPECT_EQ(CategorizeFile("unknown", "application/pdf"), FileCategory::Documents);
    EXPECT_EQ(CategorizeFile("data", "image/png"), FileCategory::Images);
    EXPECT_EQ(CategorizeFile("payload", "application/zip"), FileCategory::Archives);
}

}  // namespace
