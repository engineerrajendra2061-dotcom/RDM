#include "rdm/browser/ipc_transport.hpp"
#include "rdm/browser/native_messaging.hpp"
#include "rdm/core/json.hpp"
#include "rdm/core/logger.hpp"
#include "rdm/core/version.hpp"
#include "rdm/platform/paths.hpp"
#include "rdm/security/url_validator.hpp"

#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#endif

namespace {

using rdm::browser::IpcClient;
using rdm::browser::IpcRequest;
using rdm::browser::IpcResponse;
using rdm::browser::ReadNativeMessage;
using rdm::browser::WriteNativeMessage;
using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonObject;
using rdm::core::JsonValue;

JsonValue MakeReply(bool ok, const std::string& error = {}, JsonObject data = {}) {
    JsonObject obj;
    obj["ok"] = JsonValue(ok);
    obj["host_version"] = JsonValue(std::string(rdm::core::kAppVersion));
    if (!error.empty()) {
        obj["error"] = JsonValue(error);
    }
    if (!data.empty()) {
        obj["data"] = JsonValue(std::move(data));
    }
    return JsonValue(std::move(obj));
}

rdm::core::Result<IpcResponse> SendWithAutoLaunch(const IpcRequest& req, bool allow_launch) {
    auto res = IpcClient::SendRequest(req);
    if (res || !allow_launch) {
        return res;
    }

    auto launch_res = rdm::browser::LaunchRdmApplication();
    if (!launch_res) {
        return launch_res.GetError();
    }

    for (int attempt = 0; attempt < 25; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        auto retry = IpcClient::SendRequest(req, {}, 1000);
        if (retry) {
            return retry;
        }
    }

    return Error{ErrorCode::Timeout,
                 "Launched RDM, but IPC endpoint did not become ready in time."};
}

JsonValue HandleMessage(const JsonValue& msg) {
    if (!msg.IsObject()) {
        return MakeReply(false, "Request must be a JSON object.");
    }

    const auto* type_val = msg.Find("type");
    if (type_val == nullptr) {
        type_val = msg.Find("command");
    }
    const std::string command = (type_val != nullptr && type_val->IsString())
                                    ? type_val->AsString()
                                    : std::string("ping");

    if (command == "ping") {
        IpcRequest req;
        req.command = "ping";
        auto ipc = IpcClient::SendRequest(req, {}, 600);
        JsonObject data;
        data["rdm_running"] = JsonValue(ipc && ipc.Value().ok);
        if (ipc && ipc.Value().ok) {
            for (const auto& [k, v] : ipc.Value().data) {
                data[k] = v;
            }
        }
        return MakeReply(true, {}, std::move(data));
    }

    if (command == "get_status" || command == "status") {
        IpcRequest req;
        req.command = "status";
        auto ipc = IpcClient::SendRequest(req, {}, 1000);
        if (!ipc) {
            return MakeReply(false, ipc.GetError().message);
        }
        return MakeReply(ipc.Value().ok, ipc.Value().error, ipc.Value().data);
    }

    if (command == "add_download") {
        const auto* url_val = msg.Find("url");
        if (url_val == nullptr || !url_val->IsString() || url_val->AsString().empty()) {
            return MakeReply(false, "Missing download url.");
        }
        auto valid_url = rdm::security::ValidateAndParseUrl(url_val->AsString());
        if (!valid_url) {
            return MakeReply(false, "Rejected unsafe URL: " + valid_url.GetError().message);
        }

        IpcRequest req;
        req.command = "add_download";
        req.payload["url"] = JsonValue(valid_url.Value().normalized_url);
        if (const auto* fn = msg.Find("filename"); fn != nullptr && fn->IsString()) {
            req.payload["filename"] = *fn;
        }
        if (const auto* dest = msg.Find("destination_dir"); dest != nullptr && dest->IsString()) {
            req.payload["destination_dir"] = *dest;
        }
        if (const auto* ref = msg.Find("referrer"); ref != nullptr && ref->IsString()) {
            req.payload["referrer"] = *ref;
        }
        if (const auto* start = msg.Find("start_immediately"); start != nullptr && start->IsBool()) {
            req.payload["start_immediately"] = *start;
        }

        bool auto_launch = true;
        if (const auto* launch = msg.Find("auto_launch"); launch != nullptr && launch->IsBool()) {
            auto_launch = launch->AsBool(true);
        }

        auto ipc = SendWithAutoLaunch(req, auto_launch);
        if (!ipc) {
            return MakeReply(false, ipc.GetError().message);
        }
        return MakeReply(ipc.Value().ok, ipc.Value().error, ipc.Value().data);
    }

    return MakeReply(false, "Unsupported command: " + command);
}

}  // namespace

int main() {
#if defined(_WIN32)
    ::_setmode(::_fileno(stdin), _O_BINARY);
    ::_setmode(::_fileno(stdout), _O_BINARY);
#endif

    const auto dirs = rdm::platform::GetAppDirectories();
    rdm::core::Logger::Instance().SetLevel(rdm::core::LogLevel::Warn);
    rdm::core::Logger::Instance().SetLogFile(dirs.data_dir / "logs" / "native-host.log");

    while (true) {
        auto read_res = ReadNativeMessage(std::cin);
        if (!read_res) {
            const auto reply = MakeReply(false, read_res.GetError().message);
            (void)WriteNativeMessage(std::cout, reply);
            break;
        }
        if (!read_res.Value().has_value()) {
            break;
        }

        const JsonValue reply = HandleMessage(*read_res.Value());
        if (!WriteNativeMessage(std::cout, reply)) {
            break;
        }
    }

    return 0;
}
