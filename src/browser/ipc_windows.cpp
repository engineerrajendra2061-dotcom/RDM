#include "rdm/browser/ipc_transport.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <string>

namespace rdm::browser {

using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonValue;
using rdm::core::Result;

namespace {

constexpr DWORD kPipeBufferBytes = 65536;

std::string SanitizePipeSuffix(std::string s) {
    for (char& ch : s) {
        const auto uch = static_cast<unsigned char>(ch);
        if (!((uch >= 'a' && uch <= 'z') || (uch >= 'A' && uch <= 'Z') ||
              (uch >= '0' && uch <= '9') || ch == '_' || ch == '-')) {
            ch = '_';
        }
    }
    return s.empty() ? "user" : s;
}

std::wstring Utf8ToWide(std::string_view input) {
    if (input.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(CP_UTF8, 0, input.data(),
                                             static_cast<int>(input.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()),
                          out.data(), needed);
    return out;
}

std::string ReadLineHandle(HANDLE pipe) {
    std::string line;
    std::array<char, 1024> buf{};
    DWORD bytes_read = 0;
    while (line.size() < 256U * 1024U) {
        if (!::ReadFile(pipe, buf.data(), static_cast<DWORD>(buf.size()), &bytes_read, nullptr) ||
            bytes_read == 0) {
            break;
        }
        for (DWORD i = 0; i < bytes_read; ++i) {
            const char ch = buf[static_cast<std::size_t>(i)];
            if (ch == '\n') {
                return line;
            }
            line.push_back(ch);
        }
    }
    return line;
}

void HandlePipeClient(HANDLE pipe, const IpcServer::RequestHandler& handler) {
    const std::string line = ReadLineHandle(pipe);
    IpcResponse resp;
    if (line.empty()) {
        resp.ok = false;
        resp.error = "Empty IPC request.";
    } else {
        auto parsed = JsonValue::Parse(line);
        if (!parsed) {
            resp.ok = false;
            resp.error = "Malformed JSON request: " + parsed.GetError().message;
        } else {
            auto req = IpcRequest::FromJson(parsed.Value());
            if (!req) {
                resp.ok = false;
                resp.error = req.GetError().message;
            } else {
                resp = handler(req.Value());
            }
        }
    }
    const std::string encoded = JsonValue(resp.ToJson()).Dump(-1) + "\n";
    DWORD written = 0;
    ::WriteFile(pipe, encoded.data(), static_cast<DWORD>(encoded.size()), &written, nullptr);
    ::FlushFileBuffers(pipe);
}

}  // namespace

std::string DefaultIpcEndpoint() {
    char user_buf[256]{};
    DWORD size = sizeof(user_buf);
    std::string username = "default";
    if (::GetUserNameA(user_buf, &size)) {
        username = SanitizePipeSuffix(user_buf);
    }
    return "\\\\.\\pipe\\RDM_IPC_" + username;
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
    handler_ = std::move(handler);
    stop_event_ = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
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
        if (stop_event_ != nullptr) {
            ::SetEvent(static_cast<HANDLE>(stop_event_));
        }
        const std::wstring wide_ep = Utf8ToWide(endpoint_);
        HANDLE wake = ::CreateFileW(wide_ep.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (wake != INVALID_HANDLE_VALUE) {
            ::CloseHandle(wake);
        }
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::lock_guard<std::mutex> lock(state_mutex_);
    running_.store(false);
    if (stop_event_ != nullptr) {
        ::CloseHandle(static_cast<HANDLE>(stop_event_));
        stop_event_ = nullptr;
    }
}

void IpcServer::AcceptLoop() {
    const std::wstring wide_ep = Utf8ToWide(endpoint_);
    while (!stop_requested_.load()) {
        HANDLE pipe = ::CreateNamedPipeW(
            wide_ep.c_str(),
            PIPE_ACCESS_DUPLEX,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            PIPE_UNLIMITED_INSTANCES,
            kPipeBufferBytes,
            kPipeBufferBytes,
            0,
            nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            ::Sleep(100);
            continue;
        }

        const BOOL connected = ::ConnectNamedPipe(pipe, nullptr) ? TRUE
                                                                  : (::GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected && !stop_requested_.load()) {
            HandlePipeClient(pipe, handler_);
        }
        ::DisconnectNamedPipe(pipe);
        ::CloseHandle(pipe);
    }
}

Result<IpcResponse> IpcClient::SendRequest(const IpcRequest& request,
                                           std::string_view endpoint,
                                           int timeout_ms) {
    const std::string ep = endpoint.empty() ? DefaultIpcEndpoint() : std::string(endpoint);
    const std::wstring wide_ep = Utf8ToWide(ep);

    if (!::WaitNamedPipeW(wide_ep.c_str(), static_cast<DWORD>(timeout_ms))) {
        return Error{ErrorCode::NotFound, "Cannot connect to RDM Named Pipe."};
    }

    HANDLE pipe = ::CreateFileW(wide_ep.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                                nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return Error{ErrorCode::IoError, "Failed to open RDM Named Pipe."};
    }

    const std::string line = JsonValue(request.ToJson()).Dump(-1) + "\n";
    DWORD written = 0;
    if (!::WriteFile(pipe, line.data(), static_cast<DWORD>(line.size()), &written, nullptr)) {
        ::CloseHandle(pipe);
        return Error{ErrorCode::IoError, "Failed to write IPC request."};
    }

    const std::string resp_line = ReadLineHandle(pipe);
    ::CloseHandle(pipe);
    if (resp_line.empty()) {
        return Error{ErrorCode::Timeout, "Timed out waiting for RDM IPC response."};
    }

    auto parsed = JsonValue::Parse(resp_line);
    if (!parsed) {
        return Error{parsed.GetError().code, parsed.GetError().message};
    }
    return IpcResponse::FromJson(parsed.Value());
}

Result<void> LaunchRdmApplication(const std::filesystem::path& executable_hint) {
    std::filesystem::path target = executable_hint;
    if (target.empty()) {
        std::array<wchar_t, MAX_PATH> self_buf{};
        const DWORD len = ::GetModuleFileNameW(nullptr, self_buf.data(), MAX_PATH);
        if (len > 0) {
            const auto candidate = std::filesystem::path(self_buf.data()).parent_path() / "rdm.exe";
            std::error_code ec;
            if (std::filesystem::exists(candidate, ec)) {
                target = candidate;
            }
        }
    }
    if (target.empty()) {
        target = "rdm.exe";
    }

    std::wstring cmd = L"\"" + target.wstring() + L"\" --minimized";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!::CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE,
                          DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi)) {
        return Error{ErrorCode::IoError, "Failed to launch rdm.exe."};
    }
    ::CloseHandle(pi.hThread);
    ::CloseHandle(pi.hProcess);
    return Result<void>::Ok();
}

}  // namespace rdm::browser
