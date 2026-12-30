// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_tap_execution.h"

#include <algorithm>
#include <numeric>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace pattern {
namespace {
constexpr size_t kMissing = std::numeric_limits<size_t>::max();
char And(char a, char b) {
  return a == '0' || b == '0' ? '0' : a == '1' && b == '1' ? '1' : 'x';
}
char Or(char a, char b) {
  return a == '1' || b == '1' ? '1' : a == '0' && b == '0' ? '0' : 'x';
}
bool IdcodeSelected(const TapRuntimeModel& tap, const NetworkState& state) {
  return tap.bsdl.idcode && state.Value(tap.instruction_register) ==
                                tap.bsdl.opcodes.at("IDCODE").front();
}
std::set<std::pair<size_t, int64_t>> SerialIngress(const Netlist& netlist,
                                                   const TapRuntimeModel& tap) {
  if (!tap.serial_predecessor) return {};
  return {{tap.scan_input, netlist.nodes.at(tap.scan_input).left}};
}
char Match(const std::string& bits, const std::string& code) {
  char result = '1';
  for (size_t i = 0; i < bits.size(); ++i) {
    if (code.at(i) == 'x') {
      continue;
    }
    if (bits[i] == 'x') {
      result = 'x';
    } else if (bits[i] != code[i]) {
      return '0';
    }
  }
  return result;
}
}  // namespace
std::map<ScanPin, ScanPin> ImplicitShiftReceivers(
    const Netlist& netlist,
    const std::vector<ScanInterfaceBinding>& interfaces) {
  if (!netlist.broadcast_declarations_known ||
      std::any_of(netlist.scopes.begin(), netlist.scopes.end(),
                  [](const auto& scope) {
                    return !scope.broadcast_interfaces.empty();
                  })) {
    return {};
  }
  const auto source = [&](ScanPin pin) -> ScanPin {
    const auto& node = netlist.nodes[pin.first];
    const auto input = node.inputs.find("Source");
    if (input == node.inputs.end()) return {kMissing, 0};
    const auto& bit =
        input->second.at(node.left >= pin.second ? node.left - pin.second
                                                 : pin.second - node.left);
    if (bit.inverted) return {kMissing, 0};
    return {bit.node, bit.index};
  };
  // 6.4.6.8 and 6.7(a). With no separate select, the receiver's
  // implicit select qualifies shift on the active serial path only.
  using Link = std::tuple<ScanPin, ScanPin, ScanPin>;
  std::map<Link, ScanPin> clients, hosts;
  std::map<ScanPin, size_t> uses;
  for (const auto& binding : interfaces) {
    const auto& lane = binding.interface;
    const bool host = lane.kind == ScanInterfaceKind::kHost;
    if (!host && lane.kind != ScanInterfaceKind::kClient) continue;
    ScanPin input{kMissing, 0}, output{kMissing, 0}, shift{kMissing, 0};
    bool selected = false;
    for (const auto& bit : lane.ports) {
      const auto& node = netlist.nodes[bit.node];
      const ScanPin pin{bit.node, bit.index};
      if (node.kind == "ScanInPort") input = pin;
      if (node.kind == "ScanOutPort") output = pin;
      if (node.kind == "SelectPort") selected = true;
      if (node.kind == "ShiftEnPort") {
        shift = pin;
        ++uses[pin];
      }
      if (node.kind == "ToShiftEnPort" && !node.inputs.count("Source")) {
        shift = pin;
      }
    }
    if (selected || input.first == kMissing || output.first == kMissing ||
        shift.first == kMissing || !lane.chains.empty()) {
      continue;
    }
    if (!host) {
      clients.emplace(Link{source(input), output, source(shift)}, shift);
    } else if (lane.ports.size() == 3 && !lane.default_load) {
      hosts.emplace(Link{output, source(input), shift}, input);
    }
  }
  std::map<ScanPin, ScanPin> result;
  for (const auto& [link, input] : hosts) {
    const auto client = clients.find(link);
    if (client != clients.end() && uses.at(client->second) == 1) {
      result.emplace(input, client->second);
    }
  }
  return result;
}
TapExecution::TapExecution(const Netlist& netlist)
    : netlist_(netlist), state_(netlist) {
  for (const auto& [name, tap] : netlist.taps) {
    controllers_.emplace(name, TapInstructionRegister(tap.bsdl));
    // The inserted IR latch samples Test-Logic-Reset on falling TCK. TRST
    // still resets it asynchronously through the controller's own state.
    if (tap.inserted_controller) {
      state_.controller_reset_registers_.insert(tap.instruction_register);
    }
    if (netlist.nodes.at(tap.ir_select).kind == "ToIRSelectPort") {
      const auto root = tap.pins.at("tap_scan_out");
      tdo_latches_.emplace(root, TdoLatch{name});
      // Binding proved these are direct scalar forwarding ports on one pin.
      for (size_t port = root;;) {
        tdo_ports_.emplace(port, root);
        if (port == tap.scan_output) break;
        port = netlist.nodes.at(port).inputs.at("Source").front().node;
      }
    }
    Synchronize(name);
    std::map<size_t, char> owned;
    const auto stops = SerialIngress(netlist, tap);
    for (const auto& [instruction, id] : tap.scan_returns) {
      Trace({id, netlist.nodes.at(id).left}, '1', &owned, true, stops);
    }
    for (const auto& [reg, id] : tap.data_registers) {
      owned[id] = '1';
    }
    for (const auto& [id, enabled] : owned) {
      owned_registers_[tap.instruction_register].insert(id);
    }
  }
  // Associate only SelectPorts listed by an interface containing this register.
  // A stand-alone SelectPort has DataInPort semantics (IEEE 6.4.6.11).
  const auto interfaces = EffectiveScanInterfaces(netlist);
  std::set<ScanPin> implicit_shifts;
  for (const auto& [ret, pin] : ImplicitShiftReceivers(netlist, interfaces)) {
    implicit_shifts.insert(pin);
  }
  for (const auto& interface : interfaces) {
    // Forwarding to a downstream client does not give the host's serial
    // output a second set of capture, shift or update controls.
    if (netlist.taps.empty() &&
        interface.interface.kind == ScanInterfaceKind::kHost) {
      continue;
    }
    const auto bind = [&](const std::vector<BitReference>& chain) {
      std::map<size_t, char> members;
      std::set<std::pair<size_t, int64_t>> stops;
      for (const auto& port : chain) {
        if (netlist.nodes.at(port.node).kind == "ScanInPort") {
          stops.emplace(port.node, port.index);
        }
      }
      for (const auto& port : chain) {
        if (netlist.nodes.at(port.node).kind == "ScanOutPort") {
          Trace(port, '1', &members, true, stops);
        }
      }
      for (const auto& [id, selected] : members) {
        if (netlist.nodes[id].scope != interface.scope) {
          continue;
        }
        InterfacePorts controls;
        for (const auto& port : chain) {
          const auto& node = netlist.nodes.at(port.node);
          controls[node.kind].insert({port.node, port.index});
        }
        for (const auto& port : interface.interface.ports) {
          const auto& node = netlist.nodes.at(port.node);
          controls[node.kind].insert({port.node, port.index});
        }
        const auto shift = controls.find("ShiftEnPort");
        if (shift != controls.end() && shift->second.size() == 1 &&
            implicit_shifts.count(*shift->second.begin())) {
          controls.erase(shift);
        }
        register_ports_[id].push_back(std::move(controls));
      }
    };
    if (interface.interface.chains.empty()) {
      bind(interface.interface.ports);
    } else {
      for (const auto& chain : interface.interface.chains) {
        bind(chain.ports);
      }
    }
  }
  if (!netlist_.serial_taps.empty()) CheckCascadeIsolation();
}
bool TapExecution::SameState(const TapExecution& other) const {
  if (!state_.SameState(other.state_) ||
      builtin_bypass_ != other.builtin_bypass_ ||
      instrument_route_ != other.instrument_route_ ||
      internal_prepared_ != other.internal_prepared_) {
    return false;
  }
  // The matched netlist defines the same controller and latch keys.
  for (const auto& [name, controller] : controllers_) {
    if (!controller.SameState(other.controllers_.at(name))) return false;
  }
  for (const auto& [id, latch] : tdo_latches_) {
    if (latch.held != other.tdo_latches_.at(id).held) return false;
  }
  return true;
}

