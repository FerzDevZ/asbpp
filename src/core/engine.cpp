#include "asbpp/core.hpp"

#include <algorithm>
#include <cmath>

namespace asbpp {
namespace {

constexpr double kEpsilon = 1e-9;

double Clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

// Smoothing factor for an exponential moving average over `dt` with time
// constant `tau`. dt >= tau collapses to "take the new value".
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

bool PlayerBudget::OnSample(const Sample& sample, double now_s) {
  if (!has_history_) {
    last_sample_s_ = now_s;
    has_history_ = true;
    if (sample.has_ping) ping_ = sample.ping_ms;
    sync_ = sample.sync_hz;
    // First window establishes a baseline and must not trigger a change, but it
    // must not eat into the change interval either: the dwell alone decides how
    // fast the very first degrade can happen.
    since_change_ = policy_.min_change_interval_s;
    return false;
  }

  double dt = now_s - last_sample_s_;
  if (dt < kEpsilon) dt = kEpsilon;
  last_sample_s_ = now_s;
  since_change_ += dt;

  if (sample.has_ping) {
    const double previous = ping_;
    UpdateEwma(ping_, sample.ping_ms, dt, policy_.smoothing_tau_s);
    // Jitter = smoothed absolute deviation, so a single spike cannot degrade a
    // player on its own; a noisy link can.
    UpdateEwma(jitter_, std::fabs(sample.ping_ms - previous), dt, policy_.smoothing_tau_s);
  }
  UpdateEwma(sync_, sample.sync_hz, dt, policy_.smoothing_tau_s);

  const double ping_span = std::max(policy_.ping_high_ms - policy_.ping_low_ms, kEpsilon);
  const double ping_score = Clamp01((ping_ - policy_.ping_low_ms) / ping_span);
  const double jitter_score = Clamp01(jitter_ / std::max(policy_.jitter_high_ms, kEpsilon));
  const double sync_ref = std::max(policy_.reference_sync_hz, kEpsilon);
  const double sync_score = Clamp01(1.0 - sync_ / sync_ref);

  const double weight_sum =
      std::max(policy_.w_ping + policy_.w_jitter + policy_.w_sync, kEpsilon);
  score_ = Clamp01((policy_.w_ping * ping_score + policy_.w_jitter * jitter_score +
                    policy_.w_sync * sync_score) /
                   weight_sum);
  score_ = Clamp01(score_ + policy_.client_penalty);

  if (score_ >= policy_.enter_overload) {
    over_dwell_ += dt;
    under_dwell_ = 0.0;
  } else if (score_ <= policy_.exit_overload) {
    under_dwell_ += dt;
    over_dwell_ = 0.0;
  } else {
    // In the dead band: trust neither direction.
    over_dwell_ = 0.0;
    under_dwell_ = 0.0;
  }

  if (since_change_ < policy_.min_change_interval_s) return false;

  if (over_dwell_ >= policy_.degrade_dwell_s) {
    const int next = ToInt(tier_) - 1;
    if (next < 0) {
      over_dwell_ = policy_.degrade_dwell_s;  // stay pinned, do not spin
      return false;
    }
    tier_ = FromInt(next);
    over_dwell_ = under_dwell_ = 0.0;
    since_change_ = 0.0;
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

BudgetManager::BudgetManager(const Policy& policy, const Profile (&profiles)[kTierCount],
                             double hud_tau_s)
    : policy_(policy),
      profiles_{profiles[0], profiles[1], profiles[2], profiles[3]},
      hud_tau_s_(hud_tau_s) {}

PlayerBudget* BudgetManager::Add(std::uint32_t player_id, Tier start_tier) {
  auto it = players_.find(player_id);
  if (it != players_.end()) return &it->second;
  auto res = players_.emplace(player_id, PlayerBudget(player_id, policy_, profiles_, start_tier));
  hud_next_due_[player_id] = 0.0;
  return &res.first->second;
}

void BudgetManager::Remove(std::uint32_t player_id) {
  players_.erase(player_id);
  hud_next_due_.erase(player_id);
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

bool BudgetManager::HudDue(std::uint32_t player_id, double now_s) {
  auto it = players_.find(player_id);
  if (it == players_.end()) return true;  // unknown player: never block the HUD
  const std::uint32_t hz = std::max<std::uint32_t>(it->second.profile().hud_hz, 1u);
  double& due = hud_next_due_[player_id];
  if (due == 0.0) {
    due = now_s + 1.0 / static_cast<double>(hz);
    return true;
  }
  if (now_s + kEpsilon < due) return false;
  // Re-anchor to the grid instead of "now", so a slow loop cannot make the HUD
  // drift permanently below its target rate.
  const double period = 1.0 / static_cast<double>(hz);
  due += period;
  if (due < now_s) due = now_s + period;
  return true;
}

}  // namespace asbpp
