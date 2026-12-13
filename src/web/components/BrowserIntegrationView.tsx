import React, { useEffect, useState } from 'react';
import { Check, Copy, Globe, Send } from 'lucide-react';
import type { BrowserManifestEntry } from '../../rdm/types';
import type { TestAssetSummary } from '../api';
import { createDownload, DuplicateDownloadError, fetchBrowserManifests } from '../api';

interface BrowserIntegrationViewProps {
  testAssets: TestAssetSummary[];
  onQueuedUrl: (message: string, selectId?: string) => void;
}

export const BrowserIntegrationView: React.FC<BrowserIntegrationViewProps> = ({
  testAssets,
  onQueuedUrl,
}) => {
  const [extensionId, setExtensionId] = useState('rdmextensionidplaceholder0000000');
  const [manifests, setManifests] = useState<BrowserManifestEntry[]>([]);
  const [selectedBrowser, setSelectedBrowser] = useState<'chrome' | 'edge' | 'firefox'>('chrome');
  const [copied, setCopied] = useState(false);

  const [quickUrl, setQuickUrl] = useState(testAssets[0]?.url ?? '');
  const [sending, setSending] = useState(false);
  const [quickError, setQuickError] = useState('');

  useEffect(() => {
    let cancelled = false;
    void fetchBrowserManifests(extensionId)
      .then((res) => {
        if (!cancelled) setManifests(res.manifests);
      })
      .catch(() => {
        // ignore transient errors
      });
    return () => {
      cancelled = true;
    };
  }, [extensionId]);

  const activeManifest = manifests.find((m) => m.browser === selectedBrowser) ?? manifests[0];
  const manifestPretty = activeManifest
    ? JSON.stringify(activeManifest.manifestJson, null, 2)
    : '';

  const handleCopyManifest = async () => {
    if (!manifestPretty) return;
    try {
      await navigator.clipboard.writeText(manifestPretty);
      setCopied(true);
      setTimeout(() => setCopied(false), 2000);
    } catch {
      // Clipboard API may be restricted in iframe
    }
  };

  const handleQuickSend = async (e: React.FormEvent) => {
    e.preventDefault();
    const target = quickUrl.trim();
    if (!target) {
      setQuickError('Enter a URL to simulate a browser extension handoff.');
      return;
    }
    setQuickError('');
    setSending(true);
    try {
      const created = await createDownload({
        url: target,
        startImmediately: true,
        allowDuplicate: true,
      });
      onQueuedUrl(`Browser handoff accepted: ${created.filename}`, created.id);
    } catch (err) {
      if (err instanceof DuplicateDownloadError) {
        setQuickError(err.message);
      } else {
        setQuickError(err instanceof Error ? err.message : 'Failed to hand off URL.');
      }
    } finally {
      setSending(false);
    }
  };

  return (
    <div className="max-w-4xl space-y-6">
      {/* Supported Browsers Overview */}
      <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <div className="flex flex-wrap items-start justify-between gap-4">
          <div>
            <h2 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
              Native Messaging Browser Extensions (Manifest V3)
            </h2>
            <p className="mt-1 text-xs text-slate-500 dark:text-slate-400">
              Intercepts browser downloads and right-click links via <code className="font-mono">rdm-native-host</code> over local Unix domain sockets (Linux) or Named Pipes (Windows).
            </p>
          </div>
        </div>

        <div className="mt-4 grid grid-cols-1 gap-3 sm:grid-cols-3">
          {manifests.map((entry) => {
            const isSelected = entry.browser === selectedBrowser;
            return (
              <button
                key={entry.browser}
                type="button"
                onClick={() => setSelectedBrowser(entry.browser)}
                className={`flex flex-col items-start rounded-md border p-3.5 text-left transition-colors ${
                  isSelected
                    ? 'border-blue-500 bg-blue-50/50 dark:border-blue-500 dark:bg-blue-950/30'
                    : 'border-slate-200 hover:bg-slate-50 dark:border-slate-800 dark:hover:bg-slate-800/40'
                }`}
              >
                <div className="flex items-center gap-2 text-xs font-semibold text-slate-900 dark:text-slate-100">
                  <Globe className="h-3.5 w-3.5 text-blue-600 dark:text-blue-400" />
                  <span>{entry.label}</span>
                </div>
                <div className="mt-1.5 font-mono text-[11px] text-slate-500 dark:text-slate-400">
                  {entry.extensionDir}
                </div>
                <div className="mt-1 text-[11px] text-slate-500 dark:text-slate-400">
                  Click to inspect host manifest
                </div>
              </button>
            );
          })}
        </div>
      </section>

      {/* Native Messaging Manifest Configuration */}
      {activeManifest && (
        <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
          <div className="flex flex-wrap items-center justify-between gap-3">
            <div>
              <h3 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
                {activeManifest.label} Native Host Manifest
              </h3>
              <p className="mt-0.5 text-xs text-slate-500 dark:text-slate-400">
                Host ID: <span className="font-mono">org.rdm.native_host</span>
              </p>
            </div>
            <button
              type="button"
              onClick={handleCopyManifest}
              className="inline-flex items-center gap-1.5 rounded-md border border-slate-300 bg-slate-50 px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-100 dark:border-slate-700 dark:bg-slate-800 dark:text-slate-200 dark:hover:bg-slate-700 whitespace-nowrap"
            >
              {copied ? <Check className="h-3.5 w-3.5 text-emerald-500" /> : <Copy className="h-3.5 w-3.5" />}
              {copied ? 'Copied JSON' : 'Copy Manifest JSON'}
            </button>
          </div>

          {activeManifest.browser !== 'firefox' && (
            <div className="mt-4">
              <label
                htmlFor="chrome-ext-id-input"
                className="block text-xs font-medium text-slate-700 dark:text-slate-300"
              >
                Unpacked Chrome / Edge Extension ID
              </label>
              <input
                id="chrome-ext-id-input"
                type="text"
                value={extensionId}
                onChange={(e) => setExtensionId(e.target.value)}
                className="mt-1.5 w-full max-w-md rounded-md border border-slate-300 bg-white px-3 py-1.5 font-mono text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
              />
            </div>
          )}

          <div className="mt-4 grid grid-cols-1 gap-3 text-xs sm:grid-cols-2">
            <div>
              <span className="text-slate-500 dark:text-slate-400">Debian / Linux Path</span>
              <div className="mt-0.5 truncate font-mono text-slate-900 dark:text-slate-200">
                {activeManifest.linuxManifestPath}
              </div>
            </div>
            <div>
              <span className="text-slate-500 dark:text-slate-400">Windows Registry Key</span>
              <div className="mt-0.5 truncate font-mono text-slate-900 dark:text-slate-200">
                {activeManifest.windowsRegistryKey}
              </div>
            </div>
          </div>

          <pre className="mt-4 overflow-x-auto rounded-md border border-slate-200 bg-slate-50 p-3.5 font-mono text-xs text-slate-800 dark:border-slate-800 dark:bg-slate-950 dark:text-slate-200">
            {manifestPretty}
          </pre>
        </section>
      )}

      {/* Interactive Browser Handoff Simulator */}
      <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <h3 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
          Test Extension Handoff ("Download with RDM")
        </h3>
        <p className="mt-1 text-xs text-slate-500 dark:text-slate-400">
          Simulates the browser extension sending an <code className="font-mono">add_download</code> IPC message directly into the RDM download queue.
        </p>

        <form onSubmit={handleQuickSend} className="mt-4 flex flex-col gap-2 sm:flex-row">
          <input
            type="url"
            aria-label="Test browser capture URL"
            value={quickUrl}
            onChange={(e) => setQuickUrl(e.target.value)}
            placeholder="https://example.com/package.tar.gz"
            className="flex-1 rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
          />
          <button
            type="submit"
            disabled={sending}
            className="inline-flex items-center justify-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700 disabled:opacity-50 whitespace-nowrap"
          >
            <Send className="h-3.5 w-3.5" />
            {sending ? 'Sending…' : 'Send to RDM Queue'}
          </button>
        </form>

        {quickError && (
          <p className="mt-2 text-xs text-red-600 dark:text-red-400">{quickError}</p>
        )}
      </section>
    </div>
  );
};
