# Changelog

All notable changes to IOViewPro are documented here.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

### Added
- `PRIVACY.md` privacy policy, linked from the README and used as the WinGet
  `PrivacyUrl`.
- Project development command `/dev` in `opencode.json`.
- ESP8266 hardware test firmware and helpers in `tools/esp8266_test_firmware/`:
  Arduino sketch (heartbeat, ASCII command protocol, CRC-16/MODBUS binary
  frames), `flash.ps1` build/flash helper and `hw_check.lua` IOViewPro Lua
  verification script.

### Changed
- `tools/build.bat` is now a thin wrapper over `tools/build-windows.ps1`
  with no hardcoded MSVC/Qt paths of its own; `build-windows.ps1` clears
  a stale CMake cache whose cached compiler is missing or from another VS
  install.
- GitHub workflows hardened: explicit permissions, concurrency groups and
  timeouts, version-aware Qt path handling, snap credential check via step
  output, prerelease tags skip WinGet, deslop gate in Windows CI.
- Build/run scripts fixed: Qt version sort, config-aware windeployqt, stale
  rebuild and `BuildDir` forwarding in `run.ps1`, validated `build-linux.sh`
  arguments, no stale 1.0.0 fallback in `package-inno.ps1`.
- Snap publishing skips prerelease tags; prerelease installer builds pass a
  numeric `VersionInfoVersion`; CI syntax-checks every shell script and checks
  `QT_ROOT_DIR` explicitly.

### Fixed
- Statistics panel no longer shows a rate spike on first display for traffic
  already in the buffer before the panel was created.
- TCP server sends with no connected clients now report `No clients connected.`
  instead of failing silently.
- A failed write that the backend reports synchronously via `errorOccurred()`
  is counted once, not twice (`Session::send`).
- UDP now emits `opened()` only after the remote host name resolves and fails
  the open explicitly for an empty remote host.
- Connect no longer proceeds with a stale previous transport when the
  selected transport fails to build.
- USB hardware ID now stores the first hardware-ID segment instead of the
  concatenated multi-string.
- POSIX serial now honours the requested `sendBreak(ms)` duration (BREAK is
  asserted/cleared around the delay) and reports a write error after a
  partial write instead of silently dropping the remaining bytes.
- Serial writes on Windows and raw USB writes now report an error after a
  partial write instead of silently dropping the remaining bytes (matching
  POSIX); POSIX `sendBreak` asserts BREAK under the backend mutex and reports
  a failed BREAK clear.

### Removed
- Pre-2.0 settings clean-slate prompt and its legacy `v1/` helpers
  (`hasLegacyData`, `clearLegacyData`, `checkLegacySettings`); 1.x `v1/` keys
  are simply ignored.

## [2.0.0] - 2026-12-15

Major release: a full cleanup pass over the 1.x tree (now on current
`origin/master` with its MCP/controller features integrated), a RealTerm-style
layout, and the hardware/analysis/automation feature passes. **Settings are
not migrated**: 2.x uses a new `v2/` key layout; on first launch the app
offers a clean-slate dialog and deletes the old `v1/` keys on confirmation.

### Added
- **ESP tools dock**: bootloader sync (DTR/RTS auto-reset), chip-ID readout,
  firmware flashing with baud switching (ESP8266/ESP32 ROM loader client).
- **Raw USB transport** in libusb builds (`-DIOVIEW_ENABLE_LIBUSB=ON`):
  bulk/interrupt byte stream by VID/PID behind the same `AbstractPort`
  contract, Connection panel USB page, `connect_usb` MCP tool.
- **SPI programmer dock**: FTDI MPSSE + SPI NOR flash (JEDEC ID, read,
  sector erase, page program) in libusb builds.
- **Capture analysis**: lossless binary captures (`.iovcap`) with save/load,
  entry diff (`diff_captures`), traffic-rate chart, paced replay to the
  device, and capture triggers (pattern match → window saved to file) via
  GUI dialog or MCP.
- **Lua automation**: embedded Lua 5.5 (`ioview.send/sendText/sendHex`,
  `ioview.onRx`, `ioview.after`) in sandboxed mode by default, explicit
  full-access opt-in; exposed via MCP (`run_lua`/`stop_lua`), the GUI
  (Run Lua script…, Export sends as Lua script…) and headless CLI
  (`--lua`, `--lua-inline`, `--lua-full`).
