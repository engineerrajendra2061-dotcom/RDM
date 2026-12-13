#pragma once

#include "rdm/core/json.hpp"
#include "rdm/core/result.hpp"

#include <cstddef>
#include <istream>
#include <optional>
#include <ostream>

namespace rdm::browser {

inline constexpr std::size_t kMaxNativeMessageBytes = 1024U * 1024U;  // 1 MiB Chrome/Firefox limit
inline constexpr const char* kNativeHostName = "org.rdm.native_host";
inline constexpr const char* kFirefoxExtensionId = "rdm@rdm-project.org";

[[nodiscard]] rdm::core::Result<std::optional<rdm::core::JsonValue>> ReadNativeMessage(
    std::istream& input);

[[nodiscard]] rdm::core::Result<void> WriteNativeMessage(
    std::ostream& output,
    const rdm::core::JsonValue& message);

}  // namespace rdm::browser
