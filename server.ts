import crypto from 'node:crypto';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import express from 'express';
import { createServer as createViteServer } from 'vite';

import type {
  AppSettings,
  BrowserManifestEntry,
  DownloadItem,
  DownloadStatistics,
  FileCategory,
  NotificationItem,
  ProbeResult,
  ScheduleRecord,
} from './src/rdm/types.ts';
import { DEFAULT_CATEGORY_FOLDERS, DEFAULT_SETTINGS } from './src/rdm/types.ts';
import { validateAndParseUrl } from './src/rdm/urlValidator.ts';
import {
  extractContentDispositionFilename,
  sanitizeFilename,
} from './src/rdm/filenameSanitizer.ts';
import { categorizeFile } from './src/rdm/fileCategorizer.ts';
import {
  allSegmentsCompleted,
  computeTotalDownloaded,
  planInitialSegments,
  trySplitLargestSegment,
} from './src/rdm/segmentPlanner.ts';
import { inspectMediaContent } from './src/rdm/mediaParser.ts';
import { computeEwmaSpeed, parseUrlList } from './src/rdm/formatting.ts';

const PORT = 3000;
const HOST = '0.0.0.0';
const TMP_ROOT = path.join(os.tmpdir(), 'rdm-web-downloads');
fs.mkdirSync(TMP_ROOT, { recursive: true });

// Deterministic loopback test payloads so users can run real HTTP Range segmented downloads
// with authentic SHA-256 verification without relying on external internet hosts.
interface TestAssetDef {
  slug: string;
  filename: string;
  sizeBytes: number;
  mimeType: string;
  description: string;
  seed: string;
  chunkDelayMs: number;
  sha256: string;
}

function generateDeterministicBuffer(seed: string, sizeBytes: number): Buffer {
  const buf = Buffer.allocUnsafe(sizeBytes);
  const block = crypto.createHash('sha256').update(seed).digest();
  for (let offset = 0; offset < sizeBytes; offset += block.length) {
    const remaining = Math.min(block.length, sizeBytes - offset);
    block.copy(buf, offset, 0, remaining);
    // Slightly vary each 4KiB page so segments have distinct content
    if ((offset & 4095) === 0 && offset + 4 <= sizeBytes) {
      buf.writeUInt32BE(offset >>> 0, offset);
    }
  }
  return buf;
}

const TEST_ASSET_SPECS: Array<Omit<TestAssetDef, 'sha256'>> = [
  {
    slug: 'rdm-sdk-bundle',
    filename: 'rdm-core-sdk-0.1.0.tar.gz',
    sizeBytes: 2 * 1024 * 1024, // 2 MiB — completes in ~2s with 4 segments
    mimeType: 'application/gzip',
    description: '2 MiB archive · Supports HTTP Range (4 segments)',
    seed: 'rdm-core-sdk-0.1.0',
    chunkDelayMs: 45,
  },
  {
    slug: 'debian-netinst',
    filename: 'debian-13-netinst-amd64.iso',
    sizeBytes: 8 * 1024 * 1024, // 8 MiB — ~6s with 8 segments, ideal for pause/resume & segment splitting
    mimeType: 'application/x-iso9660-image',
    description: '8 MiB installer image · Supports HTTP Range (8 segments)',
    seed: 'debian-13-netinst-amd64',
    chunkDelayMs: 65,
  },
  {
    slug: 'sample-4k-clip',
    filename: 'open-cinema-reel-1080p.mp4',
    sizeBytes: 4 * 1024 * 1024, // 4 MiB
    mimeType: 'video/mp4',
    description: '4 MiB MP4 media sample · Supports HTTP Range',
    seed: 'open-cinema-reel-1080p',
    chunkDelayMs: 55,
  },
  {
    slug: 'architecture-spec',
    filename: 'RDM-Architecture-Guide.pdf',
    sizeBytes: 1536 * 1024, // 1.5 MiB
    mimeType: 'application/pdf',
    description: '1.5 MiB PDF document · Supports HTTP Range',
    seed: 'rdm-architecture-guide-pdf',
    chunkDelayMs: 35,
  },
];

const TEST_ASSET_BUFFERS = new Map<string, Buffer>();
const TEST_ASSETS: TestAssetDef[] = TEST_ASSET_SPECS.map((spec) => {
  const buf = generateDeterministicBuffer(spec.seed, spec.sizeBytes);
  const sha256 = crypto.createHash('sha256').update(buf).digest('hex');
  TEST_ASSET_BUFFERS.set(spec.slug, buf);
  return { ...spec, sha256 };
});

// In-memory state (mirrors SQLite DownloadRepository + SchedulerService + AppSettings)
let settings: AppSettings = structuredClone(DEFAULT_SETTINGS);
const downloads = new Map<string, DownloadItem>();
const schedules = new Map<string, ScheduleRecord>();
const activeControllers = new Map<string, AbortController>();
const localFiles = new Map<string, string>();
const notifications: NotificationItem[] = [];

function pushNotification(
  kind: NotificationItem['kind'],
  title: string,
  detail: string
) {
  notifications.unshift({
    id: `notif-${crypto.randomUUID().slice(0, 8)}`,
    kind,
    title,
    detail,
    timestamp: Date.now(),
  });
  if (notifications.length > 30) {
    notifications.length = 30;
  }
}

function resolveDestinationDir(category: FileCategory): string {
  const baseDir = settings.defaultDownloadDir || '~/Downloads/RDM';
  if (!settings.organizeByCategory) {
    return baseDir;
  }
  const sub = settings.categoryFolders?.[category]?.trim() || category;
  return `${baseDir}/${sub}`;
}

