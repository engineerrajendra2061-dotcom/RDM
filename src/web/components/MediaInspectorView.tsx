import React, { useState } from 'react';
import { Download, Loader2, ShieldAlert, ShieldCheck, Search } from 'lucide-react';
import type { MediaInspectResult, MediaVariant } from '../../rdm/types';
import { formatBitrate, formatDurationMs } from '../../rdm/formatting';
import { createDownload, inspectMedia } from '../api';

interface MediaInspectorViewProps {
  onQueuedVariant: (message: string) => void;
}

const SAMPLE_MANIFESTS: Array<{
  id: string;
  label: string;
  url: string;
  content: string;
}> = [
  {
    id: 'hls-master',
    label: 'Unencrypted HLS Master (.m3u8)',
    url: 'https://media.example.org/open-conference/master.m3u8',
    content: `#EXTM3U
#EXT-X-VERSION:3
#EXT-X-STREAM-INF:BANDWIDTH=1200000,RESOLUTION=854x480,CODECS="avc1.4d401e,mp4a.40.2"
480p/index.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=2800000,RESOLUTION=1280x720,CODECS="avc1.4d401f,mp4a.40.2"
720p/index.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=5800000,RESOLUTION=1920x1080,CODECS="avc1.640028,mp4a.40.2"
1080p/index.m3u8`,
  },
  {
    id: 'dash-open',
    label: 'Unencrypted MPEG-DASH (.mpd)',
    url: 'https://cdn.example.org/films/open-reel/manifest.mpd',
    content: `<?xml version="1.0" encoding="UTF-8"?>
<MPD type="static" mediaPresentationDuration="PT3M42S">
  <Period>
    <AdaptationSet mimeType="video/mp4">
      <Representation id="v720" mimeType="video/mp4" codecs="avc1.4d401f" width="1280" height="720" bandwidth="2400000">
        <BaseURL>video-720p.mp4</BaseURL>
      </Representation>
      <Representation id="v1080" mimeType="video/mp4" codecs="avc1.640028" width="1920" height="1080" bandwidth="5100000">
        <BaseURL>video-1080p.mp4</BaseURL>
      </Representation>
    </AdaptationSet>
    <AdaptationSet mimeType="audio/mp4">
      <Representation id="a128" mimeType="audio/mp4" codecs="mp4a.40.2" bandwidth="128000">
        <BaseURL>audio-en-128k.m4a</BaseURL>
      </Representation>
    </AdaptationSet>
  </Period>
</MPD>`,
  },
  {
    id: 'hls-drm',
    label: 'Encrypted HLS (AES-128 DRM)',
    url: 'https://protected.example.org/stream/index.m3u8',
    content: `#EXTM3U
#EXT-X-TARGETDURATION:6
#EXT-X-KEY:METHOD=AES-128,URI="https://keys.example.org/license.key"
#EXTINF:6.0,
seg-001.ts
#EXTINF:6.0,
seg-002.ts`,
  },
  {
    id: 'dash-drm',
    label: 'Protected DASH (Widevine CENC)',
    url: 'https://protected.example.org/dash/manifest.mpd',
    content: `<MPD type="static">
  <Period>
    <AdaptationSet mimeType="video/mp4">
      <ContentProtection schemeIdUri="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed" value="Widevine"/>
      <Representation id="v1080" mimeType="video/mp4" width="1920" height="1080" bandwidth="5000000">
        <BaseURL>encrypted-1080p.mp4</BaseURL>
      </Representation>
    </AdaptationSet>
  </Period>
</MPD>`,
  },
];

