#pragma once

#include "rdm/core/result.hpp"
#include "rdm/networking/network_config.hpp"

#include <curl/curl.h>

#include <memory>
#include <string_view>

namespace rdm::networking {

struct CurlSlistDeleter {
    void operator()(curl_slist* list) const noexcept {
        if (list != nullptr) {
            curl_slist_free_all(list);
        }
    }
};

using UniqueCurlSlist = std::unique_ptr<curl_slist, CurlSlistDeleter>;

class CurlEasyHandle {
public:
    CurlEasyHandle();
    ~CurlEasyHandle();

    CurlEasyHandle(const CurlEasyHandle&) = delete;
    CurlEasyHandle& operator=(const CurlEasyHandle&) = delete;
    CurlEasyHandle(CurlEasyHandle&& other) noexcept;
    CurlEasyHandle& operator=(CurlEasyHandle&& other) noexcept;

    [[nodiscard]] CURL* Raw() const noexcept { return handle_; }
    [[nodiscard]] bool IsValid() const noexcept { return handle_ != nullptr; }

    [[nodiscard]] rdm::core::Result<void> ApplyConfig(
        const NetworkConfig& config,
        std::string_view url);

private:
    CURL* handle_{nullptr};
    UniqueCurlSlist headers_;
    std::string ca_bundle_utf8_;
};

[[nodiscard]] rdm::core::Error MapCurlCodeToError(CURLcode code,
                                                  long http_status = 0,
                                                  std::string_view detail = {});

}  // namespace rdm::networking