function seedInitialData() {
  const now = Date.now();
  const sdkAsset = TEST_ASSETS[0];
  const pdfAsset = TEST_ASSETS[3];
  const isoAsset = TEST_ASSETS[1];

  // Write the two seeded completed files to tmp so "Save File" works on them immediately
  const sdkPath = path.join(TMP_ROOT, sdkAsset.filename);
  const pdfPath = path.join(TMP_ROOT, pdfAsset.filename);
  fs.writeFileSync(sdkPath, TEST_ASSET_BUFFERS.get(sdkAsset.slug)!);
  fs.writeFileSync(pdfPath, TEST_ASSET_BUFFERS.get(pdfAsset.slug)!);

  const sdkSegments = planInitialSegments(sdkAsset.sizeBytes, 4).map((s) => ({
    ...s,
    currentOffset: s.endOffset + 1,
    state: 'completed' as const,
  }));

  const pdfSegments = planInitialSegments(pdfAsset.sizeBytes, 4).map((s) => ({
    ...s,
    currentOffset: s.endOffset + 1,
    state: 'completed' as const,
  }));

  // Partially downloaded paused item so users can test Resume or Split right away
  const pausedSegments = planInitialSegments(isoAsset.sizeBytes, 8).map((s, idx) => {
    const rangeLen = s.endOffset - s.startOffset + 1;
    if (idx < 3) {
      return { ...s, currentOffset: s.endOffset + 1, state: 'completed' as const };
    }
    if (idx < 6) {
      const done = Math.floor(rangeLen * 0.45);
      return { ...s, currentOffset: s.startOffset + done, state: 'pending' as const };
    }
    return { ...s, state: 'pending' as const };
  });
  const pausedDownloaded = computeTotalDownloaded(pausedSegments);

  const seeded: DownloadItem[] = [
    {
      id: 'dl-seed-iso',
      url: `http://127.0.0.1:${PORT}/api/test-assets/${isoAsset.slug}`,
      effectiveUrl: `http://127.0.0.1:${PORT}/api/test-assets/${isoAsset.slug}`,
      destinationDir: '~/Downloads/RDM/Programs',
      filename: isoAsset.filename,
      category: 'Programs',
      mimeType: isoAsset.mimeType,
      etag: `"${isoAsset.sha256.slice(0, 16)}"`,
      lastModified: new Date(now - 3600_000 * 4).toUTCString(),
      expectedSha256: isoAsset.sha256,
      actualSha256: '',
      sha256Verified: 'none',
      totalBytes: isoAsset.sizeBytes,
      downloadedBytes: pausedDownloaded,
      speedBps: 0,
      status: 'paused',
      supportsRanges: true,
      maxConnections: 8,
      speedLimitBps: 0,
      priority: 1,
      errorMessage: '',
      retryCount: 0,
      createdAt: now - 1000 * 60 * 14,
      updatedAt: now - 1000 * 60 * 2,
      completedAt: 0,
      segments: pausedSegments,
      hasLocalFile: false,
    },
    {
      id: 'dl-seed-sdk',
      url: `http://127.0.0.1:${PORT}/api/test-assets/${sdkAsset.slug}`,
      effectiveUrl: `http://127.0.0.1:${PORT}/api/test-assets/${sdkAsset.slug}`,
      destinationDir: '~/Downloads/RDM/Archives',
      filename: sdkAsset.filename,
      category: 'Archives',
      mimeType: sdkAsset.mimeType,
      etag: `"${sdkAsset.sha256.slice(0, 16)}"`,
      lastModified: new Date(now - 3600_000 * 12).toUTCString(),
      expectedSha256: sdkAsset.sha256,
      actualSha256: sdkAsset.sha256,
      sha256Verified: 'matched',
      totalBytes: sdkAsset.sizeBytes,
      downloadedBytes: sdkAsset.sizeBytes,
      speedBps: 0,
      status: 'completed',
      supportsRanges: true,
      maxConnections: 4,
      speedLimitBps: 0,
      priority: 0,
      errorMessage: '',
      retryCount: 0,
      createdAt: now - 1000 * 60 * 45,
      updatedAt: now - 1000 * 60 * 44,
      completedAt: now - 1000 * 60 * 44,
      segments: sdkSegments,
      hasLocalFile: true,
    },
    {
      id: 'dl-seed-pdf',
      url: `http://127.0.0.1:${PORT}/api/test-assets/${pdfAsset.slug}`,
      effectiveUrl: `http://127.0.0.1:${PORT}/api/test-assets/${pdfAsset.slug}`,
      destinationDir: '~/Downloads/RDM/Documents',
      filename: pdfAsset.filename,
      category: 'Documents',
      mimeType: pdfAsset.mimeType,
      etag: `"${pdfAsset.sha256.slice(0, 16)}"`,
      lastModified: new Date(now - 3600_000 * 24).toUTCString(),
      expectedSha256: pdfAsset.sha256,
      actualSha256: pdfAsset.sha256,
      sha256Verified: 'matched',
      totalBytes: pdfAsset.sizeBytes,
      downloadedBytes: pdfAsset.sizeBytes,
      speedBps: 0,
      status: 'completed',
      supportsRanges: true,
      maxConnections: 4,
      speedLimitBps: 0,
      priority: 0,
      errorMessage: '',
      retryCount: 0,
      createdAt: now - 1000 * 60 * 90,
      updatedAt: now - 1000 * 60 * 89,
      completedAt: now - 1000 * 60 * 89,
      segments: pdfSegments,
      hasLocalFile: true,
    },
    {
      id: 'dl-seed-video',
      url: `http://127.0.0.1:${PORT}/api/test-assets/sample-4k-clip`,
      effectiveUrl: `http://127.0.0.1:${PORT}/api/test-assets/sample-4k-clip`,
      destinationDir: '~/Downloads/RDM/Videos',
      filename: 'open-cinema-reel-1080p.mp4',
      category: 'Videos',
      mimeType: 'video/mp4',
      etag: `"${TEST_ASSETS[2].sha256.slice(0, 16)}"`,
      lastModified: new Date(now - 3600_000 * 6).toUTCString(),
      expectedSha256: TEST_ASSETS[2].sha256,
      actualSha256: '',
      sha256Verified: 'none',
      totalBytes: TEST_ASSETS[2].sizeBytes,
      downloadedBytes: 0,
      speedBps: 0,
      status: 'queued',
      supportsRanges: true,
      maxConnections: 8,
      speedLimitBps: 0,
      priority: 0,
      errorMessage: '',
      retryCount: 0,
      createdAt: now - 1000 * 60 * 5,
      updatedAt: now - 1000 * 60 * 5,
      completedAt: 0,
      segments: planInitialSegments(TEST_ASSETS[2].sizeBytes, 8),
      hasLocalFile: false,
    },
  ];

  for (const item of seeded) {
    downloads.set(item.id, item);
  }
  localFiles.set('dl-seed-sdk', sdkPath);
  localFiles.set('dl-seed-pdf', pdfPath);

  // Seed default schedules
  const overnight: ScheduleRecord = {
    id: 'sched-overnight-queue',
    name: 'Off-Peak Queue Start',
    action: 'start_queue',
    targetId: '',
    triggerAt: now + 3600_000 * 6,
    repeatIntervalSeconds: 86400,
    enabled: true,
    lastRunAt: 0,
  };
  const daytimePause: ScheduleRecord = {
    id: 'sched-workday-pause',
    name: 'Workday Bandwidth Cap Pause',
    action: 'pause_all',
    targetId: '',
    triggerAt: now + 3600_000 * 14,
    repeatIntervalSeconds: 86400,
    enabled: false,
    lastRunAt: 0,
  };
  schedules.set(overnight.id, overnight);
  schedules.set(daytimePause.id, daytimePause);
}

seedInitialData();

