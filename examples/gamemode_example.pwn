// ASBPP minimal integration.
// Two touch points: the sampler in OnPlayerUpdate and the HUD gate.
// Objects use ASBPP_EffectiveDistance at creation time.

#include <a_samp>
#include <asbpp>

#define HUD_TIMER_MS 100

new Text:gSpeedo[MAX_PLAYERS];

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

public OnPlayerConnect(playerid)
{
    gSpeedo[playerid] = TextDrawCreate(320.0, 400.0, "0 km/h");
    SetTimerEx("HudTick", HUD_TIMER_MS, true, "i", playerid);
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    TextDrawDestroy(gSpeedo[playerid]);
    #pragma unused reason
    return 1;
}

forward HudTick(playerid);
public HudTick(playerid)
{
    if (!ASBPP_HUDDue(playerid)) return 0;
    DrawSpeedo(playerid);
    return 1;
}

DrawSpeedo(playerid)
{
    new line[32], Float:speed;
    GetVehicleSpeed(playerid, speed);
    format(line, sizeof line, "%.0f km/h", speed);
    // Replace with TextDrawSetString(gSpeedo[playerid], line).
    #pragma unused line
    return 1;
}

GetVehicleSpeed(playerid, &Float:speed)
{
    speed = 0.0;
    if (!IsPlayerInAnyVehicle(playerid)) return 0;

    new vid = GetPlayerVehicleID(playerid), Float:v[3];
    GetVehicleVelocity(vid, v[0], v[1], v[2]);
    speed = floatsqroot(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) * 180.0;
    return 1;
}

CreateBudgetedObject(playerid, model, Float:x, Float:y, Float:z)
{
    return CreatePlayerObject(playerid, model, x, y, z, 0.0, 0.0, 0.0,
                              ASBPP_EffectiveDistance(playerid, 300.0));
}

CMD:asbppinfo(playerid, params[])
{
    #pragma unused params
    new ping, jitter, score, tier, line[144];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line, "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%d",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHz(playerid));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
