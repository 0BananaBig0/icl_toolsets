// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

#include "pattern/pattern_tap.h"

namespace pattern {
namespace {
using Endpoint = std::pair<size_t, int64_t>;
constexpr size_t kMaxModelBytes = 16 * 1024 * 1024;
constexpr size_t kMaxRoutingBits = 4 * 1024 * 1024;
constexpr size_t kMaxObjects = 1000000;

void Spend(size_t amount, size_t* remaining) {
  if (amount > *remaining) {
    throw std::runtime_error("TAP serial connection resource limit exceeded");
  }
  *remaining -= amount;
}

TapDatapathNodes Remap(const Netlist& netlist, const std::string& path,
                       const TapDatapathModel& model) {
  TapDatapathNodes result = model;
  const auto id = [&](size_t original) {
    return netlist.node_ids.at(path + "." +
                               model.netlist.nodes.at(original).name);
  };
  result.instruction_register = id(result.instruction_register);
  result.scan_input = id(result.scan_input);
  result.scan_output = id(result.scan_output);
  result.ir_select = id(result.ir_select);
  for (auto* entries : {&result.instruction_selects, &result.data_registers,
                        &result.scan_returns}) {
    for (auto& entry : *entries) entry.second = id(entry.second);
  }
  return result;
}

std::pair<Endpoint, Endpoint> SerialPorts(const Netlist& netlist,
                                          const AccessLinkInterface& selected) {
  const auto& node = netlist.NodeAt(selected.instance + "." + selected.name);
  const auto& interface = *node.scan_interface;
  if (interface.kind != ScanInterfaceKind::kClient) {
    throw std::runtime_error(
        selected.origin +
        ": TAP serial assembly supports only IJTAG client ScanInterfaces");
  }
  const auto& ports =
      interface.chains.empty() ? interface.ports : interface.chains[0].ports;
  Endpoint input{}, output{};
  for (const auto& ref : ports) {
    const auto& port = netlist.nodes.at(ref.node);
    if (port.kind == "ScanInPort") input = {ref.node, ref.index};
    if (port.kind == "ScanOutPort") output = {ref.node, ref.index};
  }
  // Elaborate has already checked one SI/SO bit per selected chain.
  return {input, output};
}

void Connect(Netlist* netlist, Endpoint destination, Endpoint source,
             size_t* remaining) {
  auto& node = netlist->nodes.at(destination.first);
  auto& bits = node.inputs["Source"];
  if (bits.empty()) {
    Spend(node.Width(), remaining);
    bits.resize(node.Width(), {std::numeric_limits<size_t>::max(), 0, '?'});
  }
  const size_t offset = node.left >= node.right
                            ? node.left - destination.second
                            : destination.second - node.left;
  auto& bit = bits.at(offset);
  if (bit.constant != '?' && (bit.node != source.first ||
                              bit.index != source.second || bit.inverted)) {
    throw std::runtime_error(node.origin + ": multiple TAP drivers for " +
                             node.name);
  }
  bit = {source.first, source.second};
}

class SerialAssembler {
 public:
  explicit SerialAssembler(Netlist* netlist) : netlist_(*netlist) {}

  void AddControls(size_t scope, const std::string& origin,
                   TapRuntimeModel* runtime) {
    for (const auto* role : {"capture", "shift", "update"}) {
      NetlistNode port;
      port.kind = "DataInPort";
      port.scope = scope;
      port.origin = origin;
      runtime->controls.emplace(role, AddNode(std::move(port), role));
    }
  }

  size_t SelectSignal(size_t scope, const std::string& origin,
                      const std::set<size_t>& sources) {
    NetlistNode selected;
    selected.kind = "LogicSignal";
    selected.model = ModelKind::kLogic;
    selected.scope = scope;
    selected.origin = origin;
    std::vector<size_t> terms;
    for (size_t id : sources) {
      terms.push_back(selected.logic.size());
      selected.logic.push_back({LogicOperation::kSignal,
                                0,
                                0,
                                1,
                                {},
                                {{id, netlist_.nodes.at(id).left}}});
      selected.inputs["LogicDependencies"].push_back(
          {id, netlist_.nodes.at(id).left});
    }
    while (terms.size() > 1) {
      std::vector<size_t> next;
      for (size_t i = 0; i < terms.size(); i += 2) {
        if (i + 1 == terms.size()) {
          next.push_back(terms[i]);
        } else {
          next.push_back(selected.logic.size());
          selected.logic.push_back(
              {LogicOperation::kOr, terms[i], terms[i + 1], 1, {}, {}});
        }
      }
      terms = std::move(next);
    }
    return AddNode(std::move(selected), "select");
  }

