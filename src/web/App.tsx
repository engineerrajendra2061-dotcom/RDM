import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  Download,
  Menu,
  Moon,
  Pause,
  Play,
  Plus,
  Search,
  Sun,
  Trash2,
  Upload,
} from 'lucide-react';
import type {
  AppSettings,
  DownloadItem,
  DownloadStatistics,
  FileCategory,
  ScheduleRecord,
} from '../rdm/types';
import { DEFAULT_SETTINGS } from '../rdm/types';
import { formatBytes, formatSpeed } from '../rdm/formatting';
import type { TestAssetSummary } from './api';
import {
  bulkQueueAction,
  deleteDownload,
  downloadAction,
  fetchAppState,
  importHistoryJson,
  updateSettings,
} from './api';
import { Sidebar, type NavSection, type StatusFilter } from './components/Sidebar';
import { DownloadTable } from './components/DownloadTable';
import { SegmentInspector } from './components/SegmentInspector';
import { AddDownloadModal } from './components/AddDownloadModal';
import { MediaInspectorView } from './components/MediaInspectorView';
import { SchedulerView } from './components/SchedulerView';
import { SettingsView } from './components/SettingsView';

const EMPTY_STATS: DownloadStatistics = {
  totalCount: 0,
  completedCount: 0,
  activeCount: 0,
  queuedCount: 0,
  pausedCount: 0,
  failedCount: 0,
  totalBytesCompleted: 0,
  aggregateSpeedBps: 0,
};

