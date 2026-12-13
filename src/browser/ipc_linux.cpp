#include "rdm/browser/ipc_transport.hpp"

#include "rdm/platform/paths.hpp"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace rdm::browser {

using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonValue;
using rdm::core::Result;

namespace {

constexpr std::size_t kMaxIpcLineBytes = 256U * 1024U;

bool WriteAllFd(int fd, const char* data, std::size_t size) {
    std::size_t written = 0;
    while (written < size) {
        const ssize_t n = ::write(fd, data + written, size - written);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        written += static_cast<std::size_t>(n);
    }
    return true;
}

std::string ReadLineFd(int fd, int timeout_ms) {
    std::string line;
    std::array<char, 1024> buf{};
    while (line.size() < kMaxIpcLineBytes) {
        struct pollfd pfd{};
        pfd.fd = fd;
        pfd.events = POLLIN;
        const int pr = ::poll(&pfd, 1, timeout_ms);
        if (pr <= 0) {
            break;
        }
        const ssize_t n = ::read(fd, buf.data(), buf.size());
        if (n <= 0) {
            if (n < 0 && errno == EINTR) {
                continue;
            }
            break;
        }
        for (ssize_t i = 0; i < n; ++i) {
            const char ch = buf[static_cast<std::size_t>(i)];
            if (ch == '\n') {
                return line;
            }
            line.push_back(ch);
            if (line.size() >= kMaxIpcLineBytes) {
                return line;
            }
        }
    }
    return line;
}

void HandleClientConnection(int client_fd, const IpcServer::RequestHandler& handler) {
    const std::string line = ReadLineFd(client_fd, 3000);
    IpcResponse resp;
    if (line.empty()) {
        resp.ok = false;
        resp.error = "Empty or timed-out IPC request.";
    } else {
        auto parsed_json = JsonValue::Parse(line);
        if (!parsed_json) {
            resp.ok = false;
            resp.error = "Malformed JSON request: " + parsed_json.GetError().message;
        } else {
            auto req = IpcRequest::FromJson(parsed_json.Value());
            if (!req) {
                resp.ok = false;
                resp.error = req.GetError().message;
            } else {
                resp = handler(req.Value());
            }
        }
    }

    const std::string serialized = JsonValue(resp.ToJson()).Dump(-1) + "\n";
    (void)WriteAllFd(client_fd, serialized.data(), serialized.size());
}

}  // namespace

std::string DefaultIpcEndpoint() {
    std::filesystem::path base_dir;
    if (const char* xdg_runtime = std::getenv("XDG_RUNTIME_DIR");
        xdg_runtime != nullptr && xdg_runtime[0] != '\0') {
        base_dir = std::filesystem::path(xdg_runtime) / "rdm";
    } else {
        base_dir = rdm::platform::GetAppDirectories().cache_dir;
    }

    const auto sock_path = base_dir / "rdm-ipc.sock";
    if (sock_path.string().size() >= sizeof(sockaddr_un::sun_path)) {
        return "/tmp/rdm-ipc-" + std::to_string(static_cast<unsigned long>(::getuid())) + ".sock";
    }
    return sock_path.string();
}

IpcServer::~IpcServer() {
    Stop();
}

