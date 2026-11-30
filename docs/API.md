# ASBPP — Pawn API reference

Identical on open.mp and SA-MP. Requires `#include <asbpp>` and the plugin or
component named `ASBPP` installed.

## Tier constants

| Constant | Value | Default budget |
| --- | --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 | 60 m, 8 Hz objects, 4 Hz HUD |
| `ASBPP_TIER_LOW` | 1 | 100 m, 12 Hz, 6 Hz |
| `ASBPP_TIER_NORMAL` | 2 | 150 m, 20 Hz, 10 Hz |
| `ASBPP_TIER_HIGH` | 3 | 250 m, 30 Hz, 20 Hz |

## Natives

| Native | Returns | Notes |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool changed | Feed once per `OnPlayerUpdate`. Owns the per-second window. |
| `ASBPP_GetTier(playerid)` | int 0..3 | Defaults to NORMAL for unknown players. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Last window, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Budget radius in metres. |
| `ASBPP_GetHUDHz(playerid)` | int | Target HUD refresh. |
| `ASBPP_HUDDue(playerid)` | bool | True at most `GetHUDHz()` times per second. |
| `ASBPP_SetTier(playerid, tier)` | bool changed | Admin override; hysteresis respects it until the next window. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Raw numbers for `/asbpp` debug command. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Re-read without restart. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stocks

```pawn
bool:ASBPP_IsThrottled(playerid);                        // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:base);     // min(base, budget)
bool:ASBPP_HUDReady(playerid);                           // alias of ASBPP_HUDDue
```

## Integration

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

// HUD: draw at most hud_hz times per second, per player.
public OnPlayerHudTimer(playerid)
{
    if (!ASBPP_HUDDue(playerid)) return 0;
    UpdateSpeedo(playerid);       // your existing textdraw writes
    return 1;
}

// Objects: clamp the registered distance.
CreateDynamicObject(model, x, y, z, rx, ry, rz, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

For a per-object streamer that takes a **global** distance, do the clamp at
registration time per player only if you own the streamer; otherwise feed the
budget into whatever per-player distance your streamer supports.

## Debug command

```pawn
CMD:asbpp(playerid, params[])
{
    new ping, jitter, score, tier, line[128];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line,
           "ASBPP tier=%d score=%d ping=%dms jitter=%dms radius=%.0fm hud=%dHz",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHz(playerid));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
```

## Behaviour guarantees

- A tier changes at most once per 5 s per player, one step at a time.
- A single bad second never changes a tier (3 s dwell + 1.5 s smoothing).
- Recovery takes at least 10 s of sustained health.
- Unknown or disconnected players report NORMAL / 150 m / 10 Hz, never 0.
- Nothing here touches chat, dialogs, commands, damage or movement.