  void Add(const AccessLink& link, TapRuntimeModel* runtime) {
    const auto tap = static_cast<const TapDatapathNodes&>(*runtime);
    const size_t scope = netlist_.nodes.at(tap.instruction_register).scope;
    AddControls(scope, link.origin, runtime);
    const auto endpoint = [&](size_t id) {
      return Endpoint{id, netlist_.nodes.at(id).left};
    };
    const auto root_input =
        endpoint(netlist_.node_ids.at(link.bsdl->ports.at("tap_scan_in")));
    Connect(&netlist_, endpoint(tap.scan_input), root_input, &remaining_);
    Connect(&netlist_,
            endpoint(netlist_.node_ids.at(link.bsdl->ports.at("tap_scan_out"))),
            endpoint(tap.scan_output), &remaining_);
    std::map<Endpoint, std::map<Endpoint, std::set<std::string>>> routes;
    for (const auto& instruction : link.instructions) {
      auto previous = root_input;
      std::set<Endpoint> seen;
      for (const auto& selected : instruction.interfaces) {
        const auto [input, output] = SerialPorts(netlist_, selected);
        if (!seen.insert(input).second) {
          throw std::runtime_error(selected.origin +
                                   ": scan input repeated in instruction " +
                                   instruction.name);
        }
        auto& codes = routes[input][previous];
        for (const auto& code : link.bsdl->opcodes.at(instruction.name)) {
          if (!codes.count(code)) {
            Spend(code.size(), &remaining_);
            codes.insert(code);
          }
        }
        previous = output;
      }
      if (!instruction.interfaces.empty()) {
        Connect(&netlist_, endpoint(tap.scan_returns.at(instruction.name)),
                previous, &remaining_);
      }
    }
    std::map<Endpoint, std::set<size_t>> selects;
    std::map<Endpoint, size_t> controls;
    const std::map<std::string, std::string> roles = {
        {"CaptureEnPort", "capture"},
        {"ShiftEnPort", "shift"},
        {"UpdateEnPort", "update"}};
    for (const auto& instruction : link.instructions) {
      for (const auto& selected : instruction.interfaces) {
        const auto& interface =
            *netlist_.NodeAt(selected.instance + "." + selected.name)
                 .scan_interface;
        auto ports = interface.ports;
        if (!interface.chains.empty()) {
          ports.insert(ports.end(), interface.chains[0].ports.begin(),
                       interface.chains[0].ports.end());
        }
        for (const auto& ref : ports) {
          const auto& port = netlist_.nodes.at(ref.node);
          const Endpoint destination{ref.node, ref.index};
          const auto source = port.inputs.find("Source");
          const size_t offset = port.left >= port.right ? port.left - ref.index
                                                        : ref.index - port.left;
          if (source != port.inputs.end() &&
              source->second.at(offset).constant != '?') {
            continue;
          }
          if (port.kind == "SelectPort") {
            selects[destination].insert(
                tap.instruction_selects.at(instruction.name));
          } else if (roles.count(port.kind)) {
            controls[destination] = runtime->controls.at(roles.at(port.kind));
          } else if (port.kind == "TCKPort") {
            controls[destination] =
                netlist_.node_ids.at(link.bsdl->ports.at("tap_scan_clock"));
          }
        }
      }
    }
    for (const auto& [destination, source] : controls) {
      Connect(&netlist_, destination, endpoint(source), &remaining_);
      const auto& kind = netlist_.nodes.at(destination.first).kind;
      if (kind != "TCKPort") {
        rewrites_.push_back({destination, endpoint(source), "To" + kind});
      }
    }
    for (const auto& [destination, sources] : selects) {
      const auto id = SelectSignal(scope, link.origin, sources);
      Connect(&netlist_, destination, endpoint(id), &remaining_);
      rewrites_.push_back({destination, endpoint(id), "ToSelectPort"});
    }
    const auto& ir = netlist_.nodes.at(tap.instruction_register);
    const auto ir_left = ir.left, ir_right = ir.right;
    const size_t ir_width = ir.Width();
    for (const auto& [destination, choices] : routes) {
      if (!driven_.insert(destination).second) {
        throw std::runtime_error(netlist_.nodes[destination.first].origin +
                                 ": scan input shared by multiple AccessLinks");
      }
      Spend(ir_width, &remaining_);
      NetlistNode mux;
      do {
        mux.name = "IclPatternScanRoute" + std::to_string(next_name_++);
      } while (!NameAvailable(0, mux.name));
      mux.kind = "ScanMux";
      mux.model = ModelKind::kMux;
      mux.origin = link.origin;
      for (int64_t bit = ir_left;; bit += ir_left <= ir_right ? 1 : -1) {
        mux.inputs["SelectedBy"].push_back({tap.instruction_register, bit});
        if (bit == ir_right) {
          break;
        }
      }
      for (const auto& [source, codes] : choices) {
        MuxChoice choice;
        choice.source.push_back({source.first, source.second});
        for (const auto& code : codes) {
          choice.codes.push_back({false, true, code});
        }
        mux.choices.push_back(std::move(choice));
      }
      const size_t id = netlist_.nodes.size();
      if (id >= kMaxObjects) {
        throw std::runtime_error("ICL object expansion limit exceeded");
      }
      netlist_.node_ids.emplace(mux.name, id);
      netlist_.scopes[0].members.emplace(mux.name, id);
      netlist_.nodes.push_back(std::move(mux));
      selectors_.emplace_back(id, tap.instruction_register);
      Connect(&netlist_, destination, {id, 0}, &remaining_);
    }
  }

