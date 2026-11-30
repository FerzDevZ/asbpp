// Deterministic unit tests. Any failure prints file:line and exits non-zero.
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
  c.policy.smoothing_tau_s = 0.5;
  c.policy.degrade_dwell_s = 3.0;
  c.policy.recover_dwell_s = 10.0;
  c.policy.min_change_interval_s = 5.0;
  return c;
}

Sample Good() { return Sample{40.0, true, 20.0, -1.0}; }
Sample Bad() { return Sample{400.0, true, 2.0, -1.0}; }

// Returns the tier after each second.
std::vector<Tier> Run(PlayerBudget& b, double seconds, const Sample& s) {
  std::vector<Tier> tiers;
  for (int i = 0; i < static_cast<int>(seconds); ++i) {
    b.OnSample(s, static_cast<double>(i + 1));
    tiers.push_back(b.tier());
  }
  return tiers;
}

void TestHealthyClientReachesHigh() {
  const Config c = MakeConfig();
  PlayerBudget b(1, c.policy, c.profiles, Tier::Normal);
  const auto tiers = Run(b, 60.0, Good());
  CHECK(tiers.front() == Tier::Normal);
  CHECK(tiers.back() == Tier::High);
  CHECK(b.score() < 0.2);
}

void TestOverloadDegradesOneTierPerChange() {
  const Config c = MakeConfig();
  PlayerBudget b(2, c.policy, c.profiles, Tier::Normal);
  const auto tiers = Run(b, 30.0, Bad());
  CHECK(tiers[0] == Tier::Normal);
  CHECK(tiers[5] == Tier::Low);  // after warm-up + dwell
  CHECK(tiers.back() == Tier::Minimal);
  for (Tier t : tiers) CHECK(ToInt(t) >= 0 && ToInt(t) <= ToInt(Tier::High));
  CHECK(b.score() > c.policy.enter_overload);
}

void TestWarmupSuppressesEarlyChanges() {
  const Config c = MakeConfig();
  PlayerBudget b(3, c.policy, c.profiles, Tier::Normal);
  const auto tiers = Run(b, 4.0, Bad());  // warm-up is 5 s
  for (Tier t : tiers) CHECK(t == Tier::Normal);
  CHECK(!b.warmed_up());
}

void TestSingleSpikeDoesNotDegrade() {
  const Config c = MakeConfig();
  PlayerBudget b(4, c.policy, c.profiles, Tier::High);
  Run(b, 20.0, Good());
  CHECK(b.tier() == Tier::High);
  b.OnSample(Sample{900.0, true, 20.0, -1.0}, 21.0);
  CHECK(b.tier() == Tier::High);
  Run(b, 5.0, Good());
  CHECK(b.tier() == Tier::High);
}

void TestDeadBandIsSticky() {
  const Config c = MakeConfig();
  PlayerBudget b(5, c.policy, c.profiles, Tier::Normal);
  const Sample s{400.0, true, 15.0, -1.0};
  const auto tiers = Run(b, 60.0, s);
  CHECK(b.score() > c.policy.exit_overload);
  CHECK(b.score() < c.policy.enter_overload);
  for (Tier t : tiers) CHECK(t == Tier::Normal);
}

void TestChangeIntervalIsRespected() {
  const Config c = MakeConfig();
  PlayerBudget b(6, c.policy, c.profiles, Tier::High);
  double last = -1e9;
  int changes = 0;
  for (int i = 1; i <= 40; ++i) {
    const double now = static_cast<double>(i);
    if (b.OnSample(Bad(), now)) {
      ++changes;
      if (last > -1e8) CHECK(now - last >= c.policy.min_change_interval_s - 1e-9);
      last = now;
    }
  }
  CHECK(changes >= 3);
  CHECK(b.tier() == Tier::Minimal);
}

void TestRateLimitCapsChanges() {
  Config c = MakeConfig();
  c.policy.max_changes_per_minute = 1;
  PlayerBudget b(7, c.policy, c.profiles, Tier::High);
  int changes = 0;
  for (int i = 1; i <= 120; ++i) {
    if (b.OnSample(Bad(), static_cast<double>(i))) ++changes;
  }
  // One change in the first minute, one after the window rolls over.
  CHECK(changes == 2);
  CHECK(b.changes_last_minute() <= 1);
  CHECK(b.tier() == Tier::Low);
}