- **Headless CLI**: `--capture-out` (timed binary capture), `--send-hex` /
  `--send-text` (single shot), on top of the existing `--port/--baud/--log`.
- The app now follows the **OS light/dark theme** (Qt 6.5+ live switching);
  screenshots in README/stores refreshed.

### Changed
- Layout: monitor stays central/dominant, Transmit pinned at the bottom,
  secondary panels (Statistics/USB/Controller/ESP tools/SPI programmer)
  tabbed into one right dock.
- Serial line control (DTR/RTS/BREAK/modem inputs, ESP reset sequences)
  moved out of the main window; available via MCP tools. Open-time DTR/RTS
  checkboxes remain in the serial form.
- Removed the phantom 1.5-stop-bit option (both backends silently ran
  1 stop bit) and unified network defaults, hex scanning, sysfs reading
  and UI colors/palette behind single sources.
- **Windows 7 / Qt 5 legacy build dropped.** Supported platforms are now
  Windows 10+ and Linux (x64; ARM64 Linux portable is experimental).

### Fixed
- Numerous docs-vs-code mismatches (overlapped reads, libusb claims,
  factory recipe, persistence layout, preset table) reconciled;
  `deslop-check` passes cleanly (no oversized files, no dead API, no TODOs).
- Settings port values clamp without wrapping (70000 no longer becomes a
  wrong port on load).

## [1.2.1] - 2026-12-12

### Added
- Automated multi-channel publishing from a `v*` tag (see `docs/PUBLISHING.md`):
  Linux **.deb**, **AppImage**, **Flatpak** bundle and **Snap** are built by
  `tools/package-linux.sh` / dedicated CI jobs and attached to every GitHub
  Release; the Snap Store and **WinGet** (`microsoft/winget-pkgs` PR) update
  automatically once their one-time secrets are configured.
- AppStream metainfo (`io.github.EgorKonstrukt.IOViewPro.metainfo.xml`) and
  app-id-named desktop entry/icon, so Linux stores can list the app.
- Linux packaging verified end-to-end under WSL2 (Ubuntu 24.04): tarball,
  .deb install/run, AppImage and Flatpak sandbox run all pass.

### Fixed
- The Inno Setup installer never reached GitHub Releases: `package-inno.ps1`
  passed a relative source dir and ISCC resolved it against `installer/`.
  Absolute paths are now passed and the release workflow fails loudly if the
  Setup.exe is missing.
- Portable Linux bundle silently lacked xcb runtime libraries
  (`libxcb-icccm4`, `libxcb-keysyms1`, `libxcb-xkb1`, `libxkbcommon-x11-0`)
  when the build environment didn't have them; packaging now bundles them
  and refuses to build when a runtime library is missing.
- Minimum Qt version lowered 6.5 → 6.4 (verified: full build + 11/11 tests
  on Ubuntu 24.04's Qt 6.4.2), matching distro packages.

## [1.2.0] - 2026-12-11

### Fixed
- Build: missing brace in the SetupAPI enumeration loop broke compilation of
  `SerialEnumerator.cpp` on Windows.
- Icons never resolved: `icons.qrc` used prefix `/icons` while its files were
  already under `icons/`, so the real paths were `:/icons/icons/*.svg` and every
  button silently fell back to stock style icons. The prefix is now `/`.
- Live DTR/RTS/BREAK/ESP32 BOOT/RUN buttons could never be enabled while
  connected: they live inside the settings stack, and a child of a disabled
  container cannot be enabled. The stack now stays enabled for a live serial
  port while the configuration widgets are frozen individually.
- Serial reconnect after a device removal could crash (`std::terminate` from
  assigning over the still-joinable reader thread) and leak the old handle/fd;
  `open()` now reaps the reader and closes stale handles before reconnecting.
- BREAK could touch a handle closed concurrently; `ClearCommBreak` is now
  re-checked under the handle mutex.
- SerialPortBackend no longer signals while holding its mutex: `open()` emitted
  `opened()` under the lock (direct slots call `modemLines()`/`close()`, which
  re-lock it) and called `fail()` under the lock on every error path (a busy or
  invalid port deadlocked the GUI); `write()` emitted `bytesWritten()` under it
  too. All three now release the lock first.
- MonitorView hex dumps ignored the stream offset (it was passed as
  bytes-per-row) and used one batch-wide offset for every entry; each entry now
  dumps at its own offset with a fixed 16-byte row.
- MonitorView's pending queue is bounded while paused (a flood could exhaust
  RAM even though the ring buffer is bounded).
