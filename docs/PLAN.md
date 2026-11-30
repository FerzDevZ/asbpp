# Plan

English | [Bahasa Indonesia](PLAN.id.md)

A milestone is complete when its exit criterion has been demonstrated, not when
the code exists.

## Status

| Milestone | Status | Exit criterion |
| --- | --- | --- |
| M0 Repository, core API, CI | built and tested | `scripts/test.sh` passes |
| M1 Decision engine | built and tested | 169 checks pass |
| M2 Pawn include and configuration | built and tested | `scripts/pawn-check.sh` compiles all three modes |
| M3 open.mp component | built and load tested | library loads and returns its identity |
| M3b open.mp component, i386 | built, not executed | `build-openmp.sh --32` passes in CI |
| M4 SA-MP plugin, i386 | built, not loaded | `build-samp.sh` passes in CI |
| M5 Gamemode integration | not started | radius and HUD gate wired and measured |
| M6 Load validation | not started | 100 bots for 60 minutes without flapping |

## M1 Decision engine

- [x] Time-aware EWMA smoothing
- [x] Score over ping, jitter, sync rate and packet loss, with weight
      redistribution when loss is unavailable
- [x] Enter and exit thresholds with a dead band
- [x] Dwell 3 s down, 10 s up, 5 s cooldown
- [x] Warm-up of 5 s and 5 samples
- [x] Rate cap of 6 changes per minute
- [x] HUD pacing per class with grid re-anchoring
- [x] Tests: healthy, overloaded, spike, dead band, cooldown, rate cap, recovery,
      loss effect, HUD classes, player isolation, reconnect reset, tier counts,
      forced tier, client class, configuration defaults, configuration rejection
- [ ] Replay a recorded production trace to calibrate the thresholds

## M2 Pawn surface

- [x] `pawn/asbpp.inc` with 17 natives, 5 stocks and 3 compile modes
- [x] `examples/asbpp.ini` documents every key
- [x] `examples/gamemode_example.pwn` with streamer, tier callback and HUD classes
- [x] `tests/pawn/compile_harness.pwn` compiled by `scripts/pawn-check.sh`

## M3 open.mp component

- [x] Compiles against open.mp-sdk `08cc69a` (server 1.6.7.3218) with
      `-Wall -Wextra`
- [x] `ComponentEntryPoint` exported; `tests/load_component.cpp` loads the
      library and reads name, version and UID through the SDK ABI
- [x] `IPlayer::getPing()` and network statistics for loss
- [x] State removed on disconnect
- [x] Periodic population log
- [x] i386 build with `--32`
- [ ] Replace the placeholder UID `0x4153425050500001` with one issued at
      `https://open.mp/uid`
- [ ] Confirm on a running i386 server that all 17 natives resolve
- [ ] Confirm two clients on different link profiles reach different tiers

## M4 SA-MP plugin

- [x] Builds as an i386 shared object against the plugin SDK
- [x] State dropped after 60 s without packets
- [ ] Load on a 0.3.7 server and confirm the `params[]` convention
- [ ] Match the tier behaviour of M3 for an identical client
- [ ] Publish `ASBPP.so` and `ASBPP.dll` for `plugins/`

## M5 Gamemode integration

- [ ] Apply the budget through `Streamer_SetRadiusMultiplier` on tier change
- [ ] HUD gate with three classes in the example gamemode
- [ ] Measure: throttled client receives fewer objects and fewer TextDraw writes
      per second, healthy client unchanged
- [ ] Verify that a tier change survives streamer chunk rebuilds

## M6 Load validation

- [ ] 100 bots across three link profiles
- [ ] 60 minutes: no flapping, stable memory, CPU delta below 2 % at 100 players
- [ ] Tier changes aggregated into a histogram at `log_level=1`

## Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Some client builds report sync unreliably | `sync_hz` becomes noise | Weights are normalised; ping, jitter and loss still decide |
| `base_radius_m` differs from the streamer's real radius | Multiplier reaches the wrong distance | Documented as a required config value; M5 verifies it in game |
| Scripts ignore the budget | No visible effect | M5 ships a working integration, not only an API |
| A tier drop is perceived as lag | Players consider it unfair | Only radius and refresh change; dwell and rate cap bound the frequency |
| The two adapters diverge | Different behaviour per server | Policy exists only in the core |

## Versions

- `0.1.x`: core and 64-bit component, no integration
- `0.2.x`: packet loss, HUD classes, streamer adapter, optional mode, i386 builds
- `1.0.0`: calibrated defaults with 100-bot evidence
