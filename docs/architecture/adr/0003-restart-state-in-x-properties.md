# ADR 0003: Keep restart state in X properties

## Status

Accepted.

## Context

A restart (`quit` with argument 1, or `SIGHUP`) replaces the dwm process
with `execvp()`. Before this decision only the tags of each window survived;
after a restart every window came back on the selected monitor, tiled, in
`XQueryTree` order, and every monitor showed tag 1.

## Decision

- Each window gets the property `_DWM_TAGS` with 4 values: tags, monitor
  number, floating state and list position (`savestate()`).
- The root window gets `_DWM_MONS` with the selected monitor, the focused
  window and 7 values per monitor (`MONFIELDS`): both tagsets, both layouts,
  `mfact` as raw float bits, `nmaster` and `showbar` (`savemons()`).
- `savemons()` runs in `main()` after the event loop ends, not in the
  `SIGHUP` handler, because Xlib calls in a signal handler deadlock.
- `restoremons()` ignores a `_DWM_MONS` property whose length does not match
  the current build.

## Consequences

- The X server keeps the state, so no file on disk is needed.
- The state survives only while the X server runs; a new X session starts clean.
- A build with a different `MONFIELDS` value ignores the old property
  instead of reading wrong data.

## Evidence

- Commit `ae698b4` ("feat: restore monitors, tags, order and layouts across a restart").
- Commit `f158be3` ("refactor: drop four of the eleven longs saved per monitor").
- Commit `7665ee9` ("fix: ignore a saved monitor state whose length does not match").
- `savestate()`, `savemons()`, `restorestate()`, `restoremons()` and `main()` in [dwm.c](../../../dwm.c).