export const MediaInspectorView: React.FC<MediaInspectorViewProps> = ({ onQueuedVariant }) => {
  const [url, setUrl] = useState(SAMPLE_MANIFESTS[0].url);
  const [manifestText, setManifestText] = useState(SAMPLE_MANIFESTS[0].content);
  const [loading, setLoading] = useState(false);
  const [result, setResult] = useState<MediaInspectResult | null>(null);
  const [errorMsg, setErrorMsg] = useState('');
  const [isDrmError, setIsDrmError] = useState(false);

  const runInspect = async (targetUrl = url, targetContent = manifestText) => {
    setLoading(true);
    setErrorMsg('');
    setIsDrmError(false);
    setResult(null);
    try {
      const inspected = await inspectMedia(targetUrl, targetContent);
      if (inspected.drmProtected) {
        setErrorMsg(inspected.statusExplanation);
        setIsDrmError(true);
      } else {
        setResult(inspected);
      }
    } catch (err) {
      const msg = err instanceof Error ? err.message : 'Failed to inspect media manifest.';
      setErrorMsg(msg);
      setIsDrmError(msg.toLowerCase().includes('drm') || msg.toLowerCase().includes('encrypted'));
    } finally {
      setLoading(false);
    }
  };

  const handleLoadSample = (sample: (typeof SAMPLE_MANIFESTS)[number]) => {
    setUrl(sample.url);
    setManifestText(sample.content);
    void runInspect(sample.url, sample.content);
  };

  const handleQueueVariant = async (variant: MediaVariant) => {
    try {
      const item = await createDownload({
        url: variant.url,
        mimeType: variant.mimeType,
        startImmediately: false,
      });
      onQueuedVariant(`Queued media variant ${variant.label} (${item.filename})`);
    } catch (err) {
      setErrorMsg(err instanceof Error ? err.message : 'Unable to queue variant.');
    }
  };

  return (
    <div className="space-y-6">
      <div className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <div className="flex flex-wrap items-start justify-between gap-4">
          <div>
            <h2 className="text-base font-semibold text-slate-900 dark:text-slate-100">
              HLS &amp; MPEG-DASH Media Inspector
            </h2>
            <p className="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Inspect authorized unencrypted M3U8 playlists and DASH MPD manifests. DRM-protected and encrypted streams are automatically rejected.
            </p>
          </div>
        </div>

        {/* Sample loaders */}
        <div className="mt-4 flex flex-wrap gap-2">
          {SAMPLE_MANIFESTS.map((sample) => (
            <button
              key={sample.id}
              type="button"
              onClick={() => handleLoadSample(sample)}
              className="rounded-md border border-slate-200 bg-slate-50 px-3 py-1.5 text-xs font-medium text-slate-700 hover:border-blue-500/50 hover:bg-slate-100 dark:border-slate-700 dark:bg-slate-800/70 dark:text-slate-200 dark:hover:bg-slate-800 transition-colors whitespace-nowrap"
            >
              {sample.label}
            </button>
          ))}
        </div>

        <form
          onSubmit={(e) => {
            e.preventDefault();
            void runInspect();
          }}
          className="mt-4 space-y-4"
        >
          <div>
            <label
              htmlFor="media-url-input"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Manifest Base URL
            </label>
            <div className="mt-1.5 flex gap-2">
              <input
                id="media-url-input"
                type="url"
                value={url}
                onChange={(e) => setUrl(e.target.value)}
                placeholder="https://example.org/video/master.m3u8"
                className="flex-1 rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
              />
              <button
                type="submit"
                disabled={loading}
                className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700 disabled:opacity-50 whitespace-nowrap shrink-0"
              >
                {loading ? <Loader2 className="h-3.5 w-3.5 animate-spin" /> : <Search className="h-3.5 w-3.5" />}
                Inspect Manifest
              </button>
            </div>
          </div>

          <div>
            <label
              htmlFor="media-manifest-textarea"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Manifest Content (optional — leave empty to fetch directly from URL)
            </label>
            <textarea
              id="media-manifest-textarea"
              rows={6}
              value={manifestText}
              onChange={(e) => setManifestText(e.target.value)}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white p-3 font-mono text-xs text-slate-900 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>
        </form>
      </div>

      {/* DRM / Parse Error */}
      {errorMsg && (
        <div
          role="alert"
          className={`flex items-start gap-3 rounded-lg border p-4 text-sm ${
            isDrmError
              ? 'border-amber-300 bg-amber-50 text-amber-900 dark:border-amber-800 dark:bg-amber-950/40 dark:text-amber-200'
              : 'border-red-200 bg-red-50 text-red-800 dark:border-red-900/60 dark:bg-red-950/40 dark:text-red-300'
          }`}
        >
          <ShieldAlert className="mt-0.5 h-5 w-5 shrink-0" />
          <div>
            <div className="font-semibold">
              {isDrmError ? 'DRM / Encrypted Stream Rejected' : 'Manifest Inspection Failed'}
            </div>
            <p className="mt-1 text-xs opacity-90">{errorMsg}</p>
          </div>
        </div>
      )}

      {/* Parsed Variants */}
      {result && (
        <div className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
          <div className="flex flex-wrap items-center justify-between gap-3 border-b border-slate-200 pb-4 dark:border-slate-800">
            <div className="flex items-center gap-2 text-emerald-700 dark:text-emerald-400">
              <ShieldCheck className="h-4 w-4 shrink-0" />
              <span className="text-sm font-semibold">{result.statusExplanation}</span>
            </div>
            <div className="flex items-center gap-2 font-mono text-xs text-slate-500 dark:text-slate-400">
              <span>{result.containerFormat}</span>
              {result.durationMs > 0 && (
                <>
                  <span aria-hidden="true">·</span>
                  <span>Duration {formatDurationMs(result.durationMs)}</span>
                </>
              )}
            </div>
          </div>

          <div className="mt-4 overflow-x-auto">
            <table className="w-full text-left text-xs">
              <thead>
                <tr className="border-b border-slate-200 text-slate-500 dark:border-slate-800 dark:text-slate-400">
                  <th className="py-2 pr-3 font-medium">Variant</th>
                  <th className="px-3 py-2 font-medium">Codecs / MIME</th>
                  <th className="px-3 py-2 text-right font-medium">Bitrate</th>
                  <th className="px-3 py-2 font-medium">Resolved URL</th>
                  <th className="py-2 pl-3 text-right font-medium">Action</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-slate-100 dark:divide-slate-800/80">
                {result.variants.map((variant) => (
                  <tr key={variant.id} className="text-slate-700 dark:text-slate-300">
                    <td className="py-2.5 pr-3 font-semibold text-slate-900 dark:text-slate-100 whitespace-nowrap">
                      {variant.label}
                    </td>
                    <td className="px-3 py-2.5 font-mono text-slate-500 dark:text-slate-400">
                      {variant.codecs || variant.mimeType || '—'}
                    </td>
                    <td className="px-3 py-2.5 text-right font-mono tabular-nums whitespace-nowrap">
                      {formatBitrate(variant.bandwidthBps)}
                    </td>
                    <td className="px-3 py-2.5 font-mono text-slate-500 dark:text-slate-400 max-w-[300px] truncate">
                      {variant.url}
                    </td>
                    <td className="py-2.5 pl-3 text-right whitespace-nowrap">
                      <button
                        type="button"
                        onClick={() => handleQueueVariant(variant)}
                        className="inline-flex items-center gap-1.5 rounded-md border border-slate-300 bg-white px-2.5 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200 dark:hover:bg-slate-700"
                      >
                        <Download className="h-3.5 w-3.5" />
                        Queue Variant
                      </button>
                    </td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>
      )}
    </div>
  );
};
