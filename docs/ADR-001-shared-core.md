# ADR-001 — One portable core, two thin adapters

**Status:** accepted

## Context

The same behaviour is required on open.mp 1.6.x (C++ components, `IPlayer`,
`SCRIPT_API`) and on legacy SA-MP 0.3.7 (AMX plugin, `amx_Register`, `cell`).
Server owners run both; a single script must not need two code paths.

## Decision

All policy lives in `src/core` (C++17, no SDK headers, no clock, no I/O).
Adapters only translate: pull ping and a packet counter, push a `Sample`,
read back `{tier, radius, hud_hz}`.

## Consequences

- The risky, behavioural part is unit-tested on a laptop with no server at all.
- Adapters stay under ~300 lines and can be replaced (e.g. a future omp-stdlib
  Pawn-only build) without touching policy.
- The core cannot call natives directly; adapters must expose whatever the
  core needs. Accepted: it keeps the boundary explicit.
- A bug that only appears with a real client (packet timings) cannot be caught
  by unit tests; M6 load validation covers it.

## Alternatives rejected

- **Pawn-only implementation.** Would run on both stacks with zero C++, but
  cannot own per-player state efficiently at 1000 players and cannot sample
  without a timer per player.
- **Two independent implementations.** Guaranteed drift in thresholds and
  hysteresis; server owners would see different behaviour for the same client.
