# RDM — Troubleshooting Guide

## Downloads Use 1 Connection Instead of Multiple Connections
- **Cause**: The remote server does not advertise `Accept-Ranges: bytes` or omits `Content-Length` (chunked transfer encoding), or the file is smaller than the minimum segment size threshold (`256 KiB`).
- **Behavior**: RDM automatically falls back to a safe single-connection stream to guarantee file integrity.

## Resume Starts From 0% After Pause
- **Cause**: The remote server returned a different `ETag` / `Last-Modified` header or rejected the `Range` request with HTTP `200 OK` instead of `206 Partial Content`.
- **Behavior**: RDM detects remote file changes to prevent silent corruption and cleanly restarts the file.

## SHA-256 Checksum Mismatch
- **Cause**: The downloaded bytes did not match the expected SHA-256 digest entered when adding the download.
- **Resolution**: Verify the expected hash from the publisher, then click **Retry** on the failed item. RDM keeps failed `.rdmpart` files out of your final destination folder so corrupted files are never finalized.

## Browser Extension Reports "Cannot Connect to RDM"
1. Verify RDM is running (check your system tray).
2. Open **Tools → Browser Integration** inside RDM.
3. Confirm the installed browser extension ID matches the manifest registered for Chrome or Edge (`chrome://extensions` → copy ID → click **Install / Update Manifests**).
4. Restart the browser completely so it reloads Native Messaging Host manifests.

## Media Inspector Rejects an HLS or DASH Stream
- **Cause**: The manifest contains DRM protection (`#EXT-X-KEY` with non-NONE encryption, `SAMPLE-AES`, or DASH `<ContentProtection>` elements).
- **Policy**: RDM does not bypass DRM or access-control mechanisms. Only open, unencrypted streams and direct media files are supported.

## Proxy or Corporate Firewall Errors
- Open **Settings → Network & Proxy**.
- Select **System Proxy**, **Manual HTTP**, or **Manual SOCKS5**, and enter your host, port, and optional credentials.
- RDM uses strict TLS certificate verification (`CURLOPT_SSL_VERIFYPEER` + `CURLOPT_SSL_VERIFYHOST`) by default; ensure your corporate root CA is installed in the OS certificate store.

## Where Are Logs and Data Stored?
Run `rdm --check-paths` to print exact paths for your OS:
- **Linux**: `~/.config/rdm/settings.json`, `~/.local/share/rdm/rdm.db`, `~/.local/share/rdm/logs/rdm.log`
- **Windows**: `%APPDATA%\RDM\settings.json`, `%LOCALAPPDATA%\RDM\rdm.db`, `%LOCALAPPDATA%\RDM\logs\rdm.log`