- FileLogger rotation failed permanently on Windows after the first rotation
  (`QFile::rename` cannot overwrite the existing `.1` backup); the log could
  grow without bound. Rows are now written in one call and rolled back on a
  short write so the TSV never ends with a torn line.
- TrafficBuffer/Session: when the ring dropped entries between two 50 ms
  snapshots, the newest entries could be skipped forever. Entries now carry
  absolute sequence numbers and the consumer advances by `firstIndex + size`.
- SerialEnumerator: `ERROR_MORE_DATA` from `RegEnumValueW` no longer aborts the
  COM-port scan.
- POSIX serial reader now reports device removal (EIO/ENXIO) and emits
  `closed()` like the Windows path, so auto-reconnect works on Linux instead
  of spinning silently on a dead descriptor.
- TCP server broadcast prunes already-disconnected peers first.
- HexCodec: `validateHex()` and `hexDigitCount()` skipped one hex digit after
  every `0x` prefix, so `validateHex("0x48")` disagreed with `parse("0x48")`.
- Linux link failure: `SerialEnumerator::chipLabelFor()` was defined only
  inside the Windows branch while the POSIX enumerator calls it; it is now
  defined for every OS (found by the first Linux CI build).
- SendPanel: macro double-click handler was re-connected on every macro reload
  (duplicate sends); an empty macro now reports "Macro N is empty" instead of
  "Not connected".
- StatsPanel: a counter reset no longer renders as a negative transfer rate.
- Session::setPort() no longer arms auto-reconnect when it closes the old
  transport (the timer could open the newly selected port unexpectedly).
- The serial picker no longer repeats the port name in the description
  ("COM5 — USB-SERIAL CH340" instead of "COM5 — USB-SERIAL CH340 (COM5)").
- `TcpClientBackend` emitted `closed()` twice on a normal close (once from the
  `disconnected` signal, once from `close()`).
- Disconnect/setPort now always closes the port, which also cancels an
  in-flight asynchronous connect instead of letting it complete later.

### Added
- Relative timestamps in the monitor (elapsed since the first displayed
  entry, persisted) and shell-style send-history navigation that restores
  the in-progress draft.
- Controller knob (QDial) widget type.
- Serial writes now loop until every byte is accepted (partial writes at low
  baud no longer silently drop the tail).
- Controller spin boxes coalesce rapid steps (120 ms) into a single settled
  command instead of flooding the device; MCP `get_status` now reports the
  app version.
- MCP `serial_esp32_boot` / `serial_esp32_run` tools: one-call ESP32/ESP8266
  auto-reset sequences (verified against a real ESP8266 on COM26).
- MCP controller tools: `list_controller_widgets` and `controller_invoke`
  drive the user's custom Controller widgets by id or name from an LLM client.
- Custom controller builder (**Controller** dock): compose your own control
  surface from buttons, toggles, sliders, spin boxes, checkboxes, text
  senders and RX-watch LEDs. Each widget has an editable command template
  (`%v` = value, ASCII escapes or HEX, line ending), and the whole layout
  persists across restarts.
- Line-wrap toggle in the monitor (persisted), Reset counters button in
  Statistics plus an MCP `reset_stats` tool; MCP serial-open failures now
  include the backend error detail.
- MCP `save_capture` tool (CSV/TSV from the ring buffer), regex find in the
  monitor (`/pattern/` syntax with a live match count and invalid-regex
  feedback), and Modbus RTU + GPS/NMEA serial presets.
- MCP `wait_for_pattern`: deferred tool that answers when a matching entry
  arrives (or at timeout), over both HTTP and stdio — no polling needed to
  wait for a boot banner or a sensor line.
- MCP serial line tools: `serial_set_dtr`, `serial_set_rts`,
  `serial_send_break` and `serial_modem_lines` for acting on a connected
  serial port (reset circuits, BREAK entry) from an LLM client. The find box
  shows a live match count.
