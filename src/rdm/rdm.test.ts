import test from 'node:test';
import assert from 'node:assert/strict';
import { validateAndParseUrl } from './urlValidator';
import { sanitizeFilename, extractContentDispositionFilename } from './filenameSanitizer';
import { categorizeFile } from './fileCategorizer';
import {
  planInitialSegments,
  trySplitLargestSegment,
  computeTotalDownloaded,
  allSegmentsCompleted,
} from './segmentPlanner';
import { parseHlsPlaylist, parseDashManifest, resolveRelativeUrl } from './mediaParser';
import { formatBytes, formatEta, parseUrlList } from './formatting';

test('URL validator accepts valid HTTP/HTTPS/FTP URLs and extracts decoded leaf filename', () => {
  const res = validateAndParseUrl('HTTPS://cdn.example.com:8443/files/my%20archive%20v1.tar.gz?token=abc#top');
  assert.equal(res.ok, true);
  if (res.ok) {
    assert.equal(res.value.scheme, 'https');
    assert.equal(res.value.host, 'cdn.example.com');
    assert.equal(res.value.port, 8443);
    assert.equal(res.value.suggestedFilename, 'my archive v1.tar.gz');
    assert.equal(res.value.normalizedUrl, 'https://cdn.example.com:8443/files/my%20archive%20v1.tar.gz?token=abc');
  }
});

test('URL validator rejects disallowed schemes, control chars, and invalid ports', () => {
  const jsUrl = validateAndParseUrl('javascript:alert(1)');
  assert.equal(jsUrl.ok, false);

  const fileUrl = validateAndParseUrl('file:///etc/passwd');
  assert.equal(fileUrl.ok, false);
  if (!fileUrl.ok) assert.equal(fileUrl.code, 'UNSUPPORTED_PROTOCOL');

  const ctrlUrl = validateAndParseUrl('https://example.com/file\r\nInjected: 1');
  assert.equal(ctrlUrl.ok, false);

  const badPort = validateAndParseUrl('https://example.com:99999/a.bin');
  assert.equal(badPort.ok, false);
});

test('Filename sanitizer strips path traversal, forbidden chars, and prefixes Windows reserved names', () => {
  assert.equal(sanitizeFilename('../../etc/passwd'), 'passwd');
  assert.equal(sanitizeFilename('C:\\Temp\\bad:file*name?.zip'), 'bad_file_name_.zip');
  assert.equal(sanitizeFilename('CON.txt'), '_CON.txt');
  assert.equal(sanitizeFilename('nul'), '_nul');
  assert.equal(sanitizeFilename('...   ...'), 'download.bin');
  assert.equal(
    extractContentDispositionFilename(`attachment; filename*=UTF-8''hello%20world.pdf`),
    'hello world.pdf'
  );
});

test('File categorizer handles compound archive extensions and MIME fallbacks', () => {
  assert.equal(categorizeFile('linux-6.12.tar.xz'), 'Archives');
  assert.equal(categorizeFile('ubuntu-24.04.iso'), 'Programs');
  assert.equal(categorizeFile('architecture.pdf'), 'Documents');
  assert.equal(categorizeFile('clip.mkv'), 'Videos');
  assert.equal(categorizeFile('soundtrack.flac'), 'Music');
  assert.equal(categorizeFile('diagram.webp'), 'Images');
  assert.equal(categorizeFile('schema.json'), 'Development');
  assert.equal(categorizeFile('stream_blob', 'video/mp4'), 'Videos');
  assert.equal(categorizeFile('unknown.xyz'), 'Other');
});

