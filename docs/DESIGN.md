# ASBPP — Adaptive Streaming Budget Per Player

Server-side plugin/component for open.mp and legacy SA-MP 0.3.7 servers that
gives **each player their own streaming budget**, derived from how well that
player's connection is actually holding up.

It works with **stock 0.3.7 clients** — no client patch, no custom launcher, no
0.3.DL, no custom TXD. That is the whole point: every player gets the same
binary, and the server decides how much to send them.

```
                 ┌──────────────────────────────────────────┐
  CLIENT         │  stock SA-MP 0.3.7 (PC launcher/Android)  │
  (unchanged)    └───────────────┬──────────────────────────┘
                                 │  PlayerSync packets (~20/s)
                                 ▼
  PAWN  ┌───────────────────────────────────────────────────┐
        │ OnPlayerUpdate → ASBPP_OnSyncPacket(id, ping)     │
        │ HUD timer      → if (ASBPP_HUDDue(id)) draw()     │
        │ objects        → ASBPP_EffectiveDistance(id, d)   │
        └───────────────────────┬───────────────────────────┘
                                │ 1 sample / packet
  CORE  ┌───────────────────────▼───────────────────────────┐
        │ score = w·ping + w·jitter + w·sync_deficit        │
        │ hysteresis + dwell + cooldown → tier 0..3         │
        │ tier → {radius, object_hz, hud_hz}                │
        └───────────────────────────────────────────────────┘
```

## The problem

SA-MP/open.mp send every player the same stream of entities and the same RPC
rate. A phone on 2 Mbit with 180 ms jitter and a PC on fibre get identical
load. Result: the weak client drops packets, the server keeps sending,
everybody sees rubber-banding and HUD flicker, and the server pays CPU for
objects the client cannot render anyway.

The usual fixes are bad: lower the global stream distance (punishes good
clients), or add more objects (worsens the weak ones). ASBPP makes the budget
**per player and dynamic**.

## Constraints that shaped the design

| Constraint | Consequence |
| --- | --- |
| Clients are stock 0.3.7 (PC launcher, some Android 0.3.7) | No client mods, no custom RPC, no 0.3.DL, no TXD. Server sends only stock RPCs. |
| Same script must run on open.mp and SA-MP | Decision logic is portable C++17; two thin adapters. |
| TextDraw 2048 global / 256 per player is client-side | ASBPP cannot raise it; it paces HUD writes so the cap is not the bottleneck. |
| Reliable bandwidth metric is unavailable | Only observable signals are used: ping, jitter, observed sync rate. |
| Must not change gameplay fairness | Radio/voice/chat/commands are never throttled; only volumes (radius, refresh). |

## Signals

| Signal | Source | Why it is a good proxy |
| --- | --- | --- |
| `ping_ms` | `GetPlayerPing` (Pawn) / server-side ping (open.mp) | Rises when the client link or device is congested; cheap to read. |
| `jitter_ms` | EWMA of \|ping − previous ping\| | A slow-but-stable link is playable; a spiky one is not. Jitter separates them. |
| `sync_hz` | Packets received per second from this player | Falls when the client cannot keep up: dropped frames, GC pauses, CPU heat. |
| `client class` | optional config, not detected | Never guess from name/version; allow a flat `client_penalty` if an operator knows a class is weak. |

Deliberately **not** used: object ACKs (not exposed by the client), FPS (not
sent), bandwidth estimates (unreliable). Three signals are enough for a
4-tier policy; more would be unverifiable.

## Score

All three signals are normalised to `[0,1]`, then combined:

```
ping_score   = clamp01((ping − ping_low) / (ping_high − ping_low))
jitter_score = clamp01(jitter / jitter_high)
sync_score   = clamp01(1 − sync_hz / reference_sync_hz)     ← reference, NOT tier target

score = (w_ping·ping_score + w_jitter·jitter_score + w_sync·sync_score) / Σw
        + client_penalty
```

`reference_sync_hz` is fixed (default 20), never the current tier's target.
Using the tier target would create a feedback loop: lowering the tier lowers
the target, which lowers the measured deficit, which hides the overload.

## State machine

```
        score ≥ enter (0.68) for 3 s          score ≥ enter for 3 s
 HIGH ──────────────────────────► NORMAL ─────────────────────────► LOW ...
   ▲                                │  ▲
   │    score ≤ exit (0.35) for 10 s│  │ score ≤ exit for 10 s
   └────────────────────────────────┘  └────────────────────────────
                    (one tier per change, ≥5 s apart)
```

