# Packaging & Cross-Platform Delivery

## Target Platforms

- **Linux:** Debian 12 (Bookworm), Debian 13 (Trixie), and Ubuntu 24.04-derived distributions (including Zorin OS 18).
  - Deliverable: `RDM-amd64.deb`
- **Windows:** Windows 10 (x64) and Windows 11 (x64).
  - Deliverable: `RDM-Setup.exe`

## Debian Packaging Strategy (`packaging/debian/`)

- Built via CMake install rules (`GNUInstallDirs`) into staging directory + `dpkg-deb --build` (and/or CPack DEB generator with verified control scripts):
  - Binaries: `/usr/bin/rdm`, `/usr/libexec/rdm/rdm-native-host`
  - Desktop Entry: `/usr/share/applications/org.rdm.RapidDownloadManager.desktop`
  - Icons: `/usr/share/icons/hicolor/scalable/apps/rdm.svg` and PNG sizes
  - Native Messaging host templates: per-user registration on launch/setup without requiring elevated privileges during normal operation, plus optional system-wide manifests in `/etc/opt/chrome/native-messaging-hosts/`, `/etc/chromium/native-messaging-hosts/`, `/etc/opt/edge/native-messaging-hosts/`, `/usr/lib/mozilla/native-messaging-hosts/`.
- Depends only on standard Debian runtime packages (`libqt6widgets6`, `libqt6svg6`, `libcurl4` / `libcurl4t64`, `libsqlite3-0`, `libssl3` / `libssl3t64`) calculated cleanly via `dpkg-shlibdeps` or Debian 12/13 compatible dependency expressions.

## Windows Packaging Strategy (`packaging/windows/`)

- Native Win64 build using MSVC 2022 (or MinGW-w64) + Qt 6 Windows SDK + `windeployqt` + libcurl/OpenSSL/SQLite3 DLLs.
- Packaged with NSIS (`makensis`) using `packaging/windows/rdm.nsi` into `RDM-Setup.exe`:
  - Modern UI 2 installer/uninstaller
  - Start Menu & optional Desktop shortcuts
  - Application icon & Windows version resource metadata (`.rc`)
  - Native Messaging registry keys (`HKCU\Software\Google\Chrome\NativeMessagingHosts\...`, Edge, Firefox) without requiring Admin rights unless installing per-machine (`Program Files`)
  - Clean upgrade & uninstall support.

## Cross-Platform Build Reality on Linux Hosts

When building on a Linux host without a Windows Qt 6 SDK or MSVC environment:
- Native Linux builds (`cmake --preset linux-release`) and `RDM-amd64.deb` are built and verified directly on Linux.
- Windows artifacts (`RDM-Setup.exe`) are driven by a dedicated reproducible Windows workflow (`.github/workflows/windows-release.yml` + `scripts/package-windows.ps1` + `packaging/windows/rdm.nsi`), and if `mingw-w64` + `nsis` are available, NSIS script syntax and non-Qt core cross-compilation can be checked locally, while final `RDM-Setup.exe` bundling with `windeployqt` runs on a Windows 10/11 host or Windows CI runner.
