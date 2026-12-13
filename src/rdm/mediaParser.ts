import type { MediaInspectResult, MediaVariant } from './types';
import { validateAndParseUrl } from './urlValidator';

export type MediaParseResult =
  | { ok: true; value: MediaInspectResult }
  | { ok: false; code: 'DRM_PROTECTED' | 'INVALID_ARGUMENT'; error: string };

function extractHlsAttribute(line: string, key: string): string {
  const needle = `${key}=`;
  const pos = line.indexOf(needle);
  if (pos === -1) return '';
  let rest = line.slice(pos + needle.length);
  if (!rest) return '';
  if (rest.startsWith('"')) {
    rest = rest.slice(1);
    const endQ = rest.indexOf('"');
    return endQ !== -1 ? rest.slice(0, endQ) : rest;
  }
  const comma = rest.indexOf(',');
  return comma !== -1 ? rest.slice(0, comma) : rest;
}

function extractXmlAttr(tag: string, attrName: string): string {
  const needle = `${attrName}="`;
  const pos = tag.indexOf(needle);
  if (pos === -1) return '';
  const rest = tag.slice(pos + needle.length);
  const endQ = rest.indexOf('"');
  return endQ !== -1 ? rest.slice(0, endQ) : '';
}

export function resolveRelativeUrl(baseUrl: string, ref: string): string {
  const trimmed = ref.trim();
  if (!trimmed) return '';
  if (trimmed.includes('://')) return trimmed;

  const schemeEnd = baseUrl.indexOf('://');
  if (schemeEnd === -1) return trimmed;

  const pathStart = baseUrl.indexOf('/', schemeEnd + 3);
  const origin = pathStart !== -1 ? baseUrl.slice(0, pathStart) : baseUrl;

  if (trimmed.startsWith('/')) {
    return `${origin}${trimmed}`;
  }

  const qIdx = baseUrl.indexOf('?');
  const baseNoQuery = qIdx !== -1 ? baseUrl.slice(0, qIdx) : baseUrl;
  const lastSlash = baseNoQuery.lastIndexOf('/');
  if (lastSlash !== -1 && lastSlash >= schemeEnd + 3) {
    return `${baseNoQuery.slice(0, lastSlash + 1)}${trimmed}`;
  }
  return `${origin}/${trimmed}`;
}

