<p align="center"><img src="assets/app-icon.png" width="128" height="128" alt="IOViewPro logo"></p>

# IOViewPro

Professional low-level debugger for **serial/COM (USB-UART), USB device inspection,
TCP and UDP** — built for firmware and hardware engineers who live in terminals.

Persistent listener, hex dump, macros, auto-reconnect, logging, CRC tools.
Qt 6 + modern C++17. Native serial backend (Win32 / termios), zero exotic
Qt modules required.

![Qt](https://img.shields.io/badge/Qt-6.4%2B-41CD52) ![C++](https://img.shields.io/badge/C%2B%2B-17-blue) ![Windows](https://img.shields.io/badge/Windows-MSVC_2022-blue) ![Linux](https://img.shields.io/badge/Linux-GCC-orange) ![Version](https://img.shields.io/badge/version-1.2.1-blue)

<p align="center"><img src="assets/screenshots/main-window.png" width="900" alt="IOViewPro main window with live traffic"></p>

<p align="center"><img src="assets/screenshots/connection-panel.png" width="300" alt="Connection panel"></p>

## Features

- **Serial/COM**: native backend (overlapped reads on Windows, termios on POSIX),
  arbitrary baud rates, 5–8 data bits, parity, 1/1.5/2 stop bits, RTS/CTS–DTR/DSR–XON/XOFF,
  DTR/RTS toggles, BREAK, live CTS/DSR/DCD/RI LEDs, USB VID/PID in port list.
- **MCU presets + ESP32 tools**: one-click profiles (ESP32 UART/native-USB/921600,
  Arduino, STM32, nRF52); **ESP32 BOOT/RUN** buttons driving the DTR=GPIO0/RTS=EN
  reset sequences; known-bridge tagging (CH340/CP210x/FTDI/Espressif USB-JTAG).
- **Persistent listen**: background reader thread, coalesced UI batches, ring buffer
  (20k entries / 8 MB), pause without data loss, auto-reconnect with back-off.
- **Views**: Text / Hex dump / Mixed, per-line timestamps, RX/TX coloring,
  regex filter, find, throttled rendering (never blocks the port thread).
- **Transmit**: ASCII / HEX, CR/LF suffixes, history, loop-send with interval,
  8 macro slots, background file streaming with progress/cancel.
- **Custom controller**: build your own control surface in the Controller
  dock — buttons, toggles, sliders, spin boxes, checkboxes, text senders
  and RX-watch LEDs with editable command templates; layout persists.
- **TCP client / TCP server / UDP**: full duplex, server shows client list.
- **USB inspector**: VID/PID/serial/manufacturer tree (SetupAPI on Windows,
  sysfs on Linux). Raw bulk/interrupt transfers behind `IOVIEW_ENABLE_LIBUSB`.
- **Logging**: TSV session log with rotation, export TXT/CSV.
- **Tools**: CRC-8/16/32 + checksums, text⇄hex converter.
- **MCP server**: opt-in localhost (127.0.0.1) Model Context Protocol endpoint
  for LLM clients — status, port/USB enumeration, connect/disconnect,
  send text/hex, read recent capture, logging control. Also available as a
  headless stdio server (`IOViewPro --mcp-stdio`) for standard MCP clients.
- **Icons**: [qlementine-icons](https://github.com/oclero/qlementine-icons)
  (see `assets/icons/README.md` + `tools/fetch-icons.*`).

## Download / install

Every GitHub Release attaches installers for all platforms (see
[docs/PUBLISHING.md](docs/PUBLISHING.md) for how publishing is automated):

```powershell
winget install EgorKonstrukt.IOViewPro   # Windows 10+ (Inno Setup installer)
```

```bash
sudo apt install ./IOViewPro-<version>-linux-x64.deb   # Debian/Ubuntu
./IOViewPro-<version>-x86_64.AppImage                  # any distro, no install
flatpak install ./IOViewPro-v<version>-x86_64.flatpak  # sandbox bundle
sudo snap install ioviewpro_<version>_amd64.snap --dangerous
```

Portable archives (`.zip` / `.tar.gz`) for Windows 10+, Windows 7 (legacy
PCs) and Linux are in the same release — unpack anywhere and run.

## Quick start

### Windows (MSVC 2022 + Qt 6.8)

```powershell
# 1. Fetch the authoritative button icons (needs git + network)
powershell -ExecutionPolicy Bypass -File tools\fetch-icons.ps1

# 2. Configure + build (auto-detects Qt under C:\Qt)
powershell -ExecutionPolicy Bypass -File tools\build-windows.ps1 -Config Release

# 3. Run (IMPORTANT: use the deploy copy — it ships the Qt DLLs)
powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Config Release
# ...which starts build\windows-Release\deploy\IOViewPro.exe
# Do NOT run build\windows-release\IOViewPro.exe directly:
# it fails with "Qt6Network.dll was not found".

# 4. Installer (needs Inno Setup 7)
powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1 -Config Release
```

**Alternative:** `tools\build.bat` — a simple batch script for Windows (MSVC + Qt 6.8).
Adjust Qt/MSVC paths at the top if your installation differs. It mirrors the
PowerShell script's steps (configure → build → test → install → windeployqt)
with `%ERRORLEVEL%` checks instead of `$ErrorActionPreference`.

See `docs/USER_GUIDE.md` and `docs/ARCHITECTURE.md` for details.

**Windows 7 (legacy PCs):** the modern build requires Windows 10+. For
Windows 7 SP1 (x64) use the legacy Qt 5.15.2 build (`win64_mingw81`),
which is API-compatible with the same sources:

```powershell
cmake -S . -B build\windows7 -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release `
  -DIOVIEW_QT_VERSION=5 -DCMAKE_PREFIX_PATH=C:/Qt/5.15.2/mingw81_64
cmake --build build\windows7
# stage Qt/MinGW runtime next to the exe with Qt 5.15 windeployqt
C:\Qt\5.15.2\mingw81_64\bin\windeployqt.exe --release build\windows7\IOViewPro.exe
```

Release builds for Windows 10+, Windows 7 and Linux are produced by
`.github/workflows/release.yml` on `v*` tags.

### Linux

```bash
./tools/fetch-icons.sh
./tools/build-linux.sh --config Release
./build/linux-release/IOViewPro
```

Requirements: CMake ≥ 3.21, Qt 6.4+ (`base + widgets + network + svg + tools`),
a C++17 compiler. No `QtSerialPort` package needed — serial is native.

## Layout

```
CMakeLists.txt            top-level build (core lib + app + tests)
src/app/                  entry point, QApplication setup
src/core/                 sessions, ring buffer, settings, file logger
src/io/                   AbstractPort + Serial/TCP/UDP backends, enumerators
src/utils/                HexCodec, TextCodec, CRC
src/ui/                   MainWindow + panels (all Qt Widgets)
assets/                   icons.qrc, app icon, .rc version stamp
installer/IOViewPro.iss   Inno Setup 7 script (x64, per-user + per-machine)
tools/                    build-windows.ps1, build-linux.sh, fetch-icons.*, package-inno.ps1
tests/                    QtTest unit tests (HexCodec, CRC)
docs/                     ARCHITECTURE.md, USER_GUIDE.md
```

## MCU presets

Typical starting points (Connection panel → Serial):

| Board | Baud | Data | Parity | Stop | Flow |
|---|---|---|---|---|---|
| Arduino Uno/Nano | 115200 | 8 | None | 1 | None |
| ESP32 (ROM log) | 115200 | 8 | None | 1 | None |
| STM32 VCP | 115200–921600 | 8 | None | 1 | None |
| nRF52 | 115200 | 8 | None | 1 | RTS/CTS if HWFC wired |

Enable timestamps + HEX dump when framing binary protocols; use Mixed for AT-style logs.

## License

MPL-2.0 — see `LICENSE`. Button icons are
[qlementine-icons](https://github.com/oclero/qlementine-icons) by Olivier Cléro
(MIT); attribution in `assets/icons/README.md`.
