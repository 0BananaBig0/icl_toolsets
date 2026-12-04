// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace pattern {
struct Netlist;
class NetworkState;
class TapExecution;

struct TapVector {
  std::string clocks, drives, compares;
};

// The scheduler captures vectors on its trial ScanSteps. Only committed steps
// are appended to the output.
class TapStil {
 public:
  using Timing = std::array<uint64_t, 4>;
  TapStil(const Netlist& netlist, const Timing& timing,
          const std::map<std::string, Timing>& overrides);
  TapVector Capture(const NetworkState& state,
                    const std::set<size_t>& clocks) const;
  void Compare(const TapExecution& run, const std::string& pin, char value,
               TapVector* vector) const;
  void Append(const std::vector<TapVector>& vectors, bool reset = false);
  std::string Finish();

 private:
  struct Return {
    std::string tap;
    size_t index;
  };
  const Netlist& netlist_;
  std::vector<size_t> clocks_, drives_, returns_, clock_tables_;
  std::vector<std::string> clock_names_, table_names_;
  std::map<std::string, Return> return_pins_;
  std::string drive_group_, return_group_, text_;
  size_t current_table_ = 0;
  bool has_vectors_ = false;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
