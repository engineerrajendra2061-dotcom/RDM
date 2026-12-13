# System Overview

## Layered Module Dependency Graph

RDM enforces a strict Directed Acyclic Graph (DAG) across internal CMake library targets:

```
                   +---------------+
                   |    rdm (GUI)  |  (src/app + src/ui, Qt 6 Widgets/SVG)
                   +-------+-------+
                           |
         +-----------------+-----------------+
         |                 |                 |
         v                 v                 v
+-----------------+ +-------------+ +----------------+
|   rdm_scheduler | |  rdm_media  | |  rdm_browser   |  (+ rdm-native-host exe)
+--------+--------+ +------+------+ +--------+-------+
         |                 |                 |
         +--------+--------+--------+--------+
                  |                 |
                  v                 v
          +--------------+  +--------------+
          |  rdm_queue   |  |  rdm_engine  |
          +------+-------+  +------+-------+
                 |                 |
                 +--------+--------+
                          |
         +----------------+----------------+
         |                |                |
         v                v                v
+----------------+ +--------------+ +----------------+
| rdm_downloads  | | rdm_database | | rdm_networking |
+--------+-------+ +------+-------+ +--------+-------+
         |                |                  |
         +----------------+------------------+
                          |
         +----------------+----------------+
         |                                 |
         v                                 v
+----------------+                 +----------------+
|  rdm_platform  |                 |  rdm_security  |
+--------+-------+                 +--------+-------+
         |                                  |
         +----------------+-----------------+
                          |
                          v
                  +---------------+
                  |   rdm_core    |
                  +---------------+
```

## Module Responsibilities

| Module | Path | Purpose | External Dependencies |
| :--- | :--- | :--- | :--- |
| `rdm_core` | `src/core` | `Result<T>`, `Error`, structured logger, speed EWMA meter, byte formatting, settings schema | C++20 STL |
| `rdm_security` | `src/security` | URL validation, path/filename sanitization, OpenSSL EVP SHA-256, IPC framing | OpenSSL Crypto |
| `rdm_platform` | `src/platform/{linux,windows}` | XDG/Win32 paths, positional file I/O, preallocation, atomic rename, native host manifest registration, single-instance socket | OS APIs |
| `rdm_networking` | `src/networking` | `libcurl` easy/multi wrappers, URL probing, redirects, Range requests, proxy/TLS config, token-bucket rate limiter | `libcurl`, OpenSSL |
| `rdm_database` | `src/database` | SQLite3 WAL wrapper, schema migrations, repositories, atomic checkpoints, JSON backup/restore | `sqlite3` |
| `rdm_downloads` | `src/downloads` | Domain models (`DownloadItem`, `SegmentState`), MIME/extension categorization, `.rdm.meta` serialization, batch import/export | STL |
| `rdm_engine` | `src/engine` | Multi-connection segment scheduler, dynamic range splitting, single-stream fallback, retry/recovery, checksum verification | `rdm_networking`, `rdm_downloads`, `rdm_platform` |
| `rdm_queue` | `src/queue` | Active concurrency governance, priority queues, duplicate detection, batch enqueue | `rdm_engine`, `rdm_database` |
| `rdm_scheduler` | `src/scheduler` | Time-window and cron-like one-shot/recurring queue triggers | `rdm_queue` |
| `rdm_media` | `src/media` | Direct media format detection, non-DRM HLS (M3U8) & DASH (MPD) playlist/manifest parsing & DRM rejection | `rdm_networking`, `rdm_engine` |
| `rdm_browser` | `src/browser` | Native Messaging stdio host (`rdm-native-host`) + local IPC server/client to `rdm` | `rdm_security`, `rdm_platform` |
| `rdm_ui` | `src/ui` | Qt 6 Fluent-inspired Light/Dark theme, `MainWindow`, table models, delegates, tray, dialogs | `Qt6::Widgets`, `Qt6::Svg` |

## Threading & Concurrency Model

1. **UI Thread (Qt Main Event Loop):** Strictly reserved for widget rendering, user interaction, clipboard monitoring, and model updates. Receives snapshots/events from the core coordinator via lock-free or mutex-guarded queues dispatched with `Qt::QueuedConnection`.
2. **Coordinator / Queue Worker Thread:** Manages state transitions, queue slots, retry timers, and batched SQLite checkpoint commits (e.g., max every 500 ms or on state change).
3. **Engine Transfer Workers:** Each active download runs a lightweight transfer coordinator using `curl_multi` (asynchronous socket multiplexing across up to `N` active segments per download) or bounded worker pool, eliminating 1-OS-thread-per-segment overhead when dozens of connections are active.
4. **Disk Write Safety:** Positional writes (`pwrite` / Win32 `OVERLAPPED` `WriteFile`) allow concurrent segment ranges to write to disjoint byte offsets in `<file>.rdm.part` without global write lock contention on contiguous writes.
