import React, { useEffect, useState } from 'react';
import { FileDown, GitFork, ShieldCheck, ShieldAlert, X } from 'lucide-react';
import type { DownloadItem } from '../../rdm/types';
import { formatBytes, formatSpeed } from '../../rdm/formatting';
import { segmentBytesDownloaded, segmentTotalRangeBytes } from '../../rdm/segmentPlanner';

interface SegmentInspectorProps {
  item: DownloadItem;
  onClose: () => void;
  onSplitSegment: (id: string) => void;
  onUpdateDownload: (id: string, patch: { priority?: number; speedLimitBps?: number }) => void;
}

export const SegmentInspector: React.FC<SegmentInspectorProps> = ({
  item,
  onClose,
  onSplitSegment,
  onUpdateDownload,
}) => {
  const [limitKibInput, setLimitKibInput] = useState(
    String(Math.round((item.speedLimitBps || 0) / 1024))
  );

  useEffect(() => {
    setLimitKibInput(String(Math.round((item.speedLimitBps || 0) / 1024)));
  }, [item.id, item.speedLimitBps]);

  const canSplit =
    item.supportsRanges &&
    item.status !== 'completed' &&
    item.segments.some((s) => {
      if (s.state !== 'downloading' && s.state !== 'pending') return false;
      return s.endOffset - s.currentOffset + 1 >= 512 * 1024;
    });

  return (
    <section
      aria-label="Download details and segment map"
      className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]"
    >
      <div className="flex flex-wrap items-start justify-between gap-4 border-b border-slate-200 pb-4 dark:border-slate-800">
        <div className="min-w-0 flex-1">
          <h2 className="truncate text-sm font-semibold text-slate-900 dark:text-slate-100">
            {item.filename}
          </h2>
          <p className="mt-1 truncate font-mono text-xs text-slate-500 dark:text-slate-400">
            {item.effectiveUrl || item.url}
          </p>
        </div>

        <div className="flex items-center gap-2 shrink-0">
          {canSplit && (
            <button
              type="button"
              onClick={() => onSplitSegment(item.id)}
              className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-slate-50 px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200 dark:hover:bg-slate-700 transition-colors whitespace-nowrap"
            >
              <GitFork className="h-3.5 w-3.5" />
              Split Largest Segment
            </button>
          )}
          {item.status === 'completed' && item.hasLocalFile && (
            <a
              href={`/api/downloads/${encodeURIComponent(item.id)}/file`}
              download={item.filename}
              className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-3 py-1.5 text-xs font-medium text-white hover:bg-blue-700 transition-colors whitespace-nowrap"
            >
              <FileDown className="h-3.5 w-3.5" />
              Save File
            </a>
          )}
          <button
            type="button"
            onClick={onClose}
            aria-label="Close details panel"
            className="rounded-md p-1.5 text-slate-500 hover:bg-slate-100 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800 dark:hover:text-slate-100"
          >
            <X className="h-4 w-4" />
          </button>
        </div>
      </div>

      {/* Metadata grid */}
      <div className="mt-4 grid grid-cols-1 gap-x-8 gap-y-3 text-xs sm:grid-cols-2 lg:grid-cols-4">
        <div>
          <div className="text-slate-500 dark:text-slate-400">Destination</div>
          <div className="mt-0.5 truncate font-mono text-slate-900 dark:text-slate-200">
            {item.destinationDir}
          </div>
        </div>
        <div>
          <div className="text-slate-500 dark:text-slate-400">Transfer Mode</div>
          <div className="mt-0.5 text-slate-900 dark:text-slate-200">
            {item.supportsRanges
              ? `HTTP Range (${item.segments.length} segments · max ${item.maxConnections} conn)`
              : 'Single-stream fallback'}
          </div>
        </div>
        <div>
          <div className="text-slate-500 dark:text-slate-400">MIME / ETag</div>
          <div className="mt-0.5 truncate font-mono text-slate-900 dark:text-slate-200">
            {item.mimeType || 'application/octet-stream'}
            {item.etag ? ` · ${item.etag}` : ''}
          </div>
        </div>
        <div>
          <div className="text-slate-500 dark:text-slate-400">SHA-256 Integrity</div>
          <div className="mt-0.5 flex items-center gap-1.5 font-mono text-slate-900 dark:text-slate-200">
            {item.sha256Verified === 'matched' ? (
              <>
                <ShieldCheck className="h-3.5 w-3.5 shrink-0 text-emerald-600 dark:text-emerald-400" />
                <span className="truncate text-emerald-700 dark:text-emerald-400">
                  {item.actualSha256.slice(0, 18)}…
                </span>
              </>
            ) : item.sha256Verified === 'mismatch' ? (
              <>
                <ShieldAlert className="h-3.5 w-3.5 shrink-0 text-red-600 dark:text-red-400" />
                <span className="text-red-600 dark:text-red-400">Checksum mismatch</span>
              </>
            ) : item.actualSha256 ? (
              <span className="truncate">{item.actualSha256.slice(0, 18)}…</span>
            ) : item.expectedSha256 ? (
              <span className="truncate text-slate-500 dark:text-slate-400">
                Expected {item.expectedSha256.slice(0, 14)}…
              </span>
            ) : (
              <span className="text-slate-500 dark:text-slate-400">Pending completion</span>
            )}
          </div>
        </div>
      </div>

      {/* Priority & Per-Download Bandwidth Cap */}
      <div className="mt-4 flex flex-wrap items-center gap-4 border-t border-slate-200 pt-4 text-xs dark:border-slate-800">
        <div className="flex items-center gap-2">
          <label
            htmlFor="inspector-priority"
            className="text-slate-500 dark:text-slate-400"
          >
            Queue Priority
          </label>
          <select
            id="inspector-priority"
            value={item.priority}
            onChange={(e) =>
              onUpdateDownload(item.id, { priority: Number.parseInt(e.target.value, 10) })
            }
            className="rounded-md border border-slate-300 bg-white px-2.5 py-1 text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
          >
            <option value={1}>High</option>
            <option value={0}>Normal</option>
            <option value={-1}>Low</option>
          </select>
        </div>

        <div className="flex items-center gap-2">
          <label
            htmlFor="inspector-speed-limit"
            className="text-slate-500 dark:text-slate-400"
          >
            Speed Limit (KiB/s)
          </label>
          <input
            id="inspector-speed-limit"
            type="number"
            min={0}
            value={limitKibInput}
            onChange={(e) => setLimitKibInput(e.target.value)}
            onBlur={() => {
              const kib = Math.max(0, Number.parseInt(limitKibInput, 10) || 0);
              onUpdateDownload(item.id, { speedLimitBps: kib * 1024 });
            }}
            className="w-24 rounded-md border border-slate-300 bg-white px-2.5 py-1 font-mono text-xs tabular-nums text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
          />
          <button
            type="button"
            onClick={() => {
              const kib = Math.max(0, Number.parseInt(limitKibInput, 10) || 0);
              onUpdateDownload(item.id, { speedLimitBps: kib * 1024 });
            }}
            className="rounded-md border border-slate-300 px-2.5 py-1 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
          >
            Apply
          </button>
        </div>
      </div>

      {/* Multi-Connection Segment Bar Map */}
      <div className="mt-5">
        <div className="flex items-center justify-between text-xs mb-2">
          <span className="font-medium text-slate-700 dark:text-slate-300">
            Multi-Connection Segment Map ({item.segments.length})
          </span>
          <span className="font-mono tabular-nums text-slate-500 dark:text-slate-400">
            {formatBytes(item.downloadedBytes)} / {item.totalBytes >= 0 ? formatBytes(item.totalBytes) : 'Unknown'}
          </span>
        </div>

        {item.segments.length > 0 ? (
          <>
            <div className="flex h-3 w-full gap-0.5 overflow-hidden rounded bg-slate-100 p-0.5 dark:bg-slate-900">
              {item.segments.map((seg) => {
                const segTotal = Math.max(1, segmentTotalRangeBytes(seg));
                const segDone = segmentBytesDownloaded(seg);
                const segPct = Math.min(100, (segDone / segTotal) * 100);
                const weight = item.totalBytes > 0 ? (segTotal / item.totalBytes) * 100 : 100 / item.segments.length;
                return (
                  <div
                    key={seg.index}
                    style={{ width: `${Math.max(weight, 2)}%` }}
                    title={`Segment #${seg.index}: ${segPct.toFixed(0)}% (${seg.state})`}
                    className="relative h-full overflow-hidden rounded-[2px] bg-slate-200 dark:bg-slate-800"
                  >
                    <div
                      className={`h-full transition-all duration-200 ${
                        seg.state === 'completed'
                          ? 'bg-emerald-500'
                          : seg.state === 'failed'
                          ? 'bg-red-500'
                          : seg.state === 'downloading'
                          ? 'bg-blue-500'
                          : 'bg-amber-500/80'
                      }`}
                      style={{ width: `${segPct}%` }}
                    />
                  </div>
                );
              })}
            </div>

            <div className="mt-3 overflow-x-auto">
              <table className="w-full text-left text-xs">
                <thead>
                  <tr className="border-b border-slate-200 text-slate-500 dark:border-slate-800 dark:text-slate-400">
                    <th className="py-1.5 pr-3 font-medium">Segment</th>
                    <th className="py-1.5 px-3 font-medium">Byte Range</th>
                    <th className="py-1.5 px-3 text-right font-medium">Downloaded</th>
                    <th className="py-1.5 px-3 text-right font-medium">Progress</th>
                    <th className="py-1.5 px-3 text-right font-medium">Speed</th>
                    <th className="py-1.5 pl-3 text-right font-medium">State</th>
                  </tr>
                </thead>
                <tbody className="divide-y divide-slate-100 font-mono tabular-nums dark:divide-slate-800/60">
                  {item.segments.map((seg) => {
                    const segTotal = segmentTotalRangeBytes(seg);
                    const segDone = segmentBytesDownloaded(seg);
                    const segPct = segTotal > 0 ? Math.min(100, (segDone / segTotal) * 100) : 0;
                    return (
                      <tr key={seg.index} className="text-slate-700 dark:text-slate-300">
                        <td className="py-1.5 pr-3">#{seg.index + 1}</td>
                        <td className="py-1.5 px-3 text-slate-500 dark:text-slate-400">
                          {seg.startOffset.toLocaleString()} – {seg.endOffset.toLocaleString()}
                        </td>
                        <td className="py-1.5 px-3 text-right">
                          {formatBytes(segDone)} / {formatBytes(segTotal)}
                        </td>
                        <td className="py-1.5 px-3 text-right">{segPct.toFixed(1)}%</td>
                        <td className="py-1.5 px-3 text-right">
                          {seg.state === 'downloading' && seg.speedBps ? formatSpeed(seg.speedBps) : '—'}
                        </td>
                        <td className="py-1.5 pl-3 text-right font-sans capitalize">
                          <span
                            className={
                              seg.state === 'completed'
                                ? 'text-emerald-600 dark:text-emerald-400'
                                : seg.state === 'downloading'
                                ? 'text-blue-600 dark:text-blue-400'
                                : seg.state === 'failed'
                                ? 'text-red-600 dark:text-red-400'
                                : 'text-slate-500 dark:text-slate-400'
                            }
                          >
                            {seg.state}
                          </span>
                        </td>
                      </tr>
                    );
                  })}
                </tbody>
              </table>
            </div>
          </>
        ) : (
          <p className="text-xs text-slate-500 dark:text-slate-400">
            Segment plan will be computed once the URL is probed.
          </p>
        )}
      </div>
    </section>
  );
};
