/*  ASBPP - Adaptive Streaming Budget Per Player (Pawn include)
 *
 *  Works with the open.mp component and the legacy SA-MP 0.3.7 plugin; the
 *  script-facing API is identical on both.
 *
 *  One integration line is required:
 *
 *      public OnPlayerUpdate(playerid)
 *      {
 *          ASBPP_OnSyncPacket(playerid, GetPlayerPing(playerid));
 *          return 1;
 *      }
 *
 *  That call is what feeds the sampler. It costs a couple of instructions and
 *  does the per-second bookkeeping inside the native, so it never allocates.
 */

#if defined _asbpp_included
    #endinput
#endif
#define _asbpp_included

#define ASBPP_TIER_MINIMAL  (0)  // 60 m / 4 Hz HUD by default
#define ASBPP_TIER_LOW      (1)  // 100 m / 6 Hz
#define ASBPP_TIER_NORMAL   (2)  // 150 m / 10 Hz
#define ASBPP_TIER_HIGH     (3)  // 250 m / 20 Hz

// Feed one client sync packet. Called from OnPlayerUpdate.
native ASBPP_OnSyncPacket(playerid, ping_ms);

// Current tier, 0..3.
native ASBPP_GetTier(playerid);

// Overload score of the last window, 0..100 (fixed point).
native ASBPP_GetScore(playerid);

// Budget the gamemode should honour for this player.
native Float:ASBPP_GetStreamRadius(playerid);
native ASBPP_GetHUDHz(playerid);

// True at most GetHUDHz() times per second: gate every TextDraw/UI refresh on it.
native bool:ASBPP_HUDDue(playerid);

// Admin override. Returns 1 when the tier actually changed.
native ASBPP_SetTier(playerid, tier);

// Raw numbers for debug output.
native ASBPP_GetStats(playerid, &ping_ms, &jitter_ms, &score, &tier);

// Re-read asbpp.ini without restarting the server.
native ASBPP_ReloadConfig(const path[] = "asbpp.ini");

// Plugin build info: 10000*major + 100*minor + patch.
native ASBPP_GetVersion();

// ---------------------------------------------------------------------------
// Convenience helpers (pure Pawn, no native call)
// ---------------------------------------------------------------------------

// Anything at or below LOW means "be careful with this client".
stock bool:ASBPP_IsThrottled(playerid)
{
    return ASBPP_GetTier(playerid) <= ASBPP_TIER_LOW;
}

// Adaptive stream distance for a dynamic object: keep objects that matter
// (doors, map pieces) and drop filler when the client struggles.
stock Float:ASBPP_EffectiveDistance(playerid, Float:base_distance)
{
    new Float:budget = ASBPP_GetStreamRadius(playerid);
    return (base_distance < budget) ? (base_distance) : (budget);
}

// Standard HUD gate. Call it once per frame-ish timer and skip all textdraw
// writes when it returns false.
stock bool:ASBPP_HUDReady(playerid)
{
    return ASBPP_HUDDue(playerid);
}
