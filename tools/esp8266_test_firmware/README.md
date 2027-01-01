# ESP8266 test firmware for IOViewPro

Self-contained Arduino sketch used to exercise IOViewPro against a real
ESP8266: an ASCII command/response protocol, a periodic heartbeat, and binary
frame bursts. It uses only the Arduino ESP8266 core (no external libraries),
never touches WiFi, and never erases or writes flash.

## Target and wiring

- Board: NodeMCU ESP-12E (FQBN `esp8266:esp8266:nodemcuv2`), 4 MB flash,
  flash mode DIO, flash frequency 40 MHz, 80 MHz CPU (board menu defaults).
- Arduino ESP8266 core 3.1.2, built with Arduino IDE 1.8.19
  (`arduino_debug.exe`).
- USB-serial: onboard CH340 USB-UART bridge, typically COM26.
- Serial settings: 115200 baud, 8 data bits, no parity, 1 stop bit (8N1),
  no flow control.
- Status LED: `LED_BUILTIN` (GPIO2 / D4 on NodeMCU), active low. Logical
  `LED=1` means the LED is lit (pin driven LOW). The LED starts off.

Close any serial terminal holding COM26 before flashing, then open it at
115200 8N1 after flashing. Opening the port may toggle DTR/RTS and reset the
board; the boot banner is then printed again.

## Build and flash

Arduino IDE console launcher (PowerShell):

```powershell
& 'C:\Program Files (x86)\Arduino\arduino_debug.exe' --verify `
  --board esp8266:esp8266:nodemcuv2 `
  --pref "build.path=A:\DEV\IOViewPro\build\esp8266_test_firmware" `
  --pref "boardsmanager.additional.urls=https://arduino.esp8266.com/stable/package_esp8266com_index.json" `
  "A:\DEV\IOViewPro\tools\esp8266_test_firmware\esp8266_test_firmware.ino"
```

The ESP8266 core 3.1.2 must already be installed in the Arduino IDE; the
`boardsmanager.additional.urls` pref lets `arduino_debug` resolve it.

Flash the single combined image (the ESP8266 core `platform.txt` recipe emits
one binary that is written at offset 0x0) with Python313 esptool 5.3.1:

```powershell
python -m esptool --chip esp8266 --port COM26 --baud 115200 `
  --before default_reset --after hard_reset `
  write_flash 0x0 A:\DEV\IOViewPro\build\esp8266_test_firmware\esp8266_test_firmware.ino.bin
```

Or use the helper script (auto-detects `arduino_debug.exe` and `esptool.exe`):

```powershell
# build only
powershell -ExecutionPolicy Bypass -File tools\esp8266_test_firmware\flash.ps1 -BuildOnly

# build and flash COM26 at 115200
powershell -ExecutionPolicy Bypass -File tools\esp8266_test_firmware\flash.ps1 -Port COM26 -Baud 115200
```

`flash.ps1` parameters: `-Port` (default `COM26`), `-Baud` (default `115200`),
`-Board` (default `esp8266:esp8266:nodemcuv2`), `-BuildOnly`,
`-ArduinoDebug <path>`, `-Esptool <path>`. The build directory is
`build\esp8266_test_firmware` under the repo root. The script also passes the
ESP8266 board manager index URL, so no `preferences.txt` edit is needed. The
script requires the produced `esp8266_test_firmware.ino.bin`; there is no
fallback to other `.bin` files in the build folder.

## IOViewPro verification

With the test firmware flashed and the ESP8266 on `COM26`:

Hardware Qt test:

```powershell
$env:PATH="C:\Qt\6.8.0\msvc2022_64\bin;"+$env:PATH; $env:IOVIEW_TEST_PORT="COM26"; .\build\windows-release\tst_serial_hw.exe
```

Lua hardware check:

```powershell
.\build\windows-release\deploy\IOViewPro.exe --port COM26 --baud 115200 --lua tools\esp8266_test_firmware\hw_check.lua --seconds 15
```

Expected: all `HW_CHECK ...` lines end in `PASS` and the script prints
`HW_RESULT PASS`. The `--seconds 15` runtime covers the 10.6 s sequence.
IOViewPro exits 0 for any completed Lua script, so automation must inspect the
output for `HW_RESULT PASS` instead of relying on the exit code alone.
`hw_check.lua` expects the 4 MB target (`flash=4194304`).

## Boot banner

Printed once from `setup()` after `Serial.begin(115200)`:

```
IOV8266 READY fw=1.0.0 chip=0x<HEX> flash=<bytes> heap=<free> rst=<resetReason>
```

