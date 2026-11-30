// Deterministic unit tests for the ASBPP decision engine.
// No framework: a failure prints the file:line and exits non-zero.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "asbpp/config.hpp"
#include "asbpp/core.hpp"

using namespace asbpp;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                        \
  do {                                                                     \
    ++g_checks;                                                            \
    if (!(cond)) {                                                         \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

#define CHECK_NEAR(a, b, eps)                                              \
  do {                                                                     \
    ++g_checks;                                                            \
    const double va = (a), vb = (b);                                       \
    if (std::fabs(va - vb) > (eps)) {                                      \
      std::printf("FAIL %s:%d  %s=%f vs %s=%f\n", __FILE__, __LINE__, #a,  \
                  va, #b, vb);                                             \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

namespace {

Config MakeConfig() {
  Config c = DefaultConfig();
  // Tight timings keep the tests fast and still exercise every state.
  c.policy.smoothing_tau_s = 0.5;
  c.policy.degrade_dwell_s = 3.0;
  c.policy.recover_dwell_s = 10.0;
  c.policy.min_change_interval_s = 5.0;
  return c;
}

// Drives a single player for `seconds` at `step`, returning the tier sequence
// (one entry per step) so tests can assert on transitions and their timing.
std::vector<Tier> Run(PlayerBudget& b, double seconds, double step, double ping, double sync) {
  std::vector<Tier> tiers;
  const int steps = static_cast<int>(seconds / step);
  double now = 0.0;
  for (int i = 0; i < steps; ++i) {
    now += step;
    b.OnSample(Sample{ping, true, sync}, now);
    tiers.push_back(b.tier());
  }
  return tiers;
}

void TestHealthyClientReachesHighAndStays() {
  const Config c = MakeConfig();
  PlayerBudget b(1, c.policy, c.profiles, Tier::Normal);
  auto tiers = Run(b, 60.0, 1.0, 40.0, 20.0);
  CHECK(tiers.front() == Tier::Normal);
  CHECK(tiers.back() == Tier::High);
  // Recovery is deliberately slow: not before the 10 s dwell.
  CHECK(tiers[9] == Tier::Normal || tiers[10] == Tier::Normal);
  CHECK(b.score() < 0.2);
}

void TestOverloadedClientDegradesToMinimal() {
  const Config c = MakeConfig();
  PlayerBudget b(2, c.policy, c.profiles, Tier::Normal);
  auto tiers = Run(b, 30.0, 1.0, 400.0, 2.0);
  CHECK(tiers[0] == Tier::Normal);   // first window only baselines
  CHECK(tiers[2] == Tier::Normal);   // dwell not yet reached
  CHECK(tiers[3] == Tier::Low);      // 3 s of overload -> exactly one tier
  CHECK(tiers.back() == Tier::Minimal);
  // Never skips a tier, never goes below zero.
  for (Tier t : tiers) CHECK(ToInt(t) >= 0 && ToInt(t) <= ToInt(Tier::High));
  CHECK(b.score() > c.policy.enter_overload);
}

void TestSingleSpikeDoesNotDegrade() {
  const Config c = MakeConfig();
  PlayerBudget b(3, c.policy, c.profiles, Tier::High);
  Run(b, 20.0, 1.0, 40.0, 20.0);
  CHECK(b.tier() == Tier::High);
  b.OnSample(Sample{900.0, true, 20.0}, 21.0);
  CHECK(b.tier() == Tier::High);
  Run(b, 5.0, 1.0, 40.0, 20.0);
  CHECK(b.tier() == Tier::High);
}

void TestDeadBandIsSticky() {
  const Config c = MakeConfig();
  PlayerBudget b(4, c.policy, c.profiles, Tier::Normal);
  // ping alone maxes its term (0.45); a mild sync deficit pushes the total to
  // ~0.55, between exit_overload (0.35) and enter_overload (0.68).
  auto tiers = Run(b, 60.0, 1.0, 400.0, 15.0);
  CHECK(b.score() > c.policy.exit_overload);
  CHECK(b.score() < c.policy.enter_overload);
  for (Tier t : tiers) CHECK(t == Tier::Normal);
}

void TestMinChangeIntervalIsRespected() {
  const Config c = MakeConfig();
  PlayerBudget b(5, c.policy, c.profiles, Tier::High);
  double now = 0.0;
  int changes = 0;
  double last_change = -1e9;
  for (int i = 0; i < 40; ++i) {
    now += 1.0;
    if (b.OnSample(Sample{600.0, true, 1.0}, now)) {
      ++changes;
      if (last_change > -1e8)
        CHECK(now - last_change >= c.policy.min_change_interval_s - 1e-9);
      last_change = now;
    }
  }
  CHECK(changes >= 3);         // High -> Normal -> Low -> Minimal
  CHECK(b.tier() == Tier::Minimal);
}

void TestRecoveryNeedsSustainedHealth() {
  const Config c = MakeConfig();
  PlayerBudget b(6, c.policy, c.profiles, Tier::Normal);
  Run(b, 30.0, 1.0, 600.0, 1.0);
  CHECK(b.tier() == Tier::Minimal);
  double now = 30.0;
  // 8 s of perfect connection: still Minimal (10 s dwell).
  for (int i = 0; i < 8; ++i) {
    now += 1.0;
    b.OnSample(Sample{30.0, true, 20.0}, now);
  }
  CHECK(b.tier() == Tier::Minimal);
  for (int i = 0; i < 3; ++i) {
    now += 1.0;
    b.OnSample(Sample{30.0, true, 20.0}, now);
  }
  CHECK(b.tier() == Tier::Low);
}

void TestHudPacingMatchesTier() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  m.Add(7, Tier::Normal);  // hud_hz = 10
  double now = 0.0;
  int due = 0;
  for (int i = 0; i < 400; ++i) {  // 4 s at 100 Hz
    now += 0.01;
    if (m.HudDue(7, now)) ++due;
  }
  // 4 s at 10 Hz, allowing the first call to fire immediately.
  CHECK(due >= 39 && due <= 42);

  const Profile* p = m.ProfileOf(7);
  CHECK(p != nullptr);
  if (p) CHECK_NEAR(p->stream_radius_m, 150.0, 0.001);

  // Unknown players never have their HUD blocked.
  CHECK(m.HudDue(999, now));
}

void TestManagerLifecycle() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  CHECK(m.size() == 0);
  m.Add(10, Tier::Low);
  m.Add(10, Tier::High);  // duplicate add must be a no-op
  CHECK(m.size() == 1);
  CHECK(m.TierOf(10) == Tier::Low);
  m.Remove(10);
  CHECK(m.size() == 0);
  CHECK(m.TierOf(10) == Tier::Normal);   // unknown -> neutral default
  CHECK(m.ProfileOf(10) == nullptr);
}

void TestForceTier() {
  const Config c = MakeConfig();
  PlayerBudget b(11, c.policy, c.profiles, Tier::High);
  CHECK(b.ForceTier(Tier::Minimal));
  CHECK(b.tier() == Tier::Minimal);
  CHECK(!b.ForceTier(Tier::Minimal));
  CHECK(b.ForceTier(Tier::Low));
  CHECK(b.tier() == Tier::Low);
}

void TestConfigDefaultsAndOverrides() {
  const std::string text =
      "# asbpp\n"
      "[asbpp]\n"
      "log_level = 2\n"
      "start_tier = low\n"
      "\n"
      "[policy]\n"
      "ping_high_ms = 300\n"
      "enter_overload = 0.7\n"
      "exit_overload = 0.3\n"
      "\n"
      "[tier.minimal]\n"
      "radius = 45\n"
      "hud_hz = 3\n";
  const ParseResult r = ParseConfig(text);
  CHECK(r.ok());
  CHECK(r.config.log_level == 2);
  CHECK(r.config.start_tier == Tier::Low);
  CHECK_NEAR(r.config.policy.ping_high_ms, 300.0, 1e-9);
  CHECK_NEAR(r.config.policy.enter_overload, 0.7, 1e-9);
  CHECK_NEAR(r.config.profiles[0].stream_radius_m, 45.0, 1e-3);
  CHECK(r.config.profiles[0].hud_hz == 3);
  // Untouched keys keep their defaults.
  CHECK_NEAR(r.config.profiles[3].stream_radius_m, 250.0, 1e-3);
}

void TestConfigRejectsBadInput() {
  CHECK(!ParseConfig("[policy]\nping_high_ms=50\nping_low_ms=100\n").ok());
  CHECK(!ParseConfig("[policy]\nexit_overload=0.9\nenter_overload=0.5\n").ok());
  CHECK(!ParseConfig("[tier.normal]\nradiuss=100\n").ok());
  CHECK(!ParseConfig("[asbpp]\nlog_level=abc\n").ok());
  CHECK(!ParseConfig("[tier.normal]\nhud_hz=0\n").ok());
  CHECK(!ParseConfig("[tier.high]\nradius=100\n").ok());  // must beat normal (150)
}

void BenchEngine() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  for (std::uint32_t p = 0; p < 1000; ++p) m.Add(p, Tier::Normal);
  double now = 0.0;
  const int rounds = 600;  // 600 s of 1000 players at 1 Hz

  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < rounds; ++i) {
    now += 1.0;
    for (std::uint32_t p = 0; p < 1000; ++p)
      m.OnSample(p, Sample{60.0 + (p % 200), true, 18.0}, now);
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double seconds = std::chrono::duration<double>(t1 - t0).count();
  const double per_sample_us = seconds * 1e6 / (static_cast<double>(rounds) * 1000.0);
  std::printf("bench: 600k samples (1000 players x 600 s sim) in %.1f ms, %.2f us/sample\n",
              seconds * 1e3, per_sample_us);
}

}  // namespace

int main() {
  TestHealthyClientReachesHighAndStays();
  TestOverloadedClientDegradesToMinimal();
  TestSingleSpikeDoesNotDegrade();
  TestDeadBandIsSticky();
  TestMinChangeIntervalIsRespected();
  TestRecoveryNeedsSustainedHealth();
  TestHudPacingMatchesTier();
  TestManagerLifecycle();
  TestForceTier();
  TestConfigDefaultsAndOverrides();
  TestConfigRejectsBadInput();
  BenchEngine();

  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
