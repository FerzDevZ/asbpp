// ASBPP - open.mp component adapter.
//
// Status: adapter skeleton. The decision logic lives in src/core and is fully
// unit-tested; this file is the thin layer that maps it onto open.mp's C++ SDK.
// Build it with -DASBPP_OPENMP_SDK=<path to open.mp SDK>, see CMakeLists.txt.
// Two SDK touch points are marked TODO(verify): ping retrieval and the client
// version accessor. Everything else uses stable 1.6-era interfaces.

#include <Server/Components/Pawn/pawn.hpp>
#include <Server/Components/Players/IPlayer.hpp>
#include <Server/Components/Players/IPlayers.hpp>
#include <Server/Components/Console/console.hpp>
#include <sdk.hpp>

#include <chrono>
#include <memory>
#include <string>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

namespace {

// One runtime instance of the engine, shared by every native.
class AsbppComponent final : public IComponent {
 public:
  PROVIDE_UID(0x41534250);  // "ASBP" - replace with the UID from open.mp/uid

  asbpp::BudgetManager& engine() { return *engine_; }

  // -- IComponent -----------------------------------------------------------
  StringView componentName() const override { return "ASBPP"; }
  SemanticVersion componentVersion() const override { return SemanticVersion(0, 1, 0); }

  void onLoad(ICore* c) override {
    core_ = c;
    LoadConfig();
    engine_ = std::make_unique<asbpp::BudgetManager>(
        config_.policy, config_.profiles, config_.hud_tau_s);
    core_->getPlayers().getEventDispatcher().addEventHandler(this);
    core_->printLn("[ASBPP] loaded, enabled=%d start_tier=%s", config_.enabled ? 1 : 0,
                   asbpp::TierName(config_.start_tier));
  }

  void onFree() override {
    if (core_) core_->getPlayers().getEventDispatcher().removeEventHandler(this);
    engine_.reset();
  }

  // -- Player events --------------------------------------------------------
  void onPlayerConnect(IPlayer& player) override {
    if (!config_.enabled) return;
    engine_->Add(player.getID(), config_.start_tier);
  }

  void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason) override {
    engine_->Remove(player.getID());
  }

  // -- Native surface -------------------------------------------------------
  bool FeedPacket(IPlayer& player, int ping_ms) {
    if (!config_.enabled) return false;
    const double now = Now();
    asbpp::Sample s;
    // TODO(verify): prefer the server-side value when the SDK exposes it
    // (IPlayer::getPing()); the Pawn-supplied number is a safe fallback.
    s.ping_ms = static_cast<double>(ping_ms > 0 ? ping_ms : 0);
    s.has_ping = ping_ms > 0;
    s.sync_hz = PacketsPerSecond(player.getID(), now);
    return engine_->OnSample(player.getID(), s, now);
  }

  asbpp::Config& config() { return config_; }

  void LoadConfig() {
    std::string text;
    // The component reads asbpp.ini from the server root; missing file = defaults.
    if (ReadFile("asbpp.ini", &text)) {
      asbpp::ParseResult r = asbpp::ParseConfig(text);
      if (r.ok()) {
        config_ = r.config;
      } else {
        for (const auto& e : r.errors)
          core_->printLn("[ASBPP] config error: %s", e.c_str());
        core_->printLn("[ASBPP] keeping previous configuration");
      }
    } else {
      config_ = asbpp::DefaultConfig();
    }
  }

  double Now() const {
    using clock = std::chrono::steady_clock;
    return std::chrono::duration<double>(clock::now() - started_).count();
  }

 private:
  // Counts the OnPlayerUpdate packets we have seen for a player and turns the
  // delta into Hz once per second. No timers, no allocations per packet.
  double PacketsPerSecond(int player_id, double now) {
    auto& st = counters_[player_id];
    if (st.window_start == 0.0) st.window_start = now;
    ++st.packets;
    const double elapsed = now - st.window_start;
    if (elapsed < 1.0) {
      // Extrapolate so a slow window still yields a usable rate.
      return static_cast<double>(st.packets) / (elapsed > 0.01 ? elapsed : 0.01);
    }
    const double hz = static_cast<double>(st.packets) / elapsed;
    st.packets = 0;
    st.window_start = now;
    return hz;
  }

  struct Counter {
    double window_start = 0.0;
    int packets = 0;
  };

  ICore* core_ = nullptr;
  asbpp::Config config_;
  std::unique_ptr<asbpp::BudgetManager> engine_;
  std::unordered_map<int, Counter> counters_;
  const std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
};

AsbppComponent* g_component = nullptr;

IPlayer* FindPlayer(int player_id) {
  if (!g_component) return nullptr;
  return core_get_players()->get(player_id);
}

}  // namespace

// ---------------------------------------------------------------------------
// Pawn natives. Registered by the component through PROVIDE_PAWN.
// ---------------------------------------------------------------------------

SCRIPT_API(ASBPP_OnSyncPacket, bool(int playerId, int pingMs)) {
  if (!g_component) return 0;
  IPlayer* p = FindPlayer(playerId);
  return p ? g_component->FeedPacket(*p, pingMs) : false;
}

SCRIPT_API(ASBPP_GetTier, int(int playerId)) {
  if (!g_component) return asbpp::ToInt(asbpp::Tier::Normal);
  return asbpp::ToInt(g_component->engine().TierOf(playerId));
}

SCRIPT_API(ASBPP_GetScore, int(int playerId)) {
  if (!g_component) return 0;
  auto* p = g_component->engine().Find(playerId);
  return p ? static_cast<int>(p->score() * 100.0 + 0.5) : 0;
}

SCRIPT_API(ASBPP_GetStreamRadius, float(int playerId)) {
  static const asbpp::Profile kFallback{150.0f, 20, 10};
  const asbpp::Profile* prof = g_component ? g_component->engine().ProfileOf(playerId) : nullptr;
  return prof ? prof->stream_radius_m : kFallback.stream_radius_m;
}

SCRIPT_API(ASBPP_GetHUDHz, int(int playerId)) {
  const asbpp::Profile* prof = g_component ? g_component->engine().ProfileOf(playerId) : nullptr;
  return prof ? static_cast<int>(prof->hud_hz) : 10;
}

SCRIPT_API(ASBPP_HUDDue, bool(int playerId)) {
  if (!g_component) return true;
  return g_component->engine().HudDue(playerId, g_component->Now());
}

SCRIPT_API(ASBPP_SetTier, bool(int playerId, int tier)) {
  if (!g_component) return 0;
  auto* p = g_component->engine().Find(playerId);
  return p ? p->ForceTier(asbpp::FromInt(tier)) : false;
}

SCRIPT_API(ASBPP_GetStats, bool(int playerId, int& ping, int& jitter, int& score, int& tier)) {
  if (!g_component) return 0;
  auto* p = g_component->engine().Find(playerId);
  if (!p) return 0;
  ping = static_cast<int>(p->ping_ms());
  jitter = static_cast<int>(p->jitter_ms());
  score = static_cast<int>(p->score() * 100.0 + 0.5);
  tier = asbpp::ToInt(p->tier());
  return true;
}

SCRIPT_API(ASBPP_ReloadConfig, bool(std::string const& path)) {
  (void)path;  // single-file v1: always asbpp.ini
  if (!g_component) return 0;
  g_component->LoadConfig();
  return true;
}

SCRIPT_API(ASBPP_GetVersion, int()) { return 100; }  // 0.1.0

// open.mp entry point ------------------------------------------------------
extern "C" IComponent* createComponent() {
  static AsbppComponent instance;
  g_component = &instance;
  return &instance;
}
