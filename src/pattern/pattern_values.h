// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_VALUES_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_VALUES_H_

#include <z3++.h>

#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "pattern/pattern_netlist.h"

namespace pattern {
// Preserve unknown and unobserved markers for later completeness checks.
inline std::string InvertBits(std::string bits, bool inverse) {
  if (inverse) {
    for (char& bit : bits) {
      if (bit == '0' || bit == '1') {
        bit = bit == '1' ? '0' : '1';
      }
    }
  }
  return bits;
}
struct PdlTarget {
  size_t declaration = 0;
  std::vector<BitReference> bits;
  std::set<size_t> access_together;
};
std::string PdlNumber(z3::context& context, const std::string& text,
                      size_t width);
const std::string* TckIdleCount(const std::vector<std::string>& arguments);
const std::string* SckWaitTarget(const std::vector<std::string>& arguments);
uint64_t PdlCycleCount(z3::context& context, const std::string& text);
// iRead/iWrite use the RefEnum of the named target, not its alias source.
std::string PdlDataValue(z3::context& context, const Netlist& netlist,
                         const PdlTarget& target, const std::string& text);
int64_t PdlIndex(std::string_view text);
PdlTarget ResolvePdlTarget(const Netlist& netlist, const std::string& text);
// Check declaration kinds without requiring a reachable hardware schedule.
void ValidatePdlAccessTarget(const Netlist& netlist, const PdlTarget& target,
                             bool read);
bool IsReservableResource(const NetlistNode& node);
// Static validation shared by runtime preflight and pattern lowering.
bool ValidatePdlApplyOptions(const std::vector<std::string>& arguments);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_VALUES_H_
