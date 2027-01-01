# IOViewPro Deslop: Process, Audit, Plan

> Created 2026-12-13 from web research on deslop practices plus a full
> repository audit. This is a **standing process**, not a one-off cleanup:
> §1–§6 are the rules for every future cleanup and every agent-made change,
> §7 is the audit snapshot at creation time, §8 is the phased execution plan.

---

## 1. What counts as slop in this repository

Slop is not "code written by AI". Slop is code that **nobody can explain,
delete, or prove necessary**: it appeared because writing new code was cheaper
than finding existing code, and it stayed because deleting felt risky.

Canonical signal set (Anaconda "Deslopping AI, Part 1: Code",
oh-my-openagent `remove-ai-slops`, CasperEngl `deslop-skill`,
`deai-code`, desloppify — see §9):

| # | Signal | What it looks like in Qt/C++ |
|---|--------|------------------------------|
| S1 | Dead code | unreachable branches, unused public methods, stale feature options |
| S2 | Duplication | one logic in two places; two copies of the same knowledge drift apart |
| S3 | Wrapper theater | pass-through methods, wrapper classes over a single call, "Manager/Helper/Service" ceremony |
| S4 | Phantom features | a documented feature that does not exist (a CMake option with no backend) |
| S5 | Defensive theater | checks for impossible states, swallowed errors, silent defaults |
| S6 | Comment noise | a comment restates the code instead of explaining why; false comments |
| S7 | Single-use abstractions | a helper/constant/class with exactly one call site where the name explains nothing |
| S8 | Bloat | files >250 pure LOC, functions >50 lines with many responsibilities |
| S9 | Junk tests | implementation-mirror tests, prose pins, source greps, mock echoes |
| S10 | Copy artifacts | duplicated files/directories, junk copies of scripts |
| S11 | Documentation drift | docs claim things the code does not do (and vice versa) |
| S12 | Hidden behavior | fallback branches that mask failure instead of surfacing it explicitly |

**Not slop (KEEP — do not touch without a separate decision):**

- platform boundaries (Win32 / POSIX under `#ifdef`) — deduplicate the shared
  tail, do not collapse the platforms;
- adapters over external APIs (Win32, termios, QtNetwork, SetupAPI);
- layers with a real boundary: `AbstractPort` (4 backends + a test double),
  the `ioview_core`/`ioview_ui` split (testability without widgets);
- a fallback at a system boundary with a documented "why" and tests for both branches;
- persistence formats, protocols, signal contracts — see the red flags in §5.

## 2. The deletion ladder (every unit of code passes it before edits)

Ordered questions for each function/class/file (oh-my-openagent Phase 3):

1. **Delete entirely** — the behavior is not needed (YAGNI, speculative, dead on arrival).
2. **Reuse** — something in this repository already does the same job.
3. **Platform / stdlib / dependency** — Qt or std already provides it
   (`QString`, `QByteArray::toHex`, STL algorithms, etc.).
4. **Simplify in place** — it must exist; make it smaller.

Only step 4 proceeds to categorized cleanup. One platform call replacing a
hand-rolled function is always safer and more valuable than any cosmetics.

## 3. The cleanup process: phases 0–6

### Phase 0. Freeze and baseline

- The working tree must be clean, or every foreign change is explicitly listed
  and excluded from scope. Mass edits of other people's files in one pass are forbidden.
- Record: `git status`, HEAD, the list of in-scope files.
- Run the gates on the untouched tree and record the baseline
  (green/red tests — red on baseline means a product bug, not a cleanup target).

### Phase 1. Scope

- Scope = an explicit file list (by default the branch diff vs merge-base),
  minus generated/binary/vendored files.
- One plan line per file before any edits (format in §4).

### Phase 2. Behavior lock (non-negotiable)

- Public/observable behavior is pinned by tests **before** the first edit:
  existing tests where they cover it, or new minimal ones where they do not.
- A lock test asserts observable output at the real boundary, never the
  implementation shape the cleanup is about to change, and never derives
  its expectation from the code under test.
- Validation at a trust boundary (user input, network, disk, device) must not
  be removed without an adversarial test that goes red when the guard is removed.
- A broken test runner stops the process. Cleanup on unverified ground is forbidden.

**IOViewPro already has a lock:** `ctest` from `build/windows-release`
(10 tests; Qt bin must be on PATH) — baseline on 2026-12-13: **10/10 green, ~6 s**.
Extend it per-file at Phase 2 — `tst_Crc` does not cover
`crc8/checksum8/checksum16/empty crc16Ccitt` (the test file itself carries a TODO).

### Phase 3. Per-file cleanup plan

Format per file:

```
File: src/...
  Ladder: N simplify-in-place; M delete (which)
  Categories: S1..S12
  Order: safest -> riskiest
  Risk: low/medium/high + why
```

Pass order inside a file — safest to riskiest:
comments (S6) → dead code (S1) → defensive theater (S5) → duplication (S2) →
complexity (S8 functions) → abstractions/boundaries (S3, S7) →
provably-equivalent performance fixes (obvious equivalence only) →
tests (S9: first mark R/F/C/D, then prove) → size (S8 files).

Re-run the affected gates after each pass. No unrelated refactors in one commit:
one pass = one commit (§6).

### Phase 4. Fallback-like code inventory

Search for: `fallback`, `workaround`, `just skip/bypass`, empty branches,
silent defaults, broad shims, swallowed errors, alternate execution paths.

Classify each one:

- **Masking fallback slop** — hides evidence, bypasses the contract,
  suppresses validation, fails silently → fix at the root or fail explicitly.
- **Grounded compatibility/fail-safe** — narrow, at an external/version boundary,
  documented, preserves failure visibility, tested on both branches → keep.

### Phase 5. Execute the passes

- One file (or one linked set) at a time; independent files may be processed
  in parallel, but merging results is the orchestrator's job, not the editor's.
- No new abstractions or dependencies "along the way". No public signature
  changes without a separate decision (red flag, §5).
- Non-obvious equivalence = skip it and record it under Remaining Risks.

### Phase 6. Gates, report, exit

Gates (each reported PASS/FAIL/N/A with a reason — never silently skipped):

