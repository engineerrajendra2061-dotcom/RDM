import React from 'react';
import {
  AlertCircle,
  CheckCircle2,
  Clock,
  Download,
  FileDown,
  Pause,
  Play,
  RotateCcw,
  ShieldCheck,
  Trash2,
} from 'lucide-react';
import type { DownloadItem, DownloadStatus } from '../../rdm/types';
import { formatBytes, formatEta, formatSpeed } from '../../rdm/formatting';

interface DownloadTableProps {
  downloads: DownloadItem[];
  selectedId: string | null;
  onSelect: (id: string) => void;
  onPause: (id: string) => void;
  onResume: (id: string) => void;
  onRetry: (id: string) => void;
  onDelete: (id: string) => void;
  onAddFirst: () => void;
}

const STATUS_META: Record<
  DownloadStatus,
  { label: string; colorClass: string; icon: React.FC<{ className?: string }> }
> = {
  downloading: {
    label: 'Downloading',
    colorClass: 'text-blue-600 dark:text-blue-400',
    icon: Download,
  },
  probing: {
    label: 'Probing',
    colorClass: 'text-blue-600 dark:text-blue-400',
    icon: Clock,
  },
  verifying: {
    label: 'Verifying SHA-256',
    colorClass: 'text-amber-600 dark:text-amber-400',
    icon: ShieldCheck,
  },
  completed: {
    label: 'Completed',
    colorClass: 'text-emerald-600 dark:text-emerald-400',
    icon: CheckCircle2,
  },
  queued: {
    label: 'Queued',
    colorClass: 'text-slate-600 dark:text-slate-400',
    icon: Clock,
  },
  paused: {
    label: 'Paused',
    colorClass: 'text-amber-600 dark:text-amber-400',
    icon: Pause,
  },
  failed: {
    label: 'Failed',
    colorClass: 'text-red-600 dark:text-red-400',
    icon: AlertCircle,
  },
  cancelled: {
    label: 'Cancelled',
    colorClass: 'text-slate-500 dark:text-slate-500',
    icon: AlertCircle,
  },
};

