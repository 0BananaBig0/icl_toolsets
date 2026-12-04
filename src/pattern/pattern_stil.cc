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

TapStil::TapStil(const Netlist& netlist, const Timing& timing,
                 const std::map<std::string, Timing>& overrides)
    : netlist_(netlist) {
  if (netlist.taps.empty() || !netlist.serial_taps.empty())
    throw std::runtime_error("STIL requires independent bound TAP paths");
  const auto check_pin = [&](size_t id) {
    const auto& pin = netlist.nodes.at(id);
    if (pin.scope != 0 || pin.Width() != 1 || pin.indexed)
      throw std::runtime_error("STIL requires scalar root TAP pins");
  };
  std::set<size_t> clocks;
  for (const auto& [name, tap] : netlist.taps) {
    const auto clock = tap.pins.at("tap_scan_clock");
    check_pin(clock);
    clocks.insert(clock);
  }
  clocks_.assign(clocks.begin(), clocks.end());
  for (const auto& [name, profile] : overrides) {
    const auto pin = netlist.node_ids.find(name);
    if (pin == netlist.node_ids.end() || !clocks.count(pin->second))
      throw std::runtime_error("unknown STIL TCK pin " + name);
  }
  std::set<size_t> inputs = clocks, outputs, resets;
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
  std::vector<Timing> timings{timing};
  std::map<Timing, size_t> tables{{timing, 0}};
  text_ = "STIL 1.0;\nSignals {\n";
  for (size_t clock : clocks_) {
    const auto& name = netlist.nodes[clock].name;
    clock_names_.push_back(Signal(name));
    text_ += "  " + clock_names_.back() + " In;\n";
    const auto found = overrides.find(name);
    if (found == overrides.end()) {
      clock_tables_.push_back(0);
      continue;
    }
    const auto [entry, inserted] =
        tables.emplace(found->second, timings.size());
    if (inserted) timings.push_back(found->second);
    clock_tables_.push_back(entry->second);
  }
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
           return_group_ + " = '" + returns + "';\n}\nTiming TapTiming {\n";
  for (const auto& [period, rise, fall, strobe] : timings) {
    const size_t table = table_names_.size();
    table_names_.push_back(table ? "TapWaveform" + std::to_string(table)
                                 : "TapWaveform");
    text_ += "  WaveformTable " + table_names_.back() + " {\n    Period " +
             ns(period) + ";\n    Waveforms {\n";
    for (const auto& name : clock_names_) {
      text_ += "      " + name + " { 0 { '0ns' D; } P { '0ns' D; " + ns(rise) +
               " U; " + ns(fall) + " D; } }\n";
    }
    text_ += "      " + drive_group_ + " { 01 { '0ns' D/U; } }\n      " +
             return_group_ + " { LHX { " + ns(strobe) +
             " L/H/X; } }\n    }\n  }\n";
  }
  text_ +=
      "}\n"
      "PatternBurst TapBurst { PatList { TapPatterns; } }\n"
      "PatternExec { Timing TapTiming; PatternBurst TapBurst; }\n"
      "Pattern TapPatterns {\n  W TapWaveform;\n";
}

TapVector TapStil::Capture(const NetworkState& state,
                           const std::set<size_t>& clocks) const {
  TapVector vector{{}, {}, std::string(returns_.size(), 'X')};
  for (size_t id : clocks_) vector.clocks += clocks.count(id) ? 'P' : '0';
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

void TapStil::Append(const std::vector<TapVector>& vectors, bool reset) {
  if (vectors.empty())
    throw std::runtime_error("STIL requires a concrete TAP vector sequence");
  for (const auto& vector : vectors) {
    size_t table = 0;
    if (!reset) {
      const auto first = vector.clocks.find('P');
      if (first != std::string::npos) {
        table = clock_tables_[first];
        for (size_t i = first + 1; i < clock_tables_.size(); ++i)
          if (vector.clocks[i] == 'P' && clock_tables_[i] != table)
            throw std::runtime_error(
                "simultaneous STIL TCK pulses require matching timing");
      }
    }
    if (table != current_table_) {
      text_ += "  W " + table_names_[table] + ";\n";
      current_table_ = table;
    }
    text_ += "  V { ";
    for (size_t i = 0; i < clock_names_.size(); ++i) {
      text_ += clock_names_[i] + " = " + vector.clocks[i] + "; ";
    }
    text_ += drive_group_ + " = " + vector.drives + "; " + return_group_ +
             " = " + vector.compares + "; }\n";
  }
  has_vectors_ = true;
}

std::string TapStil::Finish() {
  if (!has_vectors_) throw std::runtime_error("STIL requires a TAP pattern");
  text_ += "  Stop;\n}\n";
  return std::move(text_);
}
}  // namespace pattern