| Gate | Command in this repo |
|------|---------------------|
| Build | `tools\build.bat` (Release) |
| Regressions | `$env:PATH="C:\Qt\6.8.0\msvc2022_64\bin;"+$env:PATH; ctest --test-dir build/windows-release` |
| Static | `cppcheck --enable=warning,style,performance,unusedFunction src` + `tools\deslop-check.ps1` |
| Mechanical audit | `powershell -File tools\deslop-check.ps1` (pure LOC >250, dead-API candidates, duplicate blocks, TODOs) |
| CI | `.github/workflows/ci-windows.yml` green after push |

Report in the §4 format. The process is done when: the behavior lock is green,
every selected pass is either complete or explicitly deferred with a reason,
gates are reported, and no foreign files or artifacts remain in the diff.

## 4. Templates

### Per-file plan

```text
File: <path>
Ladder: <delete N / reuse M / simplify K>
Categories: <S1,S2,...>
Order: <passes per Phase 3>
Risk: <low|medium|high> — <justification>
Lock: <which tests cover it / which were added>
```

### Cleanup report

```text
AI SLOP CLEANUP REPORT
Scope: <files>
Behavior Lock: <tests added/run, result>
Fallback Findings: <finding -> masking | grounded -> action>
Passes Completed: <S6,S1,... or deferred with reason>
Quality Gates: Build / ctest / cppcheck / deslop-check / CI = PASS|FAIL|N/A
Changed Files: <path -> what was simplified>
Remaining Risks: <or none>
```

### Test ledger (class S9)

Every in-scope test is marked before any deletion:

- `R` — keep as is;
- `F` — fix (expectation derived from the implementation, fragile, asserts no behavior);
- `C` — consolidate into a keeper test preserving every assertion;
- `D` — delete, but only with class-appropriate proof
  (production mutation: keeper red AND candidate red = duplicate;
  keeper red, candidate green = candidate cannot fail;
  candidate the only red = it is `R`, never cut).

A test that is red on the untouched baseline is a product bug.
Do not fix or delete it inside a cleanup pass.

## 5. Red flags: stop and get an explicit decision

Cleanup must stop and ask for an explicit decision when it would touch:

- public APIs and signal/slot signatures outside the scope;
- persistence formats (`QSettings`, the TSV log, presets) and their migrations;
- network/protocol contracts (TCP/UDP framing, hex formats);
- concurrency behavior: threads, locking, ordering, retries/back-off;
- user-visible behavior where the intent is unclear;
- removing validation at a trust boundary without adversarial proof (§3 Phase 2).

## 6. Prevention (so slop does not come back)

1. **Mechanical checks beat written instructions.** An agent can skip a rule
   in prose but cannot pass a failing gate (Anaconda). Therefore: introduce
   `tools\deslop-check.ps1` in CI in report mode first, then add thresholds
   once findings stop repeating.
2. **`AGENTS.md` is a short router**, not a rule dump: where things live,
   where to go for each task, which gate commands prove it. Long rule lists
   go stale and stop being read; a rule that repeats 2+ times becomes a
   check or an entry in this process.
3. **Commits: one pass = one commit, early and often.**
   If `git reset --hard` feels scary, there are too few commits. "AI dump"
   commits mixing unrelated edits are forbidden (Stop the Slop guide).
   Prompt-loop limit: 2 attempts that do not improve the result — do it manually.
4. **Before generating:** search for what already exists (by name and by meaning),
   one responsibility per file, a file >250 pure LOC does not grow further
   without a split plan by responsibilities (never `Part1/Part2`).
5. **After generating — review against the whole repository**, not just the diff:
   new function → does one already exist; comment → is it true; guard → how can
   it fail; single-use constant/helper → inline it.
6. **Rule of two repeats:** one random mistake is not a reason for a rule;
   the second occurrence is — add a check to `deslop-check.ps1` or CI.
7. **Tests prove behavior**, not implementation; expectations are never derived
   from the code under test; editing a test's expected value to match wrong
   output is the worst form of slop.

## 7. Audit 2026-12-13 (baseline)

Method: web practices (§9) + manual/mechanical audit of the whole repository
(src: 5,631 lines, 51 files; tests: 10 suites; tools; docs). Tools on this
machine: `cppcheck` present; `clang-tidy`/`clazy`/`desloppify` absent
(install at plan step 8).

### 7.1 What is NOT slop (confirmed, KEEP)

- `cppcheck` over `src`: only 7 findings (2× ignored `freopen_s` return in
  `main.cpp`, 1× uninitialized member, 4× style) — mechanically the code is clean.
- Comments: 7.7% of lines, mostly "why" comments (threads, Win32, races) — not noise.
- No `qDebug` leftovers in `src`; `connect`/`emit` discipline is consistent.
- Platform duplicates (`SerialPortBackend::open` ×2, `availablePorts` ×2) are a
  legitimate Win32/POSIX boundary; fix by extracting a shared tail, not by merging platforms.
- Five deliberate concurrency fixes in history (`93da7ee`, `6158b69`, `a1b7c0e`, ...)
  are root-cause fixes at the shared seam, not per-caller guards. This is the gold standard.

### 7.2 Confirmed findings

**S1 Dead public API** (repo-wide grep: declaration + definition only):

| Method | Where |
|--------|-------|
| `Session::isLogging()` | `src/core/Session.h:55`, `.cpp:125` |
| `TrafficBuffer::setMaxEntries/setMaxBytes` | `src/core/TrafficBuffer.h:53-54` |
| `MonitorView::setPaused(bool)` | `src/ui/MonitorView.h:38` (only mention: CHANGELOG) |
| `SendPanel::focusInput()` | `src/ui/SendPanel.h:46` |
| `TextCodec::isPrintableAscii`, `TextCodec::normalizeLineEndings` | `src/utils/TextCodec.h:14,21` |
| `portTypeName(PortType)` | `src/core/PortSettings.h:14` (inline, definition only) |
| `AbstractPort::type()` | `src/io/AbstractPort.h:28` — 0 call sites; forces 5 overrides; `MainWindow.cpp:222,306,334` uses `qobject_cast<SerialPortBackend*>` instead |
| `Session::logPath()` → `FileLogger::path()` | `Session.h:56`, `FileLogger.h:32` — transitively dead |
| `Session::autoReconnect()` getter | `Session.h:50` — 0 calls on a `Session` (same-named `SettingsStore`/`ConnectionPanel` getters are separate and used) |
| `SerialPortBackend::settings()` | `SerialPortBackend.h:64` |
| `HexCodec::toHex(data, sep)` | `HexCodec.h:39` — 0 callers as `HexCodec::` (`QByteArray::toHex` hits elsewhere are a different function) |
| `TcpClient/TcpServer/UdpSettings::toMap()` | `PortSettings.h:50,59,85` — only `SerialSettings::toMap()` is used (once) |
| `UsbDeviceInfo::location` field | `UsbInfoProvider.h:20` — written once, never read |

