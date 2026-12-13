import React, { useState } from 'react';
import { CalendarClock, Play, Plus, Trash2 } from 'lucide-react';
import type { DownloadItem, ScheduleAction, ScheduleRecord } from '../../rdm/types';
import { createSchedule, deleteSchedule, runScheduleNow, updateSchedule } from '../api';

interface SchedulerViewProps {
  schedules: ScheduleRecord[];
  downloads: DownloadItem[];
  onChanged: (message: string) => void;
}

const ACTION_LABELS: Record<ScheduleAction, string> = {
  start_queue: 'Start Queue',
  pause_all: 'Pause All Transfers',
  start_download: 'Start Specific Download',
};

function formatDateTimeLocal(epochMs: number): string {
  const d = new Date(epochMs);
  const pad = (n: number) => String(n).padStart(2, '0');
  return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}`;
}

export const SchedulerView: React.FC<SchedulerViewProps> = ({
  schedules,
  downloads,
  onChanged,
}) => {
  const [name, setName] = useState('');
  const [action, setAction] = useState<ScheduleAction>('start_queue');
  const [targetId, setTargetId] = useState('');
  const [triggerInput, setTriggerInput] = useState(
    formatDateTimeLocal(Date.now() + 3600_000)
  );
  const [repeatHours, setRepeatHours] = useState('24');
  const [error, setError] = useState('');

  const handleCreate = async (e: React.FormEvent) => {
    e.preventDefault();
    if (!name.trim()) {
      setError('Schedule name is required.');
      return;
    }
    const triggerMs = new Date(triggerInput).getTime();
    if (!Number.isFinite(triggerMs)) {
      setError('Choose a valid trigger date and time.');
      return;
    }
    setError('');
    try {
      await createSchedule({
        name: name.trim(),
        action,
        targetId: action === 'start_download' ? targetId : '',
        triggerAt: triggerMs,
        repeatIntervalSeconds: Math.max(0, Number(repeatHours) || 0) * 3600,
      });
      setName('');
      onChanged('Schedule created.');
    } catch (err) {
      setError(err instanceof Error ? err.message : 'Failed to create schedule.');
    }
  };

  const handleToggle = async (rec: ScheduleRecord) => {
    await updateSchedule(rec.id, { enabled: !rec.enabled });
    onChanged(`${rec.name} ${rec.enabled ? 'disabled' : 'enabled'}.`);
  };

  const handleRunNow = async (rec: ScheduleRecord) => {
    await runScheduleNow(rec.id);
    onChanged(`Executed schedule "${rec.name}".`);
  };

  const handleDelete = async (rec: ScheduleRecord) => {
    await deleteSchedule(rec.id);
    onChanged(`Removed schedule "${rec.name}".`);
  };

  return (
    <div className="space-y-6">
      {/* Create Schedule Form */}
      <form
        onSubmit={handleCreate}
        className="rounded-lg border border-slate-200 bg-white p-5 dark:border-slate-800 dark:bg-[#0F172A]"
      >
        <h2 className="text-base font-semibold text-slate-900 dark:text-slate-100">
          Create Queue Schedule
        </h2>
        <p className="mt-1 text-xs text-slate-500 dark:text-slate-400">
          Automate queue starts, off-peak transfers, or daytime pauses on one-shot or recurring intervals.
        </p>

        <div className="mt-4 grid grid-cols-1 gap-4 sm:grid-cols-2 lg:grid-cols-4">
          <div>
            <label
              htmlFor="sched-name-input"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Schedule Name
            </label>
            <input
              id="sched-name-input"
              type="text"
              value={name}
              onChange={(e) => setName(e.target.value)}
              placeholder="Nightly ISO Sync"
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="sched-action-select"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Action
            </label>
            <select
              id="sched-action-select"
              value={action}
              onChange={(e) => setAction(e.target.value as ScheduleAction)}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            >
              <option value="start_queue">Start Queue</option>
              <option value="pause_all">Pause All Transfers</option>
              <option value="start_download">Start Specific Download</option>
            </select>
          </div>

          <div>
            <label
              htmlFor="sched-trigger-input"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Next Trigger Time
            </label>
            <input
              id="sched-trigger-input"
              type="datetime-local"
              value={triggerInput}
              onChange={(e) => setTriggerInput(e.target.value)}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs text-slate-900 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>

          <div>
            <label
              htmlFor="sched-repeat-input"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Repeat Every (hours, 0 = once)
            </label>
            <input
              id="sched-repeat-input"
              type="number"
              min={0}
              value={repeatHours}
              onChange={(e) => setRepeatHours(e.target.value)}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 font-mono text-xs tabular-nums text-slate-900 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            />
          </div>
        </div>

        {action === 'start_download' && (
          <div className="mt-4 max-w-md">
            <label
              htmlFor="sched-target-select"
              className="block text-xs font-medium text-slate-700 dark:text-slate-300"
            >
              Target Download
            </label>
            <select
              id="sched-target-select"
              value={targetId}
              onChange={(e) => setTargetId(e.target.value)}
              className="mt-1.5 w-full rounded-md border border-slate-300 bg-white px-3 py-2 text-xs text-slate-900 focus:border-blue-500 focus:outline-none dark:border-slate-700 dark:bg-slate-950 dark:text-slate-100"
            >
              <option value="">Select download…</option>
              {downloads.map((d) => (
                <option key={d.id} value={d.id}>
                  {d.filename} ({d.status})
                </option>
              ))}
            </select>
          </div>
        )}

        {error && <p className="mt-3 text-xs text-red-600 dark:text-red-400">{error}</p>}

        <div className="mt-4 flex justify-end">
          <button
            type="submit"
            className="inline-flex items-center gap-1.5 rounded-md bg-blue-600 px-4 py-2 text-xs font-medium text-white hover:bg-blue-700"
          >
            <Plus className="h-3.5 w-3.5" />
            Add Schedule
          </button>
        </div>
      </form>

      {/* Schedule List */}
      <div className="overflow-x-auto rounded-lg border border-slate-200 bg-white dark:border-slate-800 dark:bg-[#0F172A]">
        {schedules.length === 0 ? (
          <div className="flex flex-col items-center py-12 text-center">
            <CalendarClock className="h-7 w-7 text-slate-400" />
            <p className="mt-2 text-sm font-medium text-slate-700 dark:text-slate-300">
              No schedules configured
            </p>
          </div>
        ) : (
          <table className="w-full min-w-[680px] text-left text-xs">
            <thead>
              <tr className="border-b border-slate-200 bg-slate-50/70 text-slate-500 dark:border-slate-800 dark:bg-slate-900/50 dark:text-slate-400">
                <th className="py-2.5 pl-4 pr-3 font-medium">Schedule</th>
                <th className="px-3 py-2.5 font-medium">Action</th>
                <th className="px-3 py-2.5 font-medium">Next Trigger</th>
                <th className="px-3 py-2.5 font-medium">Cadence</th>
                <th className="px-3 py-2.5 font-medium">State</th>
                <th className="py-2.5 pl-3 pr-4 text-right font-medium">Controls</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-slate-200/80 dark:divide-slate-800/80">
              {schedules.map((rec) => (
                <tr key={rec.id} className="text-slate-700 dark:text-slate-300">
                  <td className="py-3 pl-4 pr-3 font-semibold text-slate-900 dark:text-slate-100">
                    {rec.name}
                  </td>
                  <td className="px-3 py-3">{ACTION_LABELS[rec.action]}</td>
                  <td className="px-3 py-3 font-mono tabular-nums text-slate-600 dark:text-slate-400">
                    {new Date(rec.triggerAt).toLocaleString()}
                  </td>
                  <td className="px-3 py-3 font-mono tabular-nums text-slate-500 dark:text-slate-400">
                    {rec.repeatIntervalSeconds > 0
                      ? `Every ${Math.round(rec.repeatIntervalSeconds / 3600)}h`
                      : 'One-shot'}
                  </td>
                  <td className="px-3 py-3">
                    <button
                      type="button"
                      onClick={() => handleToggle(rec)}
                      className={`text-xs font-medium ${
                        rec.enabled
                          ? 'text-emerald-600 dark:text-emerald-400'
                          : 'text-slate-500 dark:text-slate-400'
                      }`}
                    >
                      {rec.enabled ? 'Enabled' : 'Disabled'}
                    </button>
                  </td>
                  <td className="py-3 pl-3 pr-4 text-right whitespace-nowrap">
                    <div className="inline-flex items-center gap-1.5">
                      <button
                        type="button"
                        onClick={() => handleRunNow(rec)}
                        aria-label={`Run ${rec.name} now`}
                        className="inline-flex items-center gap-1 rounded border border-slate-200 px-2.5 py-1 text-xs font-medium text-slate-700 hover:bg-slate-50 dark:border-slate-700 dark:text-slate-200 dark:hover:bg-slate-800"
                      >
                        <Play className="h-3 w-3" />
                        Run Now
                      </button>
                      <button
                        type="button"
                        onClick={() => handleDelete(rec)}
                        aria-label={`Delete schedule ${rec.name}`}
                        className="rounded p-1.5 text-slate-500 hover:bg-red-50 hover:text-red-600 dark:text-slate-400 dark:hover:bg-red-950/50 dark:hover:text-red-400"
                      >
                        <Trash2 className="h-3.5 w-3.5" />
                      </button>
                    </div>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        )}
      </div>
    </div>
  );
};
