# Plan

English | [Bahasa Indonesia](PLAN.id.md)

## Status

| Milestone | Status | Exit criterion |
| --- | --- | --- |
| M0 Repository, core API, CI | built and tested | `scripts/test.sh` passes |
| M1 Decision engine | built and tested | 140 checks pass; 0.04 us per sample |
| M2 Pawn include and configuration | built, compiler check pending | include compiles with `pawncc` |
| M3 open.mp component | built and load tested | library loads; entry point returns its identity |
| M4 SA-MP plugin | code written, unverified | plugin builds and loads on 0.3.7 |
| M5 Gamemode integration | not started | radius and HUD gate wired in a gamemode |
| M6 Load validation | not started | 100 bots for 60 minutes without flapping |

A milestone is complete when its exit criterion has been demonstrated, not when
the code exists.

## M1 Decision engine (complete)

- [x] Time-aware EWMA smoothing
- [x] Normalised score with `client_penalty`
- [x] Enter and exit thresholds with a dead band
- [x] Dwell of 3 s down and 10 s up, 5 s cooldown
- [x] One tier per change, no work at the floor or ceiling
- [x] HUD pacing with grid re-anchoring
- [x] Tests: healthy, overloaded, single spike, dead band, cooldown, recovery,
      HUD rate, lifecycle, forced tier, configuration defaults, configuration
      rejection
- [x] Micro-benchmark in the test binary

Open: replay of a recorded ping and sync trace to calibrate the thresholds.

## M2 Pawn surface

- [x] `pawn/asbpp.inc` with 10 natives and 3 stocks
- [x] `examples/asbpp.ini` with every key documented
- [x] `examples/gamemode_example.pwn`
- [ ] Compile the example with `pawncc` in CI

## M3 open.mp component

- [x] Compiles against open.mp-sdk `08cc69a` (server 1.6.7.3218) with
      `-Wall -Wextra`
- [x] `ComponentEntryPoint` exported; `tests/load_component.cpp` loads the
      library and reads name, version and UID through the SDK ABI
- [x] `IPlayer::getPing()` as the primary ping source
- [x] State added on connect, removed on disconnect
- [x] `ASBPP_ReloadConfig` re-reads `asbpp.ini`
- [ ] Replace the placeholder UID `0x4153425050500001` with one issued at
      `https://open.mp/uid`
- [ ] Confirm on a running server that all 10 natives resolve in a script
- [ ] Confirm two clients on different link profiles reach different tiers

## M4 SA-MP plugin

- [ ] Build against the SA-MP plugin SDK
- [ ] Confirm the `params[]` and return value convention on a running server
- [ ] Remove state after 60 s without packets
- [ ] Match the tier behaviour of M3 for an identical client
- [ ] Publish as `ASBPP.so` and `ASBPP.dll` for `plugins/`

## M5 Gamemode integration

- [ ] Reference per-object clamp for the Incognito streamer
- [ ] HUD timer gate in the example gamemode
- [ ] Measurement: a throttled client receives fewer objects and fewer TextDraw
      writes per second, while a healthy client is unchanged

## M6 Load validation

- [ ] 100 bots across three link profiles (good, mobile, bad)
- [ ] 60 minutes: no flapping, stable memory, CPU delta below 2 % at 100 players
- [ ] Tier changes aggregated into a histogram at `log_level=1`

## Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Some client builds report sync unreliably | `sync_hz` becomes noise | Weights are normalised; ping and jitter still decide |
| Scripts ignore the budget | No visible effect | M5 ships a working integration, not only an API |
| A tier drop is perceived as lag | Players consider it unfair | Only radius and refresh change; dwell and cooldown bound the frequency |
| The two adapters diverge | Different behaviour per server | Policy exists only in the core |

## Versions

- `0.1.x`: core and both adapters, no integration
- `0.2.x`: integration example, diagnostics, reload
- `1.0.0`: calibrated defaults with 100-bot evidence
