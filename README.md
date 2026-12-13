# RDM — Rapid Download Manager

**RDM (Rapid Download Manager)** is a native C++20 and Qt 6 universal desktop download manager built for Windows 10/11 and Debian 12/13 (and compatible Linux distributions).

## Core Principles

- **Universal Downloading:** Never restricts downloads by a hardcoded extension allowlist. Automatically resolves filenames, MIME types, `Content-Disposition`, redirects, and HTTP Range support.
- **IDM-Class Acceleration:** Multi-connection segmented HTTP/HTTPS transfers using Range requests with dynamic segment splitting, safe automatic fallback to single-stream downloads, atomic preallocated disk staging, and SHA-256 verification.
- **One-Click Experience:** Instant URL addition, pause/resume/retry, batch queues, clipboard detection, and native browser integration for Chrome, Edge, and Firefox.
- **Privacy & Lifetime Usability:** Local SQLite persistence, zero mandatory accounts, zero subscriptions, zero hidden telemetry, strict TLS certificate validation, and user-controlled updates.

## Technology Stack

- **Language:** C++20 (strict portable subset targeting GCC 12+, Clang 15+, MSVC 2022)
- **Desktop UI:** Qt 6 (Widgets + SVG, Windows 11 Fluent-inspired Light/Dark themes)
- **Networking:** `libcurl` + OpenSSL (HTTP/1.1, HTTP/2, HTTP/3 where built in libcurl, HTTPS, FTP)
- **Database:** SQLite 3 (WAL mode, schema migrations, crash-safe transactions)
- **Build & QA:** CMake 3.22+, Ninja, CPack, GoogleTest, CTest, ASan/UBSan, `clang-tidy`
- **Packaging:** NSIS (`RDM-Setup.exe`) and native Debian package (`RDM-amd64.deb`)

## Project Layout

See [docs/architecture/README.md](docs/architecture/README.md) for the complete architecture index and module dependency graph, and [docs/development/build-setup.md](docs/development/build-setup.md) for toolchain prerequisites and build commands.
