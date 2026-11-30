// Minimal ASBPP integration example.
//
// Shows the two places a gamemode has to touch: the sampler (one line in
// OnPlayerUpdate) and the HUD gate (one line in the HUD timer). Objects are
// clamped with ASBPP_EffectiveDistance at registration time.
//
// Compile with the open.mp or SA-MP includes as usual; asbpp.inc has no
// dependencies beyond core SA-MP natives.

#include <a_samp>
#include <asbpp>

#define HUD_TIMER_MS 100          // frame-ish timer; ASBPP_HUDDue does the pacing
#define MAX_SPEEDO_TD 64

new Text:gSpeedo[MAX_PLAYERS];

public OnPlayerUpdate(playerid)
{
    // The only mandatory line: one sample per client sync packet.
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
    // Cheap early-out: on a throttled client this skips 90 % of the writes.
    if (!ASBPP_HUDDue(playerid)) return 0;
    DrawSpeedo(playerid);
    return 1;
}

DrawSpeedo(playerid)
{
    new line[32], Float:speed;
    GetVehicleSpeed(playerid, speed);
    format(line, sizeof line, "%.0f km/h", speed);
    // Reusing one textdraw and only changing the string is the cheap path.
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

// Objects: clamp the stream distance to this player's current budget.
CreateBudgetedObject(playerid, model, Float:x, Float:y, Float:z)
{
    return CreatePlayerObject(playerid, model, x, y, z, 0.0, 0.0, 0.0,
                              ASBPP_EffectiveDistance(playerid, 300.0));
}

// Admin visibility.
CMD:asbppinfo(playerid, params[])
{
    #pragma unused params
    new ping, jitter, score, tier, line[144];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line,
           "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%d",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHz(playerid));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