Result<void> IpcServer::Start(std::string endpoint, RequestHandler handler) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (running_.load()) {
        return Error{ErrorCode::AlreadyExists, "IPC server is already running."};
    }
    if (!handler) {
        return Error{ErrorCode::InvalidArgument, "IPC server requires a valid handler."};
    }

    endpoint_ = endpoint.empty() ? DefaultIpcEndpoint() : std::move(endpoint);
    if (endpoint_.size() >= sizeof(sockaddr_un::sun_path)) {
        return Error{ErrorCode::InvalidArgument, "Unix domain socket path is too long."};
    }

    std::error_code ec;
    const std::filesystem::path sock_fs_path(endpoint_);
    if (sock_fs_path.has_parent_path()) {
        std::filesystem::create_directories(sock_fs_path.parent_path(), ec);
        if (ec) {
            return Error{ErrorCode::IoError,
                         "Failed to create IPC socket directory: " + ec.message()};
        }
        ::chmod(sock_fs_path.parent_path().c_str(), 0700);
    }

    if (std::filesystem::exists(sock_fs_path, ec)) {
        IpcRequest ping;
        ping.command = "ping";
        auto existing = IpcClient::SendRequest(ping, endpoint_, 400);
        if (existing && existing.Value().ok) {
            return Error{ErrorCode::AlreadyExists,
                         "Another RDM instance is already listening on IPC socket."};
        }
        std::filesystem::remove(sock_fs_path, ec);
    }

    if (::pipe(wake_pipe_) != 0) {
        return Error{ErrorCode::IoError, "Failed to create IPC wake pipe."};
    }

    listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd_ < 0) {
        ::close(wake_pipe_[0]);
        ::close(wake_pipe_[1]);
        wake_pipe_[0] = -1;
        wake_pipe_[1] = -1;
        return Error{ErrorCode::IoError,
                     "Failed to create Unix socket: " + std::string(std::strerror(errno))};
    }

    const int flags = ::fcntl(listen_fd_, F_GETFL, 0);
    if (flags >= 0) {
        (void)::fcntl(listen_fd_, F_SETFL, flags | O_NONBLOCK);
    }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, endpoint_.data(), endpoint_.size());
    addr.sun_path[endpoint_.size()] = '\0';

    if (::bind(listen_fd_, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        const int err = errno;
        ::close(listen_fd_);
        listen_fd_ = -1;
        ::close(wake_pipe_[0]);
        ::close(wake_pipe_[1]);
        wake_pipe_[0] = -1;
        wake_pipe_[1] = -1;
        return Error{ErrorCode::IoError,
                     "Failed to bind Unix socket: " + std::string(std::strerror(err))};
    }

    ::chmod(endpoint_.c_str(), 0600);

    if (::listen(listen_fd_, 16) != 0) {
        const int err = errno;
        ::close(listen_fd_);
        listen_fd_ = -1;
        std::filesystem::remove(sock_fs_path, ec);
        ::close(wake_pipe_[0]);
        ::close(wake_pipe_[1]);
        wake_pipe_[0] = -1;
        wake_pipe_[1] = -1;
        return Error{ErrorCode::IoError,
                     "Failed to listen on Unix socket: " + std::string(std::strerror(err))};
    }

    handler_ = std::move(handler);
    stop_requested_.store(false);
    running_.store(true);
    accept_thread_ = std::thread(&IpcServer::AcceptLoop, this);
    return Result<void>::Ok();
}

void IpcServer::Stop() {
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (!running_.load() && !accept_thread_.joinable()) {
            return;
        }
        stop_requested_.store(true);
        if (wake_pipe_[1] >= 0) {
            const char byte = 'x';
            (void)::write(wake_pipe_[1], &byte, 1);
        }
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::lock_guard<std::mutex> lock(state_mutex_);
    running_.store(false);
    if (listen_fd_ >= 0) {
        ::close(listen_fd_);
        listen_fd_ = -1;
    }
    if (wake_pipe_[0] >= 0) {
        ::close(wake_pipe_[0]);
        wake_pipe_[0] = -1;
    }
    if (wake_pipe_[1] >= 0) {
        ::close(wake_pipe_[1]);
        wake_pipe_[1] = -1;
    }
    if (!endpoint_.empty()) {
        std::error_code ec;
        std::filesystem::remove(endpoint_, ec);
    }
}

void IpcServer::AcceptLoop() {
    while (!stop_requested_.load()) {
        std::array<struct pollfd, 2> pfds{};
        pfds[0].fd = listen_fd_;
        pfds[0].events = POLLIN;
        pfds[1].fd = wake_pipe_[0];
        pfds[1].events = POLLIN;

        const int pr = ::poll(pfds.data(), 2, -1);
        if (pr < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if ((pfds[1].revents & POLLIN) != 0 || stop_requested_.load()) {
            break;
        }
        if ((pfds[0].revents & POLLIN) != 0) {
            while (!stop_requested_.load()) {
                const int client_fd = ::accept(listen_fd_, nullptr, nullptr);
                if (client_fd < 0) {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) {
                        break;
                    }
                    if (errno == EINTR) {
                        continue;
                    }
                    break;
                }
                HandleClientConnection(client_fd, handler_);
                ::close(client_fd);
            }
        }
    }
}

