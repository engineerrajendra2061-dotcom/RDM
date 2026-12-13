#include "rdm/core/speed_meter.hpp"

#include <algorithm>
#include <cmath>

namespace rdm::core {

SpeedMeter::SpeedMeter(double smoothing_alpha) noexcept
    : alpha_(std::clamp(smoothing_alpha, 0.05, 0.95)) {}

void SpeedMeter::Reset() noexcept {
    ewma_bps_ = 0.0;
    has_sample_ = false;
    pending_bytes_ = 0;
    window_start_ = {};
}

void SpeedMeter::RecordBytes(std::uint64_t delta_bytes,
                             std::chrono::steady_clock::time_point now) noexcept {
    if (!has_sample_) {
        has_sample_ = true;
        window_start_ = now;
        pending_bytes_ = delta_bytes;
        return;
    }

    pending_bytes_ += delta_bytes;
    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(now - window_start_);
    if (elapsed.count() < 250) {
        return;
    }

    const double seconds = static_cast<double>(elapsed.count()) / 1000.0;
    const double instant_bps = static_cast<double>(pending_bytes_) / seconds;
    if (ewma_bps_ <= 0.0) {
        ewma_bps_ = instant_bps;
    } else {
        ewma_bps_ = alpha_ * instant_bps + (1.0 - alpha_) * ewma_bps_;
    }

    pending_bytes_ = 0;
    window_start_ = now;
}

double SpeedMeter::BytesPerSecond() const noexcept {
    return ewma_bps_;
}

std::int64_t SpeedMeter::EstimateRemainingSeconds(
    std::uint64_t remaining_bytes) const noexcept {
    if (remaining_bytes == 0) {
        return 0;
    }
    if (ewma_bps_ < 1.0) {
        return -1;
    }
    const double secs = static_cast<double>(remaining_bytes) / ewma_bps_;
    if (!std::isfinite(secs) || secs > 315360000.0) {
        return -1;
    }
    return static_cast<std::int64_t>(std::llround(secs));
}

}  // namespace rdm::core
