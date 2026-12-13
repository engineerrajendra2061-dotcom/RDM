#pragma once

#include "rdm/core/json.hpp"
#include "rdm/core/result.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace rdm::browser {

struct IpcRequest {
    std::string command;  // "ping", "add_download", "status"
    rdm::core::JsonObject payload;

    [[nodiscard]] rdm::core::JsonObject ToJson() const;
    [[nodiscard]] static rdm::core::Result<IpcRequest> FromJson(const rdm::core::JsonValue& value);
};

struct IpcResponse {
    bool ok{false};
    std::string error;
    rdm::core::JsonObject data;

    [[nodiscard]] rdm::core::JsonObject ToJson() const;
    [[nodiscard]] static rdm::core::Result<IpcResponse> FromJson(const rdm::core::JsonValue& value);
};

[[nodiscard]] std::string DefaultIpcEndpoint();

class IpcServer {
public:
    using RequestHandler = std::function<IpcResponse(const IpcRequest&)>;

    IpcServer() = default;
    ~IpcServer();

    IpcServer(const IpcServer&) = delete;
    IpcServer& operator=(const IpcServer&) = delete;

    [[nodiscard]] rdm::core::Result<void> Start(std::string endpoint,
                                                RequestHandler handler);
    void Stop();

    [[nodiscard]] bool IsRunning() const noexcept { return running_.load(); }
    [[nodiscard]] const std::string& Endpoint() const noexcept { return endpoint_; }

private:
    void AcceptLoop();

    std::string endpoint_;
    RequestHandler handler_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_requested_{false};
    std::mutex state_mutex_;
    std::thread accept_thread_;
#if defined(_WIN32)
    void* stop_event_{nullptr};
#else
    int listen_fd_{-1};
    int wake_pipe_[2]{-1, -1};
#endif
};

class IpcClient {
public:
    [[nodiscard]] static rdm::core::Result<IpcResponse> SendRequest(
        const IpcRequest& request,
        std::string_view endpoint = {},
        int timeout_ms = 3000);
};

[[nodiscard]] rdm::core::Result<void> LaunchRdmApplication(
    const std::filesystem::path& executable_hint = {});

}  // namespace rdm::browser
