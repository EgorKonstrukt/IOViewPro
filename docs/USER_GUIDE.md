# IOViewPro user guide

## 0. Launching from the command line

```
IOViewPro [--port <name>] [--baud <rate>] [--connect] [--log <file>] [--mcp] [--mcp-port <port>]
```

Preselects the serial port (switching the Connection dock to Serial),
optionally connects immediately and starts TSV logging. Handy for scripts,
shortcuts and bug reports:

```
IOViewPro --port COM26 --baud 115200 --connect --log capture.tsv
```

`--help` and `--version` are also available. `--mcp` starts the localhost
MCP server described in section 6b (default `127.0.0.1:4721`).

Headless modes (no window; exit code 0 = ok, 1 = runtime failure, 2 = usage):

```
IOViewPro --port COM26 --capture-out cap.iovcap --seconds 30   # timed binary capture
IOViewPro --port COM26 --send-hex "01 02 FF" --wait-ms 2000    # send once, settle, exit
IOViewPro --port COM26 --send-text "AT+GMR"                    # LF appended automatically
IOViewPro --port COM26 --lua script.lua                        # sandboxed Lua automation
IOViewPro --lua-inline "print(ioview.isOpen())"                # no port needed
IOViewPro --lua script.lua --lua-full                         # trusted scripts: io/os/package
```

Lua scripts drive the session through the `ioview` table: `ioview.send(data)`,
`ioview.sendText(s)`, `ioview.sendHex(s)`, `ioview.isOpen()`,
`ioview.onRx = function(data, dir) ... end`, `ioview.after(ms, fn)` timers,
and `ioview.stop()`. The same engine is exposed over MCP as `run_lua` /
`stop_lua`. Sandboxed mode (default) loads only base/string/math/table/utf8
and disables `dofile`/`loadfile`; `--lua-full` is an explicit opt-in for
scripts you trust.

## 1. Connect to a microcontroller

1. Open the **Connection** dock → type **Serial**.
2. Pick the preset matching your board (e.g. **ESP32 (UART bridge)**) — baud,
   framing and flow fill in automatically.
3. Pick the COM port. Known USB-UART bridges are tagged in the list, e.g.
   `COM4 — USB-SERIAL CH340 [CH340]` or `[Espressif USB-JTAG/Serial]`
   for ESP32-S2/S3 native USB ("USB JTAG/serial debug unit" in Device Manager).
4. Set baud/parity/flow to match firmware. When in doubt: 115200 8-N-1, no flow.
5. Toggle **DTR/RTS** if the board needs it for auto-reset (ESP32/Arduino).
6. Press **Connect**. The status bar dot turns green; bytes start flowing.

Tip: enable **Auto-reconnect** before flashing — the port vanishes during reset
and IOViewPro re-attaches automatically.

## 1b. ESP32 specifics

- **Classic devkit** (CP2102/CH340 + auto-reset circuit): preset
  *ESP32 / ESP8266 (UART bridge)*. The esptool-style DTR=GPIO0 / RTS=EN reset
  sequences are available as MCP tools (`serial_esp32_boot` drops into ROM
  download mode for `esptool.py`, `serial_esp32_run` reboots into firmware) —
  see section 6b — or drive DTR/RTS from a Controller widget (section 3b).
- **Native USB** (ESP32-S2/S3/C3 showing as *USB JTAG/serial debug unit*):
  preset *ESP32 native USB (S2/S3/C3)*. There is no auto-reset circuit here —
  use the board's BOOT + RESET buttons instead, holding BOOT while tapping RESET.
- **ROM log at 115200**: a clean boot prints `ESP-ROM:esp32s3-...` lines; if
  you see garbage, the crystal/flash-voltage strappings are the next suspects,
  not the baud rate.

## 2. Watch traffic

- **Text** mode for line protocols (AT, NMEA, logs). **Hex dump** for binary
  framing, **Mixed** for both. The row-width selector picks 8/16/32/64 bytes
  per hex row (persisted).
- RX traffic renders green, TX blue. The **Wrap** toggle switches between
  wrapped lines and horizontal scrolling (persisted).
- **Timestamp** prefixes each rendered block with `HH:mm:ss.zzz`; tick
  **Relative** to show elapsed time since the first displayed entry instead.
- **Filter** accepts plain text or `/regex/` (wrap in slashes). Filtering hides
  rendering only — capture and logging continue.
- **Pause** freezes the view; **Clear** drops the ring buffer (log file keeps everything).
- **Find** (`Ctrl+F`) searches the visible buffer with a live match count;
  `Shift+Enter` in the find box searches backwards. Wrap the needle in
  slashes (`/regex/`) for a regular-expression search.

## 3. Transmit

- Choose **ASCII** (supports `\r \n \t \\ \xNN`) or **HEX**
  (`48 65 6C 6C 6F`, `0x48…`, commas and newlines are ignored).
- Pick the line ending (None/LF/CR/CRLF) — appended after encoding.
- **Loop** re-sends every N ms (useful for polling a sensor).
- **Macros**: 8 slots with names; double-click Send or use `Ctrl+1…8`.
- **Send file** streams any file verbatim (firmware blobs, test vectors) in
  the background with progress in the status bar; click **Cancel send** (or
  disconnect) to abort. The port list is editable — type a name such as
  `COM99` when the adapter is not enumerated yet.

