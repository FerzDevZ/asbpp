// ASBPP open.mp component.
// Decision logic lives in src/core; this file only adapts it to the SDK.

#include <sdk.hpp>

#include <Server/Components/Pawn/pawn.hpp>
#include <Server/Components/Pawn/Impl/pawn_natives.hpp>
#include <Server/Components/Pawn/Impl/pawn_impl.hpp>

#include <chrono>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

namespace {

// Sync packets seen in the current window.
struct WindowCounter {
  double window_start = 0.0;
  int packets = 0;
};

}  // namespace

class AsbppComponent final : public IComponent,
                             public PawnEventHandler,
                             public PlayerConnectEventHandler {
 public:
  PROVIDE_UID(0x4153425050500001ULL);

  ~AsbppComponent() override {
    if (pawn_) pawn_->getEventDispatcher().removeEventHandler(this);
    if (core_) core_->getPlayers().getPlayerConnectDispatcher().removeEventHandler(this);
  }

  StringView componentName() const override { return "ASBPP"; }

  SemanticVersion componentVersion() const override { return SemanticVersion(0, 1, 0); }

  void onLoad(ICore* c) override {
    core_ = c;
    LoadConfig();
    engine_ = std::make_unique<asbpp::BudgetManager>(config_.policy, config_.profiles,
                                                     config_.hud_tau_s);
    core_->getPlayers().getPlayerConnectDispatcher().addEventHandler(this);
    setAmxLookups(core_);
    core_->printLn("[ASBPP] loaded, enabled=%d, start_tier=%s", config_.enabled ? 1 : 0,
                   asbpp::TierName(config_.start_tier));
  }

  void onInit(IComponentList* components) override {
    pawn_ = components->queryComponent<IPawnComponent>();
    if (!pawn_) return;
    setAmxFunctions(pawn_->getAmxFunctions());
    setAmxLookups(components);
    pawn_->getEventDispatcher().addEventHandler(this);
  }

  void onFree(IComponent* component) override {
    if (component != pawn_) return;
    pawn_->getEventDispatcher().removeEventHandler(this);
    pawn_ = nullptr;
    setAmxFunctions();
    setAmxLookups();
  }

  void free() override { delete this; }

  void reset() override {}

  void onPlayerConnect(IPlayer& player) override {
    if (!config_.enabled) return;
    engine_->Add(static_cast<std::uint32_t>(player.getID()), config_.start_tier);
  }

  void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason) override {
    engine_->Remove(static_cast<std::uint32_t>(player.getID()));
    counters_.erase(player.getID());
  }

  void onAmxLoad(IPawnScript& script) override { pawn_natives::AmxLoad(script.GetAMX()); }

  void onAmxUnload(IPawnScript&) override {}

  bool FeedPacket(IPlayer& player, int pawn_ping_ms) {
    if (!config_.enabled || !engine_) return false;
    const double now = Now();
    asbpp::Sample sample;
    const unsigned server_ping = player.getPing();
    sample.ping_ms = server_ping > 0 ? static_cast<double>(server_ping)
                                     : (pawn_ping_ms > 0 ? pawn_ping_ms : 0);
    sample.has_ping = sample.ping_ms > 0.0;
    sample.sync_hz = PacketsPerSecond(player.getID(), now);
    return engine_->OnSample(static_cast<std::uint32_t>(player.getID()), sample, now);
  }

  double Now() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
  }

  void LoadConfig() {
    std::ifstream in("asbpp.ini", std::ios::binary);
    if (!in) {
      config_ = asbpp::DefaultConfig();
      return;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();

    const asbpp::ParseResult result = asbpp::ParseConfig(buffer.str());
    if (result.ok()) {
      config_ = result.config;
      return;
    }
    for (const auto& error : result.errors) {
      if (core_) core_->printLn("[ASBPP] config error: %s", error.c_str());
    }
    if (core_) core_->printLn("[ASBPP] keeping the previous configuration");
  }

  asbpp::BudgetManager& engine() { return *engine_; }

 private:
  double PacketsPerSecond(int player_id, double now) {
    WindowCounter& counter = counters_[player_id];
    if (counter.window_start == 0.0) counter.window_start = now;
    ++counter.packets;

    const double elapsed = now - counter.window_start;
    if (elapsed < 1.0) return counter.packets / (elapsed > 0.01 ? elapsed : 0.01);

    const double hz = counter.packets / elapsed;
    counter.packets = 0;
    counter.window_start = now;
    return hz;
  }

  ICore* core_ = nullptr;
  IPawnComponent* pawn_ = nullptr;
  asbpp::Config config_;
  std::unique_ptr<asbpp::BudgetManager> engine_;
  std::unordered_map<int, WindowCounter> counters_;
  const std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
};