Test-only (not dead, but the production generality is speculative — S7):
`TrafficBuffer::snapshot()` (legacy relative-index clone of `snapshotFrom()`,
3 test calls, 0 prod), `TrafficBuffer::appendedCount()` (tests only),
`HexCodec::validateHex/hexDigitCount` (tests only; `validateHex` should be
`parse().ok`), `snapshotFrom(maxCount)` parameter (0 prod callers).

`Session::bufferedEntries/bufferedBytes/droppedEntries` are alive (StatsPanel) — do not touch.

**BUG, not slop (P0): Linux link failure.** `SerialEnumerator::chipLabelFor`
is defined at `SerialEnumerator.cpp:32` inside `#ifdef Q_OS_WIN`
(opened `:16`, `#else` at `:151`), while the POSIX branch calls it at
`:196` under `#ifdef Q_OS_LINUX`. No other definition exists repo-wide, and
the function is platform-pure — the Linux build cannot link. (Statically
traced and locally verified by reading the preprocessor structure; not
yet reproduced by an actual Linux compile — see plan step 10.)
Related: `readSysLine` (`:155`) is defined for macOS too but used only
under `Q_OS_LINUX` — a suspected unused-function warning on macOS.

**S4 Phantom features beyond libusb** (user-selectable, silently not honored):

- **1.5 stop bits never implemented** — offered in the UI
  (`ConnectionPanel.cpp:280`, value 3), clamped legal at `PortSettings.cpp:29`,
  documented at `PortSettings.h:35`; Windows maps anything ≠2 to
  `ONESTOPBIT` (`SerialPortBackend.cpp:123`, and `ONE5STOPBITS` is never used),
  POSIX sets `CSTOPB` only for ==2 (`:424`). Always silently 1 stop bit.
- **Mark/Space parity silently becomes Even on POSIX** — values 3/4 are
  implemented on Windows but POSIX sets `PARENB` without `PARODD` for both;
  `extraStatus()` collapses 3/4 to "N" too.
- **Free-form baud silently falls back to 115200 on POSIX** — the header
  advertises 110..4M; `toBaud()` whitelists ~21 rates with
  `default: B115200`, and the `cfsetspeed` return value is ignored.
- **`sendBreak(ms)` ignores `ms` on POSIX** (`Q_UNUSED(ms)`) while the header
  promises a duration and Windows honors it.
- **`TcpClientSettings::timeoutMs` is unsettable in production** — persisted
  by `SettingsStore`, but `ConnectionPanel` never sets it; only tests assign it.
- **`SerialPreset::rts` is data-dead** — wired in the panel, but all 8 presets
  in `PortSettings.cpp` use 7-argument initializers, so it is always `false`.
- **macOS USB enumeration is a stub** returning `{}` ("planned"), indistinguishable
  from "no devices" in the UI.

**S4 Phantom feature:** the `IOVIEW_ENABLE_LIBUSB` option in CMakeLists.txt:25,93-99
references a non-existent `UsbRawBackend` (an honest TODO sits next to it, but the
option links libusb into nothing and defines `IOVIEW_HAVE_LIBUSB`, which nothing reads).
Docs disagree: README:28 and USER_GUIDE:81 promise behavior "behind a libusb build",
ARCHITECTURE:81-82 describes the non-existent backend as an existing path.

**S8 Size:** >250 pure LOC — `SerialPortBackend.cpp` (502, because two platforms
share one file), `MainWindow.cpp` (429), `ConnectionPanel.cpp` (392),
`MonitorView.cpp` (266), `SendPanel.cpp` (257). Largest functions:
`ConnectionPanel::buildSerialPage` (~134), `SerialPortBackend::readerLoop/open`
(Win32/POSIX, ~90–100), `MonitorView` ctor and `onFlushTimeout` (~74).
The 250 threshold is an OmO heuristic; Qt widget constructors are thick by
nature — split by responsibilities, not by raw count.

**S2 Duplication:** sysfs reading (`QFile` + open + `return {}`) duplicated in
`SerialEnumerator.cpp:130-132` and `UsbInfoProvider.cpp:69-72`;
identical `open()` tails of both platforms in `SerialPortBackend.cpp`
(join thread / stop flag / open flag / `emit opened()` — ~8 lines ×2, plus the
`joinable` branch ×2); the hex-formatting loop duplicated inside
`HexCodec.cpp:121-126` and `:132-137` (two functions format bytes with the
same `arg(...,16).toUpper()` loop).
Fuller clone map from the module audit: the hex **scan** is triplicated
(`HexCodec::parse` ≈ `validateHex` ≈ `hexDigitCount`, separator set and
0x-strip logic copied, error texts already diverging);
`toSpacedHex` ≡ `toHex` (identical body, `' '` hardcoded — one of them has
0 callers); the printable predicate exists in 3 variants
(`TextCodec::isPrintableAscii` dead, its inline re-implementation inside
`toDisplayText`, `HexCodec::toMixed`'s variant, and `toHexDump`'s gutter
dropping `\r\n\t` handling); the Win32 multi-string walk is cloned between
`SerialEnumerator.cpp:118-125` and `UsbInfoProvider.cpp:53-60` including
near-identical comments, as are the VID/PID regex and the
`"USB VID:PID=%1:%2"` formatting; defaults are triple-sourced
(`192.168.4.1`/`3333`/`4444` appear in struct defaults, `fromMap` defaults,
and `SettingsStore` query defaults — the last layer makes the `fromMap`
ones unreachable); `setDtr`/`setRts` are intra-platform clones differing
by one bit/constant on both Windows and POSIX.

