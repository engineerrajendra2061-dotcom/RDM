import type {
  AppSettings,
  BrowserManifestEntry,
  DownloadItem,
  DownloadStatistics,
  MediaInspectResult,
  NotificationItem,
  ProbeResult,
  ScheduleAction,
  ScheduleRecord,
} from '../rdm/types';

export interface TestAssetSummary {
  slug: string;
  filename: string;
  sizeBytes: number;
  mimeType: string;
  description: string;
  sha256: string;
  url: string;
}

export interface AppStateResponse {
  downloads: DownloadItem[];
  schedules: ScheduleRecord[];
  settings: AppSettings;
  stats: DownloadStatistics;
  notifications: NotificationItem[];
  testAssets: TestAssetSummary[];
}

export class DuplicateDownloadError extends Error {
  existingId: string;
  existingFilename: string;

  constructor(message: string, existingId: string, existingFilename: string) {
    super(message);
    this.name = 'DuplicateDownloadError';
    this.existingId = existingId;
    this.existingFilename = existingFilename;
  }
}

async function handleJson<T>(resp: Response): Promise<T> {
  const data = await resp.json().catch(() => ({}));
  if (!resp.ok) {
    if (resp.status === 409 && data.isDuplicate) {
      throw new DuplicateDownloadError(
        data.error || 'Duplicate URL detected',
        data.existingId || '',
        data.existingFilename || ''
      );
    }
    throw new Error(data.error || `Request failed (${resp.status})`);
  }
  return data as T;
}

export async function fetchAppState(): Promise<AppStateResponse> {
  const resp = await fetch('/api/state');
  return handleJson<AppStateResponse>(resp);
}

export async function clearNotifications(): Promise<void> {
  const resp = await fetch('/api/notifications/clear', { method: 'POST' });
  await handleJson(resp);
}

export async function fetchBrowserManifests(
  extensionId?: string
): Promise<{ manifests: BrowserManifestEntry[] }> {
  const query = extensionId ? `?extensionId=${encodeURIComponent(extensionId)}` : '';
  const resp = await fetch(`/api/browser/manifests${query}`);
  return handleJson<{ manifests: BrowserManifestEntry[] }>(resp);
}

export async function probeUrl(url: string): Promise<ProbeResult> {
  const resp = await fetch('/api/probe', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ url }),
  });
  return handleJson<ProbeResult>(resp);
}

export async function createDownload(payload: {
  url: string;
  effectiveUrl?: string;
  filename?: string;
  mimeType?: string;
  totalBytes?: number;
  supportsRanges?: boolean;
  etag?: string;
  lastModified?: string;
  maxConnections?: number;
  expectedSha256?: string;
  speedLimitBps?: number;
  priority?: number;
  startImmediately?: boolean;
  allowDuplicate?: boolean;
}): Promise<DownloadItem> {
  const resp = await fetch('/api/downloads', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  return handleJson<DownloadItem>(resp);
}

export async function updateDownload(
  id: string,
  patch: { priority?: number; speedLimitBps?: number }
): Promise<DownloadItem> {
  const resp = await fetch(`/api/downloads/${encodeURIComponent(id)}`, {
    method: 'PATCH',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(patch),
  });
  return handleJson<DownloadItem>(resp);
}

export async function createBatchDownloads(
  text: string,
  startImmediately: boolean
): Promise<{ added: DownloadItem[]; rejected: Array<{ url: string; error: string }> }> {
  const resp = await fetch('/api/downloads/batch', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ text, startImmediately }),
  });
  return handleJson(resp);
}

export async function downloadAction(
  id: string,
  action: 'pause' | 'resume' | 'retry' | 'split'
): Promise<unknown> {
  const resp = await fetch(`/api/downloads/${encodeURIComponent(id)}/${action}`, {
    method: 'POST',
  });
  return handleJson(resp);
}

export async function deleteDownload(id: string): Promise<void> {
  const resp = await fetch(`/api/downloads/${encodeURIComponent(id)}`, {
    method: 'DELETE',
  });
  await handleJson(resp);
}

export async function bulkQueueAction(
  action: 'start-all' | 'pause-all' | 'clear-completed'
): Promise<unknown> {
  const resp = await fetch(`/api/downloads/${action}`, { method: 'POST' });
  return handleJson(resp);
}

export async function importHistoryJson(payload: unknown): Promise<{ imported: number }> {
  const resp = await fetch('/api/history/import', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  return handleJson(resp);
}

export async function inspectMedia(
  url: string,
  manifestText?: string
): Promise<MediaInspectResult> {
  const resp = await fetch('/api/media/inspect', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ url, manifestText }),
  });
  return handleJson<MediaInspectResult>(resp);
}

export async function createSchedule(payload: {
  name: string;
  action: ScheduleAction;
  targetId?: string;
  triggerAt: number;
  repeatIntervalSeconds: number;
}): Promise<ScheduleRecord> {
  const resp = await fetch('/api/schedules', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(payload),
  });
  return handleJson<ScheduleRecord>(resp);
}

export async function updateSchedule(
  id: string,
  patch: Partial<ScheduleRecord>
): Promise<ScheduleRecord> {
  const resp = await fetch(`/api/schedules/${encodeURIComponent(id)}`, {
    method: 'PATCH',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(patch),
  });
  return handleJson<ScheduleRecord>(resp);
}

export async function runScheduleNow(id: string): Promise<ScheduleRecord> {
  const resp = await fetch(`/api/schedules/${encodeURIComponent(id)}/run-now`, {
    method: 'POST',
  });
  return handleJson<ScheduleRecord>(resp);
}

export async function deleteSchedule(id: string): Promise<void> {
  const resp = await fetch(`/api/schedules/${encodeURIComponent(id)}`, {
    method: 'DELETE',
  });
  await handleJson(resp);
}

export async function updateSettings(patch: Partial<AppSettings>): Promise<AppSettings> {
  const resp = await fetch('/api/settings', {
    method: 'PATCH',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify(patch),
  });
  return handleJson<AppSettings>(resp);
}
