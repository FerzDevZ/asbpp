// Configuration model and a dependency-free INI reader.
#pragma once

#include <string>
#include <vector>

#include "asbpp/core.hpp"

namespace asbpp {

struct Config {
  Policy policy;
  Profile profiles[kTierCount];
  Tier start_tier = Tier::Normal;
  double hud_tau_s = 1.0;          // reserved, pacing is fixed per class
  double streamer_base_radius_m = 300.0;  // radius the streamer uses globally
  bool enabled = true;
  int log_level = 1;  // 0 quiet, 1 tier changes, 2 every window
  int stats_log_s = 30;  // periodic summary, 0 disables it
};

struct ParseResult {
  Config config;
  std::vector<std::string> errors;
  bool ok() const { return errors.empty(); }
};

// Unknown keys are errors: a typo must not silently keep a default.
ParseResult ParseConfig(const std::string& text);

Config DefaultConfig();

}  // namespace asbpp
