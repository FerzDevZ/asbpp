# Plan

One repository, one engine, two adapters. A milestone is done only when its
exit criterion is demonstrated, not when the code is written.

## Status

| # | Milestone | State | Exit criterion |
| --- | --- | --- | --- |
| M0 | Repo, core API, docs, CI | done | `scripts/test.sh` green |
| M1 | Decision engine | done | 140 checks green, 0.03 us/sample |
| M2 | Pawn include and config | done | include complete, `asbpp.ini` parsed by tests |
| M3 | open.mp component | build done | .so loads, entry point returns identity |
| M4 | SA-MP plugin | code written | plugin builds and loads on 0.3.7 |
| M5 | Enforcement example | partial | radius and HUD gate wired in a gamemode |
| M6 | Load validation | not started | 100 bots, 60 min, no flapping |

## M1 - engine (done)

- [x] Time-aware EWMA
- [x] Score with normalised weights and `client_penalty`
- [x] Enter/exit thresholds, dead band
- [x] Dwell 3 s down, 10 s up, cooldown 5 s
- [x] One tier per change, floor and ceiling no-ops
- [x] HUD pacing with grid re-anchoring
- [x] Tests: healthy, overloaded, spike, dead band, cooldown, recovery, HUD rate,
      lifecycle, force tier, config defaults, config rejection
- [x] Micro-benchmark in the test binary

Open: replay a recorded production ping/sync trace to calibrate thresholds.

## M2 - Pawn surface (done)

- [x] `pawn/asbpp.inc`, 10 natives and 3 stocks
- [x] `examples/asbpp.ini` with every key documented
- [x] `examples/gamemode_example.pwn`

Open: compile the example with `pawncc` in CI.

## M3 - open.mp component

Done:

- [x] Compiles clean against open.mp-sdk 08cc69a, server 1.6.7.3218
- [x] `ComponentEntryPoint` exported; `tests/load_component.cpp` loads the .so
      and reads name/version/UID through the real SDK ABI
- [x] `IPlayer::getPing()` used as the primary ping source
- [x] State added on connect, removed on disconnect
- [x] `ASBPP_ReloadConfig` re-reads `asbpp.ini`

Open:

- [ ] Replace the placeholder UID (`0x4153425050500001`) with one from
      <https://open.mp/uid>
- [ ] Run on a real server and confirm all 10 natives resolve in the script
- [ ] Two clients on different link profiles end up on different tiers

## M4 - SA-MP plugin

- [ ] Build against the SA-MP plugin SDK
- [ ] Confirm the `params[]` and return-value convention on a real server
- [ ] Drop state after 60 s without packets
- [ ] Same tier behaviour as M3 for an identical client
- [ ] Ship as `ASBPP.so` / `ASBPP.dll` in `plugins/`

## M5 - enforcement

- [ ] Reference per-object clamp for the Incognito streamer
- [ ] HUD timer gate in the example gamemode
- [ ] Measure: throttled client shows fewer objects and fewer TextDraw writes
      per second; a healthy client is unchanged

## M6 - validation

- [ ] 100 bot clients in three link profiles (good, mobile, bad)
- [ ] 60 min: no flapping, flat memory, CPU delta under 2 % at 100 players
- [ ] Aggregate tier changes into a histogram at `log_level=1`

## Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Some client builds report sync poorly | `sync_hz` unreliable | Weights normalise; ping and jitter still decide |
| Scripts ignore the budget | No effect | M5 ships a working integration, not only an API |
| Players read a tier drop as lag | Perceived unfairness | Only radius and refresh change; dwell and cooldown limit how often |
| Adapters drift apart | Different behaviour per server | Policy lives only in the core |

## Versions

- `0.1.x` - core, both adapters, no enforcement
- `0.2.x` - enforcement example, stats, reload
- `1.0.0` - calibrated defaults plus 100-bot evidence
