import React, { useEffect, useState } from 'react';
import { Save } from 'lucide-react';
import type { AppSettings, OverwritePolicy, ProxyMode, ThemeMode } from '../../rdm/types';
import { ALL_CATEGORIES } from '../../rdm/fileCategorizer';
import { updateSettings } from '../api';

interface SettingsViewProps {
  settings: AppSettings;
  onSaved: (updated: AppSettings) => void;
}

export const SettingsView: React.FC<SettingsViewProps> = ({ settings, onSaved }) => {
  const [draft, setDraft] = useState<AppSettings>(settings);
  const [saving, setSaving] = useState(false);

  useEffect(() => {
    setDraft(settings);
  }, [settings]);

  const handleSave = async (e: React.FormEvent) => {
    e.preventDefault();
    setSaving(true);
    try {
      const updated = await updateSettings(draft);
      onSaved(updated);
    } finally {
      setSaving(false);
    }
  };

  return (
    <form onSubmit={handleSave} className="max-w-3xl space-y-6">
      {/* Queue & Connections */}
      <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <h2 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
          Transfer Engine &amp; Concurrency
        </h2>
        <div className="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-3">
          <div>
            <label
              htmlFor="set-max-sim"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Max Simultaneous Downloads
            </label>
            <input
              id="set-max-sim"
              type="number"
              min={1}
              max={10}
              value={draft.maxSimultaneousDownloads}
              onChange={(e) =>
                setDraft({ ...draft, maxSimultaneousDownloads: Number(e.target.value) || 1 })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs tabular-nums text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="set-default-conn"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Default Segments per File (1–16)
            </label>
            <input
              id="set-default-conn"
              type="number"
              min={1}
              max={16}
              value={draft.defaultConnections}
              onChange={(e) =>
                setDraft({ ...draft, defaultConnections: Number(e.target.value) || 1 })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs tabular-nums text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="set-speed-limit"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Global Speed Limit (KiB/s, 0 = off)
            </label>
            <input
              id="set-speed-limit"
              type="number"
              min={0}
              value={Math.round(draft.globalSpeedLimitBps / 1024)}
              onChange={(e) =>
                setDraft({
                  ...draft,
                  globalSpeedLimitBps: Math.max(0, Number(e.target.value) || 0) * 1024,
                })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs tabular-nums text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>
        </div>
      </section>

      {/* Storage & Categories */}
      <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <h2 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
          Files &amp; Category Routing
        </h2>
        <div className="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-2">
          <div>
            <label
              htmlFor="set-download-dir"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Default Download Folder Label
            </label>
            <input
              id="set-download-dir"
              type="text"
              value={draft.defaultDownloadDir}
              onChange={(e) => setDraft({ ...draft, defaultDownloadDir: e.target.value })}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="set-overwrite"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Duplicate File Policy
            </label>
            <select
              id="set-overwrite"
              value={draft.overwritePolicy}
              onChange={(e) =>
                setDraft({ ...draft, overwritePolicy: e.target.value as OverwritePolicy })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            >
              <option value="auto_rename">Auto-Rename</option>
              <option value="ask">Ask Before Overwriting</option>
              <option value="overwrite">Overwrite Existing</option>
              <option value="skip">Skip Existing</option>
            </select>
          </div>
        </div>

        <label className="mt-4 flex items-center gap-2 text-xs text-slate-700 dark:text-slate-300 cursor-pointer">
          <input
            type="checkbox"
            checked={draft.organizeByCategory}
            onChange={(e) => setDraft({ ...draft, organizeByCategory: e.target.checked })}
            className="rounded border-slate-300 accent-blue-600"
          />
          <span>Organize downloads into category subfolders (Documents, Videos, Archives, Programs, etc.)</span>
        </label>

        {draft.organizeByCategory && (
          <div className="mt-4 grid grid-cols-2 gap-3 border-t border-slate-200 pt-4 sm:grid-cols-4 dark:border-slate-800">
            {ALL_CATEGORIES.map((cat) => (
              <div key={cat}>
                <label
                  htmlFor={`set-cat-${cat}`}
                  className="block text-[11px] font-medium text-slate-500 dark:text-slate-400"
                >
                  {cat}
                </label>
                <input
                  id={`set-cat-${cat}`}
                  type="text"
                  value={draft.categoryFolders?.[cat] ?? cat}
                  onChange={(e) =>
                    setDraft({
                      ...draft,
                      categoryFolders: {
                        ...draft.categoryFolders,
                        [cat]: e.target.value,
                      },
                    })
                  }
                  className="mt-1 w-full rounded-md border border-slate-300 bg-white px-2.5 py-1.5 font-mono text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
                />
              </div>
            ))}
          </div>
        )}
      </section>

      {/* Network & Appearance */}
      <section className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]">
        <h2 className="text-sm font-semibold text-slate-900 dark:text-slate-100">
          Network, Proxy &amp; Appearance
        </h2>
        <div className="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-3">
          <div>
            <label
              htmlFor="set-user-agent"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              HTTP User-Agent
            </label>
            <input
              id="set-user-agent"
              type="text"
              value={draft.userAgent}
              onChange={(e) => setDraft({ ...draft, userAgent: e.target.value })}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="set-proxy-mode"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Proxy Mode
            </label>
            <select
              id="set-proxy-mode"
              value={draft.proxy.mode}
              onChange={(e) =>
                setDraft({
                  ...draft,
                  proxy: { ...draft.proxy, mode: e.target.value as ProxyMode },
                })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            >
              <option value="system">System Proxy</option>
              <option value="none">Direct (No Proxy)</option>
              <option value="manual_http">Manual HTTP</option>
              <option value="manual_socks5">Manual SOCKS5</option>
            </select>
          </div>

          <div>
            <label
              htmlFor="set-theme-mode"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Interface Theme
            </label>
            <select
              id="set-theme-mode"
              value={draft.themeMode}
              onChange={(e) =>
                setDraft({ ...draft, themeMode: e.target.value as ThemeMode })
              }
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            >
              <option value="dark">Dark</option>
              <option value="light">Light</option>
              <option value="system">Match System</option>
            </select>
          </div>
        </div>

        <div className="mt-4 flex flex-wrap gap-6 border-t border-slate-200 pt-4 dark:border-slate-800">
          <label className="flex items-center gap-2 text-xs text-slate-700 dark:text-slate-300 cursor-pointer">
            <input
              type="checkbox"
              checked={draft.monitorClipboard}
              onChange={(e) => setDraft({ ...draft, monitorClipboard: e.target.checked })}
              className="rounded border-slate-300 accent-blue-600"
            />
            <span>Monitor clipboard for downloadable URLs</span>
          </label>
          <label className="flex items-center gap-2 text-xs text-slate-700 dark:text-slate-300 cursor-pointer">
            <input
              type="checkbox"
              checked={draft.showNotifications}
              onChange={(e) => setDraft({ ...draft, showNotifications: e.target.checked })}
              className="rounded border-slate-300 accent-blue-600"
            />
            <span>Record completion and schedule notifications</span>
          </label>
        </div>
      </section>

      <div className="flex justify-end">
        <button
          type="submit"
          disabled={saving}
          className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700 disabled:opacity-50"
        >
          <Save className="h-3.5 w-3.5" />
          {saving ? 'Saving…' : 'Save Settings'}
        </button>
      </div>
    </form>
  );
};
