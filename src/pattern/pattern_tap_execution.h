// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_TAP_EXECUTION_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_TAP_EXECUTION_H_

#include <functional>
#include <optional>

#include "pattern/pattern_state.h"
#include "pattern/pattern_tap.h"

namespace pattern {
// Source-less shift outputs on direct, non-broadcast host/client pairs.
using ScanPin = std::pair<size_t, int64_t>;
std::map<ScanPin, ScanPin> ImplicitShiftReceivers(
    const Netlist& netlist,
    const std::vector<ScanInterfaceBinding>& interfaces);

// Observed pin events execute the TAPs driven by those clocks. The immutable
// netlist must outlive the executor. This is hardware replay, not pattern
// scheduling.
class TapExecution {
 public:
  using InterfacePorts =
      std::map<std::string, std::set<std::pair<size_t, int64_t>>>;
  const NetworkState& State() const { return state_; }
  bool SameState(const TapExecution& other) const;
  bool InRunTestIdle() const;
  // Timed waits can separate clocks coupled only through scan capture data.
  // In that mode, return the group ID of each clock that shares capture data.
  std::map<size_t, size_t> CheckClockIsolation(
      const std::string& operation, bool allow_capture_links = false) const;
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
  // The external TDO on a Tessent controller holds its serial bit while TCK
  // is high. The output-enable pin, when declared, is a separate signal.
  char ReadTdo(const std::string& tap) const;
  void Assume(size_t node, const std::string& value);
  explicit TapExecution(const Netlist& netlist);
  void Drive(const std::string& port, const std::string& value);
  // Stage one pin snapshot before settling controller and network resets.
  void Drive(const std::map<size_t, std::string>& values);
  // One parallel input event, without advancing the TAP state machines.
  void ApplyInputs(const std::map<size_t, std::string>& values,
                   const NetworkState::Check& check = {});
  // Interior Shift-DR cycles only. The caller proves a fixed, noninverted
  // SI-first chain with no intermediate samples, resets or side effects.
  // Replay the first and last clock normally, including TDO and Exit1-DR.
  void ShiftData(const std::vector<size_t>& chain, const std::string& serial);
  void RisingEdge(const std::string& clock);
  void FallingEdge(const std::string& clock);
  // One observed logical edge across equivalent, unconnected root TCK ports.
  // A nonempty instrument route requires matching physical CSU events on
  // every receiver and a separate functional clock for writable DataRegisters.
  void PrepareInternalScan(const std::set<size_t>& instruments = {});
  void RisingEdge(const std::set<size_t>& clocks,
                  const NetworkState::Check& check = {}, bool internal = false);
  void FallingEdge(const std::set<size_t>& clocks,
                   const NetworkState::Check& check = {},
                   bool internal = false);
  std::string Value(const std::string& path, bool scan = false) const;

 private:
  void CheckCascadeIsolation() const;
  std::map<size_t, char> SampleSerialWire() const;
  char SerialTdo(const std::string& tap,
                 const std::map<size_t, char>& sampled) const;
  char LatchedTdo(const std::string& tap,
                  const std::map<size_t, char>& sampled) const;
  std::vector<std::pair<size_t, char>> ClosingTdo(
      const std::map<size_t, std::string>& inputs) const;
  void Edge(const std::set<size_t>& clock_ids, bool rising,
            const NetworkState::Check& check = {}, bool internal = false);
  void GlobalReset();
  void Synchronize(const std::string& name, char reset_ir = '0',
                   bool instruction_changed = true);
  void Trace(
      BitReference output, char selected, std::map<size_t, char>* active,
      bool all = false, const std::set<std::pair<size_t, int64_t>>& stops = {},
      std::set<std::pair<size_t, int64_t>>* pins = nullptr,
      size_t* work = nullptr,
      std::map<std::pair<size_t, int64_t>, char>* active_pins = nullptr) const;
  std::map<size_t, char> Active(
      const TapRuntimeModel& tap,
      std::map<std::pair<size_t, int64_t>, char>* active_pins = nullptr) const;
  std::map<size_t, ScanControl> Controls(
      const TapRuntimeModel& tap, const TapActions& actions,
      const std::map<std::pair<size_t, int64_t>, char>& clocks,
      bool internal) const;
  const Netlist& netlist_;
  NetworkState state_;
  std::map<std::string, TapInstructionRegister> controllers_;
  struct TdoLatch {
    std::string tap;
    char held = 'x';
  };
  std::map<size_t, TdoLatch> tdo_latches_;
  std::map<size_t, size_t> tdo_ports_;
  std::map<size_t, std::optional<size_t>> builtin_bypass_;
  std::map<size_t, std::set<size_t>> owned_registers_;
  std::map<size_t, std::vector<InterfacePorts>> register_ports_;
  std::set<size_t> instrument_route_;
  bool internal_prepared_ = false;
  std::map<size_t, std::pair<size_t, int64_t>> host_select_returns_;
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
