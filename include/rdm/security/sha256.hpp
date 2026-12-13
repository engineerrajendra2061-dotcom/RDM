#pragma once

#include "rdm/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <span>

namespace rdm::security {

class Sha256Hasher {
public:
    Sha256Hasher();
    ~Sha256Hasher();

    Sha256Hasher(const Sha256Hasher&) = delete;
    Sha256Hasher& operator=(const Sha256Hasher&) = delete;
    Sha256Hasher(Sha256Hasher&&) noexcept;
    Sha256Hasher& operator=(Sha256Hasher&&) noexcept;

    [[nodiscard]] rdm::core::Result<void> Update(std::span<const std::byte> data);
    [[nodiscard]] rdm::core::Result<std::string> FinalizeHex();

    [[nodiscard]] static rdm::core::Result<std::string> HashBytes(
        std::span<const std::byte> data);
    [[nodiscard]] static rdm::core::Result<std::string> HashFile(
        const std::filesystem::path& file_path);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace rdm::security
