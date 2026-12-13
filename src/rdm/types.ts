export type DownloadStatus =
  | 'queued'
  | 'probing'
  | 'downloading'
  | 'paused'
  | 'verifying'
  | 'completed'
  | 'failed'
  | 'cancelled';

export type SegmentState = 'pending' | 'downloading' | 'completed' | 'failed';

export type FileCategory =
  | 'Documents'
  | 'Videos'
  | 'Music'
  | 'Programs'
  | 'Archives'
  | 'Images'
  | 'Development'
  | 'Other';

export interface DownloadSegment {
  index: number;
  startOffset: number;
  currentOffset: number;
  endOffset: number;
  state: SegmentState;
  speedBps?: number;
}

export interface DownloadItem {
  id: string;
  url: string;
  effectiveUrl: string;
  destinationDir: string;
  filename: string;
  category: FileCategory;
  mimeType: string;
  etag: string;
  lastModified: string;
  expectedSha256: string;
  actualSha256: string;
  sha256Verified: 'none' | 'matched' | 'mismatch';
  totalBytes: number; // -1 if unknown
  downloadedBytes: number;
  speedBps: number;
  status: DownloadStatus;
  supportsRanges: boolean;
  maxConnections: number;
  speedLimitBps: number; // 0 = unlimited
  priority: number;
  errorMessage: string;
  retryCount: number;
  createdAt: number;
  updatedAt: number;
  completedAt: number;
  segments: DownloadSegment[];
  hasLocalFile?: boolean;
}

export type OverwritePolicy = 'auto_rename' | 'ask' | 'overwrite' | 'skip';
export type ThemeMode = 'system' | 'light' | 'dark';
export type ProxyMode = 'system' | 'none' | 'manual_http' | 'manual_socks5';

export interface ProxySettings {
  mode: ProxyMode;
  host: string;
  port: number;
  username: string;
  password: string;
}

export interface AppSettings {
  defaultDownloadDir: string;
  organizeByCategory: boolean;
  categoryFolders: Record<FileCategory, string>;
  maxSimultaneousDownloads: number;
  defaultConnections: number;
  globalSpeedLimitBps: number;
  overwritePolicy: OverwritePolicy;
  themeMode: ThemeMode;
  monitorClipboard: boolean;
  showNotifications: boolean;
  maxRetries: number;
  retryDelaySeconds: number;
  connectTimeoutSeconds: number;
  userAgent: string;
  proxy: ProxySettings;
}

export interface NotificationItem {
  id: string;
  kind: 'completed' | 'failed' | 'schedule' | 'info';
  title: string;
  detail: string;
  timestamp: number;
}

export interface BrowserManifestEntry {
  browser: 'chrome' | 'edge' | 'firefox';
  label: string;
  extensionDir: string;
  linuxManifestPath: string;
  windowsRegistryKey: string;
  manifestJson: Record<string, unknown>;
}

export type ScheduleAction = 'start_queue' | 'pause_all' | 'start_download';

export interface ScheduleRecord {
  id: string;
  name: string;
  action: ScheduleAction;
  targetId: string;
  triggerAt: number; // epoch ms
  repeatIntervalSeconds: number;
  enabled: boolean;
  lastRunAt: number;
}

export type MediaSourceType =
  | 'direct_media'
  | 'hls_playlist'
  | 'dash_manifest'
  | 'unsupported_or_protected';

export interface MediaVariant {
  id: string;
  label: string;
  url: string;
  mimeType: string;
  codecs: string;
  width: number;
  height: number;
  bandwidthBps: number;
  isAudioOnly: boolean;
  segmentUrls: string[];
}

export interface MediaInspectResult {
  sourceType: MediaSourceType;
  sourceUrl: string;
  title: string;
  containerFormat: string;
  durationMs: number;
  drmProtected: boolean;
  statusExplanation: string;
  variants: MediaVariant[];
}

export interface ProbeResult {
  url: string;
  effectiveUrl: string;
  filename: string;
  category: FileCategory;
  mimeType: string;
  totalBytes: number;
  supportsRanges: boolean;
  etag: string;
  lastModified: string;
  statusCode: number;
  expectedSha256?: string;
}

export interface DownloadStatistics {
  totalCount: number;
  completedCount: number;
  activeCount: number;
  queuedCount: number;
  pausedCount: number;
  failedCount: number;
  totalBytesCompleted: number;
  aggregateSpeedBps: number;
}

export const DEFAULT_CATEGORY_FOLDERS: Record<FileCategory, string> = {
  Documents: 'Documents',
  Videos: 'Videos',
  Music: 'Music',
  Programs: 'Programs',
  Archives: 'Archives',
  Images: 'Images',
  Development: 'Development',
  Other: 'Other',
};

export const DEFAULT_SETTINGS: AppSettings = {
  defaultDownloadDir: '~/Downloads/RDM',
  organizeByCategory: true,
  categoryFolders: { ...DEFAULT_CATEGORY_FOLDERS },
  maxSimultaneousDownloads: 3,
  defaultConnections: 8,
  globalSpeedLimitBps: 0,
  overwritePolicy: 'auto_rename',
  themeMode: 'dark',
  monitorClipboard: true,
  showNotifications: true,
  maxRetries: 5,
  retryDelaySeconds: 5,
  connectTimeoutSeconds: 20,
  userAgent: 'RDM/0.1.0',
  proxy: {
    mode: 'system',
    host: '',
    port: 8080,
    username: '',
    password: '',
  },
};
