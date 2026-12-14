# RDM — Rapid Download Manager Installation Guide

RDM ships as **two self-contained, all-in-one installers**—every component (desktop application, multi-connection download engine, SQLite database layer, Native Messaging bridge, and Chrome/Brave/Edge/Firefox browser extensions) is bundled inside the installer itself:

| Operating System | Installer File | Included Components |
| --- | --- | --- |
| **Windows 10 / 11 (64-bit)** | `RDM-Setup.exe` | RDM app, Qt 6 & MSVC runtimes, libcurl/OpenSSL/SQLite3, Native Messaging registry keys, and all browser extensions (`C:\Program Files\RDM\extensions\`) |
| **Ubuntu (22.04 / 24.04+)** | `RDM-amd64.deb` | RDM app, desktop launcher & icon, system-wide Native Messaging manifests, and all browser extensions (`/usr/share/rdm/extensions/`) |
| **Zorin OS (17 / 18)** | `RDM-amd64.deb` | Same universal `.deb` package with full Zorin Software & Zorin Menu integration |

---

## 1. Windows 10 & Windows 11

### Install RDM
1. Download **`RDM-Setup.exe`** from the GitHub **Releases** page.
2. Double-click **`RDM-Setup.exe`** (click **Yes** if User Account Control prompts).
3. Keep **Browser Extensions & Native Messaging Integration** checked and click **Install**.
4. Click **Finish** to launch **RDM — Rapid Download Manager**.

### Enable the Bundled Browser Extension
All extensions are already installed inside `C:\Program Files\RDM\extensions\` and the Native Messaging bridge is already registered in the Windows Registry.

- **Google Chrome:** Open `chrome://extensions` → toggle **Developer mode** ON → click **Load unpacked** → select `C:\Program Files\RDM\extensions\chrome`.
- **Brave:** Open `brave://extensions` → toggle **Developer mode** ON → click **Load unpacked** → select `C:\Program Files\RDM\extensions\chrome`.
- **Microsoft Edge:** Open `edge://extensions` → toggle **Developer mode** ON → click **Load unpacked** → select `C:\Program Files\RDM\extensions\edge`.
- **Mozilla Firefox:** Open `about:addons` → click the gear icon → **Install Add-on From File…** → choose `C:\Program Files\RDM\extensions\rdm-firefox.xpi`.

### Uninstall on Windows
Open **Settings → Apps → Installed apps**, find **RDM — Rapid Download Manager**, and click **Uninstall** (or run `C:\Program Files\RDM\Uninstall-RDM.exe`).

---

## 2. Ubuntu (22.04 LTS, 24.04 LTS, and Newer)

### Install RDM
1. Download **`RDM-amd64.deb`** from the GitHub **Releases** page.
2. Open **Terminal** and run:
   ```bash
   sudo apt update
   sudo apt install ~/Downloads/RDM-amd64.deb
   ```
   `apt` automatically installs any needed Qt 6 / libcurl / SQLite3 runtime libraries, configures Native Messaging for Chrome, Chromium, Brave, Edge, and Firefox, and installs all bundled extensions under `/usr/share/rdm/extensions/`.
3. Launch **RDM — Rapid Download Manager** from the Ubuntu Applications launcher (or run `rdm` in Terminal).

### Enable the Bundled Browser Extension
- **Chrome / Chromium / Brave / Edge:** Open `chrome://extensions` (or `brave://extensions` / `edge://extensions`) → turn on **Developer mode** → click **Load unpacked** → select `/usr/share/rdm/extensions/chrome` (or `/usr/share/rdm/extensions/edge`).
- **Firefox:** RDM installs `/usr/share/mozilla/extensions/{ec8030f7-c20a-464f-9b0e-13a3a9e97384}/rdm@rdm-project.org.xpi` automatically. You can also load `/usr/share/rdm/extensions/rdm-firefox.xpi` from `about:addons` → **Install Add-on From File…**.

### Uninstall on Ubuntu
```bash
sudo apt remove rdm
```

---

## 3. Zorin OS (17 & 18)

### Install RDM
1. Download **`RDM-amd64.deb`** from the GitHub **Releases** page.
2. **Option A (One-Click GUI):** Open **Files**, go to **Downloads**, double-click **`RDM-amd64.deb`**, and click **Install** in Zorin **Software**.
3. **Option B (Terminal):**
   ```bash
   sudo apt update
   sudo apt install ~/Downloads/RDM-amd64.deb
   ```
4. Open **Zorin Menu → Internet → RDM — Rapid Download Manager**.

### Enable the Bundled Browser Extension
- **Brave (Zorin OS default browser):** Open `brave://extensions` → toggle **Developer mode** ON → click **Load unpacked** → select `/usr/share/rdm/extensions/chrome`.
- **Chrome / Edge:** Open `chrome://extensions` or `edge://extensions` → toggle **Developer mode** ON → click **Load unpacked** → select `/usr/share/rdm/extensions/chrome` (or `edge`).
- **Firefox:** Pre-installed automatically, or install `/usr/share/rdm/extensions/rdm-firefox.xpi` via `about:addons`.

### Uninstall on Zorin OS
Remove **RDM — Rapid Download Manager** from Zorin **Software**, or run:
```bash
sudo apt remove rdm
```

---

## Linking Chromium Extension ID (One-Click Inside RDM)
Because unpacked Chrome/Brave/Edge extensions receive a unique Extension ID per browser profile, copy the Extension ID shown on `chrome://extensions` (or `brave://extensions` / `edge://extensions`), open **RDM → Tools → Browser Integration**, paste the ID, and click **Register All Browsers**.
