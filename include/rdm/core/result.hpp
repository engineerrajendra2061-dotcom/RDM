#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace rdm::core {

enum class ErrorCode : std::uint8_t {
    Ok = 0,
    InvalidArgument,
    InvalidUrl,
    UnsafePath,
    NotFound,
    AlreadyExists,
    PermissionDenied,
    IoError,
    NetworkError,
    TlsError,
    HttpError,
    Timeout,
    Cancelled,
    ChecksumMismatch,
    UnsupportedProtocol,
    DrmProtected,
    DatabaseError,
    IpcError,
    InternalError
};

struct Error {
    ErrorCode code{ErrorCode::InternalError};
    std::string message;

    [[nodiscard]] bool IsOk() const noexcept {
        return code == ErrorCode::Ok;
    }
};

template <typename T>
class Result {
public:
    Result(T value) : storage_(std::move(value)) {}
    Result(Error error) : storage_(std::move(error)) {}

    [[nodiscard]] bool HasValue() const noexcept {
        return std::holds_alternative<T>(storage_);
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return HasValue();
    }

    [[nodiscard]] const T& Value() const& {
        return std::get<T>(storage_);
    }

    [[nodiscard]] T& Value() & {
        return std::get<T>(storage_);
    }

    [[nodiscard]] T&& Value() && {
        return std::get<T>(std::move(storage_));
    }

    [[nodiscard]] const Error& GetError() const& {
        return std::get<Error>(storage_);
    }

private:
    std::variant<T, Error> storage_;
};

template <>
class Result<void> {
public:
    Result() = default;
    Result(Error error) : error_(std::move(error)) {}

    [[nodiscard]] static Result Ok() noexcept {
        return Result{};
    }

    [[nodiscard]] bool HasValue() const noexcept {
        return !error_.has_value();
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return HasValue();
    }

    [[nodiscard]] const Error& GetError() const& {
        if (!error_.has_value()) {
            static const Error kOkError{ErrorCode::Ok, ""};
            return kOkError;
        }
        return error_.value();
    }

private:
    std::optional<Error> error_;
};

}  // namespace rdm::core