## 3b. Build your own controller

The **Controller** dock lets you assemble a small custom control surface
from Qt widgets: push buttons, toggle buttons, sliders, knobs (dials),
spin boxes, check boxes, text senders and LED indicators that light up when a chosen
RX pattern arrives. Pick a type, press **Add**, then set its name and
command template in the editor — `%v` is replaced by the widget value
(`1`/`0` for toggles, the number for sliders/spins, the typed text for
text senders), ASCII templates understand `\\r \\n \\t \\\\ \\xNN`, HEX
templates accept `48 65…`. Each widget can be edited or deleted from its
header, and the whole layout (including values) is saved automatically.
LLM clients can operate the same widgets via MCP `list_controller_widgets`
and `controller_invoke` (by id or case-insensitive name).

## 4. TCP / UDP

- **TCP client**: host + port, e.g. an ESP32 running a socket server.
- **TCP server**: listen port; the client count is shown under the Connect
  button and all traffic is multiplexed into one view (source shows the peer).
- **UDP**: local bind port + default remote; each datagram is one traffic entry.

## 5. USB inspector

The **USB** dock lists VID/PID, serial, manufacturer and product without drivers.
Use it to confirm the board enumerates before chasing firmware bugs. The
inspector is read-only in the default build; raw endpoint transfers require a
`-DIOVIEW_ENABLE_LIBUSB=ON` build (see README), so no WinUSB/Zadig driver step
is needed otherwise.

## 6. Logging and export

- **File → Start logging** writes TSV rows `timestamp<TAB>dir<TAB>source<TAB>hex`
  with rotation (10 MB default). The status bar keeps a `● REC <file>`
  indicator (full path in its tooltip) while logging is active.
- **File → Export view** dumps the current (filtered) buffer to TXT or CSV.
- **File → Save capture (binary)** writes the retained buffer to a lossless
  `.iovcap` file; **File → Load capture** appends such a file back into the
  buffer for viewing, diffing or replay. Two captures can be compared with
  the MCP `diff_captures` tool, and `replay_capture` sends a capture's
  payloads back to the device at a configurable pace.
- **Capture triggers** (MCP `set_capture_triggers`): rules watch the traffic;
  when an entry matches the pattern, a window (N entries before/after) is
  written to a binary capture file automatically.

## 6b. MCP server for LLM clients

Enable **Tools → MCP server (127.0.0.1)** (or launch with `--mcp` /
`--mcp-port 4721`). The status bar shows `MCP :<port>` while listening.
The server is **off by default** and binds to loopback only.

For MCP clients that launch servers over stdio, use the headless mode —
no window appears, JSON-RPC lines go over stdin/stdout, and the process
exits when stdin closes:

```json
{
  "mcpServers": {
    "ioviewpro": { "command": "IOViewPro.exe", "args": ["--mcp-stdio"] }
  }
}
```

Endpoint: `http://127.0.0.1:4721/mcp` (JSON-RPC 2.0 over HTTP POST:
`initialize`, `ping`, `tools/list`, `tools/call`; `GET /health` returns
status). Tools: `get_status`, `list_serial_ports`, `list_usb_devices`,
`connect_serial`, `connect_tcp_client`, `connect_tcp_server`,
`connect_udp`, `disconnect`, `send_text`, `send_hex`, `read_recent`,
`wait_for_pattern` (answers when matching traffic arrives or at timeout),
`search_capture`, `save_capture`, `clear_capture`, `reset_stats`,
`set_auto_reconnect`, `start_logging`,
`stop_logging`, `save_capture_binary`, `replay_capture`, `diff_captures`,
`set_capture_triggers`, `run_lua` / `stop_lua` (Lua automation, sandboxed
unless `fullAccess` is set), plus serial line control on an open serial port:
`serial_set_dtr`, `serial_set_rts`, `serial_send_break`,
`serial_modem_lines`, plus one-call ESP32 sequences `serial_esp32_boot`
(ROM download mode) and `serial_esp32_run` (back to firmware).

Example:

```powershell
curl.exe -s http://127.0.0.1:4721/mcp -H "Content-Type: application/json" `
  -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"read_recent\",\"arguments\":{\"limit\":20}}}"
```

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
| Start logging | `Ctrl+G` |
| Macros 1–8 | `Ctrl+1…8` |

## 9. Troubleshooting

- **"Qt6Network.dll was not found" (or Qt6Core/Qt6Widgets) on launch**: you
  started the raw compiler output (`build\windows-release\IOViewPro.exe`). Qt
  DLLs are staged only next to the *deployed* copy — run
  `build\windows-release\deploy\IOViewPro.exe`, or simply
  `powershell -ExecutionPolicy Bypass -File tools\run.ps1` (builds first when
  needed). The Inno Setup installer never has this problem.

- **Access denied on COM**: close Arduino Serial Monitor / PuTTY; only one handle
  owns a COM port on Windows.
- **Garbled text**: baud mismatch is the cause 95% of the time — try 9600,
  115200, 921600 in that order.
- **No ports listed**: press **Refresh**; on Windows check Device Manager for a
  yellow-bang driver (install the USB-UART vendor driver first).
- **High CPU at 3 Mbit/s**: turn Hex mode off, enable a filter or pause the
  view — the ring buffer and log file still capture everything.
