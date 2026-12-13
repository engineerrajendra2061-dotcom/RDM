#pragma once

#include <string>

namespace rdm::networking {

struct CurlCapabilityInfo {
    std::string version;
    bool supports_ssl{false};
    bool supports_http2{false};
    bool supports_http3{false};
    bool supports_ftp{false};
};

class CurlGlobalGuard {
public:
    static CurlGlobalGuard& Instance();

    CurlGlobalGuard(const CurlGlobalGuard&) = delete;
    CurlGlobalGuard& operator=(const CurlGlobalGuard&) = delete;
    CurlGlobalGuard(CurlGlobalGuard&&) = delete;
    CurlGlobalGuard& operator=(CurlGlobalGuard&&) = delete;

    [[nodiscard]] CurlCapabilityInfo Capabilities() const;

private:
    CurlGlobalGuard();
    ~CurlGlobalGuard();
};

}  // namespace rdm::networking
