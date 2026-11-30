// ASBPP - configuration model and a dependency-free INI reader.
#pragma once

#include <string>
#include <vector>

#include "asbpp/core.hpp"

namespace asbpp {

struct Config {
  Policy policy;
  Profile profiles[kTierCount];
  Tier start_tier = Tier::Normal;
  double hud_tau_s = 1.0;
  bool enabled = true;
  int log_level = 1;  // 0 quiet, 1 changes, 2 every sample
};

struct ParseResult {
  Config config;
  std::vector<std::string> errors;
  bool ok() const { return errors.empty(); }
};

// Parses an INI file body. Unknown keys are reported as errors so typos are loud.
ParseResult ParseConfig(const std::string& text);

// Defaults used when a key or the whole file is absent.
Config DefaultConfig();

}  // namespace asbpp
