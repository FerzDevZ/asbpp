// Compile-time harness: every public symbol of asbpp must resolve.
#include <a_samp>
#include <asbpp>

public OnPlayerUpdate(playerid)
{
    ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
    return 1;
}

forward OnASBPPTierChange(playerid, oldtier, newtier);
public OnASBPPTierChange(playerid, oldtier, newtier)
{
    #pragma unused playerid, oldtier, newtier
    return 1;
}

main()
{
    new playerid = 0;
    new a, b, c, d;
    new Float:f;

    ASBPP_Sample(playerid, 50, 1.0);
    a = ASBPP_GetTier(playerid);
    a = ASBPP_GetScore(playerid);
    f = ASBPP_GetStreamRadius(playerid);
    a = ASBPP_GetHUDHz(playerid);
    a = ASBPP_GetHUDHzFor(playerid, ASBPP_HUD_CRITICAL);
    a = _:ASBPP_HUDDue(playerid);
    a = _:ASBPP_HUDDueClass(playerid, ASBPP_HUD_COSMETIC);
    ASBPP_SetTier(playerid, ASBPP_TIER_LOW);
    ASBPP_SetClientClass(playerid, ASBPP_CLIENT_MOBILE);
    ASBPP_GetStats(playerid, a, b, c, d);
    ASBPP_GetTierCounts(a, b, c, d);
    f = ASBPP_GetStreamerBaseRadius();
    ASBPP_ReloadConfig();
    a = ASBPP_GetVersion();
    ASBPP_OnPlayerDisconnect(playerid);

    f = ASBPP_EffectiveDistance(playerid, 300.0);
    a = _:ASBPP_IsThrottled(playerid);
    a = _:ASBPP_HUDReady(playerid);
    a = _:ASBPP_CheckTierChange(playerid);

    #if defined ASBPP_USE_STREAMER
    a = _:ASBPP_ApplyStreamerBudget(playerid);
    #endif

    #pragma unused a, b, c, d
    return a + b + c + d + _:f;
}