- `chip` - `ESP.getChipId()` in uppercase hex.
- `flash` - `ESP.getFlashChipRealSize()` in bytes (4194304 for 4 MB).
- `heap` - `ESP.getFreeHeap()` in bytes at boot.
- `rst` - `ESP.getResetReason()` text, e.g. `Power On` or
  `Software/System restart`.

## Heartbeat

Printed every 1000 ms by default (non-blocking `millis()` timer):

```
HB seq=<n> ms=<millis> heap=<free> led=<1|0>
```

- `seq` starts at 0 and increments by 1 per heartbeat.
- `ms` is `millis()` at print time.
- `heap` is `ESP.getFreeHeap()`.
- `led` is the logical LED state (`1` = lit, `0` = off).

Change the period with `PERIOD <ms>`; `PERIOD 0` disables heartbeats. After a
long command burst (for example `BIN 500` or `RATE 2000`) at most one
heartbeat is emitted, not a replay of missed beats.

## Line protocol

Commands are ASCII, uppercase, one per line, terminated by LF (`\n`). CR
(`\r`) is ignored. Empty lines are ignored. The maximum line length is 159
characters; a longer line gets a single `ERR line too long` reply and is
discarded up to the next LF. Responses are terminated by LF.

| Command | Response | Notes |
|---|---|---|
| `PING` | `PONG ms=<millis>` | |
| `ECHO` | `ECHO` | |
| `ECHO <text>` | `ECHO <text>` | `<text>` is echoed verbatim after `ECHO ` |
| `INFO` | `INFO fw=1.0.0 chip=0x<HEX> flash=<bytes> heap=<free> uptime=<millis> rst=<resetReason>` | |
| `LED ON` | `LED=1` | logical on; drives GPIO2 LOW |
| `LED OFF` | `LED=0` | drives GPIO2 HIGH |
| `LED TOGGLE` | `LED=<1\|0>` | flips the logical state |
| `PERIOD <ms>` | `PERIOD <ms>` | `0` disables heartbeats, otherwise clamped to 50..60000; timer baseline resets |
| `RATE <n>` | n lines `RATE i=<i> ms=<millis>`, then `RATE DONE n=<n>` | `i` runs 0..n-1; n clamped to 1..2000 |
| `BIN <n>` | n binary frames, then LF, then `BIN DONE n=<n>` | n clamped to 1..500; see frame format below |
| `RESET` | `RESET` then restart | no further reply; flash is flushed before `ESP.restart()` |
| `HELP` | command list ending with `HELP END` | |
| anything else | `ERR unknown=<line>` | exact line content; the response itself ends with LF |

## BIN binary frame format

Each `BIN <n>` emits `n` fixed 16-byte frames back to back. Multi-byte
fields are unsigned little-endian (low byte first). No separator or newline
is inserted between frames; after the last frame the firmware prints a single
LF followed by the ASCII line `BIN DONE n=<n>`.

| Offset | Size | Field | Value |
|---|---|---|---|
| 0 | 1 | sync1 | `0xAA` |
| 1 | 1 | sync2 | `0x55` |
| 2 | 2 | seq | u16 LE, global counter across BIN commands, starts at 0 |
| 4 | 2 | len | u16 LE, always 8 (`08 00`) |
| 6 | 8 | payload | seq low, seq high, `DE AD BE EF 01 02` |
| 14 | 2 | crc | u16 LE, CRC-16/MODBUS over bytes [2..13] (12 bytes) |

CRC-16/MODBUS: width 16, polynomial 0x8005 reflected (0xA001), init 0xFFFF,
input and output reflected, xorout 0x0000, check value for ASCII `123456789`
is 0x4B37. It covers seq, len and payload (offsets 2 through 13 inclusive).
The CRC is sent low byte first.

Example frames (hex, 16 bytes each):

```
seq=0: AA 55 00 00 08 00 00 00 DE AD BE EF 01 02 CF 02
seq=1: AA 55 01 00 08 00 01 00 DE AD BE EF 01 02 F3 0D
```

The `seq` written at offset 2..3, the `seq` inside the payload (offset 6..7)
and the CRC are all derived from the same sequence value; the counter wraps
at 65536 and continues across separate `BIN` commands until the board resets.

## Assumptions

- 4 MB flash, DIO mode, 40 MHz flash frequency, NodeMCU board menu defaults.
- The core produces a single combined binary that is flashed at 0x0.
- `LED_BUILTIN` is defined by the core for NodeMCU as GPIO2; otherwise the
  sketch falls back to GPIO2.
- Exact case-sensitive uppercase commands; lowercase input is reported as
  `ERR unknown=<line>`.
