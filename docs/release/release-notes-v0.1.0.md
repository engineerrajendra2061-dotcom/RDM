# RDM — Rapid Download Manager v0.1.0 Release Notes

## Highlights

- **Universal C++20 Download Engine (`libcurl`)**: Arbitrary file extensions, dynamic multi-connection HTTP Range segmentation (1–16 connections), work-stealing tail-split optimization, automatic single-stream fallback, HTTP/HTTPS redirects, and proxy support.
- **Crash-Safe Pause & Resume**: `.rdmpart` + `.rdmmeta` checkpoints synchronized with SQLite WAL persistence, `ETag`/`Last-Modified` validation, SHA-256 integrity checks, and atomic file finalization.
- **Native Qt 6 Desktop Application**: Clean Light and Dark themes, sidebar category/status filtering, real-time progress bar delegate, toolbar search, drag-and-drop URLs, clipboard monitoring, system tray integration, and JSON history export/import.
- **Open Media Stream Inspector**: Parses direct media files, unencrypted HLS (`.m3u8`), and DASH (`.mpd`) manifests with explicit DRM/encryption refusal.
- **Download Scheduler**: Persistent SQLite-backed one-time and recurring schedules (`Start Queue`, `Pause All`, `Start Download`).
- **Browser Extensions (Chrome, Edge, Firefox)**: Manifest V3 extensions communicating via length-prefixed Native Messaging Host (`rdm-native-host`) over local Unix domain sockets (Linux) or Windows Named Pipes.
- **Installers & CI**: NSIS Modern UI 2 installer (`packaging/windows/rdm.nsi` -> `RDM-Setup.exe`), Debian 12/13 packaging (`scripts/package-debian.sh` -> `RDM-amd64.deb`), and GitHub Actions CI matrix with ASan/UBSan test gates.

## Release Readiness Checklist

- [x] Core C++20 libraries (`core`, `security`, `platform`, `networking`, `downloads`, `engine`, `database`, `queue`, `scheduler`, `media`, `browser`) implemented
- [x] Qt 6 desktop UI (`themes`, `models`, `widgets`, `dialogs`, `windows`, `resources`) wired into `rdm` executable
- [x] Chrome, Edge, and Firefox Manifest V3 browser extensions implemented
- [x] Unit, integration, and segmented performance benchmark suites wired via CTest/GoogleTest
- [x] Windows NSIS (`RDM-Setup.exe`) and Debian (`RDM-amd64.deb`) packaging pipelines and GitHub Actions CI defined
- [x] Installation guide, user manual, and troubleshooting documentation completed

## Build & Packaging Note

Native C++20/Qt 6 binary compilation and installer packaging require a Windows 10/11 (MSVC + Qt 6 + vcpkg + NSIS) or Debian 12/13 (`build-essential`, `cmake`, `ninja-build`, `qt6-base-dev`, `libcurl4-openssl-dev`, `libsqlite3-dev`, `libgtest-dev`) environment, or the included `.github/workflows/ci-and-release.yml` CI pipeline.