Result<IpcResponse> IpcClient::SendRequest(const IpcRequest& request,
                                           std::string_view endpoint,
                                           int timeout_ms) {
    const std::string ep = endpoint.empty() ? DefaultIpcEndpoint() : std::string(endpoint);
    if (ep.size() >= sizeof(sockaddr_un::sun_path)) {
        return Error{ErrorCode::InvalidArgument, "IPC socket path too long."};
    }

    const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) {
        return Error{ErrorCode::IoError,
                     "Failed to create Unix socket: " + std::string(std::strerror(errno))};
    }

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::memcpy(addr.sun_path, ep.data(), ep.size());
    addr.sun_path[ep.size()] = '\0';

    if (::connect(fd, reinterpret_cast<const struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        const int err = errno;
        ::close(fd);
        return Error{ErrorCode::NotFound,
                     "Cannot connect to RDM instance (" + std::string(std::strerror(err)) + ")."};
    }

    const std::string line = JsonValue(request.ToJson()).Dump(-1) + "\n";
    if (!WriteAllFd(fd, line.data(), line.size())) {
        ::close(fd);
        return Error{ErrorCode::IoError, "Failed to write IPC request."};
    }

    const std::string resp_line = ReadLineFd(fd, timeout_ms);
    ::close(fd);

    if (resp_line.empty()) {
        return Error{ErrorCode::Timeout, "Timed out waiting for RDM IPC response."};
    }

    auto parsed = JsonValue::Parse(resp_line);
    if (!parsed) {
        return Error{parsed.GetError().code,
                     "Malformed IPC response JSON: " + parsed.GetError().message};
    }
    return IpcResponse::FromJson(parsed.Value());
}

Result<void> LaunchRdmApplication(const std::filesystem::path& executable_hint) {
    std::vector<std::string> candidates;
    if (!executable_hint.empty()) {
        candidates.push_back(executable_hint.string());
    }

    std::error_code ec;
    const auto self_exe = std::filesystem::read_symlink("/proc/self/exe", ec);
    if (!ec && self_exe.has_parent_path()) {
        const auto sibling = self_exe.parent_path() / "rdm";
        if (std::filesystem::exists(sibling, ec)) {
            candidates.push_back(sibling.string());
        }
    }
    candidates.emplace_back("/usr/bin/rdm");
    candidates.emplace_back("/usr/local/bin/rdm");
    candidates.emplace_back("rdm");

    std::string chosen;
    for (const auto& candidate : candidates) {
        if (candidate == "rdm") {
            chosen = candidate;
            break;
        }
        if (::access(candidate.c_str(), X_OK) == 0) {
            chosen = candidate;
            break;
        }
    }

    if (chosen.empty()) {
        return Error{ErrorCode::NotFound, "Could not locate rdm executable."};
    }

    const pid_t pid = ::fork();
    if (pid < 0) {
        return Error{ErrorCode::IoError, "Failed to fork RDM process."};
    }
    if (pid == 0) {
        const pid_t grand = ::fork();
        if (grand > 0) {
            ::_exit(0);
        }
        if (grand < 0) {
            ::_exit(1);
        }
        (void)::setsid();
        const int dev_null = ::open("/dev/null", O_RDWR);
        if (dev_null >= 0) {
            (void)::dup2(dev_null, STDIN_FILENO);
            (void)::dup2(dev_null, STDOUT_FILENO);
            (void)::dup2(dev_null, STDERR_FILENO);
            if (dev_null > STDERR_FILENO) {
                ::close(dev_null);
            }
        }
        std::string arg0 = chosen;
        std::string arg1 = "--minimized";
        std::array<char*, 3> argv_exec{arg0.data(), arg1.data(), nullptr};
        ::execvp(chosen.c_str(), argv_exec.data());
        ::_exit(127);
    }

    int status = 0;
    (void)::waitpid(pid, &status, 0);
    return Result<void>::Ok();
}

}  // namespace rdm::browser
