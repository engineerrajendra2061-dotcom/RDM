#pragma once

#include "rdm/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace rdm::platform {

class PositionalFile {
public:
    PositionalFile() = default;
    ~PositionalFile();

    PositionalFile(const PositionalFile&) = delete;
    PositionalFile& operator=(const PositionalFile&) = delete;
    PositionalFile(PositionalFile&& other) noexcept;
    PositionalFile& operator=(PositionalFile&& other) noexcept;

    [[nodiscard]] rdm::core::Result<void> OpenReadWrite(const std::filesystem::path& path);
    [[nodiscard]] rdm::core::Result<void> Preallocate(std::uint64_t size_bytes);
    [[nodiscard]] rdm::core::Result<void> WriteAt(std::uint64_t offset,
                                                  std::span<const std::byte> data);
    [[nodiscard]] rdm::core::Result<std::size_t> ReadAt(std::uint64_t offset,
                                                        std::span<std::byte> buffer);
    [[nodiscard]] rdm::core::Result<void> Flush();
    void Close() noexcept;

    [[nodiscard]] bool IsOpen() const noexcept;

private:
#if defined(_WIN32)
    void* handle_{nullptr};
#else
    int fd_{-1};
#endif
};

[[nodiscard]] rdm::core::Result<void> AtomicReplaceFile(
    const std::filesystem::path& source_path,
    const std::filesystem::path& dest_path);

[[nodiscard]] rdm::core::Result<std::uint64_t> GetAvailableDiskSpace(
    const std::filesystem::path& directory);

[[nodiscard]] rdm::core::Result<void> OpenFileDefault(const std::filesystem::path& path);
[[nodiscard]] rdm::core::Result<void> RevealInFileManager(const std::filesystem::path& path);

}  // namespace rdm::platform