export function parseHlsPlaylist(baseUrl: string, m3u8Content: string): MediaParseResult {
  if (!m3u8Content.includes('#EXTM3U')) {
    return {
      ok: false,
      code: 'INVALID_ARGUMENT',
      error: 'Content is not a valid #EXTM3U HLS playlist.',
    };
  }

  const result: MediaInspectResult = {
    sourceType: 'hls_playlist',
    sourceUrl: baseUrl,
    title: 'HLS Media Playlist',
    containerFormat: 'mpegts/hls',
    durationMs: 0,
    drmProtected: false,
    statusExplanation: '',
    variants: [],
  };

  const lines = m3u8Content.split(/\r?\n/);
  let isMaster = false;
  let nextIsStreamInf = false;
  let pendingVariant: MediaVariant | null = null;
  const defaultVariant: MediaVariant = {
    id: 'default',
    label: 'HLS Media Stream',
    url: baseUrl,
    mimeType: 'video/mp2t',
    codecs: '',
    width: 0,
    height: 0,
    bandwidthBps: 0,
    isAudioOnly: false,
    segmentUrls: [],
  };

  let totalDurationSec = 0;
  let variantCounter = 0;

  for (const rawLine of lines) {
    const trimmed = rawLine.trim();
    if (!trimmed) continue;

    if (trimmed.startsWith('#EXT-X-KEY:') || trimmed.startsWith('#EXT-X-SESSION-KEY:')) {
      const method = extractHlsAttribute(trimmed, 'METHOD').toLowerCase();
      if (method && method !== 'none') {
        return {
          ok: false,
          code: 'DRM_PROTECTED',
          error: `This HLS stream uses encrypted keys (${method}). RDM respects copyright and DRM protections and will not bypass encrypted streams.`,
        };
      }
      continue;
    }

    if (trimmed.startsWith('#EXTINF:')) {
      const durPart = trimmed.slice(8).split(',')[0];
      const dur = Number.parseFloat(durPart);
      if (Number.isFinite(dur) && dur > 0) {
        totalDurationSec += dur;
      }
      continue;
    }

    if (trimmed.startsWith('#EXT-X-STREAM-INF:')) {
      isMaster = true;
      nextIsStreamInf = true;
      variantCounter++;
      const codecs = extractHlsAttribute(trimmed, 'CODECS');
      const bwStr = extractHlsAttribute(trimmed, 'BANDWIDTH');
      const resStr = extractHlsAttribute(trimmed, 'RESOLUTION');
      let width = 0;
      let height = 0;
      const xPos = resStr.toLowerCase().indexOf('x');
      if (xPos !== -1) {
        width = Number.parseInt(resStr.slice(0, xPos), 10) || 0;
        height = Number.parseInt(resStr.slice(xPos + 1), 10) || 0;
      }
      const bandwidthBps = Number.parseInt(bwStr, 10) || 0;
      pendingVariant = {
        id: `hls-${variantCounter}`,
        label: height > 0 ? `${width}x${height}` : `HLS Variant ${variantCounter}`,
        url: '',
        mimeType: 'application/vnd.apple.mpegurl',
        codecs,
        width,
        height,
        bandwidthBps,
        isAudioOnly: false,
        segmentUrls: [],
      };
      continue;
    }

    if (trimmed.startsWith('#')) {
      continue;
    }

    const resolved = resolveRelativeUrl(baseUrl, trimmed);
    const valid = validateAndParseUrl(resolved);
    if (!valid.ok) continue;

    if (nextIsStreamInf && pendingVariant) {
      pendingVariant.url = valid.value.normalizedUrl;
      result.variants.push(pendingVariant);
      pendingVariant = null;
      nextIsStreamInf = false;
    } else if (!isMaster) {
      defaultVariant.segmentUrls.push(valid.value.normalizedUrl);
    }
  }

  if (!isMaster && defaultVariant.segmentUrls.length > 0) {
    result.durationMs = Math.round(totalDurationSec * 1000);
    result.variants.push(defaultVariant);
  }

  if (result.variants.length === 0) {
    return {
      ok: false,
      code: 'INVALID_ARGUMENT',
      error: 'No downloadable media variants or segments found in HLS playlist.',
    };
  }

  result.statusExplanation = `Authorized unencrypted HLS playlist with ${result.variants.length} stream option(s).`;
  return { ok: true, value: result };
}

