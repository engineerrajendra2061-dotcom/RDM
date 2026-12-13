# Download Engine Specification

## Transfer Lifecycle State Machine

```
  [Queued] ---> [Probing] ---> [Downloading] ---> [Verifying] ---> [Completed]
     ^              |                |    ^
     |              v                v    |
     +--------- [Paused] <-----------+----+
                    |
                    v
                [Failed] ---> (Retry -> [Probing])
                    |
                    v
               [Cancelled]
```

## Phase 1: Capability Probe

Before spawning segmented connections, `rdm_networking::HttpProber` inspects the target URL:
1. Issues a `HEAD` request (following up to 10 redirects with strict scheme validation at each hop via `CURLOPT_REDIR_PROTOCOLS_STR`).
2. If `HEAD` returns `405 Method Not Allowed` or `501`, or omits `Content-Length` / `Accept-Ranges`, issues a fallback `GET` with `Range: bytes=0-0`.
3. Captures:
   - `effective_url` (post-redirect URL)
   - `total_size` (from `Content-Range: bytes 0-0/<total>` or `Content-Length`)
   - `supports_ranges` (`true` iff `206 Partial Content` with valid `Content-Range` or `Accept-Ranges: bytes` and known `total_size > 0`)
   - `content_type` (MIME type)
   - `suggested_filename` (parsed safely from RFC 6266 `Content-Disposition` `filename*` UTF-8 -> `filename` -> URL path -> fallback `"download.bin"`)
   - `etag` and `last_modified` (validators for safe resume verification)
   - `http_version` (`1.1`, `2`, `3`)

**Universal File Rule:** Any legitimate downloadable response is accepted regardless of file extension or unknown MIME type (`application/octet-stream`, custom binary types, extensionless URLs).

## Phase 2: Segmentation & Dynamic Splitting

- **Single-Stream Fallback:** Used automatically if `!supports_ranges`, `total_size == 0`, or `total_size < min_segment_threshold` (default `512 KiB`).
- **Segmented Mode:** Divides `[0, total_size - 1]` into up to `max_connections` (default `8`, hard-capped conservatively at `16` to avoid server rate-limit abuse).
- **Dynamic Work Stealing:** When a fast segment finishes its assigned range while a slow segment still has > `256 KiB` remaining (`remaining > min_split_bytes`), the finished connection splits the largest active segment in half (`[mid, end]`) safely via atomic range boundary clamping, minimizing tail latency.
- **Bandwidth Throttling:** Token-bucket rate limiter enforced inside `libcurl` progress/write callbacks for both per-download limits and global aggregate caps.

## Phase 3: Crash Recovery & Resume Validation

- Active transfers write to `<destination>.rdm.part` (preallocated where supported) and persist segment offsets (`start`, `current`, `end`, `completed`) in both SQLite (`download_segments`) and an atomic sidecar `<destination>.rdm.meta` updated periodically and on pause/shutdown.
- On resume:
  - Sends `If-Range: <etag_or_last_modified>` when available (or re-probes size/`ETag`).
  - If the server returns `200 OK` (resource changed or ranges no longer supported), RDM safely restarts from offset 0 without corrupting partial bytes.
  - If `206 Partial Content` matches the expected size and validator, each incomplete segment resumes strictly from its committed `current` byte offset.

## Phase 4: Verification & Atomic Finalization

1. Ensures `sum(segment.bytes_written) == total_size` (or EOF reached for chunked unknown-length streams).
2. Computes SHA-256 over the completed `.rdm.part` file (and compares against user-supplied / server-provided digest when present).
3. Applies configured overwrite policy (`AutoRename`, `Ask`, `Overwrite`, `Skip`) via `rdm_downloads::DestinationResolver`.
4. Atomically renames `.rdm.part` to the final target path and removes `.rdm.meta`.
