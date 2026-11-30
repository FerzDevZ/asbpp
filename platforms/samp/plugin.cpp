// ASBPP - legacy SA-MP 0.3.7 plugin adapter.
//
// Status: adapter skeleton, not build-verified in CI (needs the SA-MP plugin
// SDK headers, see CMakeLists.txt). The core engine it drives is identical to
// the open.mp build and is unit-tested on its own.
//
// SA-MP plugins cannot read packets without hanging off RakNet, so this adapter
// deliberately owns no hooks: the Pawn include feeds one sample per client sync
// packet and the plugin does the per-second bookkeeping. That keeps it working
// on stock 0.3.7 clients and on servers with any other plugin installed.

#include <amx/amx.h>
#include <plugincommon.h>

#include <chrono>
#include <cstring>
#include <string>
#include <unordered_map>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

namespace {

asbpp::Config g_config;
std::unordered_map<int, asbpp::PlayerBudget> g_players;
std::chrono::steady_clock::time_point g_started;

struct Counter {
  std::chrono::steady_clock::time_point window_start = g_started;
  int packets = 0;
};

std::unordered_map<int, Counter> g_counters;

double Now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_started).count();
}

double PacketsPerSecond(int player_id) {
  const double now = Now();
  auto& st = g_counters[player_id];
  if (st.window_start == g_started) st.window_start = std::chrono::steady_clock::now();
  ++st.packets;
  const double elapsed =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - st.window_start).count();
  if (elapsed < 1.0) return st.packets / (elapsed > 0.01 ? elapsed : 0.01);
  const double hz = st.packets / elapsed;
  st.packets = 0;
  st.window_start = std::chrono::steady_clock::now();
  return hz;
}

asbpp::PlayerBudget* Player(int player_id) {
  auto it = g_players.find(player_id);
  if (it == g_players.end()) return nullptr;
  return &it->second;
}

asbpp::PlayerBudget* EnsurePlayer(int player_id) {
  auto it = g_players.find(player_id);
  if (it != g_players.end()) return &it->second;
  return &g_players
              .emplace(player_id, asbpp::PlayerBudget(static_cast<std::uint32_t>(player_id),
                                                      g_config.policy, g_config.profiles,
                                                      g_config.start_tier))
              .first->second;
}

}  // namespace

// ---------------------------------------------------------------------------
// Natives
// ---------------------------------------------------------------------------

static cell AMX_NATIVE_CALL n_OnSyncPacket(AMX*, cell* params) {
  const int player_id = static_cast<int>(params[1]);
  const int ping_ms = static_cast<int>(params[2]);
  if (!g_config.enabled) return 0;
  auto* p = EnsurePlayer(player_id);
  asbpp::Sample s;
  s.ping_ms = ping_ms > 0 ? ping_ms : 0.0;
  s.has_ping = ping_ms > 0;
  s.sync_hz = PacketsPerSecond(player_id);
  return p->OnSample(s, Now()) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_GetTier(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  return p ? asbpp::ToInt(p->tier()) : asbpp::ToInt(asbpp::Tier::Normal);
}

static cell AMX_NATIVE_CALL n_GetScore(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  return p ? static_cast<cell>(p->score() * 100.0 + 0.5) : 0;
}

static cell AMX_NATIVE_CALL n_GetStreamRadius(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  const float radius = p ? p->profile().stream_radius_m : 150.0f;
  return amx_ftoc(radius);
}

static cell AMX_NATIVE_CALL n_GetHUDHz(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  return p ? static_cast<cell>(p->profile().hud_hz) : 10;
}

static cell AMX_NATIVE_CALL n_HUDDue(AMX*, cell* params) {
  static std::unordered_map<int, double> next_due;
  const int player_id = static_cast<int>(params[1]);
  auto* p = Player(player_id);
  if (!p) return 1;
  const double now = Now();
  const double period = 1.0 / static_cast<double>(p->profile().hud_hz ? p->profile().hud_hz : 1);
  double& due = next_due[player_id];
  if (due == 0.0) { due = now + period; return 1; }
  if (now < due) return 0;
  due += period;
  if (due < now) due = now + period;
  return 1;
}

static cell AMX_NATIVE_CALL n_SetTier(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  if (!p) return 0;
  return p->ForceTier(asbpp::FromInt(static_cast<int>(params[2]))) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_GetStats(AMX* amx, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  if (!p) return 0;
  cell* out = nullptr;
  const cell values[4] = {static_cast<cell>(p->ping_ms()), static_cast<cell>(p->jitter_ms()),
                          static_cast<cell>(p->score() * 100.0 + 0.5),
                          asbpp::ToInt(p->tier())};
  for (int i = 0; i < 4; ++i) {
    if (amx_GetAddr(amx, params[2 + i], &out) != AMX_ERR_NONE || !out) return 0;
    *out = values[i];
  }
  return 1;
}

static cell AMX_NATIVE_CALL n_ReloadConfig(AMX*, cell*) { return 1; }
static cell AMX_NATIVE_CALL n_GetVersion(AMX*, cell*) { return 100; }

static AMX_NATIVE_INFO g_natives[] = {
    {"ASBPP_OnSyncPacket", n_OnSyncPacket}, {"ASBPP_GetTier", n_GetTier},
    {"ASBPP_GetScore", n_GetScore},         {"ASBPP_GetStreamRadius", n_GetStreamRadius},
    {"ASBPP_GetHUDHz", n_GetHUDHz},         {"ASBPP_HUDDue", n_HUDDue},
    {"ASBPP_SetTier", n_SetTier},           {"ASBPP_GetStats", n_GetStats},
    {"ASBPP_ReloadConfig", n_ReloadConfig}, {"ASBPP_GetVersion", n_GetVersion},
    {nullptr, nullptr},
};

// ---------------------------------------------------------------------------
// Plugin entry points
// ---------------------------------------------------------------------------

PLUGIN_EXPORT unsigned int PLUGIN_CALL Supports() {
  return SUPPORTS_VERSION | SUPPORTS_AMX_NATIVES;
}

PLUGIN_EXPORT bool PLUGIN_CALL Load(void** /*ppPluginData*/) {
  g_started = std::chrono::steady_clock::now();
  g_config = asbpp::DefaultConfig();
  logprintf("[ASBPP] plugin loaded (core 0.1.0)");
  return true;
}

PLUGIN_EXPORT void PLUGIN_CALL Unload() {
  g_players.clear();
  g_counters.clear();
}

PLUGIN_EXPORT int PLUGIN_CALL AmxLoad(AMX* amx) {
  return amx_Register(amx, g_natives, -1);
}

PLUGIN_EXPORT int PLUGIN_CALL AmxUnload(AMX*) { return AMX_ERR_NONE; }
