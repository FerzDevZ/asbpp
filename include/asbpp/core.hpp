// ASBPP - Adaptive Streaming Budget Per Player
// Portable decision engine. No server SDK, no clock, no I/O: fully unit-testable.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

namespace asbpp {

constexpr int kTierCount = 4;

// Budget tiers, cheapest first. The tier selects a Profile.
enum class Tier : std::uint8_t { Minimal = 0, Low = 1, Normal = 2, High = 3 };

inline int ToInt(Tier t) { return static_cast<int>(t); }
inline Tier FromInt(int v) {
  if (v < 0) v = 0;
  if (v > kTierCount - 1) v = kTierCount - 1;
  return static_cast<Tier>(v);
}
const char* TierName(Tier t);

// What a tier is allowed to consume.
struct Profile {
  float stream_radius_m = 150.0f;  // dynamic-object radius for this player
  std::uint32_t object_hz = 20;    // object position updates per second
  std::uint32_t hud_hz = 10;       // TextDraw/HUD refresh per second
};

// Thresholds and damping. All times in seconds, all rates in Hz.
struct Policy {
  double ping_low_ms = 80.0;
  double ping_high_ms = 220.0;
  double jitter_high_ms = 60.0;
  double reference_sync_hz = 20.0;  // nominal client sync rate; NOT the current tier's

  double w_ping = 0.45;
  double w_jitter = 0.15;
  double w_sync = 0.40;

  double enter_overload = 0.68;  // score at/above which we start degrading
  double exit_overload = 0.35;   // score at/below which we may recover
  double degrade_dwell_s = 3.0;  // must stay overloaded this long
  double recover_dwell_s = 10.0; // must stay healthy this long
  double min_change_interval_s = 5.0;
  double smoothing_tau_s = 1.5;
  double client_penalty = 0.0; // flat score bump for known weak client class
};

// One measurement window (typically 1 s).
struct Sample {
  double ping_ms = 0.0;
  bool has_ping = true;     // false = keep previous ping estimate
  double sync_hz = 0.0;     // packets actually received from this client
};

class PlayerBudget {
 public:
  PlayerBudget(std::uint32_t player_id, const Policy& policy,
               const Profile (&profiles)[kTierCount], Tier start_tier = Tier::Normal);

  // Feed one window. Returns true if the tier changed.
  bool OnSample(const Sample& sample, double now_s);

  // Clamp target tier, returns true if it changed. Used for admin overrides.
  bool ForceTier(Tier target);

  std::uint32_t id() const { return id_; }
  Tier tier() const { return tier_; }
  double score() const { return score_; }
  const Profile& profile() const { return profiles_[ToInt(tier_)]; }
  const Profile& profile_of(Tier t) const { return profiles_[ToInt(t)]; }
  double ping_ms() const { return ping_; }
  double jitter_ms() const { return jitter_; }
  double sync_hz() const { return sync_; }

 private:
  double UpdateEwma(double& state, double value, double dt, double tau) const;

  std::uint32_t id_;
  Policy policy_;
  Profile profiles_[kTierCount];
  Tier tier_;
  double score_ = 0.0;
  double ping_ = 0.0;
  double jitter_ = 0.0;
  double sync_ = 0.0;
  double over_dwell_ = 0.0;
  double under_dwell_ = 0.0;
  double since_change_ = 1e9;
  double last_sample_s_ = -1.0;
  bool has_history_ = false;
};

class BudgetManager {
 public:
  BudgetManager(const Policy& policy, const Profile (&profiles)[kTierCount],
                double hud_tau_s = 1.0);

  PlayerBudget* Add(std::uint32_t player_id, Tier start_tier = Tier::Normal);
  void Remove(std::uint32_t player_id);
  PlayerBudget* Find(std::uint32_t player_id);

  bool OnSample(std::uint32_t player_id, const Sample& sample, double now_s);
  Tier TierOf(std::uint32_t player_id) const;
  const Profile* ProfileOf(std::uint32_t player_id) const;

  // HUD pacing: true at most hud_hz times per second for this player.
  bool HudDue(std::uint32_t player_id, double now_s);

  std::size_t size() const { return players_.size(); }

 private:
  Policy policy_;
  Profile profiles_[kTierCount];
  double hud_tau_s_;
  std::unordered_map<std::uint32_t, PlayerBudget> players_;
  std::unordered_map<std::uint32_t, double> hud_next_due_;
};

}  // namespace asbpp
