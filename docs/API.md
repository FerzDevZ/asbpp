# Pawn API

English | [Bahasa Indonesia](API.id.md)

Same names and behaviour on open.mp and SA-MP. Requires `#include <asbpp>` and the
`ASBPP` component or plugin.

## Constants

| Constant | Value |
| --- | --- |
| `ASBPP_TIER_MINIMAL` | 0 |
| `ASBPP_TIER_LOW` | 1 |
| `ASBPP_TIER_NORMAL` | 2 |
| `ASBPP_TIER_HIGH` | 3 |
| `ASBPP_HUD_CRITICAL` | 0 |
| `ASBPP_HUD_NORMAL` | 1 |
| `ASBPP_HUD_COSMETIC` | 2 |
| `ASBPP_CLIENT_UNKNOWN` | 0 |
| `ASBPP_CLIENT_PC` | 1 |
| `ASBPP_CLIENT_MOBILE` | 2 |

## Natives

| Native | Returns | Description |
| --- | --- | --- |
| `ASBPP_OnSyncPacket(playerid, ping_ms)` | bool changed | Once per `OnPlayerUpdate`. Advances the one-second window. |
| `ASBPP_Sample(playerid, ping_ms, Float:loss_pct)` | bool changed | Explicit sample for a 1 s timer. `loss_pct < 0` uses the server value where available. |
| `ASBPP_OnPlayerDisconnect(playerid)` | bool | Drops the player's state so a reused slot starts clean. |
| `ASBPP_GetTier(playerid)` | int 0..3 | NORMAL for unknown players. |
| `ASBPP_GetScore(playerid)` | int 0..100 | Last window, fixed point. |
| `ASBPP_GetStreamRadius(playerid)` | Float | Budget radius in metres. |
| `ASBPP_GetHUDHz(playerid)` | int | Tier HUD rate. |
| `ASBPP_GetHUDHzFor(playerid, hud_class)` | Float | Rate for a HUD class. |
| `ASBPP_HUDDue(playerid)` | bool | NORMAL class gate. |
| `ASBPP_HUDDueClass(playerid, hud_class)` | bool | Gate for a specific class. |
| `ASBPP_SetTier(playerid, tier)` | bool changed | Manual override. |
| `ASBPP_SetClientClass(playerid, client_class)` | bool changed | Applies penalty and starting tier for a detected class. |
| `ASBPP_GetStats(playerid, &ping, &jitter, &score, &tier)` | bool | Raw values. |
| `ASBPP_GetTierCounts(&minimal, &low, &normal, &high)` | bool | Population per tier. |
| `ASBPP_GetStreamerBaseRadius()` | Float | `streamer.base_radius_m` from the config. |
| `ASBPP_ReloadConfig(path[] = "asbpp.ini")` | bool | Re-reads the file; false when it cannot be opened or parsed. |
| `ASBPP_GetVersion()` | int | `major*10000 + minor*100 + patch`. |

## Stocks

```pawn
bool:ASBPP_IsThrottled(playerid);                     // tier <= LOW
Float:ASBPP_EffectiveDistance(playerid, Float:base);  // min(base, radius)
bool:ASBPP_HUDReady(playerid);                        // alias of ASBPP_HUDDue
bool:ASBPP_CheckTierChange(playerid);                 // fires the callback below
```

With `#define ASBPP_USE_STREAMER` and the Incognito streamer loaded:

```pawn
bool:ASBPP_ApplyStreamerBudget(playerid, bool:refresh = true);
```

It calls `Streamer_SetRadiusMultiplier` for object, pickup, checkpoint, race
checkpoint, map icon, 3D label and actor types, using
`radius / ASBPP_GetStreamerBaseRadius()`.

## Compile modes

| Define | Effect |
| --- | --- |
| none | Native declarations; the plugin must be installed |
| `ASBPP_OPTIONAL` | Every native becomes a stock returning tier 3, `ASBPP_STUB_RADIUS` and `true` |
| `ASBPP_USE_STREAMER` | Adds `ASBPP_ApplyStreamerBudget` |

## Integration

```pawn
#define ASBPP_USE_STREAMER
#include <streamer>
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

public AsbppTick(playerid)                 // 1 s timer
{
    ASBPP_Sample(playerid, GetPlayerPing(playerid), -1.0);
    ASBPP_CheckTierChange(playerid);
    return 1;
}

public OnASBPPTierChange(playerid, oldtier, newtier)
{
    ASBPP_ApplyStreamerBudget(playerid);
    return 1;
}

public HudTick(playerid)                   // frame timer
{
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_CRITICAL)) DrawVitals(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_NORMAL))   DrawSpeedo(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC)) DrawGps(playerid);
    return 1;
}
```

`OnASBPPTierChange` is optional. `ASBPP_CheckTierChange` calls it only when the
public exists, so no error is raised if it is missing.

## Client class

```pawn
#include <android-check>
ASBPP_SetClientClass(playerid, IsAndroidClient(playerid)
    ? ASBPP_CLIENT_MOBILE : ASBPP_CLIENT_PC);
```

Mobile starts at LOW with the configured `client_penalty`; PC starts at
`start_tier` from the config.

## Diagnostics

```pawn
new ping, jitter, score, tier, a, b, c, d, line[144];
ASBPP_GetStats(playerid, ping, jitter, score, tier);
ASBPP_GetTierCounts(a, b, c, d);
format(line, sizeof line, "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%.0f",
       tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
       ASBPP_GetHUDHzFor(playerid, ASBPP_HUD_NORMAL));
SendClientMessage(playerid, 0xFFFFFFFF, line);
```

## Guarantees

- One tier change per player per 5 s, one step at a time.
- No change during the first 5 s or 5 samples after connect.
- At most 6 changes per player per minute.
- A single bad second does not change the tier.
- Unknown or disconnected players report NORMAL, 150 m and 10 Hz, never zero.
- Chat, dialogs, commands, damage and movement are never affected.
