#include "rdm/media/hls_parser.hpp"

#include "rdm/security/url_validator.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <sstream>
#include <string>

namespace rdm::media {

namespace {

std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string ExtractAttribute(std::string_view line, std::string_view key) {
    const std::string needle = std::string(key) + "=";
    const std::size_t pos = line.find(needle);
    if (pos == std::string_view::npos) {
        return {};
    }
    std::string_view rest = line.substr(pos + needle.size());
    if (rest.empty()) {
        return {};
    }
    if (rest.front() == '"') {
        rest.remove_prefix(1);
        const std::size_t end_q = rest.find('"');
        if (end_q != std::string_view::npos) {
            return std::string(rest.substr(0, end_q));
        }
        return std::string(rest);
    }
    const std::size_t comma = rest.find(',');
    return std::string(comma != std::string_view::npos ? rest.substr(0, comma) : rest);
}

}  // namespace

std::string HlsParser::ResolveRelativeUrl(std::string_view base_url, std::string_view ref) {
    ref = Trim(ref);
    if (ref.empty()) {
        return {};
    }
    if (ref.find("://") != std::string_view::npos) {
        return std::string(ref);
    }
    const auto scheme_end = base_url.find("://");
    if (scheme_end == std::string_view::npos) {
        return std::string(ref);
    }
    const auto path_start = base_url.find('/', scheme_end + 3);
    const std::string_view origin =
        (path_start != std::string_view::npos) ? base_url.substr(0, path_start) : base_url;

    if (ref.front() == '/') {
        return std::string(origin) + std::string(ref);
    }

    std::string_view base_no_query = base_url;
    if (const auto q = base_no_query.find('?'); q != std::string_view::npos) {
        base_no_query = base_no_query.substr(0, q);
    }
    const auto last_slash = base_no_query.rfind('/');
    if (last_slash != std::string_view::npos && last_slash >= scheme_end + 3) {
        return std::string(base_no_query.substr(0, last_slash + 1)) + std::string(ref);
    }
    return std::string(origin) + "/" + std::string(ref);
}

rdm::core::Result<MediaInspectResult> HlsParser::ParsePlaylist(
    std::string_view base_url,
    std::string_view m3u8_content) {
    if (m3u8_content.find("#EXTM3U") == std::string_view::npos) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "Content is not a valid #EXTM3U HLS playlist."};
    }

    MediaInspectResult result;
    result.source_type = MediaSourceType::HlsPlaylist;
    result.source_url = std::string(base_url);
    result.container_format = "mpegts/hls";

    std::istringstream iss{std::string(m3u8_content)};
    std::string line;

    bool is_master = false;
    bool next_is_stream_inf = false;
    MediaVariant pending_variant;
    MediaVariant default_variant;
    default_variant.id = "default";
    default_variant.label = "HLS Media Stream";
    default_variant.url = std::string(base_url);
    default_variant.mime_type = "video/mp2t";

    double total_duration_sec = 0.0;
    int variant_counter = 0;

    while (std::getline(iss, line)) {
        const std::string_view trimmed = Trim(line);
        if (trimmed.empty()) {
            continue;
        }

        if (trimmed.starts_with("#EXT-X-KEY:") || trimmed.starts_with("#EXT-X-SESSION-KEY:")) {
            const std::string method = ToLowerAscii(ExtractAttribute(trimmed, "METHOD"));
            if (!method.empty() && method != "none") {
                return rdm::core::Error{
                    rdm::core::ErrorCode::DrmProtected,
                    "This HLS stream uses encrypted keys (" + method +
                        "). RDM respects copyright and DRM protections and will not bypass encrypted streams."};
            }
            continue;
        }

        if (trimmed.starts_with("#EXTINF:")) {
            std::string_view dur_part = trimmed.substr(8);
            if (const auto comma = dur_part.find(','); comma != std::string_view::npos) {
                dur_part = dur_part.substr(0, comma);
            }
            double dur = 0.0;
            const auto [ptr, ec] =
                std::from_chars(dur_part.data(), dur_part.data() + dur_part.size(), dur);
            if (ec == std::errc{} && std::isfinite(dur) && dur > 0.0) {
                total_duration_sec += dur;
            }
            continue;
        }

        if (trimmed.starts_with("#EXT-X-STREAM-INF:")) {
            is_master = true;
            next_is_stream_inf = true;
            pending_variant = MediaVariant{};
            pending_variant.id = "hls-" + std::to_string(++variant_counter);
            pending_variant.mime_type = "application/vnd.apple.mpegurl";
            pending_variant.codecs = ExtractAttribute(trimmed, "CODECS");

            const std::string bw_str = ExtractAttribute(trimmed, "BANDWIDTH");
            if (!bw_str.empty()) {
                std::uint64_t bw = 0;
                (void)std::from_chars(bw_str.data(), bw_str.data() + bw_str.size(), bw);
                pending_variant.bandwidth_bps = bw;
            }

            const std::string res_str = ExtractAttribute(trimmed, "RESOLUTION");
            if (const auto x_pos = res_str.find('x'); x_pos != std::string::npos) {
                (void)std::from_chars(res_str.data(), res_str.data() + x_pos, pending_variant.width);
                (void)std::from_chars(res_str.data() + x_pos + 1,
                                      res_str.data() + res_str.size(),
                                      pending_variant.height);
            }
            pending_variant.label =
                (pending_variant.height > 0)
                    ? (std::to_string(pending_variant.width) + "x" +
                       std::to_string(pending_variant.height))
                    : ("HLS Variant " + std::to_string(variant_counter));
            continue;
        }

        if (trimmed.front() == '#') {
            continue;
        }

        const std::string resolved = ResolveRelativeUrl(base_url, trimmed);
        auto valid = rdm::security::ValidateAndParseUrl(resolved);
        if (!valid) {
            continue;
        }

        if (next_is_stream_inf) {
            pending_variant.url = valid.Value().normalized_url;
            result.variants.push_back(std::move(pending_variant));
            next_is_stream_inf = false;
        } else if (!is_master) {
            default_variant.segment_urls.push_back(valid.Value().normalized_url);
        }
    }

    if (!is_master && !default_variant.segment_urls.empty()) {
        result.duration_ms = static_cast<std::int64_t>(std::llround(total_duration_sec * 1000.0));
        result.variants.push_back(std::move(default_variant));
    }

    if (result.variants.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "No downloadable media variants or segments found in HLS playlist."};
    }

    result.status_explanation =
        "Authorized unencrypted HLS playlist with " +
        std::to_string(result.variants.size()) + " stream option(s).";
    return result;
}

}  // namespace rdm::media
