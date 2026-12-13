# RDM — Rapid Download Manager User Manual

## Overview

RDM is a universal native download manager engineered for maximum practical throughput, reliable pause/resume across restarts, automatic file categorization, and complete user privacy.

---

## 1. Adding Downloads

- **Single Download (`Ctrl+N` or `+ Add Download`)**:
  1. Paste any HTTP or HTTPS URL (or click **Paste** to read from the clipboard).
  2. Click **Probe** to inspect server `Content-Length`, `Accept-Ranges` support, filename from `Content-Disposition`, and MIME type before starting.
  3. Optionally customize destination folder, filename, connection count (`1–16`), per-download speed limit, and expected **SHA-256** checksum.
- **Batch Downloads (`Ctrl+B` or `Add Batch`)**:
  - Paste multiple URLs (one per line) or import a `.txt`/`.json` URL list file.
  - Comments starting with `#` are ignored automatically.
- **Drag-and-Drop**:
  - Drag any link from your browser directly into the RDM window to open the Add Download dialog pre-filled.
- **Clipboard Monitoring**:
  - When enabled in **Settings**, copying an HTTP/HTTPS URL triggers a subtle notification for one-click capture.
- **Duplicate URL Protection**:
  - RDM checks your active queue and history before adding a duplicate URL and asks whether you want to download it again.

---

## 2. High-Speed Segmented Engine & Pause/Resume

- When a server supports HTTP `Range` requests (`Accept-Ranges: bytes` or HTTP `206 Partial Content`), RDM splits the file into parallel byte ranges (up to 16 connections) and performs **dynamic work-stealing**: when a worker finishes early, it splits the largest remaining active segment in half to eliminate tail latency.
- Transfers write into a temporary `.rdmpart` file paired with a `.rdmmeta` checkpoint file and SQLite state so pausing, network interruptions, or application restarts resume from the exact byte offset without corruption.
- When a transfer completes, RDM verifies the optional SHA-256 hash and atomically renames the `.rdmpart` file to its final destination.
- Servers without range support automatically fall back to a single-stream download cleanly.

---

## 3. Categories & Organization

RDM accepts **any** file extension or unknown binary stream without restrictions and classifies downloads into 8 categories:
- **Documents** (`PDF`, `DOCX`, `XLSX`, `PPTX`, `TXT`, `CSV`, `EPUB`, ...)
- **Videos** (`MP4`, `MKV`, `WEBM`, `MOV`, `AVI`, `TS`, ...)
- **Music** (`MP3`, `FLAC`, `WAV`, `AAC`, `OGG`, `OPUS`, ...)
- **Programs** (`EXE`, `MSI`, `DEB`, `AppImage`, `DMG`, ...)
- **Archives** (`ZIP`, `RAR`, `7Z`, `TAR`, `GZ`, `XZ`, `ISO`, ...)
- **Images** (`PNG`, `JPG`, `WEBP`, `SVG`, `PSD`, ...)
- **Development** (`JSON`, `YAML`, `SQL`, `C/C++`, `TS`, `PY`, `WHL`, ...)
- **Other** (arbitrary extensions and unknown binaries)

Enable **Organize by Category** in **Settings** to sort completed files into dedicated category subfolders automatically.

---

## 4. Queue, Priority & Bandwidth Control

- **Simultaneous Downloads**: Configure the maximum number of active concurrent downloads (`1–16`). Additional items remain **Queued** and start automatically when slots free up.
- **Priorities**: Set individual downloads to **High**, **Normal**, or **Low** priority so urgent transfers run first.
- **Speed Limits**: Apply a **Global Speed Limit** in Settings or a **Per-Download Speed Limit** in download properties without interrupting active transfers.

---

## 5. Open Media Stream Inspector (HLS / DASH)

- Open **Tools → Media Stream Inspector** and enter a direct media URL, `.m3u8` (HLS), or `.mpd` (DASH) manifest URL.
- RDM parses available resolutions, codecs, and bitrates so you can choose a specific quality variant.
- **Compliance & DRM Policy**: RDM inspects only openly accessible streams. If a manifest declares DRM encryption (Widevine, PlayReady, FairPlay, or `SAMPLE-AES` / `ContentProtection`), RDM refuses the stream and explains clearly why it is unsupported.

---

## 6. Download Scheduler

- Open **Tools → Download Scheduler** to schedule:
  - **Start Queue** (e.g., off-peak overnight hours)
  - **Pause All** (e.g., start of workday)
  - **Start Specific Download**
- Schedules support one-time execution or repeating intervals (hourly, daily, etc.) and persist in SQLite.

---

## 7. History Backup & Restore

- Use **File → Export History (JSON)** to back up your download metadata and URLs.
- Use **File → Import History (JSON)** on another machine or after reinstalling to restore records safely.
