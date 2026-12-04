// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_stil.h"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

#include "pattern/pattern_netlist.h"
#include "pattern/pattern_tap_execution.h"

namespace pattern {
namespace {
std::string Signal(const std::string& name) {
  constexpr auto letters =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
  constexpr auto identifier =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
  if (name.empty() ||
      (name.front() != '_' && name.find_first_of(letters) != 0) ||
      name.find_first_not_of(identifier) != std::string::npos)
    throw std::runtime_error("STIL requires scalar root pin identifiers");
  return "\"" + name + "\"";
}
}  // namespace

TapStil::TapStil(const Netlist& netlist, const std::array<uint64_t, 4>& timing)
    : netlist_(netlist) {
  if (netlist.taps.empty() || !netlist.serial_taps.empty())
    throw std::runtime_error("STIL requires independent bound TAP paths");
  const auto clock = netlist.taps.begin()->second.pins.at("tap_scan_clock");
  if (std::any_of(netlist.taps.begin(), netlist.taps.end(),
                  [&](const auto& entry) {
                    return entry.second.pins.at("tap_scan_clock") != clock;
                  }))
    throw std::runtime_error("STIL requires a shared TCK");
  const auto check_pin = [&](size_t id) {
    const auto& pin = netlist.nodes.at(id);
    if (pin.scope != 0 || pin.Width() != 1 || pin.indexed)
      throw std::runtime_error("STIL requires scalar root TAP pins");
  };
  check_pin(clock);
  std::set<size_t> inputs{clock}, outputs, resets;
  for (const auto& [name, tap] : netlist.taps) {
    const auto reset = tap.pins.find("tap_scan_reset");
    if (reset == tap.pins.end())
      throw std::runtime_error("STIL requires a bound TRST on each TAP");
    check_pin(reset->second);
    if (resets.insert(reset->second).second) {
      if (!inputs.insert(reset->second).second)
        throw std::runtime_error(
            "STIL requires separate TAP reset and data pins");
      drives_.push_back(reset->second);
    }
    for (const auto* role : {"tap_scan_mode", "tap_scan_in"}) {
      const auto id = tap.pins.at(role);
      check_pin(id);
      if (!inputs.insert(id).second)
        throw std::runtime_error("STIL requires independent TMS and TDI pins");
      drives_.push_back(id);
    }
    const auto id = tap.pins.at("tap_scan_out");
    check_pin(id);
    if (!outputs.insert(id).second)
      throw std::runtime_error("STIL requires independent TDO pins");
    return_pins_.emplace(netlist.nodes[id].name, Return{name, returns_.size()});
    returns_.push_back(id);
  }
  for (size_t id = 0; id < netlist.nodes.size(); ++id) {
    const auto& pin = netlist.nodes[id];
    if (pin.kind == "DataRegister" ||
        (pin.scope == 0 && IsInputPort(pin.kind) && !inputs.count(id)))
      throw std::runtime_error(
          "STIL requires scan-only storage and no additional root inputs");
  }

  std::set<std::string> names;
  for (size_t id : inputs) names.insert(netlist.nodes[id].name);
  for (size_t id : outputs) names.insert(netlist.nodes[id].name);
  const auto group_name = [&](std::string name) {
    while (!names.insert(name).second) name += '_';
    return name;
  };
  drive_group_ = group_name("Drives");
  return_group_ = group_name("Returns");
  clock_name_ = Signal(netlist.nodes[clock].name);
  text_ = "STIL 1.0;\nSignals {\n  " + clock_name_ + " In;\n";
  const auto group = [&](const auto& pins, const char* direction) {
    std::string members;
    for (size_t id : pins) {
      const auto name = Signal(netlist.nodes[id].name);
      text_ += "  " + name + ' ' + direction + ";\n";
      if (!members.empty()) members += " + ";
      members += name;
    }
    return members;
  };
  const auto drives = group(drives_, "In");
  const auto returns = group(returns_, "Out");
  const auto ns = [](uint64_t number) {
    return "'" + std::to_string(number) + "ns'";
  };
  text_ += "}\nSignalGroups {\n  " + drive_group_ + " = '" + drives + "';\n  " +
           return_group_ + " = '" + returns +
           "';\n}\nTiming TapTiming {\n  WaveformTable TapWaveform {\n"
           "    Period " +
           ns(timing[0]) + ";\n    Waveforms {\n      " + clock_name_ +
           " { 0 { '0ns' D; } P { '0ns' D; " + ns(timing[1]) + " U; " +
           ns(timing[2]) +
           " D; } }\n"
           "      " +
           drive_group_ + " { 01 { '0ns' D/U; } }\n      " + return_group_ +
           " { LHX { " + ns(timing[3]) +
           " L/H/X; } }\n    }\n  }\n}\n"
           "PatternBurst TapBurst { PatList { TapPatterns; } }\n"
           "PatternExec { Timing TapTiming; PatternBurst TapBurst; }\n"
           "Pattern TapPatterns {\n  W TapWaveform;\n";
}

TapVector TapStil::Capture(const NetworkState& state, bool pulse) const {
  TapVector vector{pulse, {}, std::string(returns_.size(), 'X')};
  vector.drives.reserve(drives_.size());
  for (size_t id : drives_) {
    const auto bits = state.Value(id);
    if (bits != "0" && bits != "1")
      throw std::runtime_error("STIL drive is unknown at " +
                               netlist_.nodes[id].name);
    vector.drives += bits;
  }
  return vector;
}

void TapStil::Compare(const TapExecution& run, const std::string& pin,
                      char value, TapVector* vector) const {
  if (value == 'x') return;
  const auto found = return_pins_.find(pin);
  if (found == return_pins_.end())
    throw std::runtime_error(
        "STIL compare is outside the registered TAP returns");
  const auto& [name, index] = found->second;
  const auto enable = netlist_.taps.at(name).tdo_enable;
  const auto actual = run.ReadTdo(name);
  if (actual != value || (enable && run.State().Value(*enable) != "1"))
    throw std::runtime_error("STIL TDO mismatch at " + pin + ": expected " +
                             value + ", observed " + actual);
  vector->compares[index] = value == '1' ? 'H' : 'L';
}

void TapStil::Append(const std::vector<TapVector>& vectors) {
  if (vectors.empty())
    throw std::runtime_error("STIL requires a concrete TAP vector sequence");
  for (const auto& vector : vectors) {
    text_ += "  V { " + clock_name_ + " = " + (vector.clock ? "P" : "0") +
             "; " + drive_group_ + " = " + vector.drives + "; " +
             return_group_ + " = " + vector.compares + "; }\n";
  }
  has_vectors_ = true;
}

std::string TapStil::Finish() {
  if (!has_vectors_) throw std::runtime_error("STIL requires a TAP pattern");
  text_ += "  Stop;\n}\n";
  return std::move(text_);
}
}  // namespace pattern
