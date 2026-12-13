#include "rdm/media/dash_parser.hpp"

#include "rdm/media/hls_parser.hpp"
#include "rdm/security/url_validator.hpp"

#include <cctype>
#include <charconv>
#include <string>

namespace rdm::media {

namespace {

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char ch : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::string ExtractXmlAttr(std::string_view tag, std::string_view attr_name) {
    const std::string needle = std::string(attr_name) + "=\"";
    const std::size_t pos = tag.find(needle);
    if (pos == std::string_view::npos) {
        return {};
    }
    const std::string_view rest = tag.substr(pos + needle.size());
    const std::size_t end_q = rest.find('"');
    if (end_q == std::string_view::npos) {
        return {};
    }
    return std::string(rest.substr(0, end_q));
}

}  // namespace

rdm::core::Result<MediaInspectResult> DashParser::ParseManifest(
    std::string_view base_url,
    std::string_view mpd_content) {
    const std::string lower = ToLowerAscii(mpd_content);
    if (lower.find("<mpd") == std::string::npos) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "Content is not a valid MPEG-DASH MPD manifest."};
    }

    if (lower.find("<contentprotection") != std::string::npos ||
        lower.find("cenc:default_kid") != std::string::npos ||
        lower.find("widevine") != std::string::npos ||
        lower.find("playready") != std::string::npos) {
        return rdm::core::Error{
            rdm::core::ErrorCode::DrmProtected,
            "This DASH manifest declares DRM ContentProtection (e.g., Widevine/PlayReady/CENC). "
            "RDM does not bypass DRM or encrypted media protections."};
    }

    MediaInspectResult result;
    result.source_type = MediaSourceType::DashManifest;
    result.source_url = std::string(base_url);
    result.container_format = "mp4/dash";

    std::size_t search_pos = 0;
    int rep_counter = 0;

    while (true) {
        const std::size_t rep_start = mpd_content.find("<Representation", search_pos);
        if (rep_start == std::string_view::npos) {
            break;
        }
        const std::size_t tag_end = mpd_content.find('>', rep_start);
        if (tag_end == std::string_view::npos) {
            break;
        }
        const std::string_view rep_tag = mpd_content.substr(rep_start, tag_end - rep_start + 1);

        std::size_t rep_close = mpd_content.find("</Representation>", tag_end);
        if (rep_close == std::string_view::npos) {
            rep_close = mpd_content.size();
        }
        const std::string_view rep_body = mpd_content.substr(tag_end + 1, rep_close - tag_end - 1);

        MediaVariant var;
        var.id = ExtractXmlAttr(rep_tag, "id");
        if (var.id.empty()) {
            var.id = "dash-" + std::to_string(++rep_counter);
        }
        var.mime_type = ExtractXmlAttr(rep_tag, "mimeType");
        var.codecs = ExtractXmlAttr(rep_tag, "codecs");
        var.is_audio_only = ToLowerAscii(var.mime_type).starts_with("audio/");

        const std::string w_str = ExtractXmlAttr(rep_tag, "width");
        const std::string h_str = ExtractXmlAttr(rep_tag, "height");
        const std::string bw_str = ExtractXmlAttr(rep_tag, "bandwidth");
        if (!w_str.empty()) {
            (void)std::from_chars(w_str.data(), w_str.data() + w_str.size(), var.width);
        }
        if (!h_str.empty()) {
            (void)std::from_chars(h_str.data(), h_str.data() + h_str.size(), var.height);
        }
        if (!bw_str.empty()) {
            (void)std::from_chars(bw_str.data(), bw_str.data() + bw_str.size(), var.bandwidth_bps);
        }

        if (var.height > 0) {
            var.label = std::to_string(var.width) + "x" + std::to_string(var.height);
        } else if (var.is_audio_only) {
            var.label = "Audio (" + (var.codecs.empty() ? var.mime_type : var.codecs) + ")";
        } else {
            var.label = "DASH Stream " + var.id;
        }

        // Extract <BaseURL> if present inside <Representation>
        const std::size_t base_open = rep_body.find("<BaseURL>");
        const std::size_t base_close = rep_body.find("</BaseURL>");
        if (base_open != std::string_view::npos &&
            base_close != std::string_view::npos &&
            base_close > base_open + 9) {
            const std::string_view raw_ref =
                rep_body.substr(base_open + 9, base_close - (base_open + 9));
            const std::string resolved = HlsParser::ResolveRelativeUrl(base_url, raw_ref);
            if (auto valid = rdm::security::ValidateAndParseUrl(resolved); valid) {
                var.url = valid.Value().normalized_url;
                result.variants.push_back(std::move(var));
            }
        }

        // Extract <SegmentURL media="..."/> entries if present
        std::size_t seg_pos = 0;
        while (true) {
            const std::size_t seg_tag_start = rep_body.find("<SegmentURL", seg_pos);
            if (seg_tag_start == std::string_view::npos) {
                break;
            }
            const std::size_t seg_tag_end = rep_body.find('>', seg_tag_start);
            if (seg_tag_end == std::string_view::npos) {
                break;
            }
            const std::string_view seg_tag =
                rep_body.substr(seg_tag_start, seg_tag_end - seg_tag_start + 1);
            const std::string media_ref = ExtractXmlAttr(seg_tag, "media");
            if (!media_ref.empty()) {
                const std::string resolved = HlsParser::ResolveRelativeUrl(base_url, media_ref);
                if (auto valid = rdm::security::ValidateAndParseUrl(resolved); valid) {
                    var.segment_urls.push_back(valid.Value().normalized_url);
                }
            }
            seg_pos = seg_tag_end + 1;
        }

        if (var.url.empty() && !var.segment_urls.empty()) {
            var.url = var.segment_urls.front();
            result.variants.push_back(std::move(var));
        }

        search_pos = rep_close;
    }

    if (result.variants.empty()) {
        return rdm::core::Error{
            rdm::core::ErrorCode::InvalidArgument,
            "No direct BaseURL or SegmentURL representations found in DASH manifest."};
    }

    result.status_explanation =
        "Authorized unencrypted DASH manifest with " +
        std::to_string(result.variants.size()) + " representation(s).";
    return result;
}

}  // namespace rdm::media