  void Finalize() {
    // Append after all TAPs to preserve old node IDs, names and driver
    // ownership.
    for (const auto& rewrite : rewrites_) {
      const auto& destination = netlist_.nodes.at(rewrite.destination.first);
      const size_t offset = destination.left >= destination.right
                                ? destination.left - rewrite.destination.second
                                : rewrite.destination.second - destination.left;
      const auto old = destination.inputs.at("Source").at(offset);
      if (old.node != rewrite.source.first ||
          old.index != rewrite.source.second || old.inverted) {
        throw std::runtime_error(destination.origin +
                                 ": multiple TAP drivers for " +
                                 destination.name);
      }
      const size_t output = Output(rewrite.source.first, rewrite.kind);
      netlist_.nodes.at(rewrite.destination.first)
          .inputs.at("Source")
          .at(offset) = {output, rewrite.source.second};
    }
    for (const auto& [mux, source] : selectors_) {
      const auto& original = netlist_.nodes.at(source);
      const auto& bits = netlist_.nodes.at(mux).inputs.at("SelectedBy");
      if (bits.size() != original.Width()) {
        throw std::runtime_error("changed TAP instruction selector width");
      }
      for (size_t i = 0; i < bits.size(); ++i) {
        const auto index =
            original.left + (original.left <= original.right ? 1 : -1) *
                                static_cast<int64_t>(i);
        if (bits[i].node != source || bits[i].index != index ||
            bits[i].inverted) {
          throw std::runtime_error("changed TAP instruction selector source");
        }
      }
      const size_t output = Output(source, "DataOutPort");
      for (auto& bit : netlist_.nodes.at(mux).inputs.at("SelectedBy")) {
        bit.node = output;
      }
    }
  }

 private:
  bool NameAvailable(size_t scope, const std::string& path) {
    if (netlist_.node_ids.count(path) || netlist_.port_groups.count(path)) {
      return false;
    }
    auto [entry, first] = child_names_.try_emplace(scope);
    if (first) {
      for (size_t child : netlist_.scopes.at(scope).children) {
        entry->second.insert(netlist_.scopes.at(child).path);
      }
    }
    return !entry->second.count(path) &&
           (scope != 0 ||
            !netlist_.module_parameters.at(netlist_.top_module).count(path));
  }

