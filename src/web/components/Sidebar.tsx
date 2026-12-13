import React from 'react';
import {
  AlertCircle,
  Archive,
  CalendarClock,
  CheckCircle2,
  Code2,
  Download,
  FileText,
  Film,
  Folder,
  Globe,
  Image,
  Info,
  Layers,
  Music,
  Package,
  PauseCircle,
  Radio,
  Settings,
  X,
} from 'lucide-react';
import type { DownloadItem, FileCategory } from '../../rdm/types';
import { ALL_CATEGORIES } from '../../rdm/fileCategorizer';

export type NavSection = 'downloads' | 'media' | 'scheduler' | 'browsers' | 'settings';
export type StatusFilter = 'all' | 'active' | 'queued' | 'completed' | 'paused' | 'failed';

interface SidebarProps {
  section: NavSection;
  statusFilter: StatusFilter;
  categoryFilter: FileCategory | 'all';
  downloads: DownloadItem[];
  mobileOpen: boolean;
  onCloseMobile: () => void;
  onSelectDownloads: (status: StatusFilter, category: FileCategory | 'all') => void;
  onSelectSection: (section: NavSection) => void;
  onOpenAbout: () => void;
}

const CATEGORY_ICONS: Record<FileCategory, React.FC<{ className?: string }>> = {
  Documents: FileText,
  Videos: Film,
  Music: Music,
  Programs: Package,
  Archives: Archive,
  Images: Image,
  Development: Code2,
  Other: Folder,
};

