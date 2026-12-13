#pragma once

#include "rdm/core/settings.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rdm::networking {

enum class HttpVersionPreference : std::uint8_t {
    Auto = 0,
    Http11 = 1,
    Http2 = 2,
    Http3IfSupported = 3
};

struct NetworkConfig {
    std::string user_agent{"RDM/0.1.0"};
    int connect_timeout_seconds{20};
    int low_speed_limit_bps{1024};
    int low_speed_time_seconds{30};
    int max_redirects{10};
    bool allow_ftp{true};
    HttpVersionPreference http_version{HttpVersionPreference::Auto};
    rdm::core::ProxySettings proxy;
    std::vector<std::string> extra_headers;
    // Optional CA bundle path for enterprise CAs or local HTTPS integration tests.
    // Peer and host TLS verification always remain enabled.
    std::filesystem::path custom_ca_bundle;
};

}  // namespace rdm::networking
