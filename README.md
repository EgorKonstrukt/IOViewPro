<p align="center"><img src="assets/app-icon.png" width="128" height="128" alt="IOViewPro logo"></p>

# IOViewPro

Multi-transport terminal and device-control platform for **serial/COM (USB-UART),
USB devices, TCP and UDP** — built for firmware and hardware engineers.

A low-level traffic core (hex dump, macros, auto-reconnect, logging, CRC tools)
plus a custom controller surface and an opt-in MCP server for LLM-driven
test rigs. Qt 6 + modern C++17. Native serial backend (Win32 / termios),
zero exotic Qt modules required.

![Qt](https://img.shields.io/badge/Qt-6.4%2B-41CD52) ![C++](https://img.shields.io/badge/C%2B%2B-17-blue) ![Windows](https://img.shields.io/badge/Windows-MSVC_2022-blue) ![Linux](https://img.shields.io/badge/Linux-GCC-orange) ![Version](https://img.shields.io/badge/version-2.0.0-blue)

<p align="center"><img src="assets/screenshots/main-window.png" width="900" alt="IOViewPro main window with live traffic"></p>

<p align="center"><img src="assets/screenshots/connection-panel.png" width="300" alt="Connection panel"></p>

## Features

- **Serial/COM**: native backend (blocking timeout reads on Windows, termios on
  POSIX), arbitrary baud rates, 5–8 data bits, parity (Mark/Space on Windows),
  1/2 stop bits (2 needs 5 data bits on Windows), RTS/CTS and XON/XOFF flow
  control, DTR/RTS asserted at open, USB VID/PID in the port list. Live line
  control (DTR/RTS, BREAK, modem inputs, ESP32 reset sequences) is available
  through the MCP tools below.
- **MCU presets**: one-click profiles (ESP32 UART/native-USB/921600, Arduino,
  STM32, nRF52, Modbus RTU, GPS/NMEA); known-bridge tagging
  (CH340/CP210x/FTDI/Espressif USB-JTAG).
- **Persistent listen**: background reader thread, coalesced UI batches, ring buffer
  (20k entries / 8 MB), pause without data loss, auto-reconnect with back-off.
- **Views**: Text / Hex dump / Mixed, per-line timestamps, RX/TX coloring,
  regex filter, find, throttled rendering (never blocks the port thread).
- **Transmit**: ASCII / HEX, CR/LF suffixes, history, loop-send with interval,
  8 macro slots, background file streaming with progress/cancel.
- **Custom controller**: build your own control surface in the Controller
  dock — buttons, toggles, sliders, spin boxes, checkboxes, text senders
  and RX-watch LEDs with editable command templates; layout persists.
- **TCP client / TCP server / UDP**: full duplex; the server page reports the
  connected-client count.
- **USB inspector**: VID/PID/serial/manufacturer tree (SetupAPI on Windows,
  sysfs on Linux). Builds with `-DIOVIEW_ENABLE_LIBUSB=ON` also ship a raw
  USB transport (bulk/interrupt byte stream by VID/PID, USB page in the
  Connection panel, `connect_usb` MCP tool).
- **Logging & capture analysis**: TSV session log with rotation, TXT/CSV
  export, lossless binary captures (`.iovcap`) with load-back, entry diff,
  capture triggers (pattern → window saved to file) and paced replay.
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

Portable archives (`.zip` / `.tar.gz`) for Windows 10+ and Linux are in the
same release — unpack anywhere and run.

## Quick start

### Windows (MSVC 2022 + Qt 6.8)

```powershell
# 1. Fetch the authoritative button icons (needs git + network)
powershell -ExecutionPolicy Bypass -File tools\fetch-icons.ps1

# 2. Configure + build (auto-detects Qt under C:\Qt)
powershell -ExecutionPolicy Bypass -File tools\build-windows.ps1 -Config Release

# 3. Run (IMPORTANT: use the deploy copy — it ships the Qt DLLs)
powershell -ExecutionPolicy Bypass -File tools\run.ps1 -Config Release
# ...which starts build\windows-release\deploy\IOViewPro.exe
# Do NOT run build\windows-release\IOViewPro.exe directly:
# it fails with "Qt6Network.dll was not found".

# 4. Installer (needs Inno Setup 6.3+)
powershell -ExecutionPolicy Bypass -File tools\package-inno.ps1 -Config Release
```

**Alternative:** `tools\build.bat` — a simple batch script for Windows (MSVC + Qt 6.8).
Adjust Qt/MSVC paths at the top if your installation differs. It mirrors the
PowerShell script's steps (configure → build → test → install → windeployqt)
with `%ERRORLEVEL%` checks instead of `$ErrorActionPreference`.

See `docs/USER_GUIDE.md` and `docs/ARCHITECTURE.md` for details.

Supported platforms are **Windows 10+ (x64)** and **Linux (x64)** (Linux ARM64
portable is experimental); releases
are produced by `.github/workflows/release.yml` on `v*` tags.

### Linux

```bash
./tools/fetch-icons.sh
./tools/build-linux.sh --config Release
./build/linux-release/deploy/bin/IOViewPro
```

Requirements: CMake ≥ 3.21, Qt 6.4+ (`base + widgets + network + svg + test`),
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
installer/IOViewPro.iss   Inno Setup 6.3+ script (x64, per-user + per-machine)
tools/                    build-windows.ps1, build-linux.sh, build.bat, run.ps1, fetch-icons.*, package-inno.ps1, package-linux.sh, deslop-check.ps1
tests/                    QtTest suites (14 base + opt-in hardware; tst_UsbRaw with libusb): codecs, CRC, buffer, session, settings, network, MCP, UI, chips
docs/                     ARCHITECTURE.md, USER_GUIDE.md, PUBLISHING.md, DESLOP.md
```

## MCU presets

Typical starting points (Connection panel → Serial):

| Board | Baud | Data | Parity | Stop | Flow |
|---|---|---|---|---|---|
| Arduino Uno/Nano | 9600 | 8 | None | 1 | None |
| ESP32 (ROM log) | 115200 | 8 | None | 1 | None |
| STM32 VCP | 115200–921600 | 8 | None | 1 | None |
| nRF52 | 115200 | 8 | None | 1 | RTS/CTS if HWFC wired |

Enable timestamps + HEX dump when framing binary protocols; use Mixed for AT-style logs.

## License

MPL-2.0 — see `LICENSE`. Button icons are
[qlementine-icons](https://github.com/oclero/qlementine-icons) by Olivier Cléro
(MIT); attribution in `assets/icons/README.md`.

Privacy: [PRIVACY.md](PRIVACY.md) — no telemetry, no accounts, nothing sent to
the developer or third parties.
