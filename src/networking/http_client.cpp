#include "rdm/networking/http_client.hpp"

#include "rdm/networking/curl_easy.hpp"
#include "rdm/networking/http_headers.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace rdm::networking {

namespace {

std::string_view TrimAscii(std::string_view input) {
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.front()))) {
        input.remove_prefix(1);
    }
    while (!input.empty() && std::isspace(static_cast<unsigned char>(input.back()))) {
        input.remove_suffix(1);
    }
    return input;
}

bool EqualsIgnoreCase(std::string_view lhs, std::string_view rhs) {
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (std::size_t i = 0; i < lhs.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(lhs[i])) !=
            std::tolower(static_cast<unsigned char>(rhs[i]))) {
            return false;
        }
    }
    return true;
}

bool StartsWithIgnoreCase(std::string_view input, std::string_view prefix) {
    if (input.size() < prefix.size()) {
        return false;
    }
    return EqualsIgnoreCase(input.substr(0, prefix.size()), prefix);
}

struct TextState {
    std::string body;
    std::size_t max_bytes{0};
    bool overflow{false};
    std::string content_type;
    std::string etag;
    std::string last_modified;
};

std::size_t TextHeaderCallback(char* buffer,
                               std::size_t size,
                               std::size_t nitems,
                               void* userdata) {
    const std::size_t total = size * nitems;
    auto* state = static_cast<TextState*>(userdata);
    std::string_view line(buffer, total);
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.remove_suffix(1);
    }

    if (StartsWithIgnoreCase(line, "HTTP/")) {
        state->content_type.clear();
        state->etag.clear();
        state->last_modified.clear();
        return total;
    }

    const std::size_t colon = line.find(':');
    if (colon != std::string_view::npos) {
        const std::string_view name = TrimAscii(line.substr(0, colon));
        const std::string_view value = TrimAscii(line.substr(colon + 1));
        if (EqualsIgnoreCase(name, "Content-Type")) {
            state->content_type = NormalizeMimeType(value);
        } else if (EqualsIgnoreCase(name, "ETag")) {
            state->etag = std::string(value);
        } else if (EqualsIgnoreCase(name, "Last-Modified")) {
            state->last_modified = std::string(value);
        }
    }
    return total;
}

std::size_t TextWriteCallback(char* ptr,
                              std::size_t size,
                              std::size_t nmemb,
                              void* userdata) {
    const std::size_t total = size * nmemb;
    auto* state = static_cast<TextState*>(userdata);
    if (state->body.size() + total > state->max_bytes) {
        state->overflow = true;
        return 0;
    }
    state->body.append(ptr, total);
    return total;
}

struct StreamState {
    const TransferCallbacks* callbacks{nullptr};
    std::uint64_t received_bytes{0};
    bool callback_aborted{false};
};

std::size_t StreamWriteCallback(char* ptr,
                                std::size_t size,
                                std::size_t nmemb,
                                void* userdata) {
    const std::size_t total = size * nmemb;
    auto* state = static_cast<StreamState*>(userdata);
    const auto* cb = state->callbacks;

    if (cb->cancel_flag != nullptr && cb->cancel_flag->load(std::memory_order_relaxed)) {
        state->callback_aborted = true;
        return 0;
    }

    if (cb->rate_limiter != nullptr) {
        cb->rate_limiter->Throttle(total, cb->cancel_flag);
    }
    if (cb->global_rate_limiter != nullptr) {
        cb->global_rate_limiter->Throttle(total, cb->cancel_flag);
    }

    if (cb->cancel_flag != nullptr && cb->cancel_flag->load(std::memory_order_relaxed)) {
        state->callback_aborted = true;
        return 0;
    }

    if (cb->on_data) {
        const auto* bytes_ptr = reinterpret_cast<const std::byte*>(ptr);
        if (!cb->on_data(std::span<const std::byte>(bytes_ptr, total))) {
            state->callback_aborted = true;
            return 0;
        }
    }
    state->received_bytes += total;
    return total;
}

int StreamProgressCallback(void* clientp,
                           curl_off_t dltotal,
                           curl_off_t dlnow,
                           curl_off_t ultotal,
                           curl_off_t ulnow) {
    (void)ultotal;
    (void)ulnow;
    auto* state = static_cast<StreamState*>(clientp);
    const auto* cb = state->callbacks;
    if (cb->cancel_flag != nullptr && cb->cancel_flag->load(std::memory_order_relaxed)) {
        return 1;
    }
    if (cb->on_progress) {
        const std::optional<std::uint64_t> total =
            (dltotal > 0) ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(dltotal))
                          : std::nullopt;
        const std::uint64_t now =
            (dlnow >= 0) ? static_cast<std::uint64_t>(dlnow) : state->received_bytes;
        cb->on_progress(now, total);
    }
    return 0;
}

}  // namespace

