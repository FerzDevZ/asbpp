/*  ASBPP - per-player streaming budget (Pawn include).
 *
 *  Same API on the open.mp component and the SA-MP plugin.
 *  Feed the sampler once per OnPlayerUpdate, gate TextDraw writes, and call
 *  ASBPP_CheckTierChange() from a timer to react to tier changes.
 *
 *  #define ASBPP_OPTIONAL   compile without the plugin installed (all natives
 *                           become stocks returning a high budget)
 *  #define ASBPP_USE_STREAMER  enable ASBPP_ApplyStreamerBudget (Incognito
 *                           streamer 2.9.x required)
 */

#if defined _asbpp_included
    #endinput
#endif
#define _asbpp_included

#define ASBPP_TIER_MINIMAL  (0)
#define ASBPP_TIER_LOW      (1)
#define ASBPP_TIER_NORMAL   (2)
#define ASBPP_TIER_HIGH     (3)

#define ASBPP_HUD_CRITICAL  (0)  // twice the tier rate
#define ASBPP_HUD_NORMAL    (1)  // the tier rate
#define ASBPP_HUD_COSMETIC  (2)  // half the tier rate

#define ASBPP_CLIENT_UNKNOWN (0)
#define ASBPP_CLIENT_PC      (1)
#define ASBPP_CLIENT_MOBILE  (2)

#define ASBPP_STUB_RADIUS   (300.0)
#define ASBPP_STUB_HUD_HZ   (20)

#if defined ASBPP_OPTIONAL

stock ASBPP_OnSyncPacket(playerid, ping_ms) { #pragma unused playerid, ping_ms return 0; }
stock ASBPP_Sample(playerid, ping_ms, Float:loss_pct) { #pragma unused playerid, ping_ms, loss_pct return 0; }
stock ASBPP_OnPlayerDisconnect(playerid) { #pragma unused playerid return 0; }
stock ASBPP_GetTier(playerid) { #pragma unused playerid return ASBPP_TIER_HIGH; }
stock ASBPP_GetScore(playerid) { #pragma unused playerid return 0; }
stock Float:ASBPP_GetStreamRadius(playerid) { #pragma unused playerid return ASBPP_STUB_RADIUS; }
stock ASBPP_GetHUDHz(playerid) { #pragma unused playerid return ASBPP_STUB_HUD_HZ; }
stock bool:ASBPP_HUDDue(playerid) { #pragma unused playerid return true; }
stock bool:ASBPP_HUDDueClass(playerid, hud_class) { #pragma unused playerid, hud_class return true; }
stock ASBPP_GetHUDHzFor(playerid, hud_class) { #pragma unused playerid, hud_class return ASBPP_STUB_HUD_HZ; }
stock ASBPP_SetTier(playerid, tier) { #pragma unused playerid, tier return 0; }
stock ASBPP_SetClientClass(playerid, client_class) { #pragma unused playerid, client_class return 0; }
stock ASBPP_GetStats(playerid, &ping_ms, &jitter_ms, &score, &tier)
{
    #pragma unused playerid
    ping_ms = 0; jitter_ms = 0; score = 0; tier = ASBPP_TIER_HIGH;
    return 0;
}
stock ASBPP_GetTierCounts(&minimal, &low, &normal, &high)
{
    minimal = 0; low = 0; normal = 0; high = 0;
    return 0;
}
stock Float:ASBPP_GetStreamerBaseRadius() return ASBPP_STUB_RADIUS;
stock ASBPP_ReloadConfig(const path[] = "asbpp.ini") { #pragma unused path return 0; }
stock ASBPP_GetVersion() return 0;

#else

native ASBPP_OnSyncPacket(playerid, ping_ms);
native ASBPP_Sample(playerid, ping_ms, Float:loss_pct);
native ASBPP_OnPlayerDisconnect(playerid);
native ASBPP_GetTier(playerid);
native ASBPP_GetScore(playerid);
native Float:ASBPP_GetStreamRadius(playerid);
native ASBPP_GetHUDHz(playerid);
native bool:ASBPP_HUDDue(playerid);
native bool:ASBPP_HUDDueClass(playerid, hud_class);
native ASBPP_GetHUDHzFor(playerid, hud_class);
native ASBPP_SetTier(playerid, tier);
native ASBPP_SetClientClass(playerid, client_class);
native ASBPP_GetStats(playerid, &ping_ms, &jitter_ms, &score, &tier);
native ASBPP_GetTierCounts(&minimal, &low, &normal, &high);
native Float:ASBPP_GetStreamerBaseRadius();
native ASBPP_ReloadConfig(const path[] = "asbpp.ini");
native ASBPP_GetVersion();

#endif

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

stock bool:ASBPP_IsThrottled(playerid)
{
    return ASBPP_GetTier(playerid) <= ASBPP_TIER_LOW;
}

// Per-object clamp. Only meaningful when the object belongs to this player;
// global objects are handled by ASBPP_ApplyStreamerBudget().
stock Float:ASBPP_EffectiveDistance(playerid, Float:base_distance)
{
    new Float:budget = ASBPP_GetStreamRadius(playerid);
    return (base_distance < budget) ? (base_distance) : (budget);
}

stock bool:ASBPP_HUDReady(playerid)
{
    return ASBPP_HUDDue(playerid);
}

// Detects a tier change and fires OnASBPPTierChange(playerid, old, new).
// Call from a 1 s timer. Safe when the public does not exist.
new bool:gAsbppSeen[MAX_PLAYERS];
new gAsbppTier[MAX_PLAYERS];

stock bool:ASBPP_CheckTierChange(playerid)
{
    if (playerid < 0 || playerid >= MAX_PLAYERS) return false;

    new tier = ASBPP_GetTier(playerid);
    if (!gAsbppSeen[playerid]) {
        gAsbppSeen[playerid] = true;
        gAsbppTier[playerid] = tier;
        return false;
    }
    if (gAsbppTier[playerid] == tier) return false;

    new old_tier = gAsbppTier[playerid];
    gAsbppTier[playerid] = tier;
    if (funcidx("OnASBPPTierChange") != -1) {
        CallLocalFunction("OnASBPPTierChange", "iii", playerid, old_tier, tier);
    }
    return true;
}

#if defined ASBPP_USE_STREAMER

#if !defined _streamer_included
    native Streamer_SetRadiusMultiplier(type, Float:multiplier, playerid = -1);
    native Streamer_Update(playerid, type = -1);
#endif

// Streamer types that carry a radius. Areas (6) are excluded: they wrap a
// position, not a draw distance.
new const ASBPP_STREAMER_TYPES[] = {0, 1, 2, 3, 4, 5, 7};

// Applies the player's budget to the Incognito streamer as a radius multiplier
// relative to the server's configured base radius.
stock bool:ASBPP_ApplyStreamerBudget(playerid, bool:refresh = true)
{
    if (playerid < 0 || playerid >= MAX_PLAYERS) return false;

    new Float:base = ASBPP_GetStreamerBaseRadius();
    if (base <= 0.0) return false;

    new Float:multiplier = ASBPP_GetStreamRadius(playerid) / base;
    if (multiplier < 0.05) multiplier = 0.05;
    if (multiplier > 1.0) multiplier = 1.0;

    for (new i = 0; i < sizeof ASBPP_STREAMER_TYPES; i++) {
        Streamer_SetRadiusMultiplier(ASBPP_STREAMER_TYPES[i], multiplier, playerid);
    }
    if (refresh) {
        Streamer_Update(playerid);
    }
    return true;
}

#endif
