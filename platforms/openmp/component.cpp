// ASBPP open.mp component.
// Decision logic lives in src/core; this file only adapts it to the SDK.

#include <sdk.hpp>

#include <Server/Components/Pawn/pawn.hpp>
#include <Server/Components/Pawn/Impl/pawn_natives.hpp>
#include <Server/Components/Pawn/Impl/pawn_impl.hpp>

#include <chrono>
#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

namespace {

// Sync packets seen in the current one-second window.
struct WindowCounter {
  double window_start = 0.0;
  int packets = 0;
};

asbpp::HudClass ToHudClass(int value) {
  switch (value) {
    case 0: return asbpp::HudClass::Critical;
    case 2: return asbpp::HudClass::Cosmetic;
    default: return asbpp::HudClass::Normal;
  }
}

asbpp::ClientClass ToClientClass(int value) {
  switch (value) {
    case 1: return asbpp::ClientClass::Pc;
    case 2: return asbpp::ClientClass::Mobile;
    default: return asbpp::ClientClass::Unknown;
  }
}

}  // namespace

class AsbppComponent final : public IComponent,
                             public PawnEventHandler,
                             public PlayerConnectEventHandler,
                             public CoreEventHandler {
 public:
  PROVIDE_UID(0x4153425050500001ULL);

  ~AsbppComponent() override {
    if (pawn_) pawn_->getEventDispatcher().removeEventHandler(this);
    if (core_) {
      core_->getPlayers().getPlayerConnectDispatcher().removeEventHandler(this);
      core_->getEventDispatcher().removeEventHandler(this);
    }
  }

  StringView componentName() const override { return "ASBPP"; }

  SemanticVersion componentVersion() const override { return SemanticVersion(0, 2, 0); }

  void onLoad(ICore* c) override {
    core_ = c;
    LoadConfig(config_path_, false);
    RebuildEngine();
    core_->getPlayers().getPlayerConnectDispatcher().addEventHandler(this);
    core_->getEventDispatcher().addEventHandler(this);
    setAmxLookups(core_);
    core_->printLn("[ASBPP] loaded, enabled=%d, start_tier=%s, base_radius=%.0f",
                   config_.enabled ? 1 : 0, asbpp::TierName(config_.start_tier),
                   config_.streamer_base_radius_m);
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

  void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason) override { Forget(player); }

  void onAmxLoad(IPawnScript& script) override { pawn_natives::AmxLoad(script.GetAMX()); }

  void onAmxUnload(IPawnScript&) override {}

  void onTick(Microseconds, TimePoint) override {
    if (config_.stats_log_s <= 0 || !engine_ || !core_) return;
    const double now = Now();
    if (now - last_log_s_ < config_.stats_log_s) return;
    last_log_s_ = now;

    const asbpp::TierCounts counts = engine_->Counts();
    core_->printLn("[ASBPP] players=%d minimal=%d low=%d normal=%d high=%d", counts.total(),
                   counts.minimal, counts.low, counts.normal, counts.high);
  }

  void Forget(IPlayer& player) {
    if (!engine_) return;
    engine_->Remove(static_cast<std::uint32_t>(player.getID()));
    counters_.erase(player.getID());
  }

  bool FeedPacket(IPlayer& player, int pawn_ping_ms) {
    if (!config_.enabled || !engine_) return false;
    const double now = Now();
    asbpp::Sample sample;
    const unsigned server_ping = player.getPing();
    sample.ping_ms = server_ping > 0 ? static_cast<double>(server_ping)
                                     : (pawn_ping_ms > 0 ? pawn_ping_ms : 0.0);
    sample.has_ping = sample.ping_ms > 0.0;
    sample.sync_hz = PacketsPerSecond(player.getID(), now);
    sample.loss_pct = PacketLossPercent(player);
    return engine_->OnSample(static_cast<std::uint32_t>(player.getID()), sample, now);
  }

  // Explicit sampler for a timer: the client may stop sending updates while
  // standing still, which would otherwise freeze the score.
  bool FeedSample(IPlayer& player, int ping_ms, float loss_pct) {
    if (!config_.enabled || !engine_) return false;
    const double now = Now();
    asbpp::Sample sample;
    const unsigned server_ping = player.getPing();
    sample.ping_ms = server_ping > 0 ? static_cast<double>(server_ping) : ping_ms;
    sample.has_ping = sample.ping_ms > 0.0;
    sample.sync_hz = PacketsPerSecond(player.getID(), now);
    sample.loss_pct = loss_pct >= 0.0f ? loss_pct : PacketLossPercent(player);
    return engine_->OnSample(static_cast<std::uint32_t>(player.getID()), sample, now);
  }

  double Now() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
  }

  bool ReloadConfig(const std::string& path) {
    const bool ok = LoadConfig(path.empty() ? config_path_ : path, true);
    if (ok) RebuildEngine();
    return ok;
  }

  asbpp::BudgetManager& engine() { return *engine_; }
  const asbpp::Config& config() const { return config_; }

 private:
  void RebuildEngine() {
    engine_ = std::make_unique<asbpp::BudgetManager>(config_.policy, config_.profiles,
                                                     config_.hud_tau_s);
  }

  bool LoadConfig(const std::string& path, bool keep_on_error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      if (keep_on_error) {
        if (core_) core_->printLn("[ASBPP] cannot open %s, keeping current values", path.c_str());
        return false;
      }
      config_ = asbpp::DefaultConfig();
      if (core_) core_->printLn("[ASBPP] %s not found, using defaults", path.c_str());
      return true;
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    const asbpp::ParseResult result = asbpp::ParseConfig(buffer.str());
    if (result.ok()) {
      config_ = result.config;
      return true;
    }
    for (const auto& error : result.errors) {
      if (core_) core_->printLn("[ASBPP] %s: %s", path.c_str(), error.c_str());
    }
    if (core_) core_->printLn("[ASBPP] keeping the previous configuration");
    return false;
  }

  // Server-side packet loss. open.mp reports it per peer; the value is a
  // percentage, so it is clamped rather than rescaled.
  double PacketLossPercent(IPlayer& player) const {
    INetwork* const network = player.getNetworkData().network;
    if (!network) return -1.0;
    const float loss = network->getStatistics(&player).packetloss;
    if (!std::isfinite(loss)) return -1.0;
    return std::min(std::max(static_cast<double>(loss), 0.0), 100.0);
  }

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
  std::string config_path_ = "asbpp.ini";
  double last_log_s_ = 0.0;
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