function computeStats(): DownloadStatistics {
  let completedCount = 0;
  let activeCount = 0;
  let queuedCount = 0;
  let pausedCount = 0;
  let failedCount = 0;
  let totalBytesCompleted = 0;
  let aggregateSpeedBps = 0;

  for (const item of downloads.values()) {
    if (item.status === 'completed') {
      completedCount++;
      totalBytesCompleted += Math.max(0, item.downloadedBytes);
    } else if (item.status === 'downloading' || item.status === 'probing' || item.status === 'verifying') {
      activeCount++;
      aggregateSpeedBps += item.speedBps;
    } else if (item.status === 'queued') {
      queuedCount++;
    } else if (item.status === 'paused') {
      pausedCount++;
    } else if (item.status === 'failed') {
      failedCount++;
    }
  }

  return {
    totalCount: downloads.size,
    completedCount,
    activeCount,
    queuedCount,
    pausedCount,
    failedCount,
    totalBytesCompleted,
    aggregateSpeedBps,
  };
}

function normalizeUrlForServerFetch(rawUrl: string): string {
  // Rewrite browser-origin test asset URLs to loopback 127.0.0.1:3000 so server-side fetch works in all preview hosts
  try {
    const parsed = new URL(rawUrl);
    if (parsed.pathname.startsWith('/api/test-assets/')) {
      return `http://127.0.0.1:${PORT}${parsed.pathname}`;
    }
  } catch {
    // ignore
  }
  return rawUrl;
}

async function probeRemoteUrl(rawUrl: string): Promise<ProbeResult> {
  const valid = validateAndParseUrl(rawUrl, { allowHttp: true, allowHttps: true, allowFtp: false });
  if (!valid.ok) {
    throw new Error(valid.error);
  }

  const fetchTarget = normalizeUrlForServerFetch(valid.value.normalizedUrl);
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), Math.max(5, settings.connectTimeoutSeconds) * 1000);

  try {
    let response = await fetch(fetchTarget, {
      method: 'HEAD',
      redirect: 'follow',
      headers: { 'User-Agent': settings.userAgent || 'RDM/0.1.0' },
      signal: controller.signal,
    });

    if (response.status === 405 || response.status === 501) {
      response = await fetch(fetchTarget, {
        method: 'GET',
        redirect: 'follow',
        headers: {
          'User-Agent': settings.userAgent || 'RDM/0.1.0',
          Range: 'bytes=0-0',
        },
        signal: controller.signal,
      });
    }

    if (!response.ok && response.status !== 206) {
      throw new Error(`HTTP ${response.status} ${response.statusText}`);
    }

    const contentDisposition = response.headers.get('content-disposition');
    const contentType = response.headers.get('content-type') || 'application/octet-stream';
    const acceptRanges = (response.headers.get('accept-ranges') || '').toLowerCase();
    const contentRange = response.headers.get('content-range');
    const contentLengthHeader = response.headers.get('content-length');
    const etag = response.headers.get('etag') || '';
    const lastModified = response.headers.get('last-modified') || '';
    const expectedSha256 = response.headers.get('x-rdm-sha256') || undefined;

    let totalBytes = -1;
    if (contentRange) {
      const m = contentRange.match(/\/(\d+)$/);
      if (m) totalBytes = Number.parseInt(m[1], 10);
    } else if (contentLengthHeader) {
      const parsedLen = Number.parseInt(contentLengthHeader, 10);
      if (Number.isFinite(parsedLen) && parsedLen >= 0) totalBytes = parsedLen;
    }

    const supportsRanges =
      acceptRanges.includes('bytes') || response.status === 206 || Boolean(contentRange);

    const effectiveUrl = response.url || valid.value.normalizedUrl;
    const effectiveParsed = validateAndParseUrl(effectiveUrl);
    const cdName = extractContentDispositionFilename(contentDisposition);
    const rawFilename =
      cdName ||
      (effectiveParsed.ok ? effectiveParsed.value.suggestedFilename : '') ||
      valid.value.suggestedFilename ||
      'download.bin';

    const filename = sanitizeFilename(rawFilename);
    const category = categorizeFile(filename, contentType);

    return {
      url: valid.value.normalizedUrl,
      effectiveUrl,
      filename,
      category,
      mimeType: contentType.split(';')[0].trim(),
      totalBytes,
      supportsRanges,
      etag,
      lastModified,
      statusCode: response.status,
      expectedSha256,
    };
  } finally {
    clearTimeout(timeout);
  }
}

function countActiveTransfers(): number {
  let count = 0;
  for (const item of downloads.values()) {
    if (item.status === 'downloading' || item.status === 'probing' || item.status === 'verifying') {
      count++;
    }
  }
  return count;
}

function pumpQueue() {
  const maxActive = Math.max(1, settings.maxSimultaneousDownloads);
  const queued = Array.from(downloads.values())
    .filter((d) => d.status === 'queued')
    .sort((a, b) => b.priority - a.priority || a.createdAt - b.createdAt);

  for (const item of queued) {
    if (countActiveTransfers() >= maxActive) break;
    void runDownloadEngine(item.id);
  }
}

