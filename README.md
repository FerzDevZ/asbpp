# ASBPP

Per-player streaming budget for open.mp and SA-MP 0.3.7 servers.

Every player runs the same stock 0.3.7 client, so the server has to decide how
much to send each one. ASBPP scores each connection from ping, jitter and the
rate at which that client actually delivers sync packets, then picks one of four
budgets: stream radius, object update rate, HUD refresh rate.

```
ping + jitter + sync rate  ->  score  ->  tier 0..3  ->  radius / object_hz / hud_hz
```

No client patch, no launcher, no 0.3.DL, no custom TXD. Server-side only.

## Status

| Part | State |
| --- | --- |
| Decision engine + config | built, 140 unit tests green |
| Pawn include | complete, `pawncc` check pending |
| open.mp component (`build/ASBPP.so`) | built against SDK 1.6.7, entry point load-tested |
| SA-MP 0.3.7 plugin | code complete, SDK build pending (M4) |
| In-server enforcement | example gamemode only (M5) |
| 100-bot validation | not started (M6) |

## Install (open.mp)

```bash
./scripts/build-openmp.sh          # writes build/ASBPP.so
cp build/ASBPP.so /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

The server log shows `[ASBPP] loaded, enabled=1, start_tier=normal`.

## Install (SA-MP 0.3.7)

Build the plugin with the SA-MP plugin SDK, drop `ASBPP.so` in `plugins/` and add
it to `server.cfg`. Not build-tested yet; see `docs/PLAN.md` M4.

## Use

One line in the gamemode feeds the sampler:

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}
```

Gate HUD writes:

```pawn
if (!ASBPP_HUDDue(playerid)) return 0;
UpdateSpeedo(playerid);
```

Clamp object distance:

```pawn
CreateDynamicObject(model, x, y, z, 0.0, 0.0, 0.0, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

Full native list: `docs/API.md`. Working example: `examples/gamemode_example.pwn`.

## Tiers

| Tier | Radius | Object Hz | HUD Hz | Client |
| --- | --- | --- | --- | --- |
| 0 | 60 m | 8 | 4 | phone, heavy loss |
| 1 | 100 m | 12 | 6 | average mobile |
| 2 | 150 m | 20 | 10 | default |
| 3 | 250 m | 30 | 20 | PC, low ping |

Score above 0.68 for 3 s drops one tier. Score below 0.35 for 10 s raises one
tier. At most one change per 5 s. All thresholds and rates are in `asbpp.ini`.

## Build and test

```bash
./scripts/test.sh                  # core + 140 tests, no dependencies
./scripts/build-openmp.sh          # component, fetches SDK into .deps/
```

Measured: 600k samples (1000 players, 600 s simulated) in 21 ms, 0.03 us/sample.

## Documents

- `docs/DESIGN.md` - signals, score, state machine, limits, failure modes
- `docs/API.md` - native reference
- `docs/PLAN.md` - milestones and open work
- Indonesian: `README.id.md`, `docs/*.id.md`

## Limits

ASBPP cannot raise engine limits (2048 TextDraws global, 256 per player, 1000
objects). Those are enforced by the client. It can only stop the server from
spending them on players who cannot render them.

## License

MIT, see `LICENSE`.
