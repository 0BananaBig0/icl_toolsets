// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_TAP_EXECUTION_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_TAP_EXECUTION_H_

#include <functional>
#include <optional>

#include "pattern/pattern_state.h"
#include "pattern/pattern_tap.h"

namespace pattern {
// Observed pin events execute the TAPs driven by those clocks. The immutable
// netlist must outlive the executor. This is hardware replay, not pattern
// scheduling.
class TapExecution {
 public:
  using InterfacePorts =
      std::map<std::string, std::set<std::pair<size_t, int64_t>>>;
  const NetworkState& State() const { return state_; }
  bool InRunTestIdle() const;
  std::set<size_t> TakeResetEvents() { return state_.TakeResetEvents(); }
  NetworkState::ControlEvents TakeControlEvents() {
    return state_.TakeControlEvents();
  }
  const std::map<size_t, std::vector<InterfacePorts>>& RegisterInterfaces()
      const {
    return register_ports_;
  }
  const std::map<size_t, std::set<size_t>>& RegisterOwners() const {
    return owned_registers_;
  }
  // Existing hardware selection, including inactive and unknown entries.
  std::map<size_t, char> ActiveDataRegisters(const std::string& tap) const {
    return Active(netlist_.taps.at(tap));
  }
  // Instruction function can be known while its held encoding is uncertain.
  std::optional<size_t> SelectedBuiltinBypass(const std::string& tap) const;
  char ReadTdo(const std::string& tap) const;
  void Assume(size_t node, const std::string& value);
  explicit TapExecution(const Netlist& netlist);
  void Drive(const std::string& port, const std::string& value);
  // Stage one pin snapshot before settling controller and network resets.
  void Drive(const std::map<size_t, std::string>& values);
  // One parallel input event, without advancing the TAP state machines.
  void ApplyInputs(const std::map<size_t, std::string>& values,
                   const NetworkState::Check& check = {});
  void RisingEdge(const std::string& clock);
  void FallingEdge(const std::string& clock);
  // One observed logical edge across equivalent, unconnected root TCK ports.
  void RisingEdge(const std::set<size_t>& clocks,
                  const NetworkState::Check& check = {});
  void FallingEdge(const std::set<size_t>& clocks,
                   const NetworkState::Check& check = {});
  std::string Value(const std::string& path, bool scan = false) const;

 private:
  void Edge(const std::set<size_t>& clock_ids, bool rising,
            const NetworkState::Check& check = {});
  void GlobalReset();
  void Synchronize(const std::string& name, bool instruction_changed = true);
  void Trace(BitReference output, char selected, std::map<size_t, char>* active,
             bool all = false,
             const std::set<std::pair<size_t, int64_t>>& stops = {}) const;
  std::map<size_t, char> Active(const TapRuntimeModel& tap) const;
  std::map<size_t, ScanControl> Controls(
      const TapRuntimeModel& tap, const TapActions& actions,
      const std::map<std::pair<size_t, int64_t>, char>& clocks) const;
  const Netlist& netlist_;
  NetworkState state_;
  std::map<std::string, TapInstructionRegister> controllers_;
  std::map<size_t, std::optional<size_t>> builtin_bypass_;
  std::map<size_t, std::set<size_t>> owned_registers_;
  std::map<size_t, std::vector<InterfacePorts>> register_ports_;
};
ScanControl EffectiveScanControl(
    const Netlist& netlist, const NetworkState& state,
    const std::vector<TapExecution::InterfacePorts>& interfaces,
    const ScanControl& fallback,
    const std::map<std::pair<size_t, int64_t>, char>& clocks,
    const std::function<char(const BitReference&)>& read = {},
    bool implicit_clock = true);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_TAP_EXECUTION_H_