async function runDownloadEngine(id: string) {
  const item = downloads.get(id);
  if (!item) return;
  if (activeControllers.has(id)) return;

  const controller = new AbortController();
  activeControllers.set(id, controller);

  const partPath = path.join(TMP_ROOT, `${item.id}.rdm.part`);
  const finalPath = path.join(TMP_ROOT, `${item.id}-${item.filename}`);

  try {
    // 1. Probe if size/range info isn't resolved yet
    if (item.totalBytes < 0 || item.segments.length === 0) {
      item.status = 'probing';
      item.errorMessage = '';
      item.updatedAt = Date.now();

      const probe = await probeRemoteUrl(item.url);
      if (controller.signal.aborted) return;

      item.effectiveUrl = probe.effectiveUrl;
      if (!item.filename || item.filename === 'download.bin') {
        item.filename = probe.filename;
      }
      item.category = categorizeFile(item.filename, probe.mimeType);
      item.destinationDir = resolveDestinationDir(item.category);
      item.mimeType = probe.mimeType;
      item.totalBytes = probe.totalBytes;
      item.supportsRanges = probe.supportsRanges;
      item.etag = probe.etag;
      item.lastModified = probe.lastModified;
      if (!item.expectedSha256 && probe.expectedSha256) {
        item.expectedSha256 = probe.expectedSha256;
      }
      if (item.totalBytes > 0) {
        const conns = item.supportsRanges ? Math.max(1, Math.min(16, item.maxConnections)) : 1;
        item.segments = planInitialSegments(item.totalBytes, conns);
      } else {
        item.segments = [
          {
            index: 0,
            startOffset: 0,
            currentOffset: 0,
            endOffset: 0,
            state: 'pending',
            speedBps: 0,
          },
        ];
      }
    }

    if (controller.signal.aborted) return;

    item.status = 'downloading';
    item.errorMessage = '';
    item.updatedAt = Date.now();

    const fetchTarget = normalizeUrlForServerFetch(item.effectiveUrl || item.url);

    // Prepare file handle for positional pwrite (mirrors file_ops_linux.cpp)
    if (!fs.existsSync(partPath)) {
      fs.writeFileSync(partPath, Buffer.alloc(0));
    }
    const fh = await fs.promises.open(partPath, 'r+');

    let windowBytes = 0;
    let windowStart = Date.now();
    const speedTimer = setInterval(() => {
      const now = Date.now();
      const dt = Math.max(0.15, (now - windowStart) / 1000);
      const instant = windowBytes / dt;
      item.speedBps = Math.round(computeEwmaSpeed(item.speedBps, instant));
      windowBytes = 0;
      windowStart = now;
      item.updatedAt = now;
    }, 300);

    try {
      if (item.supportsRanges && item.totalBytes > 0) {
        // Multi-connection segmented HTTP Range transfer with dynamic work-stealing loop
        const concurrency = Math.max(1, Math.min(16, item.maxConnections));

        const claimNextSegment = () => {
          const pending = item.segments.find(
            (s) => s.state === 'pending' && s.currentOffset <= s.endOffset
          );
          if (pending) {
            pending.state = 'downloading';
            return pending;
          }
          // Try dynamic work-stealing from the largest remaining active segment
          const stolenIdx = trySplitLargestSegment(item.segments);
          if (stolenIdx !== null) {
            const stolen = item.segments[stolenIdx];
            stolen.state = 'downloading';
            return stolen;
          }
          return null;
        };

        const runWorker = async () => {
          while (!controller.signal.aborted) {
            const seg = claimNextSegment();
            if (!seg) break;

            const rangeStart = seg.currentOffset;
            const rangeEnd = seg.endOffset;
            if (rangeStart > rangeEnd) {
              seg.state = 'completed';
              continue;
            }

            const resp = await fetch(fetchTarget, {
              headers: {
                'User-Agent': settings.userAgent || 'RDM/0.1.0',
                Range: `bytes=${rangeStart}-${rangeEnd}`,
              },
              signal: controller.signal,
            });

            if (resp.status !== 206 && resp.status !== 200) {
              seg.state = 'failed';
              throw new Error(`Segment ${seg.index} failed with HTTP ${resp.status}`);
            }

            if (!resp.body) {
              const arr = Buffer.from(await resp.arrayBuffer());
              const writeLen = Math.min(arr.length, seg.endOffset - seg.currentOffset + 1);
              if (writeLen > 0) {
                await fh.write(arr, 0, writeLen, seg.currentOffset);
                seg.currentOffset += writeLen;
                windowBytes += writeLen;
                item.downloadedBytes = computeTotalDownloaded(item.segments);
              }
              if (seg.currentOffset > seg.endOffset) {
                seg.state = 'completed';
              }
              continue;
            }

            const reader = resp.body.getReader();
            let segWindowBytes = 0;
            let segWindowStart = Date.now();

            while (!controller.signal.aborted) {
              const { done, value } = await reader.read();
              if (done) break;
              if (!value || value.byteLength === 0) continue;

              // Note: seg.endOffset might have been shrunk dynamically by work-stealing!
              const remainingInSeg = seg.endOffset - seg.currentOffset + 1;
              if (remainingInSeg <= 0) {
                await reader.cancel();
                break;
              }

              const writeLen = Math.min(value.byteLength, remainingInSeg);
              const chunkBuf = Buffer.from(value.buffer, value.byteOffset, writeLen);
              await fh.write(chunkBuf, 0, writeLen, seg.currentOffset);
              seg.currentOffset += writeLen;
              windowBytes += writeLen;
              segWindowBytes += writeLen;

              const now = Date.now();
              if (now - segWindowStart >= 250) {
                seg.speedBps = Math.round((segWindowBytes * 1000) / Math.max(1, now - segWindowStart));
                segWindowBytes = 0;
                segWindowStart = now;
              }

              item.downloadedBytes = computeTotalDownloaded(item.segments);

              // Enforce per-download or global speed limit if configured
              const effectiveLimit =
                item.speedLimitBps > 0 && settings.globalSpeedLimitBps > 0
                  ? Math.min(item.speedLimitBps, settings.globalSpeedLimitBps)
                  : item.speedLimitBps || settings.globalSpeedLimitBps;

              if (effectiveLimit > 0) {
                const perWorkerLimit = Math.max(4096, effectiveLimit / concurrency);
                const delayMs = Math.min(400, Math.round((writeLen / perWorkerLimit) * 1000));
                if (delayMs > 5) {
                  await new Promise((r) => setTimeout(r, delayMs));
                }
              }

              if (seg.currentOffset > seg.endOffset) {
                await reader.cancel();
                break;
              }
            }

            if (controller.signal.aborted) {
              if (seg.state === 'downloading') seg.state = 'pending';
              seg.speedBps = 0;
              break;
            }

            if (seg.currentOffset > seg.endOffset) {
              seg.state = 'completed';
              seg.speedBps = 0;
            } else {
              seg.state = 'pending';
              seg.speedBps = 0;
            }
          }
        };

        await Promise.all(Array.from({ length: concurrency }, () => runWorker()));
      } else {
        // Safe single-stream fallback when Range is not supported or Content-Length is unknown
        const seg = item.segments[0];
        seg.state = 'downloading';
        seg.startOffset = 0;
        seg.currentOffset = 0;

        const resp = await fetch(fetchTarget, {
          headers: { 'User-Agent': settings.userAgent || 'RDM/0.1.0' },
          signal: controller.signal,
        });
        if (!resp.ok) {
          throw new Error(`HTTP ${resp.status} ${resp.statusText}`);
        }

        if (resp.body) {
          const reader = resp.body.getReader();
          while (!controller.signal.aborted) {
            const { done, value } = await reader.read();
            if (done) break;
            if (!value || value.byteLength === 0) continue;
            const chunkBuf = Buffer.from(value.buffer, value.byteOffset, value.byteLength);
            await fh.write(chunkBuf, 0, chunkBuf.length, seg.currentOffset);
            seg.currentOffset += chunkBuf.length;
            seg.endOffset = Math.max(seg.endOffset, seg.currentOffset - 1);
            item.downloadedBytes = seg.currentOffset;
            windowBytes += chunkBuf.length;
          }
        }
        if (!controller.signal.aborted) {
          item.totalBytes = seg.currentOffset;
          seg.endOffset = Math.max(0, seg.currentOffset - 1);
          seg.state = 'completed';
        }
      }
    } finally {
      clearInterval(speedTimer);
      await fh.close();
    }

    if (controller.signal.aborted) {
      item.speedBps = 0;
      for (const s of item.segments) {
        if (s.state === 'downloading') s.state = 'pending';
        s.speedBps = 0;
      }
      return;
    }

    if (item.supportsRanges && item.totalBytes > 0 && !allSegmentsCompleted(item.segments)) {
      throw new Error('Transfer ended before all segments completed.');
    }

    // 2. SHA-256 verification (mirrors sha256.cpp)
    item.status = 'verifying';
    item.speedBps = 0;
    item.updatedAt = Date.now();

    const hash = crypto.createHash('sha256');
    await new Promise<void>((resolve, reject) => {
      const rs = fs.createReadStream(partPath);
      rs.on('data', (chunk) => hash.update(chunk));
      rs.on('error', reject);
      rs.on('end', () => resolve());
    });
    const actualSha = hash.digest('hex');
    item.actualSha256 = actualSha;

    if (item.expectedSha256.trim()) {
      const matches = actualSha.toLowerCase() === item.expectedSha256.trim().toLowerCase();
      item.sha256Verified = matches ? 'matched' : 'mismatch';
      if (!matches) {
        throw new Error(
          `SHA-256 mismatch: expected ${item.expectedSha256.slice(0, 12)}…, got ${actualSha.slice(0, 12)}…`
        );
      }
    } else {
      item.sha256Verified = 'none';
    }

    // Atomic finalize rename (.rdm.part -> final file)
    await fs.promises.rename(partPath, finalPath);
    localFiles.set(item.id, finalPath);

    item.status = 'completed';
    item.hasLocalFile = true;
    item.downloadedBytes = item.totalBytes > 0 ? item.totalBytes : item.downloadedBytes;
    item.completedAt = Date.now();
    item.updatedAt = item.completedAt;
    pushNotification(
      'completed',
      'Download Completed',
      `${item.filename}${item.sha256Verified === 'matched' ? ' (SHA-256 verified)' : ''}`
    );
  } catch (err) {
    if (controller.signal.aborted) {
      item.speedBps = 0;
      return;
    }
    item.status = 'failed';
    item.speedBps = 0;
    item.retryCount += 1;
    item.errorMessage = err instanceof Error ? err.message : String(err);
    item.updatedAt = Date.now();
    pushNotification('failed', 'Download Failed', `${item.filename}: ${item.errorMessage}`);
  } finally {
    activeControllers.delete(id);
    pumpQueue();
  }
}

