#include "rdm/networking/http_prober.hpp"

#include "rdm/networking/curl_easy.hpp"
#include "rdm/networking/http_headers.hpp"
#include "rdm/security/filename_sanitizer.hpp"
#include "rdm/security/url_validator.hpp"

#include <curl/curl.h>

#include <cctype>
#include <charconv>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>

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

struct ProbeHeaderState {
    std::optional<std::uint64_t> content_length;
    std::optional<ContentRangeInfo> content_range;
    bool accept_ranges_bytes{false};
    std::optional<std::string> content_disposition_filename;
    std::string content_type;
    std::string etag;
    std::string last_modified;
    bool aborted_early{false};
    bool is_range_probe{false};
    long current_status{0};

    void ResetForNextHop() {
        content_length.reset();
        content_range.reset();
        accept_ranges_bytes = false;
        content_disposition_filename.reset();
        content_type.clear();
        etag.clear();
        last_modified.clear();
    }
};

std::size_t ProbeHeaderCallback(char* buffer,
                                std::size_t size,
                                std::size_t nitems,
                                void* userdata) {
    const std::size_t total = size * nitems;
    auto* state = static_cast<ProbeHeaderState*>(userdata);
    std::string_view line(buffer, total);
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
        line.remove_suffix(1);
    }

    if (StartsWithIgnoreCase(line, "HTTP/")) {
        state->ResetForNextHop();
        const std::size_t sp = line.find(' ');
        if (sp != std::string_view::npos) {
            const std::string_view after_sp = TrimAscii(line.substr(sp + 1));
            long code = 0;
            const auto [ptr, ec] =
                std::from_chars(after_sp.data(), after_sp.data() + after_sp.size(), code);
            if (ec == std::errc{}) {
                state->current_status = code;
            }
        }
        return total;
    }

    const std::size_t colon = line.find(':');
    if (colon == std::string_view::npos) {
        return total;
    }

    const std::string_view name = TrimAscii(line.substr(0, colon));
    const std::string_view value = TrimAscii(line.substr(colon + 1));

    if (EqualsIgnoreCase(name, "Content-Length")) {
        std::uint64_t len = 0;
        const auto [ptr, ec] =
            std::from_chars(value.data(), value.data() + value.size(), len);
        if (ec == std::errc{} && ptr == value.data() + value.size()) {
            state->content_length = len;
        }
    } else if (EqualsIgnoreCase(name, "Accept-Ranges")) {
        if (StartsWithIgnoreCase(value, "bytes") || value.find("bytes") != std::string_view::npos) {
            state->accept_ranges_bytes = true;
        }
    } else if (EqualsIgnoreCase(name, "Content-Range")) {
        state->content_range = ParseContentRange(value);
    } else if (EqualsIgnoreCase(name, "Content-Disposition")) {
        auto parsed_name = ParseContentDispositionFilename(value);
        if (parsed_name.has_value()) {
            state->content_disposition_filename = std::move(parsed_name);
        }
    } else if (EqualsIgnoreCase(name, "Content-Type")) {
        state->content_type = NormalizeMimeType(value);
    } else if (EqualsIgnoreCase(name, "ETag")) {
        state->etag = std::string(value);
    } else if (EqualsIgnoreCase(name, "Last-Modified")) {
        state->last_modified = std::string(value);
    }

    return total;
}

std::size_t ProbeWriteCallback(char* ptr,
                               std::size_t size,
                               std::size_t nmemb,
                               void* userdata) {
    (void)ptr;
    auto* state = static_cast<ProbeHeaderState*>(userdata);
    if (state->is_range_probe && state->current_status == 200) {
        // Server ignored Range: bytes=0-0 and started streaming full body; abort immediately.
        state->aborted_early = true;
        return 0;
    }
    return size * nmemb;
}

std::string HttpVersionToString(long version) {
    switch (version) {
        case CURL_HTTP_VERSION_1_0:
            return "HTTP/1.0";
        case CURL_HTTP_VERSION_1_1:
            return "HTTP/1.1";
        case CURL_HTTP_VERSION_2_0:
        case CURL_HTTP_VERSION_2TLS:
            return "HTTP/2";
#ifdef CURL_HTTP_VERSION_3
        case CURL_HTTP_VERSION_3:
            return "HTTP/3";
#endif
        default:
            return "HTTP";
    }
}

std::string ResolveSuggestedFilename(const std::optional<std::string>& disposition_name,
                                     std::string_view final_url,
                                     std::string_view initial_url) {
    if (disposition_name.has_value() && !disposition_name->empty()) {
        return *disposition_name;
    }
    if (const auto final_parsed = rdm::security::ValidateAndParseUrl(final_url);
        final_parsed.HasValue() && !final_parsed.Value().suggested_filename.empty()) {
        return rdm::security::SanitizeFilename(final_parsed.Value().suggested_filename);
    }
    if (const auto init_parsed = rdm::security::ValidateAndParseUrl(initial_url);
        init_parsed.HasValue() && !init_parsed.Value().suggested_filename.empty()) {
        return rdm::security::SanitizeFilename(init_parsed.Value().suggested_filename);
    }
    return "download.bin";
}