  size_t Output(size_t source, const std::string& kind) {
    const auto found = outputs_.find(source);
    if (found != outputs_.end()) return found->second;
    const auto& original = netlist_.nodes.at(source);
    Spend(original.Width(), &remaining_);
    NetlistNode port;
    port.kind = kind;
    port.scope = original.scope;
    port.origin = original.origin;
    port.left = original.left;
    port.right = original.right;
    port.indexed = original.indexed;
    auto& bits = port.inputs["Source"];
    bits.reserve(original.Width());
    for (int64_t bit = original.left;;
         bit += original.left <= original.right ? 1 : -1) {
      bits.push_back({source, bit});
      if (bit == original.right) break;
    }
    const size_t id = AddNode(std::move(port), "output");
    outputs_.emplace(source, id);
    return id;
  }

  size_t AddNode(NetlistNode node, const std::string& suffix) {
    const auto& path = netlist_.scopes.at(node.scope).path;
    std::string member;
    do {
      member = "IclPatternControl" + suffix + std::to_string(next_name_++);
      node.name = path.empty() ? member : path + "." + member;
    } while (!NameAvailable(node.scope, node.name));
    const size_t id = netlist_.nodes.size();
    if (id >= kMaxObjects) {
      throw std::runtime_error("ICL object expansion limit exceeded");
    }
    netlist_.scopes.at(node.scope).members.emplace(member, id);
    netlist_.node_ids.emplace(node.name, id);
    netlist_.nodes.push_back(std::move(node));
    return id;
  }
  Netlist& netlist_;
  struct Rewrite {
    Endpoint destination, source;
    std::string kind;
  };
  std::vector<Rewrite> rewrites_;
  std::vector<std::pair<size_t, size_t>> selectors_;
  std::map<size_t, size_t> outputs_;
  std::map<size_t, std::set<std::string>> child_names_;
  std::set<Endpoint> driven_;
  size_t remaining_ = kMaxRoutingBits;
  size_t next_name_ = 0;
};
using PortIds = std::map<std::string, size_t>;

void CheckHost(bool valid, const NetlistNode& node, const std::string& detail) {
  if (!valid) {
    throw std::runtime_error(node.origin + ": " + node.name +
                             ": Tessent TAP host " + detail);
  }
}

bool IsBit(const Netlist& netlist, const BitReference& bit, size_t id) {
  return bit.node == id && bit.index == netlist.nodes.at(id).right &&
         !bit.inverted && bit.virtual_signal == VirtualSignal::kNone;
}

size_t ScalarDriver(const Netlist& netlist, const NetlistNode& node,
                    const std::string& role = "Source") {
  const auto source = node.inputs.find(role);
  CheckHost(source != node.inputs.end() && source->second.size() == 1, node,
            "requires one " + role);
  const auto bit = source->second.front();
  CheckHost(bit.node < netlist.nodes.size() && IsBit(netlist, bit, bit.node),
            node, "requires a direct " + role);
  return bit.node;
}

PortIds ScalarPorts(const Netlist& netlist, const NetlistNode& interface) {
  const auto& lane = *interface.scan_interface;
  CheckHost(lane.chains.empty() && !lane.default_load, interface,
            "requires one scalar serial lane");
  PortIds result;
  for (const auto& bit : lane.ports) {
    const auto& port = netlist.nodes.at(bit.node);
    CheckHost(port.Width() == 1 && IsBit(netlist, bit, bit.node) &&
                  result.emplace(port.kind, bit.node).second,
              interface, "requires distinct scalar port roles");
  }
  return result;
}

// Build each scope's interface index only when a TAP reaches one of its pins.
class TapLanes {
 public:
  explicit TapLanes(const Netlist& netlist) : netlist_(netlist) {}

