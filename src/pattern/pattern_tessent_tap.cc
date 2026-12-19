// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include <filesystem>
#include <stdexcept>

#include "pattern/pattern_logic.h"
#include "pattern/pattern_tap.h"

namespace pattern {
namespace {
using Pins = std::map<std::string, size_t>;

void Require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string Attribute(const InstanceScope& scope, const std::string& name) {
  const auto found = scope.attributes.find(name);
  if (found == scope.attributes.end() || !found->second ||
      !found->second->is_string) {
    return {};
  }
  return found->second->data;
}

bool Direct(const BitReference& bit) {
  return bit.node != std::numeric_limits<size_t>::max() && !bit.inverted &&
         bit.virtual_signal == VirtualSignal::kNone;
}

bool WholeRegister(const Netlist& netlist,
                   const std::vector<BitReference>& bits, size_t id) {
  const auto& reg = netlist.nodes[id];
  if (bits.size() != reg.Width()) return false;
  auto index = reg.left;
  for (const auto& bit : bits) {
    if (!Direct(bit) || bit.node != id || bit.index != index) return false;
    if (index != reg.right) index += reg.left < reg.right ? 1 : -1;
  }
  return true;
}

const std::vector<BitReference>& Bits(const NetlistNode& node,
                                      const std::string& property) {
  const auto found = node.inputs.find(property);
  Require(found != node.inputs.end(), node.name + " is missing " + property);
  return found->second;
}

size_t Driver(const Netlist& netlist, const NetlistNode& node,
              const std::string& property = "Source") {
  const auto& bits = Bits(node, property);
  Require(bits.size() == 1 && Direct(bits[0]) &&
              bits[0].index == netlist.nodes.at(bits[0].node).right,
          node.name + " requires a direct non-inverted serial connection");
  return bits[0].node;
}

// A fixed route must carry the board pin at every TCK edge and during
// asynchronous reset. Never infer that from a writable pin's initial value.
size_t ControlDriver(const Netlist& netlist, size_t at,
                     const std::string& kind) {
  const auto& port = netlist.nodes[at];
  const bool forwarded = port.kind == "To" + kind;
  if (forwarded) {
    at = Driver(netlist, port);
    const auto& input = netlist.nodes[at];
    if (input.kind == kind && input.Width() == 1 && input.scope == port.scope &&
        port.Width() == 1 && port.scope != 0) {
      return Driver(netlist, input);
    }
  }
  const auto& mux = netlist.nodes[at];
  if (mux.kind != "DataMux" || mux.Width() != 1) return at;
  const auto& select = Bits(mux, "SelectedBy");
  if (select.size() != 1 ||
      select.front().virtual_signal != VirtualSignal::kNone) {
    return at;
  }
  const auto& bit = select.front();
  char value = bit.constant;
  if (bit.node != std::numeric_limits<size_t>::max()) {
    const auto& driver = netlist.nodes[bit.node];
    if (driver.model == ModelKind::kLogic) {
      value = EvaluateLogic(driver, [](const BitReference&) { return 'x'; });
    } else if (driver.kind == "DataInPort" && driver.Width() == 1 &&
               driver.inputs.count("Source")) {
      const auto& source = Bits(driver, "Source").front();
      if (source.node != std::numeric_limits<size_t>::max() ||
          source.virtual_signal != VirtualSignal::kNone || source.inverted) {
        return at;
      }
      value = source.constant;
    } else {
      return at;
    }
  }
  if (value != '0' && value != '1') return at;
  if (bit.inverted) value = value == '1' ? '0' : '1';
  const std::string selected(1, value);
  for (const auto& row : mux.AuthoredChoices()) {
    for (const auto& code : row.codes) {
      if (code.data != "x" && code.data != selected) continue;
      if (row.source.size() != 1 || !Direct(row.source.front())) return at;
      const auto id = row.source.front().node;
      const auto& input = netlist.nodes[id];
      if (input.kind != kind || input.Width() != 1 ||
          input.scope != mux.scope) {
        return at;
      }
      return forwarded ? Driver(netlist, input) : id;
    }
  }
  return at;
}

bool TiedHigh(const NetlistNode& node) {
  const auto source = node.inputs.find("Source");
  if (source == node.inputs.end() || source->second.size() != 1) return false;
  const auto& bit = source->second.front();
  return bit.node == std::numeric_limits<size_t>::max() && !bit.inverted &&
         bit.virtual_signal == VirtualSignal::kNone && bit.constant == '1';
}

std::string Literal(const NetlistNode& node, const std::string& property) {
  std::string data;
  for (const auto& bit : Bits(node, property)) {
    Require(bit.node == std::numeric_limits<size_t>::max() && !bit.inverted &&
                bit.virtual_signal == VirtualSignal::kNone,
            node.name + " requires a constant " + property);
    data += bit.constant;
  }
  return data;
}

std::map<std::string, size_t> MuxRoutes(const Netlist& netlist,
                                        const NetlistNode& mux) {
  Require(mux.kind == "ScanMux" && mux.Width() == 1,
          mux.name + " must be a scalar ScanMux");
  std::map<std::string, size_t> routes;
  for (const auto& choice : mux.AuthoredChoices()) {
    Require(choice.source.size() == 1 && Direct(choice.source[0]) &&
                choice.source[0].index ==
                    netlist.nodes.at(choice.source[0].node).right,
            mux.name + " requires direct least-significant register/port bits");
    for (const auto& code : choice.codes) {
      Require(code.data.find_first_not_of("01") == std::string::npos &&
                  routes.emplace(code.data, choice.source[0].node).second,
              mux.name + " requires unique binary instruction selections");
    }
  }
  return routes;
}

const std::map<std::string, std::string> kRoles = {
    {"ScanInPort", "tap_scan_in"},
    {"ScanOutPort", "tap_scan_out"},
    {"TCKPort", "tap_scan_clock"},
    {"TMSPort", "tap_scan_mode"},
    {"TRSTPort", "tap_scan_reset"}};

Pins ClientPins(const Netlist& netlist, const InstanceScope& scope) {
  Pins pins;
  bool found = false;
  for (const auto& member : scope.members) {
    const auto& node = netlist.nodes[member.second];
    if (!node.scan_interface ||
        node.scan_interface->kind != ScanInterfaceKind::kClientTap) {
      continue;
    }
    Require(!found && node.scan_interface->chains.empty(),
            "requires one scalar client-TAP ScanInterface");
    found = true;
    for (const auto& ref : node.scan_interface->ports) {
      const auto& pin = netlist.nodes.at(ref.node);
      const auto role = kRoles.find(pin.kind);
      Require(role != kRoles.end() && pin.Width() == 1 &&
                  pins.emplace(role->second, ref.node).second,
              "unsupported or duplicate client-TAP port");
    }
  }
  Require(found, "missing client-TAP ScanInterface");
  return pins;
}

// Index each direct output crossing once. Input ports have a unique upstream
// Source; outputs must have a unique same-kind route to the tester boundary.
class BoundaryPins {
 public:
  explicit BoundaryPins(const Netlist& netlist) : netlist_(netlist) {
    for (size_t id = 0; id < netlist.nodes.size(); ++id) {
      const auto& node = netlist.nodes[id];
      if (node.kind != "ScanOutPort" || node.Width() != 1 ||
          node.inputs.count("Enable")) {
        continue;
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end() || source->second.size() != 1 ||
          !Direct(source->second[0])) {
        continue;
      }
      const auto driver = source->second[0].node;
      const auto& child = netlist.nodes.at(driver);
      if (child.kind == node.kind && child.Width() == 1 &&
          netlist.scopes.at(child.scope).parent == node.scope) {
        outputs_[driver].push_back(id);
      }
    }
  }

