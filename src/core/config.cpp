#include "asbpp/config.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace asbpp {
namespace {

std::string Trim(const std::string& s) {
  std::size_t b = 0, e = s.size();
  while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
  while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

bool ParseDouble(const std::string& in, double* out) {
  if (in.empty()) return false;
  char* end = nullptr;
  const double v = std::strtod(in.c_str(), &end);
  if (end == in.c_str() || *end != '\0') return false;
  *out = v;
  return true;
}

bool ParseInt(const std::string& in, long* out) {
  if (in.empty()) return false;
  char* end = nullptr;
  const long v = std::strtol(in.c_str(), &end, 10);
  if (end == in.c_str() || *end != '\0') return false;
  *out = v;
  return true;
}

bool ParseBool(const std::string& in, bool* out) {
  std::string v;
  v.reserve(in.size());
  for (char c : in) v.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  if (v == "1" || v == "true" || v == "yes" || v == "on") { *out = true; return true; }
  if (v == "0" || v == "false" || v == "no" || v == "off") { *out = false; return true; }
  return false;
}

const char* kTierKeys[kTierCount] = {"minimal", "low", "normal", "high"};

}  // namespace

Config DefaultConfig() {
  Config c;
  c.profiles[0] = Profile{60.0f, 8, 4};
  c.profiles[1] = Profile{100.0f, 12, 6};
  c.profiles[2] = Profile{150.0f, 20, 10};
  c.profiles[3] = Profile{250.0f, 30, 20};
  return c;
}

ParseResult ParseConfig(const std::string& text) {
  ParseResult r;
  r.config = DefaultConfig();

  std::istringstream in(text);
  std::string raw;
  std::string section;
  int line_no = 0;

  while (std::getline(in, raw)) {
    ++line_no;
    const std::string line = Trim(raw);
    if (line.empty() || line[0] == '#' || line[0] == ';') continue;

    if (line.front() == '[') {
      const std::size_t close = line.find(']');
      if (close == std::string::npos) {
        r.errors.push_back("line " + std::to_string(line_no) + ": unterminated section header");
        continue;
      }
      section = Trim(line.substr(1, close - 1));
      continue;
    }

    const std::size_t eq = line.find('=');
    if (eq == std::string::npos) {
      r.errors.push_back("line " + std::to_string(line_no) + ": expected key=value");
      continue;
    }
    const std::string key = Trim(line.substr(0, eq));
    const std::string val = Trim(line.substr(eq + 1));
    const std::string path = section + "." + key;

    auto fail = [&](const char* why) {
      r.errors.push_back("line " + std::to_string(line_no) + ": " + path + " " + why);
    };

    double d = 0.0;
    long i = 0;
    bool b = false;

    if (path == "asbpp.enabled") {
      if (!ParseBool(val, &b)) { fail("is not a boolean"); continue; }
      r.config.enabled = b;
    } else if (path == "asbpp.log_level") {
      if (!ParseInt(val, &i)) { fail("is not an integer"); continue; }
      r.config.log_level = static_cast<int>(i);
    } else if (path == "asbpp.hud_tau") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.hud_tau_s = d;
    } else if (path == "asbpp.start_tier") {
      int idx = -1;
      for (int k = 0; k < kTierCount; ++k)
        if (val == kTierKeys[k]) idx = k;
      if (idx < 0) { fail("must be minimal|low|normal|high"); continue; }
      r.config.start_tier = FromInt(idx);
    } else if (path == "policy.ping_low_ms") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.ping_low_ms = d;
    } else if (path == "policy.ping_high_ms") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.ping_high_ms = d;
    } else if (path == "policy.jitter_high_ms") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.jitter_high_ms = d;
    } else if (path == "policy.reference_sync_hz") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.reference_sync_hz = d;
    } else if (path == "policy.enter_overload") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.enter_overload = d;
    } else if (path == "policy.exit_overload") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.exit_overload = d;
    } else if (path == "policy.degrade_dwell_s") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.degrade_dwell_s = d;
    } else if (path == "policy.recover_dwell_s") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.recover_dwell_s = d;
    } else if (path == "policy.min_change_interval_s") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.min_change_interval_s = d;
    } else if (path == "policy.smoothing_tau_s") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.smoothing_tau_s = d;
    } else if (path == "policy.client_penalty") {
      if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
      r.config.policy.client_penalty = d;
    } else {
      bool tier_key = false;
      for (int k = 0; k < kTierCount && !tier_key; ++k) {
        const std::string prefix = std::string("tier.") + kTierKeys[k] + ".";
        if (path.compare(0, prefix.size(), prefix) != 0) continue;
        tier_key = true;
        const std::string field = path.substr(prefix.size());
        Profile& p = r.config.profiles[k];
        if (field == "radius") {
          if (!ParseDouble(val, &d)) { fail("is not a number"); continue; }
          p.stream_radius_m = static_cast<float>(d);
        } else if (field == "object_hz") {
          if (!ParseInt(val, &i) || i < 1) { fail("is not a positive integer"); continue; }
          p.object_hz = static_cast<std::uint32_t>(i);
        } else if (field == "hud_hz") {
          if (!ParseInt(val, &i) || i < 1) { fail("is not a positive integer"); continue; }
          p.hud_hz = static_cast<std::uint32_t>(i);
        } else {
          fail("is an unknown tier field");
        }
      }
      if (!tier_key) fail("is an unknown key");
    }
  }

  // Sanity: a policy that cannot possibly fire is a config bug, not a runtime one.
  Policy& p = r.config.policy;
  if (p.ping_high_ms <= p.ping_low_ms)
    r.errors.push_back("policy.ping_high_ms must be greater than policy.ping_low_ms");
  if (p.exit_overload >= p.enter_overload)
    r.errors.push_back("policy.exit_overload must be lower than policy.enter_overload");
  if (p.reference_sync_hz <= 0.0)
    r.errors.push_back("policy.reference_sync_hz must be positive");
  for (int k = 0; k < kTierCount; ++k) {
    if (r.config.profiles[k].stream_radius_m <= 0.0f)
      r.errors.push_back(std::string("tier.") + kTierKeys[k] + ".radius must be positive");
  }
  for (int k = 1; k < kTierCount; ++k) {
    if (r.config.profiles[k].stream_radius_m <= r.config.profiles[k - 1].stream_radius_m)
      r.errors.push_back(std::string("tier.") + kTierKeys[k] +
                         ".radius must be larger than the previous tier");
    if (r.config.profiles[k].hud_hz < r.config.profiles[k - 1].hud_hz)
      r.errors.push_back(std::string("tier.") + kTierKeys[k] +
                         ".hud_hz must not be lower than the previous tier");
  }

  return r;
}

}  // namespace asbpp
