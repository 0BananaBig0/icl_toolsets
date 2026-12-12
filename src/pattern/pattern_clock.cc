// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_clock.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "pattern/pattern_flatten.h"
#include "pattern/pattern_values.h"
#include "pdl/pdl_document.h"

namespace pattern {
namespace {
bool ClockPort(const NetlistNode& node) {
  return node.kind == "ClockPort" || node.kind == "ToClockPort";
}
bool ClientClock(const NetlistNode& node) {
  return node.kind == "TCKPort" || node.kind == "ToTCKPort" ||
         node.kind == "ClockMux" || ClockPort(node);
}
bool DirectTckSource(const Netlist& netlist, const NetlistNode& node) {
  const auto source = node.inputs.find("Source");
  if (source == node.inputs.end() || source->second.size() != 1) return false;
  const auto& bit = source->second.front();
  return !bit.inverted && bit.node < netlist.nodes.size() &&
         netlist.nodes[bit.node].kind == "TCKPort";
}
size_t Offset(const NetlistNode& node, int64_t index) {
  return static_cast<size_t>(node.left >= node.right ? node.left - index
                                                     : index - node.left);
}
int64_t Index(const NetlistNode& node, size_t offset) {
  return node.left +
         (node.left <= node.right ? 1 : -1) * static_cast<int64_t>(offset);
}
uint64_t Factor(const NetlistNode& node, const std::string& name) {
  const auto found = node.constants.find(name);
  return found == node.constants.end() ? 1 : found->second.AsInteger();
}
uint64_t Product(uint64_t a, uint64_t b) {
  if (a > std::numeric_limits<uint64_t>::max() / b) {
    throw std::runtime_error("system-clock frequency ratio limit exceeded");
  }
  return a * b;
}
std::pair<std::string, std::string> PeriodWords(const std::string& value) {
  const auto suffix = value.find_last_of("0123456789") + 1;
  const auto number = value.substr(0, suffix), unit = value.substr(suffix);
  if (number.find_first_not_of("0123456789") == std::string::npos) {
    return {number, unit};
  }
  auto digits = number;
  uint64_t exponent = 0;
  const auto e = number.find_first_of("eE");
  if (e != std::string::npos) {
    const auto parsed = std::from_chars(
        number.data() + e + 2, number.data() + number.size(), exponent);
    if (parsed.ec != std::errc{} || exponent > number.size() + 18) {
      return {number, unit};
    }
    digits.resize(e);
  }
  const auto dot = digits.find('.');
  const auto fraction = digits.size() - dot - 1;
  digits.erase(dot, 1);
  const auto zeros = digits.size() - digits.find_last_not_of('0') - 1;
  digits.resize(digits.size() - zeros);
  digits.erase(0, digits.find_first_not_of('0'));
  static constexpr std::array<const char*, 7> kUnits = {"as", "fs", "ps", "ns",
                                                        "us", "ms", "s"};
  auto index = std::find(kUnits.begin(), kUnits.end(), unit) - kUnits.begin();
  const __int128_t power =
      static_cast<__int128_t>(index) * 3 + zeros - fraction - exponent;
  // Tessent 2026.2 needs integer/unit words; finer native values stay exact.
  if (power < 0) return {number, unit};
  while (index && index * 3 > power) --index;
  return {digits + std::string(static_cast<size_t>(power - index * 3), '0'),
          kUnits.at(index)};
}
}  // namespace
const SystemClocks::Definition* SystemClocks::DefinitionAt(
    Bit bit, size_t version) const {
  const auto found = overrides_.find(bit);
  if (found == overrides_.end()) return nullptr;
  const auto& history = found->second;
  const auto next = std::upper_bound(history.begin(), history.end(), version,
                                     [](size_t value, const Definition& entry) {
                                       return value < entry.version;
                                     });
  return next == history.begin() ? nullptr : &*std::prev(next);
}
void SystemClocks::CheckCycle(Bit target, BitReference source) const {
  std::vector<BitReference> pending{source};
  std::set<Bit> visited;
  while (!pending.empty()) {
    const auto bit = pending.back();
    pending.pop_back();
    if (bit.node >= netlist_.nodes.size()) continue;
    const Bit key{bit.node, bit.index};
    if (key == target) throw std::runtime_error("cyclic system-clock override");
    if (!visited.insert(key).second) continue;
    if (const auto* definition = DefinitionAt(key, version_)) {
      pending.push_back(definition->source);
      continue;
    }
    const auto& node = netlist_.nodes[bit.node];
    const size_t offset = Offset(node, bit.index);
    for (const auto* role : {"Source", "DifferentialInvOf"}) {
      const auto input = node.inputs.find(role);
      if (input != node.inputs.end()) {
        pending.push_back(input->second.at(offset));
      }
    }
    for (const auto& choice : node.choices) {
      pending.push_back(choice.source.at(offset));
    }
  }
}
void SystemClocks::Override(const Operation& operation, z3::context& context,
                            Operation* normalized) {
  const auto& args = operation.arguments;
  const bool period = args.size() > 1 && args[1] == "-period";
  if (args.empty() ||
      (period ? args.size() != 3 && args.size() != 4 : args.size() % 2 == 0)) {
    throw std::runtime_error("invalid iClockOverride arguments");
  }
  const auto target = Target(ClockTargetName(args[0]));
  const auto& node = netlist_.nodes[target.first];
  if (node.kind != "ToClockPort") {
    throw std::runtime_error(
        "iClockOverride target requires a ToClockPort bit");
  }
  if (node.properties.count("DifferentialInvOf")) {
    throw std::runtime_error(
        "oscillator/differential clock override is unsupported");
  }
  Definition definition;
  Operation rendered;
  if (normalized) {
    rendered = operation;
    rendered.arguments[0] = Name(target);
  }
  definition.version = version_ + 1;
  definition.multiplier = Factor(node, "FreqMultiplier");
  definition.divider = Factor(node, "FreqDivider");
  const auto source = node.inputs.find("Source");
  if (!period && source != node.inputs.end()) {
    definition.source = source->second.at(Offset(node, target.second));
  }
  std::set<std::string> options;
  const bool restore = args.size() == 1 && node.clock_period;
  if (period || restore) {
    const auto value =
        restore ? std::to_string(node.clock_period->magnitude) +
                      node.clock_period->unit
                : pdl::NormalizeClockPeriod(
                      args[2], args.size() == 4 ? std::make_optional(args[3])
                                                : std::nullopt);
    definition.oscillator = true;
    definition.multiplier = definition.divider = 1;
    if (normalized) {
      const auto words = PeriodWords(value);
      rendered.arguments = {Name(target), "-period", words.first, words.second};
    }
  } else {
    for (size_t i = 1; i < args.size(); i += 2) {
      const auto& option = args[i];
      if (!options.insert(option).second) {
        throw std::runtime_error("duplicate iClockOverride option");
      }
      if (option == "-source") {
        const auto bit = Target(ClockTargetName(args[i + 1]));
        definition.source = {bit.first, bit.second};
        if (normalized) rendered.arguments[i + 1] = Name(bit);
      } else if (option == "-freqMultiplier" || option == "-freqDivider") {
        const auto bits = PdlNumber(context, args[i + 1], 64);
        uint64_t value = 0;
        for (char bit : bits) {
          if (bit == 'x') {
            throw std::runtime_error(
                "clock override factor must be known and positive");
          }
          value = (value << 1) | (bit == '1');
        }
        if (!value) {
          throw std::runtime_error("clock override factor must be positive");
        }
        (option == "-freqMultiplier" ? definition.multiplier
                                     : definition.divider) = value;
      } else {
        throw std::runtime_error("unknown iClockOverride option: " + option);
      }
    }
    // Factor-only updates may leave only an earlier checked oscillator usable.
    if (!node.clock_period && source == node.inputs.end() &&
        !options.count("-source")) {
      throw std::runtime_error("clock override requires a source");
    }
    // Complete overrides already preserve their argument spelling and order.
    if (normalized && options.size() != 3) {
      const auto& reference = definition.source;
      if (reference.node >= netlist_.nodes.size() || reference.inverted ||
          !ClockPort(netlist_.nodes.at(reference.node))) {
        throw std::runtime_error(
            "retained clock override requires a representable clock-port "
            "source; specify -source explicitly");
      }
      rendered.arguments = {Name(target),
                            "-source",
                            Name({reference.node, reference.index}),
                            "-freqMultiplier",
                            std::to_string(definition.multiplier),
                            "-freqDivider",
                            std::to_string(definition.divider)};
    }
  }
  BuildSafety();
  if (unsafe_.count(target)) {
    throw std::runtime_error("clock override target has unsupported fanout: " +
                             Name(target));
  }
  CheckCycle(target, definition.source);
  overrides_[target].push_back(definition);
  version_ = definition.version;
  if (definition.source.node < netlist_.nodes.size()) {
    fanout_[{definition.source.node, definition.source.index}].insert(target);
  }
  if (normalized) *normalized = std::move(rendered);
}
std::string SystemClocks::TargetName(const std::string& target) const {
  return Name(Target(ClockTargetName(target)));
}
void SystemClocks::RetainClockPrograms(
    const std::vector<Operation>& operations) {
  lowered_programs_.clear();
  std::vector<Bit> periods, candidates;
  std::vector<std::pair<Bit, BitReference>> default_sources;
  std::vector<std::pair<Bit, Bit>> changed_sources;
  const auto single_bit_operand = [&](const std::string& text) {
    const auto open = text.find_first_of("[(");
    const auto colon = text.find(':', open);
    if (open != std::string::npos && colon != std::string::npos) {
      if (colon + 1 >= text.size()) {
        throw std::runtime_error("non-single-bit clock operand");
      }
      int64_t left = 0, right = 0;
      const auto a =
          std::from_chars(text.data() + open + 1, text.data() + colon, left);
      const auto b = std::from_chars(text.data() + colon + 1,
                                     text.data() + text.size() - 1, right);
      if (a.ec != std::errc{} || a.ptr != text.data() + colon ||
          b.ec != std::errc{} || b.ptr != text.data() + text.size() - 1 ||
          left != right) {
        throw std::runtime_error("non-single-bit clock operand");
      }
    }
    if (text.find_first_of("[(") == std::string::npos) {
      const auto node = netlist_.node_ids.find(text);
      const auto group = netlist_.port_groups.find(text);
      if ((node != netlist_.node_ids.end() &&
           netlist_.nodes[node->second].left !=
               netlist_.nodes[node->second].right) ||
          (group != netlist_.port_groups.end() &&
           group->second.left != group->second.right)) {
        throw std::runtime_error("non-single-bit clock operand");
      }
    }
  };
  const auto clock_target = [&](const std::string& text) {
    single_bit_operand(text);
    const auto name = ClockTargetName(text);
    if (name != text) single_bit_operand(name);
    return Target(name);
  };
  for (const auto& operation : operations) {
    const auto& args = operation.arguments;
    if (operation.command != "iClockOverride" || args.empty()) continue;
    try {
      const auto target = clock_target(args[0]);
      const auto& node = netlist_.nodes[target.first];
      if (node.kind != "ToClockPort") continue;
      if (args.size() > 1 && args[1] == "-period") {
        periods.push_back(target);
        continue;
      }
      bool explicit_source = false;
      for (size_t i = 1; i + 1 < args.size(); i += 2) {
        if (args[i] != "-source") continue;
        explicit_source = true;
        changed_sources.emplace_back(target, clock_target(args[i + 1]));
      }
      const auto source = node.inputs.find("Source");
      if (!explicit_source && !(node.clock_period && args.size() == 1)) {
        const auto bit = source == node.inputs.end()
                             ? BitReference{}
                             : source->second.at(Offset(node, target.second));
        if (bit.node >= netlist_.nodes.size() || bit.inverted ||
            !ClockPort(netlist_.nodes[bit.node])) {
          default_sources.emplace_back(target, bit);
        }
      }
    } catch (const std::runtime_error&) {
      // The real operation reports invalid operands in source order.
    }
  }
  if (periods.empty() || default_sources.empty()) return;
  BuildSafety();
  std::map<Bit, std::set<Bit>> adjacent;
  const auto connect = [&](Bit a, Bit b) {
    adjacent[a].insert(b);
    adjacent[b].insert(a);
  };
  for (const auto& [source, outputs] : fanout_) {
    for (const auto& output : outputs) connect(source, output);
  }
  for (const auto& [target, source] : changed_sources) connect(target, source);
  const auto closure = [&](const std::vector<Bit>& seeds, const auto& graph) {
    std::set<Bit> reached(seeds.begin(), seeds.end());
    std::vector<Bit> pending(reached.begin(), reached.end());
    for (size_t i = 0; i < pending.size(); ++i) {
      const auto found = graph.find(pending[i]);
      if (found == graph.end()) continue;
      for (const auto& bit : found->second) {
        if (reached.insert(bit).second) pending.push_back(bit);
      }
    }
    return reached;
  };
  std::vector<Bit> roots;
  for (const auto& [source, outputs] : fanout_) {
    const auto& node = netlist_.nodes[source.first];
    if ((node.kind == "ClockPort" && node.scope == 0 &&
         !node.inputs.count("Source") &&
         !node.inputs.count("DifferentialInvOf")) ||
        (node.kind == "ToClockPort" && node.clock_period)) {
      roots.push_back(source);
    }
  }
  const auto viable = closure(roots, fanout_);
  for (const auto& [target, source] : default_sources) {
    if (!netlist_.nodes[target.first].clock_period &&
        viable.count({source.node, source.index})) {
      candidates.push_back(target);
    } else {
      periods.push_back(target);
    }
  }
  const auto sensitive = closure(periods, adjacent);
  candidates.erase(
      std::remove_if(candidates.begin(), candidates.end(),
                     [&](Bit bit) { return sensitive.count(bit); }),
      candidates.end());
  lowered_programs_ = closure(candidates, adjacent);
}
bool SystemClocks::RetainsClockProgram(const std::string& target) const {
  if (lowered_programs_.empty()) return true;
  try {
    return !lowered_programs_.count(Target(ClockTargetName(target)));
  } catch (const std::runtime_error&) {
    return true;
  }
}
void SystemClocks::Invalidate() {
  routes_.clear();
  values_.clear();
}
std::string SystemClocks::ClockTargetName(const std::string& text) const {
  const auto open = text.find_first_of("[(");
  const auto name = text.substr(0, open);
  if (netlist_.node_ids.count(name) || netlist_.port_groups.count(name) ||
      name.size() < 3 || name[0] != 'n' || name.size() % 2 == 0 ||
      name.find_first_not_of("0123456789abcdef", 1) != std::string::npos) {
    return text;
  }
  std::string original;
  original.reserve((name.size() - 1) / 2);
  for (size_t i = 1; i < name.size(); i += 2) {
    unsigned int byte = 0;
    std::from_chars(name.data() + i, name.data() + i + 2, byte, 16);
    original.push_back(static_cast<char>(byte));
  }
  const auto found = netlist_.node_ids.find(original);
  if (found == netlist_.node_ids.end() ||
      !ClockPort(netlist_.nodes.at(found->second))) {
    return text;
  }
  if (!flat_origins_.has_value()) {
    flat_origins_ = false;
    if (!netlist_.scopes.empty() && netlist_.scopes[0].definition.ast) {
      for (const auto* item : netlist_.scopes[0].definition.ast->body()) {
        const auto* attribute = dynamic_cast<const icl::AstStatement*>(item);
        if (attribute &&
            attribute->named_kind() == icl::NamedKind::kAttribute &&
            attribute->name() == kFlatOriginAttribute) {
          flat_origins_ = true;
          break;
        }
      }
    }
  }
  if (!*flat_origins_) return text;
  if (open == std::string::npos) return original;
  const auto& node = netlist_.nodes[found->second];
  const auto mapped = node.BaseName() + text.substr(open);
  if (node.BaseName() != original) {
    const auto target = ResolvePdlTarget(netlist_, mapped);
    if (std::any_of(
            target.bits.begin(), target.bits.end(),
            [&](const auto& bit) { return bit.node != found->second; })) {
      throw std::runtime_error("clock index outside flattened port function " +
                               original);
    }
  }
  return mapped;
}
SystemClocks::Bit SystemClocks::Target(const std::string& name) const {
  const auto target = ResolvePdlTarget(netlist_, name);
  if (target.bits.size() != 1 || target.declaration >= netlist_.nodes.size() ||
      !ClockPort(netlist_.nodes.at(target.declaration))) {
    throw std::runtime_error(
        "system-clock target requires one ClockPort or "
        "ToClockPort bit");
  }
  return {target.bits[0].node, target.bits[0].index};
}
std::string SystemClocks::Name(Bit bit) const {
  const auto& node = netlist_.nodes.at(bit.first);
  return node.BaseName() +
         (node.indexed ? "(" + std::to_string(bit.second) + ")" : "");
}
BitReference SystemClocks::Source(Bit bit, const ScanScheduler& scheduler,
                                  size_t version) {
  if (const auto* definition = DefinitionAt(bit, version)) {
    return definition->source;
  }
  const auto& node = netlist_.nodes.at(bit.first);
  const size_t offset = Offset(node, bit.second);
  const auto differential = node.inputs.find("DifferentialInvOf");
  if (differential != node.inputs.end()) {
    auto source = differential->second.at(offset);
    source.inverted = !source.inverted;
    return source;
  }
  if (node.kind == "ClockMux") {
    std::string selected;
    for (const auto& signal : node.inputs.at("SelectedBy")) {
      char value = signal.constant;
      if (signal.node < netlist_.nodes.size()) {
        auto found = values_.find(signal.node);
        if (found == values_.end()) {
          found =
              values_
                  .emplace(signal.node,
                           scheduler.Value(netlist_.nodes[signal.node].name))
                  .first;
        }
        value =
            found->second.at(Offset(netlist_.nodes[signal.node], signal.index));
      }
      if (value != '0' && value != '1') {
        throw std::runtime_error(node.origin +
                                 ": unknown clock selector: " + node.name);
      }
      selected += signal.inverted ? (value == '0' ? '1' : '0') : value;
    }
    for (const auto& choice : node.choices) {
      for (const auto& code : choice.codes) {
        bool match = true;
        for (size_t i = 0; i < selected.size(); ++i) {
          if (code.data[i] != 'x' && code.data[i] != selected[i]) match = false;
        }
        if (match) return choice.source.at(offset);
      }
    }
    throw std::runtime_error(node.origin +
                             ": uncovered clock selector: " + node.name);
  }
  const auto source = node.inputs.find("Source");
  if ((!ClockPort(node) && node.model != ModelKind::kAlias) ||
      source == node.inputs.end()) {
    throw std::runtime_error(
        node.origin + ": no supported system-clock source: " + node.name);
  }
  return source->second.at(offset);
}
SystemClocks::Route SystemClocks::Resolve(Bit bit,
                                          const ScanScheduler& scheduler,
                                          size_t version) {
  // shortcut: one cached version; expand if 4096-stage/1024-wait runs exceed
  // 45s.
  if (cache_version_ != version) {
    routes_.clear();
    cache_version_ = version;
  }
  struct Frame {
    Bit bit;
    std::vector<BitReference> sources;
  };
  std::vector<Frame> pending;
  std::set<Bit> active;
  const auto push = [&](Bit next) {
    if (routes_.count(next)) return;
    if (!active.insert(next).second) {
      throw std::runtime_error("cyclic system-clock path");
    }
    const auto& node = netlist_.nodes.at(next.first);
    const auto* definition =
        node.kind == "ToClockPort" ? DefinitionAt(next, version) : nullptr;
    if ((node.kind == "ClockPort" && node.scope == 0 &&
         !node.inputs.count("Source") &&
         !node.inputs.count("DifferentialInvOf")) ||
        (node.kind == "ToClockPort" &&
         (definition ? definition->oscillator
                     : node.clock_period.has_value()))) {
      Route route;
      route.root = route.phase_origin = next;
      routes_.emplace(next, route);
      active.erase(next);
      return;
    }
    Frame frame{next, {Source(next, scheduler, version)}};
    if (node.kind == "ClockPort" && node.inputs.count("DifferentialInvOf") &&
        node.inputs.count("Source")) {
      frame.sources.push_back(
          node.inputs.at("Source").at(Offset(node, next.second)));
    }
    pending.push_back(std::move(frame));
  };
  push(bit);
  while (!pending.empty()) {
    const auto& frame = pending.back();
    const auto current = frame.bit;
    const auto& node = netlist_.nodes.at(current.first);
    bool ready = true;
    for (const auto& source : frame.sources) {
      if (source.node >= netlist_.nodes.size()) {
        throw std::runtime_error(node.origin + ": inactive system-clock path");
      }
      const Bit dependency{source.node, source.index};
      if (!routes_.count(dependency)) {
        push(dependency);
        ready = false;
        break;
      }
    }
    if (!ready) continue;
    const auto& source = frame.sources.front();
    auto route = routes_.at({source.node, source.index});
    route.inverted = route.inverted != source.inverted;
    if (frame.sources.size() == 2) {
      const auto& actual = frame.sources.back();
      const auto& binding = routes_.at({actual.node, actual.index});
      if (route.root != binding.root ||
          route.multiplier != binding.multiplier ||
          route.divider != binding.divider ||
          route.phase_origin != binding.phase_origin ||
          route.inverted != (binding.inverted != actual.inverted)) {
        throw std::runtime_error(node.origin +
                                 ": bound differential clock inputs are not "
                                 "provably complementary: " +
                                 node.name);
      }
    }
    const auto* definition = DefinitionAt(current, version);
    uint64_t multiplier =
        definition ? definition->multiplier : Factor(node, "FreqMultiplier");
    uint64_t divider =
        definition ? definition->divider : Factor(node, "FreqDivider");
    const auto common = std::gcd(multiplier, divider);
    multiplier /= common;
    divider /= common;
    const auto a = std::gcd(multiplier, route.divider);
    const auto b = std::gcd(divider, route.multiplier);
    route.multiplier = Product(route.multiplier / b, multiplier / a);
    route.divider = Product(route.divider / a, divider / b);
    if (multiplier != divider) {
      // Frequency conversion alone establishes no phase relation to its input.
      route.phase_origin = current;
      route.inverted = false;
    }
    routes_.emplace(current, route);
    active.erase(current);
    pending.pop_back();
  }
  return routes_.at(bit);
}
void SystemClocks::BuildSafety() {
  if (safety_ready_) return;
  std::map<Bit, std::vector<Bit>> upstream;
  const auto mark = [&](const BitReference& bit) {
    if (bit.node < netlist_.nodes.size()) unsafe_.emplace(bit.node, bit.index);
  };
  for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
    const auto& node = netlist_.nodes[id];
    const auto edges = [&](const std::vector<BitReference>& bits, bool routing,
                           bool tck_port = false) {
      for (size_t i = 0; i < bits.size(); ++i) {
        const auto& source = bits[i];
        if (source.node >= netlist_.nodes.size()) continue;
        // Standalone clients replay forwarded edges, including inverted clocks
        // and mux gates. A clock used as data or as a selector is still unsafe.
        const auto& driver = netlist_.nodes[source.node];
        if (!tck_port &&
            (netlist_.taps.empty()
                 ? ClientClock(driver) && !(routing && ClientClock(node))
                 : driver.kind == "TCKPort")) {
          tck_data_fanout_ = true;
        }
        if (routing) {
          const Bit destination{id, Index(node, i)};
          upstream[destination].emplace_back(source.node, source.index);
          fanout_[{source.node, source.index}].insert(destination);
        }
        if (!routing) mark(source);
      }
    };
    for (const auto& [role, bits] : node.inputs) {
      edges(bits,
            (role == "Source" || role == "DifferentialInvOf") &&
                (ClockPort(node) || node.model == ModelKind::kAlias),
            role == "Source" &&
                (node.kind == "TCKPort" ||
                 (netlist_.taps.empty() && node.kind == "ToTCKPort")));
    }
    for (const auto& choice : node.choices) {
      edges(choice.source, node.kind == "ClockMux");
    }
    for (const auto& instruction : node.logic) {
      edges(instruction.signals, false);
    }
    for (const auto& source : node.one_hot_sources) edges(source.bits, false);
    if (node.reset) edges({*node.reset}, false);
    if (node.scan_interface) {
      edges(node.scan_interface->ports, false, true);
      for (const auto& chain : node.scan_interface->chains) {
        edges(chain.ports, false, true);
      }
    }
  }
  std::vector<Bit> pending(unsafe_.begin(), unsafe_.end());
  for (size_t next = 0; next < pending.size(); ++next) {
    const auto found = upstream.find(pending[next]);
    if (found == upstream.end()) continue;
    for (const auto& source : found->second) {
      if (unsafe_.insert(source).second) pending.push_back(source);
    }
  }
  safety_ready_ = true;
}
uint64_t ElapsedWaitCycles(const std::string& duration, uint64_t period,
                           const char* mode) {
  static constexpr std::array<std::string_view, 7> kUnits = {
      "as", "fs", "ps", "ns", "us", "ms", "s"};
  const auto unit_at = duration.find_first_not_of("0123456789.e-");
  const auto unit = std::string_view(duration).substr(unit_at);
  const auto scale =
      std::find(kUnits.begin(), kUnits.end(), unit) - kUnits.begin();
  const auto exponent_at = duration.find('e');
  auto digits = duration.substr(0, std::min(exponent_at, unit_at));
  const auto dot = digits.find('.');
  const auto integer_digits = std::min(dot, digits.size());
  if (dot != std::string::npos) digits.erase(dot, 1);
  const auto first = digits.find_first_not_of('0');
  if (first == std::string::npos) return 0;
  size_t exponent = 0;
  if (exponent_at != std::string::npos) {
    const auto parsed = std::from_chars(duration.data() + exponent_at + 2,
                                        duration.data() + unit_at, exponent);
    if (parsed.ec == std::errc::result_out_of_range) return 1;
  }
  // Move the decimal point to nanoseconds without losing sub-nanosecond
  // precision at a cycle boundary.
  const __int128_t places = static_cast<__int128_t>(integer_digits) - first +
                            3 * (scale - 3) - exponent;
  if (places <= 0) return 1;
  const auto overflow = [mode] {
    return std::runtime_error(std::string(mode) +
                              " wait cycle count exceeds 64 bits");
  };
  if (places > 39) throw overflow();
  const auto limit =
      static_cast<__uint128_t>(period) * std::numeric_limits<uint64_t>::max();
  __uint128_t whole = 0;
  const auto count = static_cast<size_t>(places);
  for (size_t i = 0; i < count; ++i) {
    const auto digit = i < digits.size() - first ? digits[first + i] - '0' : 0;
    if (whole > (limit - digit) / 10) throw overflow();
    whole = whole * 10 + digit;
  }
  const bool fractional = digits.find_last_not_of('0') - first >= count;
  if (whole == limit && fractional) throw overflow();
  return static_cast<uint64_t>(whole / period) + (whole % period || fractional);
}
static uint64_t RoundTimedTckWait(uint64_t minimum_ns,
                                  const TapClockTimings& timing) {
  if (!minimum_ns) return 0;
  const auto limit = std::numeric_limits<uint64_t>::max();
  uint64_t shared_period = 1;
  for (const auto& [clock, profile] : timing) {
    const auto factor = profile[0] / std::gcd(shared_period, profile[0]);
    if (factor > limit / shared_period) {
      throw std::runtime_error(
          "active TCK shared cycle period exceeds 64 bits");
    }
    shared_period *= factor;
  }
  const auto frames =
      minimum_ns / shared_period + (minimum_ns % shared_period != 0);
  if (frames > limit / shared_period) {
    throw std::runtime_error("active TCK rounded elapsed wait exceeds 64 bits");
  }
  return frames * shared_period;
}
void SystemClocks::CheckElapsedSafety(
    const std::map<size_t, std::string>& preserved) {
  const bool tap_wait = !netlist_.taps.empty();
  if (!time_ready_) {
    bool has_data_register = false;
    bool unsupported = false;
    for (const auto& node : netlist_.nodes) {
      if (node.model == ModelKind::kRegister) {
        has_data_register |= node.kind == "DataRegister";
        // A wait issues no register access that could invoke a PDL callback.
        unsupported |= tap_wait ? node.kind != "ScanRegister"
                                : node.kind != "DataRegister";
      }
      unsupported |= (!tap_wait && node.model == ModelKind::kInterface) ||
                     node.model == ModelKind::kAccessLink;
    }
    if (unsupported) {
      throw std::runtime_error(
          "iRunLoop -time requires absolute period models and clock-event "
          "support for stateful or opaque hardware");
    }
    // DataRegister updates through the scan path require a ScanRegister event.
    BuildSafety();
    if (tap_wait && tck_data_fanout_) {
      throw std::runtime_error(
          "absolute-time wait observes the free TCK level");
    }
    for (const auto& bit : unsafe_) {
      const auto& node = netlist_.nodes.at(bit.first);
      if (ClockPort(node) || (!tap_wait && node.kind == "TCKPort")) {
        throw std::runtime_error(
            "absolute-time wait has unsupported clock fanout: " + Name(bit));
      }
    }
    if (has_data_register) {
      for (const auto& [bit, outputs] : fanout_) {
        if (netlist_.nodes.at(bit.first).kind == "TCKPort") {
          throw std::runtime_error(
              "absolute-time wait has unsupported test-clock forwarding: " +
              Name(bit));
        }
      }
    }
    for (const auto& node : netlist_.nodes) {
      if (tap_wait && node.kind == "TCKPort" &&
          DirectTckSource(netlist_, node)) {
        continue;
      }
      if (node.kind == "ToTCKPort" ||
          (node.kind == "TCKPort" && node.inputs.count("Source"))) {
        throw std::runtime_error(
            "absolute-time wait has unsupported test-clock forwarding: " +
            node.name);
      }
    }
    time_ready_ = true;
  }
  for (const auto& [id, value] : preserved) {
    const auto& node = netlist_.nodes.at(id);
    if (!ClockPort(node) && node.kind != "TCKPort") continue;
    const auto bit = value.find_first_of("01");
    if (bit != std::string::npos) {
      throw std::runtime_error(
          "absolute-time wait conflicts with held clock: " +
          Name({id, Index(node, bit)}));
    }
  }
}
void SystemClocks::CheckStandaloneTck() {
  size_t clocks = 0;
  bool bound = false;
  for (const auto& node : netlist_.nodes) {
    if (node.model == ModelKind::kAccessLink ||
        (node.model == ModelKind::kRegister && node.kind != "ScanRegister" &&
         node.kind != "DataRegister")) {
      throw std::runtime_error("unsupported standalone active TCK storage");
    }
    if (ClientClock(node)) {
      // Count only root pulses. Every other clock must be a scalar
      // combinational function of that pulse or a fixed level.
      const auto forwarded = [&](const std::vector<BitReference>& bits) {
        if (bits.size() != 1) return false;
        const auto& bit = bits.front();
        return bit.node < netlist_.nodes.size()
                   ? ClientClock(netlist_.nodes[bit.node])
                   : bit.virtual_signal == VirtualSignal::kNone &&
                         (bit.constant == '0' || bit.constant == '1');
      };
      bool valid = node.Width() == 1 && !node.clock_period &&
                   Factor(node, "FreqMultiplier") == 1 &&
                   Factor(node, "FreqDivider") == 1;
      if (node.kind == "TCKPort" && node.scope == 0) {
        ++clocks;
        valid = valid && node.inputs.empty();
      } else if (node.kind == "ClockMux") {
        for (const auto& choice : node.choices) {
          valid = valid && forwarded(choice.source);
        }
      } else {
        const auto source = node.inputs.find("Source");
        valid = valid && node.inputs.size() == 1 &&
                source != node.inputs.end() && forwarded(source->second);
      }
      if (!valid) {
        throw std::runtime_error(
            "standalone active TCK requires scalar client clock forwarding "
            "without extra clock sources or frequency changes");
      }
    }
    if (node.scope == 0 && node.scan_interface &&
        node.scan_interface->kind == ScanInterfaceKind::kClient) {
      for (const auto& pin : node.scan_interface->ports) {
        if (!pin.inverted && pin.node < netlist_.nodes.size() &&
            netlist_.nodes[pin.node].scope == 0 &&
            netlist_.nodes[pin.node].kind == "TCKPort") {
          bound = true;
        }
      }
    }
  }
  if (clocks != 1 || !bound) {
    throw std::runtime_error(
        "standalone active TCK requires one bound root client TCK");
  }
  BuildSafety();
  if (tck_data_fanout_) {
    throw std::runtime_error("absolute-time wait observes the free TCK level");
  }
}
void SystemClocks::CheckTimeWait(const std::map<size_t, std::string>& preserved,
                                 const ScanScheduler* scheduler) {
  if (!netlist_.taps.empty() && !scheduler) {
    throw std::runtime_error("absolute-time wait requires modeled TAP state");
  }
  CheckElapsedSafety(preserved);
  if (!netlist_.taps.empty()) scheduler->CheckStationaryTap(preserved);
}
std::optional<uint64_t> SystemClocks::WaitActiveTck(
    const std::string& duration, const ActiveTckTiming& timing,
    ScanScheduler& scheduler, const std::map<size_t, std::string>& preserved,
    bool physical, std::vector<TapVector>* vectors) {
  const bool capture_coupled =
      scheduler.CheckActiveTckWait(!timing.timeplates.empty());
  CheckElapsedSafety(preserved);
  if (timing.unequal_periods || capture_coupled) {
    const auto minimum = ElapsedWaitCycles(duration, 1, "active TCK");
    const auto ns = RoundTimedTckWait(minimum, timing.timeplates);
    scheduler.TimedIdle(ns, timing.timeplates, preserved, physical, vectors);
    return std::nullopt;
  }
  const auto cycles = ElapsedWaitCycles(duration, timing.period, "active TCK");
  TapVector vector;
  scheduler.Idle(cycles, preserved, physical, vectors ? &vector : nullptr);
  if (vectors && cycles) vectors->push_back(std::move(vector));
  return cycles;
}
std::string SystemClocks::Check(const std::string& target,
                                const ScanScheduler& scheduler, bool physical) {
  if (physical) scheduler.CheckPhysicalWait();
  const auto bit = Target(ClockTargetName(target));
  const auto route = Resolve(bit, scheduler, version_);
  if (physical && (netlist_.nodes.at(route.root.first).kind != "ClockPort" ||
                   route.inverted || route.phase_origin != route.root ||
                   route.multiplier != 1 || route.divider != 1)) {
    throw std::runtime_error(
        "physical PDL iClock requires a phase-preserving unit ClockPort "
        "route: " +
        target);
  }
  BuildSafety();
  if (unsafe_.count(route.root)) {
    throw std::runtime_error("system-clock root has unsupported fanout: " +
                             Name(route.root));
  }
  checked_[bit] = {route, version_, physical};
  return Name(route.root);
}
std::pair<std::string, uint64_t> SystemClocks::Wait(
    const std::string& target, uint64_t cycles, const ScanScheduler& scheduler,
    const std::map<size_t, std::string>& preserved) {
  const auto bit = Target(ClockTargetName(target));
  const auto checked = checked_.find(bit);
  if (checked == checked_.end()) {
    throw std::runtime_error("system-clock wait requires prior iClock");
  }
  const auto route = Resolve(bit, scheduler, checked->second.version);
  const auto& previous = checked->second.route;
  if (route.root != previous.root || route.multiplier != previous.multiplier ||
      route.divider != previous.divider) {
    throw std::runtime_error(
        "system-clock source or ratio changed since iClock; repeat iClock");
  }
  if (checked->second.physical &&
      (route.phase_origin != previous.phase_origin ||
       route.inverted != previous.inverted)) {
    throw std::runtime_error(
        "system-clock route phase changed since iClock; repeat iClock");
  }
  if (cycles) {
    std::set<Bit> held;
    for (const auto& [id, value] : preserved) {
      const auto& node = netlist_.nodes.at(id);
      if (!ClockPort(node)) continue;
      for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '0' || value[i] == '1') {
          held.emplace(id, Index(node, i));
        }
      }
    }
    if (!held.empty()) {
      std::vector<Bit> pending{route.root};
      std::set<Bit> visited{route.root};
      for (size_t next = 0; next < pending.size(); ++next) {
        const auto current = pending[next];
        if (held.count(current) &&
            Resolve(current, scheduler, version_).root == route.root) {
          throw std::runtime_error(
              "system-clock wait conflicts with held clock: " + Name(current));
        }
        const auto found = fanout_.find(current);
        if (found == fanout_.end()) continue;
        for (const auto& output : found->second) {
          if (visited.insert(output).second) pending.push_back(output);
        }
      }
    }
  }
  const __uint128_t product = static_cast<__uint128_t>(cycles) * route.divider;
  const auto count =
      product / route.multiplier + (product % route.multiplier != 0);
  if (count > std::numeric_limits<uint64_t>::max()) {
    throw std::runtime_error("system-clock cycle count limit exceeded");
  }
  return {Name(route.root), static_cast<uint64_t>(count)};
}
}  // namespace pattern
