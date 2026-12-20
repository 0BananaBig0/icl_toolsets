// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
// Test-only bridge. The production frontend owns ICL, BSDL and scheduling.
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

#include "pattern/pattern_address.h"
#include "pattern/pattern_scheduler.h"
#include "pattern/pattern_state.h"
#include "pattern/pattern_tap.h"
#include "utility/json.h"

namespace {
using icl::Json;
using pattern::Netlist;
using pattern::NetlistNode;
using pattern::ScanStep;
using Loads = std::map<std::string, std::set<std::string>>;

const Json& Field(const Json& obj, const char* key) {
  auto value = obj.Find(key);
  if (!value) throw std::runtime_error(std::string("missing ") + key);
  return *value;
}
std::string Read(const std::string& path) {
  std::ifstream file(path);
  if (!file) throw std::runtime_error("cannot open " + path);
  return {std::istreambuf_iterator<char>(file), {}};
}

Json Port(const Netlist& net, const NetlistNode& n) {
  Json::Elements sources;
  if ((n.kind == "ToTMSPort" || n.kind == "ClockPort" || n.kind == "TMSPort") &&
      n.inputs.count("Source")) {
    for (const auto& bit : n.inputs.at("Source")) {
      if (bit.node >= net.nodes.size() || bit.inverted) {
        sources.push_back(Json::Null());
      } else {
        const auto& source = net.nodes[bit.node];
        sources.push_back(Json::Array(
            {Json::String(source.BaseName()), Json::Int(bit.index)}));
      }
    }
  }
  return Json::Object({{"name", Json::String(n.BaseName())},
                       {"kind", Json::String(n.kind)},
                       {"input", Json::Bool(pattern::IsInputPort(n.kind))},
                       {"left", Json::Int(n.left)},
                       {"right", Json::Int(n.right)},
                       {"low", Json::Bool(n.active_low)},
                       {"authored", Json::Bool(n.ast != nullptr)},
                       {"source", Json::Array(std::move(sources))},
                       {"origin", Json::String(n.origin)}});
}

// Trace only a complete scalar route from SO to SI. Cross-check the actual
// scheduler lane and evaluate selectors BEFORE changing update storage.
Json Route(const Netlist& net, const ScanStep& step,
           const pattern::NetworkState& state) {
  Json::Members route;
  std::set<size_t> seen;
  size_t registers = 0;
  auto bit = net.ResolveSignal(step.output).at(0);
  while (bit.node < net.nodes.size() && seen.insert(bit.node).second) {
    const auto& n = net.nodes[bit.node];
    if (n.name == step.input && registers == step.loads.size())
      return Json::Object(std::move(route));
    if (n.kind == "ScanRegister" && bit.index == n.right &&
        step.loads.count(n.name)) {
      ++registers;
      bit = n.inputs.at("ScanInSource").at(0);
    } else if (n.Width() == 1 && n.kind == "ScanMux") {
      const auto selector = state.ReadBits(n.inputs.at("SelectedBy"));
      if (selector.find_first_not_of("01") != std::string::npos) break;
      size_t i = 0;
      for (; i < n.choices.size(); ++i) {
        if (pattern::MuxChoicesCoverSelector(&n.choices[i], 1, selector)) break;
      }
      if (i == n.choices.size()) break;
      if (n.ast && !net.taps.count(net.scopes[n.scope].path))
        route.emplace_back(n.name, Json::Int(i));
      bit = n.choices[i].source.at(0);
    } else if (n.Width() == 1 && n.inputs.count("Source")) {
      bit = n.inputs.at("Source").at(0);
    } else
      break;
  }
  throw std::runtime_error("unsupported scalar route from " + step.output);
}

Json Probe(const Netlist& net, const Loads& allowed, const std::string& name,
           const std::string& value, bool budget) {
  Json::Members probe = {{"target", Json::String(name)},
                         {"bits", Json::String(value)}};
  try {
    if (!budget) throw std::runtime_error("budget exhausted");
    const auto& target = net.NodeAt(name);
    if (target.read_callback || target.write_callback)
      throw std::runtime_error("unsupported callback");
    pattern::ScanScheduler scheduler(net);
    scheduler.Reset();
    pattern::NetworkState state(net);
    if (net.taps.size() > 1)
      throw std::runtime_error("unsupported multiple TAP route");
    for (const auto& [reg, unused] : allowed) {
      const auto bits = scheduler.Value(reg);
      state.SetRegister(net.node_ids.at(reg), bits, bits);
    }
    const std::string write = "iWrite " + name + " 0b" + value + "\niApply\n";
    std::string pdl =
        "iProcsForModule " + net.top_module + "\niReset\n" + write;
    Json::Elements steps;
    for (int apply = 0; apply < 2; ++apply) {
      std::vector<pattern::Operation> commands;
      if (apply) {
        const auto capture = target.inputs.find("CaptureSource");
        if (capture == target.inputs.end() ||
            capture->second != net.ResolveSignal(name))
          break;
        commands.push_back({"iRead", {name, "0b" + value}, "probe", {}});
        pdl += "iRead " + name + " 0b" + value + "\n" + write;
      }
      commands.push_back({"iWrite", {name, "0b" + value}, "probe", {}});
      for (const auto& step : scheduler.Apply(commands)) {
        if (step.serial.empty() || !step.lanes.empty() ||
            step.writes != step.loads ||
            step.serial.size() != step.serial_expected.size() ||
            step.serial.find_first_not_of("01") != std::string::npos)
          throw std::runtime_error("unsupported non-scalar or primary step");
        Json::Members loads;
        for (const auto& [reg, bits] : step.loads) {
          if (!allowed.count(reg) || !allowed.at(reg).count(bits))
            throw std::runtime_error("blocked load " + reg + "=" + bits);
          loads.emplace_back(reg, Json::String(bits));
        }
        for (const auto& [tap_name, tap] : net.taps)
          state.SetTapOutput(tap.ir_select, step.instruction ? '1' : '0');
        auto route = Route(net, step, state);
        steps.push_back(Json::Object(
            {{"apply", Json::Int(apply)},
             {"phase", Json::String(net.taps.empty()
                                        ? "scan"
                                        : (step.instruction ? "ir" : "dr"))},
             {"input", Json::String(step.input)},
             {"output", Json::String(step.output)},
             {"si", Json::String(step.serial)},
             {"so", Json::String(step.serial_expected)},
             {"loads", Json::Object(std::move(loads))},
             {"route", std::move(route)}}));
        for (const auto& [reg, bits] : step.loads)
          state.SetRegister(net.node_ids.at(reg), bits, bits);
      }
      if (scheduler.Value(name) != value)
        throw std::runtime_error("blocked update " + name);
    }
    probe.emplace_back("steps", Json::Array(std::move(steps)));
    probe.emplace_back("pdl", Json::String(pdl));
  } catch (const std::exception& e) {
    probe.emplace_back("reason", Json::String(e.what()));
  }
  return Json::Object(std::move(probe));
}

Json Model(const Json& request) {
  pattern::Design design;
  design.strict_ieee = Field(request, "strict").bool_value();
  for (const auto& path : Field(request, "icl").elements())
    design.AddIcl(path.string_value(), Read(path.string_value()));
  for (const auto& entry : Field(request, "bsdl").elements()) {
    const auto path = Field(entry, "path").string_value();
    design.AddBsdl(path, Read(path), Field(entry, "entity").string_value());
  }
  const auto top =
      design.SelectTop(Field(request, "top").string_value()).name();
  const auto network = pattern::ElaborateTapNetwork(design, "::" + top);
  const auto& net = network.netlist;
  if (design.strict_ieee) {
    pattern::CheckIeeeBindings(net);
    pattern::CheckIeeeAddressBindings(net);
  }
  Json::Members links, registers, widths, muxes, opaque, scopes;
  for (const auto& [name, unused] : network.taps) {
    Json::Members pins;
    for (const auto& [role, id] : net.taps.at(name).pins)
      pins.emplace_back(role, Json::String(net.nodes.at(id).name));
    links.emplace_back(name, Json::Object(std::move(pins)));
  }
  std::vector<Json::Elements> ports(net.scopes.size());
  std::map<size_t, std::string> interfaces;
  std::map<std::string, size_t> lengths;
  for (const auto& node : net.nodes) {
    if (!node.scan_interface) continue;
    const auto& iface = *node.scan_interface;
    for (const auto& bit : iface.ports) {
      const auto& port = net.nodes.at(bit.node);
      if (port.kind != "ScanOutPort" || port.inputs.count("Source")) continue;
      interfaces.emplace(bit.node, node.name);
      auto& length = lengths[node.name];
      if (iface.default_load && iface.default_load->sized &&
          iface.chains.empty())
        length = iface.default_load->data.size();
    }
  }
  for (const auto& n : net.nodes) {
    if (n.kind == "ScanRegister")
      widths.emplace_back(n.name, Json::Int(n.Width()));
    if (network.taps.count(net.scopes[n.scope].path)) continue;
    if (n.model == pattern::ModelKind::kPort)
      ports[n.scope].push_back(Port(net, n));
    if (n.kind == "ScanRegister")
      registers.emplace_back(
          n.name, Json::String(n.constants.count("ResetValue")
                                   ? n.constants.at("ResetValue").data
                                   : ""));
    if (n.kind == "ScanMux" && n.ast)
      muxes.emplace_back(n.name, Json::Int(n.choices.size()));
    if (n.kind == "ScanOutPort" && !n.inputs.count("Source") &&
        !interfaces.count(net.node_ids.at(n.name)))
      lengths[n.name] = 0;
  }
  for (const auto& [name, width] : lengths)
    opaque.emplace_back(name, Json::Int(width));
  for (size_t i = 0; i < ports.size(); ++i) {
    const auto& path = net.scopes[i].path;
    if (!network.taps.count(path))
      scopes.emplace_back(path, Json::Array(std::move(ports[i])));
  }
  Json::Elements probes;
  Loads allowed;
  const auto& loads = Field(request, "loads").elements();
  for (const auto& item : loads) {
    const auto name = Field(item, "name").string_value(),
               bits = Field(item, "bits").string_value();
    const auto& node = net.NodeAt(name);
    if (node.kind != "ScanRegister" || node.Width() != bits.size() ||
        bits.find_first_not_of("01") != std::string::npos ||
        !allowed[name].insert(bits).second)
      throw std::runtime_error("invalid or duplicate load for " + name);
  }
  auto remaining = Field(request, "budget").int_value();
  for (const auto& item : loads)
    probes.push_back(Probe(net, allowed, Field(item, "name").string_value(),
                           Field(item, "bits").string_value(),
                           remaining-- > 0));
  return Json::Object({{"scopes", Json::Object(std::move(scopes))},
                       {"links", Json::Object(std::move(links))},
                       {"registers", Json::Object(std::move(registers))},
                       {"widths", Json::Object(std::move(widths))},
                       {"muxes", Json::Object(std::move(muxes))},
                       {"opaque", Json::Object(std::move(opaque))},
                       {"probes", Json::Array(std::move(probes))}});
}
}  // namespace
int main() {
  try {
    Json request;
    std::string error;
    if (!Json::Parse({std::istreambuf_iterator<char>(std::cin), {}}, &request,
                     &error))
      throw std::runtime_error(error);
    std::cout << Model(request).Serialize() << '\n';
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 2;
  }
}