rdm::core::Result<HttpResponse> HttpClient::GetText(std::string_view url,
                                                    const NetworkConfig& config,
                                                    std::size_t max_bytes) {
    CurlEasyHandle easy;
    auto cfg_res = easy.ApplyConfig(config, url);
    if (!cfg_res) {
        return cfg_res.GetError();
    }

    TextState state;
    state.max_bytes = max_bytes;

    CURL* raw = easy.Raw();
    curl_easy_setopt(raw, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(raw, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(raw, CURLOPT_HEADERFUNCTION, &TextHeaderCallback);
    curl_easy_setopt(raw, CURLOPT_HEADERDATA, &state);
    curl_easy_setopt(raw, CURLOPT_WRITEFUNCTION, &TextWriteCallback);
    curl_easy_setopt(raw, CURLOPT_WRITEDATA, &state);

    const CURLcode rc = curl_easy_perform(raw);

    long status_code = 0;
    curl_easy_getinfo(raw, CURLINFO_RESPONSE_CODE, &status_code);

    if (state.overflow) {
        return rdm::core::Error{
            rdm::core::ErrorCode::IoError,
            "Response body exceeded maximum allowed text buffer size."};
    }
    if (rc != CURLE_OK) {
        return MapCurlCodeToError(rc, status_code);
    }
    if (status_code >= 400) {
        return MapCurlCodeToError(CURLE_OK, status_code);
    }

    HttpResponse resp;
    resp.status_code = status_code;
    char* effective = nullptr;
    curl_easy_getinfo(raw, CURLINFO_EFFECTIVE_URL, &effective);
    resp.final_url = (effective != nullptr) ? std::string(effective) : std::string(url);
    resp.content_type = std::move(state.content_type);
    resp.etag = std::move(state.etag);
    resp.last_modified = std::move(state.last_modified);
    resp.body = std::move(state.body);
    return resp;
}

rdm::core::Result<long> HttpClient::DownloadStream(
    std::string_view url,
    const NetworkConfig& config,
    const TransferCallbacks& callbacks,
    std::optional<std::pair<std::uint64_t, std::uint64_t>> byte_range,
    std::string_view if_range_validator) {
    NetworkConfig effective_cfg = config;
    if (!if_range_validator.empty() &&
        if_range_validator.find('\r') == std::string_view::npos &&
        if_range_validator.find('\n') == std::string_view::npos) {
        effective_cfg.extra_headers.push_back("If-Range: " + std::string(if_range_validator));
    }

    CurlEasyHandle easy;
    auto cfg_res = easy.ApplyConfig(effective_cfg, url);
    if (!cfg_res) {
        return cfg_res.GetError();
    }

    StreamState state;
    state.callbacks = &callbacks;

    CURL* raw = easy.Raw();
    curl_easy_setopt(raw, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(raw, CURLOPT_WRITEFUNCTION, &StreamWriteCallback);
    curl_easy_setopt(raw, CURLOPT_WRITEDATA, &state);
    curl_easy_setopt(raw, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(raw, CURLOPT_XFERINFOFUNCTION, &StreamProgressCallback);
    curl_easy_setopt(raw, CURLOPT_XFERINFODATA, &state);

    std::string range_str;
    if (byte_range.has_value()) {
        range_str = std::to_string(byte_range->first) + "-" + std::to_string(byte_range->second);
        curl_easy_setopt(raw, CURLOPT_RANGE, range_str.c_str());
    }

    const CURLcode rc = curl_easy_perform(raw);

    long status_code = 0;
    curl_easy_getinfo(raw, CURLINFO_RESPONSE_CODE, &status_code);

    if (state.callback_aborted ||
        (callbacks.cancel_flag != nullptr &&
         callbacks.cancel_flag->load(std::memory_order_relaxed))) {
        return rdm::core::Error{rdm::core::ErrorCode::Cancelled, "Transfer cancelled."};
    }

    if (rc != CURLE_OK) {
        return MapCurlCodeToError(rc, status_code);
    }
    if (status_code >= 400) {
        return MapCurlCodeToError(CURLE_OK, status_code);
    }

    return status_code;
}

}  // namespace rdm::networking