std::map<size_t, size_t> TapExecution::CheckClockIsolation(
    const std::string& operation, bool allow_capture_links) const {
  std::set<size_t> clocks, stable_resets;
  for (const auto& [name, tap] : netlist_.taps) {
    clocks.insert(tap.pins.at("tap_scan_clock"));
    const auto reset = tap.pins.find("tap_scan_reset");
    if (reset == tap.pins.end()) continue;
    const auto& port = netlist_.nodes[reset->second];
    if (port.scope != 0 || port.inputs.count("Source")) {
      throw std::runtime_error(operation + " requires root TRST inputs");
    }
    stable_resets.insert(reset->second);
  }
  // Clock domains may share literals and stable asynchronous reset inputs.
  std::vector<size_t> parent(netlist_.nodes.size());
  std::iota(parent.begin(), parent.end(), size_t{0});
  const auto root = [&](size_t id) {
    while (parent[id] != id) {
      parent[id] = parent[parent[id]];
      id = parent[id];
    }
    return id;
  };
  const auto join = [&](size_t a, size_t b) {
    if (b < parent.size() && !stable_resets.count(a) &&
        !stable_resets.count(b)) {
      parent[root(a)] = root(b);
    }
  };
  std::vector<size_t> capture_registers;
  for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
    const auto& node = netlist_.nodes[id];
    const auto sources = [&](const auto& bits) {
      for (const auto& bit : bits) join(id, bit.node);
    };
    for (const auto& [name, bits] : node.inputs) {
      if (allow_capture_links && node.kind == "ScanRegister" &&
          name == "CaptureSource") {
        capture_registers.push_back(id);
      } else {
        sources(bits);
      }
    }
    for (const auto& choice : node.choices) sources(choice.source);
    for (const auto& source : node.one_hot_sources) sources(source.bits);
    for (const auto& instruction : node.logic) sources(instruction.signals);
    if (node.reset) join(id, node.reset->node);
  }
  for (const auto& [name, tap] : netlist_.taps) {
    const size_t ir = tap.instruction_register;
    for (const auto* ports : {&tap.pins, &tap.controls,
                              &tap.instruction_selects, &tap.scan_returns}) {
      for (const auto& [role, pin] : *ports) join(ir, pin);
    }
    for (size_t id : {tap.scan_input, tap.scan_output, tap.ir_select}) {
      join(ir, id);
    }
    for (const auto& pin :
         {tap.state_output, tap.test_logic_reset, tap.tdo_enable}) {
      if (pin) join(ir, *pin);
    }
  }
  for (const auto& [ir, registers] : owned_registers_) {
    for (size_t id : registers) join(ir, id);
  }
  for (const auto& [id, interfaces] : register_ports_) {
    for (const auto& interface : interfaces) {
      for (const auto& [kind, ports] : interface) {
        for (const auto& [pin, bit] : ports) join(id, pin);
      }
    }
  }
  std::map<size_t, size_t> domains;
  for (size_t id : clocks) {
    const auto [other, inserted] = domains.emplace(root(id), id);
    if (!inserted) {
      throw std::runtime_error(operation + " requires isolated TCK domains: " +
                               netlist_.nodes[other->second].name + " and " +
                               netlist_.nodes[id].name);
    }
  }
  if (capture_registers.empty()) return {};
  for (size_t id : capture_registers) {
    for (const auto& bit : netlist_.nodes[id].inputs.at("CaptureSource")) {
      join(id, bit.node);
    }
  }
  domains.clear();
  std::map<size_t, size_t> coupled;
  for (size_t id : clocks) {
    const auto group = root(id);
    const auto [first, inserted] = domains.emplace(group, id);
    if (!inserted) {
      coupled.emplace(first->second, group);
      coupled.emplace(id, group);
    }
  }
  return coupled;
}

