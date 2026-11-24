# ADR 0001: Track the local config.h in git

## Status

Accepted.

## Context

Upstream dwm ships `config.def.h` and expects each user to keep a private
`config.h`; the [Makefile](../../../Makefile) copies `config.def.h` to
`config.h` only when `config.h` is absent. This fork carries workstation key
bindings, fonts, colour schemes, 18 tags and the `STATUSBAR` name that the
status-click code needs.

## Decision

Track `config.h` in git. Keep `config.def.h` as a simpler, buildable template.

## Consequences

- `make` on a fresh clone builds the workstation configuration.
- `config.h` contains machine-specific commands and paths; another machine
  must review it before `make install` ([README.md](../../../README.md)).
- Changes to `config.def.h` do not reach `config.h` automatically, so the
  template build needs its own check: [tests/build-default.sh](../../../tests/build-default.sh)
  builds a temporary copy with `config.def.h`.

## Evidence

- Commit `fd31bcd` ("chore: track local config and applied patches (restartsig, statuscmd)").
- Commit `399e9fd` ("fix: build the default configuration and document the local fork").
- [config.h](../../../config.h), [config.def.h](../../../config.def.h), [tests/build-default.sh](../../../tests/build-default.sh).
