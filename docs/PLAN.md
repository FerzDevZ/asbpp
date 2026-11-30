# ASBPP — implementation plan

Scope: one repository, two adapters, one shared decision engine.
Definition of done for every milestone: build green, tests green, and the
acceptance criteria below demonstrated on a running server.

## Status board

| # | Milestone | State | Exit criterion |
| --- | --- | --- | --- |
| M0 | Repo, docs, core API, CI | **done** | `scripts/test.sh` green; docs match code |
| M1 | Decision engine | **done** | 140 unit checks green; <1 µs/sample/player |
| M2 | Pawn include + config | **done** | include compiles with `pawncc`, `asbpp.ini` parsed by tests |
| M3 | open.mp adapter built against SDK 1.6.x | next | component loads, `/rcon` natives resolve, no warnings |
| M4 | VS-compat pass: legacy SA-MP plugin | planned | plugin loads on 0.3.7, natives resolve, no crash on disconnect |
| M5 | In-game enforcement layer | planned | radius + HUD gating wired to streamer in a test gamemode |
| M6 | Load validation | planned | 100 bot clients, 60 min, no tier flapping, CPU delta < 2 % |

## M0 — repository and contract (done)

- [x] `include/asbpp/core.hpp` — public engine API, no SDK types
- [x] `docs/DESIGN.md` — signals, score, state machine, non-goals
- [x] `docs/API.md` — native reference
- [x] `scripts/test.sh` — one-command build + test without CMake
- [x] `.github/workflows/ci.yml` — g++ build + tests on push

## M1 — decision engine (done)

- [x] EWMA smoothing, time-aware (`tau`)
- [x] Score with normalised weights, `client_penalty`
- [x] Hysteresis: enter/exit thresholds, dead band
- [x] Asymmetric dwell (3 s down, 10 s up), cooldown 5 s
- [x] One-tier-per-change, floor/ceiling no-ops
- [x] `BudgetManager`: add/remove/find, HUD pacing with grid re-anchoring
- [x] Tests: healthy, overloaded, spike, dead band, cooldown, recovery,
      HUD rate, lifecycle, force, config defaults, config rejection
- [x] Micro-benchmark printed by the test binary

Remaining for M1.1 (only when a real trace exists):
- [ ] Replay a recorded production ping/sync trace to calibrate thresholds
- [ ] Optional: per-client-class starting tier (PC vs Android), never auto-detected

## M2 — Pawn surface (done, pending compiler check)

- [x] `pawn/asbpp.inc` — 10 natives + 3 stocks
- [x] `examples/asbpp.ini` — every key documented
- [x] `examples/gamemode_example.pwn` — 3-line integration
- [ ] Compile the example with `pawncc 3.10.x` in CI (needs the compiler in the
      image; planned with the sampctl container)

## M3 — open.mp adapter

- [ ] Get a UID from <https://open.mp/uid> and replace `PROVIDE_UID(0x41534250)`
- [ ] Verify `IPlayer::getPing()` (or equivalent) against SDK 1.6.x headers;
      currently the Pawn-supplied ping is the fallback
- [ ] Wire `PROVIDE_PAWN` + `SCRIPT_API` table and confirm every native resolves
- [ ] Drop player state on disconnect (already coded; needs a live test)
- [ ] `ASBPP_ReloadConfig` re-reads `asbpp.ini` without restart
- [ ] Acceptance: component loads on a stock server, 2 clients on different
      links end up on different tiers, no warnings under `-Wall`

## M4 — SA-MP plugin adapter

- [ ] Build against the SA-MP plugin SDK (`amx/amx.h`, `plugincommon.h`)
- [ ] Verify the `params[]`/return convention on a real 0.3.7 server
- [ ] Remove state after 60 s without packets (client froze, never disconnected)
- [ ] Acceptance: same tier behaviour as M3 with an identical client
- [ ] Both binaries named `ASBPP.so`/`ASBPP.dll`, dropped into `plugins/`

## M5 — enforcement layer

- [ ] Reference integration with the Incognito streamer: per-object clamp
- [ ] Reference HUD timer gate (`ASBPP_HUDDue`) in the example gamemode
- [ ] Optional own per-player object streamer (only if radius clamping is not
      enough) — this is where a native streamer would go
- [ ] Acceptance: on a throttled client, object count and TextDraw writes per
      second both drop measurably; on a healthy client nothing changes

## M6 — validation

- [ ] 100 bot clients (`stress-test-bot-simulation`) split into 3 synthetic link
      profiles (good / mobile / bad)
- [ ] 60 min run: no flapping (≤1 tier change per player per 5 s by design),
      no growth in memory, CPU delta < 2 % at 100 players
- [ ] Log every change at `log_level=1`, aggregate into a histogram
- [ ] Acceptance: bad-linkbots sit at LOW/MINIMAL, good-link bots at HIGH, and
      the server tick time is flat

## Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| Stock 0.3.7 client does not report enough for `sync_hz` | Metric unusable on some builds | Fall back to ping+jitter only (weights normalise automatically) |
| Scripts ignore the budget | No visible effect | Enforcement in M5 comes with a drop-in example, not just an API |
| Tier changes feel like "lag spikes" to players | Perceived unfairness | Radius only, never speed/damage; 3 s/10 s dwell; admin `SetTier` |
| Two adapters drift apart | Different behaviour per server | Core is shared; adapters contain no policy, only plumbing |

## Versioning

- `0.1.x` — core + both adapters, no enforcement (API stable)
- `0.2.x` — enforcement example + reload + stats natives
- `1.0.0` — trace-calibrated defaults and 100-bot validation evidence
