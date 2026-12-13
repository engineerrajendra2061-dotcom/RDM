#pragma once

#include "rdm/core/result.hpp"
#include "rdm/core/settings.hpp"
#include "rdm/downloads/download_types.hpp"
#include "rdm/engine/segment_planner.hpp"
#include "rdm/networking/network_config.hpp"
#include "rdm/networking/rate_limiter.hpp"

#include <atomic>
#include <cstdint>
#include <functional>

namespace rdm::engine {

class TransferControl {
public:
    void RequestPause() noexcept { paused_.store(true, std::memory_order_release); }
    void RequestCancel() noexcept { cancelled_.store(true, std::memory_order_release); }
    void Reset() noexcept {
        paused_.store(false, std::memory_order_release);
        cancelled_.store(false, std::memory_order_release);
    }

    [[nodiscard]] bool IsPaused() const noexcept {
        return paused_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool IsCancelled() const noexcept {
        return cancelled_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool ShouldStop() const noexcept {
        return IsPaused() || IsCancelled();
    }

    rdm::networking::TokenBucketLimiter& PerDownloadLimiter() noexcept {
        return per_download_limiter_;
    }

private:
    std::atomic<bool> paused_{false};
    std::atomic<bool> cancelled_{false};
    rdm::networking::TokenBucketLimiter per_download_limiter_{0};
};

struct EngineTransferOptions {
    rdm::core::AppSettings settings;
    rdm::networking::NetworkConfig network;
    rdm::networking::TokenBucketLimiter* global_rate_limiter{nullptr};
    std::uint64_t min_segment_size{SegmentPlanner::kDefaultMinSegmentSize};
    std::uint64_t min_split_remaining{SegmentPlanner::kDefaultMinSplitRemaining};
    bool allow_dynamic_splitting{true};
};

struct EngineCallbacks {
    std::function<void(const rdm::downloads::DownloadItem& item,
                       double speed_bps,
                       std::int64_t eta_seconds)> on_progress;
    std::function<void(const rdm::downloads::DownloadItem& item)> on_checkpoint;
    std::function<void(const rdm::downloads::DownloadItem& item)> on_status_changed;
};

class DownloadEngine {
public:
    [[nodiscard]] static rdm::core::Result<void> Execute(
        rdm::downloads::DownloadItem& item,
        TransferControl& control,
        const EngineTransferOptions& options,
        const EngineCallbacks& callbacks = {});
};

}  // namespace rdm::engine
