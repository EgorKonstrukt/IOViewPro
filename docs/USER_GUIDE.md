# IOViewPro user guide

## 1. Connect to a microcontroller

1. Open the **Connection** dock → type **Serial**.
2. Pick the COM port (descriptions show USB VID/PID when available).
3. Set baud/parity/flow to match firmware. When in doubt: 115200 8-N-1, no flow.
4. Toggle **DTR/RTS** if the board needs it for auto-reset (ESP32/Arduino).
5. Press **Connect**. The status bar dot turns green; bytes start flowing.

Tip: enable **Auto-reconnect** before flashing — the port vanishes during reset
and IOViewPro re-attaches automatically.

## 2. Watch traffic

- **Text** mode for line protocols (AT, NMEA, logs). **Hex dump** for binary
  framing, **Mixed** for both.
- **Timestamp** prefixes each rendered block with `HH:mm:ss.zzz`.
- **Filter** accepts plain text or `/regex/` (wrap in slashes). Filtering hides
  rendering only — capture and logging continue.
- **Pause** freezes the view; **Clear** drops the ring buffer (log file keeps everything).
- **Find** (`Ctrl+F`) searches the visible buffer.

## 3. Transmit

- Choose **ASCII** (supports `\r \n \t \\ \xNN`) or **HEX**
  (`48 65 6C 6C 6F`, `0x48…`, commas and newlines are ignored).
- Pick the line ending (None/LF/CR/CRLF) — appended after encoding.
- **Loop** re-sends every N ms (useful for polling a sensor).
- **Macros**: 8 slots with names; double-click Send or use `Ctrl+1…8`.
- **Send file** streams any file verbatim (firmware blobs, test vectors).

## 4. TCP / UDP

- **TCP client**: host + port, e.g. an ESP32 running a socket server.
- **TCP server**: listen port; every accepted client appears in the list and all
  traffic is multiplexed into one view (source column shows the peer).
- **UDP**: local bind port + default remote; each datagram is one traffic entry.

## 5. USB inspector

The **USB** dock lists VID/PID, serial, manufacturer and product without drivers.
Use it to confirm the board enumerates before chasing firmware bugs. Raw
endpoint I/O requires a libusb build (`-DIOVIEW_ENABLE_LIBUSB=ON`, WinUSB/Zadig
driver) and is intentionally out of the default installer.

## 6. Logging and export

- **File → Start logging** writes `timestamp<TAB>dir<TAB>hex` TSV with rotation
  (10 MB default). The status bar shows the log path.
- **File → Export view** dumps the current (filtered) buffer to TXT or CSV.

## 7. CRC tools

**Tools → CRC calculator**: paste hex or ASCII, pick CRC-8 / CRC-16-Modbus /
CRC-16-CCITT / CRC-32, copy the result. The text⇄hex converter lives there too.

## 8. Keyboard shortcuts

| Action | Shortcut |
|---|---|
| Connect / Disconnect | `Ctrl+O` / `Ctrl+D` |
| Send | `Ctrl+Enter` (from send box) |
| Clear view | `Ctrl+L` |
| Find | `Ctrl+F` |
| Start/stop logging | `Ctrl+G` |
| Macros 1–8 | `Ctrl+1…8` |

## 9. Troubleshooting

- **Access denied on COM**: close Arduino Serial Monitor / PuTTY; only one handle
  owns a COM port on Windows.
- **Garbled text**: baud mismatch is the cause 95% of the time — try 9600,
  115200, 921600 in that order.
- **No ports listed**: press **Refresh**; on Windows check Device Manager for a
  yellow-bang driver (install the USB-UART vendor driver first).
- **High CPU at 3 Mbit/s**: switch to Hex mode off / filter on, increase batch
  interval in Settings — the ring buffer still captures everything.