function pauseDownload(id: string) {
  const item = downloads.get(id);
  if (!item) return;
  const ctrl = activeControllers.get(id);
  if (ctrl) {
    ctrl.abort();
    activeControllers.delete(id);
  }
  if (item.status === 'downloading' || item.status === 'probing' || item.status === 'queued') {
    item.status = 'paused';
    item.speedBps = 0;
    for (const s of item.segments) {
      if (s.state === 'downloading') s.state = 'pending';
      s.speedBps = 0;
    }
    item.updatedAt = Date.now();
  }
}

function executeScheduleAction(rec: ScheduleRecord) {
  if (rec.action === 'start_queue') {
    for (const item of downloads.values()) {
      if (item.status === 'paused') {
        item.status = 'queued';
        item.updatedAt = Date.now();
      }
    }
    pumpQueue();
  } else if (rec.action === 'pause_all') {
    for (const item of downloads.values()) {
      pauseDownload(item.id);
    }
  } else if (rec.action === 'start_download' && rec.targetId) {
    const target = downloads.get(rec.targetId);
    if (target && (target.status === 'paused' || target.status === 'queued' || target.status === 'failed')) {
      target.status = 'queued';
      target.updatedAt = Date.now();
      void runDownloadEngine(target.id);
    }
  }
  pushNotification('schedule', 'Schedule Executed', `${rec.name} (${rec.action.replace('_', ' ')})`);
}

function processDueSchedules(nowMs: number): number {
  let executed = 0;
  for (const rec of schedules.values()) {
    if (!rec.enabled) continue;
    if (rec.triggerAt <= nowMs) {
      executeScheduleAction(rec);
      rec.lastRunAt = nowMs;
      if (rec.repeatIntervalSeconds > 0) {
        rec.triggerAt = nowMs + rec.repeatIntervalSeconds * 1000;
      } else {
        rec.enabled = false;
      }
      executed++;
    }
  }
  return executed;
}

// Background scheduler tick every 5 seconds
setInterval(() => {
  processDueSchedules(Date.now());
}, 5000);

