// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>

#include "pattern/pattern_tap.h"

namespace pattern {
namespace {
void Require(bool value, const NetlistNode& node, const std::string& reason) {
  if (!value) {
    throw std::runtime_error(node.origin + ": " + node.name + ": " + reason);
  }
}

std::string Attribute(const InstanceScope& scope, const char* key) {
  const auto i = scope.attributes.find(key);
  if (i == scope.attributes.end() || !i->second || !i->second->is_string) {
    return {};
  }
  return i->second->data;
}

bool Direct(const BitReference& bit, size_t id, int64_t index) {
  return bit.node == id && bit.index == index && !bit.inverted &&
         bit.virtual_signal == VirtualSignal::kNone;
}

bool Whole(const std::vector<BitReference>& bits, const NetlistNode& reg,
           size_t id) {
  if (bits.size() != reg.Width()) return false;
  int64_t index = reg.left;
  for (const auto& bit : bits) {
    if (!Direct(bit, id, index)) return false;
    if (index != reg.right) index += reg.left < reg.right ? 1 : -1;
  }
  return true;
}

std::string Capture(const NetlistNode& reg) {
  const auto& capture = reg.inputs.at("CaptureSource");
  std::string bits;
  for (const auto& bit : capture) {
    Require(bit.node == std::numeric_limits<size_t>::max() &&
                bit.virtual_signal == VirtualSignal::kNone && !bit.inverted &&
                (bit.constant == '0' || bit.constant == '1'),
            reg, "requires a binary TAP capture");
    bits += bit.constant;
  }
  Require(bits.size() == reg.Width(), reg, "wrong TAP capture width");
  return bits;
}

// The inserted boundary instruction decoder is an OR of IR comparisons.
// SAMPLE and PRELOAD can have the same opcode.
std::set<std::string> Decoder(const Netlist& netlist, size_t id, size_t ir) {
  const auto& node = netlist.nodes.at(id);
  Require(
      node.kind == "LogicSignal" && node.Width() == 1 && !node.logic.empty(),
      node, "missing instruction decoder");
  std::vector<size_t> stack{node.logic.size() - 1};
  std::set<size_t> visited;
  std::set<std::string> codes;
  while (!stack.empty()) {
    const size_t index = stack.back();
    stack.pop_back();
    if (!visited.insert(index).second) continue;
    const auto& op = node.logic.at(index);
    if (op.operation == LogicOperation::kOr) {
      stack.push_back(op.left);
      stack.push_back(op.right);
    } else {
      Require(op.operation == LogicOperation::kEqual, node,
              "requires IR equality");
      const auto& lhs = node.logic.at(op.left);
      const auto& rhs = node.logic.at(op.right);
      Require(lhs.operation == LogicOperation::kSignal &&
                  Whole(lhs.signals, netlist.nodes.at(ir), ir) &&
                  rhs.operation == LogicOperation::kLiteral,
              node, "invalid IR decoder");
      codes.insert(rhs.literal.Sized(netlist.nodes.at(ir).Width()).data);
    }
  }
  return codes;
}

size_t BypassRegister(const InstanceScope& scope, const NetlistNode& dr,
                      size_t width) {
  if (scope.attributes.count("tessent_bypass_reg") ||
      scope.attributes.count("tessent_instrument_type")) {
    return scope.members.at(Attribute(scope, "tessent_bypass_reg"));
  }
  // A wildcard default cannot establish which register implements BYPASS.
  const std::string bypass(width, '1');
  for (const auto& choice : dr.AuthoredChoices()) {
    for (const auto& code : choice.codes) {
      if (code.data == bypass && choice.source.size() == 1) {
        return choice.source.front().node;
      }
    }
  }
  throw std::runtime_error(dr.origin + ": " + dr.name +
                           ": missing explicit BYPASS route");
}

void BindInserted(Netlist* netlist, const InstanceScope& scope, size_t dr_id,
                  TapRuntimeModel tap) {
  tap.inserted_controller = true;
  const auto& ir = netlist->nodes.at(tap.instruction_register);
  auto& dr = netlist->nodes.at(dr_id);
  const auto bypass_id = BypassRegister(scope, dr, ir.Width());
  const auto& bypass = netlist->nodes.at(bypass_id);
  for (const auto id : {tap.instruction_register, bypass_id}) {
    const auto& reg = netlist->nodes.at(id);
    Require(reg.scope == ir.scope && reg.kind == "ScanRegister" &&
                Whole(reg.inputs.at("ScanInSource"),
                      netlist->nodes.at(tap.scan_input), tap.scan_input),
            reg, "invalid TAP serial input");
  }
  Require(ir.enumeration && bypass.Width() == 1 && Capture(bypass) == "0" &&
              dr.kind == "ScanMux" && dr.Width() == 1 &&
              Whole(dr.inputs.at("SelectedBy"), ir, tap.instruction_register),
          ir, "invalid inserted TAP IR, reset, bypass or DR selector");
  auto& model = tap.bsdl;
  model.origin = ir.origin;
  for (const auto& [role, id] : tap.pins) {
    model.ports.emplace(role, netlist->nodes[id].name);
  }
  model.instruction_width = ir.Width();
  model.capture = Capture(ir);
  const auto& enumeration = netlist->nodes.at(*ir.enumeration);
  std::map<std::string, size_t> routes;
  std::map<size_t, std::set<std::string>> host_codes;
  std::set<std::string> enum_codes;
  for (const auto& [name, value] : enumeration.constants) {
    const auto code = value.Sized(ir.Width()).data;
    Require(code.find_first_not_of("01") == std::string::npos, ir,
            "nonbinary TAP opcode");
    model.opcodes.emplace(name, std::vector<std::string>{code});
    enum_codes.insert(code);
  }
  const auto reset_code = ir.constants.at("ResetValue").Sized(ir.Width()).data;
  if (model.opcodes.count("IDCODE")) {
    Require(reset_code == model.opcodes.at("IDCODE").front(), ir,
            "TAP reset must select IDCODE");
  } else {
    Require(!scope.attributes.count("tessent_device_id_reg"), ir,
            "tessent_device_id_reg requires an IDCODE opcode");
    Require(reset_code == std::string(ir.Width(), '1'), ir,
            "invalid inserted TAP IR, reset, bypass or DR selector");
  }
  const auto defaults = std::string(ir.Width(), 'x');
  // A final all-X BYPASS arm denotes the other instructions. Flat ICL
  // serializes the disjoint residual cubes of that arm.
  std::set<std::string> residual;
  bool wildcard = false;
  std::vector<MuxChoice> explicit_choices;
  for (const auto& choice : dr.AuthoredChoices()) {
    Require(choice.source.size() == 1 &&
                choice.source.front().node < netlist->nodes.size(),
            dr, "nonphysical DR return");
    const auto id = choice.source.front().node;
    Require(Direct(choice.source.front(), id, netlist->nodes[id].right), dr,
            "invalid DR return bit");
    MuxChoice named{{}, choice.source};
    for (const auto& code : choice.codes) {
      if (enum_codes.count(code.data)) {
        Require(!wildcard && routes.emplace(code.data, id).second, dr,
                "duplicate or masked DR route");
        named.codes.push_back(code);
      } else {
        Require(id == bypass_id && residual.insert(code.data).second, dr,
                "unexpected default DR route");
        wildcard = wildcard || code.data == defaults;
      }
    }
    if (!named.codes.empty()) explicit_choices.push_back(std::move(named));
  }
  dr.choices = std::move(explicit_choices);
  dr.authored_mux.reset();
  const auto uncovered = UncoveredMuxCodes(dr);
  Require(
      (wildcard && residual.size() == 1) ||
          residual == std::set<std::string>(uncovered.begin(), uncovered.end()),
      dr, "incomplete default BYPASS path");
  if (!uncovered.empty()) {
    MuxChoice other{{}, {{bypass_id, bypass.right}}};
    for (const auto& code : uncovered) {
      other.codes.push_back({false, true, code});
    }
    dr.choices.push_back(std::move(other));
  }
  Require(
      routes.size() == enum_codes.size() && model.opcodes.count("BYPASS") &&
          model.opcodes.at("BYPASS").front() == std::string(ir.Width(), '1') &&
          routes.at(model.opcodes.at("BYPASS").front()) == bypass_id,
      dr, "missing named opcode or BYPASS route");
  tap.data_registers.emplace("BYPASS", bypass_id);
  for (const auto& [name, codes] : model.opcodes) {
    const size_t id = routes.at(codes.front());
    if (name == "IDCODE") {
      const auto& reg = netlist->nodes.at(id);
      if (scope.attributes.count("tessent_device_id_reg")) {
        const auto declared =
            scope.members.find(Attribute(scope, "tessent_device_id_reg"));
        Require(declared != scope.members.end() && declared->second == id, reg,
                "IDCODE route conflicts with tessent_device_id_reg");
      }
      Require(reg.kind == "ScanRegister" && reg.scope == ir.scope &&
                  reg.Width() == 32 && id != tap.instruction_register &&
                  Whole(reg.inputs.at("ScanInSource"),
                        netlist->nodes.at(tap.scan_input), tap.scan_input),
              reg, "invalid IDCODE register or serial input");
      model.idcode = Capture(reg);
      Require(model.idcode->back() == '1', reg, "IDCODE capture must end in 1");
      tap.data_registers.emplace("DEVICE_ID", id);
      model.registers.emplace(name, BsdlRegister{"DEVICE_ID", 32});
    } else if (id == bypass_id) {
      model.registers.emplace(name, BsdlRegister{"BYPASS", 1});
    } else {
      host_codes[id].insert(codes.front());
    }
  }
  std::map<size_t, size_t> decoders;
  std::map<std::string, size_t> actions;
  static const std::map<std::string, std::string> kRoles = {
      {"ToCaptureEnPort", "capture"},
      {"ToShiftEnPort", "shift"},
      {"ToUpdateEnPort", "update"}};
  std::optional<size_t> tlr;
  for (const auto& [name, id] : scope.members) {
    const auto& port = netlist->nodes.at(id);
    if (port.kind == "ToResetPort") {
      Require(!tlr && port.Width() == 1, port, "ambiguous reset output");
      tlr = id;
    }
    const auto role = kRoles.find(port.kind);
    if (role != kRoles.end()) {
      Require(port.Width() == 1 && actions.emplace(role->second, id).second,
              port, "ambiguous TAP control");
    }
    if (!port.scan_interface ||
        port.scan_interface->kind != ScanInterfaceKind::kHost) {
      continue;
    }
    std::optional<size_t> input, select;
    for (const auto& ref : port.scan_interface->ports) {
      const auto& pin = netlist->nodes.at(ref.node);
      if (pin.kind == "ScanInPort") {
        Require(!input && pin.Width() == 1 &&
                    (!scope.path.empty() || !pin.inputs.count("Source")),
                pin, "expected external host return");
        input = ref.node;
      }
      if (pin.kind == "ToSelectPort") {
        const auto& bits = pin.inputs.at("Source");
        Require(!select && bits.size() == 1 &&
                    bits[0].node < netlist->nodes.size() &&
                    Direct(bits[0], bits[0].node,
                           netlist->nodes[bits[0].node].right),
                pin, "invalid host select");
        select = bits[0].node;
      }
    }
    Require(input && select && host_codes.count(*input) &&
                decoders.emplace(*input, *select).second &&
                Decoder(*netlist, *select, tap.instruction_register) ==
                    host_codes.at(*input),
            port, "host decoder and DR mux disagree");
  }
  Require(tap.test_logic_reset && tlr && actions.size() == 3 &&
              decoders.size() == host_codes.size(),
          ir, "incomplete inserted TAP controller");
  const auto& reset = netlist->nodes.at(*tlr);
  const auto& reset_bits = reset.inputs.at("Source");
  Require(
      reset_bits.size() == 1 && reset_bits[0].node == *tap.test_logic_reset &&
          reset_bits[0].inverted ==
              (reset.active_low !=
               netlist->nodes.at(*tap.test_logic_reset).active_low) &&
          reset_bits[0].virtual_signal == VirtualSignal::kNone &&
          reset_bits[0].index == netlist->nodes[*tap.test_logic_reset].right &&
          ir.reset && ir.reset->node == *tap.test_logic_reset &&
          ir.reset->index == netlist->nodes[*tap.test_logic_reset].right &&
          ir.reset->inverted ==
              netlist->nodes[*tap.test_logic_reset].active_low &&
          ir.reset->virtual_signal == VirtualSignal::kNone,
      reset, "invalid test logic reset path");
  const auto controls = netlist->generated_tap_controls.find(scope.path);
  const bool flat = controls != netlist->generated_tap_controls.end();
  if (flat) tap.controls = controls->second;
  // Inserted controllers have prewired/external host returns and expose their
  // actions directly. The BSDL wrapper's implicit client wiring is unnecessary.
  BindTessentTapClients(netlist, &tap);
  for (const auto& [role, id] : actions) {
    auto& port = netlist->nodes.at(id);
    const auto rail = tap.controls.at(role);
    if (flat || port.inputs.count("Source")) {
      Require(Whole(port.inputs.at("Source"), netlist->nodes[rail], rail), port,
              "invalid inserted control source");
    } else {
      port.inputs["Source"] = {{rail, netlist->nodes[rail].right}};
    }
  }
  for (const auto& [name, codes] : model.opcodes) {
    const size_t id = routes.at(codes.front());
    if (!model.registers.count(name)) {
      tap.instruction_selects.emplace(name, decoders.at(id));
      tap.scan_returns.emplace(name, id);
    }
  }
  if (!netlist->taps.emplace(scope.path, std::move(tap)).second) {
    throw std::runtime_error("duplicate inserted TAP at " + scope.path);
  }
}
}  // namespace

void BindTessentIclTaps(Netlist* netlist) {
  for (auto& input : FindTessentIclTapInputs(*netlist)) {
    const auto& scope = netlist->scopes[input.scope];
    try {
      BindInserted(netlist, scope, input.data_mux, std::move(input.tap));
    } catch (const std::out_of_range&) {
      const char* reason = scope.attributes.count("tessent_instrument_type")
                               ? "incomplete Tessent inserted TAP model "
                               : "incomplete ICL TAP model ";
      throw std::runtime_error(reason + scope.definition.name());
    }
  }
}
}  // namespace pattern
