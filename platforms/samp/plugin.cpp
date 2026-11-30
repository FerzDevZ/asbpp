// ASBPP legacy SA-MP 0.3.7 plugin.
// Not yet built against the SA-MP plugin SDK; see docs/PLAN.md (M4).
// No hooks: the Pawn include feeds one sample per client sync packet.

#include <amx/amx.h>
#include <plugincommon.h>

#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

namespace {

asbpp::Config g_config;
std::unique_ptr<asbpp::BudgetManager> g_manager;
std::unordered_map<int, double> g_last_seen;
std::unordered_map<int, int> g_last_tier;
std::chrono::steady_clock::time_point g_started;

double Now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_started).count();
}

asbpp::HudClass ToHudClass(int value) {
  switch (value) {
    case 0: return asbpp::HudClass::Critical;
    case 2: return asbpp::HudClass::Cosmetic;
    default: return asbpp::HudClass::Normal;
  }
}

void Rebuild() {
  g_manager = std::make_unique<asbpp::BudgetManager>(g_config.policy, g_config.profiles,
                                                     g_config.hud_tau_s);
  g_last_seen.clear();
}

bool LoadConfig(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "[ASBPP] cannot open %s, keeping current values\n", path.c_str());
    return false;
  }
  std::ostringstream buffer;
  buffer << in.rdbuf();
  const asbpp::ParseResult result = asbpp::ParseConfig(buffer.str());
  if (!result.ok()) {
    for (const auto& error : result.errors) {
      std::fprintf(stderr, "[ASBPP] %s: %s\n", path.c_str(), error.c_str());
    }
    return false;
  }
  g_config = result.config;
  return true;
}

asbpp::PlayerBudget* Player(int player_id) {
  return g_manager ? g_manager->Find(static_cast<std::uint32_t>(player_id)) : nullptr;
}

asbpp::PlayerBudget* Ensure(int player_id) {
  if (!g_manager) return nullptr;
  asbpp::PlayerBudget* p = g_manager->Add(static_cast<std::uint32_t>(player_id),
                                          g_config.start_tier);
  // Drop state for a slot that has been silent for a minute: the client is gone
  // even if the disconnect callback was missed.
  auto it = g_last_seen.find(player_id);
  if (it != g_last_seen.end() && Now() - it->second > 60.0) {
    g_manager->Remove(static_cast<std::uint32_t>(player_id));
    p = g_manager->Add(static_cast<std::uint32_t>(player_id), g_config.start_tier);
  }
  g_last_seen[player_id] = Now();
  return p;
}

}  // namespace

// ---------------------------------------------------------------------------
// Natives
// ---------------------------------------------------------------------------