  Pins Resolve(const InstanceScope& wrapper, const Pins& local,
               std::map<std::string, std::string>* chip_names,
               std::optional<size_t>* serial_return = nullptr,
               bool allow_tied_trst = false) const {
    const auto& chip = netlist_.scopes.at(wrapper.parent);
    Pins result;
    for (const auto& [role, id] : local) {
      auto at = id;
      const auto& pin = netlist_.nodes[at];
      Require(!pin.inputs.count("Enable"), pin.name + " has a conditional pin");
      auto scope = pin.scope;
      bool tied_trst = false;
      while (scope) {
        if (role == "tap_scan_out") {
          const auto next = outputs_.find(at);
          // Internal board wires terminate at the chip's output port. The
          // complete board binding below proves that each reaches a named
          // return.
          if (serial_return && next == outputs_.end() &&
              scope == wrapper.parent && netlist_.scopes[scope].parent == 0) {
            break;
          }
          Require(next != outputs_.end() && next->second.size() == 1,
                  pin.name + " has no unique board scan output");
          at = next->second.front();
        } else {
          if (allow_tied_trst && role == "tap_scan_reset" &&
              TiedHigh(netlist_.nodes[at])) {
            tied_trst = true;
            break;
          }
          at = Driver(netlist_, netlist_.nodes[at]);
          if (role == "tap_scan_mode" || role == "tap_scan_reset") {
            at = ControlDriver(netlist_, at, pin.kind);
          }
        }
        const auto& up = netlist_.nodes[at];
        const auto parent = netlist_.scopes[scope].parent;
        if (serial_return && role == "tap_scan_in" && scope == wrapper.parent &&
            parent == 0 && up.kind == "ScanOutPort" && up.scope != scope &&
            netlist_.scopes[up.scope].parent == parent && up.Width() == 1 &&
            !up.inputs.count("Enable")) {
          const auto next = outputs_.find(at);
          Require(next == outputs_.end() || next->second.size() == 1,
                  pin.name + " has an ambiguous serial predecessor output");
          *serial_return = next == outputs_.end() ? at : next->second.front();
          break;  // Resolve the tester input after the board is bound.
        }
        Require(up.kind == pin.kind && up.Width() == 1 && up.scope == parent &&
                    !up.inputs.count("Enable"),
                pin.name + " has no direct same-kind board pin");
        scope = parent;
        if (scope == wrapper.parent) {
          const auto prefix = chip.path.empty() ? 0 : chip.path.size() + 1;
          chip_names->emplace(role, up.name.substr(prefix));
        }
      }
      if (tied_trst) continue;
      Require(scope || role == "tap_scan_out" ||
                  !netlist_.nodes[at].inputs.count("Source"),
              pin.name + " does not reach an independently driven board pin");
      result.emplace(role, at);
    }
    return result;
  }

