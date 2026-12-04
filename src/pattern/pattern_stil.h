// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace pattern {
struct Netlist;
class NetworkState;
class TapExecution;

struct TapVector {
  bool clock;
  std::string drives, compares;
};

// The scheduler captures vectors on its trial ScanSteps. Only committed steps
// are appended to the output.
class TapStil {
 public:
  TapStil(const Netlist& netlist, const std::array<uint64_t, 4>& timing);
  TapVector Capture(const NetworkState& state, bool pulse) const;
  void Compare(const TapExecution& run, const std::string& pin, char value,
               TapVector* vector) const;
  void Append(const std::vector<TapVector>& vectors);
  std::string Finish();

 private:
  struct Return {
    std::string tap;
    size_t index;
  };
  const Netlist& netlist_;
  std::vector<size_t> drives_, returns_;
  std::map<std::string, Return> return_pins_;
  std::string clock_name_, drive_group_, return_group_, text_;
  bool has_vectors_ = false;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_STIL_H_