test('Segment planner partitions total bytes contiguously without gaps or overlaps', () => {
  const total = 10 * 1024 * 1024 + 7;
  const segs = planInitialSegments(total, 8);
  assert.equal(segs.length, 8);
  assert.equal(segs[0].startOffset, 0);
  assert.equal(segs[segs.length - 1].endOffset, total - 1);

  for (let i = 1; i < segs.length; i++) {
    assert.equal(segs[i].startOffset, segs[i - 1].endOffset + 1);
  }

  // Simulate partial progress and work-stealing split
  segs[0].state = 'downloading';
  segs[0].currentOffset = segs[0].startOffset + 64 * 1024;
  const newIdx = trySplitLargestSegment(segs);
  assert.notEqual(newIdx, null);
  assert.equal(segs.length, 9);
  assert.equal(computeTotalDownloaded(segs), 64 * 1024);

  // Mark all complete
  for (const s of segs) {
    s.currentOffset = s.endOffset + 1;
    s.state = 'completed';
  }
  assert.equal(allSegmentsCompleted(segs), true);
  assert.equal(computeTotalDownloaded(segs), total);
});

test('HLS & DASH parsers extract unencrypted variants and reject DRM-protected streams', () => {
  assert.equal(
    resolveRelativeUrl('https://cdn.example.com/hls/master.m3u8', '720p/index.m3u8'),
    'https://cdn.example.com/hls/720p/index.m3u8'
  );

  const masterHls = `#EXTM3U
#EXT-X-STREAM-INF:BANDWIDTH=2800000,RESOLUTION=1280x720,CODECS="avc1.4d401f,mp4a.40.2"
720p/stream.m3u8
#EXT-X-STREAM-INF:BANDWIDTH=5500000,RESOLUTION=1920x1080,CODECS="avc1.640028,mp4a.40.2"
1080p/stream.m3u8`;

  const hlsRes = parseHlsPlaylist('https://media.example.com/live/master.m3u8', masterHls);
  assert.equal(hlsRes.ok, true);
  if (hlsRes.ok) {
    assert.equal(hlsRes.value.variants.length, 2);
    assert.equal(hlsRes.value.variants[0].label, '1280x720');
    assert.equal(hlsRes.value.variants[1].url, 'https://media.example.com/live/1080p/stream.m3u8');
  }

  const encryptedHls = `#EXTM3U
#EXT-X-KEY:METHOD=AES-128,URI="https://keys.example.com/k.key"
#EXTINF:6.0,
seg0.ts`;
  const encRes = parseHlsPlaylist('https://media.example.com/enc/index.m3u8', encryptedHls);
  assert.equal(encRes.ok, false);
  if (!encRes.ok) assert.equal(encRes.code, 'DRM_PROTECTED');

  const drmDash = `<MPD><Period><AdaptationSet><ContentProtection schemeIdUri="urn:uuid:edef8ba9-79d6-4ace-a3c8-27dcd51d21ed"/><Representation id="1" width="1920" height="1080"><BaseURL>v.mp4</BaseURL></Representation></AdaptationSet></Period></MPD>`;
  const dashDrmRes = parseDashManifest('https://media.example.com/video.mpd', drmDash);
  assert.equal(dashDrmRes.ok, false);
  if (!dashDrmRes.ok) assert.equal(dashDrmRes.code, 'DRM_PROTECTED');

  const openDash = `<MPD><Period><AdaptationSet><Representation id="v1080" mimeType="video/mp4" codecs="avc1.640028" width="1920" height="1080" bandwidth="4500000"><BaseURL>1080p.mp4</BaseURL></Representation></AdaptationSet></Period></MPD>`;
  const dashOk = parseDashManifest('https://media.example.com/open/manifest.mpd', openDash);
  assert.equal(dashOk.ok, true);
  if (dashOk.ok) {
    assert.equal(dashOk.value.variants.length, 1);
    assert.equal(dashOk.value.variants[0].url, 'https://media.example.com/open/1080p.mp4');
  }
});

test('Formatting and URL list parser work deterministically', () => {
  assert.equal(formatBytes(0), '0 B');
  assert.equal(formatBytes(1024 * 1024), '1.00 MiB');
  assert.equal(formatEta(1024 * 100, 1024 * 10), '10s');
  const urls = parseUrlList(`
    # comment line
    https://a.example.com/1.zip
    https://a.example.com/1.zip
    https://b.example.com/2.tar.gz
  `);
  assert.deepEqual(urls, ['https://a.example.com/1.zip', 'https://b.example.com/2.tar.gz']);
});
