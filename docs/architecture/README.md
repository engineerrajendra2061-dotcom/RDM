# RDM Architecture Index

Welcome to the architectural documentation for **RDM — Rapid Download Manager**.

## Documents

1. [System Overview](system-overview.md) — Module layering, dependency DAG, threading model, and UI-to-engine isolation.
2. [Download Engine Specification](download-engine.md) — HTTP/HTTPS probing, multi-connection segmentation, dynamic segment splitting, single-stream fallback, rate limiting, and crash-safe `.rdm.part` persistence.
3. [Data Model & Persistence](data-model.md) — SQLite WAL schema, migrations, repository responsibilities, and backup/export design.
4. [Security & Privacy Model](security-model.md) — TLS verification, URL validation, path traversal defense, SHA-256 verification, and Native Messaging IPC framing.
5. [Packaging & Cross-Platform Delivery](packaging-and-ci.md) — Debian 12/13 `.deb` packaging, Windows 10/11 NSIS installer strategy, and CI matrix.

## Architectural Decisions Log

- **ADR-001 (UI Decoupling):** Core engine modules (`rdm_core` through `rdm_browser`) use portable C++20 without Qt Widgets dependencies. Only `rdm_ui` and `src/app` link Qt 6 Widgets/SVG. This allows `rdm-native-host` to remain lightweight and enables headless GoogleTest/ASan/UBSan test suites without a display server.
- **ADR-002 (Strict Portable C++20):** Target `-std=c++20` without C++23-only stdlib features (`<expected>`) to guarantee native compilation on Debian 12 (GCC 12), Ubuntu 24.04/Debian 13 (GCC 13/14), and Windows MSVC 2022.
- **ADR-003 (Direct Offset Staging vs Post-Concatenation):** Segmented downloads write directly to byte offsets within a single preallocated `<target>.rdm.part` staging file via positional `pwrite` / Win32 `WriteFile` with `OVERLAPPED`, paired with a periodic atomic `.rdm.meta` checkpoint. On completion, the file is verified via SHA-256 (if expected hash is known or computed for record) and atomically renamed to the final destination. This avoids doubling disk usage and eliminates slow segment-file concatenation on multi-gigabyte downloads.