void TestRecoveryNeedsSustainedHealth() {
  const Config c = MakeConfig();
  PlayerBudget b(8, c.policy, c.profiles, Tier::Normal);
  Run(b, 30.0, Bad());
  CHECK(b.tier() == Tier::Minimal);

  double now = 30.0;
  for (int i = 0; i < 8; ++i) b.OnSample(Good(), now += 1.0);
  CHECK(b.tier() == Tier::Minimal);
  for (int i = 0; i < 3; ++i) b.OnSample(Good(), now += 1.0);
  CHECK(b.tier() == Tier::Low);
}

void TestPacketLossChangesTheVerdict() {
  const Config c = MakeConfig();
  const Sample with_loss{210.0, true, 10.0, 20.0};
  const Sample without_loss{210.0, true, 10.0, -1.0};

  PlayerBudget a(9, c.policy, c.profiles, Tier::Normal);
  PlayerBudget b(10, c.policy, c.profiles, Tier::Normal);
  Run(a, 30.0, with_loss);
  Run(b, 30.0, without_loss);

  CHECK(a.tier() == Tier::Minimal);
  CHECK(b.tier() == Tier::Normal);
  CHECK(a.score() > b.score());
}

void TestHudClassesScaleWithTier() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  m.Add(11, Tier::Normal);  // hud_hz = 10
  double now = 0.0;
  int normal = 0, critical = 0, cosmetic = 0;
  for (int i = 0; i < 400; ++i) {  // 4 s at 100 Hz
    now += 0.01;
    if (m.HudDueClass(11, HudClass::Normal, now)) ++normal;
    if (m.HudDueClass(11, HudClass::Critical, now)) ++critical;
    if (m.HudDueClass(11, HudClass::Cosmetic, now)) ++cosmetic;
  }
  CHECK(normal >= 39 && normal <= 42);    // 10 Hz
  CHECK(critical >= 79 && critical <= 82);  // 20 Hz
  CHECK(cosmetic >= 19 && cosmetic <= 22);  // 5 Hz
  CHECK_NEAR(m.HudHzFor(11, HudClass::Critical), 20.0, 1e-9);
  CHECK_NEAR(m.HudHzFor(11, HudClass::Cosmetic), 5.0, 1e-9);
  CHECK(m.HudDue(999, now));  // unknown players never blocked
}

void TestPlayersAreIndependent() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  m.Add(20, Tier::Normal);
  m.Add(21, Tier::Normal);
  for (int i = 1; i <= 40; ++i) {
    m.OnSample(20, Bad(), static_cast<double>(i));
    m.OnSample(21, Good(), static_cast<double>(i));
  }
  CHECK(m.TierOf(20) == Tier::Minimal);
  CHECK(m.TierOf(21) == Tier::High);
  CHECK_NEAR(m.ProfileOf(20)->stream_radius_m, 60.0, 0.001);
  CHECK_NEAR(m.ProfileOf(21)->stream_radius_m, 250.0, 0.001);
}

void TestReconnectResetsState() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  m.Add(30, Tier::Normal);
  for (int i = 1; i <= 40; ++i) m.OnSample(30, Bad(), static_cast<double>(i));
  CHECK(m.TierOf(30) == Tier::Minimal);

  m.Remove(30);
  m.Add(30, c.start_tier);
  const PlayerBudget* fresh = m.Find(30);
  CHECK(fresh != nullptr);
  if (fresh) {
    CHECK(fresh->tier() == c.start_tier);
    CHECK_NEAR(fresh->score(), 0.0, 1e-9);
    CHECK(!fresh->warmed_up());
  }
}

void TestTierCounts() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  m.Add(40, Tier::Minimal);
  m.Add(41, Tier::Low);
  m.Add(42, Tier::Normal);
  m.Add(43, Tier::High);
  m.Add(44, Tier::High);
  const TierCounts counts = m.Counts();
  CHECK(counts.minimal == 1);
  CHECK(counts.low == 1);
  CHECK(counts.normal == 1);
  CHECK(counts.high == 2);
  CHECK(counts.total() == 5);
  CHECK(counts.of(Tier::High) == 2);
}

void TestForceTierAndClientClass() {
  const Config c = MakeConfig();
  PlayerBudget b(50, c.policy, c.profiles, Tier::High);
  CHECK(b.ForceTier(Tier::Minimal));
  CHECK(b.tier() == Tier::Minimal);
  CHECK(!b.ForceTier(Tier::Minimal));

  PlayerBudget mobile(51, c.policy, c.profiles, Tier::Normal);
  CHECK(mobile.SetClass(ClientClass::Mobile, Tier::Low, 0.05));
  CHECK(mobile.tier() == Tier::Low);
  const double with_penalty = mobile.score();
  CHECK(with_penalty >= 0.049 && with_penalty <= 0.051);
}

