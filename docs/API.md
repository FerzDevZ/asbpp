# Pawn API

Same functions on open.mp and SA-MP. Requires `#include <asbpp>` and the
`ASBPP` component or plugin loaded.

## Tier constants

| Constant | Value |
| --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 |
| `ASBPP_TIER_LOW` | 1 |
| `ASBPP_TIER_NORMAL` | 2 |
| `ASBPP_TIER_HIGH` | 3 |

## Natives

| Native | Returns | Notes |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool changed | Call once per `OnPlayerUpdate`. Runs the 1 s window. |
| `ASBPP_GetTier(playerid)` | int 0..3 | NORMAL for unknown players. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Last window, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Budget radius in metres. |
| `ASBPP_GetHUDHz(playerid)` | int | Target HUD refresh. |
| `ASBPP_HUDDue(playerid)` | bool | True at most `GetHUDHz()` times per second. |
| `ASBPP_SetTier(playerid, tier)` | bool changed | Manual override. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Raw values. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Re-read without restart. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stocks

```pawn
bool:ASBPP_IsThrottled(playerid);                    // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:base); // min(base, radius)
bool:ASBPP_HUDReady(playerid);                       // alias of ASBPP_HUDDue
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

If the streamer only accepts one global distance, feed the budget into whatever
per-player distance it does support. ASBPP does not create objects.

## Debug command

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

- At most one tier change per player per 5 s, one step at a time.
- One bad second never changes a tier (3 s dwell, 1.5 s smoothing).
- Recovery needs at least 10 s of sustained health.
- Unknown or disconnected players report NORMAL, 150 m, 10 Hz. Never 0.
- Chat, dialogs, commands, damage and movement are not affected.
