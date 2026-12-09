// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_ACCESS_QUEUE_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_ACCESS_QUEUE_H_

#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "pattern/pattern_netlist.h"
#include "pattern/pattern_runtime.h"
#include "pattern/pattern_values.h"

namespace pattern {
class QueuedAccesses {
 public:
  bool Empty() const { return operations_.empty(); }
  void Clear() {
    operations_.clear();
    values_.clear();
    references_.clear();
  }
  void Add(const pattern::Operation& operation,
           const pattern::PdlTarget& target, std::string bits) {
    const size_t index = operations_.size();
    operations_.push_back(operation);
    values_.push_back(std::move(bits));
    for (size_t i = 0; i < target.bits.size(); ++i) {
      const auto& bit = target.bits[i];
      references_[{bit.node, bit.index, operation.command == "iRead"}]
          .push_back({index, i, bit.inverted});
    }
  }
  void Assume(const pattern::PdlTarget& target, const std::string& bits) {
    for (size_t i = 0; i < target.bits.size(); ++i) {
      const auto& bit = target.bits[i];
      const char value = Invert(bits[i], bit.inverted);
      for (bool read : {false, true}) {
        const auto found = references_.find({bit.node, bit.index, read});
        if (found == references_.end()) continue;
        auto& references = found->second;
        const auto last = references.back();
        // Retire overwritten references once, avoiding repeated queue scans.
        for (const auto& ref : references) {
          values_[ref.operation][ref.offset] = 'x';
        }
        values_[last.operation][last.offset] = Invert(value, last.inverted);
        references.assign(1, last);
      }
    }
  }
  const std::vector<pattern::Operation>& Operations() {
    for (size_t i = 0; i < operations_.size(); ++i) {
      operations_[i].arguments.resize(2);
      operations_[i].arguments[1] = "0b" + values_[i];
    }
    return operations_;
  }

  std::pair<std::vector<BitReference>, std::string> ReadModel() const {
    return Model(true);
  }
  std::pair<std::vector<BitReference>, std::string> WriteModel() const {
    return Model(false);
  }

  void CheckPhysicalRawPreparation(const Netlist& netlist, size_t scan_count,
                                   const Operation& first_scan) const {
    const auto fail = [] {
      throw std::runtime_error(
          "physical raw scans require a separate iApply from ordinary "
          "accesses unless a complete instruction write precedes one "
          "data scan on a single bound TAP");
    };
    if (netlist.taps.size() != 1 || scan_count != 1 ||
        first_scan.arguments.front() == "-ir") {
      fail();
    }
    const auto instruction = netlist.taps.begin()->second.instruction_register;
    size_t written = 0;
    for (const auto& [key, references] : references_) {
      const auto [node, index, read] = key;
      if (node != instruction) fail();
      if (read) continue;
      const auto& last = references.back();
      if (values_[last.operation][last.offset] == 'x') fail();
      ++written;
    }
    if (written != netlist.nodes.at(instruction).Width()) fail();
  }

 private:
  std::pair<std::vector<BitReference>, std::string> Model(bool reads) const {
    std::pair<std::vector<BitReference>, std::string> result;
    for (const auto& [key, references] : references_) {
      const auto [node, index, read] = key;
      if (read != reads) continue;
      const auto& last = references.back();
      result.first.push_back({node, index});
      result.second +=
          Invert(values_[last.operation][last.offset], last.inverted);
    }
    return result;
  }

  struct Reference {
    size_t operation, offset;
    bool inverted;
  };
  static char Invert(char bit, bool inverted) {
    return inverted && bit != 'x' ? (bit == '1' ? '0' : '1') : bit;
  }
  std::vector<pattern::Operation> operations_;
  std::vector<std::string> values_;
  std::map<std::tuple<size_t, int64_t, bool>, std::vector<Reference>>
      references_;
};
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_ACCESS_QUEUE_H_
