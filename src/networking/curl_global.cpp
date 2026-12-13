#include "rdm/networking/curl_global.hpp"

#include <curl/curl.h>

namespace rdm::networking {

CurlGlobalGuard& CurlGlobalGuard::Instance() {
    static CurlGlobalGuard guard;
    return guard;
}

CurlGlobalGuard::CurlGlobalGuard() {
    curl_global_init(CURL_GLOBAL_ALL);
}

CurlGlobalGuard::~CurlGlobalGuard() {
    curl_global_cleanup();
}

CurlCapabilityInfo CurlGlobalGuard::Capabilities() const {
    CurlCapabilityInfo info;
    const curl_version_info_data* data = curl_version_info(CURLVERSION_NOW);
    if (data != nullptr) {
        if (data->version != nullptr) {
            info.version = data->version;
        }
        info.supports_ssl = (data->features & CURL_VERSION_SSL) != 0;
        info.supports_http2 = (data->features & CURL_VERSION_HTTP2) != 0;
#ifdef CURL_VERSION_HTTP3
        info.supports_http3 = (data->features & CURL_VERSION_HTTP3) != 0;
#endif
        if (data->protocols != nullptr) {
            for (const char* const* p = data->protocols; *p != nullptr; ++p) {
                if (std::string_view(*p) == "ftp") {
                    info.supports_ftp = true;
                    break;
                }
            }
        }
    }
    return info;
}

}  // namespace rdm::networking
