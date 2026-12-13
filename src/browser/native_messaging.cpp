#include "rdm/browser/native_messaging.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>

namespace rdm::browser {

using rdm::core::Error;
using rdm::core::ErrorCode;
using rdm::core::JsonValue;
using rdm::core::Result;

Result<std::optional<JsonValue>> ReadNativeMessage(std::istream& input) {
    std::array<char, 4> length_bytes{};
    input.read(length_bytes.data(), static_cast<std::streamsize>(length_bytes.size()));
    const std::streamsize bytes_read = input.gcount();
    if (bytes_read == 0 && input.eof()) {
        return std::optional<JsonValue>{std::nullopt};
    }
    if (bytes_read != 4) {
        return Error{ErrorCode::IoError, "Truncated Native Messaging length prefix."};
    }

    std::uint32_t message_length = 0;
    std::memcpy(&message_length, length_bytes.data(), sizeof(message_length));

    if (message_length == 0 || message_length > kMaxNativeMessageBytes) {
        return Error{ErrorCode::InvalidArgument,
                     "Invalid Native Messaging frame length: " + std::to_string(message_length)};
    }

    std::string payload(message_length, '\0');
    input.read(payload.data(), static_cast<std::streamsize>(message_length));
    if (input.gcount() != static_cast<std::streamsize>(message_length)) {
        return Error{ErrorCode::IoError, "Truncated Native Messaging payload."};
    }

    auto parsed = JsonValue::Parse(payload);
    if (!parsed) {
        return Error{parsed.GetError().code,
                     "Malformed Native Messaging JSON: " + parsed.GetError().message};
    }

    return std::optional<JsonValue>{std::move(parsed.Value())};
}

Result<void> WriteNativeMessage(std::ostream& output, const JsonValue& message) {
    const std::string encoded = message.Dump(-1);
    if (encoded.empty() || encoded.size() > kMaxNativeMessageBytes) {
        return Error{ErrorCode::InvalidArgument, "Native Messaging response exceeds 1 MiB limit."};
    }

    const auto length = static_cast<std::uint32_t>(encoded.size());
    std::array<char, 4> length_bytes{};
    std::memcpy(length_bytes.data(), &length, sizeof(length));

    output.write(length_bytes.data(), static_cast<std::streamsize>(length_bytes.size()));
    output.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
    output.flush();

    if (!output.good()) {
        return Error{ErrorCode::IoError, "Failed to write Native Messaging frame."};
    }
    return Result<void>::Ok();
}

}  // namespace rdm::browser