Rules, all covered by unit tests:

1. **One tier per change.** Never jumps from HIGH to MINIMAL.
2. **Dead band** (`0.35 < score < 0.68`): no change; dwell timers reset. A player
   sitting in the middle is not pushed back and forth.
3. **Asymmetric dwell.** Degrade after 3 s, recover after 10 s. Bad news is
   cheap to believe; good news must be proven.
4. **Cooldown.** At most one change per 5 s per player.
5. **Smoothing.** EWMA with τ = 1.5 s, so one 900 ms spike cannot demote anyone.
6. **Floor/ceiling.** Already at 0 or 3 → no-op, no busy loop.
7. **First window baselines only** and does not consume the cooldown.

## Tiers

| Tier | Stream radius | Object updates | HUD refresh | Intended client |
| --- | --- | --- | --- | --- |
| 0 MINIMAL | 60 m | 8 Hz | 4 Hz | phone on bad 3G/4G, heavy packet loss |
| 1 LOW | 100 m | 12 Hz | 6 Hz | phone on average mobile |
| 2 NORMAL | 150 m | 20 Hz | 10 Hz | default (PC or good phone) |
| 3 HIGH | 250 m | 30 Hz | 20 Hz | PC, stable low ping |

All values live in `asbpp.ini`; the table above is only the default.

## What the script does with a tier

- **Objects:** `ASBPP_EffectiveDistance(playerid, base)` — clamp each dynamic
  object's distance to the player's budget. Large filler objects drop out
  first; gameplay-relevant ones are usually already inside 60 m.
- **HUD:** gate every TextDraw write behind `ASBPP_HUDDue(playerid)`. This is
  the single biggest win on phones: HUD redraws cost the client more than
  objects do, and they are pure server RPC spam.
- **Nothing else.** Chat, dialogs, commands, damage and movement are never
  throttled — throttling those is a gameplay change, not a streaming budget.

## Sampling per platform

| | open.mp component | SA-MP plugin |
| --- | --- | --- |
| Player id | `IPlayer::getID()` | native parameter |
| Ping | server-side (TODO: verify exact SDK accessor) | `GetPlayerPing` passed by the include |
| Sync rate | packet counter in `FeedPacket` | packet counter in `n_OnSyncPacket` |
| Clock | `steady_clock` in the component | `steady_clock` in the plugin |
| Lifecycle | `PlayerEventHandler` connect/disconnect | `ASBPP_OnSyncPacket` lazily creates state |

Neither adapter hooks anything: no RakNet, no `amx_Register` interception, no
timer per player. State is created on first packet and dropped on disconnect
(component) or on `ASBPP_OnSyncPacket` after a long gap (plugin, planned).

## Non-goals

- Raising engine limits (2048 TextDraws, 1000 objects) — impossible server-side.
- Client-side anti-cheat or launcher attestation — clients are stock, nothing
  can be installed on them.
- Replacing the streamer. ASBPP gives a budget; the streamer still decides what
  to stream. A native C++ streamer that consumes the budget directly is a
  separate project.
- Voice, custom models, custom HUD art — all need client modification.

## Testing

`src/core` has no SDK, no clock and no I/O, so every rule above is a
deterministic unit test (`tests/main.cpp`, 140 checks). The adapters are thin
and get a manual in-server checklist per milestone (`docs/PLAN.md`).

## Failure modes

| Symptom | Cause | Fix |
| --- | --- | --- |
| Everyone drops to MINIMAL after a tick hiccup | `sync_hz` measured over a window shorter than 1 s | keep 1 s windows; adapter extrapolates only within a window |
| Tier oscillates every few seconds | dwell/cooldown set to 0 in config | validation rejects `exit ≥ enter`; keep defaults |
| HUD never updates | `ASBPP_HUDDue` called once per second but `hud_hz` is 10 | call it from the frame timer, not a 1 s timer |
| Objects pop but radius unchanged | script clamps distance but streamer keeps its own radius | feed `ASBPP_EffectiveDistance` into the streamer's per-object distance |
| Plugin not loaded → error 19 | natives unresolved | install `ASBPP.so`/`ASBPP.dll` in `plugins/` and add to config |
