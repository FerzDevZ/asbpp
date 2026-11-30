# ASBPP

English | [Bahasa Indonesia](README.id.md)

Per-player streaming budget for open.mp and SA-MP 0.3.7 servers.

## Purpose

All players run the same stock 0.3.7 client, so the server decides how much each
one receives. ASBPP scores every connection from ping, jitter, packet loss and
the rate at which sync packets actually arrive, then selects one of four budget
tiers. A tier sets the player's stream radius, expressed as a multiplier for the
Incognito streamer, and the HUD refresh rate.

Everything runs on the server. No client patch, custom launcher, 0.3.DL model or
custom TXD is involved.

## Status

| Part | Status | Evidence |
| --- | --- | --- |
| Decision engine and configuration | built and tested | `./scripts/test.sh` (169 checks) |
| Pawn include, all three modes | built and tested | `./scripts/pawn-check.sh` |
| open.mp component, x86_64 | built and load tested | `./scripts/build-openmp.sh` |
| open.mp component, i386 (your build) | built, not executed | `./scripts/build-openmp.sh --32` |
| SA-MP plugin, i386 | built, not loaded on a server | `./scripts/build-samp.sh` |
| Streamer adapter | code complete, not measured in game | milestone M5 |
| In-game and load validation | not started | milestone M6 |

Every row marked built is produced by the command in the evidence column, and
that command runs in CI on each push.

## Requirements

- open.mp 1.6.x (32-bit) or SA-MP 0.3.7.
- Object streaming through the Incognito streamer 2.9.x, if the streamer
  adapter is used.
- g++ with 32-bit support (`g++-multilib` on Debian/Ubuntu) for the i386 build.
- Any 0.3.7 client. No special client is required.

## Install on open.mp (32-bit)

```bash
./scripts/build-openmp.sh --32
cp build/ASBPP.so     /path/to/server/components/
cp examples/asbpp.ini /path/to/server/
```

Start-up log:

```
[ASBPP] loaded, enabled=1, start_tier=normal, base_radius=300
[ASBPP] players=35 minimal=2 low=9 normal=20 high=4        (every 30 s)
```

## Install on SA-MP 0.3.7

```bash
./scripts/build-samp.sh
cp build/ASBPP.so /path/to/server/plugins/
```

Then register the plugin in `server.cfg`. The plugin reads `asbpp.ini` from the
working directory of the server process.

## Usage

Sampler, tier reaction and HUD gate. A complete example is in
`examples/gamemode_example.pwn`.

```pawn
#define ASBPP_USE_STREAMER
#include <streamer>
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

// Static players send few updates; sample once per second as well.
public AsbppTick(playerid)
{
    ASBPP_Sample(playerid, GetPlayerPing(playerid), -1.0);
    ASBPP_CheckTierChange(playerid);
    return 1;
}

public OnASBPPTierChange(playerid, oldtier, newtier)
{
    ASBPP_ApplyStreamerBudget(playerid);
    return 1;
}

public HudTick(playerid)
{
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_CRITICAL)) DrawVitals(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_NORMAL))   DrawSpeedo(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC)) DrawGps(playerid);
    return 1;
}
```

If the plugin may be absent, compile with `#define ASBPP_OPTIONAL`: every native
becomes a stock returning tier 3 and a large radius, so the script still loads.

Full native list: `docs/API.md`.

## Tiers

| Tier | Radius | HUD Hz | Client profile |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 4 | mobile, heavy loss |
| 1 LOW | 100 m | 6 | mobile, average link |
| 2 NORMAL | 150 m | 10 | default |
| 3 HIGH | 250 m | 20 | PC, low ping |

A score above 0.68 for 3 seconds lowers the tier by one step; below 0.35 for 10
seconds raises it. At most one change per 5 seconds, six per minute, and none
during the first 5 seconds after connect.

There is no per-player object update rate: the streamer exposes a radius
multiplier, and that is what a tier controls.

## Configuration

`examples/asbpp.ini` documents every key: signal thresholds and weights, dwell
times, warm-up, the change cap, per-tier radius and HUD rate, and the base radius
the streamer uses. An invalid file is rejected as a whole and the previous values
stay in effect.

## Build and test

```bash
./scripts/test.sh              # core and 169 checks
./scripts/build-openmp.sh      # x86_64 component + ABI load test
./scripts/build-openmp.sh --32 # i386 component (not executed here)
./scripts/build-samp.sh        # i386 plugin
./scripts/pawn-check.sh        # include in default, optional and streamer modes
```

## Documents

| Document | Contents |
| --- | --- |
| `docs/DESIGN.md` | signals, scoring, tier rules, limits, failure modes |
| `docs/API.md` | native reference and integration |
| `docs/PLAN.md` | milestones, open work, risks |
| `README.id.md` | Indonesian version of this document |

## Limits

ASBPP cannot raise engine limits: 2048 global TextDraws, 256 per player, and 1000
objects. Those are enforced by the client. It can only stop the server from
loading a client beyond what that client can render.

## License

MIT. See `LICENSE`.
