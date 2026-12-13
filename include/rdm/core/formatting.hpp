#pragma once

#include <cstdint>
#include <string>

namespace rdm::core {

[[nodiscard]] std::string FormatBytes(std::uint64_t bytes);
[[nodiscard]] std::string FormatSpeed(double bytes_per_second);
[[nodiscard]] std::string FormatDuration(std::int64_t seconds);

}  // namespace rdm::core
