#include "rdm/platform/file_ops.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

namespace rdm::platform {

namespace {

rdm::core::Error ErrnoError(const std::string& prefix, int err) {
    return rdm::core::Error{
        rdm::core::ErrorCode::IoError,
        prefix + ": " + std::strerror(err)};
}

rdm::core::Result<void> SpawnDetached(const char* prog, const char* arg1) {
    const pid_t pid = ::fork();
    if (pid < 0) {
        return ErrnoError("Failed to fork helper process", errno);
    }
    if (pid == 0) {
        const pid_t grand = ::fork();
        if (grand == 0) {
            ::setsid();
            const int devnull = ::open("/dev/null", O_RDWR);
            if (devnull >= 0) {
                ::dup2(devnull, STDIN_FILENO);
                ::dup2(devnull, STDOUT_FILENO);
                ::dup2(devnull, STDERR_FILENO);
                if (devnull > STDERR_FILENO) {
                    ::close(devnull);
                }
            }
            const char* const argv[] = {prog, arg1, nullptr};
            ::execvp(prog, const_cast<char* const*>(argv));
            ::_exit(127);
        }
        ::_exit(0);
    }
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return rdm::core::Result<void>::Ok();
}

}  // namespace

PositionalFile::~PositionalFile() {
    Close();
}

PositionalFile::PositionalFile(PositionalFile&& other) noexcept
    : fd_(std::exchange(other.fd_, -1)) {}

PositionalFile& PositionalFile::operator=(PositionalFile&& other) noexcept {
    if (this != &other) {
        Close();
        fd_ = std::exchange(other.fd_, -1);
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

    const int opened = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (opened < 0) {
        return ErrnoError("Failed to open file " + path.string(), errno);
    }
    fd_ = opened;
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<void> PositionalFile::Preallocate(std::uint64_t size_bytes) {
    if (fd_ < 0) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    if (size_bytes == 0) {
        if (::ftruncate(fd_, 0) != 0) {
            return ErrnoError("ftruncate failed", errno);
        }
        return rdm::core::Result<void>::Ok();
    }

    int rc = 0;
    do {
        rc = ::posix_fallocate(fd_, 0, static_cast<off_t>(size_bytes));
    } while (rc == EINTR);

    if (rc == 0) {
        return rdm::core::Result<void>::Ok();
    }
    if (rc == EOPNOTSUPP || rc == EINVAL) {
        if (::ftruncate(fd_, static_cast<off_t>(size_bytes)) == 0) {
            return rdm::core::Result<void>::Ok();
        }
        return ErrnoError("ftruncate fallback failed", errno);
    }
    return ErrnoError("posix_fallocate failed", rc);
}

rdm::core::Result<void> PositionalFile::WriteAt(std::uint64_t offset,
                                                std::span<const std::byte> data) {
    if (fd_ < 0) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    std::size_t written_total = 0;
    while (written_total < data.size()) {
        const ssize_t n = ::pwrite(
            fd_,
            data.data() + written_total,
            data.size() - written_total,
            static_cast<off_t>(offset + written_total));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return ErrnoError("pwrite failed", errno);
        }
        written_total += static_cast<std::size_t>(n);
    }
    return rdm::core::Result<void>::Ok();
}

rdm::core::Result<std::size_t> PositionalFile::ReadAt(std::uint64_t offset,
                                                      std::span<std::byte> buffer) {
    if (fd_ < 0) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    ssize_t n = 0;
    do {
        n = ::pread(fd_, buffer.data(), buffer.size(), static_cast<off_t>(offset));
    } while (n < 0 && errno == EINTR);

    if (n < 0) {
        return ErrnoError("pread failed", errno);
    }
    return static_cast<std::size_t>(n);
}

rdm::core::Result<void> PositionalFile::Flush() {
    if (fd_ < 0) {
        return rdm::core::Error{rdm::core::ErrorCode::IoError, "File is not open."};
    }
    int rc = 0;
    do {
        rc = ::fsync(fd_);
    } while (rc < 0 && errno == EINTR);

    if (rc < 0 && errno != EINVAL) {
        return ErrnoError("fsync failed", errno);
    }
    return rdm::core::Result<void>::Ok();
}

void PositionalFile::Close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool PositionalFile::IsOpen() const noexcept {
    return fd_ >= 0;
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
    std::filesystem::rename(source_path, dest_path, ec);
    if (ec) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Failed to finalize destination file: " + ec.message()};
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
        return rdm::core::Error{
            rdm::core::ErrorCode::NotFound,
            "File does not exist: " + path.string()};
    }
    return SpawnDetached("xdg-open", path.c_str());
}

rdm::core::Result<void> RevealInFileManager(const std::filesystem::path& path) {
    std::error_code ec;
    const std::filesystem::path folder =
        std::filesystem::is_directory(path, ec) ? path : path.parent_path();
    if (!std::filesystem::exists(folder, ec)) {
        return rdm::core::Error{
            rdm::core::ErrorCode::NotFound,
            "Directory does not exist: " + folder.string()};
    }
    return SpawnDetached("xdg-open", folder.c_str());
}

}  // namespace rdm::platform
