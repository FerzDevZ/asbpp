#include "asbpp/core.hpp"

#include <algorithm>
#include <cmath>

namespace asbpp {
namespace {

constexpr double kEpsilon = 1e-9;
constexpr double kWindowS = 60.0;

double Clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

double Alpha(double dt, double tau) {
  if (tau <= kEpsilon) return 1.0;
  return 1.0 - std::exp(-dt / tau);
}

}  // namespace

const char* TierName(Tier t) {
  switch (t) {
    case Tier::Minimal: return "minimal";
    case Tier::Low:     return "low";
    case Tier::Normal:  return "normal";
    case Tier::High:    return "high";
  }
  return "unknown";
}

int TierCounts::of(Tier t) const {
  switch (t) {
    case Tier::Minimal: return minimal;
    case Tier::Low:     return low;
    case Tier::Normal:  return normal;
    case Tier::High:    return high;
  }
  return 0;
}

PlayerBudget::PlayerBudget(std::uint32_t player_id, const Policy& policy,
                           const Profile (&profiles)[kTierCount], Tier start_tier)
    : id_(player_id),
      policy_(policy),
      profiles_{profiles[0], profiles[1], profiles[2], profiles[3]},
      tier_(FromInt(ToInt(start_tier))) {}

double PlayerBudget::UpdateEwma(double& state, double value, double dt, double tau) const {
  state += Alpha(dt, tau) * (value - state);
  return state;
}

bool PlayerBudget::RateLimitAllows(double now_s) {
  if (policy_.max_changes_per_minute <= 0) return true;
  if (window_start_s_ < 0.0 || now_s - window_start_s_ >= kWindowS) {
    window_start_s_ = now_s;
    changes_in_window_ = 0;
  }
  return changes_in_window_ < policy_.max_changes_per_minute;
}

void PlayerBudget::RecordChange(double now_s) {
  ++changes_in_window_;
  if (window_start_s_ < 0.0) window_start_s_ = now_s;
}

bool PlayerBudget::OnSample(const Sample& sample, double now_s) {
  if (!has_history_) {
    last_sample_s_ = now_s;
    first_sample_s_ = now_s;
    has_history_ = true;
    if (sample.has_ping) ping_ = sample.ping_ms;
    sync_ = sample.sync_hz;
    if (sample.loss_pct >= 0.0) {
      loss_ = sample.loss_pct;
      has_loss_ = true;
    }
    samples_seen_ = 1;
    // Baseline only. It must not trigger a change, and it must not consume the
    // change cooldown either.
    since_change_ = policy_.min_change_interval_s;
    return false;
  }

  double dt = now_s - last_sample_s_;
  if (dt < kEpsilon) dt = kEpsilon;
  last_sample_s_ = now_s;
  since_change_ += dt;
  seen_for_s_ = now_s - first_sample_s_;
  ++samples_seen_;

  if (sample.has_ping) {
    const double previous = ping_;
    UpdateEwma(ping_, sample.ping_ms, dt, policy_.smoothing_tau_s);
    UpdateEwma(jitter_, std::fabs(sample.ping_ms - previous), dt, policy_.smoothing_tau_s);
  }
  UpdateEwma(sync_, sample.sync_hz, dt, policy_.smoothing_tau_s);
  if (sample.loss_pct >= 0.0) {
    UpdateEwma(loss_, sample.loss_pct, dt, policy_.smoothing_tau_s);
    has_loss_ = true;
  }

  const double ping_span = std::max(policy_.ping_high_ms - policy_.ping_low_ms, kEpsilon);
  const double ping_score = Clamp01((ping_ - policy_.ping_low_ms) / ping_span);
  const double jitter_score = Clamp01(jitter_ / std::max(policy_.jitter_high_ms, kEpsilon));
  const double sync_score =
      Clamp01(1.0 - sync_ / std::max(policy_.reference_sync_hz, kEpsilon));

  double weighted = policy_.w_ping * ping_score + policy_.w_jitter * jitter_score +
                    policy_.w_sync * sync_score;
  double weight_sum = policy_.w_ping + policy_.w_jitter + policy_.w_sync;
  if (has_loss_) {
    weighted += policy_.w_loss * Clamp01(loss_ / std::max(policy_.loss_high_pct, kEpsilon));
    weight_sum += policy_.w_loss;
  }
  score_ = Clamp01(weighted / std::max(weight_sum, kEpsilon) + class_penalty_);

  if (score_ >= policy_.enter_overload) {
    over_dwell_ += dt;
    under_dwell_ = 0.0;
  } else if (score_ <= policy_.exit_overload) {
    under_dwell_ += dt;
    over_dwell_ = 0.0;
  } else {
    over_dwell_ = 0.0;
    under_dwell_ = 0.0;
  }

  if (!warmed_up()) return false;
  if (since_change_ < policy_.min_change_interval_s) return false;
  if (!RateLimitAllows(now_s)) return false;

  if (over_dwell_ >= policy_.degrade_dwell_s) {
    const int next = ToInt(tier_) - 1;
    if (next < 0) {
      over_dwell_ = policy_.degrade_dwell_s;
      return false;
    }
    tier_ = FromInt(next);
    over_dwell_ = under_dwell_ = 0.0;
    since_change_ = 0.0;
    RecordChange(now_s);
    return true;
  }

  if (under_dwell_ >= policy_.recover_dwell_s) {
    const int next = ToInt(tier_) + 1;
    if (next > kTierCount - 1) {
      under_dwell_ = policy_.recover_dwell_s;
      return false;
    }
    tier_ = FromInt(next);
    over_dwell_ = under_dwell_ = 0.0;
    since_change_ = 0.0;
    RecordChange(now_s);
    return true;
  }

  return false;
}

bool PlayerBudget::ForceTier(Tier target) {
  const Tier clamped = FromInt(ToInt(target));
  if (clamped == tier_) return false;
  tier_ = clamped;
  over_dwell_ = under_dwell_ = 0.0;
  since_change_ = 0.0;
  return true;
}

bool PlayerBudget::SetClass(ClientClass cls, Tier start_tier, double penalty) {
  class_penalty_ = cls == ClientClass::Unknown ? 0.0 : penalty;
  score_ = Clamp01(score_ + class_penalty_);
  if (cls == ClientClass::Unknown) return false;
  return ForceTier(start_tier);
}

BudgetManager::BudgetManager(const Policy& policy, const Profile (&profiles)[kTierCount],
                             double hud_tau_s)
    : policy_(policy),
      profiles_{profiles[0], profiles[1], profiles[2], profiles[3]} {
  (void)hud_tau_s;  // pacing is fixed per class; kept for source compatibility
}

PlayerBudget* BudgetManager::Add(std::uint32_t player_id, Tier start_tier) {
  auto it = players_.find(player_id);
  if (it != players_.end()) return &it->second;
  auto res = players_.emplace(player_id, PlayerBudget(player_id, policy_, profiles_, start_tier));
  return &res.first->second;
}

void BudgetManager::Remove(std::uint32_t player_id) {
  players_.erase(player_id);
  for (auto& slot : hud_next_due_) slot.erase(player_id);
}

PlayerBudget* BudgetManager::Find(std::uint32_t player_id) {
  auto it = players_.find(player_id);
  return it == players_.end() ? nullptr : &it->second;
}

bool BudgetManager::OnSample(std::uint32_t player_id, const Sample& sample, double now_s) {
  PlayerBudget* p = Find(player_id);
  if (!p) p = Add(player_id);
  return p->OnSample(sample, now_s);
}

Tier BudgetManager::TierOf(std::uint32_t player_id) const {
  auto it = players_.find(player_id);
  return it == players_.end() ? Tier::Normal : it->second.tier();
}

const Profile* BudgetManager::ProfileOf(std::uint32_t player_id) const {
  auto it = players_.find(player_id);
  return it == players_.end() ? nullptr : &it->second.profile();
}

double BudgetManager::HudHzFor(std::uint32_t player_id, HudClass cls) const {
  auto it = players_.find(player_id);
  const double base = it == players_.end() ? 10.0 : static_cast<double>(it->second.profile().hud_hz);
  switch (cls) {
    case HudClass::Critical: return base * 2.0;
    case HudClass::Normal:   return base;
    case HudClass::Cosmetic: return std::max(base * 0.5, 1.0);
  }
  return base;
}

bool BudgetManager::HudDue(std::uint32_t player_id, double now_s) {
  return HudDueClass(player_id, HudClass::Normal, now_s);
}

bool BudgetManager::HudDueClass(std::uint32_t player_id, HudClass cls, double now_s) {
  if (players_.find(player_id) == players_.end()) return true;
  int slot = static_cast<int>(cls);
  if (slot < 0) slot = 0;
  if (slot >= kHudClassCount) slot = kHudClassCount - 1;
  return Pace(player_id, slot, HudHzFor(player_id, cls), now_s);
}

bool BudgetManager::Pace(std::uint32_t player_id, int slot, double hz, double now_s) {
  const double period = 1.0 / std::max(hz, 1.0);
  double& due = hud_next_due_[slot][player_id];
  if (due == 0.0) {
    due = now_s + period;
    return true;
  }
  if (now_s + kEpsilon < due) return false;
  // Re-anchor to the grid so a slow loop cannot drift below the target rate.
  due += period;
  if (due < now_s) due = now_s + period;
  return true;
}

TierCounts BudgetManager::Counts() const {
  TierCounts counts;
  for (const auto& entry : players_) {
    switch (entry.second.tier()) {
      case Tier::Minimal: ++counts.minimal; break;
      case Tier::Low:     ++counts.low; break;
      case Tier::Normal:  ++counts.normal; break;
      case Tier::High:    ++counts.high; break;
    }
  }
  return counts;
}

}  // namespace asbpp
