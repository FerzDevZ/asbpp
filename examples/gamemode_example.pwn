// ASBPP integration for a server that streams global objects.
// Three touch points: the sampler, the tier-change callback, the HUD gate.
//
// Requires the Incognito streamer 2.9.x and asbpp.inc in the include path.

#define ASBPP_USE_STREAMER

#include <a_samp>
#include <streamer>
#include <asbpp>

#define HUD_TIMER_MS     100
#define SAMPLE_TIMER_MS  1000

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
    SetTimerEx("AsbppTick", SAMPLE_TIMER_MS, true, "i", playerid);

    // If the server detects Android clients, feed that in:
    // ASBPP_SetClientClass(playerid, IsAndroidClient(playerid)
    //     ? ASBPP_CLIENT_MOBILE : ASBPP_CLIENT_PC);
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    TextDrawDestroy(gSpeedo[playerid]);
    ASBPP_OnPlayerDisconnect(playerid);
    #pragma unused reason
    return 1;
}

// A player standing still sends few sync packets, so sample once per second
// regardless. -1.0 means "let the server read packet loss itself".
forward AsbppTick(playerid);
public AsbppTick(playerid)
{
    ASBPP_Sample(playerid, GetPlayerPing(playerid), -1.0);
    ASBPP_CheckTierChange(playerid);
    return 1;
}

forward OnASBPPTierChange(playerid, oldtier, newtier);
public OnASBPPTierChange(playerid, oldtier, newtier)
{
    // One call adjusts radius for objects, pickups, checkpoints, labels,
    // map icons and actors for this player only.
    ASBPP_ApplyStreamerBudget(playerid);
    #pragma unused oldtier, newtier
    return 1;
}

forward HudTick(playerid);
public HudTick(playerid)
{
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_CRITICAL)) DrawVitals(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_NORMAL)) DrawSpeedo(playerid);
    if (ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC)) DrawGps(playerid);
    return 1;
}

DrawVitals(playerid)
{
    #pragma unused playerid
    return 1;
}

DrawSpeedo(playerid)
{
    new line[32], Float:speed;
    GetVehicleSpeed(playerid, speed);
    format(line, sizeof line, "%.0f km/h", speed);
    TextDrawSetString(gSpeedo[playerid], line);
    return 1;
}

DrawGps(playerid)
{
    #pragma unused playerid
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

public OnPlayerCommandText(playerid, cmdtext[])
{
    if (strcmp(cmdtext, "/asbpp", true) != 0) return 0;

    new ping, jitter, score, tier, line[144];
    ASBPP_GetStats(playerid, ping, jitter, score, tier);
    format(line, sizeof line,
           "tier=%d score=%d ping=%d jitter=%d radius=%.0f hud=%.0f",
           tier, score, ping, jitter, ASBPP_GetStreamRadius(playerid),
           ASBPP_GetHUDHzFor(playerid, ASBPP_HUD_NORMAL));
    SendClientMessage(playerid, 0xFFFFFFFF, line);
    return 1;
}
