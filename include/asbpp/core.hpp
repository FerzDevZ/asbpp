// ASBPP decision engine.
// Portable: no SDK, no clock, no I/O. Time is passed in, so tests are exact.
#pragma once

#include <cstdint>
#include <unordered_map>

namespace asbpp {

constexpr int kTierCount = 4;
constexpr int kHudClassCount = 3;

// Budget tiers, cheapest first.
enum class Tier : std::uint8_t { Minimal = 0, Low = 1, Normal = 2, High = 3 };

inline int ToInt(Tier t) { return static_cast<int>(t); }
inline Tier FromInt(int v) {
  if (v < 0) v = 0;
  if (v > kTierCount - 1) v = kTierCount - 1;
  return static_cast<Tier>(v);
}
const char* TierName(Tier t);

// HUD priority classes. Only the refresh rate differs.
enum class HudClass : std::uint8_t { Critical = 0, Normal = 1, Cosmetic = 2 };

enum class ClientClass : std::uint8_t { Unknown = 0, Pc = 1, Mobile = 2 };

// What a tier controls. Object update rate is absent on purpose: the streamer
// has no per-player update rate, only a radius multiplier.
struct Profile {
  float stream_radius_m = 150.0f;
  std::uint32_t hud_hz = 10;
};

// Thresholds and damping. Times in seconds, rates in Hz, loss in percent.
struct Policy {
  double ping_low_ms = 80.0;
  double ping_high_ms = 220.0;
  double jitter_high_ms = 60.0;
  double loss_high_pct = 5.0;
  double reference_sync_hz = 20.0;  // nominal client sync rate, not the tier target

  double w_ping = 0.35;
  double w_jitter = 0.10;
  double w_sync = 0.30;
  double w_loss = 0.25;

  double enter_overload = 0.68;
  double exit_overload = 0.35;
  double degrade_dwell_s = 3.0;
  double recover_dwell_s = 10.0;
  double min_change_interval_s = 5.0;
  double smoothing_tau_s = 1.5;

  // No change before this much time and this many samples have been seen.
  double warmup_s = 5.0;
  int warmup_samples = 5;
  // Hard cap, protects against a pathological link oscillating every dwell.
  int max_changes_per_minute = 6;

  double client_penalty = 0.0;
};

// One measurement window, normally one second.
struct Sample {
  double ping_ms = 0.0;
  bool has_ping = true;   // false: keep the previous estimate
  double sync_hz = 0.0;   // sync packets seen in this window
  double loss_pct = -1.0; // negative: unknown, weight is redistributed
};

class PlayerBudget {
 public:
  PlayerBudget(std::uint32_t player_id, const Policy& policy,
               const Profile (&profiles)[kTierCount], Tier start_tier = Tier::Normal);

  bool OnSample(const Sample& sample, double now_s);
  bool ForceTier(Tier target);

  // Starting tier and score penalty for a detected client class.
  bool SetClass(ClientClass cls, Tier start_tier, double penalty);

  std::uint32_t id() const { return id_; }
  Tier tier() const { return tier_; }
  double score() const { return score_; }
  const Profile& profile() const { return profiles_[ToInt(tier_)]; }
  const Profile& profile_of(Tier t) const { return profiles_[ToInt(t)]; }
  double ping_ms() const { return ping_; }
  double jitter_ms() const { return jitter_; }
  double sync_hz() const { return sync_; }
  double loss_pct() const { return loss_; }
  int changes_last_minute() const { return changes_in_window_; }
  bool warmed_up() const { return samples_seen_ >= policy_.warmup_samples &&
                                  seen_for_s_ >= policy_.warmup_s; }

 private:
  double UpdateEwma(double& state, double value, double dt, double tau) const;
  bool RateLimitAllows(double now_s);
  void RecordChange(double now_s);

  std::uint32_t id_;
  Policy policy_;
  Profile profiles_[kTierCount];
  Tier tier_;

  double score_ = 0.0;
  double ping_ = 0.0;
  double jitter_ = 0.0;
  double sync_ = 0.0;
  double loss_ = 0.0;
  bool has_loss_ = false;

  double over_dwell_ = 0.0;
  double under_dwell_ = 0.0;
  double since_change_ = 1e9;
  double last_sample_s_ = -1.0;
  bool has_history_ = false;

  int samples_seen_ = 0;
  double first_sample_s_ = -1.0;
  double seen_for_s_ = 0.0;

  int changes_in_window_ = 0;
  double window_start_s_ = -1.0;

  double class_penalty_ = 0.0;
};

struct TierCounts {
  int minimal = 0;
  int low = 0;
  int normal = 0;
  int high = 0;
  int total() const { return minimal + low + normal + high; }
  int of(Tier t) const;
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

  // HUD pacing. Critical runs at twice the tier rate, cosmetic at half.
  bool HudDue(std::uint32_t player_id, double now_s);
  bool HudDueClass(std::uint32_t player_id, HudClass cls, double now_s);
  double HudHzFor(std::uint32_t player_id, HudClass cls) const;

  TierCounts Counts() const;

  std::size_t size() const { return players_.size(); }

 private:
  bool Pace(std::uint32_t player_id, int slot, double hz, double now_s);

  Policy policy_;
  Profile profiles_[kTierCount];
  std::unordered_map<std::uint32_t, PlayerBudget> players_;
  std::unordered_map<std::uint32_t, double> hud_next_due_[kHudClassCount];
};

}  // namespace asbpp