void TestConfigDefaultsAndOverrides() {
  const std::string text =
      "# asbpp\n"
      "[asbpp]\n"
      "log_level = 2\n"
      "start_tier = low\n"
      "stats_log_s = 15\n"
      "\n"
      "[streamer]\n"
      "base_radius_m = 320\n"
      "\n"
      "[policy]\n"
      "ping_high_ms = 300\n"
      "enter_overload = 0.7\n"
      "exit_overload = 0.3\n"
      "loss_high_pct = 4\n"
      "warmup_s = 8\n"
      "max_changes_per_minute = 3\n"
      "\n"
      "[tier.minimal]\n"
      "radius = 45\n"
      "hud_hz = 3\n";
  const ParseResult r = ParseConfig(text);
  CHECK(r.ok());
  CHECK(r.config.log_level == 2);
  CHECK(r.config.start_tier == Tier::Low);
  CHECK_NEAR(r.config.streamer_base_radius_m, 320.0, 1e-9);
  CHECK_NEAR(r.config.policy.ping_high_ms, 300.0, 1e-9);
  CHECK_NEAR(r.config.policy.enter_overload, 0.7, 1e-9);
  CHECK_NEAR(r.config.policy.loss_high_pct, 4.0, 1e-9);
  CHECK_NEAR(r.config.policy.warmup_s, 8.0, 1e-9);
  CHECK(r.config.policy.max_changes_per_minute == 3);
  CHECK_NEAR(r.config.profiles[0].stream_radius_m, 45.0, 1e-3);
  CHECK(r.config.profiles[0].hud_hz == 3);
  CHECK_NEAR(r.config.profiles[3].stream_radius_m, 250.0, 1e-3);
  CHECK_NEAR(r.config.streamer_base_radius_m, 320.0, 1e-9);
}

void TestConfigRejectsBadInput() {
  CHECK(!ParseConfig("[policy]\nping_high_ms=50\nping_low_ms=100\n").ok());
  CHECK(!ParseConfig("[policy]\nexit_overload=0.9\nenter_overload=0.5\n").ok());
  CHECK(!ParseConfig("[tier.normal]\nradiuss=100\n").ok());
  CHECK(!ParseConfig("[asbpp]\nlog_level=abc\n").ok());
  CHECK(!ParseConfig("[tier.high]\nradius=100\n").ok());  // must beat normal
  CHECK(!ParseConfig("[tier.normal]\nobject_hz=20\n").ok());  // not enforceable
  CHECK(!ParseConfig("[streamer]\nbase_radius_m=0\n").ok());
  CHECK(!ParseConfig("[policy]\nw_ping=0\nw_jitter=0\nw_sync=0\nw_loss=0\n").ok());
  // object_hz must be explained, not silently ignored
  const ParseResult r = ParseConfig("[tier.normal]\nobject_hz=20\n");
  CHECK(r.errors.size() == 1);
}

void BenchEngine() {
  const Config c = MakeConfig();
  BudgetManager m(c.policy, c.profiles, c.hud_tau_s);
  for (std::uint32_t p = 0; p < 1000; ++p) m.Add(p, Tier::Normal);
  const int rounds = 600;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 1; i <= rounds; ++i) {
    for (std::uint32_t p = 0; p < 1000; ++p)
      m.OnSample(p, Sample{60.0 + (p % 200), true, 18.0, 0.5}, static_cast<double>(i));
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double seconds = std::chrono::duration<double>(t1 - t0).count();
  const double per_sample_us = seconds * 1e6 / (static_cast<double>(rounds) * 1000.0);
  std::printf("bench: 600k samples (1000 players x 600 s sim) in %.1f ms, %.2f us/sample\n",
              seconds * 1e3, per_sample_us);
}

}  // namespace

int main() {
  TestHealthyClientReachesHigh();
  TestOverloadDegradesOneTierPerChange();
  TestWarmupSuppressesEarlyChanges();
  TestSingleSpikeDoesNotDegrade();
  TestDeadBandIsSticky();
  TestChangeIntervalIsRespected();
  TestRateLimitCapsChanges();
  TestRecoveryNeedsSustainedHealth();
  TestPacketLossChangesTheVerdict();
  TestHudClassesScaleWithTier();
  TestPlayersAreIndependent();
  TestReconnectResetsState();
  TestTierCounts();
  TestForceTierAndClientClass();
  TestConfigDefaultsAndOverrides();
  TestConfigRejectsBadInput();
  BenchEngine();

  std::printf("%d checks, %d failures\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
