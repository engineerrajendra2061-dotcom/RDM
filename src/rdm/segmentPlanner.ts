import type { DownloadSegment } from './types';

export const DEFAULT_MIN_SEGMENT_SIZE = 512 * 1024; // 512 KiB
export const DEFAULT_MIN_SPLIT_REMAINING = 256 * 1024; // 256 KiB

export function segmentBytesDownloaded(seg: DownloadSegment): number {
  return seg.currentOffset >= seg.startOffset ? seg.currentOffset - seg.startOffset : 0;
}

export function segmentTotalRangeBytes(seg: DownloadSegment): number {
  return seg.endOffset >= seg.startOffset ? seg.endOffset - seg.startOffset + 1 : 0;
}

export function isSegmentFinished(seg: DownloadSegment): boolean {
  return seg.state === 'completed' || seg.currentOffset > seg.endOffset;
}

export function planInitialSegments(
  totalSize: number,
  maxConnections: number,
  minSegmentSize: number = DEFAULT_MIN_SEGMENT_SIZE
): DownloadSegment[] {
  if (totalSize <= 0) {
    return [];
  }

  const clampedConn = Math.max(1, Math.min(16, Math.floor(maxConnections)));
  const effectiveMin = Math.max(minSegmentSize, 1024);

  let numSegments = 1;
  if (clampedConn > 1 && totalSize >= effectiveMin * 2) {
    const maxBySize = Math.floor(totalSize / effectiveMin);
    numSegments = Math.max(1, Math.min(clampedConn, maxBySize));
  }

  const baseChunk = Math.floor(totalSize / numSegments);
  const remainder = totalSize % numSegments;

  const segments: DownloadSegment[] = [];
  let cursor = 0;

  for (let i = 0; i < numSegments; i++) {
    const extra = i < remainder ? 1 : 0;
    const chunkLen = baseChunk + extra;
    segments.push({
      index: i,
      startOffset: cursor,
      currentOffset: cursor,
      endOffset: cursor + chunkLen - 1,
      state: 'pending',
      speedBps: 0,
    });
    cursor += chunkLen;
  }

  return segments;
}

/**
 * Work-stealing: splits the active/pending segment with the largest remaining byte count
 * and returns the index of the newly created Pending segment if a split occurred.
 */
export function trySplitLargestSegment(
  segments: DownloadSegment[],
  minSplitRemaining: number = DEFAULT_MIN_SPLIT_REMAINING
): number | null {
  let bestIdx: number | null = null;
  let bestRemaining = 0;

  for (let i = 0; i < segments.length; i++) {
    const seg = segments[i];
    if (seg.state !== 'downloading' && seg.state !== 'pending') {
      continue;
    }
    if (seg.currentOffset > seg.endOffset) {
      continue;
    }
    const remaining = seg.endOffset - seg.currentOffset + 1;
    if (remaining >= minSplitRemaining * 2 && remaining > bestRemaining) {
      bestRemaining = remaining;
      bestIdx = i;
    }
  }

  if (bestIdx === null) {
    return null;
  }

  const victim = segments[bestIdx];
  const remaining = victim.endOffset - victim.currentOffset + 1;
  const keepLen = Math.floor(remaining / 2);
  const newStart = victim.currentOffset + keepLen;
  const oldEnd = victim.endOffset;

  if (newStart <= victim.currentOffset || newStart > oldEnd) {
    return null;
  }

  victim.endOffset = newStart - 1;

  const stolen: DownloadSegment = {
    index: segments.length,
    startOffset: newStart,
    currentOffset: newStart,
    endOffset: oldEnd,
    state: 'pending',
    speedBps: 0,
  };
  segments.push(stolen);
  return segments.length - 1;
}

export function computeTotalDownloaded(segments: DownloadSegment[]): number {
  let sum = 0;
  for (const seg of segments) {
    sum += segmentBytesDownloaded(seg);
  }
  return sum;
}

export function allSegmentsCompleted(segments: DownloadSegment[]): boolean {
  if (segments.length === 0) return false;
  return segments.every(isSegmentFinished);
}