  const NetlistNode& Containing(size_t port, ScanInterfaceKind kind) {
    const auto& pin = netlist_.nodes.at(port);
    auto [entry, inserted] = scopes_.try_emplace(pin.scope);
    auto& lanes = entry->second;
    if (inserted) {
      for (const auto& [name, id] : netlist_.scopes.at(pin.scope).members) {
        const auto& node = netlist_.nodes.at(id);
        if (!node.scan_interface) continue;
        for (const auto& bit : node.scan_interface->ports) {
          auto [p, unique] = lanes.emplace(
              std::make_pair(node.scan_interface->kind, bit.node), id);
          if (!unique) p->second = std::numeric_limits<size_t>::max();
        }
      }
    }
    const auto found = lanes.find({kind, port});
    CheckHost(found != lanes.end() && found->second < netlist_.nodes.size(),
              pin, "serial endpoint requires one matching interface");
    return netlist_.nodes.at(found->second);
  }

 private:
  const Netlist& netlist_;
  std::map<size_t, std::map<std::pair<ScanInterfaceKind, size_t>, size_t>>
      scopes_;
};

void CheckFixedClientChain(const Netlist& netlist, const PortIds& ports) {
  auto current =
      ScalarDriver(netlist, netlist.nodes.at(ports.at("ScanOutPort")));
  const auto stop = ports.at("ScanInPort");
  std::set<size_t> visited;
  while (current != stop) {
    const auto& reg = netlist.nodes.at(current);
    CheckHost(reg.scope == netlist.nodes.at(stop).scope &&
                  reg.kind == "ScanRegister" && visited.insert(current).second,
              reg, "return must traverse the receiver's fixed scan registers");
    current = ScalarDriver(netlist, reg, "ScanInSource");
  }
}

void CheckHostMux(const Netlist& netlist, size_t input,
                  const std::map<size_t, size_t>& sends) {
  const auto& pin = netlist.nodes.at(input);
  const auto driver = ScalarDriver(netlist, pin);
  if (sends.size() == 1 && sends.begin()->second == driver) return;
  const auto& mux = netlist.nodes.at(driver);
  const auto selectors = mux.inputs.find("SelectedBy");
  CheckHost(mux.kind == "ScanMux" && mux.Width() == 1 &&
                selectors != mux.inputs.end() &&
                selectors->second.size() == sends.size(),
            pin, "input mux must select its instruction-specific scan outputs");
  std::set<size_t> matched;
  // The export describes one gate per instruction before priority masking.
  for (const auto& choice : mux.AuthoredChoices()) {
    CheckHost(choice.source.size() == 1, mux, "requires a scalar mux source");
    for (const auto& code : choice.codes) {
      const auto one = code.data.find('1');
      CheckHost(code.data.size() == sends.size() && one < sends.size() &&
                    code.data.find('1', one + 1) == std::string::npos &&
                    code.data.find_first_not_of("x1") == std::string::npos,
                mux, "requires one instruction gate per mux choice");
      const auto gate = selectors->second.at(one);
      const auto send = sends.find(gate.node);
      CheckHost(send != sends.end() && IsBit(netlist, gate, gate.node) &&
                    IsBit(netlist, choice.source.front(), send->second) &&
                    matched.insert(gate.node).second,
                mux, "instruction gate does not match the serial send");
    }
  }
  CheckHost(matched.size() == sends.size(), mux,
            "incomplete instruction gates");
}

bool IsSelectUnion(const Netlist& netlist, size_t driver,
                   const std::set<size_t>& gates) {
  if (gates.size() == 1) return driver == *gates.begin();
  const auto& logic = netlist.nodes.at(driver);
  if (logic.kind != "LogicSignal" || logic.logic.empty()) return false;
  std::vector<size_t> pending{logic.logic.size() - 1};
  std::set<size_t> visited, actual;
  while (!pending.empty()) {
    const auto index = pending.back();
    pending.pop_back();
    if (!visited.insert(index).second) continue;
    const auto& op = logic.logic.at(index);
    if (op.operation == LogicOperation::kOr) {
      pending.push_back(op.left);
      pending.push_back(op.right);
    } else if (op.operation == LogicOperation::kSignal &&
               op.signals.size() == 1 && gates.count(op.signals[0].node) &&
               IsBit(netlist, op.signals[0], op.signals[0].node)) {
      actual.insert(op.signals[0].node);
    } else {
      return false;
    }
  }
  return actual == gates;
}

}  // namespace

void BindTessentTapClients(Netlist* netlist, TapRuntimeModel* tap) {
  const auto scope = netlist->nodes.at(tap->instruction_register).scope;
  const auto parent = netlist->scopes.at(scope).parent;
  const std::string origin =
      netlist->nodes.at(tap->instruction_register).origin;
  const bool restored = !tap->controls.empty();
  SerialAssembler assembler(netlist);
  if (!restored) assembler.AddControls(scope, origin, tap);
  size_t remaining = kMaxRoutingBits;
  const auto bind = [&](size_t to, size_t from) {
    auto& port = netlist->nodes.at(to);
    if (restored || port.inputs.count("Source")) {
      CheckHost(ScalarDriver(*netlist, port) == from, port,
                "control source differs from its controller");
    } else {
      Connect(netlist, {to, port.left}, {from, netlist->nodes.at(from).left},
              &remaining);
    }
  };
  const std::map<std::string, std::string> roles = {
      {"CaptureEnPort", "capture"},
      {"ShiftEnPort", "shift"},
      {"UpdateEnPort", "update"}};
  struct Receiver {
    PortIds ports;
    std::map<size_t, size_t> sends;
    std::map<std::string, std::set<size_t>> actions;
  };
  std::map<size_t, Receiver> receivers;
  TapLanes lanes(*netlist);
  for (const auto& [instruction, returned] : tap->scan_returns) {
    const auto& host = lanes.Containing(returned, ScanInterfaceKind::kHost);
    const auto ports = ScalarPorts(*netlist, host);
    const auto client_out = ScalarDriver(*netlist, netlist->nodes.at(returned));
    const auto& client =
        lanes.Containing(client_out, ScanInterfaceKind::kClient);
    CheckHost(ports.count("ScanOutPort") && ports.count("ToSelectPort") &&
                  netlist->scopes.at(client.scope).parent == parent &&
                  netlist->scopes.at(client.scope).broadcast_interfaces.empty(),
              host, "requires a non-broadcast sibling receiver");
    const size_t gate = ports.at("ToSelectPort"),
                 send = ports.at("ScanOutPort");
    CheckHost(ScalarDriver(*netlist, netlist->nodes.at(gate)) ==
                      tap->instruction_selects.at(instruction) &&
                  ScalarDriver(*netlist, netlist->nodes.at(send)) ==
                      tap->scan_input &&
                  !netlist->nodes.at(send).inputs.count("Enable") &&
                  !netlist->nodes.at(client_out).inputs.count("Enable"),
              host,
              "selection and serial send must belong to this instruction");
    auto& receiver = receivers[client_out];
    if (receiver.ports.empty()) {
      receiver.ports = ScalarPorts(*netlist, client);
      for (const auto kind :
           {"ScanInPort", "ScanOutPort", "SelectPort", "CaptureEnPort",
            "ShiftEnPort", "UpdateEnPort", "TCKPort"}) {
        CheckHost(receiver.ports.count(kind), client,
                  "missing client " + std::string(kind));
      }
      CheckFixedClientChain(*netlist, receiver.ports);
    }
    CheckHost(receiver.sends.emplace(gate, send).second, host,
              "repeated instruction select");
    for (const auto& [kind, role] : roles) {
      CheckHost(ports.count("To" + kind), host, "missing host To" + kind);
      const auto id = ports.at("To" + kind);
      CheckHost(restored || !netlist->nodes.at(id).inputs.count("Source"), host,
                "requires unsourced controller actions");
      bind(id, tap->controls.at(role));
      receiver.actions[kind].insert(id);
    }
  }
  if (receivers.empty()) return;
  // A contextual clock connection in the common parent preserves flat ICL
  // scoping, including a chip instanced below a multi-TAP board.
  auto tck = tap->pins.at("tap_scan_clock");
  if (netlist->nodes.at(tck).scope != parent) {
    const auto& interface =
        lanes.Containing(tap->scan_input, ScanInterfaceKind::kClientTap);
    const auto pins = ScalarPorts(*netlist, interface);
    CheckHost(pins.count("TCKPort"), interface, "missing controller clock");
    tck = ScalarDriver(*netlist, netlist->nodes.at(pins.at("TCKPort")));
    CheckHost(netlist->nodes.at(tck).scope == parent, interface,
              "requires a local common parent TCK");
  }
  for (const auto& [output, receiver] : receivers) {
    CheckHostMux(*netlist, receiver.ports.at("ScanInPort"), receiver.sends);
    bind(receiver.ports.at("TCKPort"), tck);
    for (const auto& [kind, actions] : receiver.actions) {
      const auto client = receiver.ports.at(kind);
      const auto& pin = netlist->nodes.at(client);
      if (restored || pin.inputs.count("Source")) {
        CheckHost(actions.count(ScalarDriver(*netlist, pin)), pin,
                  "receiver action comes from a different host or phase");
      } else {
        bind(client, *actions.begin());
      }
    }
    const size_t select = receiver.ports.at("SelectPort");
    std::set<size_t> gates;
    for (const auto& [gate, send] : receiver.sends) gates.insert(gate);
    if (restored || netlist->nodes.at(select).inputs.count("Source")) {
      const auto driver = ScalarDriver(*netlist, netlist->nodes.at(select));
      CheckHost(IsSelectUnion(*netlist, driver, gates),
                netlist->nodes.at(select),
                "receiver select differs from the instruction gates");
    } else {
      const auto driver = gates.size() == 1
                              ? *gates.begin()
                              : assembler.SelectSignal(parent, origin, gates);
      bind(select, driver);
    }
  }
}

namespace {
void BindStateOutputs(const Netlist& netlist, TapRuntimeModel* tap) {
  if (netlist.nodes[tap->ir_select].kind != "ToIRSelectPort") return;
  const auto& scope =
      netlist.scopes.at(netlist.nodes[tap->instruction_register].scope);
  const auto subtype = scope.attributes.find("tessent_instrument_subtype");
  tap->inserted_controller = subtype != scope.attributes.end() &&
                             subtype->second && subtype->second->is_string &&
                             subtype->second->data == "tap_controller";
  for (const auto& [name, id] : scope.members) {
    const auto& port = netlist.nodes[id];
    const auto modifier = port.attributes.find("function_modifier");
    if (modifier == port.attributes.end() || !modifier->second ||
        !modifier->second->is_string || port.inputs.count("Source")) {
      continue;
    }
    const auto& role = modifier->second->data;
    if (role != "tdo_enable_active_high" && role != "tap_fsm_state") continue;
    if (port.kind != "DataOutPort" || port.inputs.count("Enable")) {
      throw std::runtime_error(port.origin + ": invalid TAP status output");
    }
    if (role == "tdo_enable_active_high") {
      const auto target = port.attributes.find("associated_scan_port_list");
      if (tap->tdo_enable || port.Width() != 1 ||
          target == port.attributes.end() || !target->second ||
          !target->second->is_string ||
          !scope.members.count(target->second->data) ||
          scope.members.at(target->second->data) != tap->scan_output) {
        throw std::runtime_error(port.origin +
                                 ": invalid TAP TDO enable association");
      }
      tap->tdo_enable = id;
      continue;
    }
    if (tap->state_output || !port.enumeration || port.Width() != 4) {
      throw std::runtime_error(port.origin + ": invalid TAP state output");
    }
    const auto& encoding = netlist.nodes.at(*port.enumeration).constants;
    std::set<std::string> used;
    // Same order as TapState and the controller transition table.
    for (const auto* state :
         {"test_logic_reset", "run_test_idle", "select_dr", "capture_dr",
          "shift_dr", "exit1_dr", "pause_dr", "exit2_dr", "update_dr",
          "select_ir", "capture_ir", "shift_ir", "exit1_ir", "pause_ir",
          "exit2_ir", "update_ir"}) {
      const auto code = encoding.find(state);
      if (code == encoding.end() || code->second.is_string) {
        throw std::runtime_error(port.origin + ": missing TAP state encoding " +
                                 state);
      }
      auto bits = code->second.Sized(port.Width()).data;
      if (bits.find_first_not_of("01") != std::string::npos ||
          !used.insert(bits).second) {
        throw std::runtime_error(port.origin +
                                 ": ambiguous TAP state encoding");
      }
      tap->state_codes.emplace_back(std::move(bits));
    }
    tap->state_output = id;
  }
}
}  // namespace

TapNetwork ElaborateTapNetwork(Design& design, const std::string& top) {
  const auto& module = design.SelectTop(top);
  const auto links = BindAccessLinks(design, module);
  std::map<std::string, TapDatapathModel> models;
  std::map<std::string, ModuleDefinition> definitions;
  std::map<std::string, std::string> ports;
  static const std::map<std::string, std::string> kKinds = {
      {"tap_scan_in", "ScanInPort"},
      {"tap_scan_out", "ScanOutPort"},
      {"tap_scan_mode", "TMSPort"},
      {"tap_scan_clock", "TCKPort"},
      {"tap_scan_reset", "TRSTPort"}};
  size_t next_model = 0, remaining = kMaxModelBytes;
  for (const auto& link : links) {
    std::string name;
    do {
      name = "IclPatternTapDatapath" + std::to_string(next_model++);
    } while (design.modules().count(name));
    auto model = BuildTapDatapathModel(link, name);
    const auto& definition = model.netlist.scopes[0].definition;
    const auto bytes = definition.document->source().size();
    if (bytes > remaining) {
      throw std::runtime_error(link.origin + ": AccessLink " + link.name +
                               ": aggregate TAP model byte limit exceeded");
    }
    remaining -= bytes;
    definitions.emplace(link.name, definition);
    models.emplace(link.name, std::move(model));
    for (const auto& [role, port] : link.bsdl->ports) {
      const auto inserted = ports.emplace(port, kKinds.at(role));
      if (!inserted.second && inserted.first->second != kKinds.at(role)) {
        throw std::runtime_error(link.origin + ": conflicting TAP roles for " +
                                 port);
      }
    }
  }
  TapNetwork result;
  result.netlist = Elaborate(design, "::" + module.name(), definitions, ports);
  BindTessentTaps(&result.netlist, design.BsdlTaps());
  BindTessentIclTaps(&result.netlist);
  if (!result.netlist.serial_taps.empty() &&
      result.netlist.taps.size() + links.size() !=
          result.netlist.serial_taps.size()) {
    throw std::runtime_error(
        "serial board TAP has a controller outside the bound network");
  }
  for (const auto& [path, controls] : result.netlist.generated_tap_controls) {
    const auto tap = result.netlist.taps.find(path);
    if (tap == result.netlist.taps.end() || tap->second.controls != controls) {
      throw std::runtime_error(
          "flat controller metadata does not match a bound Tessent TAP");
    }
  }
  for (auto& [name, model] : result.netlist.taps) {
    BindStateOutputs(result.netlist, &model);
    result.taps.emplace(name, model);
  }
  if (links.empty()) {
    return result;
  }
  // Check actual selected bits before any generated TAP wiring is installed.
  for (const auto& link : links) {
    for (const auto& instruction : link.instructions) {
      for (const auto& selected : instruction.interfaces) {
        const auto input = SerialPorts(result.netlist, selected).first;
        const auto& node = result.netlist.nodes[input.first];
        const auto source = node.inputs.find("Source");
        const auto offset = node.left >= node.right ? node.left - input.second
                                                    : input.second - node.left;
        if (source != node.inputs.end() && !source->second.empty() &&
            source->second.at(offset).constant != '?') {
          throw std::runtime_error(selected.origin + ": " + node.name +
                                   " already has an InputPort binding");
        }
      }
    }
  }
  SerialAssembler assembler(&result.netlist);
  for (const auto& link : links) {
    auto nodes = Remap(result.netlist, link.name, models.at(link.name));
    TapRuntimeModel model;
    static_cast<TapDatapathNodes&>(model) = nodes;
    try {
      assembler.Add(link, &model);
    } catch (const std::exception& error) {
      throw std::runtime_error(link.origin + ": AccessLink " + link.name +
                               ": " + error.what());
    }
    model.bsdl = *link.bsdl;
    for (const auto& [role, name] : link.bsdl->ports) {
      model.pins.emplace(role, result.netlist.node_ids.at(name));
    }
    result.netlist.taps.emplace(link.name, std::move(model));
    result.taps.emplace(link.name, std::move(nodes));
  }
  assembler.Finalize();
  CheckCombinationalConnections(result.netlist);
  return result;
}
}  // namespace pattern
