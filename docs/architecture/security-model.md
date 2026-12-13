# Security & Privacy Model

## Threat Surface & Mandatory Controls

1. **TLS / Transport Security (`rdm_networking`)**
   - `CURLOPT_SSL_VERIFYPEER = 1L` and `CURLOPT_SSL_VERIFYHOST = 2L` are permanently enforced.
   - Minimum TLS 1.2 (`CURL_SSLVERSION_TLSv1_2`).
   - Strict protocol allowlists (`http,https` by default; `ftp` only when explicitly enabled for FTP URLs) across initial requests and HTTP redirects (`CURLOPT_REDIR_PROTOCOLS_STR`), blocking SSRF/local-scheme downgrade redirects (`file://`, `gopher://`, `dict://`).

2. **URL & Header Injection Defense (`rdm_security`)**
   - Rejects URLs containing ASCII control characters (`0x00–0x1F`, `0x7F`), embedded newlines, or unsupported schemes.
   - Parses `Content-Disposition` via strict RFC 6266 token/quoted-string grammar without trusting raw path separators (`/` or `\`) or `..` segments.

3. **Path Traversal & Safe Filename Handling (`rdm_security`)**
   - Strips directory components, control chars, null bytes, and leading/trailing whitespace/dots.
   - Guards Windows reserved device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9`, `LPT1`–`LPT9`).
   - Canonicalizes `destination_dir` and verifies that `lexically_relative` final output path remains strictly confined inside `destination_dir`.
   - Enforces safe non-destructive collision resolution (`file (1).ext`) unless user explicitly configures overwrite.

4. **File Integrity (`rdm_security`)**
   - Uses OpenSSL `EVP_MD_CTX` (`EVP_sha256()`) for streaming SHA-256 verification.
   - Temporary files are isolated as `<filename>.rdm.part` and never renamed to final filename until transfer + size + optional SHA-256 checks succeed.

5. **Browser Native Messaging IPC (`rdm_browser`)**
   - Native Messaging uses standard 4-byte native-endian length prefix + JSON payload, strictly bounded to `<= 1 MiB` before allocating buffer.
   - Extension manifests pin exact authorized extension IDs/origins (`allowed_origins` for Chrome/Edge, `allowed_extensions` for Firefox).
   - Local desktop socket binds strictly to per-user runtime directory / loopback with user permissions (`0600` Unix socket on Linux, user-scoped named pipe DACL on Windows).
   - RDM **never** reads browser cookies/password stores, collects telemetry, or phones home without explicit user-initiated update check.

6. **Media & Copyright Policy (`rdm_media`)**
   - RDM inspects HLS/DASH manifests only to download unencrypted, authorized media streams.
   - Presence of DRM keys (`Widevine`, `PlayReady`, `FairPlay`, `SAMPLE-AES` protected streams) or platform protections causes immediate clean rejection with a clear user explanation — never DRM circumvention.
