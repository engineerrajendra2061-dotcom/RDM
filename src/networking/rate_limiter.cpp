#include "rdm/networking/rate_limiter.hpp"

#include <algorithm>
#include <thread>

namespace rdm::networking {

TokenBucketLimiter::TokenBucketLimiter(std::uint64_t bytes_per_second) noexcept {
    SetRateBytesPerSecond(bytes_per_second);
}

void TokenBucketLimiter::SetRateBytesPerSecond(std::uint64_t bytes_per_second) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    rate_bps_ = bytes_per_second;
    capacity_ = static_cast<double>(std::max<std::uint64_t>(bytes_per_second, 16384ULL));
    tokens_ = capacity_;
    last_refill_ = std::chrono::steady_clock::now();
}

std::uint64_t TokenBucketLimiter::RateBytesPerSecond() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return rate_bps_;
}

void TokenBucketLimiter::Throttle(std::uint64_t bytes, const std::atomic<bool>* cancel_flag) {
    if (bytes == 0) {
        return;
    }

    std::uint64_t remaining = bytes;
    while (remaining > 0) {
        if (cancel_flag != nullptr && cancel_flag->load(std::memory_order_relaxed)) {
            return;
        }

        std::chrono::milliseconds sleep_duration{0};
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (rate_bps_ == 0) {
                return;
            }

            const auto now = std::chrono::steady_clock::now();
            const double elapsed_sec =
                std::chrono::duration<double>(now - last_refill_).count();
            if (elapsed_sec > 0.0) {
                tokens_ = std::min(capacity_,
                                   tokens_ + elapsed_sec * static_cast<double>(rate_bps_));
                last_refill_ = now;
            }

            if (tokens_ >= 1.0) {
                const double take = std::min(tokens_, static_cast<double>(remaining));
                tokens_ -= take;
                const auto taken = static_cast<std::uint64_t>(take);
                if (taken >= remaining) {
                    return;
                }
                remaining -= taken;
            }

            const double deficit = std::min(static_cast<double>(remaining), capacity_) - tokens_;
            const double wait_sec = std::max(0.005, deficit / static_cast<double>(rate_bps_));
            const auto ms = static_cast<std::int64_t>(wait_sec * 1000.0);
            sleep_duration = std::chrono::milliseconds(std::clamp<std::int64_t>(ms, 5, 100));
        }

        std::this_thread::sleep_for(sleep_duration);
    }
}

}  // namespace rdm::networking
