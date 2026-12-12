// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_DATA_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_DATA_H_

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "pattern/pattern_address.h"

namespace pattern {
// Top-relative instance paths and their nearest local reset write targets.
std::map<std::string, std::string> LocalResetStructure(const Netlist& netlist);

inline constexpr size_t kDataRegisterDeltaLimit = 32;
inline constexpr size_t kDataRegisterFeedbackBits = 4 * 1024 * 1024;
struct DataRegisterGroup {
  std::vector<size_t> nodes;
  bool feedback = false;
  std::vector<BitReference> external_resets{};
  std::vector<size_t> reset_targets{};
  std::map<size_t, std::vector<size_t>> reset_consumers{};
};
// Immutable event dependencies shared by concrete replay and symbolic planning.
// A null address signal list denotes an ordinary selectable register.
struct DataRegisterPlan {
  explicit DataRegisterPlan(const Netlist& netlist);
  std::map<size_t, AddressRequirement> writes;
  std::vector<size_t> order;
  std::vector<DataRegisterGroup> groups;
  std::vector<BitReference> implicit_controls;
  std::set<size_t> feedback_reset_targets;
  std::map<size_t, std::set<size_t>> primary_inputs, scan_inputs;
};
struct DataReadGuard {
  size_t node;
  // A missing choice denotes the node's explicit output Enable.
  size_t choice = std::numeric_limits<size_t>::max();
};
struct DataReadRoute {
  BitReference output;
  std::vector<DataReadGuard> guards;
};
enum class DataReadMode { kPrimary, kScan, kBoth };
// Bounded paths from primary outputs or scan captures through
// forwarding/mux/groups.
class DataReadRoutes {
 public:
  explicit DataReadRoutes(const Netlist& netlist,
                          DataReadMode mode = DataReadMode::kPrimary);
  std::map<std::pair<size_t, int64_t>, std::vector<DataReadRoute>> routes;
  std::map<std::pair<size_t, int64_t>, std::set<size_t>> storage;
};
// Resolves selection separately from observed data, including addressed
// Register/Instance contributors and forwarded data/scan output ports.
class OneHotReadResolver {
 public:
  // A shared traversal budget, when supplied, must outlive the resolver.
  explicit OneHotReadResolver(const Netlist& netlist, size_t* budget = nullptr)
      : netlist_(netlist), budget_(budget) {}
  const std::vector<AddressRequirement>& Resolve(const OneHotSource& source);

 private:
  const Netlist& netlist_;
  size_t* budget_;
  std::unique_ptr<AddressResolver> addresses_;
  std::map<const OneHotSource*, std::vector<AddressRequirement>> cache_;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_DATA_H_