export const Sidebar: React.FC<SidebarProps> = ({
  section,
  statusFilter,
  categoryFilter,
  downloads,
  mobileOpen,
  onCloseMobile,
  onSelectDownloads,
  onSelectSection,
  onOpenAbout,
}) => {
  const counts = {
    all: downloads.length,
    active: downloads.filter((d) =>
      d.status === 'downloading' || d.status === 'probing' || d.status === 'verifying'
    ).length,
    queued: downloads.filter((d) => d.status === 'queued').length,
    completed: downloads.filter((d) => d.status === 'completed').length,
    paused: downloads.filter((d) => d.status === 'paused').length,
    failed: downloads.filter((d) => d.status === 'failed' || d.status === 'cancelled').length,
  };

  const categoryCounts = ALL_CATEGORIES.reduce<Record<FileCategory, number>>(
    (acc, cat) => {
      acc[cat] = downloads.filter((d) => d.category === cat).length;
      return acc;
    },
    {} as Record<FileCategory, number>
  );

  const navItems: Array<{
    id: StatusFilter;
    label: string;
    count: number;
    icon: React.FC<{ className?: string }>;
  }> = [
    { id: 'all', label: 'All Downloads', count: counts.all, icon: Layers },
    { id: 'active', label: 'Downloading', count: counts.active, icon: Download },
    { id: 'queued', label: 'Queued', count: counts.queued, icon: CalendarClock },
    { id: 'completed', label: 'Completed', count: counts.completed, icon: CheckCircle2 },
    { id: 'paused', label: 'Paused', count: counts.paused, icon: PauseCircle },
    { id: 'failed', label: 'Failed', count: counts.failed, icon: AlertCircle },
  ];

  const toolItems: Array<{
    id: NavSection;
    label: string;
    icon: React.FC<{ className?: string }>;
  }> = [
    { id: 'media', label: 'Media Inspector', icon: Radio },
    { id: 'scheduler', label: 'Scheduler', icon: CalendarClock },
    { id: 'browsers', label: 'Browser Extensions', icon: Globe },
    { id: 'settings', label: 'Settings', icon: Settings },
  ];

  const content = (
    <aside
      aria-label="Primary navigation"
      className="flex h-full w-64 shrink-0 flex-col border-r border-slate-200 bg-white dark:border-slate-800 dark:bg-[#0F172A]"
    >
      {/* Brand header */}
      <div className="flex h-14 items-center justify-between border-b border-slate-200 px-4 dark:border-slate-800">
        <button
          type="button"
          onClick={() => {
            onSelectDownloads('all', 'all');
            onCloseMobile();
          }}
          className="flex items-center gap-2.5 text-left focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-blue-500 rounded-md"
        >
          <img
            src="/rdm.svg"
            alt="RDM icon"
            className="h-7 w-7 shrink-0"
          />
          <span className="text-[15px] font-bold tracking-tight text-slate-900 dark:text-slate-50 whitespace-nowrap">
            RDM Manager
          </span>
        </button>
        <button
          type="button"
          onClick={onCloseMobile}
          aria-label="Close sidebar"
          className="rounded-md p-1.5 text-slate-500 hover:bg-slate-100 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800 dark:hover:text-slate-100 lg:hidden"
        >
          <X className="h-4 w-4" />
        </button>
      </div>

      {/* Scrollable navigation groups */}
      <nav className="flex-1 overflow-y-auto px-3 py-4 space-y-6">
        {/* Queue Views */}
        <div>
          <p className="px-2.5 pb-1.5 text-xs font-medium text-slate-500 dark:text-slate-400">
            Queue
          </p>
          <div className="space-y-0.5">
            {navItems.map((item) => {
              const Icon = item.icon;
              const isActive =
                section === 'downloads' &&
                statusFilter === item.id &&
                categoryFilter === 'all';
              return (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => {
                    onSelectDownloads(item.id, 'all');
                    onCloseMobile();
                  }}
                  className={`flex w-full items-center justify-between rounded-md px-2.5 py-2 text-[13px] font-medium transition-colors whitespace-nowrap ${
                    isActive
                      ? 'bg-blue-600/10 text-blue-700 dark:bg-blue-500/15 dark:text-blue-300'
                      : 'text-slate-700 hover:bg-slate-100 hover:text-slate-950 dark:text-slate-300 dark:hover:bg-slate-800/70 dark:hover:text-white'
                  }`}
                >
                  <span className="flex items-center gap-2.5 truncate">
                    <Icon className="h-4 w-4 shrink-0 opacity-80" />
                    <span className="truncate">{item.label}</span>
                  </span>
                  <span className="font-mono text-xs tabular-nums text-slate-500 dark:text-slate-400">
                    {item.count}
                  </span>
                </button>
              );
            })}
          </div>
        </div>

        {/* File Categories */}
        <div>
          <p className="px-2.5 pb-1.5 text-xs font-medium text-slate-500 dark:text-slate-400">
            Categories
          </p>
          <div className="space-y-0.5">
            {ALL_CATEGORIES.map((cat) => {
              const Icon = CATEGORY_ICONS[cat];
              const isActive = section === 'downloads' && categoryFilter === cat;
              return (
                <button
                  key={cat}
                  type="button"
                  onClick={() => {
                    onSelectDownloads('all', cat);
                    onCloseMobile();
                  }}
                  className={`flex w-full items-center justify-between rounded-md px-2.5 py-1.5 text-[13px] font-medium transition-colors whitespace-nowrap ${
                    isActive
                      ? 'bg-blue-600/10 text-blue-700 dark:bg-blue-500/15 dark:text-blue-300'
                      : 'text-slate-600 hover:bg-slate-100 hover:text-slate-950 dark:text-slate-400 dark:hover:bg-slate-800/70 dark:hover:text-slate-100'
                  }`}
                >
                  <span className="flex items-center gap-2.5 truncate">
                    <Icon className="h-3.5 w-3.5 shrink-0 opacity-75" />
                    <span className="truncate">{cat}</span>
                  </span>
                  <span className="font-mono text-xs tabular-nums text-slate-400 dark:text-slate-500">
                    {categoryCounts[cat]}
                  </span>
                </button>
              );
            })}
          </div>
        </div>

        {/* Tools */}
        <div>
          <p className="px-2.5 pb-1.5 text-xs font-medium text-slate-500 dark:text-slate-400">
            Tools
          </p>
          <div className="space-y-0.5">
            {toolItems.map((item) => {
              const Icon = item.icon;
              const isActive = section === item.id;
              return (
                <button
                  key={item.id}
                  type="button"
                  onClick={() => {
                    onSelectSection(item.id);
                    onCloseMobile();
                  }}
                  className={`flex w-full items-center gap-2.5 rounded-md px-2.5 py-2 text-[13px] font-medium transition-colors whitespace-nowrap ${
                    isActive
                      ? 'bg-blue-600/10 text-blue-700 dark:bg-blue-500/15 dark:text-blue-300'
                      : 'text-slate-700 hover:bg-slate-100 hover:text-slate-950 dark:text-slate-300 dark:hover:bg-slate-800/70 dark:hover:text-white'
                  }`}
                >
                  <Icon className="h-4 w-4 shrink-0 opacity-80" />
                  <span>{item.label}</span>
                </button>
              );
            })}
          </div>
        </div>
      </nav>

      {/* Footer About trigger */}
      <div className="border-t border-slate-200 p-3 dark:border-slate-800">
        <button
          type="button"
          onClick={() => {
            onOpenAbout();
            onCloseMobile();
          }}
          className="flex w-full items-center justify-between rounded-md px-2.5 py-2 text-xs font-medium text-slate-600 hover:bg-slate-100 hover:text-slate-900 dark:text-slate-400 dark:hover:bg-slate-800/70 dark:hover:text-slate-100 transition-colors"
        >
          <span className="flex items-center gap-2">
            <Info className="h-3.5 w-3.5 shrink-0 opacity-80" />
            <span>About RDM</span>
          </span>
          <span className="font-mono text-[11px] text-slate-400 dark:text-slate-500">v0.1.0</span>
        </button>
      </div>
    </aside>
  );

  return (
    <>
      <div className="hidden lg:block lg:h-full">{content}</div>
      {mobileOpen && (
        <div className="fixed inset-0 z-40 flex lg:hidden">
          <div
            className="fixed inset-0 bg-slate-950/60"
            onClick={onCloseMobile}
            aria-hidden="true"
          />
          <div className="relative z-10 h-full">{content}</div>
        </div>
      )}
    </>
  );
};
