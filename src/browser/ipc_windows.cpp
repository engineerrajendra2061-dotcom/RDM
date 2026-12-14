#include "rdm/browser/ipc_transport.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <chrono>
#include <string>
#include <thread>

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

bool ReadOverlappedExact(HANDLE pipe, void* buf, DWORD size, DWORD& out_read, HANDLE stop_event) {
    OVERLAPPED ov{};
    ov.hEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (ov.hEvent == nullptr) {
        return false;
    }
    BOOL ok = ::ReadFile(pipe, buf, size, &out_read, &ov);
    if (!ok) {
        const DWORD err = ::GetLastError();
        if (err == ERROR_IO_PENDING) {
            HANDLE handles[2] = {ov.hEvent, stop_event};
            const DWORD count = (stop_event != nullptr) ? 2U : 1U;
            const DWORD wait = ::WaitForMultipleObjects(count, handles, FALSE, 5000);
            if (wait == WAIT_OBJECT_0) {
                ok = ::GetOverlappedResult(pipe, &ov, &out_read, FALSE);
            } else {
                ::CancelIoEx(pipe, &ov);
                ok = FALSE;
            }
        }
    }
    ::CloseHandle(ov.hEvent);
    return ok != FALSE;
}

bool WriteOverlappedAll(HANDLE pipe, const char* data, std::size_t len, HANDLE stop_event) {
    std::size_t sent = 0;
    while (sent < len) {
        OVERLAPPED ov{};
        ov.hEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (ov.hEvent == nullptr) {
            return false;
        }
        const DWORD chunk = static_cast<DWORD>(len - sent);
        DWORD written = 0;
        BOOL ok = ::WriteFile(pipe, data + sent, chunk, &written, &ov);
        if (!ok) {
            const DWORD err = ::GetLastError();
            if (err == ERROR_IO_PENDING) {
                HANDLE handles[2] = {ov.hEvent, stop_event};
                const DWORD count = (stop_event != nullptr) ? 2U : 1U;
                const DWORD wait = ::WaitForMultipleObjects(count, handles, FALSE, 5000);
                if (wait == WAIT_OBJECT_0) {
                    ok = ::GetOverlappedResult(pipe, &ov, &written, FALSE);
                } else {
                    ::CancelIoEx(pipe, &ov);
                    ok = FALSE;
                }
            }
        }
        ::CloseHandle(ov.hEvent);
        if (!ok || written == 0) {
            return false;
        }
        sent += written;
    }
    return true;
}

std::string ReadLineOverlapped(HANDLE pipe, HANDLE stop_event) {
    std::string line;
    std::array<char, 1024> buf{};
    while (line.size() < 256U * 1024U) {
        DWORD bytes_read = 0;
        if (!ReadOverlappedExact(pipe, buf.data(), static_cast<DWORD>(buf.size()), bytes_read, stop_event) ||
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

std::string ReadLineSync(HANDLE pipe) {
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

void HandlePipeClient(HANDLE pipe, const IpcServer::RequestHandler& handler, HANDLE stop_event) {
    const std::string line = ReadLineOverlapped(pipe, stop_event);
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
    (void)WriteOverlappedAll(pipe, encoded.data(), encoded.size(), stop_event);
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
    HANDLE stop_h = static_cast<HANDLE>(stop_event_);

    while (!stop_requested_.load()) {
        HANDLE pipe = ::CreateNamedPipeW(
            wide_ep.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            PIPE_UNLIMITED_INSTANCES,
            kPipeBufferBytes,
            kPipeBufferBytes,
            0,
            nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            ::Sleep(50);
            continue;
        }

        OVERLAPPED ov{};
        ov.hEvent = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
        bool connected = false;
        if (ov.hEvent != nullptr) {
            if (::ConnectNamedPipe(pipe, &ov)) {
                connected = true;
            } else {
                const DWORD err = ::GetLastError();
                if (err == ERROR_PIPE_CONNECTED) {
                    connected = true;
                } else if (err == ERROR_IO_PENDING) {
                    HANDLE handles[2] = {ov.hEvent, stop_h};
                    const DWORD wait = ::WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                    if (wait == WAIT_OBJECT_0) {
                        DWORD dummy = 0;
                        connected = ::GetOverlappedResult(pipe, &ov, &dummy, FALSE) != FALSE;
                    } else {
                        ::CancelIoEx(pipe, &ov);
                    }
                }
            }
            ::CloseHandle(ov.hEvent);
        }

        if (connected && !stop_requested_.load()) {
            HandlePipeClient(pipe, handler_, stop_h);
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
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(timeout_ms > 0 ? timeout_ms : 100);

    HANDLE pipe = INVALID_HANDLE_VALUE;
    while (true) {
        pipe = ::CreateFileW(wide_ep.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                             nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            break;
        }
        const DWORD err = ::GetLastError();
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) {
            return Error{ErrorCode::NotFound, "Cannot connect to RDM Named Pipe."};
        }
        const auto rem_ms = static_cast<DWORD>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        if (err == ERROR_PIPE_BUSY) {
            (void)::WaitNamedPipeW(wide_ep.c_str(), rem_ms > 0 ? rem_ms : 1);
        } else if (err == ERROR_FILE_NOT_FOUND) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        } else {
            return Error{ErrorCode::IoError, "Failed to open RDM Named Pipe."};
        }
    }

    const std::string line = JsonValue(request.ToJson()).Dump(-1) + "\n";
    DWORD written = 0;
    if (!::WriteFile(pipe, line.data(), static_cast<DWORD>(line.size()), &written, nullptr)) {
        ::CloseHandle(pipe);
        return Error{ErrorCode::IoError, "Failed to write IPC request."};
    }

    const std::string resp_line = ReadLineSync(pipe);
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
