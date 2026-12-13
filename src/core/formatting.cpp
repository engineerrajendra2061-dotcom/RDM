#include "rdm/core/formatting.hpp"

#include <array>
#include <iomanip>
#include <sstream>

namespace rdm::core {

std::string FormatBytes(std::uint64_t bytes) {
    constexpr std::array<const char*, 5> kUnits = {"B", "KiB", "MiB", "GiB", "TiB"};
    if (bytes < 1024ULL) {
        return std::to_string(bytes) + " B";
    }

    double value = static_cast<double>(bytes);
    std::size_t unit_index = 0;
    while (value >= 1024.0 && unit_index + 1 < kUnits.size()) {
        value /= 1024.0;
        ++unit_index;
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(value >= 100.0 ? 1 : 2) << value << " "
        << kUnits[unit_index];
    return oss.str();
}

std::string FormatSpeed(double bytes_per_second) {
    if (bytes_per_second <= 0.0) {
        return "0 B/s";
    }
    return FormatBytes(static_cast<std::uint64_t>(bytes_per_second)) + "/s";
}

std::string FormatDuration(std::int64_t seconds) {
    if (seconds < 0) {
        return "--";
    }

    const std::int64_t hours = seconds / 3600;
    const std::int64_t minutes = (seconds % 3600) / 60;
    const std::int64_t secs = seconds % 60;

    std::ostringstream oss;
    if (hours > 0) {
        oss << hours << ":" << std::setw(2) << std::setfill('0') << minutes << ":"
            << std::setw(2) << std::setfill('0') << secs;
    } else {
        oss << minutes << ":" << std::setw(2) << std::setfill('0') << secs;
    }
    return oss.str();
}

}  // namespace rdm::core