 private:
  const Netlist& netlist_;
  std::map<size_t, std::vector<size_t>> outputs_;
};

void BindFsm(const Netlist& netlist, const Pins& local, TapRuntimeModel* tap) {
  const auto& select = netlist.nodes[tap->ir_select];
  const auto& fsm = netlist.scopes[select.scope];
  Require(select.kind == "ToIRSelectPort" && select.Width() == 1 &&
              !select.inputs.count("Source") &&
              fsm.parent == netlist.nodes[tap->instruction_register].scope,
          "IR/DR selector does not belong to a typed child eTAP controller");
  std::set<std::string> inputs;
  for (const auto& [name, id] : fsm.members) {
    const auto& port = netlist.nodes[id];
    if (id == tap->ir_select) continue;
    if (port.kind == "ToResetPort") {
      Require(!tap->test_logic_reset && port.Width() == 1 &&
                  Bits(port, "Source").size() == 1 &&
                  Bits(port, "Source").front().virtual_signal ==
                      VirtualSignal::kGlobalReset &&
                  Bits(port, "Source").front().inverted == port.active_low,
              "unsupported explicit or ambiguous eTAP reset output");
      tap->test_logic_reset = id;
      continue;
    }
    const auto role = kRoles.find(port.kind);
    Require(role != kRoles.end() && port.kind != "ScanInPort" &&
                port.kind != "ScanOutPort" && port.Width() == 1 &&
                inputs.insert(role->second).second &&
                Driver(netlist, port) == local.at(role->second),
            "embedded TAP requires a direct clock, mode and optional reset");
  }
  Require(inputs.size() + 2 == local.size() && fsm.children.empty(),
          "incomplete or unsupported embedded TAP controller");
}

void BindRegisters(const Netlist& netlist, const InstanceScope& wrapper,
                   const NetlistNode& dr_mux, TapRuntimeModel* tap) {
  const auto& ir = netlist.nodes[tap->instruction_register];
  const auto& bsdl = tap->bsdl;
  Require(tap->test_logic_reset && ir.reset &&
              ir.reset->node == *tap->test_logic_reset &&
              ir.reset->index == netlist.nodes[*tap->test_logic_reset].left &&
              ir.reset->inverted ==
                  netlist.nodes[*tap->test_logic_reset].active_low,
          "IR reset is not controlled by its own TAP");
  const auto reset = ir.constants.find("ResetValue");
  const auto& reset_codes = bsdl.opcodes.at(bsdl.idcode ? "IDCODE" : "BYPASS");
  Require(ir.kind == "ScanRegister" && ir.Width() == bsdl.instruction_width &&
              Driver(netlist, ir, "ScanInSource") == tap->scan_input &&
              Literal(ir, "CaptureSource") == bsdl.capture && ir.enumeration &&
              reset != ir.constants.end() && reset_codes.size() == 1 &&
              reset->second.Sized(ir.Width()).data == reset_codes.front() &&
              WholeRegister(netlist, Bits(dr_mux, "SelectedBy"),
                            tap->instruction_register),
          "instruction register capture, reset, serial input or selection "
          "conflicts with BSDL");
  const auto& enums = netlist.nodes.at(*ir.enumeration).constants;
  auto routes = MuxRoutes(netlist, dr_mux);
  std::map<size_t, size_t> host_selects;
  for (const auto& member : wrapper.members) {
    const auto& node = netlist.nodes[member.second];
    if (!node.scan_interface ||
        node.scan_interface->kind != ScanInterfaceKind::kHost) {
      continue;
    }
    std::optional<size_t> input, select;
    for (const auto& ref : node.scan_interface->ports) {
      const auto& port = netlist.nodes.at(ref.node);
      if (port.kind == "ScanInPort") {
        Require(!input && port.Width() == 1, "ambiguous host return");
        input = ref.node;
      } else if (port.kind == "ToSelectPort") {
        Require(!select && port.Width() == 1, "ambiguous host selection");
        select = Driver(netlist, port);
      }
    }
    Require(input && select && host_selects.emplace(*input, *select).second,
            "host lacks a unique return and instruction selection");
  }
  std::set<size_t> selected_hosts;
  for (const auto& [instruction, codes] : bsdl.opcodes) {
    const auto symbol = enums.find(instruction);
    Require(codes.size() == 1 && symbol != enums.end() &&
                symbol->second.Sized(ir.Width()).data == codes.front(),
            "instruction opcode enum conflicts with BSDL " + instruction);
    const auto route = routes.find(codes.front());
    Require(route != routes.end(), "missing DR route for " + instruction);
    const size_t id = route->second;
    const auto& source = netlist.nodes[id];
    Require(source.scope == ir.scope, "DR selection leaves controller scope");
    const auto host = host_selects.find(id);
    const auto association = bsdl.registers.find(instruction);
    const auto standard = StandardTapRegisters().find(instruction);
    const bool mandated = standard != StandardTapRegisters().end();
    if (host != host_selects.end()) {
      Require(!mandated && association == bsdl.registers.end(),
              "instrument selection conflicts with BSDL register association");
      const auto& decoder = netlist.nodes.at(host->second);
      const auto& logic = decoder.logic;
      Require(
          decoder.kind == "LogicSignal" && logic.size() == 3 &&
              logic[2].operation == LogicOperation::kEqual &&
              logic[2].left == 0 && logic[2].right == 1 &&
              logic[0].operation == LogicOperation::kSignal &&
              WholeRegister(netlist, logic[0].signals,
                            tap->instruction_register) &&
              logic[1].operation == LogicOperation::kLiteral &&
              logic[1].literal.data == codes.front(),
          "host select does not decode its routed instruction " + instruction);
      tap->instruction_selects.emplace(instruction, host->second);
      tap->scan_returns.emplace(instruction, id);
      selected_hosts.insert(id);
    } else {
      static const std::map<std::string, std::string> kAttributes = {
          {"BYPASS", "tessent_bypass_reg"},
          {"BOUNDARY", "tessent_boundary_scan_reg"},
          {"DEVICE_ID", "tessent_device_id_reg"}};
      Require(mandated || association != bsdl.registers.end(),
              "missing BSDL DR association " + instruction);
      const auto reg = association == bsdl.registers.end()
                           ? BsdlRegister{standard->second, std::nullopt}
                           : association->second;
      Require(
          !mandated || reg.name == standard->second,
          "invalid BSDL association for standard instruction " + instruction);
      const auto attr = kAttributes.find(reg.name);
      Require(attr != kAttributes.end() &&
                  wrapper.members.at(Attribute(wrapper, attr->second)) == id &&
                  source.kind == "ScanRegister" &&
                  Driver(netlist, source, "ScanInSource") == tap->scan_input,
              "data register path conflicts with BSDL " + instruction);
      const auto width =
          reg.name == "BOUNDARY"
              ? bsdl.boundary_width
              : std::optional<size_t>(reg.name == "BYPASS" ? 1 : 32);
      Require(width && *width == source.Width() &&
                  (!reg.width || reg.width == width),
              "data register width conflicts with BSDL");
      if (reg.name == "BYPASS") {
        Require(Literal(source, "CaptureSource") == "0",
                "invalid BYPASS capture");
      }
      if (instruction == "IDCODE") {
        Require(bsdl.idcode && Literal(source, "CaptureSource") == *bsdl.idcode,
                "invalid IDCODE capture");
      }
      if (instruction == "USERCODE") {
        Require(
            bsdl.usercode && Literal(source, "CaptureSource") == *bsdl.usercode,
            "invalid USERCODE capture");
      }
      if (reg.capture) {
        Require(Literal(source, "CaptureSource") == *reg.capture,
                "invalid BSDL register capture");
      }
      tap->data_registers.emplace(reg.name, id);
    }
    routes.erase(route);
  }
  Require(routes.empty() && selected_hosts.size() == host_selects.size() &&
              enums.size() == bsdl.opcodes.size() &&
              tap->data_registers.count("BYPASS"),
          "incomplete exported DR routing");
}

// A client interface alone may be a board boundary. Only follow a local
// serial mux driven by a child FSM. BindIr and BindInserted check both arms.
bool HasIclTapMux(const Netlist& netlist, size_t scope_id) {
  const auto& scope = netlist.scopes[scope_id];
  if (scope.children.empty()) return false;
  const auto driver = [&](const NetlistNode& node,
                          const char* key) -> const NetlistNode* {
    const auto it = node.inputs.find(key);
    if (it == node.inputs.end() || it->second.size() != 1 ||
        !Direct(it->second.front())) {
      return nullptr;
    }
    return &netlist.nodes.at(it->second.front().node);
  };
  for (const auto& [name, id] : scope.members) {
    const auto& interface = netlist.nodes[id].scan_interface;
    if (!interface || interface->kind != ScanInterfaceKind::kClientTap) {
      continue;
    }
    for (const auto& ref : interface->ports) {
      const auto& pin = netlist.nodes[ref.node];
      if (pin.kind != "ScanOutPort") continue;
      const auto* mux = driver(pin, "Source");
      if (!mux || mux->scope != scope_id || mux->kind != "ScanMux") continue;
      const auto* select = driver(*mux, "SelectedBy");
      if (!select || select->kind != "ToIRSelectPort" ||
          select->inputs.count("Source") ||
          netlist.scopes.at(select->scope).parent != scope_id) {
        continue;
      }
      // An enumerated mode register can select ordinary scan paths too.
      // Require a named BYPASS instruction before claiming this controller.
      std::optional<size_t> ir, dr;
      for (const auto& arm : mux->choices) {
        if (arm.source.size() != 1 || !Direct(arm.source.front())) continue;
        const auto id = arm.source.front().node;
        const auto& node = netlist.nodes.at(id);
        if (node.scope != scope_id) continue;
        if (node.kind == "ScanRegister" && node.enumeration &&
            netlist.nodes.at(*node.enumeration).constants.count("BYPASS")) {
          ir = id;
        }
        if (node.kind == "ScanMux") dr = id;
      }
      if (ir && dr) {
        const auto& data = netlist.nodes[*dr];
        const auto by = data.inputs.find("SelectedBy");
        if (by != data.inputs.end() &&
            WholeRegister(netlist, by->second, *ir)) {
          return true;
        }
      }
    }
  }
  return false;
}

size_t BindIr(const Netlist& netlist, const InstanceScope& wrapper,
              const Pins& local, TapRuntimeModel* tap) {
  tap->scan_input = local.at("tap_scan_in");
  tap->scan_output = local.at("tap_scan_out");
  const auto& ir_mux =
      netlist.nodes.at(Driver(netlist, netlist.nodes[tap->scan_output]));
  tap->ir_select = Driver(netlist, ir_mux, "SelectedBy");
  const auto routes = MuxRoutes(netlist, ir_mux);
  tap->instruction_register = routes.at("1");
  if (wrapper.attributes.count("tessent_instruction_reg") ||
      wrapper.attributes.count("tessent_instrument_type")) {
    tap->instruction_register =
        wrapper.members.at(Attribute(wrapper, "tessent_instruction_reg"));
  }
  Require(
      ir_mux.scope == netlist.nodes[tap->scan_input].scope &&
          routes.size() == 2 && routes.at("1") == tap->instruction_register &&
          netlist.nodes.at(tap->instruction_register).scope == ir_mux.scope &&
          netlist.nodes.at(routes.at("0")).scope == ir_mux.scope,
      "IR select does not switch between the declared instruction and data "
      "paths");
  BindFsm(netlist, local, tap);
  return routes.at("0");
}

TapRuntimeModel Bind(const Netlist& netlist, const InstanceScope& wrapper,
                     const Pins& local, const Pins& pins, const BsdlTap& bsdl) {
  TapRuntimeModel tap;
  tap.pins = pins;
  tap.bsdl = bsdl;
  tap.exported_boundary_scan = true;
  const auto dr_mux = BindIr(netlist, wrapper, local, &tap);
  BindRegisters(netlist, wrapper, netlist.nodes[dr_mux], &tap);
  return tap;
}
}  // namespace

std::vector<TessentIclTapInput> FindTessentIclTapInputs(
    const Netlist& netlist) {
  std::vector<TessentIclTapInput> result;
  std::optional<BoundaryPins> boundary;
  for (size_t id = 0; id < netlist.scopes.size(); ++id) {
    const auto& scope = netlist.scopes[id];
    if (scope.attributes.count("tessent_instrument_type") ||
        scope.attributes.count("tessent_instrument_subtype")) {
      if (Attribute(scope, "tessent_instrument_type") != "mentor::ijtag_node" ||
          Attribute(scope, "tessent_instrument_subtype") != "tap_controller") {
        continue;
      }
    } else if (!HasIclTapMux(netlist, id)) {
      continue;
    }
    try {
      TapRuntimeModel tap;
      const auto local = ClientPins(netlist, scope);
      Require(local.count("tap_scan_clock"),
              scope.definition.name() + ": TAP operation requires a TCKPort");
      if (scope.path.empty()) {
        tap.pins = local;
        for (const auto& [role, pin_id] : local) {
          const auto& pin = netlist.nodes[pin_id];
          Require(!pin.inputs.count("Enable") &&
                      (role == "tap_scan_out" || !pin.inputs.count("Source")),
                  pin.name + " must be an unconditional root TAP pin");
        }
      } else {
        if (!boundary) boundary.emplace(netlist);
        std::map<std::string, std::string> chip_names;
        tap.pins = boundary->Resolve(scope, local, &chip_names, nullptr,
                                     /*allow_tied_trst=*/true);
      }
      const auto mux = BindIr(netlist, scope, local, &tap);
      result.push_back({id, mux, std::move(tap)});
    } catch (const std::out_of_range&) {
      const char* reason = scope.attributes.count("tessent_instrument_type")
                               ? "incomplete Tessent inserted TAP model "
                               : "incomplete ICL TAP model ";
      throw std::runtime_error(reason + scope.definition.name());
    }
  }
  return result;
}

void BindTessentTaps(Netlist* netlist,
                     const std::map<std::string, BsdlTap>& bsdls) {
  // Use each restored BSDL if the caller did not supply it. A different
  // relocation of identical bytes preserves the original flat provenance.
  std::map<std::string, const BsdlTap*> models;
  for (const auto& [key, saved] : netlist->generated_tap_bsdls) {
    models.emplace(CanonicalBsdlName(saved.entity), &saved);
  }
  for (const auto& [key, given] : bsdls) {
    const auto inserted =
        models.emplace(CanonicalBsdlName(given.entity), &given);
    Require(inserted.second || inserted.first->second->source == given.source,
            "supplied BSDL conflicts with flat TAP entity " + given.entity);
  }
  if (models.empty() && netlist->generated_tap_controls.empty()) return;
  std::map<std::map<std::string, std::string>, std::vector<const BsdlTap*>>
      by_pins;
  for (const auto& [key, bsdl] : models) by_pins[bsdl->ports].push_back(bsdl);
  std::optional<BoundaryPins> boundary;
  size_t remaining_bytes = 16 * 1024 * 1024;
  std::map<std::string, size_t> serial_returns;
  for (const auto& wrapper : netlist->scopes) {
    if (models.empty() || wrapper.path.empty() ||
        Attribute(wrapper, "tessent_instrument_type") != "mentor::jtag_bscan" ||
        Attribute(wrapper, "tessent_instrument_subtype") != "tap") {
      continue;
    }
    const auto& chip = netlist->scopes.at(wrapper.parent);
    const auto filename = Attribute(chip, "bsdl_file");
    if (filename.empty()) continue;
    try {
      if (!boundary) boundary.emplace(*netlist);
      const auto local = ClientPins(*netlist, wrapper);
      std::map<std::string, std::string> names;
      std::optional<size_t> serial_return;
      const auto pins =
          boundary->Resolve(wrapper, local, &names, &serial_return);
      const auto found = by_pins.find(names);
      Require(found != by_pins.end(),
              "no supplied BSDL matches the declared device TAP pins");
      std::optional<TapRuntimeModel> chosen;
      bool named = false, ambiguous = false;
      std::string mismatch;
      for (const auto* bsdl : found->second) {
        Require(bsdl->source.size() <= remaining_bytes,
                "aggregate BSDL model size limit exceeded");
        remaining_bytes -= bsdl->source.size();
        const bool match_name =
            std::filesystem::path(bsdl->source_path).filename() ==
            std::filesystem::path(filename).filename();
        if (chosen && named && !match_name) continue;
        try {
          auto model = Bind(*netlist, wrapper, local, pins, *bsdl);
          if (chosen && named == match_name) {
            ambiguous = true;
          } else {
            chosen = std::move(model);
            named = match_name;
            ambiguous = false;
          }
        } catch (const std::exception& error) {
          mismatch = error.what();
        }
      }
      Require(chosen.has_value(),
              "no supplied BSDL matches the exported TAP: " + mismatch);
      Require(!ambiguous,
              "multiple supplied BSDL models match the exported TAP");
      const auto controls = netlist->generated_tap_controls.find(wrapper.path);
      if (controls != netlist->generated_tap_controls.end()) {
        chosen->controls = controls->second;
      }
      BindTessentTapClients(netlist, &*chosen);
      Require(netlist->taps.emplace(wrapper.path, std::move(*chosen)).second,
              "duplicate controller path");
      if (serial_return) serial_returns.emplace(wrapper.path, *serial_return);
    } catch (const std::exception& error) {
      throw std::runtime_error(wrapper.path +
                               ": exported Tessent TAP: " + error.what());
    }
  }
  if (serial_returns.empty()) {
    for (const auto& [name, tap] : netlist->taps) {
      Require(!netlist->nodes[tap.pins.at("tap_scan_out")].scope,
              name + " has no board scan output");
    }
    return;
  }
  std::map<size_t, std::string> outputs;
  std::map<std::string, std::vector<std::string>> successors;
  for (const auto& [name, device] : netlist->taps) {
    Require(outputs.emplace(device.pins.at("tap_scan_out"), name).second,
            "serial board TAPs require distinct device outputs");
    if (!serial_returns.count(name)) netlist->serial_taps.push_back(name);
  }
  Require(netlist->serial_taps.size() == 1,
          "serial board TAP requires one tester-driven head");
  for (const auto& [name, midpoint] : serial_returns) {
    const auto from = outputs.find(midpoint);
    Require(from != outputs.end(),
            "serial board TAP requires a bound midpoint");
    netlist->taps.at(name).serial_predecessor = from->second;
    successors[from->second].push_back(name);
  }
  const auto input =
      netlist->taps.at(netlist->serial_taps.front()).pins.at("tap_scan_in");
  for (size_t i = 0; i < netlist->serial_taps.size(); ++i) {
    const auto& name = netlist->serial_taps[i];
    netlist->taps.at(name).pins.at("tap_scan_in") = input;
    const auto children = successors.find(name);
    if (children != successors.end()) {
      netlist->serial_taps.insert(netlist->serial_taps.end(),
                                  children->second.begin(),
                                  children->second.end());
    }
  }
  Require(netlist->serial_taps.size() == netlist->taps.size(),
          "cyclic or disconnected serial board TAP wiring");

  std::map<Pins, size_t> interfaces;
  for (const auto& [member, id] : netlist->scopes.front().members) {
    const auto& interface = netlist->nodes[id].scan_interface;
    if (!interface || interface->kind != ScanInterfaceKind::kClientTap ||
        !interface->chains.empty()) {
      continue;
    }
    Pins pins;
    for (const auto& bit : interface->ports) {
      if (!Direct(bit)) break;
      const auto& node = netlist->nodes.at(bit.node);
      const auto role = kRoles.find(node.kind);
      if (node.scope || node.Width() != 1 || bit.index != node.right ||
          role == kRoles.end() ||
          !pins.emplace(role->second, bit.node).second) {
        break;
      }
    }
    if (pins.size() == interface->ports.size()) ++interfaces[pins];
  }
  for (const auto& [name, tap] : netlist->taps) {
    if (netlist->nodes[tap.pins.at("tap_scan_out")].scope) {
      Require(successors.count(name),
              name + " has no observable serial return");
    } else {
      Require(interfaces[tap.pins] == 1,
              name + " requires one matching board TAP interface");
    }
  }
}
}  // namespace pattern
