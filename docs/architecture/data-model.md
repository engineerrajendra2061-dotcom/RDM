# Data Model & Persistence

RDM stores all persistent state locally in an ACID SQLite 3 database (`rdm.sqlite`) located in the user's platform data directory (`$XDG_DATA_HOME/RDM/` on Linux, `%LOCALAPPDATA%\RDM\` on Windows).

## SQLite Configuration

- `PRAGMA journal_mode = WAL;` — concurrent reads from UI while coordinator commits checkpoints
- `PRAGMA synchronous = NORMAL;` — crash-safe with high write throughput
- `PRAGMA foreign_keys = ON;` — referential integrity between downloads and segments
- `PRAGMA busy_timeout = 5000;` — resilient multi-connection locking

## Core Schema (`v1`)

1. **`schema_migrations`**: `(version INTEGER PRIMARY KEY, applied_at TEXT NOT NULL)`
2. **`downloads`**:
   - `id TEXT PRIMARY KEY` (UUID v4)
   - `url TEXT NOT NULL`, `effective_url TEXT`
   - `destination_dir TEXT NOT NULL`, `filename TEXT NOT NULL`, `part_path TEXT NOT NULL`
   - `category TEXT NOT NULL` (`documents`, `videos`, `music`, `programs`, `archives`, `images`, `development`, `other`)
   - `mime_type TEXT`, `etag TEXT`, `last_modified TEXT`, `expected_sha256 TEXT`, `actual_sha256 TEXT`
   - `total_bytes INTEGER NOT NULL DEFAULT -1` (`-1` = unknown chunked length)
   - `downloaded_bytes INTEGER NOT NULL DEFAULT 0`
   - `status INTEGER NOT NULL` (Queued, Probing, Downloading, Paused, Verifying, Completed, Failed, Cancelled)
   - `supports_ranges INTEGER NOT NULL DEFAULT 0`
   - `max_connections INTEGER NOT NULL DEFAULT 8`
   - `speed_limit_bps INTEGER NOT NULL DEFAULT 0` (`0` = unlimited)
   - `priority INTEGER NOT NULL DEFAULT 0`
   - `error_code INTEGER NOT NULL DEFAULT 0`, `error_message TEXT`
   - `retry_count INTEGER NOT NULL DEFAULT 0`
   - `created_at INTEGER NOT NULL`, `updated_at INTEGER NOT NULL`, `completed_at INTEGER`
3. **`download_segments`**:
   - `download_id TEXT NOT NULL REFERENCES downloads(id) ON DELETE CASCADE`
   - `segment_index INTEGER NOT NULL`
   - `start_offset INTEGER NOT NULL`, `current_offset INTEGER NOT NULL`, `end_offset INTEGER NOT NULL`
   - `state INTEGER NOT NULL`
   - `PRIMARY KEY (download_id, segment_index)`
4. **`schedules`**:
   - `id TEXT PRIMARY KEY`, `name TEXT NOT NULL`, `cron_or_time TEXT NOT NULL`, `action TEXT NOT NULL`, `enabled INTEGER NOT NULL`, `next_run_at INTEGER`
5. **`settings`**:
   - `key TEXT PRIMARY KEY`, `value TEXT NOT NULL`
6. **`media_metadata`**:
   - `download_id TEXT PRIMARY KEY REFERENCES downloads(id) ON DELETE CASCADE`
   - `container_format TEXT`, `video_codec TEXT`, `audio_codec TEXT`, `duration_ms INTEGER`, `width INTEGER`, `height INTEGER`, `source_type TEXT` (direct, hls, dash)

## Crash Recovery & Lifetime Compatibility

- All multi-row updates (`downloads` + `download_segments`) run inside `BEGIN IMMEDIATE` transactions.
- Forward-only versioned SQL migrations ensure older databases upgrade automatically when RDM updates.
- Users can export/import download history and settings to portable JSON snapshots at any time without cloud dependencies.