async function startServer() {
  const app = express();
  app.use(express.json({ limit: '2mb' }));

  // Built-in loopback test assets with real HTTP Range + Content-Disposition + SHA-256 support
  app.head('/api/test-assets/:slug', (req, res) => {
    const asset = TEST_ASSETS.find((a) => a.slug === req.params.slug);
    if (!asset) return res.status(404).end();
    res.setHeader('Content-Type', asset.mimeType);
    res.setHeader('Content-Length', String(asset.sizeBytes));
    res.setHeader('Accept-Ranges', 'bytes');
    res.setHeader('Content-Disposition', `attachment; filename="${asset.filename}"`);
    res.setHeader('ETag', `"${asset.sha256.slice(0, 16)}"`);
    res.setHeader('Last-Modified', new Date(Date.now() - 86400_000).toUTCString());
    res.setHeader('X-RDM-SHA256', asset.sha256);
    res.status(200).end();
  });

  app.get('/api/test-assets/:slug', async (req, res) => {
    const asset = TEST_ASSETS.find((a) => a.slug === req.params.slug);
    const buf = asset ? TEST_ASSET_BUFFERS.get(asset.slug) : undefined;
    if (!asset || !buf) {
      return res.status(404).json({ error: 'Test asset not found' });
    }

    const total = buf.length;
    const rangeHeader = req.headers.range;
    let start = 0;
    let end = total - 1;
    let statusCode = 200;

    if (rangeHeader) {
      const m = rangeHeader.match(/bytes=(\d+)-(\d*)/);
      if (m) {
        start = Number.parseInt(m[1], 10);
        end = m[2] ? Math.min(total - 1, Number.parseInt(m[2], 10)) : total - 1;
        if (start > end || start >= total) {
          res.setHeader('Content-Range', `bytes */${total}`);
          return res.status(416).end();
        }
        statusCode = 206;
        res.setHeader('Content-Range', `bytes ${start}-${end}/${total}`);
      }
    }

    const sliceLen = end - start + 1;
    res.status(statusCode);
    res.setHeader('Content-Type', asset.mimeType);
    res.setHeader('Content-Length', String(sliceLen));
    res.setHeader('Accept-Ranges', 'bytes');
    res.setHeader('Content-Disposition', `attachment; filename="${asset.filename}"`);
    res.setHeader('ETag', `"${asset.sha256.slice(0, 16)}"`);
    res.setHeader('X-RDM-SHA256', asset.sha256);

    // Stream in 64 KiB chunks with slight pacing so live segmented UI progress is observable
    const chunkSize = 64 * 1024;
    let cursor = start;
    let closed = false;
    req.on('close', () => {
      closed = true;
    });

    while (cursor <= end && !closed) {
      const nextEnd = Math.min(end + 1, cursor + chunkSize);
      res.write(buf.subarray(cursor, nextEnd));
      cursor = nextEnd;
      if (cursor <= end && asset.chunkDelayMs > 0 && sliceLen > 1) {
        await new Promise((r) => setTimeout(r, asset.chunkDelayMs));
      }
    }
    if (!closed) res.end();
  });

  // Full application state snapshot
  app.get('/api/state', (_req, res) => {
    const list = Array.from(downloads.values()).sort((a, b) => b.createdAt - a.createdAt);
    const schedList = Array.from(schedules.values()).sort((a, b) => a.triggerAt - b.triggerAt);
    res.json({
      downloads: list,
      schedules: schedList,
      settings,
      stats: computeStats(),
      notifications,
      testAssets: TEST_ASSETS.map((a) => ({
        slug: a.slug,
        filename: a.filename,
        sizeBytes: a.sizeBytes,
        mimeType: a.mimeType,
        description: a.description,
        sha256: a.sha256,
        url: `http://127.0.0.1:${PORT}/api/test-assets/${a.slug}`,
      })),
    });
  });

  app.post('/api/notifications/clear', (_req, res) => {
    notifications.length = 0;
    res.json({ ok: true });
  });

  // Authentic Native Messaging Host manifests for Chrome, Edge, and Firefox
  app.get('/api/browser/manifests', (req, res) => {
    const rawExtId =
      typeof req.query.extensionId === 'string' && req.query.extensionId.trim()
        ? req.query.extensionId.trim().replace(/[^a-zA-Z0-9_-]/g, '')
        : 'rdmextensionidplaceholder0000000';
    const hostBinaryLinux = '/usr/bin/rdm-native-host';

    const entries: BrowserManifestEntry[] = [
      {
        browser: 'chrome',
        label: 'Google Chrome',
        extensionDir: 'extensions/chrome',
        linuxManifestPath: '~/.config/google-chrome/NativeMessagingHosts/org.rdm.native_host.json',
        windowsRegistryKey: 'HKCU\\Software\\Google\\Chrome\\NativeMessagingHosts\\org.rdm.native_host',
        manifestJson: {
          name: 'org.rdm.native_host',
          description: 'RDM Rapid Download Manager Native Messaging Host',
          path: hostBinaryLinux,
          type: 'stdio',
          allowed_origins: [`chrome-extension://${rawExtId}/`],
        },
      },
      {
        browser: 'edge',
        label: 'Microsoft Edge',
        extensionDir: 'extensions/edge',
        linuxManifestPath: '~/.config/microsoft-edge/NativeMessagingHosts/org.rdm.native_host.json',
        windowsRegistryKey: 'HKCU\\Software\\Microsoft\\Edge\\NativeMessagingHosts\\org.rdm.native_host',
        manifestJson: {
          name: 'org.rdm.native_host',
          description: 'RDM Rapid Download Manager Native Messaging Host',
          path: hostBinaryLinux,
          type: 'stdio',
          allowed_origins: [`chrome-extension://${rawExtId}/`],
        },
      },
      {
        browser: 'firefox',
        label: 'Mozilla Firefox',
        extensionDir: 'extensions/firefox',
        linuxManifestPath: '~/.mozilla/native-messaging-hosts/org.rdm.native_host.json',
        windowsRegistryKey: 'HKCU\\Software\\Mozilla\\NativeMessagingHosts\\org.rdm.native_host',
        manifestJson: {
          name: 'org.rdm.native_host',
          description: 'RDM Rapid Download Manager Native Messaging Host',
          path: hostBinaryLinux,
          type: 'stdio',
          allowed_extensions: ['rdm-extension@rdm.org'],
        },
      },
    ];

    res.json({ manifests: entries });
  });

  // Probe URL metadata
  app.post('/api/probe', async (req, res) => {
    const rawUrl = typeof req.body?.url === 'string' ? req.body.url : '';
    try {
      const result = await probeRemoteUrl(rawUrl);
      res.json(result);
    } catch (err) {
      res.status(400).json({
        error: err instanceof Error ? err.message : 'Failed to probe URL',
      });
    }
  });

  // Enqueue single download
  app.post('/api/downloads', (req, res) => {
    const rawUrl = typeof req.body?.url === 'string' ? req.body.url : '';
    const valid = validateAndParseUrl(rawUrl, { allowHttp: true, allowHttps: true, allowFtp: false });
    if (!valid.ok) {
      return res.status(400).json({ error: valid.error });
    }

    const allowDuplicate = Boolean(req.body?.allowDuplicate);
    if (!allowDuplicate) {
      const existing = Array.from(downloads.values()).find(
        (d) => d.url === valid.value.normalizedUrl
      );
      if (existing) {
        return res.status(409).json({
          error: `Duplicate URL detected: "${existing.filename}" is already in RDM.`,
          isDuplicate: true,
          existingId: existing.id,
          existingFilename: existing.filename,
        });
      }
    }

    const filename = sanitizeFilename(
      typeof req.body?.filename === 'string' && req.body.filename.trim()
        ? req.body.filename
        : valid.value.suggestedFilename || 'download.bin'
    );
    const mimeType = typeof req.body?.mimeType === 'string' ? req.body.mimeType : '';
    const category = categorizeFile(filename, mimeType);
    const totalBytes = typeof req.body?.totalBytes === 'number' ? req.body.totalBytes : -1;
    const supportsRanges = Boolean(req.body?.supportsRanges);
    const maxConnections = Math.max(
      1,
      Math.min(16, Number(req.body?.maxConnections) || settings.defaultConnections)
    );
    const startImmediately = req.body?.startImmediately !== false;
    const expectedSha256 =
      typeof req.body?.expectedSha256 === 'string' ? req.body.expectedSha256.trim() : '';
    const speedLimitBps = Math.max(0, Number(req.body?.speedLimitBps) || 0);
    const priority = Number(req.body?.priority) || 0;

    const now = Date.now();
    const id = `dl-${crypto.randomUUID().slice(0, 8)}`;
    const destinationDir = resolveDestinationDir(category);

    const segments =
      totalBytes > 0
        ? planInitialSegments(totalBytes, supportsRanges ? maxConnections : 1)
        : [];

    const item: DownloadItem = {
      id,
      url: valid.value.normalizedUrl,
      effectiveUrl: typeof req.body?.effectiveUrl === 'string' && req.body.effectiveUrl
        ? req.body.effectiveUrl
        : valid.value.normalizedUrl,
      destinationDir,
      filename,
      category,
      mimeType,
      etag: typeof req.body?.etag === 'string' ? req.body.etag : '',
      lastModified: typeof req.body?.lastModified === 'string' ? req.body.lastModified : '',
      expectedSha256,
      actualSha256: '',
      sha256Verified: 'none',
      totalBytes,
      downloadedBytes: 0,
      speedBps: 0,
      status: startImmediately ? 'queued' : 'paused',
      supportsRanges,
      maxConnections,
      speedLimitBps,
      priority,
      errorMessage: '',
      retryCount: 0,
      createdAt: now,
      updatedAt: now,
      completedAt: 0,
      segments,
      hasLocalFile: false,
    };

    downloads.set(id, item);
    if (startImmediately) {
      pumpQueue();
    }

    res.status(201).json(item);
  });

  // Batch enqueue URL list
  app.post('/api/downloads/batch', (req, res) => {
    const rawText = typeof req.body?.text === 'string' ? req.body.text : '';
    const startImmediately = req.body?.startImmediately !== false;
    const urls = parseUrlList(rawText);

    if (urls.length === 0) {
      return res.status(400).json({ error: 'No URLs found in batch input.' });
    }

    const added: DownloadItem[] = [];
    const rejected: Array<{ url: string; error: string }> = [];

    for (const rawUrl of urls) {
      const valid = validateAndParseUrl(rawUrl, { allowHttp: true, allowHttps: true, allowFtp: false });
      if (!valid.ok) {
        rejected.push({ url: rawUrl, error: valid.error });
        continue;
      }

      const filename = sanitizeFilename(valid.value.suggestedFilename || 'download.bin');
      const category = categorizeFile(filename);
      const now = Date.now();
      const id = `dl-${crypto.randomUUID().slice(0, 8)}`;
      const baseDir = settings.defaultDownloadDir || '~/Downloads/RDM';

      const item: DownloadItem = {
        id,
        url: valid.value.normalizedUrl,
        effectiveUrl: valid.value.normalizedUrl,
        destinationDir: resolveDestinationDir(category),
        filename,
        category,
        mimeType: '',
        etag: '',
        lastModified: '',
        expectedSha256: '',
        actualSha256: '',
        sha256Verified: 'none',
        totalBytes: -1,
        downloadedBytes: 0,
        speedBps: 0,
        status: startImmediately ? 'queued' : 'paused',
        supportsRanges: false,
        maxConnections: settings.defaultConnections,
        speedLimitBps: 0,
        priority: 0,
        errorMessage: '',
        retryCount: 0,
        createdAt: now + added.length,
        updatedAt: now,
        completedAt: 0,
        segments: [],
        hasLocalFile: false,
      };
      downloads.set(id, item);
      added.push(item);
    }

    if (startImmediately && added.length > 0) {
      pumpQueue();
    }

    res.status(201).json({ added, rejected });
  });

  // Bulk queue controls
  app.post('/api/downloads/start-all', (_req, res) => {
    for (const item of downloads.values()) {
      if (item.status === 'paused' || item.status === 'failed') {
        item.status = 'queued';
        item.errorMessage = '';
        item.updatedAt = Date.now();
      }
    }
    pumpQueue();
    res.json({ ok: true });
  });

  app.post('/api/downloads/pause-all', (_req, res) => {
    for (const item of downloads.values()) {
      pauseDownload(item.id);
    }
    res.json({ ok: true });
  });

  app.post('/api/downloads/clear-completed', (_req, res) => {
    let removed = 0;
    for (const [id, item] of downloads.entries()) {
      if (item.status === 'completed' || item.status === 'cancelled') {
        downloads.delete(id);
        const fp = localFiles.get(id);
        if (fp && fs.existsSync(fp)) {
          fs.rmSync(fp, { force: true });
        }
        localFiles.delete(id);
        removed++;
      }
    }
    res.json({ removed });
  });

  // Single-item actions
  app.post('/api/downloads/:id/pause', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    pauseDownload(item.id);
    res.json(item);
  });

  app.post('/api/downloads/:id/resume', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    if (item.status === 'completed') return res.json(item);
    item.status = 'queued';
    item.errorMessage = '';
    item.updatedAt = Date.now();
    void runDownloadEngine(item.id);
    res.json(item);
  });

  app.post('/api/downloads/:id/retry', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    pauseDownload(item.id);
    item.errorMessage = '';
    item.downloadedBytes = 0;
    item.actualSha256 = '';
    item.sha256Verified = 'none';
    item.segments =
      item.totalBytes > 0
        ? planInitialSegments(item.totalBytes, item.supportsRanges ? item.maxConnections : 1)
        : [];
    item.status = 'queued';
    item.updatedAt = Date.now();
    void runDownloadEngine(item.id);
    res.json(item);
  });

  app.post('/api/downloads/:id/split', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    if (!item.supportsRanges || item.segments.length === 0) {
      return res.status(400).json({ error: 'Download does not support segmented splitting.' });
    }
    const newIdx = trySplitLargestSegment(item.segments);
    if (newIdx === null) {
      return res.status(400).json({ error: 'No segment has enough remaining bytes (>= 512 KiB) to split.' });
    }
    item.updatedAt = Date.now();
    res.json({ splitIndex: newIdx, item });
  });

  app.patch('/api/downloads/:id', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    if (typeof req.body?.priority === 'number' && Number.isFinite(req.body.priority)) {
      item.priority = Math.max(-1, Math.min(1, Math.trunc(req.body.priority)));
    }
    if (typeof req.body?.speedLimitBps === 'number' && Number.isFinite(req.body.speedLimitBps)) {
      item.speedLimitBps = Math.max(0, Math.trunc(req.body.speedLimitBps));
    }
    item.updatedAt = Date.now();
    res.json(item);
  });

  app.delete('/api/downloads/:id', (req, res) => {
    const id = req.params.id;
    if (!downloads.has(id)) return res.status(404).json({ error: 'Download not found' });
    pauseDownload(id);
    downloads.delete(id);
    const fp = localFiles.get(id);
    if (fp && fs.existsSync(fp)) {
      fs.rmSync(fp, { force: true });
    }
    localFiles.delete(id);
    res.json({ ok: true });
  });

  // Download completed file to browser
  app.get('/api/downloads/:id/file', (req, res) => {
    const item = downloads.get(req.params.id);
    if (!item) return res.status(404).json({ error: 'Download not found' });
    const fp = localFiles.get(item.id);
    if (!fp || !fs.existsSync(fp)) {
      return res.status(404).json({ error: 'Local file not available in ephemeral staging.' });
    }
    res.download(fp, item.filename);
  });

  // History JSON Export / Import
  app.get('/api/history/export', (_req, res) => {
    const payload = {
      exportedAt: new Date().toISOString(),
      version: '0.1.0',
      downloads: Array.from(downloads.values()),
    };
    res.setHeader('Content-Disposition', 'attachment; filename="rdm-history.json"');
    res.json(payload);
  });

  app.post('/api/history/import', (req, res) => {
    const list = Array.isArray(req.body?.downloads) ? req.body.downloads : [];
    let imported = 0;
    for (const raw of list) {
      if (!raw || typeof raw.url !== 'string') continue;
      const valid = validateAndParseUrl(raw.url, { allowHttp: true, allowHttps: true, allowFtp: false });
      if (!valid.ok) continue;
      const id = typeof raw.id === 'string' && !downloads.has(raw.id)
        ? raw.id
        : `dl-${crypto.randomUUID().slice(0, 8)}`;
      const filename = sanitizeFilename(typeof raw.filename === 'string' ? raw.filename : valid.value.suggestedFilename);
      const category = categorizeFile(filename, typeof raw.mimeType === 'string' ? raw.mimeType : '');
      downloads.set(id, {
        ...raw,
        id,
        url: valid.value.normalizedUrl,
        effectiveUrl: typeof raw.effectiveUrl === 'string' ? raw.effectiveUrl : valid.value.normalizedUrl,
        filename,
        category,
        status: raw.status === 'downloading' ? 'paused' : (raw.status || 'queued'),
        speedBps: 0,
        hasLocalFile: false,
      });
      imported++;
    }
    res.json({ imported });
  });

  // Media Inspector (HLS M3U8 & MPEG-DASH MPD)
  app.post('/api/media/inspect', async (req, res) => {
    const url = typeof req.body?.url === 'string' ? req.body.url.trim() : '';
    const manifestText = typeof req.body?.manifestText === 'string' ? req.body.manifestText.trim() : '';

    if (!url) {
      return res.status(400).json({ error: 'Please provide a source URL for the media manifest.' });
    }
    const valid = validateAndParseUrl(url, { allowHttp: true, allowHttps: true, allowFtp: false });
    if (!valid.ok) {
      return res.status(400).json({ error: valid.error });
    }

    let content = manifestText;
    if (!content) {
      try {
        const resp = await fetch(normalizeUrlForServerFetch(valid.value.normalizedUrl), {
          headers: { 'User-Agent': settings.userAgent || 'RDM/0.1.0' },
        });
        if (!resp.ok) {
          return res.status(400).json({ error: `Failed to fetch manifest: HTTP ${resp.status}` });
        }
        content = await resp.text();
      } catch (err) {
        return res.status(400).json({
          error: err instanceof Error ? err.message : 'Unable to fetch remote media manifest.',
        });
      }
    }

    const parsed = inspectMediaContent(valid.value.normalizedUrl, content);
    if (!parsed.ok) {
      if (parsed.code === 'DRM_PROTECTED') {
        return res.json({
          sourceType: 'unsupported_or_protected',
          sourceUrl: valid.value.normalizedUrl,
          title: 'Protected Media Stream',
          containerFormat: 'protected',
          durationMs: 0,
          drmProtected: true,
          statusExplanation: parsed.error,
          variants: [],
        });
      }
      return res.status(422).json({
        code: parsed.code,
        error: parsed.error,
      });
    }

    res.json(parsed.value);
  });

  // Scheduler CRUD + manual due execution
  app.post('/api/schedules', (req, res) => {
    const name = typeof req.body?.name === 'string' ? req.body.name.trim() : '';
    const action = req.body?.action;
    if (!name) return res.status(400).json({ error: 'Schedule name is required.' });
    if (!['start_queue', 'pause_all', 'start_download'].includes(action)) {
      return res.status(400).json({ error: 'Invalid schedule action.' });
    }

    const triggerAt = Number(req.body?.triggerAt);
    if (!Number.isFinite(triggerAt) || triggerAt <= 0) {
      return res.status(400).json({ error: 'Valid trigger timestamp is required.' });
    }

    const record: ScheduleRecord = {
      id: `sched-${crypto.randomUUID().slice(0, 8)}`,
      name,
      action,
      targetId: typeof req.body?.targetId === 'string' ? req.body.targetId : '',
      triggerAt,
      repeatIntervalSeconds: Math.max(0, Number(req.body?.repeatIntervalSeconds) || 0),
      enabled: req.body?.enabled !== false,
      lastRunAt: 0,
    };
    schedules.set(record.id, record);
    res.status(201).json(record);
  });

  app.patch('/api/schedules/:id', (req, res) => {
    const rec = schedules.get(req.params.id);
    if (!rec) return res.status(404).json({ error: 'Schedule not found.' });
    if (typeof req.body?.enabled === 'boolean') rec.enabled = req.body.enabled;
    if (typeof req.body?.name === 'string' && req.body.name.trim()) rec.name = req.body.name.trim();
    if (typeof req.body?.triggerAt === 'number' && req.body.triggerAt > 0) rec.triggerAt = req.body.triggerAt;
    if (typeof req.body?.repeatIntervalSeconds === 'number') {
      rec.repeatIntervalSeconds = Math.max(0, req.body.repeatIntervalSeconds);
    }
    res.json(rec);
  });

  app.post('/api/schedules/:id/run-now', (req, res) => {
    const rec = schedules.get(req.params.id);
    if (!rec) return res.status(404).json({ error: 'Schedule not found.' });
    executeScheduleAction(rec);
    rec.lastRunAt = Date.now();
    res.json(rec);
  });

  app.delete('/api/schedules/:id', (req, res) => {
    if (!schedules.has(req.params.id)) return res.status(404).json({ error: 'Schedule not found.' });
    schedules.delete(req.params.id);
    res.json({ ok: true });
  });

  // Settings
  app.patch('/api/settings', (req, res) => {
    const body = req.body || {};
    settings = {
      ...settings,
      ...body,
      maxSimultaneousDownloads: Math.max(
        1,
        Math.min(10, Number(body.maxSimultaneousDownloads ?? settings.maxSimultaneousDownloads))
      ),
      defaultConnections: Math.max(
        1,
        Math.min(16, Number(body.defaultConnections ?? settings.defaultConnections))
      ),
      globalSpeedLimitBps: Math.max(
        0,
        Number(body.globalSpeedLimitBps ?? settings.globalSpeedLimitBps)
      ),
      maxRetries: Math.max(0, Math.min(20, Number(body.maxRetries ?? settings.maxRetries))),
      retryDelaySeconds: Math.max(
        1,
        Math.min(300, Number(body.retryDelaySeconds ?? settings.retryDelaySeconds))
      ),
      connectTimeoutSeconds: Math.max(
        5,
        Math.min(120, Number(body.connectTimeoutSeconds ?? settings.connectTimeoutSeconds))
      ),
      categoryFolders: body.categoryFolders
        ? { ...DEFAULT_CATEGORY_FOLDERS, ...settings.categoryFolders, ...body.categoryFolders }
        : settings.categoryFolders,
      proxy: body.proxy ? { ...settings.proxy, ...body.proxy } : settings.proxy,
    };
    pumpQueue();
    res.json(settings);
  });

  // Mount Vite dev server or production static build
  const isProd = process.env.NODE_ENV === 'production';
  if (isProd && fs.existsSync(path.resolve('dist'))) {
    app.use(express.static(path.resolve('dist')));
    app.get('*', (_req, res) => {
      res.sendFile(path.resolve('dist', 'index.html'));
    });
  } else {
    const vite = await createViteServer({
      server: { middlewareMode: true },
      appType: 'spa',
    });
    app.use(vite.middlewares);
  }

  app.listen(PORT, HOST, () => {
    console.log(`RDM — Rapid Download Manager web server listening on http://${HOST}:${PORT}`);
  });
}

startServer().catch((err) => {
  console.error('Failed to start RDM server:', err);
  process.exit(1);
});
