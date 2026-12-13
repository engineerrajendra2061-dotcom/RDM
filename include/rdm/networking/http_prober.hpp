#pragma once

#include "rdm/core/result.hpp"
#include "rdm/networking/network_config.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace rdm::networking {

struct ProbeResult {
    std::string initial_url;
    std::string final_url;
    long http_status{0};
    std::string http_protocol;
    std::optional<std::uint64_t> content_length;
    bool supports_ranges{false};
    std::string content_type;
    std::string suggested_filename;
    std::string etag;
    std::string last_modified;
    long redirect_count{0};
};

class HttpProber {
public:
    [[nodiscard]] static rdm::core::Result<ProbeResult> Probe(
        std::string_view url,
        const NetworkConfig& config = {});
};

}  // namespace rdm::networking
