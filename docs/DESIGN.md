# Design

English | [Bahasa Indonesia](DESIGN.id.md)

## Problem

open.mp and SA-MP deliver the same entity stream and the same RPC rate to every
player. A device on a congested link receives the same load as a PC on fibre, the
client cannot render or acknowledge everything, and its sync packets start
arriving late or not at all. A single global stream distance cannot address this:
lowering it penalises healthy clients, raising it penalises weak ones. The budget
has to be per player, and it has to change while that player is online.

## Scope and constraints

| Constraint | Consequence |
| --- | --- |
| Clients are stock 0.3.7 builds | No client modification, no custom RPC, no 0.3.DL, no TXD |
| One codebase for open.mp and SA-MP | Policy in portable C++17, two adapters |
| TextDraw limits (2048 global, 256 per player) are client-side | Only the write rate can be controlled |
| No bandwidth or frame-rate telemetry from the client | Score uses ping, jitter and observed sync rate |
| Gameplay must not change | Only volume is throttled, never speed, damage, chat or commands |

## Data flow

```
client (stock 0.3.7)
  |  PlayerSync packets, about 20 per second
  v
Pawn
  |  OnPlayerUpdate -> ASBPP_OnSyncPacket(playerid, ping)
  |  HUD timer      -> ASBPP_HUDDue(playerid)
  |  object create  -> ASBPP_EffectiveDistance(playerid, distance)
  v
engine
  |  score -> hysteresis -> tier -> {radius, object_hz, hud_hz}
```

## Signals

| Signal | Source | Interpretation |
| --- | --- | --- |
| `ping_ms` | `IPlayer::getPing()` on open.mp, `GetPlayerPing` on SA-MP | Link and device congestion |
| `jitter_ms` | EWMA of the change between consecutive ping samples | Separates a stable slow link from an unstable one |
| `sync_hz` | Sync packets received in the current one-second window | Client falling behind: dropped frames, thermal throttling, CPU load |

Values not used: object acknowledgements (not exposed to the server), frame rate
(not transmitted), bandwidth estimates (unreliable at this level). These three
signals are sufficient for a four-tier policy; additional inputs could not be
verified against a stock client.

## Scoring

Each input is normalised to 0..1, then combined:

```
ping_score   = clamp01((ping - ping_low) / (ping_high - ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 - sync_hz / reference_sync_hz)

score = (w_ping * ping_score + w_jitter * jitter_score + w_sync * sync_score) / sum(w)
        + client_penalty
```

`reference_sync_hz` is a fixed value (default 20) and is not the target of the
active tier. Using the active tier target would hide the condition that caused a
demotion: the tier drops, the target drops, and the measured deficit disappears.

## Tier selection

| Rule | Value | Rationale |
| --- | --- | --- |
| Demotion threshold | score >= 0.68 | Reacts to sustained overload only |
| Promotion threshold | score <= 0.35 | Requires clearly healthy input |
| Demotion dwell | 3 s | One bad second is not a trend |
| Promotion dwell | 10 s | Recovery must be demonstrated |
| Change cooldown | 5 s | The previous change takes effect before the next is judged |
| Step size | 1 tier | No direct transition between the extremes |
| Dead band | 0.35 to 0.68 | Prevents oscillation between two tiers |
| Smoothing | EWMA, tau = 1.5 s | A single 900 ms spike cannot demote a player |

```
score >= 0.68 for 3 s          score >= 0.68 for 3 s
HIGH --------------------> NORMAL --------------------> LOW
  ^                        |  ^
  |  score <= 0.35 for 10 s|  |  score <= 0.35 for 10 s
  +------------------------+  +------------------------
```

A player already at tier 0 or tier 3 remains there: the comparison fails and the
dwell accumulators stop growing.

## Tiers

| Tier | Radius | Object Hz | HUD Hz | Intended client |
| --- | --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 | 4 | mobile, heavy packet loss |
| 1 LOW | 100 m | 12 | 6 | mobile, average link |
| 2 NORMAL | 150 m | 20 | 10 | default |
| 3 HIGH | 250 m | 30 | 20 | PC, low ping |

These are defaults. Every value is read from `asbpp.ini` at start-up and on
`ASBPP_ReloadConfig`.

## Enforcement points

- Objects: `ASBPP_EffectiveDistance(playerid, base)` returns the smaller of the
  requested distance and the player's radius. It is applied where the object is
  created, so the streamer never receives a distance above the budget.
- HUD: `ASBPP_HUDDue(playerid)` returns true at most `hud_hz` times per second
  for that player. Every TextDraw write is expected to be placed behind it.
- Chat, dialogs, commands, damage and movement are outside the scope of the
  budget and are never affected.

## Platform adapters

| Aspect | open.mp component | SA-MP plugin |
| --- | --- | --- |
| Player identifier | `IPlayer::getID()` | native parameter |
| Ping | `IPlayer::getPing()` | `GetPlayerPing` passed by the include |
| Sync rate | packet counter in `FeedPacket` | packet counter in `n_OnSyncPacket` |
| State lifetime | created on connect, removed on disconnect | created on first packet |
| Native registration | `SCRIPT_API` and `pawn_natives::AmxLoad` | `amx_Register` |

Neither adapter installs a hook: no RakNet interception, no `amx_Register`
trampoline, no per-player timer. This keeps the plugin compatible with other
plugins and with every stock client build. The cost is one mandatory call in
`OnPlayerUpdate`.

State is stored in a hash map keyed by player identifier. A player extension
would save one lookup per packet, but adds a UID and a lifecycle surface without
a measurable benefit at 1000 players.

## Failure modes

| Symptom | Cause | Correction |
| --- | --- | --- |
| All players drop to MINIMAL after a tick stall | Sync rate measured over a window shorter than one second | Keep one-second windows; the adapter only extrapolates inside a window |
| Tier changes every few seconds | Dwell or cooldown configured as zero | Configuration validation rejects `exit >= enter`; keep the defaults |
| HUD updates once per second | `ASBPP_HUDDue` called from a one-second timer while `hud_hz` is 10 | Call it from the frame timer |
| Objects still appear at the old radius | The streamer keeps its own global distance | Pass `ASBPP_EffectiveDistance` into the streamer |
| Pawn error 19 on start-up | Native not found | Install `ASBPP.so` in `components/` or `plugins/` |

## Non-goals

- Raising engine limits. The 2048 global and 256 per-player TextDraw caps and
  the 1000 object cap are enforced by the client.
- Client-side anti-cheat or launcher attestation. The clients are stock and
  cannot be extended.
- Replacing the streamer. ASBPP supplies a budget; a streamer that consumes it
  directly is a separate project.
- Voice, custom models and custom HUD art, which all require client changes.

## Verification

- The engine has no SDK, clock or I/O dependency: 140 deterministic checks in
  `tests/main.cpp`.
- The component builds against open.mp-sdk `08cc69a` (server 1.6.7.3218) with
  `-Wall -Wextra`. `tests/load_component.cpp` then loads the library, calls
  `ComponentEntryPoint` and reads its identity through the SDK ABI.
- Plugin behaviour and in-server behaviour are listed as open items in
  `PLAN.md`.
