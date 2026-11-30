# Pawn API

English | [Bahasa Indonesia](API.id.md)

The functions below have the same name and behaviour on open.mp and SA-MP. They
require `#include <asbpp>` and a loaded `ASBPP` component or plugin.

## Tier constants

| Constant | Value |
| --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 |
| `ASBPP_TIER_LOW` | 1 |
| `ASBPP_TIER_NORMAL` | 2 |
| `ASBPP_TIER_HIGH` | 3 |

## Natives

| Native | Returns | Description |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool changed | Called once per `OnPlayerUpdate`. Runs the one-second window. |
| `ASBPP_GetTier(playerid)` | int 0..3 | Returns NORMAL for unknown players. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Score of the last window, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Budget radius in metres. |
| `ASBPP_GetHUDHz(playerid)` | int | Target HUD refresh rate. |
| `ASBPP_HUDDue(playerid)` | bool | True at most `GetHUDHz()` times per second. |
| `ASBPP_SetTier(playerid, tier)` | bool changed | Manual override. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Raw values for diagnostics. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Re-reads the file without a restart. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stocks

```pawn
bool:ASBPP_IsThrottled(playerid);                     // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:base);  // min(base, radius)
bool:ASBPP_HUDReady(playerid);                        // alias of ASBPP_HUDDue
```

## Integration

```pawn
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

public HudTick(playerid)
{
    if (!ASBPP_HUDDue(playerid)) return 0;
    UpdateSpeedo(playerid);
    return 1;
}

CreateDynamicObject(model, x, y, z, rx, ry, rz, world, interior,
                    ASBPP_EffectiveDistance(playerid, 300.0));
```

When the streamer accepts only one global distance, the budget has to be passed
into whatever per-player distance that streamer supports. ASBPP does not create
objects itself.

## Diagnostics command

```pawn
CMD:asbpp(playerid, params[])
{
    #pragma unused params
    new ping, jitter, score, tier, line[128];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line, "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%d",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHz(playerid));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
```

## Guarantees

- At most one tier change per player per 5 seconds, one step at a time.
- A single bad second does not change the tier (3 s dwell, 1.5 s smoothing).
- Recovery requires at least 10 seconds of sustained health.
- Unknown or disconnected players report NORMAL, 150 m and 10 Hz, never zero.
- Chat, dialogs, commands, damage and movement are not affected.