SCRIPT_API(ASBPP_Sample, bool(IPlayer& player, int pingMs, float lossPct)) {
  return g_asbpp != nullptr && g_asbpp->FeedSample(player, pingMs, lossPct);
}

SCRIPT_API(ASBPP_OnPlayerDisconnect, bool(IPlayer& player)) {
  if (!g_asbpp) return false;
  g_asbpp->Forget(player);
  return true;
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

SCRIPT_API(ASBPP_GetHUDHzFor, float(IPlayer& player, int hudClass)) {
  if (!g_asbpp) return 10.0f;
  return static_cast<float>(
      g_asbpp->engine().HudHzFor(static_cast<std::uint32_t>(player.getID()), ToHudClass(hudClass)));
}

SCRIPT_API(ASBPP_HUDDue, bool(IPlayer& player)) {
  if (!g_asbpp) return true;
  return g_asbpp->engine().HudDue(static_cast<std::uint32_t>(player.getID()), g_asbpp->Now());
}

SCRIPT_API(ASBPP_HUDDueClass, bool(IPlayer& player, int hudClass)) {
  if (!g_asbpp) return true;
  return g_asbpp->engine().HudDueClass(static_cast<std::uint32_t>(player.getID()),
                                       ToHudClass(hudClass), g_asbpp->Now());
}

SCRIPT_API(ASBPP_SetTier, bool(IPlayer& player, int tier)) {
  if (!g_asbpp) return false;
  auto* budget = g_asbpp->engine().Find(static_cast<std::uint32_t>(player.getID()));
  return budget ? budget->ForceTier(asbpp::FromInt(tier)) : false;
}

SCRIPT_API(ASBPP_SetClientClass, bool(IPlayer& player, int clientClass)) {
  if (!g_asbpp) return false;
  auto* budget = g_asbpp->engine().Find(static_cast<std::uint32_t>(player.getID()));
  if (!budget) return false;

  const asbpp::ClientClass cls = ToClientClass(clientClass);
  const asbpp::Tier start = cls == asbpp::ClientClass::Mobile ? asbpp::Tier::Low
                                                              : g_asbpp->config().start_tier;
  return budget->SetClass(cls, start, g_asbpp->config().policy.client_penalty);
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

SCRIPT_API(ASBPP_GetTierCounts, bool(int& minimal, int& low, int& normal, int& high)) {
  if (!g_asbpp) return false;
  const asbpp::TierCounts counts = g_asbpp->engine().Counts();
  minimal = counts.minimal;
  low = counts.low;
  normal = counts.normal;
  high = counts.high;
  return true;
}

SCRIPT_API(ASBPP_GetStreamerBaseRadius, float()) {
  return g_asbpp ? static_cast<float>(g_asbpp->config().streamer_base_radius_m) : 300.0f;
}

SCRIPT_API(ASBPP_ReloadConfig, bool(std::string const& path)) {
  return g_asbpp != nullptr && g_asbpp->ReloadConfig(path);
}

SCRIPT_API(ASBPP_GetVersion, int()) { return 200; }