void TapExecution::CheckCascadeIsolation() const {
  // A register outside the serial returns may still see the board TCK and
  // CSU. Prove it stays idle for every input and storage value.
  std::optional<NetworkState> unknown;
  std::map<std::pair<size_t, int64_t>, char> clocks;
  const auto independent_clock = [&](size_t port) {
    std::set<size_t> seen;
    while (seen.insert(port).second) {
      const auto& node = netlist_.nodes.at(port);
      if (node.Width() != 1 ||
          (node.model != ModelKind::kPort && node.model != ModelKind::kAlias)) {
        break;
      }
      if (node.scope == 0 && node.kind == "TCKPort" && node.inputs.empty()) {
        return std::none_of(
            netlist_.taps.begin(), netlist_.taps.end(), [&](const auto& tap) {
              return tap.second.pins.at("tap_scan_clock") == port;
            });
      }
      const auto source = node.inputs.find("Source");
      if (node.inputs.size() != 1 || source == node.inputs.end() ||
          source->second.size() != 1 ||
          source->second.front().node == kMissing) {
        break;
      }
      port = source->second.front().node;
    }
    return false;
  };
  for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
    const auto& node = netlist_.nodes[id];
    if (node.kind != "ScanRegister" || owned_registers_.count(id) ||
        std::any_of(owned_registers_.begin(), owned_registers_.end(),
                    [&](const auto& tap) { return tap.second.count(id); })) {
      continue;
    }
    const auto ports = register_ports_.find(id);
    if (ports != register_ports_.end()) {
      if (!unknown) unknown.emplace(netlist_);
      for (const auto& interface : ports->second) {
        const auto tck = interface.find("TCKPort");
        if (tck == interface.end()) continue;
        for (const auto& pin : tck->second) {
          if (!clocks.count(pin)) {
            clocks[pin] = unknown->Read({pin.first, pin.second}) != 'x' ||
                                  independent_clock(pin.first)
                              ? '0'
                              : 'x';
          }
        }
      }
      const auto possible = EffectiveScanControl(
          netlist_, *unknown, ports->second, {'x', 'x', 'x', 'x'}, clocks);
      if (possible.capture == '0' && possible.shift == '0' &&
          possible.update == '0') {
        continue;
      }
    }
    throw std::runtime_error(
        "cascaded TAP scan cannot isolate unowned scan register " + node.name);
  }
}
bool TapExecution::InRunTestIdle() const {
  return !controllers_.empty() &&
         std::all_of(controllers_.begin(), controllers_.end(),
                     [](const auto& tap) {
                       return tap.second.Controller().PossibleStates() ==
                              TapStateBit(TapState::kRunTestIdle);
                     });
}
void TapExecution::Synchronize(const std::string& name, char reset_ir,
                               bool instruction_changed) {
  const auto& tap = netlist_.taps.at(name);
  const auto& controller = controllers_.at(name);
  if (instruction_changed) {
    auto& selected = builtin_bypass_[tap.instruction_register];
    selected.reset();
    const auto bypass = tap.data_registers.find("BYPASS");
    if (bypass != tap.data_registers.end() &&
        !tap.scan_returns.count("BYPASS")) {
      const auto& opcodes = tap.bsdl.opcodes.at("BYPASS");
      const auto& held = controller.InstructionCodes();
      if (std::includes(opcodes.begin(), opcodes.end(), held.begin(),
                        held.end())) {
        selected = bypass->second;
      }
    }
  }
  auto code = controller.InstructionCodes().at(0);
  for (const auto& possible : controller.InstructionCodes()) {
    for (size_t i = 0; i < code.size(); ++i) {
      if (code[i] != possible[i]) {
        code[i] = 'x';
      }
    }
  }
  state_.SetRegister(tap.instruction_register, controller.ShiftBits(), code);
  if (tap.inserted_controller && reset_ir == '1') {
    state_.RecordReset(tap.instruction_register);
  }
  const auto& fsm = controller.Controller();
  state_.SetTapOutput(tap.ir_select,
                      netlist_.nodes[tap.ir_select].kind == "ToIRSelectPort"
                          ? fsm.EmbeddedIrSelect(!tap.inserted_controller)
                          : fsm.IrSelect());
  if (netlist_.nodes[tap.ir_select].kind == "ToIRSelectPort") {
    // The edge has been sampled. Publish the host levels for the new state.
    state_.Drive(tap.controls.at("capture"),
                 std::string(1, tap.inserted_controller
                                    ? fsm.RegisteredCaptureDr()
                                    : fsm.InState(TapState::kCaptureDr)));
    state_.Drive(tap.controls.at("shift"),
                 std::string(1, tap.inserted_controller
                                    ? fsm.RegisteredShiftDr()
                                    : fsm.InState(TapState::kShiftDr)));
    state_.Drive(tap.controls.at("update"),
                 std::string(1, fsm.InState(TapState::kUpdateDr)));
  }
  if (tap.tdo_enable) {
    state_.SetTapOutput(*tap.tdo_enable, tap.inserted_controller
                                             ? fsm.RegisteredTdoEnable()
                                             : fsm.TdoEnabled());
  }
  if (tap.state_output) {
    std::string bits;
    for (size_t index = 0; index < tap.state_codes.size(); ++index) {
      if (!(fsm.PossibleStates() & (1U << index))) continue;
      const auto& code = tap.state_codes[index];
      if (bits.empty()) bits = code;
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != code[i]) bits[i] = 'x';
      }
    }
    state_.SetTapOutput(*tap.state_output, bits);
  }
  if (tap.test_logic_reset) {
    const auto id = *tap.test_logic_reset;
    char level = fsm.InState(TapState::kTestLogicReset);
    if (netlist_.nodes[id].active_low && level != 'x') {
      level = level == '0' ? '1' : '0';
    }
    state_.SetTapOutput(id, level);
  }
}
std::optional<size_t> TapExecution::SelectedBuiltinBypass(
    const std::string& name) const {
  return builtin_bypass_.at(netlist_.taps.at(name).instruction_register);
}
char TapExecution::ReadTdo(const std::string& name) const {
  if (netlist_.serial_taps.empty()) return LatchedTdo(name, {});
  return SampleSerialWire().at(netlist_.taps.at(name).scan_output);
}
char TapExecution::LatchedTdo(const std::string& name,
                              const std::map<size_t, char>& sampled) const {
  const auto& tap = netlist_.taps.at(name);
  const auto latch = tdo_latches_.find(tap.pins.at("tap_scan_out"));
  if (latch == tdo_latches_.end()) return SerialTdo(name, sampled);
  const char clock = state_.Value(tap.pins.at("tap_scan_clock")).front();
  if (clock == '1') return latch->second.held;
  const char open = SerialTdo(name, sampled);
  return clock == '0' || open == latch->second.held ? open : 'x';
}
char TapExecution::SerialTdo(const std::string& name,
                             const std::map<size_t, char>& sampled) const {
  const auto& tap = netlist_.taps.at(name);
  const auto bypass = SelectedBuiltinBypass(name);
  if (bypass && controllers_.at(name).Controller().IrSelect() == '0') {
    return state_.Read({*bypass, netlist_.nodes.at(*bypass).right}, true);
  }
  const auto output = tap.pins.at("tap_scan_out");
  const BitReference bit{output, netlist_.nodes.at(output).left};
  if (tap.serial_predecessor) {
    const auto driver = netlist_.taps.at(*tap.serial_predecessor).scan_output;
    return state_.Read(bit, true, {{driver, sampled.at(driver)}});
  }
  return state_.Read(bit, true);
}
std::map<size_t, char> TapExecution::SampleSerialWire() const {
  std::map<size_t, char> sampled;
  // The latch of each predecessor is sampled before any device advances.
  for (const auto& name : netlist_.serial_taps) {
    sampled.emplace(netlist_.taps.at(name).scan_output,
                    LatchedTdo(name, sampled));
  }
  return sampled;
}
std::vector<std::pair<size_t, char>> TapExecution::ClosingTdo(
    const std::map<size_t, std::string>& inputs) const {
  std::vector<std::pair<size_t, char>> samples;
  std::map<size_t, char> sampled;
  for (const auto& [id, latch] : tdo_latches_) {
    const auto clock = netlist_.taps.at(latch.tap).pins.at("tap_scan_clock");
    const auto input = inputs.find(clock);
    if (input != inputs.end() && input->second != "0" &&
        state_.Value(clock) != "1") {
      if (sampled.empty() && !netlist_.serial_taps.empty()) {
        sampled = SampleSerialWire();
      }
      samples.emplace_back(
          id, sampled.empty()
                  ? LatchedTdo(latch.tap, sampled)
                  : sampled.at(netlist_.taps.at(latch.tap).scan_output));
    }
  }
  return samples;
}
void TapExecution::Assume(size_t node, const std::string& value) {
  state_.Assume(node, value);
  const auto selected = builtin_bypass_.find(node);
  if (selected != builtin_bypass_.end()) selected->second.reset();
}
void TapExecution::ApplyInputs(const std::map<size_t, std::string>& values,
                               const NetworkState::Check& check) {
  for (const auto& [name, tap] : netlist_.taps) {
    const auto reset = tap.pins.find("tap_scan_reset");
    if (reset == tap.pins.end() || !values.count(reset->second)) continue;
    // TRST changes the controller before parallel data inputs are sampled.
    // The check can throw, so commit the whole pin event together.
    TapExecution next(*this);
    next.Drive(values);
    next.state_.ApplyInputs({}, check);
    state_.Restore(next.state_);
    controllers_ = std::move(next.controllers_);
    builtin_bypass_ = std::move(next.builtin_bypass_);
    tdo_latches_ = std::move(next.tdo_latches_);
    return;
  }
  const auto samples = ClosingTdo(values);
  state_.ApplyInputs(values, check);
  for (const auto& [id, bit] : samples) tdo_latches_.at(id).held = bit;
}
void TapExecution::Drive(const std::string& port, const std::string& value) {
  Drive({{netlist_.node_ids.at(port), value}});
}
void TapExecution::Drive(const std::map<size_t, std::string>& values) {
  const auto samples = ClosingTdo(values);
  for (const auto& [id, value] : values) state_.Drive(id, value);
  for (const auto& [name, tap] : netlist_.taps) {
    const auto reset = tap.pins.find("tap_scan_reset");
    if (reset != tap.pins.end() && values.count(reset->second)) {
      const auto actions =
          controllers_.at(name).SetTrst(values.at(reset->second).at(0));
      Synchronize(name, actions.reset_ir);
    }
  }
  GlobalReset();
  state_.Reset();
  for (const auto& [id, bit] : samples) tdo_latches_.at(id).held = bit;
}
void TapExecution::GlobalReset() {
  // Virtual reset has no unique owner in a multi-TAP design.
  if (controllers_.size() == 1) {
    const auto& [name, controller] = *controllers_.begin();
    const auto states = controller.Controller().PossibleStates();
    const auto reset = TapStateBit(TapState::kTestLogicReset);
    char async = '0';
    const auto& tap = netlist_.taps.at(name);
    const auto pin = tap.pins.find("tap_scan_reset");
    if (pin != tap.pins.end()) {
      const char trst = state_.Value(pin->second).at(0);
      async = trst == '0' ? '1' : trst == '1' ? '0' : 'x';
    }
    state_.SetGlobalReset(states == reset  ? '1'
                          : states & reset ? 'x'
                                           : '0',
                          async);
  }
}
std::string TapExecution::Value(const std::string& path, bool scan) const {
  const auto id = netlist_.node_ids.at(path);
  const auto output = tdo_ports_.find(id);
  if (output == tdo_ports_.end()) {
    if (netlist_.serial_taps.empty() ||
        netlist_.nodes[id].model == ModelKind::kRegister) {
      return state_.Value(id, scan);
    }
    return state_.Value(id, scan, SampleSerialWire());
  }
  return std::string(1, ReadTdo(tdo_latches_.at(output->second).tap));
}
void TapExecution::Trace(
    BitReference output, char selected, std::map<size_t, char>* active,
    bool all, const std::set<std::pair<size_t, int64_t>>& stops,
    std::set<std::pair<size_t, int64_t>>* pins, size_t* work,
    std::map<std::pair<size_t, int64_t>, char>* active_pins) const {
  std::vector<std::pair<BitReference, char>> pending{{output, selected}};
  std::map<std::pair<size_t, int64_t>, char> visited;
  while (!pending.empty()) {
    if (work) {
      if (!*work) {
        throw std::runtime_error(
            "internal TAP scan branch-work limit exceeded");
      }
      --*work;
    }
    auto [bit, gate] = pending.back();
    pending.pop_back();
    if (gate == '0' || bit.node == kMissing) {
      continue;
    }
    const auto key = std::make_pair(bit.node, bit.index);
    if (pins) pins->insert(key);
    if (active_pins) {
      auto [pin, fresh] = active_pins->emplace(key, gate);
      if (!fresh) pin->second = Or(pin->second, gate);
    }
    if (stops.count(key)) {
      continue;
    }
    const auto old = visited.find(key);
    if (old != visited.end() && (old->second == gate || old->second == '1')) {
      continue;
    }
    visited[key] = gate;
    const auto& node = netlist_.nodes.at(bit.node);
    if (!all) {
      const auto enable = node.inputs.find("Enable");
      if (enable != node.inputs.end()) {
        gate = And(gate, state_.Read(enable->second.at(0)));
      }
    }
    const size_t offset =
        node.left >= node.right ? node.left - bit.index : bit.index - node.left;
    if (node.kind == "ScanRegister") {
      auto found = active->find(bit.node);
      if (found == active->end()) {
        active->emplace(bit.node, gate);
      } else {
        found->second = Or(found->second, gate);
      }
      pending.emplace_back(node.inputs.at("ScanInSource").at(0), gate);
    } else if (node.model == ModelKind::kMux) {
      std::string selector;
      if (!all) {
        for (const auto& ref : node.inputs.at("SelectedBy")) {
          selector += state_.Read(ref);
        }
      }
      for (const auto& choice : node.choices) {
        char matches = all ? '1' : '0';
        if (!all) {
          for (const auto& code : choice.codes) {
            matches = Or(matches, Match(selector, code.data));
          }
        }
        pending.emplace_back(choice.source.at(offset), And(gate, matches));
      }
    } else if (node.kind == "OneHotScanGroup") {
      for (size_t i = 0; i < node.one_hot_sources.size(); ++i) {
        pending.emplace_back(node.OneHotSourceBit(i, offset), gate);
      }
    } else {
      const auto input = node.inputs.find("Source");
      if (input != node.inputs.end()) {
        pending.emplace_back(input->second.at(offset), gate);
      }
    }
  }
}
std::map<size_t, char> TapExecution::Active(
    const TapRuntimeModel& tap,
    std::map<std::pair<size_t, int64_t>, char>* active_pins) const {
  const auto bypass = builtin_bypass_.at(tap.instruction_register);
  if (bypass) return {{*bypass, '1'}};
  std::map<size_t, char> active;
  const auto stops = SerialIngress(netlist_, tap);
  for (const auto& [instruction, id] : tap.scan_returns) {
    const auto& port = netlist_.nodes.at(id);
    Trace({id, port.left},
          state_.Value(tap.instruction_selects.at(instruction)).at(0), &active,
          false, stops, nullptr, nullptr, active_pins);
  }
  const auto codes = state_.Value(tap.instruction_register);
  const auto& standard_registers = StandardTapRegisters();
  char matched = '0';
  for (const auto& [instruction, alternatives] : tap.bsdl.opcodes) {
    char select = '0';
    for (const auto& code : alternatives) {
      select = Or(select, Match(codes, code));
    }
    matched = Or(matched, select);
    if (tap.scan_returns.count(instruction)) {
      continue;
    }
    const auto association = tap.bsdl.registers.find(instruction);
    const auto standard = standard_registers.find(instruction);
    if (association == tap.bsdl.registers.end() &&
        standard == standard_registers.end()) {
      if (tap.bsdl.private_instructions.count(instruction)) continue;
      throw std::runtime_error("missing TAP register association");
    }
    const auto reg = association == tap.bsdl.registers.end()
                         ? standard->second
                         : association->second.name;
    const size_t id = tap.data_registers.at(reg);
    active[id] = Or(active.count(id) ? active[id] : '0', select);
  }
  if (matched != '1') {
    const size_t bypass = tap.data_registers.at("BYPASS");
    active[bypass] = Or(active.count(bypass) ? active[bypass] : '0',
                        matched == '0' ? '1' : 'x');
  }
  return active;
}
ScanControl EffectiveScanControl(
    const Netlist& netlist, const NetworkState& state,
    const std::vector<TapExecution::InterfacePorts>& interfaces,
    const ScanControl& fallback,
    const std::map<std::pair<size_t, int64_t>, char>& clocks,
    const std::function<char(const BitReference&)>& read, bool implicit_clock) {
  ScanControl combined{'0', '0', '0', '1'};
  const auto accumulate = [&](const TapExecution::InterfacePorts& interface) {
    const auto control = [&](const std::string& kind, char missing) {
      const auto ports = interface.find(kind);
      if (ports == interface.end()) return missing;
      char value = '1';
      for (const auto& [port, index] : ports->second) {
        const auto& node = netlist.nodes.at(port);
        const char driven =
            (node.inputs.count("Source") || state.IsDriven(port))
                ? (read ? read({port, index}) : state.Read({port, index}))
                : missing;
        value = And(value, driven);
      }
      return value;
    };
    char enabled = control("SelectPort", fallback.select);
    const auto clock_ports = interface.find("TCKPort");
    if (clock_ports != interface.end()) {
      for (const auto& pin : clock_ports->second) {
        enabled = And(enabled, clocks.at(pin));
      }
    } else if (!implicit_clock) {
      return;
    }
    combined.capture =
        Or(combined.capture,
           And(enabled, control("CaptureEnPort", fallback.capture)));
    combined.shift = Or(combined.shift,
                        And(enabled, control("ShiftEnPort", fallback.shift)));
    combined.update =
        Or(combined.update,
           And(enabled, control("UpdateEnPort", fallback.update)));
  };
  if (interfaces.empty()) accumulate({});
  for (const auto& interface : interfaces) accumulate(interface);
  return combined;
}
std::map<size_t, ScanControl> TapExecution::Controls(
    const TapRuntimeModel& tap, const TapActions& actions,
    const std::map<std::pair<size_t, int64_t>, char>& clocks,
    bool internal) const {
  std::map<std::pair<size_t, int64_t>, char> active_pins;
  const auto active = Active(
      tap, internal && !instrument_route_.empty() ? &active_pins : nullptr);
  const bool isolated =
      internal &&
      (builtin_bypass_.at(tap.instruction_register) ||
       state_.Value(tap.ir_select) == "1" || IdcodeSelected(tap, state_));
  const auto read = state_.ControlReader();
  std::map<size_t, ScanControl> result;
  const std::vector<InterfacePorts> empty;
  const auto add = [&](size_t id, const std::vector<InterfacePorts>& ports,
                       char selected) {
    auto control = EffectiveScanControl(
        netlist_, state_, ports,
        {actions.capture_dr, actions.shift_dr, actions.update_dr, selected},
        clocks, [&](const BitReference& pin) {
          if (internal) {
            const auto host = host_select_returns_.find(pin.node);
            if (host != host_select_returns_.end()) {
              if (isolated) return '0';
              if (!instrument_route_.empty()) {
                const auto gate = active_pins.find(host->second);
                // An implicit select follows the active serial segment,
                // including any nested muxes inside the receiver (6.4.6.11).
                return gate == active_pins.end() ? '0'
                                                 : And(selected, gate->second);
              }
            }
          }
          return read(pin);
        });
    // Inserted BYPASS and IDCODE only capture and shift. Update-DR for
    // either register must never clock an instrument DataRegister.
    if (tap.inserted_controller &&
        (id == tap.data_registers.at("BYPASS") ||
         (tap.bsdl.idcode && id == tap.data_registers.at("DEVICE_ID")))) {
      control.update = '0';
    }
    result.emplace(id, control);
  };
  for (size_t id : owned_registers_.at(tap.instruction_register)) {
    if (id == tap.instruction_register) continue;
    const auto found = register_ports_.find(id);
    const auto selected = active.find(id);
    add(id, found == register_ports_.end() ? empty : found->second,
        selected == active.end() ? '0' : selected->second);
  }
  if (internal) {
    // A disconnected serial receiver can still have explicit clock and CSU
    // connections to this TAP.
    for (const auto& [id, ports] : register_ports_) {
      if (id != tap.instruction_register && !result.count(id)) {
        add(id, ports, '0');
      }
    }
  }
  return result;
}
void TapExecution::PrepareInternalScan(const std::set<size_t>& instruments) {
  instrument_route_ = instruments;
  if (!instruments.empty()) {
    std::set<size_t> clocked;
    for (const auto& node : netlist_.nodes) {
      if (node.kind == "ClockPort") clocked.insert(node.scope);
    }
    for (const auto& node : netlist_.nodes) {
      if (node.kind == "DataRegister" && node.inputs.count("WriteDataSource") &&
          !clocked.count(node.scope)) {
        throw std::runtime_error("inserted TAP cannot isolate data clock of " +
                                 node.name);
      }
    }
  }
  if (internal_prepared_) return;
  if (netlist_.taps.size() != 1 ||
      !netlist_.taps.begin()->second.inserted_controller) {
    throw std::runtime_error("internal raw scan requires one inserted TAP");
  }
  const auto& tap = netlist_.taps.begin()->second;
  // Physical raw scans drive TDI/TMS as well as TCK. An event on an
  // instrument data clock is outside the internal scan contract.
  const auto check = [&](size_t port, bool data) {
    size_t id = port;
    std::set<size_t> visited;
    while (id != kMissing && visited.insert(id).second) {
      const auto& node = netlist_.nodes[id];
      if (id == tap.pins.at("tap_scan_clock") && !data) return;
      if (node.Width() != 1 ||
          (node.model != ModelKind::kPort && node.model != ModelKind::kAlias)) {
        break;
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end()) {
        if (node.scope == 0 && IsInputPort(node.kind) && node.inputs.empty() &&
            id != tap.pins.at("tap_scan_clock") &&
            id != tap.pins.at("tap_scan_in") &&
            id != tap.pins.at("tap_scan_mode") &&
            std::none_of(tap.controls.begin(), tap.controls.end(),
                         [&](const auto& role) { return role.second == id; })) {
          return;
        }
        break;
      }
      if (node.inputs.size() != 1 || source->second.size() != 1) break;
      const auto& bit = source->second.front();
      if (bit.node == kMissing && bit.virtual_signal == VirtualSignal::kNone &&
          (bit.constant == '0' || bit.constant == '1')) {
        return;
      }
      id = bit.node;
    }
    throw std::runtime_error("internal TAP scan cannot isolate " +
                             std::string(data ? "data clock " : "scan clock ") +
                             netlist_.nodes[port].name);
  };
  std::set<size_t> data_scopes;
  for (const auto& node : netlist_.nodes) {
    if (node.kind == "DataRegister") data_scopes.insert(node.scope);
  }
  for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
    const auto& node = netlist_.nodes[id];
    if (node.kind == "ClockPort" && data_scopes.count(node.scope)) {
      check(id, true);
    }
    if (node.kind == "TCKPort") check(id, false);
  }
  // IEEE 1687-2014 6.4.6.11(c): an undefined select on an inactive
  // interface is assumed inactive. Prove membership in a host return branch
  // of this controller, outside its internal scan interface.
  if (!netlist_.broadcast_declarations_known ||
      std::any_of(netlist_.scopes.begin(), netlist_.scopes.end(),
                  [](const auto& scope) {
                    return !scope.broadcast_interfaces.empty();
                  })) {
    internal_prepared_ = true;
    return;
  }
  using Pin = std::pair<size_t, int64_t>;
  size_t work = 1048576;
  std::set<Pin> external;
  std::map<size_t, char> members;
  for (const auto& [name, id] : tap.scan_returns) {
    Trace({id, netlist_.nodes[id].left}, '1', &members, true, {}, &external,
          &work);
  }
  const auto interfaces = EffectiveScanInterfaces(netlist_);
  std::map<size_t, std::vector<BitReference>> client_inputs;
  std::map<size_t, size_t> select_uses;
  for (const auto& binding : interfaces) {
    for (const auto& bit : binding.interface.ports) {
      const auto& kind = netlist_.nodes[bit.node].kind;
      if (kind == "SelectPort") ++select_uses[bit.node];
      if (kind == "ScanInPort" &&
          binding.interface.kind == ScanInterfaceKind::kClient) {
        client_inputs[binding.scope].push_back(bit);
      }
    }
  }
  std::map<size_t, std::set<Pin>> branches;
  std::map<size_t, Pin> returns;
  for (const auto& binding : interfaces) {
    if (binding.interface.kind != ScanInterfaceKind::kHost ||
        !binding.interface.chains.empty() ||
        client_inputs[binding.scope].size() != 1) {
      continue;
    }
    std::optional<BitReference> returned, gate, output;
    std::set<std::string> roles;
    bool unique = true;
    for (const auto& bit : binding.interface.ports) {
      const auto& node = netlist_.nodes[bit.node];
      unique &= roles.insert(node.kind).second;
      if (node.kind == "ScanOutPort") output = bit;
      if (node.kind == "ScanInPort") returned = bit;
      if (node.kind == "ToSelectPort" && node.Width() == 1 &&
          node.inputs.empty()) {
        gate = bit;
      }
    }
    if (!unique || !gate || !returned ||
        !external.count({returned->node, returned->index})) {
      continue;
    }
    const auto ingress = client_inputs.at(binding.scope).front();
    const auto& input = netlist_.nodes[ingress.node];
    const auto wire = input.inputs.find("Source");
    if (wire == input.inputs.end() || wire->second.size() != 1) continue;
    const auto& send = wire->second.front();
    Pin stop{send.node, send.index};
    if (output) {
      const auto& out = netlist_.nodes[output->node];
      const auto driver = out.inputs.find("Source");
      if (driver == out.inputs.end() || driver->second.size() != 1 ||
          driver->second.front().node != ingress.node ||
          driver->second.front().inverted) {
        continue;
      }
      stop = {output->node, output->index};
    }
    if (send.inverted || send.node == kMissing || !external.count(stop)) {
      continue;
    }
    std::set<Pin> branch;
    Trace(*returned, '1', &members, true, {stop}, &branch, &work);
    if (branch.count(stop)) {
      branches.emplace(gate->node, std::move(branch));
      returns.emplace(gate->node, Pin{returned->node, returned->index});
    }
  }
  for (const auto& binding : interfaces) {
    if (binding.interface.kind != ScanInterfaceKind::kClient ||
        binding.scope == netlist_.nodes[tap.instruction_register].scope ||
        !binding.interface.chains.empty()) {
      continue;
    }
    std::map<std::string, Pin> serial;
    std::optional<size_t> select;
    bool valid = true;
    for (const auto& bit : binding.interface.ports) {
      const auto& node = netlist_.nodes[bit.node];
      if (node.kind == "SelectPort") {
        if (select || select_uses[bit.node] != 1 || node.Width() != 1) {
          valid = false;
        }
        select = bit.node;
      }
      if (node.kind == "ScanInPort" || node.kind == "ScanOutPort") {
        valid &= external.count({bit.node, bit.index}) &&
                 serial.emplace(node.kind, Pin{bit.node, bit.index}).second;
      }
    }
    if (!valid || !select || serial.size() != 2) continue;
    std::set<size_t> seen;
    size_t id = *select;
    while (seen.insert(id).second) {
      if (auto branch = branches.find(id); branch != branches.end()) {
        if (branch->second.count(serial.at("ScanInPort")) &&
            branch->second.count(serial.at("ScanOutPort"))) {
          host_select_returns_.emplace(*select, returns.at(id));
        }
        break;
      }
      const auto& node = netlist_.nodes[id];
      const auto src = node.inputs.find("Source");
      if ((node.kind != "SelectPort" && node.kind != "ToSelectPort") ||
          src == node.inputs.end() || src->second.size() != 1 ||
          src->second.front().node == kMissing ||
          src->second.front().inverted) {
        break;
      }
      id = src->second.front().node;
    }
  }
  internal_prepared_ = true;
}
void TapExecution::Edge(const std::set<size_t>& clock_ids, bool rising,
                        const NetworkState::Check& check, bool internal) {
  if (internal && !internal_prepared_) {
    throw std::runtime_error("unprepared internal TAP scan");
  }
  for (size_t id : clock_ids) {
    const auto& node = netlist_.nodes.at(id);
    if (node.kind != "TCKPort") {
      throw std::runtime_error("TAP edge requires a TCKPort");
    }
    if (node.scope != 0 || node.Width() != 1 || node.inputs.count("Source")) {
      throw std::runtime_error(
          "TAP edge requires unconnected scalar root TCK ports");
    }
    if (!netlist_.serial_taps.empty() &&
        std::none_of(netlist_.taps.begin(), netlist_.taps.end(),
                     [&](const auto& tap) {
                       return tap.second.pins.at("tap_scan_clock") == id;
                     })) {
      throw std::runtime_error(
          "cascaded TAP edge includes an independent clock");
    }
  }
  if (std::none_of(
          netlist_.taps.begin(), netlist_.taps.end(), [&](const auto& entry) {
            return clock_ids.count(entry.second.pins.at("tap_scan_clock"));
          })) {
    throw std::runtime_error("clock does not drive any TAP");
  }
  // Sample child clocks only after every equivalent root reaches each level.
  for (size_t id : clock_ids) state_.Drive(id, rising ? "0" : "1");
  // Sample the physical inter-device wire while all controllers still see the
  // old edge. If an upstream clock is already high its latch holds the bit.
  const auto sampled_pins = SampleSerialWire();
  // The generated output latch is transparent while TCK is low. Close it
  // before the rising edge shifts the register or changes the IR/DR mux.
  if (rising) {
    for (auto& [id, latch] : tdo_latches_) {
      const auto& tap = netlist_.taps.at(latch.tap);
      if (clock_ids.count(tap.pins.at("tap_scan_clock"))) {
        latch.held = SerialTdo(latch.tap, sampled_pins);
      }
    }
  }
  std::map<std::pair<size_t, int64_t>, char> clocks;
  for (const auto& [reg, interfaces] : register_ports_) {
    for (const auto& ports : interfaces) {
      const auto found = ports.find("TCKPort");
      if (found == ports.end()) {
        continue;
      }
      for (const auto& pin : found->second) {
        if (!clocks.count(pin)) {
          clocks.emplace(pin, state_.Read({pin.first, pin.second}));
        }
      }
    }
  }
  for (size_t id : clock_ids) state_.Drive(id, rising ? "1" : "0");
  for (auto& [pin, before] : clocks) {
    const char after = state_.Read({pin.first, pin.second});
    const char from = rising ? '0' : '1', to = rising ? '1' : '0';
    if (before == to && after == from) {
      throw std::runtime_error(netlist_.nodes.at(pin.first).origin +
                               ": inverted child TCK phase is not supported");
    }
    before = before == to || after == from   ? '0'
             : before == from && after == to ? '1'
                                             : 'x';
  }
  std::map<size_t, ScanControl> controls;
  std::vector<std::pair<std::string, TapActions>> changed;
  for (const auto& [name, tap] : netlist_.taps) {
    if (!clock_ids.count(tap.pins.at("tap_scan_clock"))) {
      continue;
    }
    auto& controller = controllers_.at(name);
    const auto actions =
        rising ? controller.RisingEdge(
                     state_.Value(tap.pins.at("tap_scan_mode")).at(0),
                     tap.serial_predecessor
                         ? sampled_pins.at(
                               netlist_.taps.at(*tap.serial_predecessor)
                                   .scan_output)
                         : state_.Value(tap.pins.at("tap_scan_in")).at(0))
               : controller.FallingEdge();
    changed.emplace_back(name, actions);
  }
  // Cross-interface controls must observe the same edge for every TAP.
  for (const auto& [name, actions] : changed) {
    const auto& tap = netlist_.taps.at(name);
    state_.Drive(tap.controls.at("capture"),
                 std::string(1, actions.capture_dr));
    state_.Drive(tap.controls.at("shift"), std::string(1, actions.shift_dr));
    state_.Drive(tap.controls.at("update"), std::string(1, actions.update_dr));
  }
  for (const auto& [name, actions] : changed) {
    const auto& tap = netlist_.taps.at(name);
    for (const auto& [id, events] : Controls(tap, actions, clocks, internal)) {
      if (!controls.emplace(id, events).second) {
        throw std::runtime_error(netlist_.nodes.at(id).origin +
                                 ": register controlled by multiple TAPs");
      }
    }
  }
  if (internal && !instrument_route_.empty()) {
    const auto& actions = changed.at(0).second;
    for (const auto& [id, event] : controls) {
      const bool on_path = instrument_route_.count(id);
      if (rising ? event.capture != (on_path ? actions.capture_dr : '0') ||
                       event.shift != (on_path ? actions.shift_dr : '0')
                 : event.update != (on_path ? actions.update_dr : '0')) {
        throw std::runtime_error("inserted TAP scan event differs at " +
                                 netlist_.nodes[id].name);
      }
    }
  } else if (internal) {
    const auto& tap = netlist_.taps.begin()->second;
    const auto selected = tap.data_registers.at(
        IdcodeSelected(tap, state_) ? "DEVICE_ID" : "BYPASS");
    for (const auto& [id, event] : controls) {
      if (id == selected) continue;
      if (rising ? event.capture != '0' || event.shift != '0'
                 : event.update != '0') {
        throw std::runtime_error(
            "internal TAP scan has an active or unknown external scan event "
            "at " +
            netlist_.nodes[id].name);
      }
    }
    const auto selected_event = controls.at(selected);
    controls.clear();
    controls.emplace(selected, selected_event);
  }
  GlobalReset();
  state_.Clock(controls, rising, check,
               internal || changed.size() < netlist_.taps.size(), sampled_pins,
               !(internal && !instrument_route_.empty()));
  for (const auto& [name, actions] : changed) {
    Synchronize(name, actions.reset_ir,
                actions.reset_ir != '0' || actions.update_ir != '0');
  }
  state_.Reset();
}
void TapExecution::ShiftData(const std::vector<size_t>& chain,
                             const std::string& serial) {
  if (controllers_.size() != 1 || chain.empty() || serial.empty() ||
      controllers_.begin()->second.Controller().InState(TapState::kShiftDr) !=
          '1' ||
      serial.find_first_not_of("01") != std::string::npos) {
    throw std::logic_error("invalid interior Shift-DR interval");
  }
  // A zero-TMS loop leaves the controller and update latches unchanged.
  std::string shifted(serial.rbegin(), serial.rend());
  for (auto id : chain) shifted += state_.Value(id, true);
  size_t offset = 0;
  for (auto id : chain) {
    const auto width = netlist_.nodes.at(id).Width();
    state_.SetRegister(id, shifted.substr(offset, width), state_.Value(id));
    offset += width;
  }
  state_.Drive(netlist_.taps.begin()->second.pins.at("tap_scan_in"),
               serial.substr(serial.size() - 1));
}

void TapExecution::RisingEdge(const std::string& clock) {
  Edge({netlist_.node_ids.at(clock)}, true);
}
void TapExecution::FallingEdge(const std::string& clock) {
  Edge({netlist_.node_ids.at(clock)}, false);
}
void TapExecution::RisingEdge(const std::set<size_t>& clocks,
                              const NetworkState::Check& check, bool internal) {
  Edge(clocks, true, check, internal);
}
void TapExecution::FallingEdge(const std::set<size_t>& clocks,
                               const NetworkState::Check& check,
                               bool internal) {
  Edge(clocks, false, check, internal);
}
}  // namespace pattern