static cell AMX_NATIVE_CALL n_OnSyncPacket(AMX*, cell* params) {
  if (!g_config.enabled) return 0;
  const int player_id = static_cast<int>(params[1]);
  const int ping_ms = static_cast<int>(params[2]);
  auto* p = Ensure(player_id);
  if (!p) return 0;
  asbpp::Sample sample;
  sample.ping_ms = ping_ms > 0 ? ping_ms : 0.0;
  sample.has_ping = ping_ms > 0;
  sample.loss_pct = -1.0;  // not available through OnPlayerUpdate
  return p->OnSample(sample, Now()) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_Sample(AMX*, cell* params) {
  if (!g_config.enabled) return 0;
  const int player_id = static_cast<int>(params[1]);
  auto* p = Ensure(player_id);
  if (!p) return 0;
  asbpp::Sample sample;
  sample.ping_ms = static_cast<double>(static_cast<int>(params[2]));
  sample.has_ping = sample.ping_ms > 0.0;
  sample.loss_pct = amx_ctof(params[3]);
  return p->OnSample(sample, Now()) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_OnPlayerDisconnect(AMX*, cell* params) {
  const int player_id = static_cast<int>(params[1]);
  if (g_manager) g_manager->Remove(static_cast<std::uint32_t>(player_id));
  g_last_seen.erase(player_id);
  g_last_tier.erase(player_id);
  return 1;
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

static cell AMX_NATIVE_CALL n_GetHUDHzFor(AMX*, cell* params) {
  if (!g_manager) return 10;
  const auto id = static_cast<std::uint32_t>(params[1]);
  return static_cast<cell>(g_manager->HudHzFor(id, ToHudClass(static_cast<int>(params[2]))));
}

static cell AMX_NATIVE_CALL n_HUDDue(AMX*, cell* params) {
  if (!g_manager) return 1;
  return g_manager->HudDue(static_cast<std::uint32_t>(params[1]), Now()) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_HUDDueClass(AMX*, cell* params) {
  if (!g_manager) return 1;
  return g_manager->HudDueClass(static_cast<std::uint32_t>(params[1]),
                                ToHudClass(static_cast<int>(params[2])), Now())
             ? 1
             : 0;
}

static cell AMX_NATIVE_CALL n_SetTier(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  if (!p) return 0;
  return p->ForceTier(asbpp::FromInt(static_cast<int>(params[2]))) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_SetClientClass(AMX*, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  if (!p) return 0;
  const int cls = static_cast<int>(params[2]);
  const asbpp::ClientClass client_class = cls == 1   ? asbpp::ClientClass::Pc
                                          : cls == 2 ? asbpp::ClientClass::Mobile
                                                     : asbpp::ClientClass::Unknown;
  const asbpp::Tier start = client_class == asbpp::ClientClass::Mobile ? asbpp::Tier::Low
                                                                      : g_config.start_tier;
  return p->SetClass(client_class, start, g_config.policy.client_penalty) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_GetStats(AMX* amx, cell* params) {
  auto* p = Player(static_cast<int>(params[1]));
  if (!p) return 0;
  const cell values[4] = {static_cast<cell>(p->ping_ms()), static_cast<cell>(p->jitter_ms()),
                          static_cast<cell>(p->score() * 100.0 + 0.5),
                          asbpp::ToInt(p->tier())};
  for (int i = 0; i < 4; ++i) {
    cell* out = nullptr;
    if (amx_GetAddr(amx, params[2 + i], &out) != AMX_ERR_NONE || !out) return 0;
    *out = values[i];
  }
  return 1;
}

static cell AMX_NATIVE_CALL n_GetTierCounts(AMX* amx, cell* params) {
  if (!g_manager) return 0;
  const asbpp::TierCounts counts = g_manager->Counts();
  const cell values[4] = {counts.minimal, counts.low, counts.normal, counts.high};
  for (int i = 0; i < 4; ++i) {
    cell* out = nullptr;
    if (amx_GetAddr(amx, params[1 + i], &out) != AMX_ERR_NONE || !out) return 0;
    *out = values[i];
  }
  return 1;
}

static cell AMX_NATIVE_CALL n_GetStreamerBaseRadius(AMX*, cell*) {
  const float base = static_cast<float>(g_config.streamer_base_radius_m);
  return amx_ftoc(base);
}

static cell AMX_NATIVE_CALL n_ReloadConfig(AMX* amx, cell* params) {
  cell* addr = nullptr;
  if (amx_GetAddr(amx, params[1], &addr) != AMX_ERR_NONE || !addr) return 0;
  int length = 0;
  if (amx_StrLen(addr, &length) != AMX_ERR_NONE || length <= 0) return 0;

  std::string path(static_cast<std::size_t>(length), '\0');
  if (amx_GetString(path.data(), addr, 0, static_cast<std::size_t>(length) + 1) != AMX_ERR_NONE) {
    return 0;
  }
  if (!LoadConfig(path)) return 0;
  Rebuild();
  std::fprintf(stderr, "[ASBPP] configuration reloaded from %s\n", path.c_str());
  return 1;
}

static cell AMX_NATIVE_CALL n_GetVersion(AMX*, cell*) { return 200; }

static AMX_NATIVE_INFO g_natives[] = {
    {"ASBPP_OnSyncPacket", n_OnSyncPacket},
    {"ASBPP_Sample", n_Sample},
    {"ASBPP_OnPlayerDisconnect", n_OnPlayerDisconnect},
    {"ASBPP_GetTier", n_GetTier},
    {"ASBPP_GetScore", n_GetScore},
    {"ASBPP_GetStreamRadius", n_GetStreamRadius},
    {"ASBPP_GetHUDHz", n_GetHUDHz},
    {"ASBPP_GetHUDHzFor", n_GetHUDHzFor},
    {"ASBPP_HUDDue", n_HUDDue},
    {"ASBPP_HUDDueClass", n_HUDDueClass},
    {"ASBPP_SetTier", n_SetTier},
    {"ASBPP_SetClientClass", n_SetClientClass},
    {"ASBPP_GetStats", n_GetStats},
    {"ASBPP_GetTierCounts", n_GetTierCounts},
    {"ASBPP_GetStreamerBaseRadius", n_GetStreamerBaseRadius},
    {"ASBPP_ReloadConfig", n_ReloadConfig},
    {"ASBPP_GetVersion", n_GetVersion},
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
  // A missing file is not fatal; the defaults are usable.
  LoadConfig("asbpp.ini");
  Rebuild();
  std::fprintf(stderr, "[ASBPP] plugin loaded (0.2.0), base_radius=%.0f\n",
               g_config.streamer_base_radius_m);
  return true;
}

PLUGIN_EXPORT void PLUGIN_CALL Unload() {
  g_manager.reset();
  g_last_seen.clear();
  g_last_tier.clear();
}

PLUGIN_EXPORT int PLUGIN_CALL AmxLoad(AMX* amx) {
  return amx_Register(amx, g_natives, -1);
}

PLUGIN_EXPORT int PLUGIN_CALL AmxUnload(AMX*) { return AMX_ERR_NONE; }