export const App: React.FC = () => {
  const [downloads, setDownloads] = useState<DownloadItem[]>([]);
  const [schedules, setSchedules] = useState<ScheduleRecord[]>([]);
  const [settings, setSettings] = useState<AppSettings>(DEFAULT_SETTINGS);
  const [stats, setStats] = useState<DownloadStatistics>(EMPTY_STATS);
  const [testAssets, setTestAssets] = useState<TestAssetSummary[]>([]);

  const [section, setSection] = useState<NavSection>('downloads');
  const [statusFilter, setStatusFilter] = useState<StatusFilter>('all');
  const [categoryFilter, setCategoryFilter] = useState<FileCategory | 'all'>('all');
  const [searchQuery, setSearchQuery] = useState('');
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [showAddModal, setShowAddModal] = useState(false);
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);
  const [initialLoaded, setInitialLoaded] = useState(false);

  const importInputRef = useRef<HTMLInputElement | null>(null);

  const showNotice = useCallback((msg: string) => {
    setNotice(msg);
  }, []);

  useEffect(() => {
    if (!notice) return;
    const t = setTimeout(() => setNotice(null), 3500);
    return () => clearTimeout(t);
  }, [notice]);

  const refreshState = useCallback(async () => {
    try {
      const state = await fetchAppState();
      setDownloads(state.downloads);
      setSchedules(state.schedules);
      setSettings(state.settings);
      setStats(state.stats);
      setTestAssets(state.testAssets);
      setInitialLoaded(true);
    } catch {
      // Ignore transient poll errors
    }
  }, []);

  // Poll rapidly while any download is active, slowly when idle
  useEffect(() => {
    void refreshState();
  }, [refreshState]);

  useEffect(() => {
    const intervalMs = stats.activeCount > 0 ? 400 : 2500;
    const timer = setInterval(() => {
      void refreshState();
    }, intervalMs);
    return () => clearInterval(timer);
  }, [stats.activeCount, refreshState]);

  // Apply theme class to <html>
  const isDark = useMemo(() => {
    if (settings.themeMode === 'dark') return true;
    if (settings.themeMode === 'light') return false;
    return typeof window !== 'undefined' && window.matchMedia('(prefers-color-scheme: dark)').matches;
  }, [settings.themeMode]);

  useEffect(() => {
    document.documentElement.classList.toggle('dark', isDark);
  }, [isDark]);

  const handleToggleTheme = async () => {
    const nextMode = isDark ? 'light' : 'dark';
    setSettings((prev) => ({ ...prev, themeMode: nextMode }));
    try {
      await updateSettings({ themeMode: nextMode });
    } catch {
      // keep local toggle
    }
  };

  const filteredDownloads = useMemo(() => {
    const q = searchQuery.trim().toLowerCase();
    return downloads.filter((item) => {
      if (categoryFilter !== 'all' && item.category !== categoryFilter) {
        return false;
      }
      if (statusFilter === 'active') {
        if (!['downloading', 'probing', 'verifying'].includes(item.status)) return false;
      } else if (statusFilter === 'queued') {
        if (item.status !== 'queued') return false;
      } else if (statusFilter === 'completed') {
        if (item.status !== 'completed') return false;
      } else if (statusFilter === 'paused') {
        if (item.status !== 'paused') return false;
      } else if (statusFilter === 'failed') {
        if (!['failed', 'cancelled'].includes(item.status)) return false;
      }
      if (q) {
        const hay = `${item.filename} ${item.url} ${item.category} ${item.mimeType}`.toLowerCase();
        if (!hay.includes(q)) return false;
      }
      return true;
    });
  }, [downloads, statusFilter, categoryFilter, searchQuery]);

  const selectedDownload = useMemo(
    () => downloads.find((d) => d.id === selectedId) ?? null,
    [downloads, selectedId]
  );

  const sectionTitle = useMemo(() => {
    if (section === 'media') return 'Media Inspector';
    if (section === 'scheduler') return 'Scheduler';
    if (section === 'settings') return 'Settings';
    if (categoryFilter !== 'all') return `Downloads / ${categoryFilter}`;
    if (statusFilter === 'active') return 'Downloading';
    if (statusFilter === 'queued') return 'Queued';
    if (statusFilter === 'completed') return 'Completed';
    if (statusFilter === 'paused') return 'Paused';
    if (statusFilter === 'failed') return 'Failed';
    return 'All Downloads';
  }, [section, statusFilter, categoryFilter]);

  const handleRowAction = async (id: string, action: 'pause' | 'resume' | 'retry' | 'split') => {
    try {
      await downloadAction(id, action);
      if (action === 'split') {
        showNotice('Split largest active segment using work-stealing planner.');
      }
      await refreshState();
    } catch (err) {
      showNotice(err instanceof Error ? err.message : 'Action failed.');
    }
  };

  const handleDelete = async (id: string) => {
    try {
      await deleteDownload(id);
      if (selectedId === id) setSelectedId(null);
      await refreshState();
      showNotice('Download removed.');
    } catch (err) {
      showNotice(err instanceof Error ? err.message : 'Failed to remove download.');
    }
  };

  const handleBulk = async (action: 'start-all' | 'pause-all' | 'clear-completed') => {
    try {
      await bulkQueueAction(action);
      await refreshState();
      if (action === 'start-all') showNotice('Started all paused downloads.');
      if (action === 'pause-all') showNotice('Paused all active downloads.');
      if (action === 'clear-completed') showNotice('Cleared completed downloads.');
    } catch (err) {
      showNotice(err instanceof Error ? err.message : 'Bulk action failed.');
    }
  };

  const handleImportHistoryFile = async (e: React.ChangeEvent<HTMLInputElement>) => {
    const file = e.target.files?.[0];
    if (!file) return;
    try {
      const text = await file.text();
      const parsed = JSON.parse(text);
      const res = await importHistoryJson(parsed);
      await refreshState();
      showNotice(`Imported ${res.imported} history item(s).`);
    } catch {
      showNotice('Invalid RDM history JSON file.');
    } finally {
      e.target.value = '';
    }
  };

  return (
    <div className="flex h-screen w-full overflow-hidden bg-slate-50 text-slate-900 dark:bg-[#0B1120] dark:text-slate-100">
      <Sidebar
        section={section}
        statusFilter={statusFilter}
        categoryFilter={categoryFilter}
        downloads={downloads}
        mobileOpen={mobileMenuOpen}
        onCloseMobile={() => setMobileMenuOpen(false)}
        onSelectDownloads={(st, cat) => {
          setSection('downloads');
          setStatusFilter(st);
          setCategoryFilter(cat);
        }}
        onSelectSection={(sec) => setSection(sec)}
      />

      <div className="flex min-w-0 flex-1 flex-col overflow-hidden">
        {/* Top Bar */}
        <header className="flex h-14 shrink-0 items-center justify-between gap-4 border-b border-slate-200 bg-white px-4 sm:px-6 dark:border-slate-800 dark:bg-[#0F172A]">
          <div className="flex items-center gap-3 min-w-0">
            <button
              type="button"
              onClick={() => setMobileMenuOpen(true)}
              aria-label="Open navigation menu"
              className="rounded-md p-1.5 text-slate-600 hover:bg-slate-100 dark:text-slate-300 dark:hover:bg-slate-800 lg:hidden"
            >
              <Menu className="h-5 w-5" />
            </button>
            <h1 className="truncate text-sm font-semibold text-slate-900 dark:text-slate-100 whitespace-nowrap">
              {sectionTitle}
            </h1>
          </div>

          {section === 'downloads' && (
            <div className="hidden md:flex relative max-w-sm flex-1">
              <Search className="pointer-events-none absolute left-3 top-1/2 h-3.5 w-3.5 -translate-y-1/2 text-slate-400" />
              <input
                type="search"
                aria-label="Filter downloads"
                value={searchQuery}
                onChange={(e) => setSearchQuery(e.target.value)}
                placeholder="Search filenames, URLs, or MIME types…"
                className="w-full rounded-md border border-slate-200 bg-slate-50 py-1.5 pl-8 pr-3 text-xs text-slate-900 placeholder:text-slate-400 focus:border-blue-500 focus:bg-white focus:outline-none dark:border-slate-700 dark:bg-slate-900 dark:text-slate-100 dark:focus:bg-slate-950"
              />
            </div>
          )}

          <div className="flex items-center gap-2 shrink-0">
            <button
              type="button"
              onClick={handleToggleTheme}
              aria-label={isDark ? 'Switch to light theme' : 'Switch to dark theme'}
              className="rounded-md border border-slate-200 p-2 text-slate-600 hover:bg-slate-100 hover:text-slate-900 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800 dark:hover:text-slate-100 transition-colors"
            >
              {isDark ? <Sun className="h-4 w-4" /> : <Moon className="h-4 w-4" />}
            </button>
            <button
              type="button"
              onClick={() => setShowAddModal(true)}
              className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-3.5 py-2 text-xs font-medium text-white hover:bg-blue-700 transition-colors whitespace-nowrap shrink-0"
            >
              <Plus className="h-3.5 w-3.5" />
              Add Download
            </button>
          </div>
        </header>

        {/* Main Viewport */}
        <main className="flex-1 overflow-y-auto px-4 py-5 sm:px-6">
          {notice && (
            <div
              role="status"
              className="mb-4 flex items-center justify-between rounded-md border border-blue-200 bg-blue-50 px-4 py-2.5 text-xs font-medium text-blue-900 dark:border-blue-900/60 dark:bg-blue-950/40 dark:text-blue-200"
            >
              <span>{notice}</span>
              <button
                type="button"
                onClick={() => setNotice(null)}
                className="text-blue-700 hover:underline dark:text-blue-300"
              >
                Dismiss
              </button>
            </div>
          )}

          {section === 'downloads' && (
            <div className="space-y-5">
              {/* Mobile Search */}
              <div className="relative md:hidden">
                <Search className="pointer-events-none absolute left-3 top-1/2 h-3.5 w-3.5 -translate-y-1/2 text-slate-400" />
                <input
                  type="search"
                  aria-label="Search downloads"
                  value={searchQuery}
                  onChange={(e) => setSearchQuery(e.target.value)}
                  placeholder="Search filenames or URLs…"
                  className="w-full rounded-md border border-slate-200 bg-white py-2 pl-8 pr-3 text-xs text-slate-900 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-100"
                />
              </div>

              {/* Clean Metric Strip (flat, uniform 1px hairline grid, tabular numerals) */}
              <div className="grid grid-cols-2 gap-px overflow-hidden rounded-lg border border-slate-200 bg-slate-200 sm:grid-cols-4 dark:border-slate-800 dark:bg-slate-800">
                <div className="bg-white px-4 py-3 dark:bg-[#0F172A]">
                  <div className="text-xs text-slate-500 dark:text-slate-400">Transfer Speed</div>
                  <div className="mt-1 font-mono text-lg font-semibold tabular-nums text-slate-900 dark:text-slate-50">
                    {stats.aggregateSpeedBps > 0 ? formatSpeed(stats.aggregateSpeedBps) : '0 B/s'}
                  </div>
                </div>
                <div className="bg-white px-4 py-3 dark:bg-[#0F172A]">
                  <div className="text-xs text-slate-500 dark:text-slate-400">Active / Queued</div>
                  <div className="mt-1 font-mono text-lg font-semibold tabular-nums text-slate-900 dark:text-slate-50">
                    {stats.activeCount} / {stats.queuedCount}
                  </div>
                </div>
                <div className="bg-white px-4 py-3 dark:bg-[#0F172A]">
                  <div className="text-xs text-slate-500 dark:text-slate-400">Completed Files</div>
                  <div className="mt-1 font-mono text-lg font-semibold tabular-nums text-slate-900 dark:text-slate-50">
                    {stats.completedCount}
                  </div>
                </div>
                <div className="bg-white px-4 py-3 dark:bg-[#0F172A]">
                  <div className="text-xs text-slate-500 dark:text-slate-400">Total Downloaded</div>
                  <div className="mt-1 font-mono text-lg font-semibold tabular-nums text-slate-900 dark:text-slate-50">
                    {formatBytes(stats.totalBytesCompleted)}
                  </div>
                </div>
              </div>

              {/* Action Toolbar */}
              <div className="flex flex-wrap items-center justify-between gap-3">
                <div className="flex flex-wrap items-center gap-2">
                  <button
                    type="button"
                    onClick={() => handleBulk('start-all')}
                    className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-200 dark:hover:bg-slate-800 whitespace-nowrap"
                  >
                    <Play className="h-3.5 w-3.5" />
                    Start All
                  </button>
                  <button
                    type="button"
                    onClick={() => handleBulk('pause-all')}
                    className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-200 dark:hover:bg-slate-800 whitespace-nowrap"
                  >
                    <Pause className="h-3.5 w-3.5" />
                    Pause All
                  </button>
                  <button
                    type="button"
                    onClick={() => handleBulk('clear-completed')}
                    className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-200 dark:hover:bg-slate-800 whitespace-nowrap"
                  >
                    <Trash2 className="h-3.5 w-3.5" />
                    Clear Completed
                  </button>
                </div>

                <div className="flex items-center gap-2">
                  <a
                    href="/api/history/export"
                    download="rdm-history.json"
                    className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-200 dark:hover:bg-slate-800 whitespace-nowrap"
                  >
                    <Download className="h-3.5 w-3.5" />
                    Export JSON
                  </a>
                  <button
                    type="button"
                    onClick={() => importInputRef.current?.click()}
                    className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-1.5 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-200 dark:hover:bg-slate-800 whitespace-nowrap"
                  >
                    <Upload className="h-3.5 w-3.5" />
                    Import JSON
                  </button>
                  <input
                    ref={importInputRef}
                    type="file"
                    accept="application/json"
                    onChange={handleImportHistoryFile}
                    className="hidden"
                  />
                </div>
              </div>

              {/* Download Queue Table */}
              {!initialLoaded ? (
                <div className="rounded-lg border border-slate-200 bg-white p-8 text-center text-xs text-slate-500 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-400">
                  Loading download queue…
                </div>
              ) : (
                <DownloadTable
                  downloads={filteredDownloads}
                  selectedId={selectedId}
                  onSelect={(id) => setSelectedId((prev) => (prev === id ? null : id))}
                  onPause={(id) => handleRowAction(id, 'pause')}
                  onResume={(id) => handleRowAction(id, 'resume')}
                  onRetry={(id) => handleRowAction(id, 'retry')}
                  onDelete={handleDelete}
                  onAddFirst={() => setShowAddModal(true)}
                />
              )}

              {/* Selected Download Multi-Segment Inspector */}
              {selectedDownload && (
                <SegmentInspector
                  item={selectedDownload}
                  onClose={() => setSelectedId(null)}
                  onSplitSegment={(id) => handleRowAction(id, 'split')}
                />
              )}
            </div>
          )}

          {section === 'media' && (
            <MediaInspectorView
              onQueuedVariant={(msg) => {
                showNotice(msg);
                void refreshState();
              }}
            />
          )}

          {section === 'scheduler' && (
            <SchedulerView
              schedules={schedules}
              downloads={downloads}
              onChanged={(msg) => {
                showNotice(msg);
                void refreshState();
              }}
            />
          )}

          {section === 'settings' && (
            <SettingsView
              settings={settings}
              onSaved={(updated) => {
                setSettings(updated);
                showNotice('Settings saved.');
              }}
            />
          )}
        </main>
      </div>

      {showAddModal && (
        <AddDownloadModal
          defaultConnections={settings.defaultConnections}
          testAssets={testAssets}
          onClose={() => setShowAddModal(false)}
          onAdded={(msg, selectId) => {
            showNotice(msg);
            if (selectId) {
              setSection('downloads');
              setStatusFilter('all');
              setCategoryFilter('all');
              setSelectedId(selectId);
            }
            void refreshState();
          }}
        />
      )}
    </div>
  );
};
