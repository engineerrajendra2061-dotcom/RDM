#pragma once

#include "rdm/core/result.hpp"
#include "rdm/networking/network_config.hpp"
#include "rdm/networking/rate_limiter.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace rdm::networking {

struct HttpResponse {
    long status_code{0};
    std::string final_url;
    std::string content_type;
    std::string etag;
    std::string last_modified;
    std::string body;
};

struct TransferCallbacks {
    std::function<bool(std::span<const std::byte> chunk)> on_data;
    std::function<void(std::uint64_t downloaded, std::optional<std::uint64_t> total)> on_progress;
    const std::atomic<bool>* cancel_flag{nullptr};
    TokenBucketLimiter* rate_limiter{nullptr};
    TokenBucketLimiter* global_rate_limiter{nullptr};
};

class HttpClient {
public:
    [[nodiscard]] static rdm::core::Result<HttpResponse> GetText(
        std::string_view url,
        const NetworkConfig& config = {},
        std::size_t max_bytes = 16ULL * 1024ULL * 1024ULL);

    [[nodiscard]] static rdm::core::Result<long> DownloadStream(
        std::string_view url,
        const NetworkConfig& config,
        const TransferCallbacks& callbacks,
        std::optional<std::pair<std::uint64_t, std::uint64_t>> byte_range = std::nullopt,
        std::string_view if_range_validator = {});
};

}  // namespace rdm::networking
