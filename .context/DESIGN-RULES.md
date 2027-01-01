# IOViewPro — Design Rules (draft seed)

> Seeded by the profiler on 2027-01-01 from existing repository docs (`docs/ARCHITECTURE.md`,
> `docs/DESLOP.md`, `AGENTS.md`). This is an unvalidated DRAFT: `oracle` must propose/validate
> Architectural Style, Module Boundaries, Design Rules, and Decision Log, and the user must
> explicitly approve before planning or implementation relies on it.

## Purpose

IOViewPro is a multi-transport terminal and device-control platform (serial/COM, USB info,
TCP/UDP) built for firmware and hardware engineers. It must never lose bytes: port threads never
touch widgets and all UI updates are queued and coalesced.

## Users and Use Cases

Firmware and hardware engineers debugging serial/UART, USB, TCP and UDP devices. See
`docs/USER_GUIDE.md` for end-user scenarios. (Detailed personas not yet validated — `oracle` to fill.)

## Constraints

- Supported platforms: Windows 10+ (MSVC 2022 x64) and Linux (x64; ARM64 experimental), Qt 6 only.
- Builds with a stock Qt 6 install (Core/Widgets/Network/Svg/Test); no QtSerialPort. Serial is
  native (Win32 / termios) to expose DTR/RTS, BREAK and line states.
- Raw USB transfers are opt-in via `-DIOVIEW_ENABLE_LIBUSB=ON`; default build is inspection-only.
- Vendored Lua 5.5 is compiled as static `ioview_lua`.
- License: MPL-2.0.

## Architectural Style

(NOT YET VALIDATED — `oracle` to propose. Current docs describe a layered library split:
`ioview_core` (testable non-UI logic + backends) and `ioview_ui` (widgets) behind a single
`AbstractPort` transport contract, with a threaded backend/worker model and batched UI updates.)

## Module Boundaries

- Port backends never touch widgets; `Session` owns exactly one `AbstractPort` and emits coalesced
  50 ms `entriesReady` batches.
- `AbstractPort` is the only contract panels program against (serial line control included,
  refusing defaults on non-serial transports).
- `src/ui/*` is formatting-only; no business logic beyond formatting.
- `src/utils/*` are pure functions.
- `docs/ARCHITECTURE.md` is the authority on module boundaries; keep it current when moving code.

## Data and Integrations

- Persistence: `QSettings("IOViewPro", "IOViewPro")` with versioned prefix `v2/`; pre-2.0 `v1/` keys
  are ignored.
- Capture export: binary capture format, triggers, replay (see `CaptureFile`/`CaptureAnalysis`).
- MCP: opt-in localhost JSON-RPC 2.0 HTTP endpoint (`--mcp`, 127.0.0.1:4721) and headless stdio
  transport (`--mcp-stdio`) exposing session/port/USB/ESP/logging/automation tools.
- File logging: append-only TSV with size rotation (`FileLogger`).

## Non-Functional Requirements

- Never lose bytes; bounded ring buffer (default 20k entries / 8 MB) with eviction counters.
- UI must stay responsive under flood (render at most one batch per tick, cap blocks at 5000).
- Error handling surfaces through `AbstractPort::errorOccurred` -> status UI, never a modal during
  streaming; hex parse errors reported inline and nothing transmitted.
- Code-size discipline from `docs/DESLOP.md`: files over 250 pure LOC should not grow without a
  split plan; behavior at boundaries is locked by tests before edits.

## Design Rules

(To be proposed by `oracle`. Existing repo process guidance lives in `docs/DESLOP.md` and the
project laws in `AGENTS.md` — e.g. search for an existing function before adding a new one;
one cleanup pass = one commit; red flags — public APIs, persistence, protocols, concurrency — stop
and request an explicit decision.)

## Decision Log

- 2027-01-01: Seeded design-rules draft from existing docs — awaiting `oracle` validation and user approval.