export function parseDashManifest(baseUrl: string, mpdContent: string): MediaParseResult {
  const lower = mpdContent.toLowerCase();
  if (!lower.includes('<mpd')) {
    return {
      ok: false,
      code: 'INVALID_ARGUMENT',
      error: 'Content is not a valid MPEG-DASH MPD manifest.',
    };
  }

  if (
    lower.includes('<contentprotection') ||
    lower.includes('cenc:default_kid') ||
    lower.includes('widevine') ||
    lower.includes('playready')
  ) {
    return {
      ok: false,
      code: 'DRM_PROTECTED',
      error:
        'This DASH manifest declares DRM ContentProtection (e.g., Widevine/PlayReady/CENC). RDM does not bypass DRM or encrypted media protections.',
    };
  }

  const result: MediaInspectResult = {
    sourceType: 'dash_manifest',
    sourceUrl: baseUrl,
    title: 'MPEG-DASH Manifest',
    containerFormat: 'mp4/dash',
    durationMs: 0,
    drmProtected: false,
    statusExplanation: '',
    variants: [],
  };

  let searchPos = 0;
  let repCounter = 0;

  while (true) {
    const repStart = mpdContent.indexOf('<Representation', searchPos);
    if (repStart === -1) break;
    const tagEnd = mpdContent.indexOf('>', repStart);
    if (tagEnd === -1) break;

    const repTag = mpdContent.slice(repStart, tagEnd + 1);
    let repClose = mpdContent.indexOf('</Representation>', tagEnd);
    if (repClose === -1) repClose = mpdContent.length;
    const repBody = mpdContent.slice(tagEnd + 1, repClose);

    const id = extractXmlAttr(repTag, 'id') || `dash-${++repCounter}`;
    const mimeType = extractXmlAttr(repTag, 'mimeType');
    const codecs = extractXmlAttr(repTag, 'codecs');
    const width = Number.parseInt(extractXmlAttr(repTag, 'width'), 10) || 0;
    const height = Number.parseInt(extractXmlAttr(repTag, 'height'), 10) || 0;
    const bandwidthBps = Number.parseInt(extractXmlAttr(repTag, 'bandwidth'), 10) || 0;
    const isAudioOnly = mimeType.toLowerCase().startsWith('audio/');

    const label =
      height > 0
        ? `${width}x${height}`
        : isAudioOnly
        ? `Audio (${codecs || mimeType})`
        : `DASH Stream ${id}`;

    const variant: MediaVariant = {
      id,
      label,
      url: '',
      mimeType,
      codecs,
      width,
      height,
      bandwidthBps,
      isAudioOnly,
      segmentUrls: [],
    };

    const baseOpen = repBody.indexOf('<BaseURL>');
    const baseClose = repBody.indexOf('</BaseURL>');
    if (baseOpen !== -1 && baseClose !== -1 && baseClose > baseOpen + 9) {
      const rawRef = repBody.slice(baseOpen + 9, baseClose);
      const resolved = resolveRelativeUrl(baseUrl, rawRef);
      const valid = validateAndParseUrl(resolved);
      if (valid.ok) {
        variant.url = valid.value.normalizedUrl;
      }
    }

    let segPos = 0;
    while (true) {
      const segStart = repBody.indexOf('<SegmentURL', segPos);
      if (segStart === -1) break;
      const segEnd = repBody.indexOf('>', segStart);
      if (segEnd === -1) break;
      const segTag = repBody.slice(segStart, segEnd + 1);
      const mediaRef = extractXmlAttr(segTag, 'media');
      if (mediaRef) {
        const resolved = resolveRelativeUrl(baseUrl, mediaRef);
        const valid = validateAndParseUrl(resolved);
        if (valid.ok) {
          variant.segmentUrls.push(valid.value.normalizedUrl);
        }
      }
      segPos = segEnd + 1;
    }

    if (!variant.url && variant.segmentUrls.length > 0) {
      variant.url = variant.segmentUrls[0];
    }

    if (variant.url) {
      result.variants.push(variant);
    }

    searchPos = repClose;
  }

  if (result.variants.length === 0) {
    return {
      ok: false,
      code: 'INVALID_ARGUMENT',
      error: 'No direct BaseURL or SegmentURL representations found in DASH manifest.',
    };
  }

  result.statusExplanation = `Authorized unencrypted DASH manifest with ${result.variants.length} representation(s).`;
  return { ok: true, value: result };
}

export function inspectMediaContent(baseUrl: string, content: string): MediaParseResult {
  const trimmed = content.trim();
  if (trimmed.includes('#EXTM3U')) {
    return parseHlsPlaylist(baseUrl, trimmed);
  }
  if (trimmed.toLowerCase().includes('<mpd')) {
    return parseDashManifest(baseUrl, trimmed);
  }
  return {
    ok: false,
    code: 'INVALID_ARGUMENT',
    error: 'Unrecognized manifest format. Provide a valid HLS (.m3u8) or MPEG-DASH (.mpd) manifest.',
  };
}
