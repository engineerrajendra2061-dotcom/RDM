#include "rdm/networking/curl_easy.hpp"

#include "rdm/networking/curl_global.hpp"
#include "rdm/security/url_validator.hpp"

#include <string>
#include <utility>

namespace rdm::networking {

CurlEasyHandle::CurlEasyHandle() {
    (void)CurlGlobalGuard::Instance();
    handle_ = curl_easy_init();
}

CurlEasyHandle::~CurlEasyHandle() {
    headers_.reset();
    if (handle_ != nullptr) {
        curl_easy_cleanup(handle_);
        handle_ = nullptr;
    }
}

CurlEasyHandle::CurlEasyHandle(CurlEasyHandle&& other) noexcept
    : handle_(std::exchange(other.handle_, nullptr)),
      headers_(std::move(other.headers_)),
      ca_bundle_utf8_(std::move(other.ca_bundle_utf8_)) {}

CurlEasyHandle& CurlEasyHandle::operator=(CurlEasyHandle&& other) noexcept {
    if (this != &other) {
        headers_.reset();
        if (handle_ != nullptr) {
            curl_easy_cleanup(handle_);
        }
        handle_ = std::exchange(other.handle_, nullptr);
        headers_ = std::move(other.headers_);
        ca_bundle_utf8_ = std::move(other.ca_bundle_utf8_);
    }
    return *this;
}

rdm::core::Result<void> CurlEasyHandle::ApplyConfig(const NetworkConfig& config,
                                                    std::string_view url) {
    if (handle_ == nullptr) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InternalError,
            "Failed to initialize libcurl easy handle."};
    }

    rdm::security::UrlValidationOptions url_opts;
    url_opts.allow_http = true;
    url_opts.allow_https = true;
    url_opts.allow_ftp = config.allow_ftp;

    auto parsed_url = rdm::security::ValidateAndParseUrl(url, url_opts);
    if (!parsed_url) {
        return parsed_url.GetError();
    }

    curl_easy_reset(handle_);
    headers_.reset();

    curl_easy_setopt(handle_, CURLOPT_URL, parsed_url.Value().normalized_url.c_str());
    curl_easy_setopt(handle_, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle_, CURLOPT_USERAGENT, config.user_agent.c_str());
    curl_easy_setopt(handle_, CURLOPT_CONNECTTIMEOUT, static_cast<long>(config.connect_timeout_seconds));
    curl_easy_setopt(handle_, CURLOPT_LOW_SPEED_LIMIT, static_cast<long>(config.low_speed_limit_bps));
    curl_easy_setopt(handle_, CURLOPT_LOW_SPEED_TIME, static_cast<long>(config.low_speed_time_seconds));

    // Redirect policy
    curl_easy_setopt(handle_, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(handle_, CURLOPT_MAXREDIRS, static_cast<long>(config.max_redirects));
    curl_easy_setopt(handle_, CURLOPT_AUTOREFERER, 1L);

    // Strict protocol allowlists
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(handle_,
                     CURLOPT_PROTOCOLS_STR,
                     config.allow_ftp ? "http,https,ftp" : "http,https");
    curl_easy_setopt(handle_, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    long protos = CURLPROTO_HTTP | CURLPROTO_HTTPS;
    if (config.allow_ftp) {
        protos |= CURLPROTO_FTP;
    }
    curl_easy_setopt(handle_, CURLOPT_PROTOCOLS, protos);
    curl_easy_setopt(handle_, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif

    // Mandatory TLS certificate and hostname verification
    curl_easy_setopt(handle_, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(handle_, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(handle_, CURLOPT_SSLVERSION, CURL_SSLVERSION_TLSv1_2);

    if (!config.custom_ca_bundle.empty()) {
        ca_bundle_utf8_ = config.custom_ca_bundle.string();
        curl_easy_setopt(handle_, CURLOPT_CAINFO, ca_bundle_utf8_.c_str());
    }

    // HTTP version negotiation
    switch (config.http_version) {
        case HttpVersionPreference::Http11:
            curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
            break;
        case HttpVersionPreference::Http2:
            curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
            break;
        case HttpVersionPreference::Http3IfSupported:
#ifdef CURL_HTTP_VERSION_3
            if (CurlGlobalGuard::Instance().Capabilities().supports_http3) {
                curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_3);
            } else {
                curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
            }
#else
            curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
#endif
            break;
        case HttpVersionPreference::Auto:
        default:
            curl_easy_setopt(handle_, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2TLS);
            break;
    }

    // Proxy setup
    switch (config.proxy.mode) {
        case rdm::core::ProxyMode::None:
            curl_easy_setopt(handle_, CURLOPT_PROXY, "");
            break;
        case rdm::core::ProxyMode::ManualHttp:
            if (!config.proxy.host.empty()) {
                const std::string proxy_url =
                    "http://" + config.proxy.host + ":" + std::to_string(config.proxy.port);
                curl_easy_setopt(handle_, CURLOPT_PROXY, proxy_url.c_str());
            }
            break;
        case rdm::core::ProxyMode::ManualSocks5:
            if (!config.proxy.host.empty()) {
                const std::string proxy_url =
                    "socks5h://" + config.proxy.host + ":" + std::to_string(config.proxy.port);
                curl_easy_setopt(handle_, CURLOPT_PROXY, proxy_url.c_str());
            }
            break;
        case rdm::core::ProxyMode::System:
        default:
            break;
    }
    if ((config.proxy.mode == rdm::core::ProxyMode::ManualHttp ||
         config.proxy.mode == rdm::core::ProxyMode::ManualSocks5) &&
        !config.proxy.username.empty()) {
        curl_easy_setopt(handle_, CURLOPT_PROXYUSERNAME, config.proxy.username.c_str());
        curl_easy_setopt(handle_, CURLOPT_PROXYPASSWORD, config.proxy.password.c_str());
    }

    if (!config.extra_headers.empty()) {
        curl_slist* raw_list = nullptr;
        for (const auto& hdr : config.extra_headers) {
            if (hdr.find('\r') == std::string::npos && hdr.find('\n') == std::string::npos) {
                raw_list = curl_slist_append(raw_list, hdr.c_str());
            }
        }
        headers_.reset(raw_list);
        if (headers_) {
            curl_easy_setopt(handle_, CURLOPT_HTTPHEADER, headers_.get());
        }
    }

    return rdm::core::Result<void>::Ok();
}

rdm::core::Error MapCurlCodeToError(CURLcode code, long http_status, std::string_view detail) {
    const std::string suffix = detail.empty() ? "" : (": " + std::string(detail));
    switch (code) {
        case CURLE_OK:
            if (http_status >= 400) {
                return rdm::core::Error{
                    rdm::core::ErrorCode::HttpError,
                    "HTTP server returned status " + std::to_string(http_status) + suffix};
            }
            return rdm::core::Error{rdm::core::ErrorCode::Ok, ""};
        case CURLE_ABORTED_BY_CALLBACK:
            return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Transfer cancelled" + suffix};
        case CURLE_OPERATION_TIMEDOUT:
            return rdm::core::Error{rdm::core::ErrorCode::Timeout, "Connection or transfer timed out" + suffix};
        case CURLE_PEER_FAILED_VERIFICATION:
        case CURLE_SSL_CACERT_BADFILE:
        case CURLE_SSL_CONNECT_ERROR:
        case CURLE_SSL_CERTPROBLEM:
        case CURLE_SSL_CIPHER:
            return rdm::core::Error{
                rdm::core::ErrorCode::TlsError,
                std::string("TLS/SSL verification failed: ") + curl_easy_strerror(code) + suffix};
        case CURLE_UNSUPPORTED_PROTOCOL:
            return rdm::core::Error{
                rdm::core::ErrorCode::UnsupportedProtocol,
                std::string("Unsupported protocol: ") + curl_easy_strerror(code) + suffix};
        default:
            return rdm::core::Error{
                rdm::core::ErrorCode::NetworkError,
                std::string("Network transfer failed: ") + curl_easy_strerror(code) + suffix};
    }
}

}  // namespace rdm::networking
