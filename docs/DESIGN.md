# Design

## Problem

open.mp and SA-MP send every player the same entity stream and the same RPC
rate. A phone on a congested link and a PC on fibre get identical load. The
server keeps sending objects the weak client cannot render, and the client
drops sync packets.

Global stream distance punishes good clients. Adding objects punishes weak ones.
The budget has to be per player and must change while the player is online.

```
CLIENT   stock SA-MP 0.3.7 (PC launcher / Android) - unchanged
   |        PlayerSync packets (~20/s)
   v
PAWN     OnPlayerUpdate -> ASBPP_OnSyncPacket(id, ping)
         HUD timer      -> if (ASBPP_HUDDue(id)) draw()
         objects        -> ASBPP_EffectiveDistance(id, distance)
   |        1 sample per packet
   v
CORE     score -> hysteresis -> tier -> {radius, object_hz, hud_hz}
```

## Constraints

| Constraint | Effect |
| --- | --- |
| Clients are stock 0.3.7 | No client mods, no custom RPCs, no 0.3.DL, no TXD |
| One script tree for open.mp and SA-MP | Portable C++ core, two thin adapters |
| 2048/256 TextDraw cap is client-side | Pacing only; the cap cannot be raised |
| No bandwidth metric | Use ping, jitter and observed sync rate |
| Gameplay must stay fair | Only volumes are throttled, never speed, damage or chat |

## Signals

| Signal | Source | Meaning |
| --- | --- | --- |
| `ping_ms` | server-side ping (open.mp) or `GetPlayerPing` (Pawn) | Link and device congestion |
| `jitter_ms` | EWMA of ping change | Separates "slow but stable" from "spiky" |
| `sync_hz` | sync packets received per second | Client falling behind: dropped frames, heat, CPU |

Not used: object ACKs (not exposed), FPS (not sent), bandwidth estimates
(unreliable). Three signals support a four-tier policy; more cannot be verified.

## Score

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)

score = (w_ping*ping_score + w_jitter*jitter_score + w_sync*sync_score) / sum(w)
        + client_penalty
```

`reference_sync_hz` is fixed at 20, not the current tier's target. Using the
target would hide the overload: lowering the tier lowers the target, which
lowers the measured deficit.

## State machine

```
score >= 0.68 for 3 s      score >= 0.68 for 3 s
HIGH -----------------> NORMAL -----------------> LOW
  ^                       |  ^
  | score <= 0.35 for 10 s|  | score <= 0.35 for 10 s
  +-----------------------+  +------------------
              one step per change, at least 5 s apart
```

| Rule | Reason |
| --- | --- |
| One tier per change | No HIGH to MINIMAL jumps |
| Dead band 0.35..0.68 | Stops flapping between two tiers |
| Degrade 3 s, recover 10 s | A bad second is believable; a good second is not |
| Cooldown 5 s | One change applies before the next is judged |
| EWMA tau 1.5 s | A single 900 ms spike cannot demote a player |
| Floor/ceiling no-op | No repeated work at tier 0 or 3 |
| First window baselines | Startup is not a measurement |

## Tiers

| Tier | Radius | Object Hz | HUD Hz |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 | 4 |
| 1 LOW | 100 m | 12 | 6 |
| 2 NORMAL | 150 m | 20 | 10 |
| 3 HIGH | 250 m | 30 | 20 |

Defaults only; every value is read from `asbpp.ini`.

## What the script does with the result

- Objects: `ASBPP_EffectiveDistance(playerid, base)` clamps the distance of each
  dynamic object to the player's budget.
- HUD: `ASBPP_HUDDue(playerid)` returns true at most `hud_hz` times per second.
  Wrap every TextDraw write in it.
- Nothing else. Chat, dialogs, commands, damage and movement are never
  throttled.

## Platform adapters

| | open.mp component | SA-MP plugin |
| --- | --- | --- |
| Player id | `IPlayer::getID()` | native parameter |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` from the include |
| Sync rate | packet counter in `FeedPacket` | packet counter in `n_OnSyncPacket` |
| State lifetime | connect/disconnect events | created on first packet |
| Natives | `SCRIPT_API` + `pawn_natives::AmxLoad` | `amx_Register` |

No hooks: no RakNet, no `amx_Register` interception, no timer per player. This
keeps the plugin compatible with other plugins and with every stock client
version. The cost is one required line in `OnPlayerUpdate`.

State is kept in a `std::unordered_map` keyed by player id. A player extension
would be marginally cheaper but adds a UID and a lifecycle surface for no
measurable gain at 1000 players.

## Failure modes

| Symptom | Cause | Fix |
| --- | --- | --- |
| Everyone drops to MINIMAL after a tick hiccup | Sync rate measured over a window shorter than 1 s | Keep 1 s windows; the adapter only extrapolates inside a window |
| Tier changes every few seconds | Dwell or cooldown set to 0 | Config validation rejects `exit >= enter` |
| HUD updates once per second | `ASBPP_HUDDue` called from a 1 s timer while `hud_hz` is 10 | Call it from the frame timer |
| Objects still pop at the old radius | Streamer keeps its own global distance | Feed `ASBPP_EffectiveDistance` into the streamer |
| Pawn error 19 on start | Native not found | Install `ASBPP.so` in `components/` (open.mp) or `plugins/` (SA-MP) |

## Non-goals

- Raising engine limits. 2048 global / 256 per-player TextDraws and 1000 objects
  are client limits.
- Client-side anti-cheat or launcher attestation. Clients are stock.
- Replacing the streamer. ASBPP supplies a budget; a native C++ streamer that
  consumes it directly is a separate project.
- Voice, custom models, custom HUD art.

## Verification

- `src/core` has no SDK, clock or I/O: 140 deterministic checks in `tests/main.cpp`.
- Component: builds against open.mp-sdk 08cc69a with `-Wall -Wextra`, and
  `tests/load_component.cpp` dlopens the .so, calls `ComponentEntryPoint` and
  reads name/version/UID the same way the server does.
- Plugin and in-server behaviour: manual checklist per milestone in `PLAN.md`.
