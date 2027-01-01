# IOViewPro — map for agents (a router, not a rulebook)

Short: what lives where, where to go, what proves it. Details live behind the
links; this file must not grow into an instruction dump — rules become
checks (DESLOP §6).

## Where things live

| Task | Where |
|------|-------|
| Module boundaries, threading, contracts | `docs/ARCHITECTURE.md` (the authority; update it when moving code) |
| Cleanup / deslop / refactoring | `docs/DESLOP.md` — the full process; do not start without it |
| User-facing scenarios | `docs/USER_GUIDE.md` |
| Non-UI core (testable) | `src/core/` (Session, TrafficBuffer, SettingsStore, FileLogger), `src/io/` (backends behind `AbstractPort`), `src/utils/` (HexCodec, TextCodec, Crc) |
| Widgets | `src/ui/` — the `ioview_ui` library; no logic beyond formatting |
| Entry point, CLI | `src/app/main.cpp`, `src/app/Application.*` |
| Build/packaging | `tools/build.bat`, `tools/build-windows.ps1`, `tools/build-linux.sh`, `tools/package-inno.ps1` |
| Tests | `tests/` (`tst_*`, `FakePort.h`; the hardware suite is `tst_SerialHw`, opt-in) |

## Project laws (details in DESLOP §3–§6)

- Behavior at boundaries is locked by tests before edits; red tests on a clean
  baseline are a bug report, not a cleanup target.
- One cleanup pass = one commit; never mix unrelated edits.
- Port threads never touch widgets; UI updates are queued + coalesced
  (the `Session` 50 ms batch).
- New function: search the repository for an existing one first; a file over
  250 pure LOC does not grow without a split plan by responsibilities.
- Red flags (public APIs, persistence, protocols, concurrency) — stop and
  get an explicit decision (DESLOP §5).

## Gates (always before claiming "done")

```powershell
tools\build.bat
$env:PATH="C:\Qt\6.8.0\msvc2022_64\bin;"+$env:PATH
ctest --test-dir build/windows-release   # 15/15, Qt bin must be on PATH
cppcheck --enable=warning,style,performance,unusedFunction src
powershell -File tools\deslop-check.ps1  # pure LOC, dead-API candidates, duplicates, TODOs
```
