# dwm fork: architecture

This document describes the architecture of this dwm fork in the arc42 layout.
It covers the local changes on top of suckless dwm 6.8. For the upstream window
manager behaviour, read [dwm.1](../../dwm.1).

## 1 Introduction and goals

dwm is a tiling X11 window manager written in C. This fork runs on one Linux
workstation and adds these functions to upstream dwm:

- a status bar that shows colour, fold (hover) and click markers from
  [dwmblocks](https://github.com/maciejszulia/dwmblocks);
- per-block mouse clicks on the status text, sent back to `dwmblocks` as queued
  real-time signals;
- 18 tags and arrow-key bindings for monitors, columns and tags;
- window, tag and layout state that survives a dwm restart;
- X11 pointer barriers that keep the pointer on the selected monitor.

Quality goals, in priority order:

1. The fork builds from a clean checkout with the tracked `config.h` and with
   `config.def.h` (see [tests/build-default.sh](../../tests/build-default.sh)).
2. A restart keeps the desktop layout (tags, monitors, layouts, window order).
3. A status-bar click reaches the block under the cursor, and only that block.

## 2 Constraints

| Constraint | Evidence |
|---|---|
| C99 with `-pedantic -Wall`, built by `make`. | [config.mk](../../config.mk) |
| Libraries: Xlib, Xft, Fontconfig, FreeType, Xinerama, Xfixes, Xi. | `LIBS` in [config.mk](../../config.mk) |
| Configuration is compiled in: `config.h` is a C header, not a runtime file. | [Makefile](../../Makefile) |
| Click routing uses Linux `/proc/<pid>/comm` and the `pidof` command. | `sigstatusbar()` in [dwm.c](../../dwm.c) |
| Pointer barriers need XFixes 5 and XInput 2.3; without them dwm runs without barriers. | `setupbarriers()` in [dwm.c](../../dwm.c) |
| Upstream MIT/X Consortium licence and author notices stay in place. | [LICENSE](../../LICENSE) |

## 3 Context and scope

dwm is the X client that manages all other top-level windows. It reads the
status text from the `WM_NAME` property of the root window. `dwmblocks` writes
that property. dwm sends status-bar clicks back to `dwmblocks` as signals.
Key bindings start external programs (`st`, `dmenu_run`, `clipmenu`, `pactl`
and local helpers).

```mermaid
%%{init: {"flowchart": {"curve": "stepAfter"}, "themeVariables": {"fontFamily": "Helvetica, Arial, sans-serif"}}}%%
flowchart LR
    U["User (keyboard, mouse)"] --> X["X server (Xorg)"]
    X -->|"events"| D["dwm"]
    D -->|"draws bars, moves windows"| X
    B["dwmblocks"] -->|"XStoreName on root WM_NAME"| X
    D -->|"sigqueue SIGRTMIN+n, button in sival_int"| B
    D -->|"spawn() via execvp"| P["External programs (st, dmenu_run, clipmenu, pactl)"]
    P -->|"map windows"| X
```

Out of scope: the status producers (in `dwmblocks` and `dwm-bar-scripts`), the
terminal (`st`), and the X session start-up (`.xinitrc`).

## 4 Solution strategy

- Keep the upstream single-file design: all window-manager logic stays in
  [dwm.c](../../dwm.c); drawing stays in [drw.c](../../drw.c).
- Track the local `config.h` in git, so the build uses the workstation
  bindings ([ADR 0001](adr/0001-track-local-config-h.md)).
- Encode colour, signal and fold markers as control bytes inside the status
  text, so `dwmblocks` and dwm need no extra channel besides `WM_NAME` and
  signals ([ADR 0002](adr/0002-per-block-clicks-via-queued-realtime-signals.md)).
- Store restart state in X window properties, because the X server keeps
  them while dwm calls `execvp()` on itself
  ([ADR 0003](adr/0003-restart-state-in-x-properties.md)).
- Fence the pointer with XFixes barriers instead of warping it back
  ([ADR 0004](adr/0004-pointer-barriers-instead-of-warping.md)).

## 5 Building block view

| Block | File | Responsibility |
|---|---|---|
| Event loop and window management | [dwm.c](../../dwm.c) | `run()` reads X events and calls the handler for each event type; layouts, tags, monitors. |
| Status bar | [dwm.c](../../dwm.c) | `updatestatus()`, `setstext()`, `statuswidth()`, `statussignal()` and the bar drawing code parse and draw the status text. |
| Click routing | [dwm.c](../../dwm.c) | `sigstatusbar()` finds the `dwmblocks` process and calls `sigqueue()`. |
| Restart state | [dwm.c](../../dwm.c) | `savestate()`, `savemons()`, `restorestate()`, `restoremons()` with the atoms `_DWM_TAGS` and `_DWM_MONS`. |
| Pointer barriers | [dwm.c](../../dwm.c) | `setupbarriers()`, `updatebarriers()` and the XInput barrier-hit handler. |
| Drawing | [drw.c](../../drw.c), [drw.h](../../drw.h) | Xft fonts, colour schemes, text rendering. |
| Utilities | [util.c](../../util.c), [util.h](../../util.h) | `die()`, `ecalloc()`. |
| Configuration | [config.h](../../config.h), [config.def.h](../../config.def.h) | Fonts, colours, tags, rules, keys, buttons, `STATUSBAR "dwmblocks"`. |
| Build check | [tests/build-default.sh](../../tests/build-default.sh), [.github/workflows/ci.yml](../../.github/workflows/ci.yml) | Builds with `config.h` and with `config.def.h`. |
| Test client | [transient.c](../../transient.c) | Upstream helper that opens a transient window; not part of the `dwm` binary. |

```mermaid
%%{init: {"flowchart": {"curve": "stepAfter"}, "themeVariables": {"fontFamily": "Helvetica, Arial, sans-serif"}}}%%
flowchart TB
    CFG["config.h"] --> MAIN["dwm.c: main() and run()"]
    MAIN --> WM["Window management (layouts, tags, monitors)"]
    MAIN --> BAR["Status bar (setstext, statussignal)"]
    MAIN --> RS["Restart state (_DWM_TAGS, _DWM_MONS)"]
    MAIN --> PB["Pointer barriers (XFixes, XInput 2)"]
    BAR --> CR["Click routing (sigstatusbar)"]
    BAR --> DRW["drw.c: drawing"]
    WM --> DRW
    WM --> UT["util.c"]
```

## 6 Runtime view

### Status-bar click

The status text contains a signal byte before and after each clickable block.
Bytes `1` to `5` select a colour scheme (`SchemeNorm` to `SchemeCaut`); bytes
above the number of colour schemes and below `0x1f` are signal markers
(`ISSTATUSSIG` in [dwm.c](../../dwm.c)). The byte `0x1f` (`STATUSSEP`) separates
the hover-only part from the always-visible part.

```mermaid
%%{init: {"sequence": {"rightAngles": true}, "themeVariables": {"fontFamily": "Helvetica, Arial, sans-serif"}}}%%
sequenceDiagram
    participant U as User
    participant X as X server
    participant D as dwm
    participant B as dwmblocks
    U->>X: Button press on the status text
    X->>D: ButtonPress event
    D->>D: statussignal(x) finds the signal byte of the block under the cursor
    D->>D: sigstatusbar() checks the cached pid in /proc/pid/comm, else runs pidof -s dwmblocks
    D->>B: sigqueue(pid, SIGRTMIN + signal, button)
    B->>B: run the block command with BUTTON set
    B->>X: XStoreName(root, new status text)
    X->>D: PropertyNotify on root WM_NAME
    D->>D: updatestatus() and drawbars()
```

### Restart

`Mod4+Ctrl+Shift+q` (`quit` with argument 1) or `SIGHUP` sets `restart = 1`.
After `run()` returns, `main()` calls `savemons()` and then `execvp(argv[0], argv)`.
The new process runs `scan()` with `restoring = 1`, reads `_DWM_TAGS` on each
window and then calls `restoremons()`. `savemons()` runs in `main()`, not in the
signal handler, because Xlib calls inside a signal handler can deadlock (comment
in `main()`).

## 7 Deployment view

`make` builds one binary, `dwm`. `make install` copies it to
`${PREFIX}/bin` and the manual page to `${MANPREFIX}/man1`; the default
`PREFIX` is `/usr/local` ([config.mk](../../config.mk)). An X session starts the
binary, for example with `exec dwm` in `.xinitrc` ([README.md](../../README.md)).
GitHub Actions builds both configurations on `ubuntu-latest` for pushes to
`master` and for pull requests ([ci.yml](../../.github/workflows/ci.yml)).

## 8 Crosscutting concepts

- **Status-text protocol.** Control bytes inside `WM_NAME` carry colour,
  click and fold information; dwm reserves no width for them (`statuswidth()`).
- **Signals.** `SIGCHLD` is ignored with `SA_NOCLDWAIT`, so children do not
  become zombies. `SIGHUP` restarts dwm; `SIGTERM` quits it (`setup()`).
- **Defensive state reading.** `restoremons()` ignores a saved `_DWM_MONS`
  property whose length does not match the current build (commit `7665ee9`).
- **No fork per click.** `sigstatusbar()` caches the `dwmblocks` pid and checks
  it against `/proc/<pid>/comm`, so a wheel tick does not start `pidof` and a
  recycled pid does not get the signal (commit `c82019a`).

## 9 Architecture decisions

- [ADR 0001: Track the local config.h in git](adr/0001-track-local-config-h.md)
- [ADR 0002: Per-block clicks via queued real-time signals](adr/0002-per-block-clicks-via-queued-realtime-signals.md)
- [ADR 0003: Keep restart state in X properties](adr/0003-restart-state-in-x-properties.md)
- [ADR 0004: Pointer barriers instead of warping](adr/0004-pointer-barriers-instead-of-warping.md)

## 10 Quality requirements

| Quality | Scenario | Check |
|---|---|---|
| Buildability | A push to `master` builds with `config.h` and with `config.def.h`. | [ci.yml](../../.github/workflows/ci.yml), [tests/build-default.sh](../../tests/build-default.sh) |
| Restart continuity | After a restart, each window keeps its tags, monitor and floating state. | Manual check in a live X session; no automated test. |
| Click accuracy | A click selects the block that is drawn under the cursor, in folded and in hover state. | Manual check; no automated test. |

## 11 Risks and technical debt

- No automated test covers runtime behaviour. The CI only compiles the code;
  [README.md](../../README.md) states that a build does not verify a live X session.
- `config.h` starts workstation helpers from paths under the home directory.
  Another machine needs its own `config.h` ([README.md](../../README.md)).
- The hover state uses one global status buffer, so hovering on one monitor
  also expands the status on the other monitors (`ponytail:` comment in the
  bar drawing code of [dwm.c](../../dwm.c)).
- Click routing depends on Linux `/proc` and `pidof`; it does not work on
  systems without them.

### Open questions

- None.

## 12 Glossary

| Term | Meaning |
|---|---|
| Tag | A label that groups windows; dwm shows the windows of the selected tags. This fork has 18 tags. |
| Block | One segment of the status text, produced by one `dwmblocks` command. |
| Signal byte | A control byte in the status text that marks a clickable block and names its signal number. |
| `STATUSSEP` | The byte `0x1f`; the text before it is shown only while the pointer is over the status. |
| Pointer barrier | An XFixes object that stops the pointer at a monitor edge. |
| `_DWM_TAGS`, `_DWM_MONS` | X properties that hold per-window and per-monitor restart state. |
