import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  Bell,
  Download,
  ListPlus,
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
  NotificationItem,
  ScheduleRecord,
} from '../rdm/types';
import { DEFAULT_SETTINGS } from '../rdm/types';
import { formatBytes, formatSpeed } from '../rdm/formatting';
import type { TestAssetSummary } from './api';
import {
  bulkQueueAction,
  clearNotifications,
  deleteDownload,
  downloadAction,
  fetchAppState,
  importHistoryJson,
  updateDownload,
  updateSettings,
} from './api';
import { Sidebar, type NavSection, type StatusFilter } from './components/Sidebar';
import { DownloadTable } from './components/DownloadTable';
import { SegmentInspector } from './components/SegmentInspector';
import { AddDownloadModal } from './components/AddDownloadModal';
import { MediaInspectorView } from './components/MediaInspectorView';
import { SchedulerView } from './components/SchedulerView';
import { BrowserIntegrationView } from './components/BrowserIntegrationView';
import { SettingsView } from './components/SettingsView';
import { AboutModal } from './components/AboutModal';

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
  const [notifications, setNotifications] = useState<NotificationItem[]>([]);
  const [testAssets, setTestAssets] = useState<TestAssetSummary[]>([]);

  const [section, setSection] = useState<NavSection>('downloads');
  const [statusFilter, setStatusFilter] = useState<StatusFilter>('all');
  const [categoryFilter, setCategoryFilter] = useState<FileCategory | 'all'>('all');
  const [searchQuery, setSearchQuery] = useState('');
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [addModalState, setAddModalState] = useState<{
    open: boolean;
    mode: 'single' | 'batch';
    initialUrl: string;
  }>({ open: false, mode: 'single', initialUrl: '' });
  const [showAboutModal, setShowAboutModal] = useState(false);
  const [showNotifMenu, setShowNotifMenu] = useState(false);
  const [dragActive, setDragActive] = useState(false);
  const [mobileMenuOpen, setMobileMenuOpen] = useState(false);
  const [notice, setNotice] = useState<string | null>(null);
  const [initialLoaded, setInitialLoaded] = useState(false);
  const [isOnline, setIsOnline] = useState<boolean>(
    typeof navigator !== 'undefined' ? navigator.onLine : true
  );

  const importInputRef = useRef<HTMLInputElement | null>(null);

  const showNotice = useCallback((msg: string) => {
    setNotice(msg);
  }, []);

  useEffect(() => {
    if (!notice) return;
    const t = setTimeout(() => setNotice(null), 3500);
    return () => clearTimeout(t);
  }, [notice]);

  useEffect(() => {
    const onOnline = () => setIsOnline(true);
    const onOffline = () => setIsOnline(false);
    window.addEventListener('online', onOnline);
    window.addEventListener('offline', onOffline);
    return () => {
      window.removeEventListener('online', onOnline);
      window.removeEventListener('offline', onOffline);
    };
  }, []);

  const refreshState = useCallback(async () => {
    try {
      const state = await fetchAppState();
      setDownloads(state.downloads);
      setSchedules(state.schedules);
      setSettings(state.settings);
      setStats(state.stats);
      setNotifications(state.notifications || []);
      setTestAssets(state.testAssets);
      setInitialLoaded(true);
    } catch {
      // Ignore transient poll errors
    }
  }, []);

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
    if (section === 'browsers') return 'Browser Extensions';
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

  const handleUpdateDownload = async (
    id: string,
    patch: { priority?: number; speedLimitBps?: number }
  ) => {
    try {
      await updateDownload(id, patch);
      await refreshState();
      showNotice('Updated download transfer settings.');
    } catch (err) {
      showNotice(err instanceof Error ? err.message : 'Failed to update download.');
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

  const handleClearNotifications = async () => {
    try {
      await clearNotifications();
      setNotifications([]);
      setShowNotifMenu(false);
    } catch {
      // ignore
    }
  };

  const handleDropUrl = (e: React.DragEvent<HTMLDivElement>) => {
    e.preventDefault();
    setDragActive(false);
    const uri = e.dataTransfer.getData('text/uri-list') || e.dataTransfer.getData('text/plain');
    const firstUrl = uri
      .split(/\r?\n/)
      .map((l) => l.trim())
      .find((l) => l.startsWith('http://') || l.startsWith('https://'));
    if (firstUrl) {
      setAddModalState({ open: true, mode: 'single', initialUrl: firstUrl });
    }
  };

  return (
    <div
      onDragOver={(e) => {
        if (e.dataTransfer.types.includes('text/uri-list') || e.dataTransfer.types.includes('text/plain')) {
          e.preventDefault();
          if (!dragActive) setDragActive(true);
        }
      }}
      onDragLeave={(e) => {
        if (e.currentTarget === e.target) setDragActive(false);
      }}
      onDrop={handleDropUrl}
      className="relative flex h-screen w-full overflow-hidden bg-slate-50 text-slate-900 dark:bg-[#0B1120] dark:text-slate-100"
    >
      {dragActive && (
        <div className="pointer-events-none fixed inset-0 z-50 flex items-center justify-center bg-blue-950/70 p-6">
          <div className="rounded-lg border-2 border-dashed border-blue-400 bg-slate-900/90 px-8 py-6 text-center text-sm font-medium text-white">
            Drop an HTTP or HTTPS URL anywhere to add it to RDM
          </div>
        </div>
      )}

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
        onOpenAbout={() => setShowAboutModal(true)}
      />

      <div className="flex min-w-0 flex-1 flex-col overflow-hidden">
        {/* Top Bar */}
        <header className="flex h-14 shrink-0 items-center justify-between gap-3 border-b border-slate-200 bg-white px-4 sm:px-6 dark:border-slate-800 dark:bg-[#0F172A]">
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
            {/* Notifications Popover */}
            <div className="relative">
              <button
                type="button"
                onClick={() => setShowNotifMenu((prev) => !prev)}
                aria-label="Notifications"
                className="inline-flex items-center gap-1.5 rounded-md border border-slate-200 p-2 text-slate-600 hover:bg-slate-100 hover:text-slate-900 dark:border-slate-700 dark:text-slate-300 dark:hover:bg-slate-800 dark:hover:text-slate-100 transition-colors"
              >
                <Bell className="h-4 w-4" />
                {notifications.length > 0 && (
                  <span className="font-mono text-[11px] font-semibold tabular-nums text-blue-600 dark:text-blue-400">
                    {notifications.length}
                  </span>
                )}
              </button>

              {showNotifMenu && (
                <div
                  role="region"
                  aria-label="Notification history"
                  className="absolute right-0 mt-2 w-80 rounded-lg border border-slate-200 bg-white shadow-lg z-40 dark:border-slate-800 dark:bg-[#0F172A]"
                >
                  <div className="flex items-center justify-between border-b border-slate-200 px-3.5 py-2.5 dark:border-slate-800">
                    <span className="text-xs font-semibold text-slate-900 dark:text-slate-100">
                      Notifications
                    </span>
                    {notifications.length > 0 && (
                      <button
                        type="button"
                        onClick={handleClearNotifications}
                        className="text-xs font-medium text-blue-600 hover:underline dark:text-blue-400"
                      >
                        Clear all
                      </button>
                    )}
                  </div>
                  <div className="max-h-72 overflow-y-auto divide-y divide-slate-100 dark:divide-slate-800/80">
                    {notifications.length === 0 ? (
                      <div className="px-3.5 py-6 text-center text-xs text-slate-500 dark:text-slate-400">
                        No transfer or schedule events yet.
                      </div>
                    ) : (
                      notifications.map((n) => (
                        <div key={n.id} className="px-3.5 py-2.5 text-xs">
                          <div className="flex items-center justify-between gap-2">
                            <span className="font-medium text-slate-900 dark:text-slate-100">
                              {n.title}
                            </span>
                            <span className="font-mono text-[11px] tabular-nums text-slate-400">
                              {new Date(n.timestamp).toLocaleTimeString([], {
                                hour: '2-digit',
                                minute: '2-digit',
                              })}
                            </span>
                          </div>
                          <p className="mt-0.5 truncate text-slate-500 dark:text-slate-400">
                            {n.detail}
                          </p>
                        </div>
                      ))
                    )}
                  </div>
                </div>
              )}
            </div>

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
              onClick={() => setAddModalState({ open: true, mode: 'batch', initialUrl: '' })}
              className="hidden sm:inline-flex items-center gap-1.5 rounded-md border border-slate-200 bg-white px-3 py-2 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:bg-slate-900 dark:text-slate-200 dark:hover:bg-slate-800 transition-colors whitespace-nowrap shrink-0"
            >
              <ListPlus className="h-3.5 w-3.5" />
              Add Batch
            </button>

            <button
              type="button"
              onClick={() => setAddModalState({ open: true, mode: 'single', initialUrl: '' })}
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
                  onAddFirst={() =>
                    setAddModalState({ open: true, mode: 'single', initialUrl: '' })
                  }
                />
              )}

              {/* Selected Download Multi-Segment Inspector */}
              {selectedDownload && (
                <SegmentInspector
                  item={selectedDownload}
                  onClose={() => setSelectedId(null)}
                  onSplitSegment={(id) => handleRowAction(id, 'split')}
                  onUpdateDownload={handleUpdateDownload}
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

          {section === 'browsers' && (
            <BrowserIntegrationView
              testAssets={testAssets}
              onQueuedUrl={(msg, selectId) => {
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

        {/* Bottom Status Bar */}
        <footer className="flex h-8 shrink-0 items-center justify-between gap-4 border-t border-slate-200 bg-white px-4 text-[11px] text-slate-500 sm:px-6 dark:border-slate-800 dark:bg-[#0F172A] dark:text-slate-400">
          <div className="flex items-center gap-4 font-mono tabular-nums truncate">
            <span>Speed: {stats.aggregateSpeedBps > 0 ? formatSpeed(stats.aggregateSpeedBps) : '0 B/s'}</span>
            <span>Active: {stats.activeCount}</span>
            <span className="hidden sm:inline">
              Total Downloaded: {formatBytes(stats.totalBytesCompleted)}
            </span>
          </div>
          <div className="flex items-center gap-3 shrink-0">
            <span className="hidden md:inline font-mono">
              Limit:{' '}
              {settings.globalSpeedLimitBps > 0
                ? formatSpeed(settings.globalSpeedLimitBps)
                : 'Unlimited'}
            </span>
            <span>{isOnline ? 'Network Online' : 'Network Offline'}</span>
          </div>
        </footer>
      </div>

      {addModalState.open && (
        <AddDownloadModal
          defaultConnections={settings.defaultConnections}
          testAssets={testAssets}
          initialMode={addModalState.mode}
          initialUrl={addModalState.initialUrl}
          onClose={() => setAddModalState({ open: false, mode: 'single', initialUrl: '' })}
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

      {showAboutModal && <AboutModal onClose={() => setShowAboutModal(false)} />}
    </div>
  );
};
