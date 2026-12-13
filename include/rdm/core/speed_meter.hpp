#pragma once

#include <chrono>
#include <cstdint>

namespace rdm::core {

class SpeedMeter {
public:
    explicit SpeedMeter(double smoothing_alpha = 0.25) noexcept;

    void Reset() noexcept;
    void RecordBytes(std::uint64_t delta_bytes,
                     std::chrono::steady_clock::time_point now =
                         std::chrono::steady_clock::now()) noexcept;

    [[nodiscard]] double BytesPerSecond() const noexcept;
    [[nodiscard]] std::int64_t EstimateRemainingSeconds(
        std::uint64_t remaining_bytes) const noexcept;

private:
    double alpha_{0.25};
    double ewma_bps_{0.0};
    bool has_sample_{false};
    std::uint64_t pending_bytes_{0};
    std::chrono::steady_clock::time_point window_start_{};
};

}  // namespace rdm::core
