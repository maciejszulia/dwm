# ADR 0002: Per-block clicks via queued real-time signals

## Status

Accepted.

## Context

Clicks on the status text were global: one binding per mouse button,
independent of the block under the cursor. The status text can be folded
(the part before `0x1f` shows only on hover), so the click position must be
mapped against the text that is drawn at that moment.

## Decision

- `dwmblocks` puts the block's signal number as a byte before and after the
  block text. dwm treats bytes above the number of colour schemes and below
  `0x1f` as signal markers (`ISSTATUSSIG`).
- `statussignal(x)` walks the currently displayed text (`stext`) and returns
  the signal of the block under the cursor.
- `sigstatusbar()` sends `SIGRTMIN + signal` with `sigqueue()`; the mouse
  button number travels in `sival_int`.
- `sigstatusbar()` caches the `dwmblocks` pid and checks
  `/proc/<pid>/comm` before it reuses the pid; it calls `pidof -s dwmblocks`
  only when the cache is empty or stale.

## Consequences

- Each block can react to buttons 1 to 9 (buttons table in [config.h](../../../config.h)).
- dwm and `dwmblocks` must agree on the byte encoding; the two repositories
  change together.
- Click routing depends on Linux `/proc` and `pidof`.

## Evidence

- Commit `9b77e04` ("feat: add per-block status clicks").
- Commit `c82019a` ("fix: stop forking pidof on every status bar click").
- Commit `44dbc68` ("buttonpress: fix status text click area mismatch").
- [docs/orders/2026-08-20-statuscmd-per-block-clicks.md](../../orders/2026-08-20-statuscmd-per-block-clicks.md).
- `statussignal()` and `sigstatusbar()` in [dwm.c](../../../dwm.c).