- File sending is now asynchronous: time-sliced background streaming with
  progress in the status bar and cancel (click "Cancel send", or on
  disconnect) — the UI no longer freezes on large files at low baud rates.
- MCP `search_capture` tool: find retained entries by text/hex pattern or
  regular expression.
- The serial port picker is editable, so a port that is not enumerated yet
  can be typed in (e.g. Bluetooth SPP or a just-plugged bridge).
- MCP stdio transport: `IOViewPro --mcp-stdio` runs headless (no window) and
  serves JSON-RPC lines on stdin/stdout for standard MCP clients, exiting on
  stdin EOF. MonitorView gained RX/TX coloring and a persisted hex
  bytes-per-row selector (8/16/32/64).
- Save capture as CSV/TSV from the ring buffer (File menu), independent of the
  filtered view; serial port entries carry full tooltips (description,
  hardware ID, chip label, VID:PID).
- Dark/light theme toggle (Tools menu, persisted; dark remains the default),
  application icon in the About dialog and HiDPI scaling for the Qt 5 build.
- MCP server for LLM clients: opt-in localhost server (`--mcp`, `--mcp-port`,
  Tools menu, persisted in settings) speaking JSON-RPC over HTTP at
  `http://127.0.0.1:4721/mcp` with `get_status`, port/USB enumeration,
  transport connect/disconnect, `send_text`, `send_hex`, `read_recent`,
  capture clear, auto-reconnect toggle and TSV logging control. It is bound
  to 127.0.0.1 only and disabled by default.
- Command-line startup options: `--port <name>`, `--baud <rate>`, `--connect`
  and `--log <file>` (plus `--help`/`--version`), so a session can be scripted:
  `IOViewPro --port COM26 --baud 115200 --connect --log capture.tsv`.
- Hardware-in-the-loop serial test (`tst_serial_hw`): runs only when
  `IOVIEW_TEST_PORT` is set (optional `IOVIEW_TEST_BAUD`), and checks a real
  device end to end — reader thread, line control, modem lines, BREAK,
  auto-reconnect after an unexpected close, Session batching, TX capture and
  TSV logging.
- UDP remote host may now be a host name (e.g. `localhost`, `esp32.local`);
  it is resolved asynchronously so the GUI thread never blocks on DNS.
- Documented UI promises are now implemented: `Ctrl+F` focuses Find (with
  wrap-around and `Shift+Enter` backwards search), `Ctrl+1…8` fire macro slots,
  the Connection dock shows the live backend `extraStatus()` (line format,
  TCP client count) and the status bar keeps a `● REC <file>` indicator
  (full path in the tooltip) while logging.
- The widgets layer is now a static `ioview_ui` library (the executable only
  holds `main` + platform integration), covered by `tst_ui`: offscreen widget
  tests for MonitorView rendering/filtering/hex offsets/RX-TX toggles,
  SendPanel hex+ASCII encoding through a fake transport, and ConnectionPanel
  settings round-trip plus connected-state enabling.
- Tests: `tst_logger` (TSV rows, source sanitisation, repeated rotation),
  `tst_session` (batching, TX capture, close flush, clear-then-new-traffic),
  `tst_settings` (defaults, round-trip, corrupt-value clamping, macro slots),
  `tst_network` (UDP round trip via IP literal and host name, TCP
  client/server round trip, connect failure, max-clients rejection), extended
  `tst_buffer` (byte bound, absolute
  sequences, concurrent append+snapshot anti-loss check) and extended
  `tst_hexcodec` (dump rows/offsets/width guard, mixed view, all escapes, and a
  parse-vs-validate consistency property that caught the `0x` bug above).

### Changed
- The window title shows the live port ("IOViewPro — COM26 @ 115200") while
  connected, and returns to "IOViewPro" when disconnected.
- Windows 7 legacy build: `IOVIEW_QT_VERSION=5` builds the same sources
  against Qt 5.15.2 (MinGW 8.1) for Windows 7 SP1 on old PCs; the modern
  build remains Qt 6 / Windows 10+. `tools/build-windows.ps1` is fixed
  (unclosed quotes in the CMake/VsDevCmd command lines and a single-result
  array bug in Qt auto-detection made it fail before configuring).
