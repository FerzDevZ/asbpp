# ADR-002 — No hooks, no timers: the include feeds the sampler

**Status:** accepted

## Context

To measure a client we need two things: ping and how many sync packets it
actually delivers per second. Every obvious way to get them has a cost:

- Hooking `OnPlayerUpdate` from the plugin (`amx_Register` interception) is
  fragile, breaks other plugins that hook the same public, and is different on
  every server build.
- Hooking RakNet for `RPC_PlayerSync` requires matching packet layouts per
  client version — exactly the thing that breaks when a client build changes.
- One `SetTimerEx` per player costs a timer slot and a callback per second for
  every player, and YSI timer ids are a known leak source.

## Decision

The Pawn include calls one native from the gamemode's own `OnPlayerUpdate`:

```pawn
ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
```

The native counts the packet and, when a full second has elapsed, builds a
`Sample` and runs the engine. No hook, no timer, no packet parsing.

## Consequences

- Works identically on 0.3.7, 0.3.DL and open.mp clients because it only reads
  what the server already delivers to the script.
- One required line in the gamemode; documented and shown in the example. If it
  is missing the player simply stays at the starting tier — visible, not fatal.
- The sampling window advances only when packets arrive. A frozen client stops
  producing samples, which is the correct interpretation (it is not "healthy").
- Ping comes from the script, so it is as accurate as `GetPlayerPing`, no better.
  The open.mp adapter may replace it with a server-side value later without
  changing the Pawn API.

## Alternatives rejected

- **RakNet RPC hook**: version-coupling and a hard dependency on another
  plugin; rejected for v1, still possible later behind a flag.
- **Timer per player**: 1000 extra timers and callbacks for no extra signal.
- **Plugin-driven sampling loop on its own thread**: reading player state off
  the server's thread is unsafe on both stacks.
