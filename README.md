# ASBPP

English | [Bahasa Indonesia](README.id.md)

Per-player streaming budget for open.mp and SA-MP 0.3.7 servers.

## Purpose

All players run the same stock 0.3.7 client, so the server has to decide how
much data each player receives. ASBPP scores the connection of every player from
ping, jitter and the rate at which sync packets actually arrive, then selects one
of four budget tiers that control stream radius, object update rate and HUD
refresh rate.

Everything runs on the server. No client patch, custom launcher, 0.3.DL model or
custom TXD is involved.

## Status

| Part | Status | Evidence |
| --- | --- | --- |
| Decision engine and configuration | built and tested | `./scripts/test.sh` |
| Pawn include | built, compiler check pending | - |
| open.mp component | built and load tested | `./scripts/build-openmp.sh` |
| SA-MP 0.3.7 plugin | code written, unverified | - |
| Gamemode integration | not started | - |
| 100-bot validation | not started | - |

Both commands in the evidence column were run before the last commit and their
output matches this table.

## Requirements

- open.mp 1.6.x, or SA-MP 0.3.7 for the plugin build.
- C++17 compiler to build the component.
- Any 0.3.7 client. No special client is required.

## Install on open.mp

```bash
./scripts/build-openmp.sh          # produces build/ASBPP.so
cp build/ASBPP.so  /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

On startup the server log contains:

```
[ASBPP] loaded, enabled=1, start_tier=normal
```

## Install on SA-MP 0.3.7

Build the plugin with the SA-MP plugin SDK, place `ASBPP.so` in `plugins/` and
register it in `server.cfg`. This build is not tested yet; see `docs/PLAN.md`
milestone M4.

## Usage

The sampler runs from `OnPlayerUpdate`:

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}
```

HUD writes are gated by `ASBPP_HUDDue`:

```pawn
if (!ASBPP_HUDDue(playerid)) return 0;
UpdateSpeedo(playerid);
```

Object distance follows the player's budget:

```pawn
CreateDynamicObject(model, x, y, z, 0.0, 0.0, 0.0, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

The full native list is in `docs/API.md`; a complete integration is in
`examples/gamemode_example.pwn`.

## Tiers

| Tier | Radius | Object Hz | HUD Hz | Client profile |
| --- | --- | --- | --- | --- |
| 0 | 60 m | 8 | 4 | mobile, heavy packet loss |
| 1 | 100 m | 12 | 6 | mobile, average link |
| 2 | 150 m | 20 | 10 | default |
| 3 | 250 m | 30 | 20 | PC, low ping |

A score above 0.68 for 3 seconds lowers the tier by one step. A score below 0.35
for 10 seconds raises it by one step. Changes are limited to one per 5 seconds.
All thresholds and rates are configured in `asbpp.ini`.

## Configuration

`examples/asbpp.ini` documents every key. It covers ping and jitter thresholds,
score weights, dwell times, the change cooldown, and the radius and rates of each
tier. An invalid file is rejected as a whole and the previous values stay in
effect.

## Build and test

```bash
./scripts/test.sh           # core and 140 checks, no dependencies
./scripts/build-openmp.sh   # component; SDK fetched into .deps/
```

Output of the last run:

```
bench: 600k samples (1000 players x 600 s sim) in 21.1 ms, 0.04 us/sample
140 checks, 0 failures
name=ASBPP version=0.1.0 uid=4707178948244537345 supported=1
```

## Documents

| Document | Contents |
| --- | --- |
| `docs/DESIGN.md` | design rationale, signals, scoring, limits, failure modes |
| `docs/API.md` | native reference and usage examples |
| `docs/PLAN.md` | milestones, open work, risks |
| `README.id.md` | Indonesian version of this document |

## Limits

ASBPP cannot raise engine limits: 2048 global TextDraws, 256 per player, and
1000 objects. Those are enforced by the client. It can only prevent the server
from loading a client beyond what that client can render.

## License

MIT. See `LICENSE`.