export const DownloadTable: React.FC<DownloadTableProps> = ({
  downloads,
  selectedId,
  onSelect,
  onPause,
  onResume,
  onRetry,
  onDelete,
  onAddFirst,
}) => {
  if (downloads.length === 0) {
    return (
      <div className="flex flex-col items-center justify-center rounded-lg border border-slate-200 bg-white px-6 py-16 text-center dark:border-slate-800 dark:bg-[#0F172A]">
        <Download className="h-8 w-8 text-slate-400 dark:text-slate-500" />
        <h3 className="mt-3 text-base font-semibold text-slate-900 dark:text-slate-100">
          No downloads match this view
        </h3>
        <p className="mt-1 max-w-md text-sm text-slate-500 dark:text-slate-400">
          Add an HTTP/HTTPS URL or select a built-in segmented test archive to start a multi-connection transfer.
        </p>
        <button
          type="button"
          onClick={onAddFirst}
          className="mt-5 rounded-md bg-blue-600 px-4 py-2 text-sm font-medium text-white hover:bg-blue-700 transition-colors"
        >
          Add Download
        </button>
      </div>
    );
  }

  return (
    <div className="rounded-lg border border-slate-200 bg-white dark:border-slate-800 dark:bg-[#0F172A] overflow-hidden">
      {/* Mobile stacked rows (<768px) */}
      <div className="divide-y divide-slate-200/80 dark:divide-slate-800/80 md:hidden">
        {downloads.map((item) => {
          const pct =
            item.totalBytes > 0
              ? Math.min(100, (item.downloadedBytes / item.totalBytes) * 100)
              : item.status === 'completed'
              ? 100
              : 0;
          const meta = STATUS_META[item.status];
          const StatusIcon = meta.icon;
          const isSelected = selectedId === item.id;
          const isActive =
            item.status === 'downloading' || item.status === 'probing' || item.status === 'verifying';

          return (
            <div
              key={item.id}
              onClick={() => onSelect(item.id)}
              className={`p-4 cursor-pointer transition-colors ${
                isSelected ? 'bg-blue-50/70 dark:bg-blue-950/30' : ''
              }`}
            >
              <div className="flex items-start justify-between gap-2">
                <div className="min-w-0 flex-1">
                  <div className="truncate text-sm font-semibold text-slate-900 dark:text-slate-100">
                    {item.filename}
                  </div>
                  <div className="mt-0.5 flex flex-wrap items-center gap-1.5 text-xs text-slate-500 dark:text-slate-400">
                    <span>{item.category}</span>
                    <span aria-hidden="true">·</span>
                    <span className="font-mono tabular-nums">
                      {item.segments.length > 1 ? `${item.segments.length} seg` : '1 stream'}
                    </span>
                    <span aria-hidden="true">·</span>
                    <span className="font-mono tabular-nums">
                      {item.totalBytes >= 0 ? formatBytes(item.totalBytes) : formatBytes(item.downloadedBytes)}
                    </span>
                  </div>
                </div>
                <div
                  className="flex items-center gap-1 shrink-0"
                  onClick={(e) => e.stopPropagation()}
                >
                  {(item.status === 'downloading' || item.status === 'probing' || item.status === 'queued') && (
                    <button
                      type="button"
                      onClick={() => onPause(item.id)}
                      aria-label={`Pause ${item.filename}`}
                      className="rounded p-2 text-slate-600 hover:bg-slate-200/70 dark:text-slate-400 dark:hover:bg-slate-800"
                    >
                      <Pause className="h-4 w-4" />
                    </button>
                  )}
                  {(item.status === 'paused' || item.status === 'queued') && (
                    <button
                      type="button"
                      onClick={() => onResume(item.id)}
                      aria-label={`Resume ${item.filename}`}
                      className="rounded p-2 text-blue-600 hover:bg-blue-50 dark:text-blue-400 dark:hover:bg-blue-950/60"
                    >
                      <Play className="h-4 w-4" />
                    </button>
                  )}
                  {(item.status === 'failed' || item.status === 'cancelled') && (
                    <button
                      type="button"
                      onClick={() => onRetry(item.id)}
                      aria-label={`Retry ${item.filename}`}
                      className="rounded p-2 text-blue-600 hover:bg-blue-50 dark:text-blue-400 dark:hover:bg-blue-950/60"
                    >
                      <RotateCcw className="h-4 w-4" />
                    </button>
                  )}
                  {item.status === 'completed' && item.hasLocalFile && (
                    <a
                      href={`/api/downloads/${encodeURIComponent(item.id)}/file`}
                      download={item.filename}
                      aria-label={`Save ${item.filename}`}
                      className="rounded p-2 text-emerald-600 hover:bg-emerald-50 dark:text-emerald-400 dark:hover:bg-emerald-950/60"
                    >
                      <FileDown className="h-4 w-4" />
                    </a>
                  )}
                  <button
                    type="button"
                    onClick={() => onDelete(item.id)}
                    aria-label={`Delete ${item.filename}`}
                    className="rounded p-2 text-slate-500 hover:bg-red-50 hover:text-red-600 dark:text-slate-400 dark:hover:bg-red-950/50 dark:hover:text-red-400"
                  >
                    <Trash2 className="h-4 w-4" />
                  </button>
                </div>
              </div>

              <div className="mt-3">
                <div className="mb-1 flex items-center justify-between text-xs">
                  <span className={`inline-flex items-center gap-1 font-medium ${meta.colorClass}`}>
                    <StatusIcon className="h-3.5 w-3.5 shrink-0" />
                    <span>{meta.label}</span>
                  </span>
                  <span className="font-mono tabular-nums text-slate-600 dark:text-slate-300">
                    {pct.toFixed(1)}% {isActive ? `· ${formatSpeed(item.speedBps)}` : ''}
                  </span>
                </div>
                <div className="h-1.5 w-full overflow-hidden rounded-full bg-slate-200 dark:bg-slate-800">
                  <div
                    className={`h-full transition-all duration-200 ${
                      item.status === 'completed'
                        ? 'bg-emerald-500'
                        : item.status === 'failed'
                        ? 'bg-red-500'
                        : item.status === 'paused'
                        ? 'bg-amber-500'
                        : 'bg-blue-600 dark:bg-blue-500'
                    }`}
                    style={{ width: `${pct}%` }}
                  />
                </div>
              </div>
            </div>
          );
        })}
      </div>

      {/* Desktop high-density table (>=768px) */}
      <div className="hidden overflow-x-auto md:block">
      <table className="w-full min-w-[760px] border-collapse text-left">
        <thead>
          <tr className="border-b border-slate-200 bg-slate-50/70 text-xs font-medium text-slate-500 dark:border-slate-800 dark:bg-slate-900/50 dark:text-slate-400">
            <th className="py-2.5 pl-4 pr-3">File</th>
            <th className="px-3 py-2.5 w-48">Progress</th>
            <th className="px-3 py-2.5 text-right w-32">Size</th>
            <th className="px-3 py-2.5 text-right w-28">Speed</th>
            <th className="px-3 py-2.5 text-right w-20">ETA</th>
            <th className="px-3 py-2.5 w-36">Status</th>
            <th className="hidden xl:table-cell px-3 py-2.5 text-right w-28">Date</th>
            <th className="py-2.5 pl-3 pr-4 text-right w-36">Actions</th>
          </tr>
        </thead>
        <tbody className="divide-y divide-slate-200/80 dark:divide-slate-800/80">
          {downloads.map((item) => {
            const pct =
              item.totalBytes > 0
                ? Math.min(100, (item.downloadedBytes / item.totalBytes) * 100)
                : item.status === 'completed'
                ? 100
                : 0;
            const remaining =
              item.totalBytes > 0 ? Math.max(0, item.totalBytes - item.downloadedBytes) : -1;
            const meta = STATUS_META[item.status];
            const StatusIcon = meta.icon;
            const isSelected = selectedId === item.id;
            const isActive =
              item.status === 'downloading' || item.status === 'probing' || item.status === 'verifying';

            return (
              <tr
                key={item.id}
                onClick={() => onSelect(item.id)}
                className={`cursor-pointer transition-colors ${
                  isSelected
                    ? 'bg-blue-50/70 dark:bg-blue-950/30'
                    : 'hover:bg-slate-50 dark:hover:bg-slate-800/40'
                }`}
              >
                {/* File + clean unboxed metadata */}
                <td className="py-3 pl-4 pr-3 max-w-[300px]">
                  <div className="truncate text-[13.5px] font-semibold text-slate-900 dark:text-slate-100">
                    {item.filename}
                  </div>
                  <div className="mt-0.5 flex items-center gap-1.5 text-xs text-slate-500 dark:text-slate-400 truncate">
                    <span>{item.category}</span>
                    <span aria-hidden="true">·</span>
                    <span className="font-mono tabular-nums">
                      {item.segments.length > 1
                        ? `${item.segments.length} segments`
                        : item.supportsRanges
                        ? `${item.maxConnections} conn`
                        : 'Single stream'}
                    </span>
                    {item.sha256Verified === 'matched' && (
                      <>
                        <span aria-hidden="true">·</span>
                        <span className="text-emerald-600 dark:text-emerald-400">SHA-256 verified</span>
                      </>
                    )}
                  </div>
                  {item.errorMessage && (
                    <div className="mt-1 truncate text-xs text-red-600 dark:text-red-400">
                      {item.errorMessage}
                    </div>
                  )}
                </td>

                {/* Progress bar */}
                <td className="px-3 py-3">
                  <div className="flex items-center justify-between text-xs font-mono tabular-nums text-slate-600 dark:text-slate-300 mb-1">
                    <span>{pct.toFixed(1)}%</span>
                    {item.totalBytes > 0 && (
                      <span className="text-slate-400 dark:text-slate-500">
                        {formatBytes(item.downloadedBytes)}
                      </span>
                    )}
                  </div>
                  <div className="h-1.5 w-full overflow-hidden rounded-full bg-slate-200 dark:bg-slate-800">
                    <div
                      className={`h-full transition-all duration-200 ${
                        item.status === 'completed'
                          ? 'bg-emerald-500'
                          : item.status === 'failed'
                          ? 'bg-red-500'
                          : item.status === 'paused'
                          ? 'bg-amber-500'
                          : 'bg-blue-600 dark:bg-blue-500'
                      }`}
                      style={{ width: `${pct}%` }}
                    />
                  </div>
                </td>

                {/* Size */}
                <td className="px-3 py-3 text-right font-mono text-xs tabular-nums text-slate-700 dark:text-slate-300 whitespace-nowrap">
                  {item.totalBytes >= 0 ? formatBytes(item.totalBytes) : formatBytes(item.downloadedBytes)}
                </td>

                {/* Speed */}
                <td className="px-3 py-3 text-right font-mono text-xs tabular-nums text-slate-700 dark:text-slate-300 whitespace-nowrap">
                  {isActive ? formatSpeed(item.speedBps) : '—'}
                </td>

                {/* ETA */}
                <td className="px-3 py-3 text-right font-mono text-xs tabular-nums text-slate-500 dark:text-slate-400 whitespace-nowrap">
                  {item.status === 'downloading' && remaining >= 0
                    ? formatEta(remaining, item.speedBps)
                    : '—'}
                </td>

                {/* Explicit Status text + semantic icon */}
                <td className="px-3 py-3 whitespace-nowrap">
                  <span className={`inline-flex items-center gap-1.5 text-xs font-medium ${meta.colorClass}`}>
                    <StatusIcon className="h-3.5 w-3.5 shrink-0" />
                    <span>{meta.label}</span>
                  </span>
                </td>

                {/* Added Date */}
                <td className="hidden xl:table-cell px-3 py-3 text-right font-mono text-xs tabular-nums text-slate-500 dark:text-slate-400 whitespace-nowrap">
                  {new Date(item.createdAt).toLocaleDateString(undefined, {
                    month: 'short',
                    day: 'numeric',
                  })}
                </td>

                {/* Per-row actions */}
                <td
                  className="py-3 pl-3 pr-4 text-right whitespace-nowrap"
                  onClick={(e) => e.stopPropagation()}
                >
                  <div className="inline-flex items-center justify-end gap-1">
                    {(item.status === 'downloading' || item.status === 'probing' || item.status === 'queued') && (
                      <button
                        type="button"
                        onClick={() => onPause(item.id)}
                        aria-label={`Pause ${item.filename}`}
                        title="Pause"
                        className="rounded p-1.5 text-slate-600 hover:bg-slate-200/70 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800 dark:hover:text-slate-100"
                      >
                        <Pause className="h-3.5 w-3.5" />
                      </button>
                    )}

                    {(item.status === 'paused' || item.status === 'queued') && (
                      <button
                        type="button"
                        onClick={() => onResume(item.id)}
                        aria-label={`Resume ${item.filename}`}
                        title={item.status === 'paused' ? 'Resume' : 'Start Now'}
                        className="rounded p-1.5 text-blue-600 hover:bg-blue-50 dark:text-blue-400 dark:hover:bg-blue-950/60"
                      >
                        <Play className="h-3.5 w-3.5" />
                      </button>
                    )}

                    {(item.status === 'failed' || item.status === 'cancelled') && (
                      <button
                        type="button"
                        onClick={() => onRetry(item.id)}
                        aria-label={`Retry ${item.filename}`}
                        title="Retry"
                        className="rounded p-1.5 text-blue-600 hover:bg-blue-50 dark:text-blue-400 dark:hover:bg-blue-950/60"
                      >
                        <RotateCcw className="h-3.5 w-3.5" />
                      </button>
                    )}

                    {item.status === 'completed' && item.hasLocalFile && (
                      <a
                        href={`/api/downloads/${encodeURIComponent(item.id)}/file`}
                        download={item.filename}
                        aria-label={`Save ${item.filename}`}
                        title="Save to device"
                        className="rounded p-1.5 text-emerald-600 hover:bg-emerald-50 dark:text-emerald-400 dark:hover:bg-emerald-950/60"
                      >
                        <FileDown className="h-3.5 w-3.5" />
                      </a>
                    )}

                    <button
                      type="button"
                      onClick={() => onDelete(item.id)}
                      aria-label={`Delete ${item.filename}`}
                      title="Remove"
                      className="rounded p-1.5 text-slate-500 hover:bg-red-50 hover:text-red-600 dark:text-slate-400 dark:hover:bg-red-950/50 dark:hover:text-red-400"
                    >
                      <Trash2 className="h-3.5 w-3.5" />
                    </button>
                  </div>
                </td>
              </tr>
            );
          })}
        </tbody>
      </table>
      </div>
    </div>
  );
};
