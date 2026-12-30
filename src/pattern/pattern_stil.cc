// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_stil.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

#include "pattern/pattern_netlist.h"
#include "pattern/pattern_tap_execution.h"

namespace pattern {
namespace {
std::string Signal(const std::string& name) {
  constexpr auto kLetters =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
  constexpr auto kIdentifier =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
  if (name.empty() ||
      (name.front() != '_' && name.find_first_of(kLetters) != 0) ||
      name.find_first_not_of(kIdentifier) != std::string::npos) {
    throw std::runtime_error("STIL requires scalar root pin identifiers");
  }
  return "\"" + name + "\"";
}

void AppendRepeatedVector(std::string* pattern, const std::string& row,
                          uint64_t count, size_t inner_loops = 0) {
  // IEEE 1450-1999 guarantees reader support for signed 32-bit integers.
  constexpr uint64_t kMaxLoopCount = std::numeric_limits<int32_t>::max();
  if (count > kMaxLoopCount) {
    AppendRepeatedVector(pattern, row, count / kMaxLoopCount, inner_loops + 1);
    count %= kMaxLoopCount;
    if (!count) return;
  }
  std::string indent = "  ";
  const auto open = [&](uint64_t loops) {
    *pattern += indent + "Loop " + std::to_string(loops) + " {\n";
    indent += "  ";
  };
  if (count > 1) open(count);
  for (size_t i = 0; i < inner_loops; ++i) open(kMaxLoopCount);
  *pattern += indent + row;
  while (indent.size() > 2) {
    indent.resize(indent.size() - 2);
    *pattern += indent + "}\n";
  }
}
}  // namespace

void TapStil::ValidateTiming(const Timing& timing) {
  const auto [period, rise, fall, strobe] = timing;
  if (!strobe || strobe >= rise || rise >= fall || fall >= period) {
    throw std::runtime_error(
        "STIL timing requires 0 < strobe < rise < fall < period");
  }
}

TapClockTimings ResolveTapTimings(
    const Netlist& netlist, const TapStil::Timing& timing,
    const std::map<std::string, TapStil::Timing>& overrides) {
  TapStil::ValidateTiming(timing);
  TapClockTimings clocks;
  for (const auto& [name, tap] : netlist.taps) {
    clocks.emplace(tap.pins.at("tap_scan_clock"), timing);
  }
  for (const auto& [name, profile] : overrides) {
    TapStil::ValidateTiming(profile);
    const auto pin = netlist.node_ids.find(name);
    if (pin == netlist.node_ids.end() || !clocks.count(pin->second)) {
      throw std::runtime_error("unknown STIL TCK pin " + name);
    }
    clocks.at(pin->second) = profile;
  }
  return clocks;
}

TapStil::TapStil(const Netlist& netlist, const Timing& timing,
                 const std::map<std::string, Timing>& overrides)
    : netlist_(netlist) {
  if (netlist.taps.empty()) {
    throw std::runtime_error("STIL requires a bound TAP path");
  }
  const bool cascade = !netlist.serial_taps.empty();
  const auto check_pin = [&](size_t id) {
    const auto& pin = netlist.nodes.at(id);
    if (pin.scope != 0 || pin.Width() != 1 || pin.indexed) {
      throw std::runtime_error("STIL requires scalar root TAP pins");
    }
  };
  const auto clock_timing = ResolveTapTimings(netlist, timing, overrides);
  for (const auto& [clock, profile] : clock_timing) {
    check_pin(clock);
    clocks_.push_back(clock);
  }
  std::set<size_t> inputs(clocks_.begin(), clocks_.end());
  std::set<size_t> outputs, resets, modes, serial_inputs;
  for (const auto& [name, tap] : netlist.taps) {
    const size_t domain = std::lower_bound(clocks_.begin(), clocks_.end(),
                                           tap.pins.at("tap_scan_clock")) -
                          clocks_.begin();
    const auto reset = tap.pins.find("tap_scan_reset");
    if (reset != tap.pins.end()) {
      check_pin(reset->second);
      if (resets.insert(reset->second).second) {
        if (!inputs.insert(reset->second).second) {
          throw std::runtime_error(
              "STIL requires separate TAP reset and data pins");
        }
        drives_.push_back(reset->second);
        drive_domains_.push_back(clocks_.size());
      }
    }
    const auto add_drive = [&, &tap_pins = tap.pins](const char* role,
                                                     std::set<size_t>& pins) {
      const auto id = tap_pins.at(role);
      check_pin(id);
      if (!inputs.insert(id).second) {
        if (pins.count(id)) return;
        throw std::runtime_error("STIL requires independent TMS and TDI pins");
      }
      pins.insert(id);
      drives_.push_back(id);
      drive_domains_.push_back(domain);
    };
    add_drive("tap_scan_mode", modes);
    add_drive("tap_scan_in", serial_inputs);
    const auto id = tap.pins.at("tap_scan_out");
    if (cascade && netlist.nodes.at(id).scope != 0) continue;
    check_pin(id);
    if (!outputs.insert(id).second) {
      throw std::runtime_error("STIL requires independent TDO pins");
    }
    return_pins_.emplace(netlist.nodes[id].name, Return{name, returns_.size()});
    returns_.push_back(id);
    return_domains_.push_back(domain);
  }
  for (size_t id : outputs) {
    if (inputs.count(id)) {
      throw std::runtime_error("STIL requires independent TDO pins");
    }
  }
  for (size_t id = 0; id < netlist.nodes.size(); ++id) {
    const auto& pin = netlist.nodes[id];
    if (pin.kind == "DataRegister" ||
        (pin.scope == 0 && IsInputPort(pin.kind) && !inputs.count(id))) {
      throw std::runtime_error(
          "STIL requires scan-only storage and no additional root inputs");
    }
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
  timings_.push_back(timing);
  std::map<Timing, size_t> tables{{timing, 0}};
  text_ = "STIL 1.0;\nSignals {\n";
  for (const auto& [clock, profile] : clock_timing) {
    const auto& name = netlist.nodes[clock].name;
    clock_names_.push_back(Signal(name));
    text_ += "  " + clock_names_.back() + " In;\n";
    const auto [entry, inserted] = tables.emplace(profile, timings_.size());
    if (inserted) timings_.push_back(profile);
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
  text_ += "}\nSignalGroups {\n  " + drive_group_ + " = '" + drives + "';\n  " +
           return_group_ + " = '" + returns + "';\n}\nTiming TapTiming {\n";
  for (const auto& profile : timings_) AddTable(profile, ClockWaveform::kPulse);
  patterns_ = "  W TapWaveform;\n";
}

size_t TapStil::AddTable(const Timing& timing, ClockWaveform waveform) {
  const auto ns = [](uint64_t number) {
    return "'" + std::to_string(number) + "ns'";
  };
  const size_t table = table_names_.size();
  table_names_.push_back(table ? "TapWaveform" + std::to_string(table)
                               : "TapWaveform");
  text_ += "  WaveformTable " + table_names_.back() + " {\n    Period " +
           ns(timing[0]) + ";\n    Waveforms {\n";
  for (size_t i = 0; i < clock_names_.size(); ++i) {
    text_ += "      " + clock_names_[i];
    if (waveform == ClockWaveform::kLevel) {
      text_ += " { 01 { '0ns' D/U; } }\n";
    } else {
      const auto& clock = waveform == ClockWaveform::kPerClockPulse
                              ? timings_[clock_tables_[i]]
                              : timing;
      text_ += " { 0 { '0ns' D; } P { '0ns' D; " + ns(clock[1]) + " U; " +
               ns(clock[2]) + " D; } }\n";
    }
  }
  text_ += "      " + drive_group_ + " { 01 { '0ns' D/U; } }\n      " +
           return_group_ + " { LHX { " + ns(timing[3]) +
           " L/H/X; } }\n    }\n  }\n";
  return table;
}

TapVector TapStil::Capture(const NetworkState& state,
                           const std::set<size_t>& clocks) const {
  TapVector vector{{}, {}, std::string(returns_.size(), 'X')};
  for (size_t id : clocks_) vector.clocks += clocks.count(id) ? 'P' : '0';
  vector.drives.reserve(drives_.size());
  for (size_t id : drives_) {
    const auto bits = state.Value(id);
    if (bits != "0" && bits != "1") {
      throw std::runtime_error("STIL drive is unknown at " +
                               netlist_.nodes[id].name);
    }
    vector.drives += bits;
  }
  return vector;
}

TapVector TapStil::CaptureLevels(const NetworkState& state,
                                 uint64_t duration) const {
  auto vector = Capture(state, {});
  for (size_t i = 0; i < clocks_.size(); ++i) {
    vector.clocks[i] = state.Value(clocks_[i]).front();
  }
  vector.duration = duration;
  return vector;
}

void TapStil::Compare(const TapExecution& run, const std::string& pin,
                      char value, TapVector* vector) const {
  if (value == 'x') return;
  const auto found = return_pins_.find(pin);
  if (found == return_pins_.end()) {
    throw std::runtime_error(
        "STIL compare is outside the registered TAP returns");
  }
  const auto& [name, index] = found->second;
  const auto enable = netlist_.taps.at(name).tdo_enable;
  const auto actual = run.ReadTdo(name);
  if (actual != value || (enable && run.State().Value(*enable) != "1")) {
    throw std::runtime_error("STIL TDO mismatch at " + pin + ": expected " +
                             value + ", observed " + actual);
  }
  vector->compares.at(index) = value == '1' ? 'H' : 'L';
}

bool TapStil::HasDifferentTimeplates(const std::set<size_t>& active) const {
  std::optional<size_t> first;
  for (size_t i = 0; i < clocks_.size(); ++i) {
    if (!active.empty() && !active.count(clocks_[i])) continue;
    if (first && *first != clock_tables_[i]) return true;
    first = clock_tables_[i];
  }
  return false;
}

std::optional<TapStil::CascadeCycle> TapStil::CascadeTiming(
    const std::vector<std::string>& prefix, const std::set<size_t>& active,
    const TapExecution& start) const {
  if (prefix.empty()) {
    throw std::runtime_error("serial TAP STIL requires a TAP prefix");
  }
  if (active.empty()) {
    throw std::runtime_error("serial TAP STIL requires an active TCK");
  }
  const auto table = [&](size_t pin) {
    const auto it = std::lower_bound(clocks_.begin(), clocks_.end(), pin);
    if (it == clocks_.end() || *it != pin) {
      throw std::runtime_error("serial TAP STIL has an unregistered TCK");
    }
    return clock_tables_[it - clocks_.begin()];
  };
  const auto first = table(*active.begin());
  if (std::all_of(active.begin(), active.end(),
                  [&](size_t pin) { return table(pin) == first; })) {
    return std::nullopt;
  }
  const auto& pins = netlist_.taps.at(prefix.back()).pins;
  const uint64_t period = timings_[first][0];
  const uint64_t strobe = timings_[table(pins.at("tap_scan_clock"))][3];
  const auto& output = netlist_.nodes[pins.at("tap_scan_out")].name;
  const auto found = return_pins_.find(output);
  if (found == return_pins_.end()) {
    throw std::runtime_error("serial TAP STIL requires an exposed return");
  }
  CascadeCycle cycle{output, found->second.index, {}};
  std::map<uint64_t, CascadeCycle::Event> events;
  events.try_emplace(0);
  events.try_emplace(strobe);
  for (size_t pin : active) {
    const auto& timing = timings_[table(pin)];
    if (timing[0] != period) {
      throw std::runtime_error("serial TAP STIL requires a common period");
    }
    if (strobe >= timing[1]) {
      throw std::runtime_error(
          "serial TAP STIL requires its strobe before every active TCK rise");
    }
    events[timing[1]].rising.insert(pin);
    events[timing[2]].falling.insert(pin);
  }
  for (size_t i = 1; i < prefix.size(); ++i) {
    const auto clock = [&](size_t device) {
      return netlist_.taps.at(prefix[device]).pins.at("tap_scan_clock");
    };
    // TDO retains the old shifted bit only up to the upstream falling edge.
    if (timings_[table(clock(i))][1] >= timings_[table(clock(i - 1))][2]) {
      throw std::runtime_error(
          "serial TAP STIL downstream rise reaches the upstream falling edge "
          "or later at " +
          prefix[i]);
    }
  }
  for (size_t pin : clocks_) {
    if (start.State().Value(pin) != "0") {
      throw std::runtime_error("serial TAP STIL requires low starting TCKs");
    }
  }
  std::string levels(clocks_.size(), '0');
  for (auto it = events.begin(); it != events.end(); ++it) {
    auto& event = it->second;
    if (!event.rising.empty() && !event.falling.empty()) {
      throw std::runtime_error("serial TAP STIL has coincident opposite edges");
    }
    for (size_t i = 0; i < clocks_.size(); ++i) {
      if (event.falling.count(clocks_[i])) levels[i] = '0';
      if (event.rising.count(clocks_[i])) levels[i] = '1';
    }
    event.clocks = levels;
    event.strobe = it->first == strobe;
    const auto next = std::next(it);
    event.duration = (next == events.end() ? period : next->first) - it->first;
    cycle.events.push_back(std::move(event));
  }
  return cycle;
}

void TapStil::ReplayCascadeCycle(
    const CascadeCycle& cycle, const std::map<size_t, std::string>& pins,
    const TapVector& nominal, TapExecution& run,
    const std::function<void(const NetworkState&)>& check,
    std::vector<TapVector>* vectors) const {
  const char care = nominal.compares.at(cycle.return_index);
  run.Drive(pins);
  check(run.State());
  for (const auto& event : cycle.events) {
    if (event.strobe && care == 'X') {
      vectors->back().duration += event.duration;
      continue;
    }
    TapVector vector{event.clocks, nominal.drives,
                     std::string(returns_.size(), 'X'), event.duration};
    if (!event.rising.empty()) {
      run.RisingEdge(event.rising, check);
      check(run.State());
    }
    if (!event.falling.empty()) {
      run.FallingEdge(event.falling, check);
      check(run.State());
    }
    if (event.strobe) {
      Compare(run, cycle.output, care == 'H' ? '1' : '0', &vector);
    }
    vectors->push_back(std::move(vector));
  }
}

uint64_t TapStil::CommonWaitPeriod() const {
  const auto period = timings_[clock_tables_.front()][0];
  if (std::any_of(clock_tables_.begin(), clock_tables_.end(),
                  [&](size_t id) { return timings_[id][0] != period; })) {
    throw std::runtime_error(
        "concurrent waits require matching STIL TCK periods");
  }
  return period;
}

void TapStil::CheckActiveTckPeriod(uint64_t period) const {
  if (CommonWaitPeriod() != period) {
    throw std::runtime_error("active TCK period differs from STIL TCK period");
  }
}

void TapStil::CheckIsolation(const TapExecution& run) const {
  if (isolation_checked_) return;
  run.CheckClockIsolation("concurrent STIL");
  isolation_checked_ = true;
}

void TapStil::Retime(
    std::vector<TapVector>* vectors, TapExecution& start,
    const TapExecution& reference,
    const std::function<void(const NetworkState&)>& check) const {
  CheckIsolation(start);
  if (vectors->size() < 2 || !start.InRunTestIdle() ||
      !reference.InRunTestIdle()) {
    throw std::runtime_error(
        "concurrent STIL requires a complete idle-to-idle scan");
  }
  for (const auto& vector : *vectors) {
    CheckVector(vector);
    if (vector.repetitions != 1) {
      throw std::runtime_error("concurrent STIL requires one pulse per row");
    }
  }
  const auto count = vectors->size();
  const auto limit = std::numeric_limits<uint64_t>::max();
  // The scan ends with Update followed by one pulse into Run-Test/Idle.
  std::vector<uint64_t> offsets;
  uint64_t update = 0;
  for (size_t table : clock_tables_) {
    const auto [period, rise, fall, strobe] = timings_[table];
    if (count > limit / period) {
      throw std::runtime_error(
          "concurrent STIL duration exceeds whole ns range");
    }
    offsets.push_back((count - 2) * period + fall);
    update = std::max(update, offsets.back());
  }
  uint64_t end = 0;
  struct Event {
    std::vector<std::pair<size_t, char>> drives, compares;
    std::set<size_t> rising, falling;
  };
  auto held = Capture(start.State(), {});
  std::vector<std::vector<size_t>> domain_drives(clocks_.size());
  std::vector<std::vector<size_t>> domain_returns(clocks_.size());
  for (size_t pin = 0; pin < drives_.size(); ++pin) {
    const auto domain = drive_domains_[pin];
    if (domain < clocks_.size()) {
      domain_drives[domain].push_back(pin);
    } else if (std::any_of(vectors->begin(), vectors->end(),
                           [&](const auto& vector) {
                             return vector.drives[pin] != held.drives[pin];
                           })) {
      throw std::runtime_error("concurrent STIL requires stable TRST");
    }
  }
  for (size_t pin = 0; pin < returns_.size(); ++pin) {
    domain_returns[return_domains_[pin]].push_back(pin);
  }
  std::map<uint64_t, Event> events;
  events.try_emplace(0);
  for (size_t i = 0; i < clocks_.size(); ++i) {
    if (start.State().Value(clocks_[i]) != "0") {
      throw std::runtime_error(
          "concurrent STIL requires low clocks at scan start");
    }
    const auto [period, rise, fall, strobe] = timings_[clock_tables_[i]];
    offsets[i] = update - offsets[i];
    const uint64_t duration = count * period;
    if (offsets[i] > limit - duration) {
      throw std::runtime_error(
          "concurrent STIL duration exceeds whole ns range");
    }
    end = std::max(end, offsets[i] + duration);
    for (size_t cycle = 0; cycle < count; ++cycle) {
      const auto& vector = (*vectors)[cycle];
      if (vector.clocks[i] != 'P') {
        throw std::runtime_error(
            "concurrent STIL requires a complete pulse stream");
      }
      const uint64_t base = offsets[i] + cycle * period;
      events[base + rise].rising.insert(clocks_[i]);
      events[base + fall].falling.insert(clocks_[i]);
      for (size_t pin : domain_drives[i]) {
        const char previous =
            cycle ? (*vectors)[cycle - 1].drives[pin] : held.drives[pin];
        if (vector.drives[pin] != previous) {
          events[base].drives.emplace_back(pin, vector.drives[pin]);
        }
      }
      for (size_t pin : domain_returns[i]) {
        if (vector.compares[pin] != 'X') {
          events[base + strobe].compares.emplace_back(pin,
                                                      vector.compares[pin]);
        }
      }
    }
  }
  std::vector<TapVector> retimed;
  retimed.reserve(events.size());
  for (auto it = events.begin(); it != events.end(); ++it) {
    const auto& event = it->second;
    if (!event.drives.empty()) {
      std::map<size_t, std::string> pins;
      for (const auto& [pin, value] : event.drives) {
        pins.emplace(drives_[pin], std::string(1, value));
        held.drives[pin] = value;
      }
      start.Drive(pins);
      if (check) check(start.State());
    }
    auto vector = held;
    for (const auto& [pin, value] : event.compares) {
      Compare(start, netlist_.nodes[returns_[pin]].name,
              value == 'H' ? '1' : '0', &vector);
    }
    if (!event.falling.empty()) {
      start.FallingEdge(event.falling, check);
      if (check) check(start.State());
    }
    if (!event.rising.empty()) {
      start.RisingEdge(event.rising, check);
      if (check) check(start.State());
    }
    for (size_t i = 0; i < clocks_.size(); ++i) {
      if (event.falling.count(clocks_[i])) held.clocks[i] = '0';
      if (event.rising.count(clocks_[i])) held.clocks[i] = '1';
    }
    vector.clocks = held.clocks;
    const auto next = std::next(it);
    vector.duration = (next == events.end() ? end : next->first) - it->first;
    retimed.push_back(std::move(vector));
  }
  if (!start.InRunTestIdle() || !start.State().SameState(reference.State())) {
    throw std::runtime_error("concurrent STIL replay changed the scan result");
  }
  *vectors = std::move(retimed);
}

void TapStil::CheckVector(const TapVector& vector) const {
  // Level and pulse tables have different clock alphabets.
  if (vector.clocks.size() != clocks_.size() ||
      vector.drives.size() != drives_.size() ||
      vector.compares.size() != returns_.size() || !vector.repetitions ||
      vector.clocks.find_first_not_of(vector.duration ? "01" : "0P") !=
          std::string::npos ||
      vector.drives.find_first_not_of("01") != std::string::npos ||
      vector.compares.find_first_not_of("LHX") != std::string::npos) {
    throw std::runtime_error("invalid STIL vector for the active pin map");
  }
}

void TapStil::Append(const std::vector<TapVector>& vectors, bool reset) {
  if (vectors.empty()) {
    throw std::runtime_error("STIL requires a concrete TAP vector sequence");
  }
  // Reject the entire batch before changing tables or emitting any rows.
  for (const auto& vector : vectors) {
    CheckVector(vector);
    if (vector.independent_idle) {
      CommonWaitPeriod();
      continue;
    }
    if (reset || vector.duration) continue;
    const auto first = vector.clocks.find('P');
    if (first == std::string::npos) continue;
    for (size_t i = first + 1; i < clock_tables_.size(); ++i) {
      if (vector.clocks[i] == 'P' && clock_tables_[i] != clock_tables_[first]) {
        throw std::runtime_error(
            "simultaneous STIL TCK pulses require matching timing");
      }
    }
  }
  for (const auto& vector : vectors) {
    size_t table = 0;
    if (vector.duration) {
      const auto [entry, inserted] =
          event_tables_.emplace(vector.duration, table_names_.size());
      table = entry->second;
      if (inserted) AddTable({vector.duration, 0, 0, 0}, ClockWaveform::kLevel);
    } else if (vector.independent_idle) {
      if (!independent_idle_table_) {
        independent_idle_table_ = AddTable(timings_[clock_tables_.front()],
                                           ClockWaveform::kPerClockPulse);
      }
      table = *independent_idle_table_;
    } else if (!reset) {
      const auto first = vector.clocks.find('P');
      if (first != std::string::npos) {
        table = clock_tables_[first];
      }
    }
    if (table != current_table_) {
      patterns_ += "  W " + table_names_[table] + ";\n";
      current_table_ = table;
    }
    const size_t start = patterns_.size();
    patterns_ += "  V { ";
    for (size_t i = 0; i < clock_names_.size(); ++i) {
      patterns_ += clock_names_[i] + " = " + vector.clocks[i] + "; ";
    }
    patterns_ += drive_group_ + " = " + vector.drives + "; " + return_group_ +
                 " = " + vector.compares + "; }\n";
    if (vector.repetitions > 1) {
      auto row = patterns_.substr(start + 2);
      patterns_.resize(start);
      AppendRepeatedVector(&patterns_, row, vector.repetitions);
    }
  }
  has_vectors_ = true;
}

void TapStil::AppendNote(const std::string& text) {
  // Keep every physical line inside a comment, even for computed Tcl text.
  size_t start = 0;
  for (;;) {
    const auto end = text.find_first_of("\r\n", start);
    patterns_ += "  // ";
    patterns_.append(text, start, end - start);
    patterns_ += '\n';
    if (end == std::string::npos) return;
    start = end + 1;
    if (text[end] == '\r' && start < text.size() && text[start] == '\n') {
      ++start;
    }
  }
}

std::string TapStil::Finish() {
  if (!has_vectors_) throw std::runtime_error("STIL requires a TAP pattern");
  text_ +=
      "}\n"
      "PatternBurst TapBurst { PatList { TapPatterns; } }\n"
      "PatternExec { Timing TapTiming; PatternBurst TapBurst; }\n"
      "Pattern TapPatterns {\n";
  patterns_ += "  Stop;\n}\n";
  return std::move(text_) + std::move(patterns_);
}
}  // namespace pattern
