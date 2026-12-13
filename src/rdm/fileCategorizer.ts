import type { FileCategory } from './types';

export const ALL_CATEGORIES: FileCategory[] = [
  'Documents',
  'Videos',
  'Music',
  'Programs',
  'Archives',
  'Images',
  'Development',
  'Other',
];

const COMPOUND_ARCHIVES = ['tar.gz', 'tar.bz2', 'tar.xz', 'tar.zst', 'tar.lz4', 'tar.lz'];

const EXT_MAP: Record<Exclude<FileCategory, 'Other'>, string[]> = {
  Documents: [
    'pdf', 'doc', 'docx', 'xls', 'xlsx', 'ppt', 'pptx',
    'txt', 'rtf', 'csv', 'epub', 'mobi', 'odt',
  ],
  Videos: [
    'mp4', 'mkv', 'avi', 'mov', 'wmv', 'flv', 'webm',
    'm4v', 'mpeg', 'mpg', '3gp', 'ts',
  ],
  Music: [
    'mp3', 'wav', 'flac', 'aac', 'm4a', 'ogg', 'opus',
    'wma', 'aiff', 'alac',
  ],
  Programs: [
    'exe', 'msi', 'msix', 'appx', 'deb', 'rpm', 'appimage',
    'iso', 'img', 'dmg', 'apk',
  ],
  Archives: [
    'zip', 'rar', '7z', 'tar', 'gz', 'bz2', 'xz', 'zst',
    'tgz', 'tbz2', 'txz', 'lz', 'lzma', 'cab',
  ],
  Images: [
    'jpg', 'jpeg', 'png', 'gif', 'webp', 'svg', 'bmp',
    'tiff', 'ico', 'avif',
  ],
  Development: [
    'html', 'htm', 'css', 'js', 'mjs', 'cjs', 'json', 'xml',
    'yaml', 'yml', 'sql', 'py', 'cpp', 'c', 'h', 'hpp',
    'cc', 'cxx', 'java', 'rs', 'go', 'ts', 'tsx',
  ],
};

function hasExtension(lowerName: string, ext: string): boolean {
  return lowerName.length > ext.length && lowerName.endsWith(`.${ext}`);
}

export function categorizeFile(filename: string, mimeType = ''): FileCategory {
  const lower = filename.toLowerCase();

  for (const comp of COMPOUND_ARCHIVES) {
    if (hasExtension(lower, comp)) {
      return 'Archives';
    }
  }

  for (const [category, exts] of Object.entries(EXT_MAP) as Array<
    [Exclude<FileCategory, 'Other'>, string[]]
  >) {
    for (const ext of exts) {
      if (hasExtension(lower, ext)) {
        return category;
      }
    }
  }

  if (mimeType) {
    const lowerMime = mimeType.toLowerCase().split(';')[0].trim();
    if (lowerMime.startsWith('video/')) return 'Videos';
    if (lowerMime.startsWith('audio/')) return 'Music';
    if (lowerMime.startsWith('image/')) return 'Images';
    if (
      lowerMime.startsWith('text/html') ||
      lowerMime.startsWith('text/css') ||
      lowerMime.startsWith('text/javascript') ||
      lowerMime.startsWith('application/json') ||
      lowerMime.startsWith('application/xml')
    ) {
      return 'Development';
    }
    if (
      lowerMime.startsWith('text/') ||
      lowerMime === 'application/pdf' ||
      lowerMime.includes('officedocument') ||
      lowerMime.includes('msword') ||
      lowerMime.includes('ms-excel')
    ) {
      return 'Documents';
    }
    if (
      lowerMime.includes('zip') ||
      lowerMime.includes('compressed') ||
      lowerMime.includes('tar') ||
      lowerMime.includes('7z') ||
      lowerMime.includes('archive')
    ) {
      return 'Archives';
    }
    if (
      lowerMime === 'application/x-msdos-program' ||
      lowerMime === 'application/x-debian-package' ||
      lowerMime === 'application/x-rpm' ||
      lowerMime === 'application/vnd.android.package-archive'
    ) {
      return 'Programs';
    }
  }

  return 'Other';
}

export function getCategoryDefaultSubfolder(category: FileCategory): string {
  return category;
}
