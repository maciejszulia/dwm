# ADR 0004: Pointer barriers instead of warping

## Status

Accepted. Supersedes the warping approach from commit `736da6e`.

## Context

Commit `736da6e` kept the pointer on the selected monitor by warping it back
in the `enternotify` and `motionnotify` handlers. The pointer visibly entered
the other monitor before it moved back, and it escaped when a client held a
pointer grab.

## Decision

- Use XFixes pointer barriers around each monitor. The X server enforces
  them, also during client grabs.
- Holding `MODKEY` lets the pointer through: dwm listens for
  `XI_BarrierHit` (XInput 2.3) and calls `XIBarrierReleasePointer()`.
- Skip barriers on the screen border, where the root window already stops
  the pointer.
- Create barriers that block both directions (`directions = 0`), because
  directional masks let diagonal motion through on shared edges.
- Without XFixes 5 or XInput 2.3, set up no barriers and keep running.

## Consequences

- No visible jump at monitor edges.
- `config.mk` links `-lXfixes -lXi`.
- On X servers without the required extension versions the pointer is not
  fenced.

## Evidence

- Commit `a95fdfc` ("feat: fence the pointer with X11 barriers instead of warping it back").
- Commit `2275a5a` ("fix: block the barriers in both directions, diagonals leaked through").
- Commit `3c89bf6` ("fix: harden the pointer barriers").
- `setupbarriers()` and `updatebarriers()` in [dwm.c](../../../dwm.c); `LIBS` in [config.mk](../../../config.mk).
