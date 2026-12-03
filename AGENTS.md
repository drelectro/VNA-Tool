# Working on VNA Tool

Conventions and hard-won facts for anyone (human or agent) changing this code.
The sibling project `D:\Development\MT8870A Tool` uses the same conventions; the
SCPI layer here was written fresh for this instrument rather than copied, because
the two instruments' protocols have little in common.

## Sources of truth, in order

1. **The instrument.** `docs/DEVICE_NOTES.md` records what it actually does.
2. The vendor manuals in `Documentation/`. They are incomplete and wrong in places
   (the points limit, the meaning of `RUN?`, a third of the command set missing).
3. The simulator, which must never be more permissive than the instrument. When
   the instrument turns out to differ, change `Sim/SimVna` in the same commit and
   add a bench check.

Never invent a command. `Scpi/ScpiCommandCatalog.cpp` tags each one with where the
knowledge came from; keep that honest.

## Instrument facts that shape the code

- **A successful set command sends nothing; a failed one sends an error token.**
  `ScpiSession` therefore sends every command followed by `*OPC?` and reads up to
  its `1`. Do not remove this: a late error line would be read as the reply to the
  next query and every reply after it would be off by one.
- There is no `SYST:ERR?`. Errors are text tokens (`GATEWAY_*`, `NO_DATA`,
  `GROUP_NOT_READY`); `ScpiParse::isErrorToken` recognises them by shape.
- Values are rejected, not clamped, so every setter reads the value back and the UI
  shows what was read.
- Each command costs 30–90 ms. Count commands in anything that runs per sweep.
- A reply can be much later than that while a slow sweep is running. Setting
  timeouts follow the sweep time (`VnaDevice::settingTimeoutMs`), and after any
  timeout `ScpiSession` resynchronises on `*IDN?` and discards what arrives
  before its reply. Never recover from a timeout by just draining input: the
  late reply would be read as the answer to the next query.
- Sweeps are fetched as binary sweep groups (`VNA:TRAC:GROups:DATA?`), which give
  all four S-parameters of one sweep. This works only up to 2048 points; above
  that `VnaDevice` falls back to four text queries.
- After a failed group the instrument serves the previous group's block again.
  `VnaDevice` checks the group id so stale data is never shown as a new sweep.
- Connecting must not change anything on the instrument. `*RST`, state load and
  calibration load are sent only when the operator asks. The one standing
  exception is "Take over sweeping", which the operator switches on: it pauses
  the tablet's sweep on connect and restarts it on disconnect. A stimulus preset
  chosen in the Stimulus panel while disconnected is likewise the operator
  asking: it is sent once on the next connection and then forgotten.
- With the tablet sweeping, a sweep group waits out the sweep in progress and
  records the next, so only every second sweep arrives. Take-over
  (`VNA:ACQ:STOP`) makes each group one on-demand sweep.

## Architecture rules

- Nothing in `Scpi/`, `Instrument/`, `Sim/`, `Dsp/`, `Data/` or `Utils/` may include
  a header from `UI/`. `vna_core` does not link Qt Widgets, which is what keeps
  `VnaBench` headless.
- All I/O happens on the `ScpiSession` worker thread. `VnaDevice` and everything
  above it live on the main thread and never block.
- Replies are matched to what asked for them by tag, never by position.
- Processing is pure functions (`Dsp/`, `Data/TracePipeline`) so the bench can run
  them. `TraceModel` owns state; widgets only read results and call model methods.
- After changing a `Workspace` through `TraceModel::edit()`, call `changed()` for a
  setting or `notifyStructureChanged()` when a panel needs to rebuild.

## Code style

C++20, `#pragma once`, one class per header with its `.cpp` beside it. Members
`_camelCase`, classes `PascalCase`, methods `camelCase`, slots `onXxx`, constants
`kCamelCase`, `enum class` with an explicit underlying type. No project namespace;
free-function namespaces such as `ScpiParse::`. New-style `connect`. Four-space
indent. The build is warning-clean at `/W4` and stays that way.

Each class opens with a comment giving its purpose, its threading contract and the
reasons behind non-obvious decisions. Comments explain why, not what.

## Before finishing a change

```
cmake --build --preset x64-Debug
out\build\x64-Debug\Debug\VnaBench.exe
out\build\x64-Debug\Debug\VNA_Tool.exe --sim
```

For anything touching `Scpi/` or `Instrument/`, also run
`VnaBench --device <host:port>` against the instrument if it is reachable.

A window image can be captured without a person at the keyboard:

```
VNA_Tool --sim --workspace layout.vnaws --show-dock Markers --snapshot out.png
```

## Build gotcha

An incremental build has once left an object file compiled against an old
header: after adding members to `VnaDevice` and `MainWindow`, the app died at
startup with an access violation at address 0, while the bench (a separate
target) passed. `cmake --build --preset x64-Debug --clean-first` fixed it. If a
build crashes at startup straight after a header change, clean-build before
looking for a bug.

## Qt gotchas met so far

- Populating a combo or spin box fires its change signal. Panels guard with a
  `_refreshing` flag or `QSignalBlocker`, or use `activated` (user-only).
- A control being typed into must not be overwritten by a refresh. `EngEdit`
  handles this itself; spin boxes are skipped while they have focus.
- `resizeDocks()` only works after the window has been laid out, hence
  `QTimer::singleShot(0, ...)`.
- Every dock and toolbar needs an `objectName`, or `saveState()` cannot restore it.
- Qt builds the tab bar of tabbed docks itself and elides the names to fit.
  `MainWindow::showFullDockTabNames()` turns that off, which makes the dock area
  at least as wide as its tabs: a new dock in the right-hand group widens it.
- A newly linked Qt module must be added to `_wdqt_modules` in `CMakeLists.txt`, or
  windeployqt will not re-run and the exe will fail to start.
