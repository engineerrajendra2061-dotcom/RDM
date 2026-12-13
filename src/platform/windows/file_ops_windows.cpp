#include "rdm/platform/file_ops.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <string>
#include <utility>

namespace rdm::platform {

namespace {

rdm::core::Error WinError(const std::string& prefix, DWORD code) {
    return rdm::core::Error{
        rdm::core::ErrorCode::IoError,
        prefix + " (Win32 error " + std::to_string(code) + ")"};
}

}  // namespace

PositionalFile::~PositionalFile() {
    Close();
}

PositionalFile::PositionalFile(PositionalFile&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)) {}

PositionalFile& PositionalFile::operator=(PositionalFile&& other) noexcept {
    if (this != &other) {
        Close();
        handle_ = std::exchange(other.handle_, nullptr);
    }
    return *this;
}

rdm::core::Result<void> PositionalFile::OpenReadWrite(const std::filesystem::path& path) {
    Close();
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to create parent directory: " + ec.message()};
        }
    }

    HANDLE opened = CreateFileW(
        path.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS,
        nullptr);
    if (opened == INVALID_HANDLE_VALUE) {
        return WinError("CreateFileW failed", GetLastError());
    }
    handle_ = opened;
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> PositionalFile::Preallocate(std::uint64_t size_bytes) {
    if (!IsOpen()) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    LARGE_INTEGER target{};
    target.QuadPart = static_cast<LONGLONG>(size_bytes);
    if (!SetFilePointerEx(static_cast<HANDLE>(handle_), target, nullptr, FILE_BEGIN)) {
        return WinError("SetFilePointerEx failed", GetLastError());
    }
    if (!SetEndOfFile(static_cast<HANDLE>(handle_))) {
        return WinError("SetEndOfFile failed", GetLastError());
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> PositionalFile::WriteAt(std::uint64_t offset,
                                                std::span<const std::byte> data) {
    if (!IsOpen()) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    std::size_t total_written = 0;
    while (total_written < data.size()) {
        const std::uint64_t cur_offset = offset + total_written;
        OVERLAPPED ov{};
        ov.Offset = static_cast<DWORD>(cur_offset & 0xFFFFFFFFULL);
        ov.OffsetHigh = static_cast<DWORD>((cur_offset >> 32) & 0xFFFFFFFFULL);

        const DWORD chunk = static_cast<DWORD>(
            std::min<std::size_t>(data.size() - total_written, 0x7FFFFFFFU));
        DWORD bytes_written = 0;
        if (!WriteFile(static_cast<HANDLE>(handle_),
                       data.data() + total_written,
                       chunk,
                       &bytes_written,
                       &ov)) {
            return WinError("WriteFile failed", GetLastError());
        }
        if (bytes_written == 0) {
            return rdm::core::Error{rdm::core::ErrorCode::IoError, "WriteFile wrote 0 bytes."};
        }
        total_written += bytes_written;
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<std::size_t> PositionalFile::ReadAt(std::uint64_t offset,
                                                      std::span<std::byte> buffer) {
    if (!IsOpen()) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(offset & 0xFFFFFFFFULL);
    ov.OffsetHigh = static_cast<DWORD>((offset >> 32) & 0xFFFFFFFFULL);

    const DWORD chunk = static_cast<DWORD>(
        std::min<std::size_t>(buffer.size(), 0x7FFFFFFFU));
    DWORD bytes_read = 0;
    if (!ReadFile(static_cast<HANDLE>(handle_), buffer.data(), chunk, &bytes_read, &ov)) {
        const DWORD err = GetLastError();
        if (err == ERROR_HANDLE_EOF) {
            return static_cast<std::size_t>(bytes_read);
        }
        return WinError("ReadFile failed", err);
    }
    return static_cast<std::size_t>(bytes_read);
}

rdm::core::Result<void> PositionalFile::Flush() {
    if (!IsOpen()) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    if (!FlushFileBuffers(static_cast<HANDLE>(handle_))) {
        return WinError("FlushFileBuffers failed", GetLastError());
    }
    return rdm::core::Result<void>::Ok();
}

void PositionalFile::Close() noexcept {
    if (handle_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
}

bool PositionalFile::IsOpen() const noexcept {
    return handle_ != nullptr;
}

rdm::core::Result<void> AtomicReplaceFile(const std::filesystem::path& source_path,
                                          const std::filesystem::path& dest_path) {
    std::error_code ec;
    if (dest_path.has_parent_path()) {
        std::filesystem::create_directories(dest_path.parent_path(), ec);
        if (ec) {
            return rdm::core::Error{
                rdm::core::ErrorCode::IoError,
                "Failed to prepare destination folder: " + ec.message()};
        }
    }
    if (!MoveFileExW(source_path.c_str(),
                     dest_path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return WinError("MoveFileExW failed", GetLastError());
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<std::uint64_t> GetAvailableDiskSpace(
    const std::filesystem::path& directory) {
    std::error_code ec;
    std::filesystem::path probe = directory;
    while (!probe.empty() && !std::filesystem::exists(probe, ec)) {
        probe = probe.parent_path();
    }
    if (probe.empty()) {
        probe = ".";
    }
    const auto info = std::filesystem::space(probe, ec);
    if (ec) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Unable to query available disk space: " + ec.message()};
    }
    return static_cast<std::uint64_t>(info.available);
}

rdm::core::Result<void> OpenFileDefault(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return rdm::core::Error{rdm::core::ErrorCode::NotFound, "File does not exist."};
    }
    const HINSTANCE res = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "ShellExecuteW open failed."};
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> RevealInFileManager(const std::filesystem::path& path) {
    const std::wstring arg = L"/select,\"" + path.wstring() + L"\"";
    const HINSTANCE res = ShellExecuteW(
        nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "ShellExecuteW explorer failed."};
    }
    return rdm::core::Result<void>::Ok();
}

}  // namespace rdm::platform
