#include "rdm/platform/file_ops.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <string_view>
#include <vector>

namespace {

std::vector<std::byte> BytesOf(std::string_view text) {
    std::vector<std::byte> out;
    out.reserve(text.size());
    for (char ch : text) {
        out.push_back(static_cast<std::byte>(ch));
    }
    return out;
}

TEST(PlatformFileOpsTest, PositionalWritesAndAtomicReplace) {
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "rdm_fileops_unit_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);

    const std::filesystem::path part = dir / "sample.bin.rdm.part";
    const std::filesystem::path final_path = dir / "sample.bin";

    {
        rdm::platform::PositionalFile file;
        ASSERT_TRUE(file.OpenReadWrite(part).HasValue());
        ASSERT_TRUE(file.Preallocate(12).HasValue());

        // Write tail before head to confirm positional independence
        ASSERT_TRUE(file.WriteAt(6, BytesOf("WORLD!")).HasValue());
        ASSERT_TRUE(file.WriteAt(0, BytesOf("HELLO ")).HasValue());
        ASSERT_TRUE(file.Flush().HasValue());

        std::array<std::byte, 12> buf{};
        const auto read_res = file.ReadAt(0, buf);
        ASSERT_TRUE(read_res.HasValue());
        EXPECT_EQ(read_res.Value(), 12U);
        const std::string text(reinterpret_cast<const char*>(buf.data()), buf.size());
        EXPECT_EQ(text, "HELLO WORLD!");
    }

    ASSERT_TRUE(rdm::platform::AtomicReplaceFile(part, final_path).HasValue());
    EXPECT_FALSE(std::filesystem::exists(part));
    EXPECT_TRUE(std::filesystem::exists(final_path));

    const auto space_res = rdm::platform::GetAvailableDiskSpace(dir);
    ASSERT_TRUE(space_res.HasValue());
    EXPECT_GT(space_res.Value(), 0ULL);

    std::filesystem::remove_all(dir, ec);
}

}  // namespace
