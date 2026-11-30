# ASBPP — Adaptive Streaming Budget Per Player

Per-player streaming budget for **open.mp** and **legacy SA-MP 0.3.7** servers.

Every player gets the same stock 0.3.7 client; the server decides how much to
send each of them. A phone on a congested link is quietly moved to a smaller
stream radius and a slower HUD refresh before it starts rubber-banding, and is
moved back up once the link has been healthy for 10 seconds.

```
ping + jitter + observed sync rate  ->  score  ->  tier 0..3
                                                        |
                        stream radius / object Hz / HUD Hz per player
```

No client modification. No launcher. No 0.3.DL. No custom TXD. Only stock RPCs.

## Why

SA-MP sends the same entity stream to a fibre PC and to a phone on 3G. The weak
client drops packets, the server keeps sending, everybody lags. Global stream
distance punishes the good clients; adding objects punishes the bad ones.
Per-player budgets are the missing piece — and they can be enforced entirely
server-side.

## Status

| Part | State |
| --- | --- |
| Decision engine (score, hysteresis, tiers, HUD pacing) | **done, 140 tests green** |
| Config parser + `asbpp.ini` | **done, tested** |
| Pawn include (`pawn/asbpp.inc`) | **done**, compiler check pending (M2) |
| open.mp component adapter | skeleton, needs SDK build + UID (M3) |
| SA-MP plugin adapter | skeleton, needs SDK build (M4) |
| In-game enforcement example | example gamemode present (M5) |
| 100-bot load validation | planned (M6) |

The core is real and tested; the adapters are the thin SDK layer and are marked
as such in code. See `docs/PLAN.md` for the exact remaining checklist.

## Measured (this machine)

```
$ ./scripts/test.sh
bench: 600k samples (1000 players x 600 s sim) in 20.7 ms, 0.03 us/sample
140 checks, 0 failures
```

30 ns per player-sample at 1 Hz means 1000 players cost ~0.03 ms per second of
server time. The budget is not a CPU concern; the objects it removes are.

## Quick start

1. Drop `ASBPP.so` / `ASBPP.dll` into `plugins/` (or `components/` on open.mp).
2. Drop `asbpp.ini` next to the server binary.
3. `#include <asbpp>` and add one line:

```pawn
public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}
```

4. Gate the HUD:

```pawn
public HudTick(playerid)
{
    if (!ASBPP_HUDDue(playerid)) return 0;
    UpdateSpeedo(playerid);
    return 1;
}
```

5. Clamp dynamic object distance:

```pawn
CreateDynamicObject(model, x, y, z, 0.0, 0.0, 0.0, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

Full native list: `docs/API.md`.

## Build

Core + tests, no dependencies:

```bash
./scripts/test.sh
```

Adapters (need the respective SDK):

```bash
cmake -B build -DASBPP_BUILD_OPENMP=ON -DASBPP_OPENMP_SDK=/path/to/omp/sdk
cmake --build build

cmake -B build -DASBPP_BUILD_SAMP=ON -DASBPP_SAMP_SDK=/path/to/samp/plugin-sdk
cmake --build build
```

## How a tier is chosen

| Tier | Radius | Object Hz | HUD Hz |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 | 4 |
| 1 LOW | 100 m | 12 | 6 |
| 2 NORMAL | 150 m | 20 | 10 |
| 3 HIGH | 250 m | 30 | 20 |

- Score = weighted ping, jitter and sync deficit, with a fixed reference rate
  (so lowering a tier cannot mask the overload that caused it).
- Degrade after 3 s above 0.68, recover after 10 s below 0.35, at most one tier
  per 5 s, one step at a time.
- A single 900 ms spike cannot demote anyone (1.5 s smoothing).
- Unknown/disconnected players report NORMAL — never a zeroed budget.

Details and failure modes: `docs/DESIGN.md`.

## Layout

```
include/asbpp/     public engine + config API (no SDK types)
src/core/          scoring, hysteresis, HUD pacing, INI parsing
tests/             deterministic unit tests + micro-benchmark
pawn/asbpp.inc     script-facing API, identical on both stacks
platforms/openmp/  component adapter
platforms/samp/    legacy plugin adapter
examples/          asbpp.ini + example gamemode integration
docs/              DESIGN, PLAN, API, ADRs
```

## Non-goals

Raising engine limits (2048 TextDraws / 256 per player are client-side),
client-side anti-cheat, custom models or HUD art. Stock clients cannot be
patched, so none of that is on the table.

## License

MIT — see `LICENSE`.
