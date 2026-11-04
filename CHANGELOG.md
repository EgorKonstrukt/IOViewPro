# Changelog

All notable changes to IOViewPro are documented here.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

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
