import React, { useState } from 'react';
import { AlertCircle, CheckCircle2, ClipboardPaste, Loader2, Search, X } from 'lucide-react';
import type { ProbeResult } from '../../rdm/types';
import { formatBytes } from '../../rdm/formatting';
import type { TestAssetSummary } from '../api';
import {
  createBatchDownloads,
  createDownload,
  DuplicateDownloadError,
  probeUrl,
} from '../api';

interface AddDownloadModalProps {
  defaultConnections: number;
  testAssets: TestAssetSummary[];
  initialMode?: 'single' | 'batch';
  initialUrl?: string;
  onClose: () => void;
  onAdded: (message: string, selectId?: string) => void;
}

export const AddDownloadModal: React.FC<AddDownloadModalProps> = ({
  defaultConnections,
  testAssets,
  initialMode = 'single',
  initialUrl = '',
  onClose,
  onAdded,
}) => {
  const [mode, setMode] = useState<'single' | 'batch'>(initialMode);
  const [url, setUrl] = useState(initialUrl);
  const [filename, setFilename] = useState('');
  const [connections, setConnections] = useState(defaultConnections);
  const [expectedSha256, setExpectedSha256] = useState('');
  const [speedLimitKib, setSpeedLimitKib] = useState('0');
  const [startImmediately, setStartImmediately] = useState(true);
  const [probing, setProbing] = useState(false);
  const [submitting, setSubmitting] = useState(false);
  const [probeResult, setProbeResult] = useState<ProbeResult | null>(null);
  const [duplicateNotice, setDuplicateNotice] = useState<string | null>(null);
  const [error, setError] = useState('');

  const [batchText, setBatchText] = useState('');

  const handleProbe = async (targetUrl?: string) => {
    const u = (targetUrl ?? url).trim();
    if (!u) {
      setError('Enter an HTTP or HTTPS URL to probe.');
      return;
    }
    setError('');
    setProbing(true);
    try {
      const result = await probeUrl(u);
      setProbeResult(result);
      setFilename(result.filename);
      if (result.expectedSha256) {
        setExpectedSha256(result.expectedSha256);
      }
    } catch (err) {
      setProbeResult(null);
      setError(err instanceof Error ? err.message : 'Failed to probe URL.');
    } finally {
      setProbing(false);
    }
  };

  const handleSelectTestAsset = (asset: TestAssetSummary) => {
    setUrl(asset.url);
    setFilename(asset.filename);
    setExpectedSha256(asset.sha256);
    setProbeResult(null);
    setError('');
    void handleProbe(asset.url);
  };

  const submitSingle = async (allowDuplicate: boolean) => {
    if (!url.trim()) {
      setError('Download URL is required.');
      return;
    }
    setError('');
    setDuplicateNotice(null);
    setSubmitting(true);
    try {
      const limitKib = Math.max(0, Number.parseInt(speedLimitKib, 10) || 0);
      const created = await createDownload({
        url: url.trim(),
        effectiveUrl: probeResult?.effectiveUrl,
        filename: filename.trim() || undefined,
        mimeType: probeResult?.mimeType,
        totalBytes: probeResult?.totalBytes,
        supportsRanges: probeResult?.supportsRanges,
        etag: probeResult?.etag,
        lastModified: probeResult?.lastModified,
        maxConnections: connections,
        expectedSha256: expectedSha256.trim() || undefined,
        speedLimitBps: limitKib * 1024,
        startImmediately,
        allowDuplicate,
      });
      onAdded(
        startImmediately
          ? `Started transfer for ${created.filename}`
          : `Added ${created.filename} to queue`,
        created.id
      );
      onClose();
    } catch (err) {
      if (err instanceof DuplicateDownloadError) {
        setDuplicateNotice(err.message);
      } else {
        setError(err instanceof Error ? err.message : 'Failed to add download.');
      }
    } finally {
      setSubmitting(false);
    }
  };

  const handleSubmitSingle = async (e: React.FormEvent) => {
    e.preventDefault();
    await submitSingle(false);
  };

  const handlePasteClipboard = async () => {
    try {
      const text = (await navigator.clipboard.readText()).trim();
      if (text) {
        setUrl(text);
        setProbeResult(null);
        setDuplicateNotice(null);
        setError('');
      }
    } catch {
      setError('Clipboard read permission was not granted by the browser.');
    }
  };

  const handleSubmitBatch = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!batchText.trim()) {
      setError('Paste at least one HTTP or HTTPS URL.');
      return;
    }
    setError('');
    setSubmitting(true);
    try {
      const res = await createBatchDownloads(batchText, startImmediately);
      if (res.added.length === 0) {
        setError(
          res.rejected[0]?.error || 'No valid HTTP/HTTPS URLs were found in the batch list.'
        );
        return;
      }
      const msg =
        res.rejected.length > 0
          ? `Queued ${res.added.length} download(s); skipped ${res.rejected.length} invalid URL(s).`
          : `Queued ${res.added.length} download(s).`;
      onAdded(msg, res.added[0]?.id);
      onClose();
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Batch import failed.');
    } finally {
      setSubmitting(false);
    }
  };

  return (
    <div
      role="dialog"
      aria-modal="true"
      aria-labelledby="add-download-title"
      className="fixed inset-0 z-50 flex items-center justify-center bg-slate-950/60 p-4"
    >
      <div className="w-full max-w-2xl rounded-lg border border-slate-200 bg-white shadow-xl dark:border-slate-800 dark:bg-[#0F172A]">
        {/* Header */}
        <div className="flex items-center justify-between border-b border-slate-200 px-6 py-4 dark:border-slate-800">
          <h2 id="add-download-title" className="text-base font-semibold text-slate-900 dark:text-slate-100">
            Add Download
          </h2>
          <button
            type="button"
            onClick={onClose}
            aria-label="Close modal"
            className="rounded-md p-1.5 text-slate-500 hover:bg-slate-100 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800 dark:hover:text-slate-100"
          >
            <X className="h-4 w-4" />
          </button>
        </div>

        {/* Mode Tabs */}
        <div className="border-b border-slate-200 px-6 pt-3 dark:border-slate-800">
          <div className="inline-flex gap-1 rounded-md bg-slate-100 p-1 dark:bg-slate-900">
            <button
              type="button"
              onClick={() => {
                setMode('single');
                setError('');
              }}
              className={`rounded px-3 py-1.5 text-xs font-medium transition-colors whitespace-nowrap ${
                mode === 'single'
                  ? 'bg-white text-slate-900 shadow-xs dark:bg-slate-800 dark:text-slate-100'
                  : 'text-slate-600 hover:text-slate-900 dark:text-slate-400 dark:hover:text-slate-100'
              }`}
            >
              Single URL
            </button>
            <button
              type="button"
              onClick={() => {
                setMode('batch');
                setError('');
              }}
              className={`rounded px-3 py-1.5 text-xs font-medium transition-colors whitespace-nowrap ${
                mode === 'batch'
                  ? 'bg-white text-slate-900 shadow-xs dark:bg-slate-800 dark:text-slate-100'
                  : 'text-slate-600 hover:text-slate-900 dark:text-slate-400 dark:hover:text-slate-100'
              }`}
            >
              Batch URL List
            </button>
          </div>
        </div>

        {mode === 'single' ? (
          <form onSubmit={handleSubmitSingle} className="space-y-4 px-6 py-5">
            <div>
              <label
                htmlFor="download-url-input"
                className="block text-xs font-medium text-slate-700 dark:text-slate-300"
              >
                Download URL
              </label>
              <div className="mt-1.5 flex gap-2">
                <input
                  id="download-url-input"
                  type="url"
                  value={url}
                  onChange={(e) => {
                    setUrl(e.target.value);
                    setProbeResult(null);
                    setDuplicateNotice(null);
                  }}
                  placeholder="https://example.com/archive.tar.gz"
                  className="flex-1 rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
                />
                <button
                  type="button"
                  onClick={handlePasteClipboard}
                  title="Paste URL from clipboard"
                  className="inline-flex items-center gap-1.5 rounded-md border border-slate-300 bg-slate-50 px-3 py-2 text-xs font-medium text-slate-700 hover:bg-slate-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200 dark:hover:bg-slate-700 whitespace-nowrap shrink-0"
                >
                  <ClipboardPaste className="h-3.5 w-3.5" />
                  Paste
                </button>
                <button
                  type="button"
                  onClick={() => handleProbe()}
                  disabled={probing}
                  className="inline-flex items-center gap-1.5 rounded-md border border-slate-300 bg-slate-50 px-3.5 py-2 text-xs font-medium text-slate-700 hover:bg-slate-100 disabled:opacity-50 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200 dark:hover:bg-slate-700 whitespace-nowrap shrink-0"
                >
                  {probing ? (
                    <Loader2 className="h-3.5 w-3.5 animate-spin" />
                  ) : (
                    <Search className="h-3.5 w-3.5" />
                  )}
                  Probe URL
                </button>
              </div>
            </div>

            {/* Built-in loopback test payloads */}
            {testAssets.length > 0 && (
              <div>
                <p className="text-xs font-medium text-slate-500 dark:text-slate-400 mb-1.5">
                  Quick test payloads (local HTTP Range server with SHA-256 verification)
                </p>
                <div className="grid grid-cols-1 gap-2 sm:grid-cols-2">
                  {testAssets.map((asset) => (
                    <button
                      key={asset.slug}
                      type="button"
                      onClick={() => handleSelectTestAsset(asset)}
                      className="flex flex-col items-start rounded-md border border-slate-200 px-3 py-2 text-left hover:border-blue-500/50 hover:bg-slate-50 dark:border-slate-800 dark:hover:border-blue-500/50 dark:hover:bg-slate-800/60 transition-colors"
                    >
                      <span className="text-xs font-semibold text-slate-900 dark:text-slate-100 truncate w-full">
                        {asset.filename}
                      </span>
                      <span className="mt-0.5 text-[11px] text-slate-500 dark:text-slate-400">
                        {asset.description}
                      </span>
                    </button>
                  ))}
                </div>
              </div>
            )}

            {/* Probe Result Summary */}
            {probeResult && (
              <div className="rounded-md border border-emerald-200 bg-emerald-50/60 px-3.5 py-2.5 text-xs dark:border-emerald-900/60 dark:bg-emerald-950/30">
                <div className="flex items-center gap-1.5 font-medium text-emerald-800 dark:text-emerald-300">
                  <CheckCircle2 className="h-3.5 w-3.5 shrink-0" />
                  <span>
                    Probed HTTP {probeResult.statusCode} · {formatBytes(probeResult.totalBytes)} ·{' '}
                    {probeResult.supportsRanges ? 'HTTP Range supported' : 'Single stream only'} ·{' '}
                    {probeResult.category}
                  </span>
                </div>
              </div>
            )}

            <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
              <div>
                <label
                  htmlFor="download-filename-input"
                  className="block text-xs font-medium text-slate-700 dark:text-slate-300"
                >
                  Save As Filename (optional)
                </label>
                <input
                  id="download-filename-input"
                  type="text"
                  value={filename}
                  onChange={(e) => setFilename(e.target.value)}
                  placeholder="Auto-resolved from headers or URL"
                  className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
                />
              </div>

              <div>
                <label
                  htmlFor="download-connections-input"
                  className="flex items-center justify-between text-xs font-medium text-slate-700 dark:text-slate-300"
                >
                  <span>Parallel Segments</span>
                  <span className="font-mono tabular-nums text-blue-600 dark:text-blue-400">
                    {connections}
                  </span>
                </label>
                <input
                  id="download-connections-input"
                  type="range"
                  min={1}
                  max={16}
                  value={connections}
                  onChange={(e) => setConnections(Number(e.target.value))}
                  className="mt-3 w-full accent-blue-600"
                />
              </div>
            </div>

            <div className="grid grid-cols-1 gap-4 sm:grid-cols-2">
              <div>
                <label
                  htmlFor="download-sha-input"
                  className="block text-xs font-medium text-slate-700 dark:text-slate-300"
                >
                  Expected SHA-256 Checksum (optional)
                </label>
                <input
                  id="download-sha-input"
                  type="text"
                  value={expectedSha256}
                  onChange={(e) => setExpectedSha256(e.target.value)}
                  placeholder="64-character hex digest"
                  className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
                />
              </div>

              <div>
                <label
                  htmlFor="download-speedlimit-input"
                  className="block text-xs font-medium text-slate-700 dark:text-slate-300"
                >
                  Speed Limit (KiB/s, 0 = unlimited)
                </label>
                <input
                  id="download-speedlimit-input"
                  type="number"
                  min={0}
                  value={speedLimitKib}
                  onChange={(e) => setSpeedLimitKib(e.target.value)}
                  className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs tabular-nums text-slate-900 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
                />
              </div>
            </div>

            <label className="flex items-center gap-2 text-xs text-slate-700 dark:text-slate-300 cursor-pointer">
              <input
                type="checkbox"
                checked={startImmediately}
                onChange={(e) => setStartImmediately(e.target.checked)}
                className="rounded border-slate-300 accent-blue-600"
              />
              <span>Start transfer immediately</span>
            </label>

            {duplicateNotice && (
              <div className="flex flex-wrap items-center justify-between gap-2 rounded-md border border-amber-300 bg-amber-50 px-3 py-2 text-xs text-amber-900 dark:border-amber-800/70 dark:bg-amber-950/40 dark:text-amber-200">
                <span className="flex items-center gap-1.5">
                  <AlertCircle className="h-3.5 w-3.5 shrink-0" />
                  <span>{duplicateNotice}</span>
                </span>
                <button
                  type="button"
                  onClick={() => submitSingle(true)}
                  disabled={submitting}
                  className="rounded bg-amber-600 px-2.5 py-1 text-xs font-medium text-white hover:bg-amber-700 whitespace-nowrap"
                >
                  Download Anyway
                </button>
              </div>
            )}

            {error && (
              <div className="flex items-start gap-2 rounded-md border border-red-200 bg-red-50 px-3 py-2 text-xs text-red-700 dark:border-red-900/60 dark:bg-red-950/40 dark:text-red-300">
                <AlertCircle className="mt-0.5 h-3.5 w-3.5 shrink-0" />
                <span>{error}</span>
              </div>
            )}

            <div className="flex items-center justify-end gap-2.5 border-t border-slate-200 pt-4 dark:border-slate-800">
              <button
                type="button"
                onClick={onClose}
                className="rounded-md border border-slate-300 px-4 py-2 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
              >
                Cancel
              </button>
              <button
                type="submit"
                disabled={submitting}
                className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700 disabled:opacity-50"
              >
                {submitting && <Loader2 className="h-3.5 w-3.5 animate-spin" />}
                {startImmediately ? 'Start Download' : 'Add to Queue'}
              </button>
            </div>
          </form>
        ) : (
          <form onSubmit={handleSubmitBatch} className="space-y-4 px-6 py-5">
            <div>
              <div className="flex items-center justify-between">
                <label
                  htmlFor="batch-urls-textarea"
                  className="block text-xs font-medium text-slate-700 dark:text-slate-300"
                >
                  URLs (one per line, lines starting with # are ignored)
                </label>
                {testAssets.length > 0 && (
                  <button
                    type="button"
                    onClick={() =>
                      setBatchText(
                        `# Built-in RDM test queue\n${testAssets.map((a) => a.url).join('\n')}`
                      )
                    }
                    className="text-xs font-medium text-blue-600 hover:underline dark:text-blue-400"
                  >
                    Fill sample URLs
                  </button>
                )}
              </div>
              <textarea
                id="batch-urls-textarea"
                rows={6}
                value={batchText}
                onChange={(e) => setBatchText(e.target.value)}
                placeholder={'https://example.com/file1.zip\nhttps://example.com/file2.iso'}
                className="mt-1.5 w-full rounded-md border border-slate-300 bg-white p-3 font-mono text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:outline-none focus:ring-2 focus:ring-blue-500/20 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
              />
            </div>

            <label className="flex items-center gap-2 text-xs text-slate-700 dark:text-slate-300 cursor-pointer">
              <input
                type="checkbox"
                checked={startImmediately}
                onChange={(e) => setStartImmediately(e.target.checked)}
                className="rounded border-slate-300 accent-blue-600"
              />
              <span>Start batch immediately</span>
            </label>

            {error && (
              <div className="flex items-start gap-2 rounded-md border border-red-200 bg-red-50 px-3 py-2 text-xs text-red-700 dark:border-red-900/60 dark:bg-red-950/40 dark:text-red-300">
                <AlertCircle className="mt-0.5 h-3.5 w-3.5 shrink-0" />
                <span>{error}</span>
              </div>
            )}

            <div className="flex items-center justify-end gap-2.5 border-t border-slate-200 pt-4 dark:border-slate-800">
              <button
                type="button"
                onClick={onClose}
                className="rounded-md border border-slate-300 px-4 py-2 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800"
              >
                Cancel
              </button>
              <button
                type="submit"
                disabled={submitting}
                className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700 disabled:opacity-50"
              >
                {submitting && <Loader2 className="h-3.5 w-3.5 animate-spin" />}
                Import Batch
              </button>
            </div>
          </form>
        )}
      </div>
    </div>
  );
};
