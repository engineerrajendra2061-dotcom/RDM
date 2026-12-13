#include "rdm/security/sha256.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <span>
#include <string_view>
#include <vector>

namespace {

std::vector<std::byte> ToBytes(std::string_view text) {
    std::vector<std::byte> out;
    out.reserve(text.size());
    for (char ch : text) {
        out.push_back(static_cast<std::byte>(ch));
    }
    return out;
}

TEST(SecuritySha256Test, MatchesNistVectors) {
    const auto empty_res = rdm::security::Sha256Hasher::HashBytes({});
    ASSERT_TRUE(empty_res.HasValue());
    EXPECT_EQ(empty_res.Value(),
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const auto abc_bytes = ToBytes("abc");
    const auto abc_res = rdm::security::Sha256Hasher::HashBytes(abc_bytes);
    ASSERT_TRUE(abc_res.HasValue());
    EXPECT_EQ(abc_res.Value(),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST(SecuritySha256Test, HashesFileStreaming) {
    const std::filesystem::path temp_file =
        std::filesystem::temp_directory_path() / "rdm_sha256_unit_test.bin";
    {
        std::ofstream out(temp_file, std::ios::binary);
        ASSERT_TRUE(out.is_open());
        out << "abc";
    }

    const auto file_res = rdm::security::Sha256Hasher::HashFile(temp_file);
    std::error_code ec;
    std::filesystem::remove(temp_file, ec);

    ASSERT_TRUE(file_res.HasValue());
    EXPECT_EQ(file_res.Value(),
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

}  // namespace
