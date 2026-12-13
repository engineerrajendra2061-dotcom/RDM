# RDM — Rapid Download Manager Installation Guide

RDM is distributed as native installers for **Windows 10/11** and **Debian 12/13**, with zero mandatory subscriptions, no online accounts, and full offline operation.

---

## 1. Windows 10 & Windows 11 (`RDM-Setup.exe`)

1. Download `RDM-Setup.exe` from the release artifacts.
2. Double-click `RDM-Setup.exe` and approve the User Account Control (UAC) prompt.
3. Choose optional components during setup:
   - **RDM Core Application (Required)** — Native `rdm.exe`, `rdm-native-host.exe`, and Qt 6 runtime libraries.
   - **Desktop Shortcut** — Adds a shortcut to your Desktop.
   - **Browser Native Messaging Integration** — Registers Chrome, Microsoft Edge, and Firefox native messaging host keys.
   - **Start Automatically with Windows** — Starts RDM minimized in the system tray on sign-in.
4. Click **Finish** to launch RDM immediately.

### Upgrading or Uninstalling on Windows
- Run a newer `RDM-Setup.exe` directly to upgrade in place; your SQLite download history and `settings.json` in `%APPDATA%\RDM` are preserved.
- To remove RDM cleanly, use **Settings → Apps → Installed Apps → RDM — Rapid Download Manager → Uninstall**, or run `Uninstall-RDM.exe` in the installation folder.

---

## 2. Debian 12 (Bookworm) & Debian 13 (Trixie) (`RDM-amd64.deb`)

Install the native Debian package using `apt` so all Qt 6, libcurl, OpenSSL, and SQLite runtime dependencies are resolved automatically:

```bash
sudo apt update
sudo apt install ./RDM-amd64.deb
```

Launch RDM from your desktop application menu (**Internet / Network → RDM — Rapid Download Manager**) or via terminal:

```bash
rdm
```

### Uninstalling on Debian
```bash
sudo apt remove rdm
```
User configuration (`~/.config/rdm`), SQLite database (`~/.local/share/rdm`), and downloaded files are kept intact.

---

## 3. Browser Extensions (Chrome, Edge, Firefox)

RDM includes native Manifest V3 browser extensions in `/usr/share/rdm/extensions` (Debian) or `C:\Program Files\RDM\extensions` (Windows).

### Google Chrome & Microsoft Edge
1. Open `chrome://extensions` (or `edge://extensions`).
2. Enable **Developer mode**.
3. Click **Load unpacked** and select `extensions/chrome` (or `extensions/edge`).
4. Copy the generated extension ID and enter it inside RDM under **Tools → Browser Integration → Install / Update Manifests** so the native messaging bridge accepts requests from that exact extension ID.

### Mozilla Firefox
1. Open `about:debugging#/runtime/this-firefox`.
2. Click **Load Temporary Add-on...** and select `extensions/firefox/manifest.json` (or install the signed `.xpi` package when published).
3. Firefox uses the fixed extension ID `rdm-extension@rdm.org`, which is pre-configured by the installer.

---

## 4. Building from Source

See [docs/development/build-setup.md](../development/build-setup.md) for CMake presets, Ninja builds, ASan/UBSan test suites, and packaging scripts (`scripts/package-debian.sh`, `scripts/package-windows.ps1`).
