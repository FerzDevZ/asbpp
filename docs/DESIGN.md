# Design

English | [Bahasa Indonesia](DESIGN.id.md)

## Problem

open.mp and SA-MP deliver the same entity stream and the same RPC rate to every
player. A device on a congested link receives the same load as a PC on fibre, the
client cannot render everything, and its sync packets arrive late. A single global
stream radius cannot fix this: lowering it penalises healthy clients, raising it
penalises weak ones. The budget has to be per player and has to change while that
player is online.

## Constraints

| Constraint | Consequence |
| --- | --- |
| Clients are stock 0.3.7 builds | No client modification, no custom RPC, no 0.3.DL, no TXD |
| One codebase for open.mp and SA-MP | Policy in portable C++17, two adapters |
| The server is i386 | Component and plugin are built with `-m32` |
| Objects are global, created once for everyone | The budget is applied as a per-player streamer radius multiplier |
| The streamer has no per-player update rate | Tiers control radius and HUD rate only |
| TextDraw limits (2048 global, 256 per player) are client-side | Only the write rate can be controlled |
| Gameplay must not change | Only volume is throttled, never speed, damage, chat or commands |

## Data flow

```
client (stock 0.3.7)
  |  PlayerSync packets, about 20 per second
  v
Pawn
  |  OnPlayerUpdate  -> ASBPP_OnSyncPacket(playerid, ping)
  |  1 s timer       -> ASBPP_Sample(playerid, ping, loss)
  |                  -> ASBPP_CheckTierChange(playerid)
  |  tier change     -> ASBPP_ApplyStreamerBudget(playerid)
  |  HUD timer       -> ASBPP_HUDDueClass(playerid, class)
  v
engine
  |  score -> hysteresis -> tier -> {radius, hud_hz}
```

## Signals

| Signal | Source | Interpretation |
| --- | --- | --- |
| `ping_ms` | `IPlayer::getPing()` on open.mp, `GetPlayerPing` on SA-MP | Link and device congestion |
| `jitter_ms` | EWMA of the change between consecutive ping samples | Stable slow link versus unstable link |
| `sync_hz` | Sync packets received in the current one-second window | Client falling behind |
| `loss_pct` | Network statistics on open.mp, passed by the script on SA-MP | Loss that ping alone does not show |

Not used: object acknowledgements (not exposed), frame rate (not transmitted),
bandwidth estimates (unreliable at this level).

## Scoring

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)
loss_score   = clamp01(loss_pct / loss_high_pct)

score = (w_ping*ping_score + w_jitter*jitter_score + w_sync*sync_score
         + w_loss*loss_score) / sum(active weights) + client_penalty
```

When loss is unavailable, `w_loss` leaves the denominator instead of counting as
zero, so the remaining signals keep their relative weight.

`reference_sync_hz` is fixed (default 20), not the active tier's target. Using the
target would hide the condition that caused a demotion.

## Tier selection

| Rule | Value | Rationale |
| --- | --- | --- |
| Demotion threshold | score >= 0.68 | Reacts to sustained overload only |
| Promotion threshold | score <= 0.35 | Requires clearly healthy input |
| Demotion dwell | 3 s | One bad second is not a trend |
| Promotion dwell | 10 s | Recovery must be demonstrated |
| Change cooldown | 5 s | The previous change applies before the next is judged |
| Step size | 1 tier | No direct transition between extremes |
| Dead band | 0.35 to 0.68 | Prevents oscillation between two tiers |
| Smoothing | EWMA, tau = 1.5 s | A single spike cannot demote a player |
| Warm-up | 5 s and 5 samples | The first samples are unreliable |
| Rate cap | 6 changes per minute | Bounds flapping on a pathological link |

```
score >= 0.68 for 3 s          score >= 0.68 for 3 s
HIGH --------------------> NORMAL --------------------> LOW
  ^                        |  ^
  |  score <= 0.35 for 10 s|  |  score <= 0.35 for 10 s
  +------------------------+  +------------------------
```

## Tiers

| Tier | Radius | HUD Hz | Multiplier at a 300 m base |
| --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 4 | 0.20 |
| 1 LOW | 100 m | 6 | 0.33 |
| 2 NORMAL | 150 m | 10 | 0.50 |
| 3 HIGH | 250 m | 20 | 0.83 |

Values are defaults, read from `asbpp.ini`. The multiplier is
`radius / streamer.base_radius_m`, clamped to 0.05..1.0.

## HUD classes

| Class | Rate | Typical content |
| --- | --- | --- |
| CRITICAL | 2x tier rate | health, armour, hunger, thirst, stamina |
| NORMAL | 1x tier rate | speedometer, main panels |
| COSMETIC | 0.5x tier rate | GPS, decorative labels |

At tier 0 that gives 8 Hz for vitals and 2 Hz for decoration instead of one rate
that cuts everything. Each class keeps its own pacing clock, so a slow class
never delays a critical one.

## Enforcement points

- Radius: `ASBPP_ApplyStreamerBudget(playerid)` calls
  `Streamer_SetRadiusMultiplier` for object, pickup, checkpoint, race checkpoint,
  map icon, 3D label and actor types. Areas are excluded: they wrap a position,
  not a draw distance.
- HUD: `ASBPP_HUDDueClass(playerid, class)`, one flag per class per player.
- Chat, dialogs, commands, damage and movement are never affected.

## Adapters

| Aspect | open.mp component | SA-MP plugin |
| --- | --- | --- |
| Player identifier | `IPlayer::getID()` | native parameter |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` from the include |
| Packet loss | network statistics | value passed to `ASBPP_Sample` |
| Sync rate | packet counter in `FeedPacket` | packet counter in `n_OnSyncPacket` |
| State lifetime | connect and disconnect events | first packet, dropped after 60 s of silence |
| Native registration | `SCRIPT_API` and `pawn_natives::AmxLoad` | `amx_Register` |

Neither adapter installs a hook: no RakNet interception, no `amx_Register`
trampoline, no per-player timer.

## Failure modes

| Symptom | Cause | Correction |
| --- | --- | --- |
| Everyone drops to MINIMAL after a tick stall | Sync rate measured over a window shorter than one second | Keep one-second windows |
| Tier changes every few seconds | Dwell or cooldown configured as zero | Validation rejects `exit >= enter`; keep the defaults |
| HUD updates once per second | `ASBPP_HUDDue` called from a one-second timer | Call it from the frame timer |
| Radius does not change | `base_radius_m` differs from the radius used at object creation | Set it to the value passed to `Streamer_SetRadius` |
| Script fails to load without the plugin | Optional mode not enabled | Compile with `#define ASBPP_OPTIONAL` |
| A recycled slot keeps the old tier | Disconnect not reported | Call `ASBPP_OnPlayerDisconnect`; the plugin also drops silent slots after 60 s |

## Non-goals

- Raising engine limits. The 2048 and 256 TextDraw caps and the 1000 object cap
  are enforced by the client.
- Per-player object update rate. The streamer has no such API.
- Client-side anti-cheat or launcher attestation.
- Replacing the streamer.

## Verification

- Engine: 169 deterministic checks in `tests/main.cpp`; no SDK, clock or I/O.
- Include: `scripts/pawn-check.sh` compiles `tests/pawn/compile_harness.pwn` with
  pawncc 3.10.11 in default, `ASBPP_OPTIONAL` and `ASBPP_USE_STREAMER` modes.
- Component: built against open.mp-sdk `08cc69a` (server 1.6.7.3218) for x86_64
  and i386; `tests/load_component.cpp` loads the 64-bit library through the ABI.
- Plugin: built as an i386 shared object; not yet loaded on a running server.
