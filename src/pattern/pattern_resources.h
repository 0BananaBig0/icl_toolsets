// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_RESOURCES_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_RESOURCES_H_
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "pattern/pattern_scheduler.h"
namespace pattern {
class QueuedAccesses;
// Persistent takes belong to main; protection starts at applied writes/iState.
class ResourceReservations {
 public:
  explicit ResourceReservations(const Netlist& netlist);
  void Reset();
  void Enter(const std::vector<std::string>& call_stack);
  void Change(const Operation& operation);
  void CheckAutomaticWrites(const std::vector<Operation>& operations) const;
  std::map<size_t, std::string> UnwrittenBits() const;
  void Assigned(const std::vector<Operation>& operations,
                const ScanScheduler& scheduler);
  void AssignedScans(const std::set<size_t>& registers,
                     const ScanScheduler& scheduler);
  // A take can become protected on the next write before Values has an entry.
  bool HasReservations() const { return !counts_.empty(); }
  const std::map<size_t, std::string>& Values() const { return values_; }
  std::map<size_t, std::string> CallbackConstraints(
      const Operation& operation, const QueuedAccesses& pending,
      const ScanScheduler* established = nullptr) const;
  std::optional<std::map<size_t, std::string>> CallbackValues(
      const Operation& operation, const QueuedAccesses& pending) const;

 private:
  std::map<size_t, std::string> Targets(const std::string& name) const;
  void Prune(size_t id);
  void Assign(size_t id, const std::string& mask,
              const ScanScheduler& scheduler);
  const Netlist& netlist_;
  std::map<std::string, size_t> scopes_;
  std::vector<std::vector<size_t>> resources_;
  std::vector<std::string> calls_;
  std::vector<std::map<size_t, std::string>> owners_{1};
  std::map<size_t, std::vector<size_t>> counts_;
  std::map<size_t, std::string> values_;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_RESOURCES_H_
