const RESERVED_WINDOWS_NAMES = new Set([
  'CON',
  'PRN',
  'AUX',
  'NUL',
  'COM1',
  'COM2',
  'COM3',
  'COM4',
  'COM5',
  'COM6',
  'COM7',
  'COM8',
  'COM9',
  'LPT1',
  'LPT2',
  'LPT3',
  'LPT4',
  'LPT5',
  'LPT6',
  'LPT7',
  'LPT8',
  'LPT9',
]);

const FORBIDDEN_CHARS = new Set(['<', '>', ':', '"', '/', '\\', '|', '?', '*']);

function isForbiddenFilenameChar(ch: string): boolean {
  const code = ch.charCodeAt(0);
  if (code < 0x20 || code === 0x7f) {
    return true;
  }
  return FORBIDDEN_CHARS.has(ch);
}

export function sanitizeFilename(rawName: string, fallback = 'download.bin'): string {
  const lastFwd = rawName.lastIndexOf('/');
  const lastBwd = rawName.lastIndexOf('\\');
  const cut = Math.max(lastFwd, lastBwd);
  const leaf = cut !== -1 ? rawName.slice(cut + 1) : rawName;

  let sanitized = '';
  for (let i = 0; i < leaf.length; i++) {
    sanitized += isForbiddenFilenameChar(leaf[i]) ? '_' : leaf[i];
  }

  sanitized = sanitized.replace(/^[ .]+/, '').replace(/[ .]+$/, '');

  if (!sanitized || sanitized === '.' || sanitized === '..') {
    sanitized = fallback || 'download.bin';
  }

  const dotPos = sanitized.indexOf('.');
  const stem = dotPos === -1 ? sanitized : sanitized.slice(0, dotPos);
  if (RESERVED_WINDOWS_NAMES.has(stem.toUpperCase())) {
    sanitized = `_${sanitized}`;
  }

  const maxFilenameLength = 200;
  if (sanitized.length > maxFilenameLength) {
    const extPos = sanitized.lastIndexOf('.');
    if (extPos !== -1 && sanitized.length - extPos <= 24) {
      const ext = sanitized.slice(extPos);
      sanitized = sanitized.slice(0, maxFilenameLength - ext.length) + ext;
    } else {
      sanitized = sanitized.slice(0, maxFilenameLength);
    }
  }

  return sanitized;
}

export function extractContentDispositionFilename(headerValue: string | null | undefined): string {
  if (!headerValue) return '';

  // RFC 5987 filename*=UTF-8''...
  const starMatch = headerValue.match(/filename\*\s*=\s*(?:UTF-8''|utf-8'')?([^;\r\n]+)/i);
  if (starMatch && starMatch[1]) {
    const raw = starMatch[1].trim().replace(/^["']|["']$/g, '');
    try {
      return sanitizeFilename(decodeURIComponent(raw));
    } catch {
      return sanitizeFilename(raw);
    }
  }

  const quotedMatch = headerValue.match(/filename\s*=\s*"([^"]+)"/i);
  if (quotedMatch && quotedMatch[1]) {
    return sanitizeFilename(quotedMatch[1]);
  }

  const bareMatch = headerValue.match(/filename\s*=\s*([^;\r\n]+)/i);
  if (bareMatch && bareMatch[1]) {
    return sanitizeFilename(bareMatch[1].trim());
  }

  return '';
}
