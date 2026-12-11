# IOViewPro architecture

This document is the authority on module boundaries. Keep it current when you
move code.

## Goals

- Never lose bytes: port threads never touch widgets directly; all UI updates
  are queued + coalesced.
- Backends are interchangeable behind one interface, so the session layer,
  logging and statistics do not know whether bytes came from COM, TCP or UDP.
- Builds with a stock Qt 6 install (Core/Widgets/Network/Svg/Test only).
  Serial is intentionally **native** (Win32 / termios) to expose DTR/RTS,
  BREAK and line states without the QtSerialPort module.

## Module map

```
                +------------------+
                |   MainWindow     |  menus, toolbar, docks, status bar
                +---+---+---+--+---+
                    |   |   |  |
   +----------------+ +-+ +-+ +-+------------------+
   | ConnectionPanel | |Monitor| |Send| |Stats/USB|
   +-----------------+ +-------+ +----+ +---------+
            |               ^      |
            v               |      v
      +-----------+   TrafficBuffer  (bounded ring, mutex-guarded)
      |  Session  |--- stats, auto-reconnect, FileLogger, batching timer
      +-----+-----+
            |  owns
      +-----+-----+
      |AbstractPort|  open/close/write + signals(bytesReceived/error)
      +-----+-----+
       +-----+------+------+------+
       |Serial|TCPcli|TCPserv| UDP |
       +------+------+------+------+
```

- `src/core/TrafficEntry.h` — plain value: timestamp, direction, payload, source.
- `src/core/TrafficBuffer.*` — bounded deque (20k entries / 8 MB default),
  `append()` from any thread, `snapshot()` (relative) and `snapshotFrom()`
  (absolute sequence numbers) for the UI thread. The absolute counters
  (`appendedCount` / `droppedCount`) let the consumer detect eviction instead
  of skipping the newest entries.
- `src/core/Session.*` — owns exactly one `AbstractPort`, coalesces traffic
  into `entriesReady` batches (50 ms), tracks RX/TX counters, reconnects with
  exponential back-off, writes the TSV log.
- `src/core/SettingsStore.*` — `QSettings` facade (profiles, macros, geometry).
- `src/core/FileLogger.*` — append-only TSV with size rotation.
- `src/io/AbstractPort.h` — the only contract panels may program against.
- `src/io/SerialPortBackend.*` — Win32 overlapped reader thread / POSIX
  termios thread; DCB/termios mapping lives here and nowhere else.
- `src/io/TcpClientBackend / TcpServerBackend / UdpBackend` — thin QtNetwork
  wrappers with identical signals.
- `src/io/SerialEnumerator / UsbInfoProvider` — OS inventory, no I/O.
- `src/utils/HexCodec / TextCodec / Crc` — pure functions, fully unit-tested.
- `src/ui/*` — Widgets only; no business logic beyond formatting. Built as the
  static `ioview_ui` library (the executable holds just `main` and platform
  integration) so `tst_ui` can drive the widgets offscreen.

## Threading contract

1. Port backends emit `bytesReceived(QByteArray)` from their worker thread.
2. `Session::onPortBytes` appends to `TrafficBuffer` under a mutex and bumps
   atomics — it never formats strings.
3. A 50 ms `QTimer` in the GUI thread drains new entries and emits one
   `entriesReady(QVector<TrafficEntry>)` batch per tick.
4. `MonitorView` renders at most one batch per tick and caps blocks at 5000,
   so a 3 Mbit/s flood cannot wedge the event loop.

Pause = stop rendering, keep buffering. Clear = drop the buffer (log file is
unaffected).

## Adding a backend

1. Subclass `AbstractPort`, implement `open/close/write/displayName/type`.
2. Register in `PortFactory::create(type, settings, parent)`.
3. Add a config page in `ConnectionPanel` and a stats line — nothing else changes.

Raw USB transfers follow this path too (`UsbRawBackend`, compiled only with
`-DIOVIEW_ENABLE_LIBUSB=ON`); the default build ships inspection-only so no
driver or Zadig step is required.

## Error handling

- Open failures and I/O errors surface as `AbstractPort::errorOccurred(QString)`
  → session status label + status bar, never a modal during streaming.
- Serial unplug on Windows arrives as `ERROR_DEVICE_NOT_CONNECTED` in the reader
  loop → port closes, auto-reconnect starts probing.
- Hex parse errors are reported inline in the send panel; nothing is transmitted.

## Persistence

`QSettings("IOViewPro", "IOViewPro")`: window geometry, last backend + settings,
monitor toggles, macro table. Profiles are versioned (`settingsVersion=1`) so
future migrations stay trivial.