- `--help`, `--version` and option errors are written as text with exit codes
  0/0/2 instead of going through `QCommandLineParser::process()`, whose modal
  message box could block scripted launches forever. On Windows the app
  attaches to the launching console so the text is visible from cmd/PowerShell.
- TCP client connects asynchronously: `open()` no longer blocks the GUI thread
  for up to `timeoutMs` (`waitForConnected`). The attempt is bounded by a timer
  and reports via `opened()` / `errorOccurred()`.
- ESP32 BOOT/RUN reset sequences are driven by a `QTimer` state machine
  instead of blocking the GUI thread with `QThread::msleep`.
- MCU presets apply RTS as well as DTR (`SerialPreset` gained an `rts` field).
- USB inspector takes the serial number from the device instance ID (the old
  code looked for it in `SPDRP_HARDWAREID`, where it never appears).
- TCP server closes client sockets with `deleteLater()` so a socket cannot be
  deleted from inside its own signal emission.
- Export view reports the actual file error string instead of a misleading
  "partial write" for a failed write.
- Dark theme now defines the full palette (tooltip, placeholder, 3D frame and
  disabled roles) instead of a handful of colors.
- `HexCodec::toHexDump` guards against a zero/negative row width.
- MonitorView keeps the hex stream offset across view-mode switches (old text
  stays visible, so restarting at 0 mislabeled new dumps), `setPaused()` syncs
  the pause button, and the dead `appendHtmlChunk`/`m_autoScroll` hooks are gone.
- Hex view renders one continuous dump across captured chunks instead of
  restarting at every entry: same-direction chunks share rows, and a direction
  change or hidden/filtered entry flushes the partial row so offsets never lie.
- The Statistics dock now shows ring-buffer occupancy (entries / bytes) and the
  dropped-entry count, so a lossy capture is visible instead of silent.

## [1.1.0] — 2026-11-04

### Added
- MCU presets: ESP32 UART / ESP32 native USB / ESP32 921600 / Arduino /
  STM32 VCP / nRF52-HWFC one-click line profiles in the Connection dock.
- ESP32 ROM helpers: **ESP32 BOOT** (GPIO0+EN download-entry sequence) and
  **ESP32 RUN** buttons for classic DTR/RTS auto-reset devkits.
- Live line control: DTR/RTS toggle buttons (connected only), 250 ms BREAK,
  CTS/DSR/DCD/RI LEDs polled at 4 Hz via new `modemLines()` backend API.
- Known USB-UART chip database (Espressif 303A:1001, CP210x, CH340, FTDI,
  PL2303, STM32/RP2040/nRF52 CDC) — ports are tagged in the picker.
- `tools\run.ps1` launcher: starts the windeployqt-staged copy so the
  "Qt6Network.dll was not found" trap (running raw build output) is gone.
- Unit tests: chip DB + preset sanity (`tst_chips`); USER_GUIDE ESP32 section.

## [1.0.0] — 2026-11-04

### Added
- Native serial backend (Win32 + termios): arbitrary bauds, 5–8 data bits,
  parity, 1/1.5/2 stop bits, RTS/CTS + XON/XOFF, DTR/RTS toggles, BREAK.
- Persistent listener: background reader thread, 20k-entry / 8 MB ring,
  pause-without-loss, auto-reconnect with back-off, per-line timestamps.
- Views: Text / Hex dump / Mixed, RX/TX filters, plain-text + regex filter,
  find, throttled 80 ms rendering.
- Transmit: ASCII/HEX, CR/LF suffixes, history, loop-send, 8 macros, file send.
- TCP client / TCP server (multi-client) / UDP transports.
- USB device inspector (SetupAPI on Windows, sysfs on Linux).
- TSV session logging with rotation; TXT/CSV view export.
- CRC-8 / CRC-16-Modbus / CRC-16-CCITT / CRC-32 + checksum toolbox.
- qlementine-icons button set with offline fallbacks + fetch scripts.
- Windows build/package pipeline: `tools/build-windows.ps1`,
  `tools/package-inno.ps1`, Inno Setup 7 script; Linux `build-linux.sh`.
- QtTest suites: HexCodec, CRC vectors, TrafficBuffer bounds.
