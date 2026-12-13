#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace rdm::networking {

class TokenBucketLimiter {
public:
    explicit TokenBucketLimiter(std::uint64_t bytes_per_second = 0) noexcept;

    void SetRateBytesPerSecond(std::uint64_t bytes_per_second) noexcept;
    [[nodiscard]] std::uint64_t RateBytesPerSecond() const noexcept;

    // Sleeps if necessary until `bytes` tokens are available or `cancel_flag` becomes true.
    void Throttle(std::uint64_t bytes, const std::atomic<bool>* cancel_flag = nullptr);

private:
    mutable std::mutex mutex_;
    std::uint64_t rate_bps_{0};
    double tokens_{0.0};
    double capacity_{0.0};
    std::chrono::steady_clock::time_point last_refill_{};
};

}  // namespace rdm::networking