rdm::core::Result<ProbeResult> ExecuteProbeAttempt(std::string_view url,
                                                   const NetworkConfig& config,
                                                   bool use_range_get) {
    CurlEasyHandle easy;
    auto cfg_res = easy.ApplyConfig(config, url);
    if (!cfg_res) {
        return cfg_res.GetError();
    }

    ProbeHeaderState state;
    state.is_range_probe = use_range_get;

    CURL* raw = easy.Raw();
    curl_easy_setopt(raw, CURLOPT_HEADERFUNCTION, &ProbeHeaderCallback);
    curl_easy_setopt(raw, CURLOPT_HEADERDATA, &state);
    curl_easy_setopt(raw, CURLOPT_WRITEFUNCTION, &ProbeWriteCallback);
    curl_easy_setopt(raw, CURLOPT_WRITEDATA, &state);

    if (use_range_get) {
        curl_easy_setopt(raw, CURLOPT_HTTPGET, 1L);
        curl_easy_setopt(raw, CURLOPT_RANGE, "0-0");
    } else {
        curl_easy_setopt(raw, CURLOPT_NOBODY, 1L);
    }

    const CURLcode rc = curl_easy_perform(raw);

    long response_code = 0;
    curl_easy_getinfo(raw, CURLINFO_RESPONSE_CODE, &response_code);

    if (rc != CURLE_OK && !(state.aborted_early && rc == CURLE_WRITE_ERROR)) {
        return MapCurlCodeToError(rc, response_code);
    }

    if (response_code >= 400) {
        return MapCurlCodeToError(CURLE_OK, response_code);
    }

    ProbeResult result;
    result.initial_url = std::string(url);

    char* effective = nullptr;
    curl_easy_getinfo(raw, CURLINFO_EFFECTIVE_URL, &effective);
    result.final_url = (effective != nullptr) ? std::string(effective) : std::string(url);
    result.http_status = response_code;

    long redirect_count = 0;
    curl_easy_getinfo(raw, CURLINFO_REDIRECT_COUNT, &redirect_count);
    result.redirect_count = redirect_count;

    long http_ver = 0;
    curl_easy_getinfo(raw, CURLINFO_HTTP_VERSION, &http_ver);
    result.http_protocol = HttpVersionToString(http_ver);

    if (use_range_get && response_code == 206 && state.content_range.has_value()) {
        result.supports_ranges = true;
        result.content_length = state.content_range->total_size;
    } else {
        result.content_length = state.content_length;
        if (!result.content_length.has_value()) {
            curl_off_t cl = -1;
            curl_easy_getinfo(raw, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &cl);
            if (cl >= 0) {
                result.content_length = static_cast<std::uint64_t>(cl);
            }
        }
        result.supports_ranges =
            state.accept_ranges_bytes && result.content_length.has_value() &&
            *result.content_length > 0;
    }

    result.content_type = state.content_type;
    result.etag = state.etag;
    result.last_modified = state.last_modified;
    result.suggested_filename = ResolveSuggestedFilename(
        state.content_disposition_filename,
        result.final_url,
        result.initial_url);

    return result;
}

}  // namespace

rdm::core::Result<ProbeResult> HttpProber::Probe(std::string_view url,
                                                 const NetworkConfig& config) {
    auto parsed = rdm::security::ValidateAndParseUrl(
        url,
        rdm::security::UrlValidationOptions{true, true, config.allow_ftp});
    if (!parsed) {
        return parsed.GetError();
    }

    auto head_res = ExecuteProbeAttempt(url, config, false);
    if (head_res) {
        const auto& info = head_res.Value();
        const bool is_ftp = parsed.Value().scheme == "ftp";
        if (is_ftp || (info.content_length.has_value() && info.supports_ranges)) {
            if (is_ftp && info.content_length.has_value() && *info.content_length > 0) {
                ProbeResult copy = info;
                copy.supports_ranges = true;
                copy.http_protocol = "FTP";
                return copy;
            }
            return head_res;
        }
    }

    // Fallback to Range: bytes=0-0 GET if HEAD was rejected or lacked size/range info
    if (parsed.Value().scheme != "ftp") {
        auto range_res = ExecuteProbeAttempt(url, config, true);
        if (range_res) {
            return range_res;
        }
        if (!head_res) {
            return range_res.GetError();
        }
    }

    return head_res;
}

}  // namespace rdm::networking