static AsbppComponent* g_asbpp = nullptr;

COMPONENT_ENTRY_POINT() {
  g_asbpp = new AsbppComponent();
  return g_asbpp;
}

// Natives. `IPlayer&` is resolved from playerid by pawn-natives.

SCRIPT_API(ASBPP_OnSyncPacket, bool(IPlayer& player, int pingMs)) {
  return g_asbpp != nullptr && g_asbpp->FeedPacket(player, pingMs);
}

SCRIPT_API(ASBPP_GetTier, int(IPlayer& player)) {
  if (!g_asbpp) return asbpp::ToInt(asbpp::Tier::Normal);
  return asbpp::ToInt(g_asbpp->engine().TierOf(static_cast<std::uint32_t>(player.getID())));
}

SCRIPT_API(ASBPP_GetScore, int(IPlayer& player)) {
  if (!g_asbpp) return 0;
  const auto* budget = g_asbpp->engine().Find(static_cast<std::uint32_t>(player.getID()));
  return budget ? static_cast<int>(budget->score() * 100.0 + 0.5) : 0;
}

SCRIPT_API(ASBPP_GetStreamRadius, float(IPlayer& player)) {
  const asbpp::Profile* profile = g_asbpp
                                      ? g_asbpp->engine().ProfileOf(
                                            static_cast<std::uint32_t>(player.getID()))
                                      : nullptr;
  return profile ? profile->stream_radius_m : 150.0f;
}

SCRIPT_API(ASBPP_GetHUDHz, int(IPlayer& player)) {
  const asbpp::Profile* profile = g_asbpp
                                      ? g_asbpp->engine().ProfileOf(
                                            static_cast<std::uint32_t>(player.getID()))
                                      : nullptr;
  return profile ? static_cast<int>(profile->hud_hz) : 10;
}

SCRIPT_API(ASBPP_HUDDue, bool(IPlayer& player)) {
  if (!g_asbpp) return true;
  return g_asbpp->engine().HudDue(static_cast<std::uint32_t>(player.getID()), g_asbpp->Now());
}

SCRIPT_API(ASBPP_SetTier, bool(IPlayer& player, int tier)) {
  if (!g_asbpp) return false;
  auto* budget = g_asbpp->engine().Find(static_cast<std::uint32_t>(player.getID()));
  return budget ? budget->ForceTier(asbpp::FromInt(tier)) : false;
}

SCRIPT_API(ASBPP_GetStats, bool(IPlayer& player, int& ping, int& jitter, int& score, int& tier)) {
  if (!g_asbpp) return false;
  auto* budget = g_asbpp->engine().Find(static_cast<std::uint32_t>(player.getID()));
  if (!budget) return false;
  ping = static_cast<int>(budget->ping_ms());
  jitter = static_cast<int>(budget->jitter_ms());
  score = static_cast<int>(budget->score() * 100.0 + 0.5);
  tier = asbpp::ToInt(budget->tier());
  return true;
}

SCRIPT_API(ASBPP_ReloadConfig, bool(std::string const& path)) {
  (void)path;  // 0.1 reads asbpp.ini only
  if (!g_asbpp) return false;
  g_asbpp->LoadConfig();
  return true;
}

SCRIPT_API(ASBPP_GetVersion, int()) { return 100; }