**S5/S12 Swallowed errors and false contracts:**

- `FileLogger` write/rotate failures are silent data loss: header writes,
  the torn-write rollback `resize(pos)`, `QFile::remove`, and reopen are
  all unchecked, and dropped writes surface nowhere (no signal/counter) —
  the "open failed — silently drop" path is even admitted in a comment.
  (The closed-drop itself is documented and stays.)
- `TcpServerBackend::write()` ignores per-client failures, never returns
  `<0`, and emits `bytesWritten(0)` when every client failed — unlike the
  TCP-client/UDP backends, which emit `errorOccurred`.
- **Double error counting**: `Session::send()` increments the error counter,
  and backends emit `errorOccurred` synchronously during `write()`, which
  `Session::onPortError()` counts again (code-traced).
- Unchecked calls: `SetCommTimeouts/SetupComm/PurgeComm` (Windows),
  `tcflush` (POSIX); the POSIX reader loop sleeps and retries forever on
  read error (device removal never reported) vs Windows fail + `closed()`.
- OS-inventory failures and "no devices" are the same empty list
  (`SerialEnumerator`, `UsbInfoProvider`) — failure is indistinguishable from absence.
- `UdpBackend::open()` emits `opened()` before host resolution completes;
  writes then fail later, and an empty `remoteHost` can never resolve yet
  the error says "not resolved yet".

**S6 False comments and dead guards:**

- The port clamp in `PortSettings.cpp:50,69,87,89` casts to `quint16`
  **before** bounding, so truncation already happened (70000 → 4464 passes);
  the comments claiming it "prevents silent truncation" are false.
  The only real effect is 0 → 1.
- Dead baud guard in `SettingsStore.cpp:60-61`: unreachable, `fromMap`
  already bounds the baud rate.
- Dead loop guard + archaeology comment in `TrafficBuffer::enforceBounds`
  (the comment describes a clamp that was removed).
- `AbstractPort.h:35-36,39` contract comments are false: `opened()`/
  `errorOccurred()` are not emitted "exactly once per call" (already-open
  returns emit nothing; TCP-client answers `true` immediately, async),
  and `-1` on write failure is not honored by the TCP server.
- `HexCodec.h` docs omit the accepted `_` separator and misstate the
  `toMixed` range (127 excluded by `b < hi`); `FileLogger.cpp:91` carries a
  brittle "(same as open() lines 22-23)" line reference duplicated verbatim.

**S10 Copy artifact:** the untracked directory `tools 1/tools/*` is a full copy
of `tools/` (7 files; `build.bat` is byte-identical). Delete it; git does not
see it, so it is working-tree junk, not code.

