export interface UrlValidationOptions {
  allowHttp?: boolean;
  allowHttps?: boolean;
  allowFtp?: boolean;
}

export interface ParsedUrl {
  normalizedUrl: string;
  scheme: string;
  host: string;
  port?: number;
  path: string;
  query: string;
  suggestedFilename: string;
}

export type ValidationResult<T> =
  | { ok: true; value: T }
  | { ok: false; code: 'INVALID_URL' | 'UNSUPPORTED_PROTOCOL'; error: string };

function containsControlOrNewline(input: string): boolean {
  for (let i = 0; i < input.length; i++) {
    const code = input.charCodeAt(i);
    if (code < 0x20 || code === 0x7f) {
      return true;
    }
  }
  return false;
}

function hexDigitValue(ch: string): number {
  const c = ch.charCodeAt(0);
  if (c >= 48 && c <= 57) return c - 48;
  if (c >= 97 && c <= 102) return 10 + (c - 97);
  if (c >= 65 && c <= 70) return 10 + (c - 65);
  return -1;
}

function percentDecodeLeaf(input: string): string {
  let out = '';
  for (let i = 0; i < input.length; i++) {
    if (input[i] === '%' && i + 2 < input.length) {
      const hi = hexDigitValue(input[i + 1]);
      const lo = hexDigitValue(input[i + 2]);
      if (hi >= 0 && lo >= 0) {
        const decoded = (hi << 4) | lo;
        if (decoded >= 0x20 && decoded !== 0x7f && decoded !== 47 && decoded !== 92) {
          out += String.fromCharCode(decoded);
        } else {
          out += '_';
        }
        i += 2;
        continue;
      }
    }
    out += input[i];
  }
  return out;
}

export function validateAndParseUrl(
  rawUrl: string,
  options: UrlValidationOptions = {}
): ValidationResult<ParsedUrl> {
  const allowHttp = options.allowHttp ?? true;
  const allowHttps = options.allowHttps ?? true;
  const allowFtp = options.allowFtp ?? true;

  const trimmed = rawUrl.trim();
  if (!trimmed) {
    return { ok: false, code: 'INVALID_URL', error: 'URL is empty.' };
  }

  if (containsControlOrNewline(trimmed)) {
    return {
      ok: false,
      code: 'INVALID_URL',
      error: 'URL contains forbidden control characters.',
    };
  }

  const schemePos = trimmed.indexOf('://');
  if (schemePos <= 0) {
    return {
      ok: false,
      code: 'INVALID_URL',
      error: 'URL is missing a valid scheme separator (://).',
    };
  }

  const scheme = trimmed.slice(0, schemePos).toLowerCase();
  const schemeAllowed =
    (scheme === 'http' && allowHttp) ||
    (scheme === 'https' && allowHttps) ||
    (scheme === 'ftp' && allowFtp);

  if (!schemeAllowed) {
    return {
      ok: false,
      code: 'UNSUPPORTED_PROTOCOL',
      error: `Unsupported or disallowed URL scheme: ${scheme}`,
    };
  }

  const rest = trimmed.slice(schemePos + 3);
  const slashPos = rest.indexOf('/');
  const queryPos = rest.indexOf('?');
  const fragPos = rest.indexOf('#');
  const candidates = [slashPos, queryPos, fragPos].filter((p) => p !== -1);
  const authorityEnd = candidates.length > 0 ? Math.min(...candidates) : rest.length;

  const authority = rest.slice(0, authorityEnd);
  if (!authority) {
    return { ok: false, code: 'INVALID_URL', error: 'URL authority/host is empty.' };
  }

  const atPos = authority.lastIndexOf('@');
  const hostPort = atPos !== -1 ? authority.slice(atPos + 1) : authority;
  if (!hostPort) {
    return { ok: false, code: 'INVALID_URL', error: 'URL host is empty.' };
  }

  let host = '';
  let port: number | undefined;

  if (hostPort.startsWith('[')) {
    const closeBracket = hostPort.indexOf(']');
    if (closeBracket <= 1) {
      return {
        ok: false,
        code: 'INVALID_URL',
        error: 'Malformed IPv6 host literal in URL.',
      };
    }
    host = hostPort.slice(1, closeBracket);
    const afterBracket = hostPort.slice(closeBracket + 1);
    if (afterBracket) {
      if (!afterBracket.startsWith(':') || afterBracket.length === 1) {
        return {
          ok: false,
          code: 'INVALID_URL',
          error: 'Malformed port in IPv6 URL authority.',
        };
      }
      const portStr = afterBracket.slice(1);
      if (!/^\d+$/.test(portStr)) {
        return { ok: false, code: 'INVALID_URL', error: 'Invalid TCP port in URL.' };
      }
      const parsedPort = Number(portStr);
      if (!Number.isInteger(parsedPort) || parsedPort <= 0 || parsedPort > 65535) {
        return { ok: false, code: 'INVALID_URL', error: 'Invalid TCP port in URL.' };
      }
      port = parsedPort;
    }
  } else {
    const colonPos = hostPort.lastIndexOf(':');
    if (colonPos !== -1) {
      host = hostPort.slice(0, colonPos);
      const portStr = hostPort.slice(colonPos + 1);
      if (!portStr) {
        return {
          ok: false,
          code: 'INVALID_URL',
          error: "Empty TCP port after ':' in URL.",
        };
      }
      if (!/^\d+$/.test(portStr)) {
        return { ok: false, code: 'INVALID_URL', error: 'Invalid TCP port in URL.' };
      }
      const parsedPort = Number(portStr);
      if (!Number.isInteger(parsedPort) || parsedPort <= 0 || parsedPort > 65535) {
        return { ok: false, code: 'INVALID_URL', error: 'Invalid TCP port in URL.' };
      }
      port = parsedPort;
    } else {
      host = hostPort;
    }
  }

  if (!host || /[\s\t]/.test(host)) {
    return { ok: false, code: 'INVALID_URL', error: 'Invalid hostname in URL.' };
  }

  const suffix = rest.slice(authorityEnd);
  const suffixFrag = suffix.indexOf('#');
  const withoutFragment = suffixFrag !== -1 ? suffix.slice(0, suffixFrag) : suffix;

  const suffixQuery = withoutFragment.indexOf('?');
  const path =
    suffixQuery !== -1
      ? withoutFragment.slice(0, suffixQuery) || '/'
      : withoutFragment || '/';
  const query = suffixQuery !== -1 ? withoutFragment.slice(suffixQuery + 1) : '';

  let suggestedFilename = '';
  const lastSlash = path.lastIndexOf('/');
  if (lastSlash !== -1 && lastSlash + 1 < path.length) {
    suggestedFilename = percentDecodeLeaf(path.slice(lastSlash + 1));
  }

  return {
    ok: true,
    value: {
      normalizedUrl: `${scheme}://${authority}${withoutFragment}`,
      scheme,
      host,
      port,
      path,
      query,
      suggestedFilename,
    },
  };
}
