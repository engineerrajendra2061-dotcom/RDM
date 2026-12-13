#include "rdm/browser/ipc_transport.hpp"

namespace rdm::browser {

using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonObject;
using rdm::core::JsonValue;
using rdm::core::Result;

JsonObject IpcRequest::ToJson() const {
    JsonObject obj;
    obj["command"] = JsonValue(command);
    obj["payload"] = JsonValue(payload);
    return obj;
}

Result<IpcRequest> IpcRequest::FromJson(const JsonValue& value) {
    if (!value.IsObject()) {
        return Error{ErrorCode::InvalidArgument, "IPC request must be a JSON object."};
    }
    const auto* cmd = value.Find("command");
    if (cmd == nullptr || !cmd->IsString() || cmd->AsString().empty()) {
        return Error{ErrorCode::InvalidArgument, "IPC request missing command."};
    }

    IpcRequest req;
    req.command = cmd->AsString();
    if (const auto* payload_val = value.Find("payload");
        payload_val != nullptr && payload_val->IsObject()) {
        req.payload = payload_val->AsObject();
    }
    return req;
}

JsonObject IpcResponse::ToJson() const {
    JsonObject obj;
    obj["ok"] = JsonValue(ok);
    if (!error.empty()) {
        obj["error"] = JsonValue(error);
    }
    obj["data"] = JsonValue(data);
    return obj;
}

Result<IpcResponse> IpcResponse::FromJson(const JsonValue& value) {
    if (!value.IsObject()) {
        return Error{ErrorCode::InvalidArgument, "IPC response must be a JSON object."};
    }
    IpcResponse resp;
    if (const auto* ok_val = value.Find("ok"); ok_val != nullptr && ok_val->IsBool()) {
        resp.ok = ok_val->AsBool(false);
    }
    if (const auto* err_val = value.Find("error"); err_val != nullptr && err_val->IsString()) {
        resp.error = err_val->AsString();
    }
    if (const auto* data_val = value.Find("data"); data_val != nullptr && data_val->IsObject()) {
        resp.data = data_val->AsObject();
    }
    return resp;
}

}  // namespace rdm::browser