**S11 Documentation drift:** see S4 and §7.4 (the tools/docs audit found
drift well beyond libusb: a broken CI Qt contract, a false "overlapped
reads" claim, phantom profiles/versioning, a stale backend recipe).
ARCHITECTURE.md's module map, threading contract, and numeric limits
(20k entries / 8 MB) were verified against the code and do match.

**S9 Tests:** the hole is documented by its own TODO — `tst_Crc.cpp:42`:
`crc8`, `checksum8/16`, empty-input `crc16Ccitt` are untested while
`src/utils/Crc.cpp` (57 pure LOC, 5 functions) is fully alive.
The other suites are behavioral (loopback networking, FakePort, offscreen
widgets); no source-grep/mirror junk was found.

**S12/other:** `Q_UNUSED(code)` in `TcpClientBackend.cpp:109` and `Q_UNUSED(ms)`
in `SerialPortBackend.cpp:522` — slot parameters the code ignores; candidates
for a decision (use the value, or drop it per the Qt contract).
`SettingsStore.cpp:159` holds the only `qWarning` in `src` — appropriate (input boundary).

**History (prevention, §6):** 27 commits, +8,911/−396 lines (deletions 4.3% —
the GitClear "refactoring avoidance" pattern). Most code was born in two dumps:
`cd4380f` (+5,672, 92 files) and `c043229` (+593, 18 files). Commits since then
are small — discipline is already better than at birth; hot files are
CHANGELOG.md (15 commits) and `MainWindow.cpp`/`ConnectionPanel.cpp` (7 each).

**Gate baseline:** ctest 10/10 PASS (~6 s, Qt bin on PATH); cppcheck 7 findings;
the repository had no `AGENTS.md` (created together with this document);
CI is only `ci-windows.yml` — no static analysis, no Linux build gate.

### 7.3 UI / app / tests audit (module-level findings)

Headline: unusually clean — zero debug leftovers, zero source-grep tests,
comments mostly explain *why*. Slop concentrates in dead surface, clone
pairs, phantom null-guards on a never-null `Session*`, duplicated style
literals, and test holes.

**S1 dead surface (UI):**
- `MonitorView::isPaused()` (`MonitorView.h:39`) — 0 callers, joins `setPaused`.
- `IconLoader::apply(QToolBar*, const QString&) = delete` ("reserved for
  future use", `IconLoader.h:26`) — speculative API, 0 callers.
- `SendPanel::onMacroCellChanged()` — a literally empty slot, yet connected
  to `cellChanged`, so it fires on every keystroke in the macro table for no effect.
- `MonitorView::formatEntry()` Hex arm is unreachable (its only caller is
  reached only when mode ≠ Hex) — and the `streamOffset` parameter exists
  only for that dead arm.
- `Application::applyTheme(false)` light branch — exactly one caller,
  `applyTheme(true)` in `main.cpp`; no theme toggle exists anywhere.
  S5/S4 speculative generality; removal is a public-API decision (§5) despite clear evidence.
- `IconLoader::fallbackFor()` maps 7 names no call site uses (`stop`, `trash`,
  `search`, `filter`, `folder`, `about`, `settings`), while `calculator` —
  used twice — has **no** fallback and silently yields a null icon if the
  qrc entry is missing. Overbuilt and incomplete at once.
- Overexposed API: `ConnectionPanel::refreshPorts()` and
  `MonitorView::autoScroll()` are public with zero external callers → private slots.

**S11 false text (UI):**
- `SendPanel.cpp:44` placeholder promises "Shift+Enter = newline in ASCII
  history" — there is no Shift handling in SendPanel at all, and a
  single-line edit cannot insert a newline. A promised feature that does not exist.
- `MainWindow.h:25-26` claims "No protocol knowledge here — transport
  specifics stay behind AbstractPort", but the cpp casts to the concrete
  backend 3× (`qobject_cast<SerialPortBackend*>` :222,306,334) and calls
  `setDtr/setRts/sendBreak/modemLines` directly. This is also the concrete
  evidence behind dead `AbstractPort::type()` (§7.2 S1).

**S5 phantom guards on a never-null `Session*`:** `MainWindow` checks
`m_session` at 4 sites (member-init'd, never null) and always passes
`&reason` so the `reason=nullptr` default is speculative; `SendPanel`
checks `!m_session` at 5 sites (at :261 the null case is conflated into a
"Not connected" message); `StatsPanel` has the same silent guard;
`ConnectionPanel::refreshPorts` guards `m_portBox` before it can be null;
`UsbPanel` stores no tree member and re-finds it by objectName string —
the `usbTree` name exists solely for this self-inflicted lookup — plus a
phantom null guard. `MonitorView::m_streamOffset` is `mutable` but only
mutated from non-const methods.

**S12 silent failures (UI):**
- `MainWindow::onEspStep` bare-`return`s when the cable is yanked
  mid-sequence: no status sync, stale buttons/DTR, lost done-message;
  `setDtr/setRts` return values ignored there (:315-316) though checked elsewhere.
- `rebuildPortFromPanel()` returns `void` on `!port` and the caller
  proceeds to `connectPort()` anyway — on a stale previous port (fall-through after failure).
- `SendPanel::onLoopTimeout` with an empty payload keeps the timer firing
  forever with zero feedback. `MonitorView` find: the second `find()`
  return is ignored — no "not found" feedback.

**S2 clones (UI):** DTR/RTS/BREAK handlers near-verbatim ×3
(`MainWindow.cpp:228-267`); dock-creation boilerplate ×4; menu vs toolbar
actions created twice ×5 (Connect/Disconnect/Clear/Log/CRC — icon/shortcut
knowledge in two places, shortcuts exist only on the menu side);
`ConnectionPanel` `setByData` lambda verbatim ×2 and apply-serial-settings
logic ×2 (`:211-222` vs `:246-257`); wrapped-row boilerplate ×4;
`FindNext`/`FindPrev` ×2; SendPanel hex-parse branch ×2;
`setRange(1,65535)` ×4 and default host/ports repeated with no named
constants (the same triple-sourced defaults as §7.2 — `192.168.4.1` ×2 more here).

**Magic numbers / style literals (UI):** `showMessage(…,5000)` ×5;
`setContentsMargins` ×10 across panels; status grey `#848d97` ×4 lines and
green `#3fb950` shared with no constant — while the app palette uses a
*different* grey `#7a7a7a` (two greys coexist); LED off-stylesheet string
byte-identical at creation and in `setModemLines`; BREAK 250 ms duplicated
as int and as a string in ConnectionPanel; macro-slot literal `8` at 4 sites
with no constant; `StatsPanel` poll interval 500 hard-coupled to the `*2`
rate multiplier — editing the interval silently corrupts rates;
mono font `Cascadia Mono,10` constructed in both `Application.cpp:19` and
`MonitorView.cpp:88`. Stringly UI, no `.qss` anywhere (palette theming is a
legitimate choice — the duplication of literals is the slop, not the choice).

**God-objects (S8):** `MainWindow` — 18 private slots; the ctor mixes
construction, 4 docks, 10 wirings, modem timer, persistence restore; beyond
shell duties it owns the ESP32 sequence state machine, modem polling, and
log/export file IO. `ConnectionPanel::buildSerialPage()` (133 lines) mixes
preset application, 9 widgets, 3 button rows, LED row, and all wiring —
the one page not decomposed like its 3 siblings.

**S9 test holes and weak pins:**
- Zero assertions (headers not even included in `tst_ui.cpp`): `StatsPanel`,
  `UsbPanel`, `CrcToolDialog`. Also untested: MonitorView Mixed mode,
  pause, `exportText`, `setShowTimestamp`; SendPanel macros/file-send/
  history/line-endings/error paths; ConnectionPanel TCP/UDP getters,
  `loadFromStore`, presets, `setModemLines`/`syncLineButtons`;
  MainWindow beyond startup smoke.
- `tst_Crc`: `crc8/checksum8/checksum16` have zero assertions and
  empty-input `crc16Ccitt` is untested — all three untested functions are
  user-visible in `CrcToolDialog` (the §7.2 TODO).
- Weak/mirror pins: `tst_settings::macrosRoundTrip` and `viewModeClamped`
  set+get on the *same* object (pass even if disk writes are broken — the
  serial test in the same file does it right with a fresh object);
  `tst_logger::headerOnFreshFile` captures sizes only for its failure
  message, never asserts, and checks the header string *anywhere* rather
  than as the first line; `tst_HexCodec` width 0/−5 asserts only non-empty
  output; `tst_network` pins error wording (`contains("limit")`) and
  `extraStatus().contains('1')`; `tst_ui` has a prose-pin
  (`windowTitle == "IOViewPro"`), order-coupled accumulated `written`
  assertions, and checks only 2 of 11 used icons — exactly missing the
  `calculator` fallback gap. `tst_ui` also couples ~10 lookups to widget
  *text* (renaming a UI string breaks tests) — debt forced by panels
  exposing no objectNames/accessors, flagged as coupling, not intent.
- `tst_chips::presetsAreSane` mixes real invariants with a prose pin on the
  first preset (ESP32/115200) coupling test+preset+USER_GUIDE.
- GOOD/keep: `tst_Buffer` is an exemplar (absolute-sequence overflow,
  concurrent anti-loss invariant); `tst_HexCodec` golden vectors;
  `tst_settings` raw `v1/…` keys legitimately pin the frozen persistence
  format; `FakePort` is a behavioral fake, not a mock echo.
  Also GOOD in UI: export write-size verification with disk-full diagnostic
  (best error handling in `src/ui`), MonitorView's invalid-regex handling
  (show-all **but** red field + tooltip — a grounded fallback, not silent),
  80 ms coalesced flush, `kMaxPending` named constant,
  `Application` palette why-comments, `main.cpp` Win32-handle→CRT fallback
  with documented why. KEEP all of these.

### 7.4 Tools / build / docs audit (module-level findings)

**HIGH — CI Qt-location contract is broken.** `ci-windows.yml` installs Qt
with no `dir:` input and no `-QtPrefix`, while `tools/build-windows.ps1`
auto-detects Qt only under `C:\Qt\<ver>\msvc2022_64` (subdir named literally
`msvc2022_64`, throw at `:42`) and reads neither `QT_ROOT_DIR` nor any env
(no `QT_ROOT` hits in `tools/`). CI's arch is `win64_msvc2022_64` — a
different subdir name than the script expects. Unless the runner image
coincidentally preinstalls Qt at `C:\Qt\6.8.x\msvc2022_64`, the CI build
step throws. (Verified locally: no `dir:`/`QT_ROOT` in the workflow,
script scans `C:\Qt` only.) Fix: pass the install dir through (workflow
`dir:` or `-QtPrefix`), or teach the script to honor `QT_ROOT_DIR`.

**MEDIUM doc-vs-code drift (each verified both sides):**
- **"Overlapped reads on Windows" is false** — README:14 and
  ARCHITECTURE:52 claim it; the code is deliberately blocking
  ("overlapped-free", `SerialPortBackend.h:2`); zero `OVERLAPPED` in `src/`.
- **"RX/TX coloring" not implemented** — README:22-23; `MonitorView.cpp:224-225`
  says coloring is intentionally skipped for throughput (prefix only).
- **Serial parameter matrix degrades silently** — README:14-16 promises
  arbitrary baud, 1/1.5/2 stop bits, full parity; §7.2 S4 details how each
  silently degrades (POSIX baud whitelist → 115200, Mark/Space → even, 1.5
  stop → 1). No platform qualification in docs.
- **ARCHITECTURE "Adding a backend" recipe is wrong** — it says register in
  `PortFactory::create(type, settings, parent)`; no such function exists
  (four factories instead), the recipe omits the pure-virtual `isOpen()`,
  and "nothing else changes" ignores the `PortType` enum value, type-combo
  entry, stack page, and `SettingsStore` persistence a real backend needs.
  Line 51's "the only contract panels may program against" is falsified by
  the concrete-backend casts (§7.3); the diagram's `error` signal is named
  `errorOccurred` in code.
- **Persistence is invented in docs** — ARCHITECTURE:49,95-97 promise
  "profiles" and `settingsVersion=1`; repo-wide grep finds `settingsVersion`
  only in the doc itself. Real versioning is the literal `v1/` key prefix;
  no profiles API exists.
- **USER_GUIDE port-list example shows the bug CHANGELOG says was fixed**
  (`COM4 — USB-SERIAL CH340 (COM4) [CH340]` — port name twice), and the fix
  is Windows-only: on Linux the same repetition is live
  (`/dev/ttyUSB0 — /dev/ttyUSB0 (USB) [CH340]`). README's "USB VID/PID in
  port list" likewise holds only in the fallback case; normally only the
  chip tag shows.
- **`.sh` scripts are not executable in git** (mode `100644`, verified with
  `git ls-files -s`) and line endings are unpinned (no `.gitattributes`):
  a CRLF shebang breaks under WSL/Linux, while `.bat` wants CRLF.
- **README Layout section is stale three ways** — "tests/ (HexCodec, CRC)"
  vs 10 suites; `tools/` omits `run.ps1` and `build.bat` (both in its own
  quick-start); omits the `ioview_ui` library. The MCU-presets table is
  wrong (Arduino Uno/Nano preset is 9600, not 115200; STM32 range vs a
  single value; 3 of 8 presets omitted), and the CHANGELOG bullet claiming
  presets apply RTS is hollow (no preset sets the field — §7.2).
- **Linux Qt requirements don't match CMake** — README:70-71 lists
  "base + widgets + network + svg + tools"; CMake requires `Test`
  (unlisted) and nothing requires Qt Tools (CI installs `qttools` for no
  consumer). Test is required unconditionally, so `-DIOVIEW_ENABLE_TESTS=OFF`
  still needs Qt Test installed.
- **Smaller one-line mismatches:** TCP server shows a client *count*, not a
  "client list" (README:26); export "TXT/CSV" is a filename, not a format —
  identical bytes either way, and of the rendered 5000-block-capped view;
  TSV log has 4 columns, the guide says 3; the CRC dialog computes
  everything at once (there is no CRC "picker" as the guide claims);
  "pause without data loss" is unqualified — the paused *view* silently
  drops beyond 20,000 pending entries (capture/log are unaffected);
  CLI short forms (`-p/-b/-c/-l/-h/-v`) are undocumented and
  `--baud/--connect` without `--port` are silent no-ops despite the guide's
  bracketed syntax; UDP hostname support never reached USER_GUIDE §4;
  ARCHITECTURE:57 "fully unit-tested" is false for `TextCodec` (0 test hits)
  — and connected to §7.2: `TextCodec` has no behavioral lock at all.
- **CHANGELOG bloat:** `[Unreleased]` is 112 of 151 lines (74%) — a commit
  log, not a changelog; section order Fixed→Added→Changed contradicts the
  Keep-a-Changelog spec it cites; no compare links. (Dates are honest:
  both releases match the first two git commits' date.)

**Script duplication and drift.** Three build entry points
(`build-windows.ps1`, `build.bat`, `build-linux.sh`) mirror pipeline steps
but not capabilities: `build.bat` has no params (Release hardcoded, no
Debug, no skip-tests/deploy, no prefix override), is cwd-dependent
(`-S .`), hardcodes one Qt path and one VS root; `build-linux.sh` accepts
an unvalidated `--config` value; `windeployqt --release` is hardcoded in
both Windows scripts even for Debug builds; the ps1 Qt-version sort is
lexicographic (future `6.10` < `6.9`) and a qmake-only install passes
detection then dies at the deploy step. `fetch-icons.ps1` vs `.sh` is the
most faithful mirror pair, except the ps1 side does not stop on native
`git` failures (PS 5.1 `$ErrorActionPreference` semantics) and proceeds to
copy stale icons and report success, where the `.sh` aborts via
`set -euo pipefail`. The PowerShell header boilerplate is copy-pasted
across 4 scripts (any layout rename must be made in 4 places);
`run.ps1` has two bugs from this: it promises rebuild "when stale or
missing" but only checks missing, and it does not forward a custom
`-BuildDir` to the build it invokes, so it can build one directory and
fail on another. `tools 1/` was verified byte-identical modulo line
endings (7/7 files) — pure copy artifact (§7.2 S10).

**CMake / CI specifics:**
- Version fallbacks in `package-inno.ps1` and `IOViewPro.iss` still say
  `1.0.0` (masked today because the ps1 regex-parses CMakeLists — which
  works by accident: it matches the first three-component `VERSION`).
- **Tags `v1.2.0`/`v1.2.1` (and 14 release candidates) point at commits
  ahead of HEAD** (`HEAD` is an ancestor of `v1.2.1`, verified locally) —
  they do not describe this tree. Reconcile before the next release;
  do not release from this HEAD expecting `v1.2.1` contents.
- `IOVIEW_WARNINGS_AS_ERRORS` is functional but enabled by no script or CI
  step — dead in practice. `qt_standard_project_setup()` duplicates the
  manual `CMAKE_CXX_STANDARD`/AUTOMOC settings; `GNUInstallDirs` is
  included but unused (destinations hardcoded `"."`); `find_package(Qt6 …
  Test)` is duplicated in `tests/CMakeLists.txt`; `HOMEPAGE_URL` is
  `https://example.com/ioviewpro`, shipped into the installer.
- CI runs `pwsh` then spawns `powershell -ExecutionPolicy Bypass` per step
  (double shell), installs unused `qttools`, and its fetch-icons step
  overwrites the committed fallback SVGs in the workspace — so the
  uploaded artifact's icons are **not** the repo's icons. No Linux job,
  no branch filter.
- GOOD/keep (verified true — do not churn): CMake source lists are
  complete with no orphaned files; all numeric architecture claims
  (20,000 entries / 8 MB ring, 50 ms session batch, 80 ms monitor flush,
  5,000-block cap, 1s/2s/5s/10s reconnect ladder, 10 MB log rotation);
  CLI exit codes 0/0/2 as documented; the 18-icon map mirrors 1:1 between
  the `.ps1`/`.sh` fetchers with a committed fallback set; script
  parameters that are real (`-SkipTests/-SkipDeploy/-QtPrefix` etc.).

## 8. Execution plan

Format: `[effort, risk] Task — depends on`. `∥` = parallelizable.

1. [small, low] Delete `tools 1/` from the working tree — depends on: nothing ∥
2. [small, low] S1 pass: delete the 5 dead APIs (§7.2) as a series of commits
   (one method/class per commit), ctest after each — depends on: §3 Phase 0 ∥
3. [small, low] S9 lock: add the missing `Crc` tests (`tst_Crc.cpp:42` TODO),
   run before and after — depends on: nothing ∥
4. [small, medium] Resolve S4 one of two ways (the first is recommended):
   a) remove the `IOVIEW_ENABLE_LIBUSB` option, `IOVIEW_HAVE_LIBUSB`, and every
   promise in README/USER_GUIDE/ARCHITECTURE; b) implement `UsbRawBackend` as a
   feature. Path (b) is a feature task, not a cleanup — depends on: owner's decision
5. [medium, medium] S2: one shared sysfs helper for SerialEnumerator/UsbInfoProvider;
   a shared `finishOpen()` tail for the two platforms in SerialPortBackend — depends on: 2, 3
6. [medium, medium] S5 check: `Q_UNUSED(code/ms)` — either use the value or drop
   the slot parameter per the Qt contract; pin the decision with a test — depends on: 3
7. [large, medium] S8: split `SerialPortBackend.cpp` by platform
   (`SerialPortBackendWin.cpp`/`...Posix.cpp` + a shared header) — the largest
   file and the main source of duplicated tails; then split `ConnectionPanel`
   by responsibility (settings pages) and `MainWindow` (menus/toolbar/status bar) — depends on: 5
8. [medium, low] Run `tools/deslop-check.ps1` in CI in report mode;
   make `cppcheck` a gate with a "no new findings" threshold; evaluate
   clang-tidy/clazy — depends on: 1
9. [medium, low] Prevention: add §6 checks to `deslop-check.ps1` under the
   rule-of-two-repeats; add a documentation integrity check (every path named
   in ARCHITECTURE.md exists) — depends on: 8
10. [small, low] **P0 bugfix (not cleanup):** move `chipLabelFor` outside
    `#ifdef Q_OS_WIN` in `SerialEnumerator.cpp` (it is platform-pure) and add a
    Linux compile to CI so this class of failure is caught; own commit
    (`fix(linux): ...`), verified by an actual Linux link, not only by reading.
    Also guard `readSysLine` to `Q_OS_LINUX`. — depends on: nothing ∥
11. [medium, medium] HexCodec/TextCodec dedup: one scan implementation
    (`validateHex` = `parse().ok`, `hexDigitCount` from the same scan), merge
    `toSpacedHex`/`toHex`, one printable predicate (use `isPrintableAscii`
    inside `toDisplayText` or delete it and the inline copy together) —
    depends on: 3 (test lock first; the HexCodec suite is strong) ∥
12. [medium, medium] Phantom serial parameters (§7.2 S4, §7.4): decide per item
    — implement or remove the UI offer and the doc claim: 1.5 stop bits,
    Mark/Space parity on POSIX, POSIX baud whitelist fallback (surface it or
    fail loudly), POSIX `sendBreak(ms)`, a UI for `timeoutMs`, preset `rts`
    values. Each removal is user-visible behavior = an individual §5 decision.
    — depends on: owner's decision per item
13. [medium, high] Error-surfacing seam fixes (§7.2 S5/S12): `FileLogger`
    write/rotate failures get a signal/counter; reconcile
    `TcpServerBackend::write` with the `AbstractPort` contract (fix code or
    contract — a decision); fix the double error count at the
    `Session::send`/`onPortError` seam. Error/concurrency semantics = §5 red
    flag: tests for both paths first. — depends on: decisions
14. [small, low] Dead UI surface pass (§7.3): delete `MonitorView::isPaused`,
    `IconLoader::apply`, the no-op `onMacroCellChanged` slot+connection, the
    `formatEntry` Hex arm + its `streamOffset` parameter, unused `fallbackFor`
    entries; demote `refreshPorts`/`autoScroll` to private.
    `applyTheme(false)` removal separately (public API, §5). — depends on: Phase 0 ∥
15. [small, low] False-text pass (§7.3): SendPanel placeholder promise,
    `MainWindow.h` transport claim, port-clamp comments (§7.2 S6) — or fix the
    clamp to bound *before* the cast and keep a true comment. — depends on: nothing ∥
16. [medium, medium] Close test holes with independent oracles (§7.3 S9):
    include StatsPanel/UsbPanel/CrcToolDialog in `tst_ui` with real assertions;
    MonitorView Mixed mode; SendPanel macros; TCP/UDP persistence in
    `tst_settings`; strengthen mirror tests (fresh-object macros round-trip,
    first-line header assertion, HexCodec width fallback pin, icon test over
    all 11 used names incl. `calculator`). — depends on: 3 ∥
17. [medium, medium] De-clone the UI (§7.3 S2): one DTR/RTS/BREAK handler
    pattern, a dock-creation helper, shared menu/toolbar `QAction`s (kills the
    drift where shortcuts live only on the menu side), one `setByData` member
    for ConnectionPanel, `FindNext/Prev` parameterization, UsbPanel tree as a
    member, named constants for macro slots (8), the shared greys/green,
    `showMessage` timeout, and StatsPanel's interval+multiplier as a single
    source. — depends on: 14
18. [medium, low] Documentation truth pass (§7.4): fix every MEDIUM drift item
    in README/USER_GUIDE/ARCHITECTURE (overlapped, RX/TX coloring, backend
    recipe, profiles/`settingsVersion`, port-list example incl. the live
    Linux repetition, layout/preset tables, Qt requirements, TSV columns,
    CRC picker, pause qualification, CLI short forms); add `.gitattributes`
    (`*.sh eol=lf`) and the exec bit on `.sh` scripts; cut the CHANGELOG
    `[Unreleased]` into a real release section. — depends on: 4 (libusb decision)
19. [medium, high] CI contract repair (§7.4 HIGH): make the workflow install
    Qt where `build-windows.ps1` looks (explicit `dir:` + `-QtPrefix`, or
    teach the script `QT_ROOT_DIR`) and prove it with a green workflow run;
    drop the double-shell and unused `qttools`; stop overwriting committed
    icons in CI (or document why the artifact differs). Reconcile the
    `v1.2.x` tags vs HEAD before the next release. — depends on: nothing ∥
20. [medium, medium] Script dedup (§7.4): make `build.bat` a thin wrapper over
    `build-windows.ps1` (one source of truth) or document the capability
    matrix honestly; fix `run.ps1` (stale check, forward `-BuildDir`),
    `windeployqt --release` only for Release builds, unchecked `git`
    failures in `fetch-icons.ps1`, unvalidated `--config` in
    `build-linux.sh`. — depends on: 19

Critical path: 3 → 5 → 7 for code cleanup. Steps 10 (P0 Linux link) and 19
(CI contract) are independent, urgent, and should not wait for the cleanup
sequence. Steps 1–3, 10, 14, 15, 19 are parallel and safe.

## 9. Practice sources

- Anaconda, "Deslopping AI, Part 1: Code" (2026-10-15) — 8 pitfalls,
  review against the whole repo, checks over instructions, the AGENTS.md router.
  https://anaconda.com/blog/deslopping-ai-code
- oh-my-openagent `remove-ai-slops` SKILL.md — 10 categories, the deletion
  ladder, behavior lock before edits, the R/F/C/D test ledger with mutation
  proofs, the 250 pure-LOC threshold.
  https://github.com/code-yeongyu/oh-my-openagent/blob/dev/packages/shared-skills/skills/remove-ai-slops/SKILL.md
- CasperEngl `deslop-skill` / `slop-patterns.md` — signal catalog, simplification
  moves, false positives; red flags (public APIs/persistence/protocols/concurrency).
  https://raw.githubusercontent.com/CasperEngl/deslop-skill/main/references/slop-patterns.md
- golovatskygroup `deai-code` — 26 research-backed patterns (GitClear: clones ×4,
  refactoring 24%→9.5%; CMU: +25.1% cyclomatic complexity).
  https://github.com/golovatskygroup/deai-code
- peteromallet `desloppify` — mechanical detectors + LLM review, the
  scan→score→triage→execute→rescan loop, anti-gaming scoring; C++ support via compile_commands.json.
  https://github.com/peteromallet/desloppify
- Yeachan-Heo `ai-slop-cleaner` — 4 passes (dead→duplicates→naming/errors→tests),
  fallback classification, the report contract.
  https://raw.githubusercontent.com/Yeachan-Heo/oh-my-codex/main/skills/ai-slop-cleaner/SKILL.md
- Stop the Slop internal guide (O'Neill, 2025) — commit early/often, one file at
  a time, a 2-prompt-loop limit, reset as a normal tool.
  https://stoptheslop.dev/blog/stop-the-slop-an-internal-guide-for-devs
- Elijah Potter, "Refactoring Slop" (2026-02-20) — foundational understanding of
  the codebase before allowing changes; concrete feedback, never "fix it".
  https://elijahpotter.dev/articles/refactoring_slop
- Qt blog, clang-tidy + clazy in Qt C++ code review — static analysis that understands Qt.
  https://www.qt.io/blog/qt-c-code-review-skill-v3.1-adds-clang-tidy-and-clazy

### Local tooling (2026-12-13)

Present: `cppcheck` (WinLibs). Absent: `clang-tidy`, `clazy`, `desloppify` —
installing clang-tidy/clazy is worthwhile only after plan step 8 (Qt-specific
checks over compile_commands.json; the current code is cppcheck-clean, so
their value is regression prevention).
