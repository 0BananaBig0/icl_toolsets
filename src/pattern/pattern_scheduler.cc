// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_scheduler.h"

#include <algorithm>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iterator>
#include <new>
#include <optional>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "pattern/pattern_data.h"
#include "pattern/pattern_opaque.h"
#include "pattern/pattern_state.h"
#include "pattern/pattern_symbolic.h"
#include "pattern/pattern_tap_execution.h"
#include "pattern/pattern_values.h"
#include "utility/strong_components.h"

namespace pattern {
namespace {
constexpr size_t kMissing = std::numeric_limits<size_t>::max();
constexpr size_t kMaxSteps = 32;
constexpr unsigned kMaxPrerequisiteWrites = 16;
const std::string kOpaqueScanNote = "modeled opaque child stable scan ";
using Values = std::map<size_t, SymbolicValue>;
using Key = std::pair<size_t, int64_t>;

void MinimizeBits(z3::optimize* solver, const z3::expr& bits) {
  // Bound soft-constraint weights while preserving unsigned objective order.
  for (unsigned high = bits.get_sort().bv_size(); high;) {
    const unsigned low = high > 32 ? high - 32 : 0;
    solver->minimize(bits.extract(high - 1, low));
    high = low;
  }
}

z3::expr ConditionalDeviation(const z3::expr& enabled,
                              const z3::expr& difference) {
  auto delta = difference.simplify();
  auto& context = delta.ctx();
  if (delta.is_numeral()) {
    // A fixed difference has only zero versus nonzero cost to rank.
    const auto zero = context.bv_val(0, delta.get_sort().bv_size());
    delta = context.bv_val((delta == zero).simplify().is_true() ? 0 : 1, 1);
  }
  return z3::ite(enabled, delta, context.bv_val(0, delta.get_sort().bv_size()));
}

void MinimizeBits(z3::optimize* solver, const std::vector<z3::expr>& values) {
  // Packing adjacent unsigned objectives preserves their lexicographic order.
  std::optional<z3::expr> packed;
  unsigned used = 0;
  const auto flush = [&] {
    if (packed) MinimizeBits(solver, *packed);
    packed.reset();
    used = 0;
  };
  for (const auto& value : values) {
    for (unsigned high = value.get_sort().bv_size(); high;) {
      const unsigned width = std::min(high, 32 - used);
      const auto bits = value.extract(high - 1, high - width).simplify();
      high -= width;
      if (bits.is_numeral()) continue;
      packed = packed ? z3::concat(*packed, bits) : bits;
      used += width;
      if (used == 32) flush();
    }
  }
  flush();
}

class ScheduleLimit : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Only a conclusive one-frame miss can trigger independent shift clocks.
struct CoincidentMiss : ScheduleLimit {
  using ScheduleLimit::ScheduleLimit;
};

// Each row lists the controls that could expose one hidden target. A
// control can satisfy several rows. Earlier names occupy higher bits, so
// an unsigned comparison breaks equal-count ties in zero-fill order.
std::optional<uint64_t> MinimumSparseCover(
    const std::vector<uint64_t>& rows, size_t width,
    std::chrono::steady_clock::time_point deadline) {
  const auto count = [](uint64_t mask) {
    return std::bitset<64>(mask).count();
  };
  std::vector<uint64_t> reach(width);
  uint64_t remaining = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto target = uint64_t{1} << i;
    remaining |= target;
    for (size_t j = 0; j < width; ++j) {
      if (rows[i] & (uint64_t{1} << j)) reach[j] |= target;
    }
  }
  const auto greedy = [&](uint64_t pending) {
    uint64_t picked = 0;
    while (pending) {
      size_t best = 0, gain = 0;
      for (size_t j = 0; j < width; ++j) {
        const auto hits = count(reach[j] & pending);
        if (hits > gain) {
          best = j;
          gain = hits;
        }
      }
      picked |= uint64_t{1} << best;
      pending &= ~reach[best];
    }
    return picked;
  };

  // Repair the greedy choice by branching on the narrowest remaining
  // row. Disjoint rows each require a different write, giving a lower
  // bound even when the rows left out of the bound overlap.
  std::map<uint64_t, uint64_t> cache{{0, 0}};
  size_t budget = 8192;
  const auto repair = [&](auto&& self, uint64_t pending) -> uint64_t {
    const auto found = cache.find(pending);
    if (found != cache.end()) return found->second;
    if (!budget || std::chrono::steady_clock::now() >= deadline) {
      throw ScheduleLimit("sparse cover search limit");
    }
    --budget;
    auto best = greedy(pending);
    uint64_t choices = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
      if ((pending & (uint64_t{1} << i)) &&
          (!choices || count(rows[i]) < count(choices))) {
        choices = rows[i];
      }
    }
    for (size_t j = 0; j < width; ++j) {
      const auto bit = uint64_t{1} << j;
      if (!(choices & bit)) continue;
      const auto rest = pending & ~reach[j];
      uint64_t used = 0;
      size_t lower = 1;
      for (size_t i = 0; i < rows.size(); ++i) {
        if ((rest & (uint64_t{1} << i)) && !(rows[i] & used)) {
          used |= rows[i];
          ++lower;
        }
      }
      if (lower > count(best) || (lower == count(best) && bit >= best)) {
        continue;
      }
      const auto candidate = bit | self(self, rest);
      if (count(candidate) < count(best) ||
          (count(candidate) == count(best) && candidate < best)) {
        best = candidate;
      }
    }
    cache.emplace(pending, best);
    return best;
  };

  // Independent components share no control, so their optima compose.
  uint64_t result = 0;
  while (remaining) {
    uint64_t group = remaining & -remaining;
    uint64_t previous;
    do {
      previous = group;
      for (const auto targets : reach) {
        if (targets & group) group |= targets;
      }
    } while (previous != group);
    result |= repair(repair, group);
    if (count(result) > 32) return {};
    remaining &= ~group;
  }
  return result;
}

size_t Offset(const NetlistNode& node, int64_t index) {
  return node.left >= node.right ? node.left - index : index - node.left;
}
z3::expr Known(const SymbolicValue& value, bool one) {
  return value.known == value.bits.ctx().bv_val(1, 1) &&
         value.bits == value.bits.ctx().bv_val(one ? 1 : 0, 1);
}
// Unknown bits in a reservation are unprotected, not required unknown state.
z3::expr Matches(const SymbolicValue& value, const SymbolicValue& mask) {
  return (value.known & mask.known) == mask.known &&
         (value.bits & mask.known) == mask.bits;
}
std::string Masked(const std::string& value, const std::string& mask) {
  auto result = mask;
  for (size_t i = 0; i < mask.size(); ++i) {
    if (mask[i] != 'x') result[i] = value.at(i);
  }
  return result;
}
SymbolicValue Choose(const z3::expr& choice, const SymbolicValue& a,
                     const SymbolicValue& b) {
  return {z3::ite(choice, a.bits, b.bits), z3::ite(choice, a.known, b.known)};
}
SymbolicValue BooleanValue(const z3::expr& value) {
  auto& context = value.ctx();
  return {z3::ite(value, context.bv_val(1, 1), context.bv_val(0, 1)),
          context.bv_val(1, 1)};
}
SymbolicValue And(const SymbolicValue& a, const SymbolicValue& b) {
  const auto known =
      (a.known & b.known) | (a.known & ~a.bits) | (b.known & ~b.bits);
  return {a.bits & b.bits & known, known};
}
SymbolicValue Or(const SymbolicValue& a, const SymbolicValue& b) {
  const auto known =
      (a.known & b.known) | (a.known & a.bits) | (b.known & b.bits);
  return {(a.bits | b.bits) & known, known};
}
SymbolicValue ResetValue(const SymbolicValue& control,
                         const SymbolicValue& reset,
                         const SymbolicValue& previous) {
  const auto known =
      reset.known & previous.known & ~(reset.bits ^ previous.bits);
  auto& context = control.bits.ctx();
  return Choose(control.known == context.bv_val(1, 1),
                Choose(control.bits == context.bv_val(1, 1), reset, previous),
                {previous.bits & known, known});
}
std::string Decode(const z3::model& model, const SymbolicValue& value) {
  const unsigned width = value.bits.get_sort().bv_size();
  const auto binary = [&](const z3::expr& expression) {
    const auto number =
        expression.is_numeral() ? expression : model.eval(expression, true);
    std::string bits;
    if (!number.as_binary(bits)) {
      throw std::runtime_error("non-numeral symbolic model value");
    }
    bits.insert(0, width - bits.size(), '0');
    return bits;
  };
  const auto known = binary(value.known);
  if (known.find('1') == std::string::npos) return std::string(width, 'x');
  auto bits = binary(value.bits);
  for (unsigned i = 0; i < width; ++i) {
    if (known[i] == '0') bits[i] = 'x';
  }
  return bits;
}
}  // namespace

class ScanScheduler::Impl {
 public:
  using OpaqueQueues = std::map<size_t, OpaqueScanQueue>;
  explicit Impl(const Netlist& netlist, const TapStil* stil = nullptr)
      : Impl(netlist, ExpandOpaqueChild(netlist), stil) {}
  Impl(const Netlist& source, std::shared_ptr<const OpaqueChildModel> opaque,
       const TapStil* stil = nullptr)
      : source_(source),
        opaque_model_(std::move(opaque)),
        netlist_(opaque_model_ ? opaque_model_->netlist : source),
        state_(netlist_),
        one_hot_(netlist_),
        stil_(stil) {
    const auto& netlist = netlist_;
    if (!netlist.taps.empty()) {
      tap_ = &netlist.taps.begin()->second;
      for (const auto& [name, tap] : netlist.taps) {
        instruction_registers_.emplace(tap.instruction_register, &tap);
        if (tap.inserted_controller) {
          inserted_bypass_registers_.insert(tap.data_registers.at("BYPASS"));
        }
        if (!netlist.serial_taps.empty()) {
          for (const auto* transit : {"BOUNDARY", "BYPASS"}) {
            const auto reg = tap.data_registers.find(transit);
            if (reg != tap.data_registers.end()) {
              cascade_transit_registers_.insert(reg->second);
            }
          }
        }
        for (const auto& [role, id] : tap.pins) tap_pins_.insert(id);
        for (const auto& [reg, id] : tap.data_registers) {
          tap_data_registers_.insert(id);
        }
      }
      execution_ = std::make_unique<TapExecution>(netlist);
      for (const auto& [owner, registers] : execution_->RegisterOwners()) {
        register_taps_.emplace(owner, owner);
        for (size_t id : registers) {
          register_taps_.emplace(id, owner);
        }
      }
      state_.Restore(execution_->State());
    }
    const auto interfaces = EffectiveScanInterfaces(netlist);
    if (netlist.taps.size() == 1 &&
        std::none_of(netlist.nodes.begin(), netlist.nodes.end(),
                     [](const auto& node) {
                       return node.scope == 0 && node.scan_interface;
                     })) {
      for (const auto& binding : interfaces) {
        if (binding.scope == 0 &&
            binding.interface.kind == ScanInterfaceKind::kClientTap) {
          implicit_tap_client_ = binding.interface;
        }
      }
    }
    std::vector<const ScanInterface*> clients;
    for (const auto& binding : interfaces) {
      if (binding.scope == 0 &&
          binding.interface.kind == ScanInterfaceKind::kClient) {
        clients.push_back(&binding.interface);
      }
    }
    if (clients.size() > 1) {
      for (const auto* client : clients) {
        const size_t id = clients_.size();
        clients_.emplace_back();
        client_route_counts_.push_back(0);
        for (const auto& port : client->ports) {
          const Key key{port.node, port.index};
          const auto& kind = netlist.nodes.at(port.node).kind;
          if (kind == "SelectPort") {
            clients_.back().push_back(key);
            client_selectors_[key];
          }
        }
        const auto add_route = [&](const std::vector<BitReference>& ports) {
          Key input, output;
          for (const auto& port : ports) {
            const auto& kind = netlist.nodes.at(port.node).kind;
            if (kind == "ScanInPort") input = {port.node, port.index};
            if (kind == "ScanOutPort") output = {port.node, port.index};
          }
          client_routes_[output].emplace_back(id, input);
          client_inputs_[input].push_back(id);
          ++client_route_counts_.back();
        };
        if (client->chains.empty()) {
          add_route(client->ports);
        } else {
          for (const auto& chain : client->chains) add_route(chain.ports);
        }
        if (clients_.back().empty()) {
          for (const auto& port : client->ports) {
            if (netlist.nodes.at(port.node).kind == "ShiftEnPort") {
              const Key key{port.node, port.index};
              clients_.back().push_back(key);
              client_selectors_[key];
            }
          }
        }
      }
      // A fallback ShiftEn may also belong to a client with explicit selects.
      for (size_t id = 0; id < clients.size(); ++id) {
        for (const auto& port : clients[id]->ports) {
          const auto selector = client_selectors_.find({port.node, port.index});
          if (selector != client_selectors_.end()) {
            selector->second.push_back(id);
          }
        }
      }
    }
    std::map<Key, Key> chain_inputs;
    for (const auto& binding : interfaces) {
      if (!clients_.empty() || binding.scope != 0 ||
          binding.interface.kind != ScanInterfaceKind::kClient ||
          binding.interface.chains.size() < 2) {
        continue;
      }
      parallel_chains_ = true;
      for (const auto& chain : binding.interface.chains) {
        Key input, output;
        for (const auto& port : chain.ports) {
          if (netlist.nodes[port.node].kind == "ScanInPort") {
            input = {port.node, port.index};
          } else {
            output = {port.node, port.index};
          }
        }
        chain_inputs.emplace(output, input);
      }
    }
    if (netlist.taps.size() > 1) {
      parallel_chains_ = true;
      for (const auto& [name, tap] : netlist.taps) {
        const auto output = tap.pins.at("tap_scan_out");
        const auto input = tap.pins.at("tap_scan_in");
        chain_inputs.emplace(Key{output, netlist.nodes[output].left},
                             Key{input, netlist.nodes[input].left});
      }
    }
    for (size_t id = 0; id < netlist.nodes.size(); ++id) {
      const auto& node = netlist.nodes[id];
      if (tap_ && node.scope == 0 && node.kind == "TCKPort" &&
          !node.inputs.count("Source") &&
          (netlist_.serial_taps.empty() || tap_pins_.count(id))) {
        tap_clocks_.insert(id);
      }
      if (node.model == ModelKind::kRegister || node.kind == "DataInPort" ||
          node.kind == "DataOutPort" || ParallelControl(node) ||
          PrimaryInput(node)) {
        if (node.kind == "ScanRegister") registers_.push_back(id);
        auto initial = std::string(node.Width(), '0');
        for (const auto* property : {"ResetValue", "DefaultLoadValue"}) {
          const auto found = node.constants.find(property);
          if (found != node.constants.end()) {
            for (size_t i = 0; i < initial.size(); ++i) {
              if (found->second.data.at(i) != 'x') {
                initial[i] = found->second.data[i];
              }
            }
          }
        }
        fill_[id] = std::move(initial);
      }
      if (node.kind == "ScanOutPort" && node.scope == 0) {
        for (int64_t index = node.left;;
             index += node.left <= node.right ? 1 : -1) {
          if ((!parallel_chains_ || chain_inputs.count({id, index})) &&
              (clients_.empty() || client_routes_.count({id, index}))) {
            roots_.push_back(Add({id, index}));
          }
          if (index == node.right) break;
        }
      }
    }
    if (registers_.size() > 4096 || graph_.size() > 65536) {
      throw std::runtime_error(
          "scan scheduler structural resource limit exceeded");
    }
    std::sort(roots_.begin(), roots_.end(), [&](size_t a, size_t b) {
      const auto& left = graph_[a].bit;
      const auto& right = graph_[b].bit;
      return std::make_pair(netlist.nodes[left.node].name, left.index) <
             std::make_pair(netlist.nodes[right.node].name, right.index);
    });
    if (netlist.taps.empty() && roots_.size() > 1) FixScanMuxRoutes();
    if (parallel_chains_) {
      if (netlist.serial_taps.empty()) {
        std::set<size_t> tester_inputs, tester_modes;
        for (const auto& [name, tap] : netlist.taps) {
          const bool shared_tdi =
              !tester_inputs.insert(tap.pins.at("tap_scan_in")).second;
          const bool shared_tms =
              stil_ &&
              !tester_modes.insert(tap.pins.at("tap_scan_mode")).second;
          shared_tap_input_ |= shared_tdi || shared_tms;
        }
        if (shared_tap_input_) CheckSharedTapInputIsolation();
      }
      CheckIndependentChains(chain_inputs);
    } else if (clients_.empty() && roots_.size() > 1) {
      // Forwarded observations of one path do not create extra clock events.
      std::vector<size_t> paths(graph_.size()), physical(graph_.size());
      for (size_t id : order_) {
        const auto& vertex = graph_[id];
        paths[id] = physical[id] = id;
        if (vertex.bit.node != kMissing && vertex.edges.size() == 1 &&
            vertex.edges.front().choice == kMissing) {
          const auto& node = netlist.nodes[vertex.bit.node];
          if (node.kind != "ScanRegister") {
            physical[id] = physical[vertex.edges.front().next];
            if (!node.inputs.count("Enable")) {
              paths[id] = paths[vertex.edges.front().next];
            }
          }
        }
      }
      std::set<size_t> observed;
      roots_.erase(std::remove_if(roots_.begin(), roots_.end(),
                                  [&](size_t root) {
                                    return !observed.insert(paths[root]).second;
                                  }),
                   roots_.end());
      // Gated observations remain alternatives, with their enables enforced.
      if (std::any_of(roots_.begin(), roots_.end(), [&](size_t root) {
            return physical[root] != physical[roots_.front()];
          })) {
        if (!interfaces.empty() || !netlist.taps.empty()) {
          throw std::runtime_error(
              "multiple scan outputs require shared-control transaction "
              "scheduling");
        }
        // Infer a lane only when every static route reaches the same input.
        std::vector<size_t> endpoints(graph_.size(), kMissing);
        for (size_t id : order_) {
          const auto& vertex = graph_[id];
          if (vertex.input) {
            endpoints[id] = id;
          } else if (!vertex.edges.empty()) {
            const size_t input = endpoints[vertex.edges.front().next];
            if (std::all_of(vertex.edges.begin(), vertex.edges.end(),
                            [&](const auto& edge) {
                              return endpoints[edge.next] == input;
                            })) {
              endpoints[id] = input;
            }
          }
        }
        for (size_t root : roots_) {
          if (endpoints[root] == kMissing) {
            throw std::runtime_error(
                "independent scan output requires one unambiguous scan input");
          }
          const auto& output = graph_[root].bit;
          const auto& input = graph_[endpoints[root]].bit;
          chain_inputs[{output.node, output.index}] = {input.node, input.index};
        }
        std::map<Key, std::vector<size_t>> input_roots;
        for (size_t root : roots_) {
          const auto& output = graph_[root].bit;
          input_roots[chain_inputs.at({output.node, output.index})].push_back(
              root);
        }
        for (const auto& [input, roots] : input_roots) {
          if (roots.size() < 2) continue;
          std::vector<ConcretePath> paths;
          size_t width = 0;
          bool extended = false;
          std::set<size_t> storage;
          for (size_t root : roots) {
            for (size_t id = root; !graph_[id].input;
                 id = graph_[id].edges.front().next) {
              const auto& vertex = graph_[id];
              if (vertex.edges.size() != 1 ||
                  vertex.edges.front().choice != kMissing ||
                  !PermanentlyEnabled(netlist.nodes[vertex.bit.node])) {
                throw std::runtime_error(
                    "shared scan inputs or storage require overlapping-event "
                    "scheduling");
              }
            }
            auto path = TraceSerialPath(state_, root, false);
            if (!path.width || (!paths.empty() && path.width != width)) {
              extended = true;
            }
            for (const auto& [id, suffix] : path.registers) {
              if (!storage.insert(id).second) extended = true;
            }
            width = path.width;
            paths.push_back(std::move(path));
          }
          if (extended) {
            for (size_t id : storage) {
              const auto& node = netlist.nodes[id];
              if (!node.reset) continue;
              auto reset = *node.reset;
              while (reset.node != kMissing) {
                const auto& source = netlist.nodes[reset.node];
                const auto input = source.inputs.find("Source");
                if (source.kind != "ResetPort" ||
                    (input == source.inputs.end() && source.scope != 0)) {
                  throw std::runtime_error(
                      "fixed scan fanout requires invariant inactive resets");
                }
                if (input == source.inputs.end()) break;
                reset = input->second.at(Offset(source, reset.index));
              }
              fanout_reset_checks_.insert(id);
            }
          }
          const auto longest = std::max_element(
              paths.begin(), paths.end(),
              [](const auto& a, const auto& b) { return a.width < b.width; });
          std::iter_swap(paths.begin(), longest);
          shared_input_paths_.push_back(std::move(paths));
        }
        parallel_chains_ = true;
      }
    }
    if (!clients_.empty() && netlist.taps.empty()) {
      std::map<std::string, std::set<Key>> common;
      std::vector<std::set<Key>> selectors;
      bool compatible = true;
      for (const auto* client : clients) {
        std::map<std::string, std::set<Key>> controls;
        std::set<Key> selection;
        bool selected = false;
        for (const auto& port : client->ports) {
          const auto& node = netlist.nodes[port.node];
          selected = selected || node.kind == "SelectPort";
          if (node.kind == "SelectPort") {
            selection.emplace(port.node, port.index);
            compatible =
                compatible && node.scope == 0 && !node.inputs.count("Source");
          }
          if (node.kind == "CaptureEnPort" || node.kind == "ShiftEnPort" ||
              node.kind == "UpdateEnPort" || node.kind == "TCKPort") {
            controls[node.kind].emplace(port.node, port.index);
            compatible =
                compatible && node.scope == 0 && !node.inputs.count("Source");
          }
        }
        compatible = compatible && selected && controls.size() == 4 &&
                     std::all_of(controls.begin(), controls.end(),
                                 [](const auto& entry) {
                                   return entry.second.size() == 1;
                                 });
        if (common.empty()) common = controls;
        compatible = compatible && controls == common;
        selectors.push_back(std::move(selection));
      }
      // shortcut: bound selector proof to 1M entries; revisit beyond 16
      // clients.
      size_t selection_work = 1048576;
      for (size_t i = 0; compatible && i < selectors.size(); ++i) {
        for (size_t j = 0; j < selectors.size(); ++j) {
          if (i == j) continue;
          const size_t work = selectors[i].size() + selectors[j].size();
          if (work > selection_work) {
            compatible = false;
            break;
          }
          selection_work -= work;
          // IEEE1687 6.4.16(m): every interface must be uniquely selectable.
          if (std::includes(selectors[i].begin(), selectors[i].end(),
                            selectors[j].begin(), selectors[j].end())) {
            compatible = false;
            break;
          }
        }
      }
      std::map<Key, Key> inputs;
      for (const auto& [output, routes] : client_routes_) {
        compatible = compatible && routes.size() == 1;
        if (routes.size() == 1) inputs.emplace(output, routes.front().second);
      }
      if (compatible) {
        std::map<size_t, size_t> owners;
        try {
          CheckIndependentChains(inputs, &owners);
          for (const auto& [id, root] : owners) {
            const auto& output = graph_[root].bit;
            independent_clients_.emplace(
                id,
                client_routes_.at({output.node, output.index}).front().first);
          }
        } catch (const std::runtime_error&) {
          // Shared lanes retain the existing one-client selection model.
          independent_clients_.clear();
        }
      }
    }
    BuildEndStates();
    if (shared_tap_input_) {
      // Isolation and matching ResetValue have already been checked.
      for (const auto& [id, bits] : end_states_) {
        if (netlist_.nodes[id].kind != "ScanRegister" ||
            !register_taps_.count(id) || instruction_registers_.count(id) ||
            tap_data_registers_.count(id))
          throw std::runtime_error(
              "shared TAP input cannot use iApplyEndState on " +
              netlist_.nodes[id].name);
      }
    }
    initial_fill_ = fill_;
    BuildResetOrder();
    for (const auto& node : netlist.nodes) {
      if (node.reset) AddControl(*node.reset);
      for (const auto* property : {"SelectedBy", "Enable"}) {
        const auto found = node.inputs.find(property);
        if (found != node.inputs.end()) {
          for (const auto& ref : found->second) AddControl(ref);
        }
      }
    }
    if (tap_) {
      for (const auto& [id, tap] : instruction_registers_) {
        control_masks_[id] = std::string(netlist.nodes[id].Width(), '1');
      }
      for (const auto& [reg, interfaces] : execution_->RegisterInterfaces()) {
        for (const auto& ports : interfaces) {
          for (const auto& [kind, bits] : ports) {
            if (kind == "ScanInPort" || kind == "ScanOutPort") continue;
            for (const auto& [id, index] : bits) AddControl({id, index});
          }
        }
      }
      return;
    }
    std::set<size_t> serial_scopes;
    for (const auto& vertex : graph_) {
      if (vertex.bit.node != kMissing) {
        serial_scopes.insert(netlist.nodes.at(vertex.bit.node).scope);
      }
    }
    std::set<size_t> bound_controls;
    const std::map<std::string, std::string> roles = {
        {"SelectPort", "select"},
        {"CaptureEnPort", "capture"},
        {"ShiftEnPort", "shift"},
        {"UpdateEnPort", "update"},
        {"TCKPort", "clock"}};
    const auto path_selects = HostBranchSelects(interfaces, clients.size());
    for (const auto& binding : interfaces) {
      if (binding.interface.kind == ScanInterfaceKind::kHost) continue;
      if (binding.interface.kind != ScanInterfaceKind::kClient) {
        throw std::runtime_error(
            binding.origin +
            ": interface controls require event scheduling integration");
      }
      for (const auto& port : binding.interface.ports) {
        const auto& node = netlist.nodes.at(port.node);
        const auto role = roles.find(node.kind);
        if (role == roles.end()) continue;
        bound_controls.insert(port.node);
        if (node.kind == "SelectPort") {
          idle_selects_.insert({port.node, port.index});
        }
        AddControl(port);
        client_controls_ = true;
        if (node.kind == "TCKPort") {
          client_clocks_.insert({port.node, port.index});
        }
        if (!node.inputs.count("Source") &&
            (node.scope == 0 || node.kind == "TCKPort")) {
          client_pins_.emplace(port.node, role->second);
          client_pin_bits_[port.node].insert(Offset(node, port.index));
        }
      }
    }
    // Vector ports without a client interface must not hide declared controls.
    std::optional<bool> isolated;
    for (size_t id = 0; id < netlist.nodes.size(); ++id) {
      const auto& node = netlist.nodes[id];
      if (serial_scopes.count(node.scope) &&
          (roles.count(node.kind) || node.kind == "TMSPort" ||
           node.kind == "TRSTPort") &&
          !bound_controls.count(id)) {
        // A nested scalar TCK omitted from the interface may still be
        // wired directly to the root scan clock (6.4.6.17-18).
        if (node.kind == "TCKPort" && node.scope && node.Width() == 1 &&
            clients.size() == 1 && node.inputs.count("Source")) {
          const auto root = std::find_if(
              client_clocks_.begin(), client_clocks_.end(),
              [&](Key pin) { return !netlist.nodes[pin.first].scope; });
          if (root != client_clocks_.end()) {
            const auto clock =
                EndStateSource({id, node.left}, root->first, "TCK");
            if (!clock.inverted && Key{clock.node, clock.index} == *root) {
              continue;
            }
          }
        }
        if (!node.scope && node.Width() == 1 && !clients.empty() &&
            (node.kind == "TMSPort" || node.kind == "TRSTPort")) {
          if (!isolated) isolated = IsolatedTapPins();
          if (*isolated) continue;
        }
        throw std::runtime_error(
            node.origin +
            ": interface controls require event scheduling integration");
      }
    }
    if (client_controls_) {
      register_ports_ = TapExecution(netlist).RegisterInterfaces();
      if (!opaque_model_ && interfaces.size() == 1 && clients.size() == 1 &&
          clients.front()->chains.empty() &&
          HasOnlyImplicitScanReset(*clients.front())) {
        // IEEE 1687 6.7(a): this client's omitted reset is inactive during
        // ordinary access. No reset edge or initial storage value is implied.
        global_resets_[0] = '0';
        state_.SetGlobalReset('0', 'x');
      }
      // IEEE 1687 6.4.6.11(b,c): the receiver's undriven select follows
      // membership in the active chain, just like an omitted select.
      if (!path_selects.empty()) {
        for (auto& [id, bindings] : register_ports_) {
          for (auto& ports : bindings) {
            const auto select = ports.find("SelectPort");
            if (select != ports.end() && select->second.size() == 1 &&
                path_selects.count(*select->second.begin())) {
              if (bindings.size() != 1) {
                throw std::runtime_error(netlist.nodes[id].origin +
                                         ": ambiguous host branch selection");
              }
              ports.erase(select);
            }
          }
        }
      }
    }
    if (opaque_model_) {
      RawTemplate();
      for (const auto& interval : opaque_model_->intervals) {
        opaque_queues_.emplace(
            interval.client,
            OpaqueScanQueue({netlist.nodes[interval.client].name,
                             {{"", interval.default_load}}}));
      }
    }
  }

  // A standalone client can share a module with unused TAP inputs or
  // direct pin forwarding. Any other use still needs event scheduling.
  bool IsolatedTapPins() const {
    const auto pin = [&](const BitReference& bit) {
      if (bit.node == kMissing) return false;
      const auto& node = netlist_.nodes.at(bit.node);
      return !node.scope &&
             (node.kind == "TMSPort" || node.kind == "TRSTPort" ||
              node.kind == "ToTMSPort" || node.kind == "ToTRSTPort");
    };
    const auto uses_pin = [&](const auto& bits) {
      return std::any_of(bits.begin(), bits.end(), pin);
    };
    for (const auto& node : netlist_.nodes) {
      if (node.reset && pin(*node.reset)) return false;
      for (const auto& [role, bits] : node.inputs) {
        if (!uses_pin(bits)) continue;
        if (node.scope || role != "Source" || bits.size() != 1 ||
            bits.front().inverted ||
            node.kind != "To" + netlist_.nodes.at(bits.front().node).kind) {
          return false;
        }
      }
      for (const auto& row : node.choices) {
        if (uses_pin(row.source)) return false;
      }
      for (const auto& term : node.logic) {
        if (uses_pin(term.signals)) return false;
      }
      for (const auto& source : node.one_hot_sources) {
        if (uses_pin(source.bits)) return false;
      }
    }
    return true;
  }

  bool HasOnlyImplicitScanReset(const ScanInterface& client) {
    if (std::none_of(registers_.begin(), registers_.end(), [&](size_t id) {
          return netlist_.nodes[id].reset.has_value();
        })) {
      return false;
    }
    const auto active = ActivePath(state_, &client);
    if (!active) return false;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "ResetPort" || node.kind == "ToResetPort" ||
          node.kind == "TRSTPort" || node.kind == "ToTRSTPort") {
        return false;
      }
      if (node.reset) {
        if (node.kind != "ScanRegister" || node.scope != 0 ||
            !active->count(id) || node.reset->node != kMissing ||
            node.reset->virtual_signal != VirtualSignal::kGlobalReset ||
            node.reset->inverted) {
          return false;
        }
      }
      for (const auto& [role, bits] : node.inputs) {
        if (std::any_of(bits.begin(), bits.end(), [](const auto& bit) {
              return bit.virtual_signal != VirtualSignal::kNone;
            })) {
          return false;
        }
      }
    }
    return true;
  }

  std::vector<bool> ReachableScanPins() const {
    std::vector<bool> reachable(graph_.size());
    std::map<size_t, const MuxChoice*> fixed;
    for (size_t root : roots_) reachable[root] = true;
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
      const auto& vertex = graph_[*it];
      if (!reachable[*it] || vertex.edges.empty()) continue;
      const auto& node = netlist_.nodes.at(vertex.bit.node);
      const MuxChoice* selected = nullptr;
      if (node.kind == "ScanMux") {
        auto [entry, inserted] = fixed.try_emplace(vertex.bit.node, nullptr);
        if (inserted) entry->second = node.FixedMuxChoice();
        selected = entry->second;
      }
      for (const auto& edge : vertex.edges) {
        if (!selected || edge.choice == kMissing ||
            &node.choices.at(edge.choice) == selected) {
          reachable[edge.next] = true;
        }
      }
    }
    return reachable;
  }

  std::set<Key> HostBranchSelects(
      const std::vector<ScanInterfaceBinding>& interfaces,
      size_t root_clients) const {
    const auto host = [](const auto& binding) {
      return binding.interface.kind == ScanInterfaceKind::kHost;
    };
    if (std::none_of(interfaces.begin(), interfaces.end(), host)) return {};
    const bool broadcast = std::any_of(
        netlist_.scopes.begin(), netlist_.scopes.end(),
        [](const auto& scope) { return !scope.broadcast_interfaces.empty(); });
    using Ports = std::map<std::string, Key>;
    const auto lane = [&](const auto& binding) {
      Ports ports;
      for (const auto& bit : binding.interface.ports) {
        const auto& kind = netlist_.nodes.at(bit.node).kind;
        if (!ports.emplace(kind, Key{bit.node, bit.index}).second) {
          return Ports{};
        }
      }
      return ports;
    };
    const auto source = [&](Key pin) -> const BitReference* {
      const auto& node = netlist_.nodes.at(pin.first);
      const auto found = node.inputs.find("Source");
      return found == node.inputs.end()
                 ? nullptr
                 : &found->second.at(Offset(node, pin.second));
    };
    // Index receivers by their serial return. Only clients on a host branch
    // can establish its selection, including several clients linked in series.
    struct Receiver {
      size_t scope;
      Key input, select;
    };
    std::map<Key, std::vector<Receiver>> receivers;
    std::map<size_t, std::vector<Receiver>> clients;
    std::map<Key, size_t> select_uses;
    for (const auto& binding : interfaces) {
      if (binding.interface.kind != ScanInterfaceKind::kClient) continue;
      const auto ports = lane(binding);
      if (!ports.count("ScanInPort") || !ports.count("ScanOutPort") ||
          !ports.count("SelectPort")) {
        continue;
      }
      const auto select = ports.at("SelectPort"),
                 input = ports.at("ScanInPort");
      Receiver receiver{binding.scope, input, select};
      clients[binding.scope].push_back(receiver);
      receivers[ports.at("ScanOutPort")].push_back(receiver);
    }
    for (const auto& node : netlist_.nodes) {
      const auto found = node.inputs.find("Source");
      if (found == node.inputs.end()) continue;
      for (const auto& bit : found->second) {
        if (bit.node != kMissing &&
            netlist_.nodes[bit.node].kind == "ToSelectPort") {
          ++select_uses[{bit.node, bit.index}];
        }
      }
    }
    const auto shifts = ImplicitShiftReceivers(netlist_, interfaces);
    std::set<Key> inferred, nested;
    std::vector<bool> reachable;
    size_t work = 1048576;
    for (const auto& binding : interfaces) {
      if (!host(binding)) continue;
      const auto fail = [&] {
        throw std::runtime_error(
            binding.origin +
            ": interface controls require event scheduling integration");
      };
      const auto debit = [&] {
        if (work == 0) fail();
        --work;
      };
      const auto select_wire = [&](Key from, Key to) {
        while (from != to) {
          debit();
          const auto* ref = source(from);
          if (!ref || ref->inverted || ref->node == kMissing) return false;
          const auto& kind = netlist_.nodes[ref->node].kind;
          if (kind != "SelectPort" && kind != "ToSelectPort") return false;
          from = {ref->node, ref->index};
        }
        return true;
      };
      const auto ports = lane(binding);
      if (ports.size() == 3 && ports.count("ToShiftEnPort") &&
          ports.count("ScanInPort") && shifts.count(ports.at("ScanInPort"))) {
        continue;
      }
      // A tied-off host needs no receiver, but its serial pins must stay
      // outside the potential scan paths (IEEE 1687 6.4.6.8(c)).
      if (ports.count("ToShiftEnPort")) {
        const auto* bit = source(ports.at("ToShiftEnPort"));
        bool inverted = false;
        while (bit && bit->node != kMissing) {
          debit();
          const auto& kind = netlist_.nodes.at(bit->node).kind;
          if (kind != "ShiftEnPort" && kind != "DataInPort") break;
          inverted ^= bit->inverted;
          bit = source({bit->node, bit->index});
        }
        if (bit && bit->node == kMissing &&
            bit->virtual_signal == VirtualSignal::kNone &&
            bit->constant == (inverted != bit->inverted ? '1' : '0')) {
          for (const auto* kind : {"ScanInPort", "ScanOutPort"}) {
            if (!ports.count(kind)) continue;
            const auto pin = ids_.find(ports.at(kind));
            if (pin == ids_.end()) continue;
            if (reachable.empty()) reachable = ReachableScanPins();
            if (reachable[pin->second]) {
              throw std::runtime_error(binding.origin +
                                       ": scan path uses a tied off host");
            }
          }
          continue;
        }
      }
      if (binding.scope == 0 || root_clients != 1 || roots_.size() != 1 ||
          opaque_model_ || broadcast || binding.interface.default_load ||
          !ports.count("ScanInPort") || !ports.count("ToSelectPort") ||
          clients[binding.scope].size() != 1) {
        fail();
      }
      const auto gate = ports.at("ToSelectPort");
      const auto* driver = source(gate);
      const bool implicit = !driver;
      const auto& owner = clients[binding.scope].front();
      const auto* ingress = source(owner.input);
      if (implicit && (!netlist_.broadcast_declarations_known ||
                       clients[0].size() != 1 || !select_uses[gate])) {
        fail();
      }
      if (implicit && !select_wire(owner.select, clients[0].front().select)) {
        nested.insert(owner.select);
      }
      if (driver && driver->node == kMissing && driver->constant != '0' &&
          driver->constant != '1') {
        fail();
      }
      Key send;
      if (ports.count("ScanOutPort")) {
        send = ports.at("ScanOutPort");
        const auto* wire = source(send);
        if (!wire || wire->node == kMissing ||
            (!implicit && ports.size() != 3)) {
          fail();
        }
        if (implicit &&
            (wire->inverted || Key{wire->node, wire->index} != owner.input ||
             !ports.count("ToShiftEnPort"))) {
          fail();
        }
      } else {
        if (!ingress || ingress->inverted || ingress->node == kMissing) fail();
        send = {ingress->node, ingress->index};
        // A nested SIB may return storage in its containing module.
        // No downstream select is inferred from a driven output.
        if (!implicit) {
          const auto* returned = source(ports.at("ScanInPort"));
          if (!returned || returned->node == kMissing) fail();
          const auto& node = netlist_.nodes[returned->node];
          if (node.kind == "ScanOutPort") {
            const auto& peers = receivers[{returned->node, returned->index}];
            if (peers.size() != 1 || !select_wire(peers.front().select, gate)) {
              fail();
            }
          } else if (node.scope != netlist_.scopes[binding.scope].parent ||
                     (node.kind != "ScanRegister" && node.kind != "ScanMux")) {
            fail();
          }
          continue;
        }
      }
      const auto start = ids_.find(ports.at("ScanInPort")),
                 stop = ids_.find(send);
      if (start == ids_.end() || stop == ids_.end() || start == stop) fail();
      const auto segment = [&](size_t output, size_t input) {
        std::vector<size_t> pending{output};
        std::set<size_t> visited;
        while (!pending.empty()) {
          debit();
          const size_t id = pending.back();
          pending.pop_back();
          if (!visited.insert(id).second || id == input) continue;
          if (graph_[id].edges.empty()) return std::set<size_t>{};
          for (const auto& edge : graph_[id].edges) {
            pending.push_back(edge.next);
          }
        }
        return visited;
      };
      const auto branch = segment(start->second, stop->second);
      bool connected = false;
      std::set<Key> destinations;
      for (size_t id : branch) {
        const auto bit = graph_[id].bit;
        const auto found = receivers.find({bit.node, bit.index});
        if (found == receivers.end()) continue;
        for (const auto& receiver : found->second) {
          debit();
          const auto input = ids_.find(receiver.input);
          if (receiver.scope == binding.scope || input == ids_.end() ||
              !branch.count(input->second)) {
            continue;
          }

          // The return of a nested SIB can share its upstream serial
          // source with the SIB's own input.
          if (!select_wire(receiver.select, gate)) continue;
          auto end = input;
          if (implicit) {
            const auto* wire = source(receiver.input);
            if (!wire || wire->node == kMissing) fail();
            end = ids_.find({wire->node, wire->index});
          }
          if (end != ids_.end() && !segment(id, end->second).empty()) {
            connected = true;
            if (implicit) {
              inferred.insert(receiver.select);
              const auto* direct = source(receiver.select);
              if (direct && Key{direct->node, direct->index} == gate) {
                destinations.insert(receiver.select);
              }
            }
          }
        }
      }
      if (!connected ||
          (implicit && destinations.size() != select_uses[gate])) {
        fail();
      }
    }
    for (const auto& pin : nested) {
      if (!inferred.count(pin)) {
        throw std::runtime_error(
            netlist_.nodes[pin.first].origin +
            ": interface controls require event scheduling integration");
      }
    }
    return inferred;
  }

  void CheckSharedTapInputIsolation() {
    std::set<size_t> clocks, outputs, owned;
    for (const auto& entry : netlist_.taps) {
      const auto& tap = entry.second;
      if (!clocks.insert(tap.pins.at("tap_scan_clock")).second ||
          !outputs.insert(tap.pins.at("tap_scan_out")).second) {
        throw std::runtime_error(
            "shared TAP input requires separate TCK and TDO pins");
      }
      const auto input = tap.pins.at("tap_scan_in");
      const auto& port = netlist_.nodes.at(input);
      if (port.scope != 0 || port.kind != "ScanInPort" || port.Width() != 1 ||
          port.indexed || !port.inputs.empty()) {
        throw std::runtime_error(
            "shared TAP input requires a scalar tester TDI");
      }
      if (!NativeTapControls({}, false, &tap)) {
        throw std::runtime_error(
            "shared TAP input cannot isolate controls of " + entry.first);
      }
      const auto trst = tap.pins.find("tap_scan_reset");
      const auto check_register = [&](size_t id) {
        if (!owned.insert(id).second) {
          throw std::runtime_error(
              "shared TAP input requires disjoint storage");
        }
        const auto& node = netlist_.nodes.at(id);
        if (!node.reset) return;
        const auto& reset = *node.reset;
        if (reset.node == kMissing &&
            reset.virtual_signal == VirtualSignal::kNone &&
            reset.constant == (reset.inverted ? '1' : '0')) {
          return;
        }
        const auto uses_pin = [&](size_t pin, bool inverted) {
          try {
            const auto source = EndStateSource(reset, pin);
            return source.node == pin && source.inverted == inverted &&
                   source.index == netlist_.nodes.at(pin).left;
          } catch (const std::runtime_error&) {
            return false;
          }
        };
        if (trst != tap.pins.end() && uses_pin(trst->second, true)) return;
        if (tap.test_logic_reset &&
            uses_pin(*tap.test_logic_reset,
                     netlist_.nodes.at(*tap.test_logic_reset).active_low)) {
          return;
        }
        throw std::runtime_error("shared TAP input cannot isolate reset of " +
                                 node.name);
      };
      check_register(tap.instruction_register);
      for (size_t id :
           execution_->RegisterOwners().at(tap.instruction_register)) {
        if (id != tap.instruction_register) check_register(id);
      }
    }
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& storage = netlist_.nodes[id];
      if (storage.model == ModelKind::kRegister &&
          (storage.kind != "ScanRegister" || !owned.count(id))) {
        throw std::runtime_error("shared TAP input has unowned storage " +
                                 storage.name);
      }
    }
  }

  void CheckIndependentChains(
      const std::map<Key, Key>& inputs,
      std::map<size_t, size_t>* registers = nullptr) const {
    std::vector<size_t> owner(graph_.size(), kMissing);
    std::set<size_t> ingresses;
    for (const auto& name : netlist_.serial_taps) {
      const auto& tap = netlist_.taps.at(name);
      if (tap.serial_predecessor) {
        const auto port = tap.scan_input;
        ingresses.insert(ids_.at({port, netlist_.nodes[port].left}));
      }
    }
    const auto check_input = [&](const BitReference& input, size_t root) {
      const auto& output = graph_[root].bit;
      if (inputs.at({output.node, output.index}) !=
          Key{input.node, input.index}) {
        throw std::runtime_error(
            "scan chain does not reach its declared input");
      }
    };
    for (size_t root : roots_) owner[root] = root;
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
      const size_t id = *it;
      // The downstream lane joins the already validated upstream device here.
      if (owner[id] == kMissing || ingresses.count(id)) continue;
      const auto& vertex = graph_[id];
      if (vertex.input) check_input(vertex.bit, owner[id]);
      for (const auto& edge : vertex.edges) {
        // TAP mux alternatives can end at the same interned literal (or
        // disconnected terminal). Such a leaf has no lane-owned storage.
        // Concrete scan replay still requires a route to the selected TDI.
        if (netlist_.taps.size() > 1 &&
            graph_[edge.next].bit.node == kMissing) {
          continue;
        }
        if (shared_tap_input_ && graph_[edge.next].input) {
          check_input(graph_[edge.next].bit, owner[id]);
          continue;
        }
        if (owner[edge.next] != kMissing && owner[edge.next] != owner[id]) {
          throw std::runtime_error(
              "shared scan inputs or storage require overlapping-event "
              "scheduling");
        }
        owner[edge.next] = owner[id];
      }
    }
    if (registers) {
      for (size_t id = 0; id < graph_.size(); ++id) {
        const auto node = graph_[id].bit.node;
        if (owner[id] != kMissing && node != kMissing &&
            netlist_.nodes[node].kind == "ScanRegister") {
          registers->emplace(node, owner[id]);
        }
      }
    }
  }

  Impl(const Impl& other)
      : Impl(other.source_, other.opaque_model_, other.stil_) {
    overrides_ = other.overrides_;
    client_pins_ = other.client_pins_;
    client_selectors_ = other.client_selectors_;
    client_pin_bits_ = other.client_pin_bits_;
    state_.Restore(other.state_);
    fill_ = other.fill_;
    opaque_queues_ = other.opaque_queues_;
    opaque_applied_ = other.opaque_applied_;
    opaque_compares_ = other.opaque_compares_;
    opaque_notes_ = other.opaque_notes_;
    global_resets_ = other.global_resets_;
    tap_ready_ = other.tap_ready_;
    control_masks_ = other.control_masks_;
    data_control_masks_ = other.data_control_masks_;
    control_seen_ = other.control_seen_;
    primary_state_indexed_ = other.primary_state_indexed_;
    primary_state_candidates_ = other.primary_state_candidates_;
    parallel_raw_profile_ = other.parallel_raw_profile_;
    raw_history_profile_ = other.raw_history_profile_;
    raw_history_segments_ = other.raw_history_segments_;
    raw_history_work_ = other.raw_history_work_;
    tap_plans_ = other.tap_plans_;
    if (other.execution_) {
      execution_ = std::make_unique<TapExecution>(*other.execution_);
    }
  }
  struct InterfaceLane {
    BitReference input;
    size_t reg;
  };
  struct InterfaceOverride {
    std::map<size_t, std::string> pins;
    std::map<size_t, std::string> functions;
    std::map<size_t, std::map<size_t, bool>> settings;
    std::set<size_t> no_capture, no_update, targets, shadows;
    std::vector<size_t> broadcast;
  };

  // For a fixed one-register lane the serial width and input can be proved
  // directly. Do not infer a broadcast path through an unselected mux.
  std::vector<InterfaceLane> OverrideLanes(const NetlistNode& node,
                                           bool broadcast) const {
    std::vector<InterfaceLane> result;
    const auto lane = [&](const auto& ports) {
      std::optional<BitReference> input, output;
      for (auto port : ports) {
        const auto& kind = netlist_.nodes[port.node].kind;
        if (kind == "ScanInPort") input = port;
        if (kind == "ScanOutPort") output = port;
      }
      const auto unsupported = []() {
        throw std::runtime_error(
            "interface override requires a fixed register per lane");
      };
      if (!input || !output) unsupported();
      const auto& out = netlist_.nodes.at(output->node);
      if (!out.inputs.count("Source") || out.inputs.count("Enable")) {
        unsupported();
      }
      auto bit = out.inputs.at("Source").at(Offset(out, output->index));
      if (bit.node == kMissing || bit.inverted) unsupported();
      const auto& reg = netlist_.nodes.at(bit.node);
      if (!broadcast && reg.kind == "ScanMux" &&
          node.scan_interface->chains.empty()) {
        // An override controls every receiver, even a bypassed mux arm.
        // Prove each branch ends at this client's own serial input.
        const auto root = ids_.find({bit.node, bit.index});
        if (root == ids_.end()) unsupported();
        std::vector<size_t> pending{root->second};
        std::set<size_t> seen;
        while (!pending.empty()) {
          const auto id = pending.back();
          pending.pop_back();
          if (!seen.insert(id).second) continue;
          const auto& vertex = graph_[id];
          if (vertex.bit == *input) continue;
          if (vertex.bit.node == kMissing || vertex.edges.empty())
            unsupported();
          const auto& member = netlist_.nodes[vertex.bit.node];
          if (member.scope != node.scope) unsupported();
          if (member.kind == "ScanRegister") {
            const auto binding = register_ports_.find(vertex.bit.node);
            if (binding == register_ports_.end() || binding->second.size() != 1)
              unsupported();
            result.push_back({*input, vertex.bit.node});
          } else if (member.kind != "ScanMux") {
            unsupported();
          }
          for (const auto& edge : vertex.edges) pending.push_back(edge.next);
        }
        if (result.empty()) unsupported();
        return;
      }
      if (reg.scope != node.scope || reg.kind != "ScanRegister" ||
          !(reg.inputs.at("ScanInSource").front() == *input)) {
        unsupported();
      }
      result.push_back({*input, bit.node});
    };
    const auto& client = *node.scan_interface;
    if (client.chains.empty()) lane(client.ports);
    for (const auto& chain : client.chains) lane(chain.ports);
    return result;
  }

  BitReference OverrideSource(BitReference bit) const {
    for (size_t depth = 0; bit.node != kMissing && depth < 1024; ++depth) {
      const auto& node = netlist_.nodes[bit.node];
      if (!node.scope && !node.inputs.count("Source") &&
          node.model == ModelKind::kPort) {
        return bit;
      }
      if ((node.model != ModelKind::kPort && node.model != ModelKind::kAlias) ||
          !node.inputs.count("Source") || node.inputs.count("Enable")) {
        break;
      }
      auto next = node.inputs.at("Source").at(Offset(node, bit.index));
      next.inverted ^= bit.inverted;
      bit = next;
    }
    throw std::runtime_error(
        "interface requires a direct data driver or common serial source");
  }

  void Override(const Operation& op) {
    if (tap_ || opaque_model_ || !client_controls_) {
      throw std::runtime_error(
          "interface override requires a modeled standalone client");
    }
    const auto& args = op.arguments;
    size_t index = 0;
    std::vector<size_t> ids;
    std::set<size_t> distinct;
    std::vector<std::vector<InterfaceLane>> lanes;
    while (index < args.size() && args[index].find('-') != 0) {
      const auto& name = args[index++];
      const auto& node = netlist_.NodeAt(name);
      const auto id = netlist_.node_ids.at(name);
      if (!node.scan_interface ||
          node.scan_interface->kind != ScanInterfaceKind::kClient ||
          !distinct.insert(id).second) {
        throw std::runtime_error("expected distinct client scan interfaces");
      }
      ids.push_back(id);
      lanes.push_back(OverrideLanes(
          node,
          std::find(args.begin(), args.end(), "-broadcast") != args.end()));
    }
    if (ids.empty()) throw std::runtime_error("missing interface reference");
    auto next = overrides_;
    auto drive = [&](size_t id, size_t owner, const std::string& role,
                     bool on) {
      next.settings[id][owner] = on;
      auto [it, inserted] = next.functions.emplace(id, role);
      if (!inserted && it->second != role) {
        throw std::runtime_error(
            "conflicting scan interface control functions");
      }
      next.pins[id] = on ? role : "disabled";
    };
    std::set<std::string> options;
    for (; index < args.size(); index += 2) {
      const auto& option = args[index];
      if (!options.insert(option).second || index + 1 == args.size() ||
          (args[index + 1] != "on" && args[index + 1] != "off")) {
        throw std::runtime_error("invalid scan interface option");
      }
      const bool on = args[index + 1] == "on";
      if (option == "-broadcast") {
        if (ids.size() < 2 ||
            (!next.broadcast.empty() && next.broadcast != ids)) {
          throw std::runtime_error(
              "disable the active broadcast group before changing members");
        }
        std::optional<Key> leader;
        next.targets.clear();
        next.shadows.clear();
        for (size_t i = 0; i < ids.size(); ++i) {
          const auto& node = netlist_.nodes[ids[i]];
          const auto& scope = netlist_.scopes[node.scope];
          const auto local = node.name.substr(node.name.rfind('.') + 1);
          if (!scope.broadcast_interfaces.count(local)) {
            throw std::runtime_error("missing broadcast permission for " +
                                     node.name);
          }
          if (lanes[i].size() != lanes.front().size()) {
            throw std::runtime_error("broadcast lane count mismatch");
          }
          bool selected = false;
          for (auto port : node.scan_interface->ports) {
            if (netlist_.nodes[port.node].kind != "SelectPort") continue;
            selected = true;
            auto source = OverrideSource(port);
            if (source.node == kMissing || source.inverted ||
                netlist_.nodes[source.node].Width() != 1 ||
                (i == 0 ? !client_pins_.count(source.node) ||
                              client_pins_.at(source.node) != "select"
                        : netlist_.nodes[source.node].kind != "DataInPort")) {
              throw std::runtime_error(
                  "broadcast requires explicit selectable clients");
            }
            const Key pin{source.node, source.index};
            if (!i) {
              if (leader) {
                throw std::runtime_error("broadcast target needs one select");
              }
              leader = pin;
            } else {
              drive(source.node, ids[i], "select", on);
              if (on && client_selectors_.count(*leader)) {
                client_selectors_[pin] = client_selectors_.at(*leader);
              } else {
                client_selectors_.erase(pin);
              }
            }
          }
          if (!selected) {
            throw std::runtime_error("broadcast requires a SelectPort");
          }
          for (size_t j = 0; j < lanes[i].size(); ++j) {
            auto target = lanes.front()[j], member = lanes[i][j];
            if (!(OverrideSource(member.input) ==
                  OverrideSource(target.input))) {
              throw std::runtime_error(
                  "broadcast requires a common scan input");
            }
            if (netlist_.nodes[member.reg].Width() >
                netlist_.nodes[target.reg].Width()) {
              throw std::runtime_error(
                  "broadcast follower is longer than target");
            }
            if (on) (i ? next.shadows : next.targets).insert(member.reg);
          }
        }
        next.broadcast = on ? ids : std::vector<size_t>{};
        continue;
      }
      const bool capture = option == "-capture";
      if (!capture && option != "-update") {
        throw std::runtime_error("unknown scan interface option");
      }
      for (size_t i = 0; i < ids.size(); ++i) {
        const auto& node = netlist_.nodes[ids[i]];
        bool found = false;
        for (auto port : node.scan_interface->ports) {
          const auto& control = netlist_.nodes[port.node];
          if (control.kind != (capture ? "CaptureEnPort" : "UpdateEnPort")) {
            continue;
          }
          if (!control.inputs.count("Source")) break;
          auto source = OverrideSource(port);
          if (source.node == kMissing || source.inverted ||
              netlist_.nodes[source.node].kind != "DataInPort" ||
              netlist_.nodes[source.node].Width() != 1) {
            break;
          }
          drive(source.node, ids[i], capture ? "capture" : "update", on);
          found = true;
        }
        if (!found) {
          throw std::runtime_error(option +
                                   " requires a scalar primary data driver");
        }
        auto& disabled = capture ? next.no_capture : next.no_update;
        for (auto lane : lanes[i]) {
          if (on) {
            disabled.erase(lane.reg);
          } else {
            disabled.insert(lane.reg);
          }
        }
      }
    }
    for (const auto& [pin, requests] : next.settings) {
      for (const auto& [owner, on] : requests) {
        if (on != requests.begin()->second) {
          throw std::runtime_error("conflicting scan interface requests on " +
                                   netlist_.nodes[pin].name);
        }
      }
    }
    overrides_ = std::move(next);
    for (const auto& [id, role] : overrides_.pins) {
      client_pins_[id] = role;
      client_pin_bits_[id].insert(0);
    }
  }

  void CheckOverride(const Operation& op,
                     const std::vector<BitReference>& bits) {
    if (overrides_.pins.empty()) return;
    for (auto bit : bits) {
      if (op.command == "iRead") {
        if (overrides_.no_capture.count(bit.node)) {
          throw std::runtime_error("capture disabled on this interface");
        }
        continue;
      }
      if (overrides_.no_update.count(bit.node)) {
        throw std::runtime_error("update disabled on this interface");
      }
      if (overrides_.shadows.count(bit.node)) {
        throw std::runtime_error("cannot write a broadcast shadow");
      }
      if (overrides_.pins.count(bit.node) &&
          !(overrides_.functions.at(bit.node) == "select" &&
            overrides_.pins.at(bit.node) == "disabled")) {
        throw std::runtime_error(
            "write conflicts with broadcast or control override");
      }
      if (overrides_.targets.count(bit.node)) {
        const auto& text = op.arguments.at(1);
        const auto width = netlist_.nodes[bit.node].Width();
        size_t supplied = 0;
        if (text.size() > 2 && text[0] == '0' &&
            (text[1] == 'b' || text[1] == 'B')) {
          supplied = text.size() - 2;
        } else if (text.size() > 2 && text[0] == '0' &&
                   (text[1] == 'x' || text[1] == 'X')) {
          supplied = (text.size() - 2) * 4;
        } else if (!text.empty() && text[0] >= '0' && text[0] <= '9') {
          const auto value = PdlNumber(context_, text, width);
          const auto high = value.find('1');
          supplied = high == std::string::npos ? 1 : width - high;
        } else {
          const auto target = ResolvePdlTarget(netlist_, op.arguments.at(0));
          const auto& object = netlist_.nodes.at(target.declaration);
          if (object.enumeration) {
            const auto& table = netlist_.nodes.at(*object.enumeration);
            const auto& value = table.constants.at(text);
            supplied = value.sized ? value.data.size() : object.Width();
          }
        }
        if (bits.size() != width || supplied != width ||
            std::any_of(bits.begin(), bits.end(), [&](const auto& ref) {
              return ref.node != bit.node;
            })) {
          throw std::runtime_error("broadcast write width mismatch");
        }
        break;
      }
    }
  }

  bool HasOpaqueChild() const { return opaque_model_ != nullptr; }
  bool DynamicRawHistory() const { return raw_history_profile_ != nullptr; }
  void MaskOpaqueState() {
    if (!opaque_model_) return;
    for (const auto& interval : opaque_model_->intervals) {
      const auto unknown = std::string(interval.default_load.size(), 'x');
      state_.SetRegister(interval.storage, unknown, unknown);
    }
  }
  void ResetOpaqueState() {
    opaque_applied_.clear();
    opaque_compares_.clear();
    opaque_notes_.clear();
    for (auto& [client, queue] : opaque_queues_) {
      queue.Reset({"iReset", {}, "opaque child reset", {}});
    }
    MaskOpaqueState();
  }
  void ValidateOpaquePreserved(
      const std::map<size_t, std::string>& preserved) const {
    if (!opaque_model_) return;
    for (const auto& [id, value] : preserved) {
      if (id >= opaque_model_->source_nodes) {
        throw std::runtime_error("unknown opaque child reserved resource");
      }
    }
  }
  void CheckPreservedValues(const std::map<size_t, std::string>& preserved,
                            const NetworkState* current = nullptr) {
    ValidateOpaquePreserved(preserved);
    const auto desired = DesiredPreserved(preserved, {}, false, {});
    auto held = preserved;
    CheckPreserved(current ? *current : state_, held, desired);
  }
  void FilterOpaqueAssigned(std::set<size_t>* assigned) const {
    if (opaque_model_ && assigned) {
      assigned->erase(assigned->lower_bound(opaque_model_->source_nodes),
                      assigned->end());
    }
  }
  OpaqueQueues OpaqueRawState(const std::vector<Operation>& operations,
                              const std::map<size_t, std::string>& preserved,
                              std::vector<Operation>& completions) {
    if (!opaque_model_) return {};
    ValidateOpaquePreserved(preserved);
    auto candidate = opaque_queues_;
    std::map<size_t, std::pair<size_t, RawSlice>> intervals;
    std::set<size_t> active;
    const auto& root = RawChain();
    for (const auto& interval : opaque_model_->intervals) {
      if (!root.indices.count(interval.storage)) continue;
      const auto slice = RawSubchain(netlist_.nodes[interval.client].name);
      intervals.emplace(slice.offset, std::make_pair(interval.client, slice));
      active.insert(interval.client);
    }
    for (const auto& operation : operations) {
      const size_t target =
          !operation.arguments.empty() && operation.arguments[0] == "-ir" ? 1
                                                                          : 0;
      if (operation.arguments.size() <= target ||
          !source_.node_ids.count(operation.arguments[target])) {
        throw std::runtime_error("unknown opaque child scan target");
      }
      const auto scan = NormalizeScan(operation);
      const auto slice = RawSubchain(scan.arguments[0]);
      const auto end = slice.offset + slice.width;
      const auto input =
          InvertBits(scan.arguments[3].substr(2), slice.input_inverted);
      const auto expected =
          InvertBits(scan.arguments[5].substr(2), slice.output_inverted);
      auto next = intervals.upper_bound(slice.offset);
      if (next != intervals.begin()) --next;
      for (; next != intervals.end() && next->first < end; ++next) {
        const auto& [client, opaque] = next->second;
        if (opaque.offset + opaque.width <= slice.offset) continue;
        if (slice.offset > opaque.offset ||
            end < opaque.offset + opaque.width) {
          throw std::runtime_error(
              "opaque child requires a complete scan interval");
        }
        Operation projected{scan.command, {}, scan.origin, scan.call_stack};
        projected.arguments = {
            netlist_.nodes[client].name,
            std::to_string(opaque.width),
            "-si",
            "0b" + InvertBits(
                       input.substr(opaque.offset - slice.offset, opaque.width),
                       opaque.input_inverted),
            "-so",
            "0b" + InvertBits(expected.substr(opaque.offset - slice.offset,
                                              opaque.width),
                              opaque.output_inverted)};
        if (scan.arguments.back() == "-stable") {
          projected.arguments.push_back("-stable");
        }
        candidate.at(client).Add(context_, projected);
      }
    }
    for (const auto client : active) {
      completions.push_back(
          candidate.at(client)
              .Complete({"iApply", {}, "opaque child raw completion", {}})
              .front());
    }
    return candidate;
  }
  void CommitOpaqueState(OpaqueQueues queues,
                         const std::vector<Operation>& completions,
                         const std::vector<Operation>& requested) {
    opaque_queues_ = std::move(queues);
    opaque_applied_.clear();
    opaque_compares_.clear();
    opaque_notes_.clear();
    if (!opaque_model_) return;
    const bool mixed = std::any_of(
        completions.begin(), completions.end(),
        [](const auto& scan) { return scan.arguments.back() != "-stable"; });
    for (const auto& scan : completions) {
      const auto& name = scan.arguments[0];
      const auto& bits = scan.arguments[3];
      opaque_applied_.emplace(netlist_.node_ids.at(name), bits);
      if (!requested.empty()) {
        opaque_compares_.emplace(netlist_.node_ids.at(name), scan.arguments[5]);
      }
      if (mixed && scan.arguments.back() == "-stable") {
        opaque_notes_.push_back(
            {"iNote",
             {"-comment", kOpaqueScanNote + name + " " + bits},
             scan.origin,
             {}});
      }
    }
    std::map<std::string, size_t> explicit_clients;
    for (const auto& scan : requested) {
      const auto fields = ReadScanFields(scan);
      const auto client = source_.node_ids.at(scan.arguments[fields.target]);
      if (opaque_compares_.count(client)) {
        explicit_clients.emplace(source_.nodes[client].name, client);
      }
    }
    for (const auto& [name, client] : explicit_clients) {
      opaque_notes_.push_back(
          {"iNote",
           {"-comment", std::string(kOpaqueChildHistoryNote) +
                            netlist_.nodes[opaque_model_->root].name + " " +
                            name + " " + opaque_compares_.at(client)},
           requested.front().origin,
           {}});
    }
    MaskOpaqueState();
  }
  std::optional<ScanReadbackUpdate> OpaqueRawHistory(
      const Operation& note) const {
    if (!opaque_model_) return std::nullopt;
    const auto parsed = ReadOpaqueChildHistoryNote(source_, note);
    if (!parsed || parsed->root != opaque_model_->root) return std::nullopt;
    const auto found = opaque_compares_.find(parsed->client);
    if (found == opaque_compares_.end() || found->second != parsed->expected) {
      return std::nullopt;
    }
    std::string miscompare;
    miscompare.reserve(parsed->expected.size() - 2);
    for (size_t i = 2; i < parsed->expected.size(); ++i) {
      miscompare += parsed->expected[i] == 'x' ? '0' : 'x';
    }
    return ScanReadbackUpdate{source_.nodes[parsed->client].name, "",
                              std::string(miscompare.size(), 'x'),
                              std::move(miscompare)};
  }
  const std::vector<Operation>& OpaqueScanNotes() const {
    return opaque_notes_;
  }
  void RestoreOpaqueScanNote(const Operation& note) {
    if (note.command != "iNote" || note.arguments.size() != 2 ||
        (note.arguments[0] != "-comment" && note.arguments[0] != "-status") ||
        note.arguments[1].compare(0, kOpaqueScanNote.size(), kOpaqueScanNote)) {
      return;
    }
    const auto& text = note.arguments[1];
    const auto space = text.find(' ', kOpaqueScanNote.size());
    if (space == std::string::npos) return;
    const auto name =
        text.substr(kOpaqueScanNote.size(), space - kOpaqueScanNote.size());
    const auto bits = text.substr(space + 1);
    const auto node = source_.node_ids.find(name);
    if (node == source_.node_ids.end() || !opaque_queues_.count(node->second) ||
        !opaque_applied_.count(node->second) ||
        opaque_applied_.at(node->second) != bits || bits.size() <= 2 ||
        bits.compare(0, 2, "0b") ||
        bits.find_first_not_of("01x", 2) != std::string::npos) {
      return;
    }
    auto queue = opaque_queues_.at(node->second);
    queue.Add(context_,
              {"iScan",
               {name, std::to_string(bits.size() - 2), "-si", bits, "-stable"},
               note.origin,
               note.call_stack});
    queue.Complete({"iApply", {}, note.origin, note.call_stack});
    opaque_queues_.at(node->second) = std::move(queue);
  }
  bool RegularReads(const std::vector<Operation>& operations) const {
    if (tap_ || global_resets_ != "00" || operations.empty() ||
        std::any_of(operations.begin(), operations.end(),
                    [](const Operation& operation) {
                      return operation.command != "iRead";
                    })) {
      return false;
    }
    for (const auto& node : netlist_.nodes) {
      if (node.model == ModelKind::kRegister && node.reset &&
          (node.reset->node != kMissing ||
           node.reset->virtual_signal == VirtualSignal::kNone ||
           node.reset->inverted)) {
        return false;
      }
    }
    // Phase snapshots suffice only when serial activity cannot change controls.
    for (const auto& [id, index] : control_seen_) {
      const auto& node = netlist_.nodes[id];
      if (node.model == ModelKind::kRegister || node.kind == "ScanInPort") {
        return false;
      }
    }
    return true;
  }

  std::optional<std::vector<ScanStep>> TryBoundedScan(
      const std::vector<Operation>& operations, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      const Observation& observe, bool shift_history) {
    Impl trial(*this);
    std::vector<ScanStep> steps;
    std::vector<std::pair<std::vector<BitReference>, std::string>> observations;
    Observation collect;
    if (observe) {
      collect = [&](const auto& bits, const auto& values) {
        observations.emplace_back(bits, values);
      };
    }
    try {
      if (shift_history && !trial.PrepareShiftHistory()) return {};
      steps = trial.Solve(operations, together, shift_history ? 1 : 2, {},
                          false, preserved, explicit_writes, shift_history,
                          std::nullopt, false, collect);
      if (shift_history && steps.size() != 1) return {};
    } catch (const std::runtime_error&) {
      return std::nullopt;
    }
    state_.Restore(trial.state_);
    fill_ = std::move(trial.fill_);
    execution_ = std::move(trial.execution_);
    control_masks_ = std::move(trial.control_masks_);
    data_control_masks_ = std::move(trial.data_control_masks_);
    control_seen_ = std::move(trial.control_seen_);
    for (const auto& [bits, values] : observations) observe(bits, values);
    return steps;
  }
  BitReference EndStateSource(BitReference bit,
                              std::optional<size_t> terminal = std::nullopt,
                              const char* context = "iApplyEndState") const {
    std::set<Key> visited;
    while (bit.node != kMissing) {
      const auto& node = netlist_.nodes.at(bit.node);
      if (!visited.emplace(bit.node, bit.index).second) {
        throw std::runtime_error("cyclic " + std::string(context) + " source");
      }
      if (terminal == std::optional<size_t>{bit.node} ||
          node.kind == "ScanRegister" || node.kind == "DataRegister" ||
          PrimaryInput(node)) {
        return bit;
      }
      if (!(terminal && node.model == ModelKind::kPort) &&
          node.model != ModelKind::kAlias && node.kind != "DataInPort" &&
          node.kind != "DataOutPort") {
        throw std::runtime_error("unsuitable " + std::string(context) +
                                 " source " + node.name);
      }
      if (node.inputs.count("Enable") ||
          node.properties.count("EnableSource")) {
        throw std::runtime_error("gated " + std::string(context) + " source " +
                                 node.name);
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end()) {
        throw std::runtime_error("unconnected " + std::string(context) +
                                 " source " + node.name);
      }
      auto next = source->second.at(Offset(node, bit.index));
      next.inverted = next.inverted != bit.inverted;
      bit = next;
    }
    return bit;
  }
  void BuildEndStates() {
    for (const auto& node : netlist_.nodes) {
      const auto directive = node.constants.find("iApplyEndState");
      if (directive == node.constants.end()) continue;
      try {
        const auto target = ResolvePdlTarget(netlist_, node.name);
        const auto& bits = directive->second.data;
        if (bits.size() != target.bits.size() ||
            bits.find_first_not_of("01") != std::string::npos) {
          throw std::runtime_error("requires matching width and known bits");
        }
        for (size_t i = 0; i < bits.size(); ++i) {
          const auto ref = EndStateSource(target.bits[i]);
          const char value =
              ref.inverted ? (bits[i] == '1' ? '0' : '1') : bits[i];
          if (ref.node == kMissing) {
            if (ref.virtual_signal != VirtualSignal::kNone ||
                ref.constant != value) {
              throw std::runtime_error("incompatible constant source");
            }
            continue;
          }
          const auto& source = netlist_.nodes.at(ref.node);
          const size_t offset = Offset(source, ref.index);
          if (source.model == ModelKind::kRegister) {
            const auto reset = source.constants.find("ResetValue");
            if (reset == source.constants.end() ||
                reset->second.data.at(offset) != value) {
              throw std::runtime_error(
                  "requires a matching register ResetValue");
            }
          }
          if (!fill_.count(ref.node)) {
            throw std::runtime_error(
                "DataRegister execution is not implemented");
          }
          auto& values = end_states_.try_emplace(ref.node, source.Width(), 'x')
                             .first->second;
          if (values[offset] != 'x' && values[offset] != value) {
            throw std::runtime_error("conflicting directives");
          }
          values[offset] = value;
        }
      } catch (const std::exception& error) {
        throw std::runtime_error(node.origin + ": iApplyEndState on " +
                                 node.name + ": " + error.what());
      }
    }
  }
  std::map<size_t, std::string> EndGoals(
      const std::vector<Operation>& operations) {
    auto result = end_states_;
    if (result.empty()) return result;
    for (const auto& operation : operations) {
      if (operation.command != "iWrite" || operation.arguments.size() != 2) {
        continue;
      }
      const auto target = ResolvePdlTarget(netlist_, operation.arguments[0]);
      const auto bits =
          PdlDataValue(context_, netlist_, target, operation.arguments[1]);
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] == 'x') continue;
        // Only direct data paths can override an end-state obligation.
        BitReference ref;
        try {
          ref = EndStateSource(target.bits[i]);
        } catch (const std::runtime_error&) {
          continue;
        }
        const auto found = result.find(ref.node);
        if (found != result.end()) {
          found->second.at(Offset(netlist_.nodes[ref.node], ref.index)) = 'x';
        }
      }
    }
    return result;
  }
  std::string DefaultFill(size_t id) const {
    auto result = fill_.at(id);
    if (end_states_.empty()) return result;
    const auto& node = netlist_.nodes[id];
    for (size_t i = 0; i < result.size(); ++i) {
      const auto index =
          node.left + (node.left <= node.right ? static_cast<int64_t>(i)
                                               : -static_cast<int64_t>(i));
      BitReference ref;
      try {
        ref = EndStateSource({id, index});
      } catch (const std::runtime_error&) {
        continue;
      }
      const auto found = end_states_.find(ref.node);
      if (found == end_states_.end()) continue;
      const char value =
          found->second.at(Offset(netlist_.nodes[ref.node], ref.index));
      if (value != 'x') {
        result[i] = ref.inverted ? (value == '1' ? '0' : '1') : value;
      }
    }
    return result;
  }
  bool NeedsEndState(const std::map<size_t, std::string>& values) const {
    for (const auto& [id, bits] : values) {
      const auto actual = state_.Value(id);
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != 'x' && bits[i] != actual[i]) return true;
      }
    }
    return false;
  }
  void PulseTap(TapExecution* run, const std::set<size_t>& clocks,
                const std::map<size_t, std::string>& pins,
                const std::function<void(const NetworkState&)>& check,
                const std::function<void(const NetworkState&)>& sample,
                bool internal = false) const {
    run->Drive(pins);
    if (sample) sample(run->State());
    run->RisingEdge(clocks, check, internal);
    if (check) check(run->State());
    run->FallingEdge(clocks, check, internal);
    if (check) check(run->State());
  }
  std::map<size_t, std::string> TapCyclePins(
      char tms, const std::map<size_t, std::string>& serial) const {
    auto pins = serial;
    for (const auto& [name, tap] : netlist_.taps) {
      pins.emplace(tap.pins.at("tap_scan_mode"), std::string(1, tms));
      pins.emplace(tap.pins.at("tap_scan_in"), "0");
    }
    return pins;
  }
  void Cycle(
      TapExecution* run, char tms,
      const std::map<size_t, std::string>& serial = {},
      const std::function<void(const NetworkState&)>& check = {},
      const std::function<void(const NetworkState&)>& sample = {}) const {
    PulseTap(run, tap_clocks_, TapCyclePins(tms, serial), check, sample);
  }
  struct RawProfile {
    size_t client = 0, input = 0, output = 0, width = 0;
    bool dynamic = false;
    // Register output-to-SO parity; total parity also includes the SI side.
    std::vector<std::pair<size_t, bool>> registers;
    bool inverted = false;
    std::map<size_t, size_t> indices, muxes;
    std::set<size_t> enabled_outputs;
    std::vector<size_t> offsets;
  };
  struct RawSlice {
    size_t width = 0, offset = 0;
    bool input_inverted = false, output_inverted = false;
  };
  struct RawSegment {
    RawSlice slice;
    // The contiguous root span gives exact local IDs and suffix parities
    // without duplicating register vectors for overlapping/nested client
    // interfaces.
    size_t first = 0, count = 0;
    bool inverted = false;
  };
  const RawProfile& RawChain() {
    const auto& profile = RawTemplate();
    if (!profile.dynamic) return profile;
    if (!raw_current_) raw_current_ = RawRoute(profile, state_);
    return *raw_current_;
  }
  bool InactiveOpaqueShift() {
    if (!opaque_model_) return true;
    const auto& route = RawChain();
    return std::none_of(opaque_model_->intervals.begin(),
                        opaque_model_->intervals.end(),
                        [&](const auto& interval) {
                          return route.indices.count(interval.storage);
                        });
  }
  const RawProfile& RawTemplate() {
    if (raw_profile_) return *raw_profile_;
    const auto fail = [] {
      throw std::runtime_error(
          "raw scan requires a complete static root client with bound scalar "
          "pins and resets");
    };
    if (tap_ || registers_.empty()) fail();
    const std::set<std::string> inputs = {
        "ScanInPort",  "ScanOutPort",  "SelectPort", "CaptureEnPort",
        "ShiftEnPort", "UpdateEnPort", "TCKPort",    "ResetPort"};
    const std::set<std::string> outputs = {
        "ToSelectPort", "ToCaptureEnPort", "ToShiftEnPort", "ToUpdateEnPort",
        "ToTCKPort",    "ToResetPort",     "DataOutPort"};
    std::map<std::string, size_t> ports;
    std::set<size_t> enabled_outputs, one_hot_outputs;
    size_t client = kMissing;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "PortGroup") continue;
      if (node.constants.count("iApplyEndState")) fail();
      if (node.scan_interface) {
        if (node.scan_interface->kind != ScanInterfaceKind::kClient ||
            !node.scan_interface->chains.empty()) {
          fail();
        }
        if (node.scope == 0) {
          if (client != kMissing) fail();
          client = id;
        }
      } else if (node.model == ModelKind::kAlias) {
        if (node.reset || node.inputs.size() != 1 ||
            !node.inputs.count("Source") ||
            node.inputs.at("Source").size() != node.Width()) {
          fail();
        }
      } else if (node.kind == "OneHotScanGroup") {
        if (node.Width() != 1 || node.reset || !node.inputs.empty() ||
            node.one_hot_sources.size() < 2) {
          fail();
        }
        std::set<size_t> contributors;
        for (const auto& source : node.one_hot_sources) {
          if (source.kind != OneHotSourceKind::kPort ||
              source.bits.size() != 1 || source.bits.front().node == kMissing ||
              netlist_.nodes.at(source.bits.front().node).Width() != 1 ||
              !contributors.insert(source.bits.front().node).second) {
            fail();
          }
        }
        one_hot_outputs.merge(contributors);
      } else if (node.kind == "ScanMux") {
        if (node.Width() != 1 || node.reset || node.inputs.size() != 1 ||
            !node.inputs.count("SelectedBy") ||
            node.inputs.at("SelectedBy").size() != 1 ||
            node.choices.size() != 2) {
          fail();
        }
        std::set<char> codes;
        for (const auto& choice : node.choices) {
          if (choice.source.size() != 1 || choice.codes.size() != 1 ||
              choice.codes[0].data.size() != 1 ||
              (choice.codes[0].data != "0" && choice.codes[0].data != "1") ||
              !codes.insert(choice.codes[0].data[0]).second) {
            fail();
          }
        }
      } else if (node.kind != "ScanRegister") {
        if (node.model != ModelKind::kPort || node.Width() != 1 || node.reset ||
            (!inputs.count(node.kind) && !outputs.count(node.kind))) {
          fail();
        }
        const bool physical = node.scope == 0 && inputs.count(node.kind);
        const bool enabled =
            node.kind == "ScanOutPort" && node.inputs.count("Enable");
        if (enabled) {
          if (physical || node.inputs.at("Enable").size() != 1) fail();
          enabled_outputs.insert(id);
        }
        if (physical && !ports.emplace(node.kind, id).second) fail();
        if (physical && node.kind != "ScanOutPort") {
          if (!node.inputs.empty()) fail();
        } else if (node.inputs.size() != (enabled ? 2 : 1) ||
                   !node.inputs.count("Source") ||
                   node.inputs.at("Source").size() != 1) {
          fail();
        }
      }
    }
    size_t root_clients = 0;
    for (const auto& binding : EffectiveScanInterfaces(netlist_)) {
      if (binding.interface.kind != ScanInterfaceKind::kClient ||
          !binding.interface.chains.empty()) {
        fail();
      }
      if (binding.scope == 0) ++root_clients;
    }
    if (client == kMissing || root_clients != 1 || !ports.count("ScanInPort") ||
        !ports.count("ScanOutPort")) {
      fail();
    }
    std::set<size_t> interface_pins;
    for (const auto& pin : netlist_.nodes[client].scan_interface->ports) {
      if (pin.node == kMissing || pin.inverted ||
          netlist_.nodes.at(pin.node).scope != 0 ||
          !interface_pins.insert(pin.node).second) {
        fail();
      }
    }
    if (!interface_pins.count(ports.at("ScanInPort")) ||
        !interface_pins.count(ports.at("ScanOutPort"))) {
      fail();
    }

    // Memoized pure forwarding, independent of the role checked by each user.
    std::map<Key, BitReference> terminals;
    std::map<Key, BitReference> scan_return_terminals;
    const auto terminal = [&](BitReference bit, bool scan_return = false) {
      auto& cache = scan_return ? scan_return_terminals : terminals;
      std::vector<std::pair<Key, bool>> trail;
      std::set<Key> visited;
      bool inverted = false;
      BitReference result;
      while (true) {
        inverted = inverted != bit.inverted;
        bit.inverted = false;
        if (bit.node == kMissing) {
          result = bit;
          result.inverted = inverted;
          break;
        }
        const Key key{bit.node, bit.index};
        const auto cached = cache.find(key);
        if (cached != cache.end()) {
          result = cached->second;
          result.inverted = result.inverted != inverted;
          break;
        }
        if (!visited.insert(key).second) fail();
        const auto& node = netlist_.nodes.at(bit.node);
        const auto source = node.inputs.find("Source");
        const bool forwarding_port =
            node.model == ModelKind::kPort &&
            (!scan_return ||
             ((node.kind == "ScanInPort" || node.kind == "ScanOutPort") &&
              !node.inputs.count("Enable")));
        if ((node.model != ModelKind::kAlias && !forwarding_port) ||
            source == node.inputs.end()) {
          result = bit;
          result.inverted = inverted;
          break;
        }
        trail.emplace_back(key, inverted);
        bit = source->second.at(Offset(node, bit.index));
      }
      for (const auto& [key, prefix] : trail) {
        auto value = result;
        value.inverted = value.inverted != prefix;
        cache.emplace(key, value);
      }
      return result;
    };
    std::set<size_t> grouped_enables;
    for (size_t id : one_hot_outputs) {
      const auto end = terminal({id, netlist_.nodes[id].left}, true);
      if (enabled_outputs.count(end.node)) {
        // The outer Enable selects the contributor. A shared midpoint may
        // also have an Enable upstream. RawRoute checks each one it crosses.
        size_t output = end.node;
        while (enabled_outputs.count(output) &&
               grouped_enables.insert(output).second) {
          const auto& source = netlist_.nodes[output].inputs.at("Source");
          output = terminal(source.front(), true).node;
        }
      } else if (end.node == kMissing ||
                 netlist_.nodes.at(end.node).kind != "OneHotScanGroup") {
        fail();
      }
      if (end.node != id) raw_one_hot_returns_.emplace(id, end.node);
    }
    if (grouped_enables != enabled_outputs) fail();

    // Held selectors may traverse data forwarding, never serial-valued ports.
    std::map<Key, BitReference> held_terminals;
    const auto held = [&](BitReference bit) {
      std::vector<std::pair<Key, bool>> trail;
      std::set<Key> visited;
      bool inverse = false;
      BitReference end;
      while (true) {
        inverse = inverse != bit.inverted;
        bit.inverted = false;
        if (bit.node == kMissing) {
          if (bit.virtual_signal != VirtualSignal::kNone ||
              (bit.constant != '0' && bit.constant != '1')) {
            fail();
          }
          end = bit;
          end.inverted = inverse;
          break;
        }
        const Key key{bit.node, bit.index};
        const auto cached = held_terminals.find(key);
        if (cached != held_terminals.end()) {
          end = cached->second;
          end.inverted = end.inverted != inverse;
          break;
        }
        if (!visited.insert(key).second) fail();
        const auto& node = netlist_.nodes.at(bit.node);
        if (node.kind == "ScanRegister") {
          end = bit;
          end.inverted = inverse;
          break;
        }
        if ((node.model != ModelKind::kAlias && node.kind != "DataOutPort" &&
             node.kind != "ToSelectPort" && node.kind != "SelectPort") ||
            !node.inputs.count("Source")) {
          fail();
        }
        trail.emplace_back(key, inverse);
        bit = node.inputs.at("Source").at(Offset(node, bit.index));
      }
      for (const auto& [key, prefix] : trail) {
        auto value = end;
        value.inverted = value.inverted != prefix;
        held_terminals.emplace(key, value);
      }
      return end;
    };
    for (size_t id : enabled_outputs) {
      raw_one_hot_enables_.emplace(
          id, held(netlist_.nodes[id].inputs.at("Enable").front()));
    }
    const auto endpoint = [&](BitReference bit, const std::string& role,
                              bool positive) {
      const auto end = terminal(bit);
      if (role == "ResetPort" && end.node == kMissing &&
          end.virtual_signal != VirtualSignal::kNone) {
        return;
      }
      const auto physical = ports.find(role);
      if (physical == ports.end() || end.node != physical->second ||
          end.index != netlist_.nodes[physical->second].left ||
          (positive && end.inverted)) {
        fail();
      }
    };
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "ScanRegister" && node.reset) {
        endpoint(*node.reset, "ResetPort", false);
      }
      if (node.kind == "ScanMux") {
        raw_selectors_.emplace(id, held(node.inputs.at("SelectedBy")[0]));
      }
      if (node.model != ModelKind::kPort) continue;
      const auto role =
          node.kind.compare(0, 2, "To") == 0 ? node.kind.substr(2) : node.kind;
      if (role == "SelectPort" || role == "CaptureEnPort" ||
          role == "ShiftEnPort" || role == "UpdateEnPort" ||
          role == "TCKPort" || role == "ResetPort") {
        const BitReference pin{id, node.left};
        const auto end = terminal(pin);
        raw_control_terminals_.insert_or_assign(Key{id, node.left}, end);
        if (role == "SelectPort" && node.scope != 0 &&
            (end.node == kMissing ||
             netlist_.nodes.at(end.node).kind == "ScanRegister")) {
          held(pin);
          raw_gated_ = true;
        } else {
          endpoint(pin, role, role != "ResetPort");
        }
      }
    }

    RawProfile result;
    result.client = client;
    result.input = ports.at("ScanInPort");
    result.output = ports.at("ScanOutPort");
    result.dynamic =
        raw_gated_ || !raw_selectors_.empty() || !enabled_outputs.empty();
    if (result.dynamic) {
      raw_profile_ = std::move(result);
    } else {
      raw_profile_ = RawRoute(result, state_);
    }
    return *raw_profile_;
  }
  RawProfile RawRoute(RawProfile result, const NetworkState& snapshot) {
    const auto fail = [] {
      throw std::runtime_error("raw scan requires a known complete root route");
    };
    if (result.dynamic && global_resets_ != "00") {
      throw std::runtime_error(
          "modeled raw scan requires an explicit iReset first");
    }
    auto bit = netlist_.nodes[result.output].inputs.at("Source")[0];
    std::map<size_t, std::string> selector_values;
    const auto read_held = [&](const BitReference& selector) {
      char value = selector.constant;
      if (selector.node != kMissing) {
        auto cached = selector_values.find(selector.node);
        if (cached == selector_values.end()) {
          cached = selector_values
                       .emplace(selector.node, snapshot.Value(selector.node))
                       .first;
        }
        value = cached->second.at(
            Offset(netlist_.nodes[selector.node], selector.index));
      }
      if (selector.inverted && value != 'x') value = value == '1' ? '0' : '1';
      return value;
    };
    // An empty optional marks a group on the stack. Once resolved, kMissing
    // means zero-hot. Only groups on the serial route enter result.muxes.
    struct GroupFrame {
      size_t id;
      size_t next = 0;
      size_t selected = kMissing;
    };
    std::map<size_t, std::optional<size_t>> group_choices;
    std::vector<GroupFrame> pending;
    const auto choose_return = [&](size_t group) {
      const auto [first, inserted] = group_choices.try_emplace(group);
      if (!inserted) return first->second.value();
      pending.push_back({group});
      while (!pending.empty()) {
        auto& frame = pending.back();
        const auto& node = netlist_.nodes.at(frame.id);
        if (frame.next == node.one_hot_sources.size()) {
          group_choices.at(frame.id) = frame.selected;
          pending.pop_back();
          continue;
        }
        const size_t port = node.OneHotSourceBit(frame.next, 0).node;
        const auto forwarding = raw_one_hot_returns_.find(port);
        const size_t source = forwarding == raw_one_hot_returns_.end()
                                  ? port
                                  : forwarding->second;
        const auto enable = raw_one_hot_enables_.find(source);
        bool active = false;
        if (enable != raw_one_hot_enables_.end()) {
          const char value = read_held(enable->second);
          if (value != '0' && value != '1') fail();
          active = value == '1';
        } else {
          const auto [child, visit] = group_choices.try_emplace(source);
          if (visit) {
            pending.push_back({source});
            continue;
          }
          if (!child->second) fail();
          active = *child->second != kMissing;
        }
        if (active) {
          if (frame.selected != kMissing) fail();
          frame.selected = frame.next;
        }
        ++frame.next;
      }
      return first->second.value();
    };
    std::set<size_t> seen;
    std::set<Key> visited;
    bool inverted = false;
    while (true) {
      if (bit.node == kMissing ||
          !visited.insert({bit.node, bit.index}).second) {
        fail();
      }
      inverted = inverted != bit.inverted;
      if (bit.node == result.input) {
        if (bit.index != netlist_.nodes[result.input].left) fail();
        break;
      }
      const auto& node = netlist_.nodes.at(bit.node);
      if (node.model == ModelKind::kAlias ||
          (node.model == ModelKind::kPort &&
           (node.kind == "ScanInPort" || node.kind == "ScanOutPort"))) {
        if (const auto enable = raw_one_hot_enables_.find(bit.node);
            enable != raw_one_hot_enables_.end()) {
          if (read_held(enable->second) != '1') fail();
          result.enabled_outputs.insert(bit.node);
        }
        bit = node.inputs.at("Source").at(Offset(node, bit.index));
        continue;
      }
      if (node.kind == "OneHotScanGroup") {
        const size_t selected = choose_return(bit.node);
        if (selected == kMissing) fail();
        result.muxes.emplace(bit.node, selected);
        bit = node.OneHotSourceBit(selected, 0);
        continue;
      }
      if (node.kind == "ScanMux") {
        const char value = read_held(raw_selectors_.at(bit.node));
        if (value != '0' && value != '1') fail();
        const auto selected = node.choices[0].codes[0].data[0] == value ? 0 : 1;
        result.muxes.emplace(bit.node, selected);
        bit = node.choices[selected].source[0];
        continue;
      }
      if (node.kind != "ScanRegister" || bit.index != node.right ||
          !seen.insert(bit.node).second || !node.inputs.count("ScanInSource") ||
          node.inputs.at("ScanInSource").size() != 1 ||
          node.Width() > 1024 * 1024 - result.width) {
        fail();
      }
      result.width += node.Width();
      result.registers.emplace_back(bit.node, inverted);
      bit = node.inputs.at("ScanInSource")[0];
    }
    if (seen.empty() || (!result.dynamic && seen.size() != registers_.size())) {
      fail();
    }
    result.inverted = inverted;
    size_t offset = result.width;
    for (size_t i = 0; i < result.registers.size(); ++i) {
      const auto id = result.registers[i].first;
      offset -= netlist_.nodes[id].Width();
      result.indices.emplace(id, i);
      result.offsets.push_back(offset);
    }
    return result;
  }
  // Dynamic routes and child positions are valid only until a state mutation.
  void InvalidateRawRoute() {
    if (!raw_profile_ || !raw_profile_->dynamic) return;
    raw_current_.reset();
    raw_segments_.clear();
    raw_profile_work_ = 0;
  }
  RawSlice RawSubchain(const std::string& target) {
    const auto& root = RawChain();
    const auto found = netlist_.node_ids.find(target);
    if (found == netlist_.node_ids.end()) {
      throw std::runtime_error("raw scan target is not a client interface: " +
                               target);
    }
    const auto id = found->second;
    if (id == root.client) return {root.width, 0, false, false};
    const auto cached = raw_segments_.find(id);
    if (cached != raw_segments_.end()) return cached->second.slice;
    return raw_segments_
        .emplace(id, RawSegmentFor(id, root, &raw_profile_work_))
        .first->second.slice;
  }
  std::optional<RawHistoryProjection> ModeledRawHistory(
      const Operation& note, const Operation& root_scan) {
    const auto parsed = ReadModeledChildHistoryNote(source_, note);
    if (!parsed || (opaque_model_ && opaque_queues_.count(parsed->client)) ||
        tap_ || root_scan.command != "iScan" ||
        (root_scan.arguments.size() != 6 &&
         !(root_scan.arguments.size() == 7 &&
           root_scan.arguments.back() == "-stable"))) {
      return std::nullopt;
    }
    try {
      const auto& shape = RawTemplate();
      if (parsed->dynamic != shape.dynamic ||
          (parsed->dynamic && (!raw_history_profile_ ||
                               root_scan.modeled_history_route.lock().get() !=
                                   raw_history_profile_.get()))) {
        return std::nullopt;
      }
      const auto& root = parsed->dynamic ? *raw_history_profile_ : shape;
      if (parsed->root != root.client ||
          root_scan.arguments[1] != std::to_string(root.width) ||
          root_scan.arguments[2] != "-si" || root_scan.arguments[4] != "-so" ||
          root_scan.arguments[3].size() != root.width + 2 ||
          root_scan.arguments[5].size() != root.width + 2 ||
          root_scan.arguments[0] != source_.nodes[root.client].name) {
        return std::nullopt;
      }
      const auto& name = source_.nodes[parsed->client].name;
      RawSlice slice;
      if (parsed->dynamic) {
        auto found = raw_history_segments_.find(parsed->client);
        if (found == raw_history_segments_.end()) {
          found =
              raw_history_segments_
                  .emplace(parsed->client, RawSegmentFor(parsed->client, root,
                                                         &raw_history_work_)
                                               .slice)
                  .first;
        }
        slice = found->second;
      } else {
        slice = RawSubchain(name);
      }
      if (parsed->expected.size() != slice.width + 2 ||
          parsed->expected.substr(2) !=
              InvertBits(
                  root_scan.arguments[5].substr(2 + slice.offset, slice.width),
                  slice.output_inverted)) {
        return std::nullopt;
      }
      return RawHistoryProjection{name, parsed->expected.substr(2),
                                  slice.offset, slice.output_inverted};
    } catch (const std::runtime_error&) {
      return std::nullopt;
    }
  }
  std::pair<size_t, size_t> RawClientPorts(size_t id) const {
    const auto fail = [&] {
      throw std::runtime_error(
          "raw scan requires a contiguous modeled child client on the root "
          "route: " +
          netlist_.nodes.at(id).name);
    };
    const auto& client = netlist_.nodes[id];
    if (!client.scan_interface ||
        client.scan_interface->kind != ScanInterfaceKind::kClient ||
        !client.scan_interface->chains.empty()) {
      fail();
    }
    std::map<std::string, size_t> ports;
    for (const auto& pin : client.scan_interface->ports) {
      if (pin.node == kMissing || pin.inverted) fail();
      const auto& node = netlist_.nodes.at(pin.node);
      if (node.scope != client.scope || pin.index != node.left ||
          !ports.emplace(node.kind, pin.node).second) {
        fail();
      }
    }
    if (!ports.count("ScanInPort") || !ports.count("ScanOutPort")) fail();
    return {ports.at("ScanInPort"), ports.at("ScanOutPort")};
  }
  RawSegment RawSegmentFor(size_t id, const RawProfile& root,
                           size_t* work) const {
    const auto fail = [&] {
      throw std::runtime_error(
          "raw scan requires a contiguous modeled child client on the root "
          "route: " +
          netlist_.nodes.at(id).name);
    };
    const auto [input, output] = RawClientPorts(id);
    if (netlist_.nodes[output].inputs.count("Enable") &&
        !root.enabled_outputs.count(output)) {
      fail();
    }
    auto bit = netlist_.nodes[output].inputs.at("Source")[0];
    std::set<Key> visited;
    size_t next = kMissing;
    bool inverted = false;
    RawSegment segment;
    auto& slice = segment.slice;
    while (true) {
      if (++*work > 16 * 1024 * 1024) {
        throw std::runtime_error("raw scan profile traversal resource limit");
      }
      if (bit.node == kMissing ||
          !visited.insert({bit.node, bit.index}).second) {
        fail();
      }
      inverted = inverted != bit.inverted;
      if (bit.node == input) {
        if (bit.index != netlist_.nodes[input].left) fail();
        break;
      }
      const auto& node = netlist_.nodes.at(bit.node);
      if (node.model == ModelKind::kAlias ||
          (node.model == ModelKind::kPort &&
           (node.kind == "ScanInPort" || node.kind == "ScanOutPort"))) {
        if (!node.inputs.count("Source") ||
            (node.inputs.count("Enable") &&
             !root.enabled_outputs.count(bit.node))) {
          fail();
        }
        bit = node.inputs.at("Source").at(Offset(node, bit.index));
        continue;
      }
      if (node.kind == "ScanMux" || node.kind == "OneHotScanGroup") {
        const auto choice = root.muxes.find(bit.node);
        if (choice == root.muxes.end()) fail();
        bit = node.kind == "ScanMux"
                  ? node.choices.at(choice->second).source.at(0)
                  : node.OneHotSourceBit(choice->second, 0);
        continue;
      }
      const auto position = root.indices.find(bit.node);
      if (node.kind != "ScanRegister" || bit.index != node.right ||
          position == root.indices.end()) {
        fail();
      }
      const bool output_inverted =
          inverted != root.registers[position->second].second;
      if (next == kMissing) {
        next = position->second;
        segment.first = position->second;
        slice.output_inverted = output_inverted;
      }
      if (position->second != next ||
          output_inverted != slice.output_inverted) {
        fail();
      }
      ++next;
      ++segment.count;
      slice.width += node.Width();
      slice.offset = root.offsets[position->second];
      bit = node.inputs.at("ScanInSource")[0];
    }
    if (!slice.width) fail();
    slice.input_inverted = inverted != (root.inverted != slice.output_inverted);
    segment.inverted = inverted;
    return segment;
  }
  const std::string& RawTapClient(const std::string& target) const {
    const auto fail = [&] {
      throw std::runtime_error(
          "raw scan requires one bound scalar root client-TAP: " + target);
    };
    const ScanInterface* interface = nullptr;
    const auto found = netlist_.node_ids.find(target);
    if (found != netlist_.node_ids.end()) {
      const auto& node = netlist_.nodes[found->second];
      if (node.scope == 0 && node.scan_interface) {
        interface = &*node.scan_interface;
      }
    } else if (target == "unnamed" && implicit_tap_client_) {
      interface = &*implicit_tap_client_;
    }
    if (!interface || interface->kind != ScanInterfaceKind::kClientTap ||
        !interface->chains.empty()) {
      fail();
    }
    const std::map<std::string, std::string> roles = {
        {"ScanInPort", "tap_scan_in"},
        {"ScanOutPort", "tap_scan_out"},
        {"TMSPort", "tap_scan_mode"},
        {"TCKPort", "tap_scan_clock"},
        {"TRSTPort", "tap_scan_reset"}};
    std::map<std::string, size_t> pins;
    for (const auto& pin : interface->ports) {
      if (pin.node == kMissing || pin.inverted) fail();
      const auto& node = netlist_.nodes.at(pin.node);
      const auto role = roles.find(node.kind);
      if (node.scope != 0 || node.Width() != 1 || pin.index != node.left ||
          role == roles.end() || !pins.emplace(role->second, pin.node).second) {
        fail();
      }
    }
    for (const auto* role :
         {"tap_scan_in", "tap_scan_out", "tap_scan_mode", "tap_scan_clock"}) {
      if (!pins.count(role)) fail();
    }
    const std::string* matched = nullptr;
    for (const auto& [name, tap] : netlist_.taps) {
      if (std::includes(tap.pins.begin(), tap.pins.end(), pins.begin(),
                        pins.end())) {
        if (matched) fail();
        matched = &name;
      }
    }
    if (!matched) fail();
    return *matched;
  }

  struct ConcretePath {
    BitReference input;
    std::vector<std::pair<size_t, bool>> registers;
    bool inverted = false;
    size_t width = 0;
  };
  struct ParallelRawField {
    BitReference output;
    ConcretePath path;
  };
  struct ParallelRawProfile {
    size_t client = kMissing;
    std::map<std::string, ParallelRawField> fields;
  };
  bool PermanentlyEnabled(const NetlistNode& node) const {
    const auto enable = node.inputs.find("Enable");
    if (enable == node.inputs.end()) return true;
    const auto& bit = enable->second.at(0);
    return bit.node == kMissing && bit.virtual_signal == VirtualSignal::kNone &&
           state_.Read(bit) == '1';
  }
  bool ParallelRawTarget(const Operation& operation) const {
    if (operation.arguments.empty()) return false;
    const size_t target = operation.arguments[0] == "-ir" ? 1 : 0;
    if (target >= operation.arguments.size()) return false;
    const auto found = netlist_.node_ids.find(operation.arguments[target]);
    if (found == netlist_.node_ids.end()) return false;
    const auto& node = netlist_.nodes[found->second];
    return node.scan_interface &&
           node.scan_interface->kind == ScanInterfaceKind::kClient &&
           !node.scan_interface->chains.empty();
  }
  const ParallelRawProfile& ParallelRawPaths() {
    if (parallel_raw_profile_) return *parallel_raw_profile_;
    const auto fail = [] {
      throw std::runtime_error(
          "parallel raw scan requires fixed disjoint root chains and direct "
          "common controls");
    };
    if (!netlist_.taps.empty() || registers_.empty()) {
      fail();
    }
    const auto interfaces = EffectiveScanInterfaces(netlist_);
    if (interfaces.size() != 1 || interfaces[0].scope != 0 ||
        interfaces[0].interface.kind != ScanInterfaceKind::kClient ||
        interfaces[0].interface.chains.empty()) {
      fail();
    }
    ParallelRawProfile profile;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.constants.count("iApplyEndState") ||
          node.model == ModelKind::kAccessLink ||
          (node.model == ModelKind::kRegister && node.kind != "ScanRegister" &&
           node.kind != "DataRegister") ||
          (node.kind == "DataRegister" &&
           node.inputs.count("WriteDataSource"))) {
        fail();
      }
      if (node.scan_interface) {
        if (profile.client != kMissing ||
            node.scan_interface->kind != ScanInterfaceKind::kClient) {
          fail();
        }
        profile.client = id;
      }
      if (node.reset && node.reset->node != kMissing) {
        const auto& reset = netlist_.nodes.at(node.reset->node);
        if (reset.kind != "ResetPort" || reset.scope != 0 ||
            reset.Width() != 1 || !reset.inputs.empty()) {
          fail();
        }
      }
    }
    if (profile.client == kMissing) fail();
    const auto& interface = *netlist_.nodes[profile.client].scan_interface;
    const std::set<std::string> kinds{"SelectPort",  "CaptureEnPort",
                                      "ShiftEnPort", "UpdateEnPort",
                                      "TCKPort",     "ResetPort"};
    std::set<std::string> controls;
    for (const auto& bit : interface.ports) {
      if (bit.node == kMissing || bit.inverted) fail();
      const auto& node = netlist_.nodes.at(bit.node);
      if (!kinds.count(node.kind) || !node.inputs.empty() ||
          bit.index < std::min(node.left, node.right) ||
          bit.index > std::max(node.left, node.right) ||
          (node.kind != "SelectPort" &&
           (node.Width() != 1 || !controls.insert(node.kind).second))) {
        fail();
      }
    }
    std::map<Key, size_t> outputs;
    for (size_t root : roots_) {
      const auto& bit = graph_.at(root).bit;
      if (!outputs.emplace(Key{bit.node, bit.index}, root).second) fail();
    }
    std::set<Key> inputs, returned;
    std::set<size_t> covered;
    size_t total = 0;
    for (const auto& chain : interface.chains) {
      BitReference input, output;
      bool found_input = false, found_output = false;
      for (const auto& bit : chain.ports) {
        if (bit.node == kMissing || bit.inverted) fail();
        const auto& node = netlist_.nodes.at(bit.node);
        if (node.kind == "ScanInPort" && !found_input && node.inputs.empty()) {
          input = bit;
          found_input = true;
        } else if (node.kind == "ScanOutPort" && !found_output) {
          output = bit;
          found_output = true;
        } else {
          fail();
        }
      }
      if (!found_input || !found_output ||
          !inputs.emplace(input.node, input.index).second ||
          !returned.emplace(output.node, output.index).second) {
        fail();
      }
      const auto root = outputs.find({output.node, output.index});
      if (root == outputs.end()) fail();
      size_t vertex = root->second;
      std::set<size_t> visited;
      while (!graph_.at(vertex).input) {
        if (!visited.insert(vertex).second) fail();
        const auto& current = graph_[vertex];
        if (current.bit.node == kMissing) fail();
        const auto& node = netlist_.nodes.at(current.bit.node);
        if (node.model == ModelKind::kLogic || !PermanentlyEnabled(node) ||
            current.edges.size() != 1 || current.edges[0].choice != kMissing) {
          fail();
        }
        vertex = current.edges[0].next;
      }
      auto path = TraceSerialPath(state_, root->second, false);
      if (path.input.node != input.node || path.input.index != input.index ||
          path.width == 0 || path.width > 1048576 - total) {
        fail();
      }
      total += path.width;
      for (const auto& [id, suffix] : path.registers) {
        if (!covered.insert(id).second) fail();
      }
      if (!profile.fields
               .emplace(chain.name, ParallelRawField{output, std::move(path)})
               .second) {
        fail();
      }
    }
    if (covered.size() != registers_.size()) fail();
    parallel_raw_profile_ = std::move(profile);
    return *parallel_raw_profile_;
  }
  Operation NormalizeParallelRaw(const Operation& operation,
                                 bool defer_length) {
    const auto& profile = ParallelRawPaths();
    auto result = pattern::NormalizeScan(context_, operation);
    const auto fields = ReadScanFields(result);
    if (fields.instruction) {
      throw std::runtime_error(
          "parallel raw -ir requires a client TAP interface");
    }
    const auto found = profile.fields.find(fields.chain);
    if (result.arguments[fields.target] !=
            netlist_.nodes[profile.client].name ||
        found == profile.fields.end()) {
      throw std::runtime_error(
          "parallel raw scan requires a valid client chain");
    }
    if (!defer_length && result.arguments[fields.length] !=
                             std::to_string(found->second.path.width)) {
      throw std::runtime_error(
          "raw scan length differs from the modeled parallel chain length");
    }
    return result;
  }
  void CheckRawControls(const std::map<size_t, ScanControl>& controls,
                        const std::set<size_t>& active,
                        const std::string& phase) const {
    for (const auto& [id, control] : controls) {
      const bool loaded = active.count(id);
      if ((loaded && control.select != '1') ||
          control.capture != (loaded && phase == "capture" ? '1' : '0') ||
          control.shift != (loaded && phase == "shift" ? '1' : '0') ||
          control.update != (loaded && phase == "update" ? '1' : '0')) {
        throw std::runtime_error(
            "raw scan requires unconditional native control events for its "
            "route");
      }
    }
  }
  std::vector<Operation> ApplyParallelRawScans(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& preserved,
      std::set<size_t>* assigned, const RawObservation& observe) {
    const auto& profile = ParallelRawPaths();
    std::map<std::string, Operation> latest;
    size_t queued_bits = 0;
    for (const auto& operation : operations) {
      auto scan = NormalizeParallelRaw(operation, true);
      const auto fields = ReadScanFields(scan);
      const auto previous = latest.find(fields.chain);
      const size_t replaced =
          previous == latest.end()
              ? 0
              : previous->second
                        .arguments[ReadScanFields(previous->second).input]
                        .size() -
                    2;
      queued_bits =
          queued_bits - replaced + scan.arguments[fields.input].size() - 2;
      if (queued_bits > 1048576) {
        throw std::runtime_error("raw scan queued payload resource limit");
      }
      latest.insert_or_assign(fields.chain, std::move(scan));
    }
    if (latest.empty()) throw std::runtime_error("raw scan queue is empty");
    for (auto& [name, scan] : latest) {
      scan = NormalizeParallelRaw(scan, false);
    }
    if (global_resets_ != "00") {
      throw std::runtime_error(
          "modeled raw scan requires an explicit iReset first");
    }
    for (const auto& node : netlist_.nodes) {
      if (node.model == ModelKind::kRegister && node.reset &&
          state_.Read(*node.reset) != '0') {
        throw std::runtime_error("raw scan requires inactive direct resets");
      }
    }
    std::set<size_t> active, written;
    std::map<size_t, std::string> loads;
    std::vector<Operation> result;
    result.reserve(profile.fields.size());
    for (const auto& [name, field] : profile.fields) {
      const auto& path = field.path;
      auto found = latest.find(name);
      Operation scan;
      if (found != latest.end()) {
        scan = found->second;
      } else {
        const auto& source = operations.front();
        scan = {source.command,  {},
                source.origin,   source.call_stack,
                source.callback, source.callback_execution};
        std::string input(path.width, 'x');
        size_t offset = path.width;
        for (const auto& [id, suffix] : path.registers) {
          offset -= netlist_.nodes[id].Width();
          input.replace(offset, netlist_.nodes[id].Width(),
                        InvertBits(fill_.at(id), path.inverted != suffix));
        }
        scan.arguments = {netlist_.nodes[profile.client].name,
                          "-chain",
                          name,
                          std::to_string(path.width),
                          "-si",
                          "0b" + input,
                          "-so",
                          "0b" + std::string(path.width, 'x'),
                          "-stable"};
        scan.raw_history_omitted = true;
      }
      const auto fields = ReadScanFields(scan);
      const auto input = scan.arguments[fields.input].substr(2);
      size_t offset = path.width;
      for (const auto& [id, suffix] : path.registers) {
        const auto width = netlist_.nodes[id].Width();
        offset -= width;
        loads.emplace(id, InvertBits(input.substr(offset, width),
                                     path.inverted != suffix));
        active.insert(id);
        if (found != latest.end()) written.insert(id);
      }
      result.push_back(std::move(scan));
    }
    auto desired = DesiredPreserved(preserved, {}, false, {});
    auto held = preserved;
    for (auto& [id, mask] : desired) {
      const auto& node = netlist_.nodes.at(id);
      if (node.model == ModelKind::kPort) {
        held.erase(id);
        continue;
      }
      if (node.kind != "ScanRegister") {
        throw std::runtime_error(
            "raw scan reservations require ScanRegister storage");
      }
      if (!written.count(id)) continue;
      for (size_t bit = 0; bit < mask.size(); ++bit) {
        if (mask[bit] == 'x') continue;
        if (loads.at(id)[bit] == 'x') {
          throw std::runtime_error(
              "raw assignment of reserved resource is unknown: " + node.name);
        }
        mask[bit] = loads.at(id)[bit];
      }
    }
    NetworkState replay(state_);
    replay.TakeControlEvents();
    replay.TakeResetEvents();
    const auto check = [&](const NetworkState& current) {
      CheckPreserved(current, held, desired);
    };
    const auto controls = [&](const std::string& phase) {
      auto value = ClientControls(&replay, active, phase, {}, {}, check);
      CheckRawControls(value, active, phase);
      return value;
    };
    check(replay);
    replay.Clock(controls("capture"), true, check);
    check(replay);
    std::map<std::string, std::string> captured;
    if (observe) {
      for (const auto& [name, operation] : latest) {
        const auto& path = profile.fields.at(name).path;
        std::string bits(path.width, 'x');
        size_t offset = path.width;
        for (const auto& [id, suffix] : path.registers) {
          const auto width = netlist_.nodes[id].Width();
          offset -= width;
          bits.replace(offset, width,
                       InvertBits(replay.Value(id, true), suffix));
        }
        captured.emplace(name, std::move(bits));
      }
    }
    std::map<size_t, std::string> inputs;
    for (const auto& operation : result) {
      const auto fields = ReadScanFields(operation);
      const auto& path = profile.fields.at(fields.chain).path;
      const auto& node = netlist_.nodes[path.input.node];
      auto entry = inputs.find(path.input.node);
      if (entry == inputs.end()) {
        entry = inputs.emplace(path.input.node, replay.Value(path.input.node))
                    .first;
      }
      entry->second.at(Offset(node, path.input.index)) =
          operation.arguments[fields.input].at(2);
    }
    for (const auto& [id, bits] : inputs) replay.Drive(id, bits);
    replay.ShiftComplete(loads, controls("shift"));
    check(replay);
    replay.Clock(controls("update"), false, check);
    check(replay);
    for (const auto& [id, bits] : ClientPins("idle")) replay.Drive(id, bits);
    replay.Reset();
    check(replay);
    auto fill = fill_;
    for (const auto& [id, bits] : loads) {
      for (size_t bit = 0; bit < bits.size(); ++bit) {
        if (bits[bit] != 'x') fill.at(id)[bit] = bits[bit];
      }
    }
    replay.TakeControlEvents();
    replay.TakeResetEvents();
    state_.Restore(replay);
    fill_ = std::move(fill);
    if (assigned) *assigned = std::move(written);
    for (const auto& [name, operation] : latest) {
      if (observe) observe(operation, captured.at(name));
    }
    return result;
  }
  ConcretePath DeviceScanPath(const NetworkState& state,
                              const TapRuntimeModel& tap, bool instruction) {
    auto snapshot = state;
    snapshot.SetTapOutput(tap.ir_select, instruction ? '1' : '0');
    const auto port = [&](size_t id) {
      return ids_.at({id, netlist_.nodes[id].left});
    };
    // An inserted controller's instruments can connect directly to the root
    // TDI, without passing through the controller instance's input port.
    const auto input =
        netlist_.taps.size() == 1 ? tap.pins.at("tap_scan_in") : tap.scan_input;
    auto path =
        TraceSerialPath(snapshot, port(tap.scan_output), true, port(input));
    if (path.input.node != input || path.registers.empty()) {
      throw std::runtime_error("incomplete serial path through cascaded TAP");
    }
    std::set<size_t> seen;
    for (const auto& [id, inverted] : path.registers) {
      const auto owner = register_taps_.find(id);
      if (owner == register_taps_.end() ||
          owner->second != tap.instruction_register ||
          !seen.insert(id).second ||
          instruction != (id == tap.instruction_register)) {
        throw std::runtime_error(
            "ambiguous register ownership in cascaded TAP path");
      }
    }
    return path;
  }

  std::vector<std::string> TapPrefix(const std::string& name) const {
    std::vector<std::string> members{name};
    while (const auto& parent =
               netlist_.taps.at(members.back()).serial_predecessor) {
      members.push_back(*parent);
    }
    std::reverse(members.begin(), members.end());
    return members;
  }
  ConcretePath CascadePath(const std::string& name, bool instruction) {
    const auto& tap = netlist_.taps.at(name);
    auto path = DeviceScanPath(state_, tap, instruction);
    if (path.width > 1024 * 1024) {
      throw std::runtime_error("cascaded TAP scan length exceeds bit limit");
    }
    auto parent = tap.serial_predecessor;
    while (parent) {
      const auto& upstream = netlist_.taps.at(*parent);
      parent = upstream.serial_predecessor;
      const auto prefix = DeviceScanPath(state_, upstream, instruction);
      if (prefix.width > 1024 * 1024 - path.width) {
        throw std::runtime_error("cascaded TAP scan length exceeds bit limit");
      }
      for (const auto& [id, inverted] : prefix.registers) {
        path.registers.emplace_back(id, inverted != path.inverted);
      }
      path.width += prefix.width;
      path.inverted = path.inverted != prefix.inverted;
    }
    const size_t input = tap.pins.at("tap_scan_in");
    path.input = {input, netlist_.nodes[input].left};
    return path;
  }
  ConcretePath RawTapPath(bool instruction = false, bool preserve_cause = false,
                          const std::string* lane = nullptr) {
    const auto& name = lane ? *lane : netlist_.taps.begin()->first;
    const auto& tap = netlist_.taps.at(name);
    if (!tap_ready_) {
      throw std::runtime_error("TAP raw data scan requires iReset first");
    }
    if (!netlist_.serial_taps.empty()) return CascadePath(name, instruction);
    const auto fail = [] {
      throw std::runtime_error(
          "raw TAP data requires a known complete register route");
    };
    if (!instruction) {
      const auto bypass = execution_->SelectedBuiltinBypass(name);
      if (bypass) {
        const auto input = tap.pins.at("tap_scan_in");
        return {
            {input, netlist_.nodes[input].left}, {{*bypass, false}}, false, 1};
      }
    }
    auto snapshot = state_;
    snapshot.SetTapOutput(tap.ir_select, instruction ? '1' : '0');
    const auto output = tap.pins.at("tap_scan_out");
    ConcretePath path;
    try {
      path = TraceSerialPath(
          snapshot, ids_.at({output, netlist_.nodes[output].left}), true);
    } catch (const std::runtime_error& error) {
      if (preserve_cause) {
        throw std::runtime_error(
            std::string("physical TAP route is incomplete: ") + error.what());
      }
      fail();
    }
    const auto input = tap.pins.at("tap_scan_in");
    if (path.registers.empty() || path.width > 1024 * 1024 ||
        Key{path.input.node, path.input.index} !=
            Key{input, netlist_.nodes[input].left}) {
      fail();
    }
    if (instruction) {
      if (path.registers.size() != 1 ||
          path.registers.front().first != tap.instruction_register ||
          path.width != netlist_.nodes[tap.instruction_register].Width()) {
        fail();
      }
    } else {
      const auto active = execution_->ActiveDataRegisters(name);
      for (const auto& [id, suffix] : path.registers) {
        const auto found = active.find(id);
        if (found == active.end() || found->second != '1') fail();
      }
    }
    return path;
  }
  Operation NormalizeTapScan(const Operation& operation, bool defer_length) {
    const bool instruction =
        !operation.arguments.empty() && operation.arguments[0] == "-ir";
    auto data = operation;
    if (instruction) data.arguments.erase(data.arguments.begin());
    if (data.arguments.size() < 2) {
      throw std::runtime_error("raw TAP scan requires client and length");
    }
    const auto& lane = RawTapClient(data.arguments[0]);
    auto normalized = pattern::NormalizeScan(context_, data.arguments[0], data);
    if (!defer_length) {
      const auto width =
          instruction && netlist_.serial_taps.empty()
              ? netlist_.nodes[netlist_.taps.at(lane).instruction_register]
                    .Width()
              : RawTapPath(instruction, false, &lane).width;
      if (normalized.arguments[1] != std::to_string(width)) {
        throw std::runtime_error(
            "raw TAP scan length differs from bound register length");
      }
    }
    if (instruction) {
      normalized.arguments.insert(normalized.arguments.begin(), "-ir");
    }
    return normalized;
  }
  struct RawTapRequest {
    std::string lane;
    Operation operation;
    bool instruction = false;
    std::vector<Operation> accesses;
    size_t width = 0;
    std::set<size_t> assigned;
    std::optional<size_t> permitted;
    std::map<std::string, std::string> loads, expected;
    std::string input, output;
    struct Returned {
      size_t id, begin;
      bool inverted;
    };
    std::vector<Returned> returned;
  };
  std::optional<RawTapRequest> TapScans(
      const std::vector<Operation>& operations) {
    const auto ir = [](const auto& operation) {
      return !operation.arguments.empty() && operation.arguments[0] == "-ir";
    };
    if (operations.empty()) return std::nullopt;
    const bool instruction =
        std::any_of(operations.begin(), operations.end(), ir);
    if (!instruction && netlist_.taps.empty()) return std::nullopt;
    RawTapRequest request;
    request.instruction = instruction;
    const size_t offset = instruction ? 1 : 0;
    std::vector<std::string> widths;
    for (const auto& operation : operations) {
      if (ir(operation) != instruction) {
        throw std::runtime_error("mixed raw IR and data scans are unsupported");
      }
      auto normalized = NormalizeTapScan(operation, true);
      widths.push_back(normalized.arguments[1 + offset]);
      if (!request.operation.arguments.empty() &&
          request.operation.arguments[offset] != normalized.arguments[offset]) {
        throw std::runtime_error("overlapping raw TAP client interfaces");
      }
      request.operation = std::move(normalized);
    }
    request.lane = RawTapClient(request.operation.arguments[offset]);
    const auto& tap = netlist_.taps.at(request.lane);
    ConcretePath path;
    if (!netlist_.serial_taps.empty()) {
      path = RawTapPath(instruction, false, &request.lane);
    } else if (instruction) {
      path.registers = {{tap.instruction_register, false}};
      path.width = netlist_.nodes[tap.instruction_register].Width();
    } else {
      path = RawTapPath(false, false, &request.lane);
    }
    for (const auto& width : widths) {
      if (width != std::to_string(path.width)) {
        throw std::runtime_error(
            "raw TAP scan length differs from bound register length");
      }
    }
    request.width = path.width;
    const auto input = request.operation.arguments[3 + offset].substr(2);
    const auto expected = request.operation.arguments[5 + offset].substr(2);
    size_t begin = path.width;
    for (const auto& [id, suffix] : path.registers) {
      if (tap_data_registers_.count(id)) {
        if (netlist_.serial_taps.empty() && path.registers.size() != 1) {
          throw std::runtime_error(
              "mixed builtin raw TAP paths are unsupported");
        }
        request.permitted = id;
      }
      request.assigned.insert(id);
      const auto& node = netlist_.nodes[id];
      begin -= node.Width();
      request.returned.push_back({id, begin, suffix});
      const auto load = InvertBits(input.substr(begin, node.Width()),
                                   path.inverted != suffix);
      const auto compare =
          InvertBits(expected.substr(begin, node.Width()), suffix);
      request.loads.emplace(node.name, load);
      request.expected.emplace(node.name, compare);
      for (const auto& [command, bits] :
           std::vector<std::pair<std::string, std::string>>{
               {"iWrite", load}, {"iRead", compare}}) {
        auto access = request.operation;
        access.command = command;
        access.arguments = {node.name, "0b" + bits};
        request.accesses.push_back(std::move(access));
      }
    }
    const auto endpoint = [&](const std::string& role) {
      const auto& node = netlist_.nodes[tap.pins.at(role)];
      return node.name +
             (node.indexed ? "[" + std::to_string(node.left) + "]" : "");
    };
    request.input = endpoint("tap_scan_in");
    request.output = endpoint("tap_scan_out");
    return request;
  }
  std::vector<ScanStep> ApplyTapScan(
      const RawTapRequest& request,
      const std::map<size_t, std::string>& preserved,
      const RawObservation& observe, bool physical, bool together) {
    InvalidateRawRoute();
    const size_t offset = request.instruction ? 1 : 0;
    if (request.operation.arguments[3 + offset].find('x') !=
        std::string::npos) {
      if (physical || netlist_.taps.size() > 1) {
        throw std::runtime_error("physical raw TAP scan input must be binary");
      }
      return ApplyLiteralTapScan(request, preserved, observe);
    }
    std::map<size_t, std::string> captured;
    if (observe) {
      for (const auto& item : request.returned) {
        captured.emplace(item.id,
                         std::string(netlist_.nodes[item.id].Width(), '?'));
      }
    }
    const Observation sample =
        observe ? Observation{[&](const auto& bits, const auto& values) {
          for (size_t i = 0; i < bits.size(); ++i) {
            const auto found = captured.find(bits[i].node);
            if (found == captured.end()) continue;
            const auto& node = netlist_.nodes[bits[i].node];
            const auto offset = static_cast<size_t>(
                node.left >= node.right ? node.left - bits[i].index
                                        : bits[i].index - node.left);
            if (found->second[offset] == '?') found->second[offset] = values[i];
          }
        }}
                : Observation{};
    std::vector<ScanStep> steps;
    const auto& owner = netlist_.taps.at(request.lane);
    const auto device_id = owner.data_registers.find("DEVICE_ID");
    const bool internal =
        physical && netlist_.taps.size() == 1 && owner.inserted_controller &&
        (request.instruction ||
         (device_id != owner.data_registers.end() &&
          request.permitted == device_id->second) ||
         execution_->SelectedBuiltinBypass(request.lane) != std::nullopt);
    if (netlist_.taps.size() > 1 || internal) {
      if (!internal && !state_.DataRegisters().order.empty()) {
        throw std::runtime_error(
            "targeted raw TAP scan requires scan-only storage");
      }
      if (!end_states_.empty()) {
        throw std::runtime_error(
            "targeted raw TAP scan cannot use iApplyEndState");
      }
      std::map<size_t, std::string> goals, expected;
      for (const auto id : request.assigned) {
        const auto& name = netlist_.nodes[id].name;
        goals.emplace(id, request.loads.at(name));
        expected.emplace(id, request.expected.at(name));
      }
      const auto desired =
          DesiredPreserved(preserved, {}, true, request.accesses);
      auto native = TryNativeTapScan(
          goals, expected, request.assigned, together, preserved, desired, true,
          request.permitted, sample, &request.lane,
          internal ? InsertedScan::kInternal : InsertedScan::kNone, true);
      if (!native) {
        throw std::runtime_error(
            "targeted raw TAP scan requires one exact CSU");
      }
      steps = std::move(*native);
    } else {
      steps = Apply(request.accesses, false, preserved, true, request.permitted,
                    physical, sample);
    }
    InvalidateRawRoute();
    if (observe) {
      std::string actual(request.width, '?');
      for (const auto& item : request.returned) {
        actual.replace(item.begin, captured.at(item.id).size(),
                       InvertBits(captured.at(item.id), item.inverted));
      }
      if (actual.find('?') != std::string::npos) {
        throw std::runtime_error("raw TAP replay did not observe every bit");
      }
      observe(request.operation, actual);
    }
    return steps;
  }
  std::vector<ScanStep> ApplyLiteralTapScan(
      const RawTapRequest& request,
      const std::map<size_t, std::string>& preserved,
      const RawObservation& observe) {
    const auto fail = [] {
      throw std::runtime_error(
          "literal raw TAP input requires one qualified exact CSU");
    };
    if (!NativeTapShape()) fail();
    ConcretePath path;
    if (request.instruction) {
      const auto input = tap_->pins.at("tap_scan_in");
      path.input = {input, netlist_.nodes[input].left};
      path.registers = {{tap_->instruction_register, false}};
      path.width = request.width;
    } else {
      path = RawTapPath();
    }
    if (!NativeTapControls(path)) fail();
    const auto end_goals = EndGoals(request.accesses);
    const auto desired =
        DesiredPreserved(preserved, end_goals, true, request.accesses);
    for (const auto& [name, bits] : request.loads) {
      const auto held = preserved.find(netlist_.node_ids.at(name));
      if (held == preserved.end()) continue;
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] == 'x' && held->second[i] != 'x') {
          throw std::runtime_error(
              "raw assignment of reserved resource is unknown: " + name);
        }
      }
    }
    // Reuse ordinary validation on a disposable binary proof, never its fill.
    Impl proof(*this);
    const Observation proof_observer =
        observe ? Observation{[](const auto&, const auto&) {}} : Observation{};
    const auto steps = proof.Apply(request.accesses, false, preserved, true,
                                   request.permitted, false, proof_observer);
    if (steps.size() != 1) fail();
    auto step = steps.front();
    const size_t offset = request.instruction ? 1 : 0;
    const auto input = request.operation.arguments[3 + offset].substr(2);
    const auto output = request.operation.arguments[5 + offset].substr(2);
    const std::string serial(input.rbegin(), input.rend());
    if (step.instruction != request.instruction || !step.lanes.empty() ||
        step.input != request.input || step.output != request.output ||
        step.loads.size() != request.loads.size() ||
        step.writes != step.loads || step.expected != request.expected ||
        step.serial.size() != serial.size() ||
        step.serial_expected != std::string(output.rbegin(), output.rend())) {
      fail();
    }
    for (const auto& [name, bits] : request.loads) {
      const auto found = step.loads.find(name);
      if (found == step.loads.end() || found->second.size() != bits.size()) {
        fail();
      }
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != 'x' && bits[i] != found->second[i]) fail();
      }
    }
    for (size_t i = 0; i < serial.size(); ++i) {
      if (serial[i] != 'x' && serial[i] != step.serial[i]) fail();
    }
    step.loads = step.writes = request.loads;
    step.serial = serial;
    auto run = std::make_unique<TapExecution>(*execution_);
    run->TakeControlEvents();
    run->TakeResetEvents();
    auto held = preserved;
    const auto check = [&](const NetworkState& state) {
      CheckPreserved(state, held, desired);
    };
    check(run->State());
    std::map<size_t, ScanControl> controls;
    for (const auto& [id, suffix] : path.registers) {
      controls.emplace(id, ScanControl{'1', '0', '0', '1'});
    }
    const std::vector<std::pair<BitReference, ScanLane>> lanes = {
        {path.input,
         {step.input, step.output, step.serial, step.serial_expected}}};
    std::string actual(request.width, '?');
    const auto sample = [&](size_t tick, const NetworkState&) {
      if (observe) {
        actual[request.width - 1 - tick] =
            run->ReadTdo(netlist_.taps.begin()->first);
      }
    };
    const auto [writable, reset_held] =
        ReplayTapStep(step, lanes, controls, run.get(), check, sample);
    if (!run->TakeResetEvents().empty()) fail();
    for (const auto& [id, control] : controls) {
      if (!writable.count(id) ||
          run->State().Value(id) != request.loads.at(netlist_.nodes[id].name)) {
        fail();
      }
    }
    for (const auto& [id, bits] : end_goals) {
      if (Masked(run->State().Value(id), bits) != bits) fail();
    }
    auto fill = fill_;
    for (const auto& [id, bits] : end_states_) {
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != 'x') fill.at(id)[i] = bits[i];
      }
    }
    for (const auto& [name, bits] : request.loads) {
      auto& retained = fill.at(netlist_.node_ids.at(name));
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != 'x') retained[i] = bits[i];
      }
    }
    run->TakeControlEvents();
    state_.Restore(run->State());
    execution_ = std::move(run);
    fill_ = std::move(fill);
    InvalidateRawRoute();
    if (observe) observe(request.operation, actual);
    return {std::move(step)};
  }
  void CheckRawTapStable(const RawTapRequest& request) {
    if (request.instruction ||
        request.operation.arguments.back() != "-stable") {
      return;
    }
    try {
      if (RawTapPath(false, false, &request.lane).width == request.width) {
        return;
      }
    } catch (const std::runtime_error&) {
      // Unsupported/unknown post-route cannot establish the stable contract.
    }
    throw std::runtime_error(
        "raw TAP stable data route requires unchanged length");
  }
  Operation NormalizeScan(const Operation& operation,
                          bool defer_length = false) {
    if (operation.arguments.empty()) {
      throw std::runtime_error("raw scan has no target");
    }
    if (ParallelRawTarget(operation)) {
      return NormalizeParallelRaw(operation, defer_length);
    }
    if (operation.arguments[0] == "-ir" || !netlist_.taps.empty()) {
      return NormalizeTapScan(operation, defer_length);
    }
    if (defer_length) {
      const auto& root = RawTemplate();
      const auto found = netlist_.node_ids.find(operation.arguments[0]);
      if (found == netlist_.node_ids.end()) {
        throw std::runtime_error("raw scan target is not a client interface: " +
                                 operation.arguments[0]);
      }
      if (found->second != root.client) RawClientPorts(found->second);
      return pattern::NormalizeScan(context_, operation.arguments[0],
                                    operation);
    }
    const auto& slice = RawSubchain(operation.arguments[0]);
    const auto result =
        pattern::NormalizeScan(context_, operation.arguments[0], operation);
    if (result.arguments[1] != std::to_string(slice.width)) {
      throw std::runtime_error(
          "raw scan length differs from the modeled chain length");
    }
    return result;
  }
  std::map<std::string, Operation> RawRequests(
      const std::vector<Operation>& operations, bool defer_length = false) {
    if (operations.empty()) throw std::runtime_error("raw scan queue is empty");
    std::map<std::string, Operation> latest;
    size_t queued = 0;
    for (const auto& operation : operations) {
      auto normalized = NormalizeScan(operation, defer_length);
      const auto old = latest.find(normalized.arguments[0]);
      if (old != latest.end()) queued -= old->second.arguments[3].size() - 2;
      queued += normalized.arguments[3].size() - 2;
      if (queued > 1024 * 1024) {
        throw std::runtime_error("raw scan queued payload resource limit");
      }
      latest[normalized.arguments[0]] = std::move(normalized);
    }
    return latest;
  }
  std::vector<ScanStep> PrepareScans(
      const std::map<std::string, Operation>& requests,
      const std::map<size_t, std::string>& preserved) {
    const auto& root = RawTemplate();
    std::set<size_t> required;
    std::vector<Operation> operations;
    for (const auto& [name, operation] : requests) {
      operations.push_back(operation);
      const auto id = netlist_.node_ids.at(name);
      if (id == root.client) continue;
      const auto [input, output] = RawClientPorts(id);
      RawProfile local;
      local.client = id;
      local.input = input;
      local.output = output;
      local.dynamic = true;
      for (const auto& [reg, suffix] : RawRoute(local, state_).registers) {
        required.insert(reg);
      }
    }
    if (required.empty()) return {};
    for (size_t id : registers_) {
      const auto& reset = netlist_.nodes[id].reset;
      if (reset && state_.Read(*reset) != '0') {
        throw std::runtime_error(
            "raw preparation requires inactive bound reset sources");
      }
    }
    auto prefix = TryGreedy(operations, {}, required, false, preserved,
                            preserved, false, false, true);
    if (!prefix) {
      throw std::runtime_error(
          "raw child preparation requires reachable unreserved parent "
          "controls");
    }
    InvalidateRawRoute();
    return std::move(*prefix);
  }
  Operation ApplyScans(const std::vector<Operation>& operations,
                       const std::map<size_t, std::string>& preserved,
                       std::set<size_t>* assigned,
                       const RawObservation& observe = {},
                       const std::vector<Operation>& opaque_scans = {}) {
    const auto latest = RawRequests(operations);
    std::map<size_t, std::pair<size_t, std::string>> intervals;
    for (const auto& request : latest) {
      const auto& name = request.first;
      const auto& slice = RawSubchain(name);
      const auto next = intervals.lower_bound(slice.offset);
      const auto conflict = [&](const std::string& other) {
        throw std::runtime_error("overlapping raw scan interfaces: " + name +
                                 " and " + other);
      };
      if (next != intervals.end() && next->first < slice.offset + slice.width) {
        conflict(next->second.second);
      }
      if (next != intervals.begin()) {
        const auto previous = std::prev(next);
        if (previous->second.first > slice.offset) {
          conflict(previous->second.second);
        }
      }
      intervals.emplace(slice.offset,
                        std::make_pair(slice.offset + slice.width, name));
    }
    const auto& root = RawChain();
    std::string input(root.width, 'x'), expected(root.width, 'x');
    for (size_t i = 0; i < root.registers.size(); ++i) {
      const auto [id, suffix] = root.registers[i];
      input.replace(root.offsets[i], netlist_.nodes[id].Width(),
                    InvertBits(fill_.at(id), root.inverted != suffix));
    }
    for (const auto& scan : opaque_scans) {
      const auto& slice = RawSubchain(scan.arguments[0]);
      input.replace(
          slice.offset, slice.width,
          InvertBits(scan.arguments[3].substr(2), slice.input_inverted));
    }
    bool stable = true;
    std::set<size_t> stable_clients;
    std::set<size_t> explicit_registers;
    for (const auto& [name, operation] : latest) {
      const auto& slice = RawSubchain(name);
      if (!preserved.empty() || assigned) {
        const auto client = netlist_.node_ids.at(name);
        const size_t first =
            client == root.client ? 0 : raw_segments_.at(client).first;
        const size_t count = client == root.client
                                 ? root.registers.size()
                                 : raw_segments_.at(client).count;
        for (size_t i = 0; i < count; ++i) {
          explicit_registers.insert(root.registers.at(first + i).first);
        }
      }
      input.replace(
          slice.offset, slice.width,
          InvertBits(operation.arguments[3].substr(2), slice.input_inverted));
      expected.replace(
          slice.offset, slice.width,
          InvertBits(operation.arguments[5].substr(2), slice.output_inverted));
      const bool claimed = operation.arguments.back() == "-stable";
      stable = stable && claimed;
      if (claimed) stable_clients.insert(netlist_.node_ids.at(name));
    }
    if (!opaque_scans.empty()) {
      stable = std::all_of(
          opaque_scans.begin(), opaque_scans.end(),
          [](const auto& scan) { return scan.arguments.back() == "-stable"; });
    }
    auto physical = operations.front();
    const auto root_request = latest.find(netlist_.nodes[root.client].name);
    physical.raw_history_omitted = root_request == latest.end() ||
                                   root_request->second.raw_history_omitted;
    physical.arguments = {netlist_.nodes[root.client].name,
                          std::to_string(root.width),
                          "-si",
                          "0b" + input,
                          "-so",
                          "0b" + expected};
    if (stable) physical.arguments.push_back("-stable");
    std::map<size_t, std::string> captured;
    std::vector<std::pair<size_t, bool>> returned;
    std::vector<size_t> offsets;
    std::map<std::string, RawSlice> slices;
    if (observe) {
      returned = root.registers;
      offsets = root.offsets;
      for (const auto& [id, suffix] : returned) captured.emplace(id, "");
      for (const auto& [name, operation] : latest) {
        slices.emplace(name, RawSubchain(name));
      }
    }
    const size_t width = root.width;
    std::shared_ptr<const RawProfile> history;
    if (root.dynamic) {
      history = std::make_shared<RawProfile>(root);
    }
    auto result =
        ReplayScan(physical, stable_clients, preserved, explicit_registers,
                   latest.count(netlist_.nodes[root.client].name) != 0, nullptr,
                   observe ? &captured : nullptr);
    raw_history_profile_ = std::move(history);
    result.modeled_history_route = raw_history_profile_;
    raw_history_segments_.clear();
    raw_history_work_ = 0;
    if (observe) {
      std::string actual(width, 'x');
      for (size_t i = 0; i < returned.size(); ++i) {
        const auto [id, suffix] = returned[i];
        actual.replace(offsets[i], captured.at(id).size(),
                       InvertBits(captured.at(id), suffix));
      }
      for (const auto& [name, operation] : latest) {
        const auto& slice = slices.at(name);
        auto observed = operation;
        observed.modeled_history_route = raw_history_profile_;
        observe(observed, InvertBits(actual.substr(slice.offset, slice.width),
                                     slice.output_inverted));
      }
    }
    if (assigned) *assigned = std::move(explicit_registers);
    return result;
  }
  bool RawPortLocksInvariant(const NetworkState& state,
                             const std::set<size_t>& active,
                             const std::string& input, size_t serial_input,
                             const std::map<size_t, std::string>& held,
                             const std::map<size_t, std::string>& desired) {
    if (std::none_of(held.begin(), held.end(), [&](const auto& entry) {
          return netlist_.nodes[entry.first].model == ModelKind::kPort &&
                 entry.second.find_first_not_of('x') != std::string::npos;
        })) {
      return true;
    }
    char serial = input.front();
    if (input.find_first_not_of(serial) != std::string::npos) serial = 'x';
    char shifted = serial;
    for (size_t id : active) {
      if (state.Value(id, true).find_first_not_of(shifted) !=
          std::string::npos) {
        shifted = 'x';
        break;
      }
    }
    Values values, shifts;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.model == ModelKind::kRegister || state.IsDriven(id)) {
        values.emplace(id, SymbolicValue::Literal(context_, state.Value(id)));
      }
      if (node.kind == "ScanRegister") {
        shifts.emplace(
            id,
            SymbolicValue::Literal(
                context_, active.count(id) ? std::string(node.Width(), shifted)
                                           : state.Value(id, true)));
      }
    }
    values.insert_or_assign(
        serial_input, SymbolicValue::Literal(context_, std::string(1, serial)));
    const auto before = ClientPins("shift", true);
    for (const auto& [id, bits] : ClientPins("shift")) {
      const auto& previous = before.at(id);
      values.insert_or_assign(
          id, SymbolicValue::Literal(
                  context_,
                  bits == previous ? bits : std::string(bits.size(), 'x')));
    }
    // Unknown shifts/pins overapproximate every intermediate serial snapshot.
    SymbolicNetwork proof(netlist_, context_, std::move(values), global_resets_,
                          &shifts);
    for (const auto& [id, mask] : held) {
      if (netlist_.nodes[id].model != ModelKind::kPort) continue;
      const auto actual = proof.Value(id);
      const auto matches =
          Matches(actual, SymbolicValue::Literal(context_, mask)) ||
          Matches(actual, SymbolicValue::Literal(context_, desired.at(id)));
      if (!matches.simplify().is_true()) return false;
    }
    return true;
  }
  void CheckRawResets() const {
    if (global_resets_ != "00") {
      throw std::runtime_error(
          "modeled raw scan requires an explicit iReset first");
    }
    for (const auto id : registers_) {
      const auto& node = netlist_.nodes[id];
      if (node.reset && state_.Read(*node.reset) != '0') {
        throw std::runtime_error("raw scan requires inactive direct resets");
      }
    }
  }
  Operation ReplayScan(
      const Operation& normalized, const std::set<size_t>& stable_clients,
      const std::map<size_t, std::string>& preserved,
      const std::set<size_t>& explicit_registers, bool root_request,
      const std::map<size_t, std::string>* exact_desired = nullptr,
      std::map<size_t, std::string>* captured = nullptr) {
    const auto& profile = RawChain();
    CheckRawResets();
    const auto input = normalized.arguments[3].substr(2);
    std::map<size_t, std::string> loads;
    std::set<size_t> active;
    size_t position = input.size();
    for (const auto& [id, suffix] : profile.registers) {
      const auto width = netlist_.nodes[id].Width();
      position -= width;
      auto bits = input.substr(position, width);
      if (profile.inverted != suffix) {
        for (char& bit : bits) {
          if (bit != 'x') bit = bit == '1' ? '0' : '1';
        }
      }
      loads.emplace(id, std::move(bits));
      active.insert(id);
    }
    auto desired = DesiredPreserved(preserved, {}, false, {});
    auto held = preserved;
    const auto check_feedback = [&](const NetworkState& current) {
      CheckPreserved(current, held, desired);
    };
    for (auto& [id, mask] : desired) {
      if (netlist_.nodes.at(id).kind != "ScanRegister") {
        if (netlist_.nodes.at(id).model == ModelKind::kPort) {
          // Explicit root effects leave port locks for later retargeting.
          if (root_request) held.erase(id);
          continue;
        }
        throw std::runtime_error(
            "raw scan reservations require ScanRegister storage");
      }
      if (exact_desired || !explicit_registers.count(id)) continue;
      const auto& bits = loads.at(id);
      for (size_t i = 0; i < mask.size(); ++i) {
        if (mask[i] == 'x') continue;
        if (bits[i] == 'x') {
          throw std::runtime_error(
              "raw assignment of reserved resource is unknown: " +
              netlist_.nodes[id].name);
        }
        mask[i] = bits[i];
      }
    }
    if (exact_desired) desired = *exact_desired;
    const bool port_locks =
        std::any_of(held.begin(), held.end(), [&](const auto& entry) {
          return netlist_.nodes[entry.first].model == ModelKind::kPort &&
                 entry.second.find_first_not_of('x') != std::string::npos;
        });
    NetworkState replay(state_);
    replay.TakeControlEvents();
    replay.TakeResetEvents();
    const auto controls = [&](NetworkState* trial, const std::string& phase,
                              const std::set<size_t>& phase_active) {
      // Resolve qualified forwarding once and copy shared held storage once per
      // phase. Primary pin reads stay live across ClientControls' clock edge.
      std::map<size_t, std::string> held_values;
      const auto read = [&](const BitReference& bit) {
        const auto& terminal = raw_control_terminals_.at({bit.node, bit.index});
        char value;
        if (terminal.node != kMissing &&
            netlist_.nodes[terminal.node].kind == "ScanRegister") {
          auto cached = held_values.find(terminal.node);
          if (cached == held_values.end()) {
            cached =
                held_values.emplace(terminal.node, trial->Value(terminal.node))
                    .first;
          }
          value = cached->second.at(
              Offset(netlist_.nodes[terminal.node], terminal.index));
        } else {
          auto direct = terminal;
          direct.inverted = false;
          value = trial->Read(direct);
        }
        if ((terminal.inverted != bit.inverted) && value != 'x') {
          value = value == '1' ? '0' : '1';
        }
        return value;
      };
      const auto check = [&](const NetworkState& state) {
        if (port_locks) CheckPreserved(state, held, desired);
      };
      auto result = ClientControls(trial, phase_active, phase, {}, read, check);
      CheckRawControls(result, phase_active, phase);
      return result;
    };
    CheckPreserved(replay, held, desired);
    replay.Clock(controls(&replay, "capture", active), true, check_feedback);
    CheckPreserved(replay, held, desired);
    if (captured) {
      // This certified native route shifts uninterrupted through pure
      // forwarding.
      for (auto& [id, bits] : *captured) bits = replay.Value(id, true);
    }
    const auto prepare_input = [&](char bit) {
      if (port_locks) {
        for (const auto& [id, bits] : ClientPins("shift", true)) {
          replay.Drive(id, bits);
        }
        replay.Reset();
        CheckPreserved(replay, held, desired);
      }
      replay.Drive(profile.input, std::string(1, bit));
      if (port_locks) CheckPreserved(replay, held, desired);
    };
    const auto shift_controls = [&] {
      auto result = controls(&replay, "shift", active);
      for (auto it = result.begin(); it != result.end();) {
        if (!active.count(it->first)) {
          it = result.erase(it);
        } else {
          ++it;
        }
      }
      return result;
    };
    if (RawPortLocksInvariant(replay, active, input, profile.input, held,
                              desired)) {
      prepare_input(input.front());
      replay.ShiftComplete(loads, shift_controls());
    } else {
      if (input.size() * EventWorkSize() > 1048576) {
        throw std::runtime_error(
            "raw protected serial replay event-work limit exceeded");
      }
      for (auto bit = input.rbegin(); bit != input.rend(); ++bit) {
        prepare_input(*bit);
        replay.Clock(shift_controls(), true, check_feedback);
        CheckPreserved(replay, held, desired);
      }
      for (const auto& [id, bits] : loads) {
        if (replay.Value(id, true) != bits) {
          throw std::runtime_error("raw protected serial replay load mismatch");
        }
      }
    }
    CheckPreserved(replay, held, desired);
    replay.Clock(controls(&replay, "update", active), false, check_feedback);
    CheckPreserved(replay, held, desired);
    for (const auto& [id, bits] : ClientPins("idle")) replay.Drive(id, bits);
    replay.Reset();
    CheckPreserved(replay, held, desired);
    bool root_stable = true;
    if (profile.dynamic && !stable_clients.empty()) {
      try {
        const auto after = RawRoute(*raw_profile_, replay);
        root_stable = profile.registers == after.registers &&
                      profile.inverted == after.inverted;
        if (stable_clients.count(profile.client) && !root_stable) {
          throw std::runtime_error("changed root route");
        }
        size_t proof_work = 0;
        for (const auto client : stable_clients) {
          if (client == profile.client) continue;
          const auto& before = raw_segments_.at(client);
          const auto next = RawSegmentFor(client, after, &proof_work);
          if (before.count != next.count || before.inverted != next.inverted) {
            throw std::runtime_error("changed local route");
          }
          for (size_t i = 0; i < before.count; ++i) {
            const auto& left = profile.registers.at(before.first + i);
            const auto& right = after.registers.at(next.first + i);
            if (left.first != right.first ||
                (left.second != before.slice.output_inverted) !=
                    (right.second != next.slice.output_inverted)) {
              throw std::runtime_error(
                  "changed local register order or parity");
            }
          }
        }
        std::set<size_t> after_active;
        for (const auto& [id, suffix] : after.registers) {
          after_active.insert(id);
        }
        NetworkState proof(replay);
        for (const auto& phase : {"capture", "shift", "update"}) {
          controls(&proof, phase, after_active);
        }
      } catch (const std::runtime_error&) {
        throw std::runtime_error(
            "raw scan -stable changes the eligible ordered interface route");
      }
    }
    auto result = normalized;
    if (!root_stable && result.arguments.back() == "-stable") {
      result.arguments.pop_back();
    }
    auto fill = fill_;
    for (const auto& [id, bits] : loads) {
      for (size_t offset = 0; offset < bits.size(); ++offset) {
        if (bits[offset] != 'x') fill.at(id)[offset] = bits[offset];
      }
    }
    replay.TakeControlEvents();
    replay.TakeResetEvents();
    state_.Restore(replay);
    fill_ = std::move(fill);
    InvalidateRawRoute();
    return result;
  }
  void CheckResetRoutes(const NetworkState& state) {
    std::set<Key> checked;
    for (const auto& port : netlist_.nodes) {
      if ((port.kind != "ResetPort" && port.kind != "ToResetPort") ||
          !port.inputs.count("Source")) {
        continue;
      }
      for (auto bit : port.inputs.at("Source")) {
        if (bit.node == kMissing ||
            !checked.emplace(bit.node, bit.index).second) {
          continue;
        }
        const auto& mux = netlist_.nodes.at(bit.node);
        if (mux.kind != "DataMux") continue;
        bool has_reset = false, selected = false;
        for (size_t i = 0; i < mux.choices.size(); ++i) {
          const auto& source = mux.choices[i].source.at(Offset(mux, bit.index));
          if (source.node == kMissing) continue;
          const auto& kind = netlist_.nodes[source.node].kind;
          if (kind != "ResetPort" && kind != "ToResetPort") continue;
          has_reset = true;
          selected |= Match(state, mux, i);
        }
        if (has_reset && !selected) {
          throw std::runtime_error(
              port.origin +
              ": TRST assertion requires the reset path through " + mux.name);
        }
      }
    }
  }
  void Reset(bool synchronous, bool physical = false,
             std::vector<TapVector>* vectors = nullptr) {
    if (opaque_model_ && physical) {
      throw std::runtime_error(
          "physical opaque child execution is unsupported");
    }
    if (tap_) {
      auto run = std::make_unique<TapExecution>(*execution_);
      std::map<size_t, std::string> asserted, released, trst;
      for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
        const auto& node = netlist_.nodes[id];
        if (node.scope == 0 && node.kind == "ResetPort" &&
            !node.inputs.count("Source")) {
          asserted.emplace(
              id, std::string(node.Width(), node.active_low ? '0' : '1'));
          released.emplace(
              id, std::string(node.Width(), node.active_low ? '1' : '0'));
        }
      }
      bool clock_reset = synchronous;
      for (const auto& [name, tap] : netlist_.taps) {
        const auto reset = tap.pins.find("tap_scan_reset");
        if (reset == tap.pins.end()) {
          clock_reset = true;
        } else {
          if (!synchronous) asserted.emplace(reset->second, "0");
          trst.emplace(reset->second, "1");
        }
      }
      if (vectors) {
        for (const auto& [name, tap] : netlist_.taps) {
          asserted.emplace(tap.pins.at("tap_scan_mode"), "0");
          asserted.emplace(tap.pins.at("tap_scan_in"), "0");
        }
      }
      if (!asserted.empty()) run->Drive(asserted);
      if (netlist_.strict_ieee && !synchronous && !trst.empty()) {
        CheckResetRoutes(run->State());
      }
      if (synchronous && !trst.empty()) run->Drive(trst);
      if (vectors) vectors->push_back(stil_->Capture(run->State(), {}));
      if (!synchronous && !trst.empty()) run->Drive(trst);
      std::function<void(const NetworkState&)> record;
      if (vectors) {
        record = [&](const NetworkState& state) {
          vectors->push_back(stil_->Capture(state, tap_clocks_));
        };
      }
      if (clock_reset) {
        for (int i = 0; i < 5; ++i) Cycle(run.get(), '1', {}, {}, record);
      }
      auto fill = initial_fill_;
      // IR reset is driven by the controller, not an ICL ResetValue property.
      for (const auto& [id, tap] : instruction_registers_) {
        fill[id] = run->State().Value(id);
      }
      for (size_t id : registers_) {
        const auto& node = netlist_.nodes[id];
        if (node.reset && run->State().Read(*node.reset) == '1') {
          const auto& bits = node.constants.at("ResetValue").data;
          for (size_t i = 0; i < bits.size(); ++i) {
            if (bits[i] != 'x') fill[id][i] = bits[i];
          }
        }
      }
      if (!released.empty()) run->Drive(released);
      Cycle(run.get(), '0', {}, {}, record);
      if (physical) {
        for (size_t id : registers_) fill.at(id) = run->State().Value(id);
      }
      state_.Restore(run->State());
      execution_ = std::move(run);
      fill_ = std::move(fill);
      global_resets_ = "00";
      tap_ready_ = true;
      return;
    }
    std::vector<size_t> pins;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.scope == 0 && node.kind == "ResetPort" &&
          !node.inputs.count("Source")) {
        state_.Drive(id,
                     std::string(node.Width(), node.active_low ? '0' : '1'));
        pins.push_back(id);
      }
    }
    state_.SetGlobalReset('1', '1');
    state_.Reset();
    fill_ = initial_fill_;
    for (size_t id : registers_) {
      const auto& node = netlist_.nodes[id];
      if (node.reset && state_.Read(*node.reset) == '1') {
        const auto& value = node.constants.at("ResetValue").data;
        for (size_t i = 0; i < value.size(); ++i) {
          if (value[i] != 'x') fill_[id][i] = value[i];
        }
      }
    }
    for (size_t id : pins) {
      state_.Drive(id, std::string(netlist_.nodes[id].Width(),
                                   netlist_.nodes[id].active_low ? '1' : '0'));
    }
    state_.SetGlobalReset('0', '0');
    global_resets_ = "00";
    state_.Reset();
  }
  bool IdleHeldScanUpdate(size_t id) const {
    const auto& node = netlist_.nodes.at(id);
    const auto found = register_ports_.find(id);
    if (node.kind != "ScanRegister" || node.reset ||
        found == register_ports_.end() || found->second.size() != 1) {
      return false;
    }
    const auto& ports = found->second.front();
    const auto update = ports.find("UpdateEnPort");
    if (update == ports.end() || update->second.size() != 1) return false;
    const auto [port, index] = *update->second.begin();
    const auto bit = EndStateSource({port, index}, kMissing);
    return bit.node == kMissing && bit.virtual_signal == VirtualSignal::kNone &&
           state_.Read(bit) == '0';
  }
  // A single held bit driving TCK through wires has no clock/data
  // reconvergence. Fixed controls and capture inputs held across the edge
  // make the generated edge independent of settling order at every receiver.
  bool StableIdleReceiver(size_t id, const TapExecution::InterfacePorts& ports,
                          std::map<size_t, bool>& held_scan_updates) const {
    try {
      for (const auto& [role, wanted] : {std::pair{"SelectPort", '1'},
                                         {"CaptureEnPort", '1'},
                                         {"ShiftEnPort", '0'},
                                         {"UpdateEnPort", '1'}}) {
        const auto control = ports.find(role);
        if (control == ports.end()) return false;
        for (const auto& [node, index] : control->second) {
          const auto bit = EndStateSource({node, index}, kMissing);
          if (bit.node != kMissing ||
              bit.virtual_signal != VirtualSignal::kNone ||
              state_.Read(bit) != wanted) {
            return false;
          }
        }
      }
      const auto& inputs = netlist_.nodes[id].inputs;
      const auto capture = inputs.find("CaptureSource");
      if (capture == inputs.end()) return false;
      for (auto bit : capture->second) {
        bit = EndStateSource(bit);
        if (bit.virtual_signal != VirtualSignal::kNone) return false;
        if (bit.node == kMissing || PrimaryInput(netlist_.nodes[bit.node])) {
          continue;
        }
        // Only parallel update storage reached through data forwarding is
        // eligible. A disabled update leaves it held across either edge.
        auto [held, inserted] = held_scan_updates.try_emplace(bit.node, false);
        if (inserted) held->second = IdleHeldScanUpdate(bit.node);
        if (!held->second) return false;
      }
      return true;
    } catch (const std::runtime_error&) {
      return false;
    }
  }
  using IdleClockRegisters = std::map<Key, std::vector<size_t>>;
  struct IdleClockPlan {
    IdleClockRegisters receivers;
    std::vector<BitReference> resets;
  };
  std::optional<BitReference> IdleRootReset(BitReference bit) const {
    std::set<size_t> visited;
    while (bit.node != kMissing && visited.insert(bit.node).second) {
      const auto& node = netlist_.nodes[bit.node];
      if (node.Width() != 1 ||
          (node.kind != "ResetPort" && node.kind != "ToResetPort")) {
        break;
      }
      if (node.scope == 0 && node.kind == "ResetPort" && node.inputs.empty()) {
        return bit;
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end() || node.inputs.size() != 1 ||
          source->second.size() != 1) {
        break;
      }
      auto upstream = source->second.front();
      upstream.inverted = upstream.inverted != bit.inverted;
      bit = upstream;
    }
    return std::nullopt;
  }
  IdleClockPlan IdleRegisterClocks() const {
    IdleClockPlan plan;
    std::set<std::pair<size_t, bool>> reset_sources;
    for (const auto& node : netlist_.nodes) {
      if (node.kind == "DataRegister") return {};
      if (!node.reset || node.reset->node == kMissing) continue;
      const auto reset = IdleRootReset(*node.reset);
      if (!reset) return {};
      if (reset_sources.emplace(reset->node, reset->inverted).second) {
        plan.resets.push_back(*reset);
      }
    }
    auto& result = plan.receivers;
    for (const auto& pin : client_clocks_) {
      const auto& clock = netlist_.nodes[pin.first];
      const auto source = clock.inputs.find("Source");
      if (source == clock.inputs.end()) continue;
      try {
        const auto bit =
            EndStateSource(source->second.at(Offset(clock, pin.second)));
        if (bit.node != kMissing &&
            netlist_.nodes[bit.node].kind == "ScanRegister") {
          result.emplace(pin, std::vector<size_t>{});
        }
      } catch (const std::runtime_error&) {
        // Muxes, gates and computed sources retain the timing guard.
      }
    }
    if (result.empty()) return {};
    std::map<size_t, bool> held_scan_updates;
    for (const auto& [id, interfaces] : register_ports_) {
      for (const auto& ports : interfaces) {
        const auto clocks = ports.find("TCKPort");
        if (clocks == ports.end()) continue;
        for (const auto& pin : clocks->second) {
          const auto found = result.find(pin);
          if (found == result.end()) continue;
          if (interfaces.size() == 1 && clocks->second.size() == 1 &&
              StableIdleReceiver(id, ports, held_scan_updates)) {
            found->second.push_back(id);
          } else {
            result.erase(found);
          }
        }
      }
    }
    return plan;
  }
  void ClientIdleCycle(NetworkState* state, const IdleClockRegisters& generated,
                       const std::function<void(const NetworkState&)>& check) {
    const std::vector<TapExecution::InterfacePorts> empty;
    for (bool rising : {true, false}) {
      std::map<Key, char> clocks, reverse_clocks;
      bool has_reverse = false;
      std::vector<std::pair<Key, char>> connected_levels;
      for (const auto& pin : client_clocks_) {
        clocks.emplace(pin, state->Read({pin.first, pin.second}));
      }
      for (const auto& [id, role] : client_pins_) {
        if (role != "clock") continue;
        auto bits = state->Value(id);
        for (size_t offset : client_pin_bits_.at(id)) {
          bits[offset] = rising ? '1' : '0';
        }
        state->Drive(id, bits);
      }
      for (auto& [pin, before] : clocks) {
        const char after = state->Read({pin.first, pin.second});
        if (netlist_.nodes[pin.first].inputs.count("Source")) {
          connected_levels.emplace_back(pin, after);
        }
        const char from = rising ? '0' : '1', to = rising ? '1' : '0';
        const bool forward = before != to && after != from;
        const bool reverse = before != from && after != to;
        before = !forward && !reverse            ? '0'
                 : before != 'x' && after != 'x' ? '1'
                                                 : 'x';
        reverse_clocks.emplace(pin, reverse ? before : '0');
        if (!forward) before = '0';
        has_reverse |= reverse;
      }
      check(*state);
      std::map<size_t, ScanControl> controls;
      std::optional<std::set<size_t>> active;
      for (size_t id : registers_) {
        const auto found = register_ports_.find(id);
        const auto& ports =
            found == register_ports_.end() ? empty : found->second;
        const auto selected_control = [&](const std::map<Key, char>& edges,
                                          bool implicit_clock) {
          const auto get = [&](char select) {
            return EffectiveScanControl(netlist_, *state, ports,
                                        {'0', '0', '0', select}, edges, {},
                                        implicit_clock);
          };
          const auto off = get('0'), on = get('1');
          if (off.capture == on.capture && off.shift == on.shift &&
              off.update == on.update) {
            return off;
          }
          if (!active) {
            active = ActivePath(*state);
            bool selected = active.has_value();
            for (const auto& [port, index] : idle_selects_) {
              const auto& node = netlist_.nodes.at(port);
              if (node.inputs.count("Source") || state->IsDriven(port)) {
                selected = selected && state->Read({port, index}) == '1';
              }
            }
            if (!selected) {
              throw std::runtime_error(
                  "standalone idle implicit selection requires one proven "
                  "route "
                  "and known-active explicit interface selects");
            }
          }
          return active->count(id) ? on : off;
        };
        auto control = selected_control(clocks, true);
        if (has_reverse) {
          const auto reverse = selected_control(reverse_clocks, false);
          if (reverse.capture != '0' || reverse.shift != '0' ||
              reverse.update != '0') {
            if (control.capture != '0' || control.shift != '0' ||
                control.update != '0') {
              throw std::runtime_error(
                  "active standalone idle register has ambiguous TCK edge "
                  "direction");
            }
            control = reverse;
            control.opposite_edge = true;
          }
        }
        controls.emplace(id, control);
      }
      // The external edge cannot clock these receivers directly. Preserve their
      // shift shadows until their own leading or trailing edge occurs.
      for (const auto& [pin, ids] : generated) {
        for (size_t id : ids) controls.erase(id);
      }
      std::set<Key> fired;
      const auto changed = [&](const NetworkState& current,
                               bool allow_registered) {
        check(current);
        std::map<size_t, ScanControl> events;
        for (auto& [pin, level] : connected_levels) {
          const char next = current.Read({pin.first, pin.second});
          if (next == level) continue;
          const auto it = generated.find(pin);
          if (!allow_registered || global_resets_ != "00" ||
              it == generated.end() || it->second.empty() || level == 'x' ||
              next == 'x' || !fired.insert(pin).second) {
            throw std::runtime_error(
                "standalone idle register event caused a derived TCK "
                "transition " +
                netlist_.nodes[pin.first].name + " (" + level + " to " + next +
                ")");
          }
          for (size_t id : it->second) {
            events.emplace(id, ScanControl{'1', '0', '1', '1', next == '0'});
          }
          level = next;
        }
        return events;
      };
      const auto check_edge = [&](const NetworkState& current) {
        changed(current, false);
      };
      state->Clock(controls, rising, check_edge, !generated.empty());
      auto events = changed(*state, true);
      // Clock each downstream layer from one snapshot. A second transition
      // at the same pin in one external phase needs a timing model.
      while (!events.empty()) {
        state->Clock(events, true, check_edge, true);
        events = changed(*state, true);
      }
    }
  }

  bool HasIdleTapState() const {
    return !opaque_model_ && tap_ready_ && execution_ &&
           execution_->InRunTestIdle() &&
           std::all_of(netlist_.taps.begin(), netlist_.taps.end(),
                       [&](const auto& tap) {
                         return state_.Value(
                                    tap.second.pins.at("tap_scan_mode")) == "0";
                       });
  }
  void CheckConcurrentTapIdle(bool timed = false) const {
    std::set<size_t> clocks;
    for (const auto& [name, tap] : netlist_.taps) {
      clocks.insert(tap.pins.at("tap_scan_clock"));
    }
    const size_t count = netlist_.taps.size();
    if (roots_.size() != count || !netlist_.serial_taps.empty() ||
        clocks.size() != count || clocks != tap_clocks_) {
      throw std::runtime_error(
          "concurrent TCK waits require independent TAPs with distinct "
          "root TCKs");
    }
    if (!HasIdleTapState() ||
        std::any_of(clocks.begin(), clocks.end(),
                    [&](size_t clock) { return state_.Value(clock) != "0"; })) {
      throw std::runtime_error(
          "concurrent TCK waits require initialized TAPs in Run-Test/Idle "
          "with low root TCKs");
    }
    for (const auto& [name, tap] : netlist_.taps) {
      const auto reset = tap.pins.find("tap_scan_reset");
      if (reset != tap.pins.end() && state_.Value(reset->second) != "1") {
        throw std::runtime_error(
            "concurrent TCK waits require inactive TRST on " + name);
      }
    }
    if (timed ? timed_capture_groups_.has_value() : concurrent_idle_checked_) {
      return;
    }
    if (!end_states_.empty()) {
      throw std::runtime_error(
          "concurrent TCK waits cannot use iApplyEndState");
    }
    std::set<size_t> owned;
    for (const auto& [ir, registers] : execution_->RegisterOwners()) {
      owned.insert(ir);
      owned.insert(registers.begin(), registers.end());
    }
    bool data_updates = false;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "DataRegister") {
        data_updates |= node.inputs.count("WriteDataSource") != 0;
        continue;
      }
      if (node.model == ModelKind::kRegister &&
          (node.kind != "ScanRegister" || !owned.count(id))) {
        throw std::runtime_error(
            "concurrent TCK waits require owned scan storage: " + node.name);
      }
    }
    auto groups =
        execution_->CheckClockIsolation("concurrent TCK waits", timed);
    // NetworkState clocks enabled data storage on any selected update.
    // Even disjoint scan routes can therefore share a data event. Include
    // every coincident edge in the order proof before applying a timeplate.
    if (data_updates && timed) {
      for (size_t clock : clocks) groups[clock] = *clocks.begin();
    } else if (data_updates && stil_ && stil_->HasDifferentTimeplates()) {
      throw std::runtime_error(
          "retimed data updates require an elapsed wait with edge timing");
    }
    if (timed) {
      timed_capture_groups_ = std::move(groups);
    } else {
      concurrent_idle_checked_ = true;
    }
  }
  bool CheckActiveTckWait(bool allow_capture_links) const {
    if (netlist_.taps.size() > 1) {
      CheckConcurrentTapIdle(allow_capture_links);
      return allow_capture_links && !timed_capture_groups_->empty();
    }
    if (netlist_.taps.size() != 1 || roots_.size() != 1) {
      throw std::runtime_error("active TCK waits require a bound TAP route");
    }
    const auto clock = netlist_.taps.begin()->second.pins.at("tap_scan_clock");
    if (!HasIdleTapState() || tap_clocks_.size() != 1 ||
        !tap_clocks_.count(clock) || state_.Value(clock) != "0") {
      throw std::runtime_error(
          "active TCK wait requires an initialized TAP in Run-Test/Idle on "
          "one root TCK");
    }
    return false;
  }
  void CheckStationaryTap(
      const std::map<size_t, std::string>& preserved) const {
    if (tap_clocks_.size() > 1) {
      CheckConcurrentTapIdle();
    } else if (!HasIdleTapState() || tap_clocks_.size() != 1) {
      throw std::runtime_error(
          "absolute-time wait requires initialized TAPs in Run-Test/Idle on "
          "one shared TCK");
    }
    // A minimum delay gives no edge count. Both phases must preserve the
    // complete idle state, including shift shadows and pending event history.
    TapExecution trial(*execution_);
    trial.TakeResetEvents();
    trial.TakeControlEvents();
    NetworkState expected(trial.State());
    auto held = preserved;
    const auto check = [&](const NetworkState& current) {
      CheckPreserved(current, held, preserved);
    };
    // Isolated domains can be checked together regardless of edge order.
    for (bool rising : {true, false}) {
      for (size_t clock : tap_clocks_) {
        expected.Drive(clock, rising ? "1" : "0");
      }
      if (rising) {
        trial.RisingEdge(tap_clocks_, check);
      } else {
        trial.FallingEdge(tap_clocks_, check);
      }
      check(trial.State());
      if (!trial.InRunTestIdle() || !trial.State().SameState(expected)) {
        throw std::runtime_error(
            "absolute-time wait has a state-changing TAP idle edge");
      }
    }
  }
  void CheckSharedInputRawCount(size_t count) const {
    if (shared_tap_input_ && count != 1) {
      throw std::runtime_error(
          "shared TAP input requires one raw scan per apply");
    }
  }
  void CheckPhysicalWait(bool targeted_raw = false,
                         const char* mode = "physical PDL") const {
    const bool serial_target = targeted_raw && !netlist_.serial_taps.empty();
    if (netlist_.taps.empty() || roots_.empty() ||
        (!serial_target && roots_.size() != netlist_.taps.size()) ||
        (!targeted_raw && netlist_.taps.size() != 1)) {
      throw std::runtime_error(std::string(mode) +
                               " waits require one bound TAP route");
    }
    if (!end_states_.empty()) {
      throw std::runtime_error(std::string(mode) +
                               " cannot use iApplyEndState");
    }
  }
  TapVector CaptureIdleTap() const {
    if (!stil_ || !execution_) {
      throw std::logic_error("STIL TAP state is missing");
    }
    return stil_->Capture(execution_->State(), {});
  }
  size_t IdleStepLimit() const {
    size_t work = netlist_.nodes.size();
    for (const auto& node : netlist_.nodes) work += node.Width();
    return std::min<size_t>(
        4096,
        std::max<size_t>(2, 16 * 1024 * 1024 / std::max<size_t>(1, work)));
  }
  void ApplyIdleEvents(const std::set<size_t>& resets,
                       const NetworkState::ControlEvents& events,
                       std::map<size_t, std::string>& fill) const {
    for (size_t id : resets) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister") continue;
      fill[id] = initial_fill_.at(id);
      const auto& bits = node.constants.at("ResetValue").data;
      for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i] != 'x') fill[id][i] = bits[i];
      }
    }
    for (const auto& [id, event] : events) {
      if (netlist_.nodes[id].kind == "DataRegister") {
        fill[id] = event ? *event : initial_fill_.at(id);
      }
    }
  }
  void Idle(uint64_t cycles, const std::map<size_t, std::string>& preserved,
            bool physical, TapVector* vector) {
    if (opaque_model_) {
      if (physical || vector || client_clocks_.empty()) {
        throw std::runtime_error(
            "opaque child waits require logical replay with a bound TCK");
      }
      ValidateOpaquePreserved(preserved);
      // RawTemplate admits only forwarded TCK and CSU controls. With resets
      // inactive, idle pins cannot shift or refill even a bypassed leaf.
      CheckRawResets();
      RawChain();
    }
    if (vector && !stil_) throw std::logic_error("STIL recorder is missing");
    bool independent_idle = false;
    if (physical || vector) {
      if (netlist_.taps.size() > 1) {
        CheckConcurrentTapIdle();
        if (vector) {
          stil_->CommonWaitPeriod();
          // Disjoint clock domains see the same idle cycle at any offsets.
          independent_idle = stil_->HasDifferentTimeplates();
        }
      } else {
        CheckPhysicalWait(false, vector ? "STIL TCK" : "physical PDL");
      }
    }
    if (cycles == 0) return;
    if (tap_ && !tap_ready_) {
      throw std::runtime_error("TCK idle replay requires explicit iReset");
    }
    auto run =
        execution_ ? std::make_unique<TapExecution>(*execution_) : nullptr;
    auto standalone = run ? nullptr : std::make_unique<NetworkState>(state_);
    if (run) {
      run->TakeResetEvents();
      run->TakeControlEvents();
    } else {
      standalone->TakeResetEvents();
      standalone->TakeControlEvents();
    }
    const auto snapshot = [&]() -> const NetworkState& {
      return run ? run->State() : *standalone;
    };
    auto fill = fill_;
    auto held = preserved;
    const auto check = [&](const NetworkState& state) {
      CheckPreserved(state, held, preserved);
    };
    TapVector idle_vector;
    std::function<void(const NetworkState&)> record;
    if (vector) {
      // Idle cycles repeat the same external drives even if storage changes.
      record = [&, count = cycles](const NetworkState& state) {
        idle_vector = stil_->Capture(state, tap_clocks_);
        idle_vector.repetitions = count;
        idle_vector.independent_idle = independent_idle;
      };
    }
    const IdleClockRegisters no_generated_clocks;
    const auto* generated = &no_generated_clocks;
    if (standalone) {
      for (const auto& [id, role] : client_pins_) {
        if (role == "select") continue;
        auto bits = standalone->Value(id);
        for (size_t offset : client_pin_bits_.at(id)) bits[offset] = '0';
        standalone->Drive(id, bits);
      }
      standalone->Reset();
      check(*standalone);
      if (!idle_clock_plan_) idle_clock_plan_ = IdleRegisterClocks();
      const auto& plan = *idle_clock_plan_;
      // Only root TCK drivers change during a standalone wait.
      if (std::all_of(plan.resets.begin(), plan.resets.end(), [&](auto reset) {
            return standalone->Read(reset) == '0';
          })) {
        generated = &plan.receivers;
      }
    }
    const size_t limit = IdleStepLimit();
    // In definite Run-Test/Idle, low TMS keeps TAP phase and IR data fixed.
    bool find_period = cycles > limit && (!run || run->InRunTestIdle());
    struct IdleCheckpoint {
      NetworkState state;
      decltype(fill) scan_fill;
      size_t step;
    };
    std::optional<IdleCheckpoint> first_checkpoint, checkpoint;
    size_t next_checkpoint = 1;
    const auto matches = [&](const std::optional<IdleCheckpoint>& saved) {
      return saved && snapshot().SameState(saved->state) &&
             fill == saved->scan_fill;
    };
    const auto start = std::chrono::steady_clock::now();
    for (size_t step = 0; cycles != 0; ++step, --cycles) {
      if (step == limit ||
          std::chrono::steady_clock::now() - start > std::chrono::seconds(15)) {
        throw std::runtime_error(
            "TCK idle replay resource limit before a stable state");
      }
      const NetworkState previous(snapshot());
      if (run) {
        Cycle(run.get(), '0', {}, check, record);
        record = {};
      } else {
        ClientIdleCycle(standalone.get(), *generated, check);
      }
      const auto resets =
          run ? run->TakeResetEvents() : standalone->TakeResetEvents();
      const auto events =
          run ? run->TakeControlEvents() : standalone->TakeControlEvents();
      ApplyIdleEvents(resets, events, fill);
      // Every cycle starts/ends at the same idle protocol levels.
      // An identical complete state is a fixed point for all remaining cycles.
      if (snapshot().SameState(previous)) break;
      if (!find_period) continue;
      const IdleCheckpoint* matched = nullptr;
      if (matches(first_checkpoint)) {
        matched = &*first_checkpoint;
      } else if (matches(checkpoint)) {
        matched = &*checkpoint;
      }
      if (matched) {
        // The traversed edges satisfied the reservations, and replay is
        // deterministic from this state. Keep the residual cycles.
        const size_t period = step - matched->step;
        cycles = (cycles - 1) % period + 1;
        find_period = false;
      } else if (!first_checkpoint) {
        // Keep the first completed cycle for periods near the edge limit.
        first_checkpoint.emplace(IdleCheckpoint{snapshot(), fill, step});
      } else if (step == next_checkpoint) {
        checkpoint.emplace(IdleCheckpoint{snapshot(), fill, step});
        next_checkpoint = 2 * step + 1;
      }
    }
    if (physical) {
      for (size_t id : registers_) fill.at(id) = snapshot().Value(id);
    }
    state_.Restore(snapshot());
    execution_ = std::move(run);
    fill_ = std::move(fill);
    if (vector) *vector = std::move(idle_vector);
  }
  void TimedIdle(uint64_t ns, const TapClockTimings& timing,
                 const std::map<size_t, std::string>& preserved, bool physical,
                 std::vector<TapVector>* vectors) {
    CheckConcurrentTapIdle(true);
    if (vectors && !stil_) throw std::logic_error("STIL recorder is missing");
    if (!ns) return;
    size_t remaining = IdleStepLimit();
    const auto limit_error = [] {
      return std::runtime_error(
          "timed TCK idle replay resource limit exceeded");
    };
    const auto spend = [&](uint64_t work) {
      if (work > remaining) throw limit_error();
      remaining -= work;
    };
    for (const auto& [clock, profile] : timing) {
      const auto period = profile[0];
      if (ns % period) {
        throw std::runtime_error(
            "elapsed wait requires whole cycles on every active TCK");
      }
      spend(ns / period);
    }
    struct Event {
      std::set<size_t> rising, falling;
    };
    std::map<uint64_t, Event> events;
    events.try_emplace(0);
    for (const auto& [clock, profile] : timing) {
      const auto [period, rise, fall, strobe] = profile;
      for (uint64_t base = 0; base < ns; base += period) {
        events[base + rise].rising.insert(clock);
        events[base + fall].falling.insert(clock);
      }
    }
    auto run = std::make_unique<TapExecution>(*execution_);
    run->TakeResetEvents();
    run->TakeControlEvents();
    auto held = preserved;
    const auto check = [&](const NetworkState& state) {
      CheckPreserved(state, held, preserved);
    };
    run->Drive(TapCyclePins('0', {}));
    check(run->State());
    std::vector<TapVector> recorded;
    if (vectors) recorded.reserve(events.size());
    const auto started = std::chrono::steady_clock::now();
    const auto deadline = [&] {
      if (std::chrono::steady_clock::now() - started >
          std::chrono::seconds(15)) {
        throw limit_error();
      }
    };
    const auto apply_edge = [](TapExecution& target,
                               const std::set<size_t>& clocks, bool rising,
                               const NetworkState::Check& check) {
      if (clocks.empty()) return;
      if (rising) {
        target.RisingEdge(clocks, check);
      } else {
        target.FallingEdge(clocks, check);
      }
      check(target.State());
    };
    using Edge = std::pair<size_t, bool>;
    const auto prove_order = [&](std::vector<Edge>& order, uint64_t time) {
      if (order.size() < 2) return;
      // Count the grouped reference and every sequential edge evaluation.
      spend(order.size());
      size_t cost = order.size();
      for (size_t factor = 2; factor <= order.size(); ++factor) {
        if (cost > remaining / factor) throw limit_error();
        cost *= factor;
      }
      spend(cost);
      Event group;
      for (const auto& [clock, rising] : order) {
        (rising ? group.rising : group.falling).insert(clock);
      }
      // Earlier events must not hide differences in the two event journals.
      TapExecution before(*run);
      before.TakeResetEvents();
      before.TakeControlEvents();
      auto proof_held = held;
      const auto proof_check = [&](const NetworkState& state) {
        CheckPreserved(state, proof_held, preserved);
      };
      TapExecution expected(before);
      apply_edge(expected, group.falling, false, proof_check);
      apply_edge(expected, group.rising, true, proof_check);
      const auto expected_held = proof_held;
      std::sort(order.begin(), order.end());
      do {
        deadline();
        TapExecution trial(before);
        proof_held = held;
        for (const auto& [clock, rising] : order) {
          apply_edge(trial, {clock}, rising, proof_check);
        }
        if (proof_held != expected_held || !trial.SameState(expected)) {
          throw std::runtime_error("timed TCK wait has coincident edges at " +
                                   std::to_string(time) +
                                   " ns with order-dependent capture state");
        }
      } while (std::next_permutation(order.begin(), order.end()));
    };
    const auto& coupled = *timed_capture_groups_;
    for (auto it = events.begin(); it != events.end(); ++it) {
      deadline();
      const auto& event = it->second;
      if (!coupled.empty() && event.falling.size() + event.rising.size() > 1) {
        std::map<size_t, std::vector<Edge>> orders;
        const auto collect = [&](const std::set<size_t>& clocks, bool rising) {
          for (size_t clock : clocks) {
            const auto group = coupled.find(clock);
            if (group != coupled.end()) {
              orders[group->second].emplace_back(clock, rising);
            }
          }
        };
        collect(event.falling, false);
        collect(event.rising, true);
        for (auto& [group, order] : orders) prove_order(order, it->first);
      }
      apply_edge(*run, event.falling, false, check);
      apply_edge(*run, event.rising, true, check);
      if (vectors) {
        const auto next = std::next(it);
        const auto end = next == events.end() ? ns : next->first;
        recorded.push_back(stil_->CaptureLevels(run->State(), end - it->first));
      }
    }
    auto fill = fill_;
    ApplyIdleEvents(run->TakeResetEvents(), run->TakeControlEvents(), fill);
    if (physical) {
      for (size_t id : registers_) fill.at(id) = run->State().Value(id);
    }
    state_.Restore(run->State());
    execution_ = std::move(run);
    fill_ = std::move(fill);
    if (vectors) *vectors = std::move(recorded);
  }
  void Assume(const std::string& target, const std::string& bits) {
    if (opaque_model_) ResolvePdlTarget(source_, target);
    const auto resolved = ResolvePdlTarget(netlist_, target);
    if (bits.size() != resolved.bits.size() ||
        bits.find_first_not_of("01x") != std::string::npos) {
      throw std::runtime_error(
          "state assumption requires width-matched 0/1/x bits");
    }
    std::map<size_t, std::string> changed;
    for (size_t i = 0; i < bits.size(); ++i) {
      const auto& ref = resolved.bits[i];
      const auto& node = netlist_.nodes.at(ref.node);
      ValidateStateAssumption(netlist_, ref.node);
      auto entry = changed.find(ref.node);
      if (entry == changed.end()) {
        entry = changed.emplace(ref.node, state_.Value(ref.node)).first;
      }
      char bit = bits[i];
      if (ref.inverted && bit != 'x') bit = bit == '1' ? '0' : '1';
      entry->second.at(Offset(node, ref.index)) = bit;
    }
    for (const auto& [id, value] : changed) {
      if (execution_) execution_->Assume(id, value);
      state_.Assume(id, value);
      if (fill_.count(id)) {
        for (size_t i = 0; i < value.size(); ++i) {
          if (value[i] != 'x') fill_.at(id)[i] = value[i];
        }
      }
    }
  }
  std::optional<size_t> TapOwner(size_t node) const {
    const auto owner = register_taps_.find(node);
    if (owner == register_taps_.end()) return std::nullopt;
    return owner->second;
  }
  std::map<size_t, std::string> RoutingBits(bool interfaces) const {
    std::vector<BitReference> roots;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "ScanMux") {
        const auto& selects = node.inputs.at("SelectedBy");
        roots.insert(roots.end(), selects.begin(), selects.end());
      }
      if (interfaces && node.kind == "SelectPort") {
        for (size_t bit = 0; bit < node.Width(); ++bit) {
          const auto delta = static_cast<int64_t>(bit);
          roots.push_back(
              {id, node.left + (node.left <= node.right ? delta : -delta)});
        }
      }
    }
    std::map<size_t, std::string> routing;
    std::set<Key> seen;
    CollectControls(std::move(roots), routing, nullptr, seen);
    return routing;
  }
  std::string Value(const std::string& target) const {
    return state_.ReadBits(
        ResolvePdlTarget(opaque_model_ ? source_ : netlist_, target).bits);
  }
  ResetSources LocalResetSources() const {
    ResetSources result;
    std::set<std::tuple<size_t, size_t, int64_t, bool>> seen;
    for (size_t id : reset_order_) {
      if (id >= source_.nodes.size()) continue;
      const auto& node = source_.nodes[id];
      if (!node.reset || node.reset->node == kMissing) continue;
      const auto& bit = *node.reset;
      if (!seen.emplace(node.scope, bit.node, bit.index, bit.inverted).second) {
        continue;
      }
      auto controls = ResetDrivers(bit, false);
      if (!controls.empty()) result.emplace(id, std::move(controls));
    }
    return result;
  }
  ResetControls ResetDrivers(const BitReference& bit, bool active) const {
    std::set<Key> visited, controls;
    std::map<size_t, std::string> unused;
    CollectControls({bit}, unused, nullptr, visited, &controls, active);
    return controls;
  }
  ResetControls ReleaseControls(const BitReference& reset) const {
    auto controls = ResetDrivers(reset, true);
    if (controls.size() < 2) return controls;
    // Logic operands can include an earlier assertion on an alternative
    // path. Drop a bit only if the release remains certain without it.
    // Keep previous omissions masked so redundant paths cannot all vanish.
    NetworkState trial(state_);
    for (auto it = controls.begin(); it != controls.end();) {
      const auto [id, index] = *it;
      if (instruction_registers_.count(id)) {
        ++it;
        continue;
      }
      auto value = trial.Value(id);
      const auto offset = Offset(netlist_.nodes[id], index);
      const char saved = value[offset];
      value[offset] = 'x';
      trial.Assume(id, value);
      if (trial.Read(reset) == '0') {
        it = controls.erase(it);
      } else {
        value[offset] = saved;
        trial.Assume(id, value);
        ++it;
      }
    }
    return controls;
  }
  std::string ResetLevels(const std::vector<BitReference>& signals) const {
    return state_.ReadBits(signals);
  }
  std::vector<ScanStep> Apply(
      const std::vector<Operation>& operations, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      std::optional<size_t> permitted_tap_data = std::nullopt,
      bool physical = false, const PioObservation& observe = {},
      bool preparation = false, bool allow_selectors = false,
      std::chrono::steady_clock::time_point start =
          std::chrono::steady_clock::now()) {
    if (shared_tap_input_ && !operations.empty()) {
      if (physical || permitted_tap_data || preparation || !explicit_writes ||
          !std::all_of(netlist_.taps.begin(), netlist_.taps.end(),
                       [&](const auto& item) {
                         return item.second.pins.at("tap_scan_in") ==
                                tap_->pins.at("tap_scan_in");
                       }))
        throw std::runtime_error(
            "shared TAP input requires one raw scan per apply");
    }
    if (!overrides_.pins.empty()) {
      for (const auto& operation : operations) {
        if (operation.command != "iWrite" && operation.command != "iRead") {
          continue;
        }
        const auto target =
            ResolvePdlTarget(netlist_, operation.arguments.at(0));
        CheckOverride(operation, target.bits);
        if (operation.command == "iWrite") {
          for (auto bit : target.bits) {
            // An explicit write after broadcast off returns the selector to
            // PDL.
            if (!overrides_.pins.erase(bit.node)) continue;
            overrides_.functions.erase(bit.node);
            overrides_.settings.erase(bit.node);
            client_pins_.erase(bit.node);
            client_pin_bits_.erase(bit.node);
          }
        }
      }
    }
    if (!opaque_model_) {
      return ApplyNative(operations, together, preserved, explicit_writes,
                         permitted_tap_data, physical, observe, allow_selectors,
                         start);
    }
    ValidateOpaquePreserved(preserved);
    if (operations.empty() && !physical && !permitted_tap_data) return {};
    if (physical || (!explicit_writes && !preparation) || permitted_tap_data) {
      throw std::runtime_error("unsupported opaque child execution mode");
    }
    for (const auto& operation : operations) {
      if (operation.command != "iWrite" && operation.command != "iRead") {
        throw std::runtime_error(
            "opaque child ordinary access requires a ScanRegister");
      }
      const auto target = ResolvePdlTarget(source_, operation.arguments.at(0));
      for (const auto& bit : target.bits) {
        if (bit.node >= source_.nodes.size() ||
            source_.nodes[bit.node].kind != "ScanRegister") {
          throw std::runtime_error(
              "opaque child ordinary access requires a ScanRegister");
        }
      }
    }
    auto queues = opaque_queues_;
    std::vector<Operation> completions;
    auto expanded = operations;
    const auto& route = RawChain();
    for (const auto& interval : opaque_model_->intervals) {
      if (!route.indices.count(interval.storage)) continue;
      auto complete =
          queues.at(interval.client)
              .Complete({"iApply", {}, "opaque child parent completion", {}});
      const auto fields = ReadScanFields(complete.front());
      completions.push_back(complete.front());
      expanded.push_back({"iWrite",
                          {netlist_.nodes[interval.storage].name,
                           complete.front().arguments[fields.input]},
                          operations.front().origin,
                          operations.front().call_stack});
    }
    const PioObservation public_observe =
        observe ? PioObservation{[&](const auto& bits, const auto& values) {
          std::vector<BitReference> public_bits;
          std::string public_values;
          for (size_t i = 0; i < bits.size(); ++i) {
            if (bits[i].node < opaque_model_->source_nodes) {
              public_bits.push_back(bits[i]);
              public_values += values[i];
            }
          }
          if (!public_bits.empty()) observe(public_bits, public_values);
        }}
                : PioObservation{};
    auto steps =
        ApplyNative(expanded, together, preserved, explicit_writes,
                    permitted_tap_data, physical, public_observe, false, start);
    CommitOpaqueState(std::move(queues), completions, {});
    for (auto& step : steps) {
      for (const auto& interval : opaque_model_->intervals) {
        const auto& name = netlist_.nodes[interval.storage].name;
        step.loads.erase(name);
        step.writes.erase(name);
        step.expected.erase(name);
      }
    }
    return steps;
  }
  bool HasOnlyFeedbackResetSinks() const {
    const auto& targets = state_.DataRegisters().feedback_reset_targets;
    return !targets.empty() &&
           std::all_of(registers_.begin(), registers_.end(),
                       [&](size_t id) { return targets.count(id); });
  }
  void ReplayPrimary(const std::vector<Operation>& operations,
                     const std::vector<ScanStep>& steps,
                     const std::map<size_t, std::string>& preserved,
                     const PioObservation& observe,
                     const std::map<size_t, std::string>& caller_goals) {
    if (((!roots_.empty() || !registers_.empty()) &&
         !HasOnlyFeedbackResetSinks()) ||
        tap_ || opaque_model_) {
      throw std::runtime_error(
          "exact primary replay requires a primary-only network");
    }
    ValidateOpaquePreserved(preserved);
    std::set<Key> requested, observed_bits;
    for (const auto& operation : operations) {
      if (operation.command != "iRead") continue;
      const auto resolved =
          ResolvePdlTarget(netlist_, operation.arguments.at(0));
      for (const auto& bit : resolved.bits) {
        if (bit.node != kMissing) requested.emplace(bit.node, bit.index);
      }
    }
    if (!requested.empty() && !data_read_routes_) {
      data_read_routes_ = std::make_unique<DataReadRoutes>(netlist_);
    }
    const auto end_goals = EndGoals(operations);
    const auto desired =
        DesiredPreserved(preserved, end_goals, true, operations);
    std::map<size_t, std::string> scan_end_states;
    for (const auto& [id, bits] : end_states_) {
      if (netlist_.nodes[id].kind == "ScanRegister") {
        scan_end_states.emplace(id, bits);
      }
    }
    auto held = preserved;
    NetworkState replay(state_);
    auto fill = fill_;
    const auto check = [&](const NetworkState& current) {
      CheckPreserved(current, held, desired);
    };
    check(replay);
    for (const auto& step : steps) {
      if (step.instruction || !step.serial.empty() || !step.lanes.empty() ||
          !step.loads.empty()) {
        throw std::runtime_error("non-primary frame in exact primary replay");
      }
      std::map<size_t, std::string> driven;
      for (const auto& [name, bits] : step.writes) {
        const auto id = netlist_.node_ids.at(name);
        const auto& node = netlist_.nodes.at(id);
        if (bits.size() != node.Width() ||
            bits.find_first_not_of("01x") != std::string::npos) {
          throw std::runtime_error("invalid primary replay payload");
        }
        if (PrimaryInput(node)) {
          if (bits.find('x') != std::string::npos) {
            throw std::runtime_error("primary replay drive must be binary");
          }
          driven.emplace(id, bits);
        } else if (node.kind != "DataRegister") {
          throw std::runtime_error("non-primary drive in exact primary replay");
        }
      }
      replay.TakeControlEvents();
      if (!driven.empty()) replay.ApplyInputs(driven, check);
      check(replay);
      CheckPreservedValues(scan_end_states, &replay);
      for (const auto& [id, bits] : driven) fill.at(id) = bits;
      for (const auto& [id, value] : replay.TakeControlEvents()) {
        fill.at(id) = value ? *value : ResetFill(id);
      }
      if (step.primary_reads.empty()) continue;
      Values concrete;
      const auto seed = [&](size_t id) {
        if (netlist_.nodes[id].model == ModelKind::kRegister ||
            PrimaryInput(netlist_.nodes[id]) || replay.IsDriven(id)) {
          concrete.emplace(id,
                           SymbolicValue::Literal(context_, replay.Value(id)));
        }
      };
      const auto& candidates = PrimaryStateCandidates();
      if (candidates) {
        for (size_t id : *candidates) seed(id);
      } else {
        for (size_t id = 0; id < netlist_.nodes.size(); ++id) seed(id);
      }
      SymbolicNetwork actual(netlist_, context_, std::move(concrete),
                             global_resets_);
      std::vector<BitReference> bits;
      for (const auto& read : step.primary_reads) {
        const Key key{read.bit.node, read.bit.index};
        if (!requested.count(key) || !observed_bits.insert(key).second) {
          throw std::runtime_error("unexpected primary replay observation");
        }
        const auto& route = data_read_routes_->routes.at(key).at(read.route);
        for (const auto& guard : route.guards) {
          if (!DataReadGuardActive(actual, guard).simplify().is_true()) {
            throw std::runtime_error(
                "actual primary read route is inactive or unknown");
          }
        }
        bits.push_back(read.bit);
      }
      if (observe) observe(bits, replay.ReadBits(bits));
    }
    if (observed_bits != requested) {
      throw std::runtime_error(
          "primary replay did not observe every requested bit");
    }
    CheckPreservedValues(end_goals, &replay);
    CheckPreservedValues(caller_goals, &replay);
    state_.Restore(replay);
    fill_ = std::move(fill);
  }
  std::vector<ScanStep> ApplyCallerGoals(
      const std::vector<Operation>& operations, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      bool physical, const PioObservation& observe,
      const std::map<size_t, std::string>& caller_goals, bool allow_selectors) {
    if (caller_goals.empty()) {
      return Apply(operations, together, preserved, explicit_writes,
                   std::nullopt, physical, observe, false, allow_selectors);
    }
    ValidateOpaquePreserved(caller_goals);
    // Retain hardware state only; rebuilding structural solver caches is
    // costly.
    NetworkState previous(state_);
    auto previous_fill = fill_;
    auto previous_queue = opaque_queues_;
    auto previous_applied = opaque_applied_;
    auto previous_compares = opaque_compares_;
    auto previous_notes = opaque_notes_;
    auto previous_execution =
        execution_ ? std::make_unique<TapExecution>(*execution_) : nullptr;
    try {
      auto steps = Apply(operations, together, preserved, explicit_writes,
                         std::nullopt, physical, observe);
      CheckPreservedValues(caller_goals);
      return steps;
    } catch (...) {
      state_.Restore(previous);
      fill_ = std::move(previous_fill);
      opaque_queues_ = std::move(previous_queue);
      opaque_applied_ = std::move(previous_applied);
      opaque_compares_ = std::move(previous_compares);
      opaque_notes_ = std::move(previous_notes);
      execution_ = std::move(previous_execution);
      InvalidateRawRoute();
      throw;
    }
  }
  struct TapPlanControls {
    std::map<size_t, std::string> masks, data_masks;
    std::set<Key> seen;

    bool Match(const Impl& scheduler) const {
      return masks == scheduler.control_masks_ &&
             data_masks == scheduler.data_control_masks_ &&
             seen == scheduler.control_seen_;
    }
  };

  struct TapPlan {
    std::vector<std::string> arguments;
    NetworkState initial_state, final_state;
    TapExecution initial_tap, final_tap;
    std::map<size_t, std::string> initial_fill, final_fill;
    TapPlanControls controls;
    std::vector<ScanStep> steps;
  };

  bool CanReuseTapPlan(const Operation& operation) const {
    return tap_ && !opaque_model_ && tap_ready_ && global_resets_ == "00" &&
           !tap_->inserted_controller && netlist_.taps.size() == 1 &&
           roots_.size() == 1 && !client_controls_ &&
           fanout_reset_checks_.empty() && end_states_.empty() &&
           netlist_.nodes.size() <= 128 && operation.command == "iWrite" &&
           operation.arguments.size() == 2 && !operation.callback &&
           !operation.callback_execution &&
           !operation.callback_read_execution &&
           !operation.callback_prerequisite &&
           operation.callback_preserved.empty() &&
           operation.callback_consumed.empty() &&
           std::all_of(netlist_.nodes.begin(), netlist_.nodes.end(),
                       [](const auto& node) {
                         return node.Width() <= 256 && !PrimaryInput(node) &&
                                node.kind != "DataRegister";
                       });
  }

  std::optional<std::vector<ScanStep>> ReplayTapPlan(const TapPlan& plan) {
    auto run = std::make_unique<TapExecution>(*execution_);
    auto steps = plan.steps;
    const auto& tap = *netlist_.taps.begin();
    const auto input = tap.second.pins.at("tap_scan_in");
    const auto& port = netlist_.nodes.at(input);
    const BitReference pin{input, port.left};
    const auto endpoint =
        port.BaseName() +
        (port.indexed ? "[" + std::to_string(port.left) + "]" : "");
    try {
      for (size_t i = 0; i < steps.size(); ++i) {
        auto& step = steps[i];
        if (step.input != endpoint) return std::nullopt;
        run->TakeResetEvents();
        run->TakeControlEvents();
        step.tap_vectors.clear();
        const std::vector<std::pair<BitReference, ScanLane>> lanes{
            {pin,
             {step.input, step.output, step.serial, step.serial_expected}}};
        const auto compare = [&](size_t tick, const NetworkState&) {
          const auto expected = step.serial_expected.at(tick);
          if (expected != 'x' && run->ReadTdo(tap.first) != expected) {
            throw std::runtime_error("reused TAP plan has a different capture");
          }
        };
        ReplayTapStep(step, lanes, {}, run.get(), {}, compare);
        const auto& original = plan.steps[i].tap_vectors;
        const bool same_vectors = std::equal(
            step.tap_vectors.begin(), step.tap_vectors.end(), original.begin(),
            original.end(), [](const auto& a, const auto& b) {
              return std::tie(a.clocks, a.drives, a.compares, a.duration,
                              a.repetitions) == std::tie(b.clocks, b.drives,
                                                         b.compares, b.duration,
                                                         b.repetitions);
            });
        if (!same_vectors) return std::nullopt;
      }
    } catch (const std::runtime_error&) {
      return std::nullopt;
    }
    if (!run->SameState(plan.final_tap)) return std::nullopt;
    auto fill = plan.final_fill;
    state_.Restore(plan.final_state);
    execution_ = std::move(run);
    fill_ = std::move(fill);
    return steps;
  }

  // Find registers whose intermediate bits feed other shift stages,
  // including through hidden mux alternatives.
  // Selectors read update storage unless a scan port switches back to the
  // shift path, as in SymbolicNetwork::Value.
  bool FindShiftProducers() {
    using Source = std::pair<size_t, bool>;
    std::vector<Source> pending;
    for (size_t id : registers_) {
      const auto& input = netlist_.nodes[id].inputs.at("ScanInSource");
      pending.emplace_back(input.at(0).node, true);
    }
    std::set<Source> seen;
    while (!pending.empty()) {
      const auto [id, scan] = pending.back();
      pending.pop_back();
      if (id == kMissing || !seen.emplace(id, scan).second) continue;
      const auto& node = netlist_.nodes[id];
      if (node.kind == "ScanRegister") {
        if (scan && node.Width() > 1) shift_producers_.insert(id);
        continue;
      }
      if (node.model != ModelKind::kPort && node.model != ModelKind::kMux) {
        return false;
      }
      const bool serial = scan || node.kind == "ScanInPort" ||
                          node.kind == "ScanOutPort" || node.kind == "ScanMux";
      for (const auto& [role, bits] : node.inputs) {
        for (const auto& bit : bits) {
          pending.emplace_back(bit.node, serial && role == "Source");
        }
      }
      for (const auto& choice : node.choices) {
        for (const auto& bit : choice.source) {
          pending.emplace_back(bit.node, serial);
        }
      }
    }
    return true;
  }

  bool PrepareShiftHistory() {
    // Each frame charges at most six overhead clocks, one full
    // path and one change per register. The same signed range covers
    // individual lengths, ticks and the difference used for padding.
    const size_t maximum = MaximumScanLength();
    const size_t per_frame = std::max(maximum + 6, registers_.size());
    if (per_frame > 511 || !FindShiftProducers()) return false;
    // Six frames fit in a signed 12-bit counter through 341 per frame.
    lookahead_frames_ = per_frame <= 341 ? 6 : 4;
    scan_count_bits_ = 12;
    while (lookahead_frames_ * per_frame <
           (size_t{1} << (scan_count_bits_ - 2))) {
      --scan_count_bits_;
    }

    // The parallel clock count is the maximum of the two active paths,
    // hence always a length of one of them. Bound unions at every mux.
    constexpr size_t kMaxLengths = 16;
    std::vector<std::set<size_t>> lengths(graph_.size());
    for (size_t id : order_) {
      const auto& vertex = graph_[id];
      if (vertex.input) lengths[id].insert(0);
      const auto reg = vertex.bit.node;
      const size_t width =
          reg != kMissing && netlist_.nodes[reg].kind == "ScanRegister"
              ? netlist_.nodes[reg].Width()
              : 0;
      for (const auto& edge : vertex.edges) {
        for (size_t length : lengths[edge.next]) {
          lengths[id].insert(length + width);
          if (lengths[id].size() > kMaxLengths) return false;
        }
      }
    }
    for (size_t root : roots_) {
      if (lengths[root].empty()) return false;
      shift_lengths_.insert(lengths[root].begin(), lengths[root].end());
      if (shift_lengths_.size() > kMaxLengths) return false;
    }
    // The predicates tick < clocks and tick < clocks - lane_length
    // can only change at a path length or a difference of two lengths.
    // Share those comparisons, never the input bits at different ticks.
    shift_thresholds_.resize(maximum + 1);
    for (size_t length : shift_lengths_) {
      shift_thresholds_[length] = length;
      for (size_t lane : shift_lengths_) {
        if (lane < length) shift_thresholds_[length - lane] = length - lane;
      }
    }
    for (size_t i = 1; i <= maximum; ++i) {
      shift_thresholds_[i] =
          std::max(shift_thresholds_[i], shift_thresholds_[i - 1]);
    }
    return !shift_lengths_.empty();
  }

  std::vector<size_t> SelectorGates(size_t id) const {
    const auto& nodes = netlist_.nodes;
    const auto owner = register_taps_.at(id);
    std::vector<size_t> gates;
    auto input = nodes[id].inputs.at("ScanInSource").front();
    while (input.node != kMissing && nodes[input.node].kind == "ScanRegister") {
      const auto gate = input.node;
      if (gates.size() == 6 || input.inverted || nodes[gate].Width() != 1 ||
          !register_taps_.count(gate) || register_taps_.at(gate) != owner) {
        return {};
      }
      gates.push_back(gate);
      input = nodes[gate].inputs.at("ScanInSource").front();
    }
    if (gates.size() < 2 || input.node == kMissing ||
        nodes[input.node].kind != "ScanInPort" || input.inverted) {
      return {};
    }
    std::reverse(gates.begin(), gates.end());
    return gates;
  }

  // Open a simple chain one visible selector at a time. The one-frame
  // solves replay all lanes, including hidden shifts. We make no claim
  // about the minimum cost of the resulting sequence.
  std::optional<std::vector<ScanStep>> GreedySelectorWrite(
      const Operation& write, size_t id) {
    const auto& nodes = netlist_.nodes;
    const auto owner = register_taps_.at(id);
    const auto peer = instruction_registers_.begin()->first == owner
                          ? instruction_registers_.rbegin()->first
                          : instruction_registers_.begin()->first;
    const auto& tap = *instruction_registers_.at(owner);
    const auto& other = *instruction_registers_.at(peer);
    const auto target = ResolvePdlTarget(netlist_, nodes[id].name);
    // Prerequisites must not change the fill used for a partial write.
    if (PdlDataValue(context_, netlist_, target, write.arguments[1])
            .find('x') != std::string::npos) {
      return {};
    }
    const auto gates = SelectorGates(id);
    if (gates.empty()) return {};
    for (size_t gate : gates) {
      if (state_.Value(gate) != "0") return {};
    }
    const bool park =
        tap.pins.at("tap_scan_mode") == other.pins.at("tap_scan_mode") ||
        gates.size() > nodes[peer].Width();
    const size_t frames = gates.size() + 1 + park;
    if (frames > 1048576 / EventWorkSize() / (MaximumScanLength() + 1) ||
        frames * reset_work_ > 1048576) {
      return {};
    }

    const auto start = std::chrono::steady_clock::now();
    std::vector<ScanStep> steps;
    const auto load = [&](size_t reg, const std::string& bits) {
      return Operation{
          "iWrite", {nodes[reg].name, "0b" + bits}, write.origin, {}};
    };
    const auto append = [&](std::vector<Operation> batch, bool pad) {
      if (std::chrono::steady_clock::now() - start > std::chrono::seconds(15)) {
        return false;
      }
      // An explicit IR load would suppress the implicit capture comparison.
      // Request that comparison on the same physical frame.
      if (pad) batch.push_back(load(peer, state_.Value(peer)));
      const bool parking = park && steps.empty();
      if (parking || pad) {
        batch.push_back({"iRead",
                         {nodes[peer].name, "0b" + other.bsdl.capture},
                         write.origin,
                         {}});
      }
      if (parking) {
        batch.push_back({"iRead",
                         {nodes[owner].name, "0b" + tap.bsdl.capture},
                         write.origin,
                         {}});
      }
      auto one = Solve(batch, pad, 1, {}, false, {}, true, true);
      if (one.size() != 1) return false;
      const auto& ir = one.front().instruction_taps;
      if (ir.count(owner) != parking || ir.count(peer) != (parking || pad)) {
        return false;
      }
      steps.push_back(std::move(one.front()));
      return true;
    };
    if (park) {
      const auto code = other.bsdl.opcodes.find("IDCODE");
      if (code == other.bsdl.opcodes.end() || code->second.empty() ||
          !append({load(peer, code->second.front()),
                   load(owner, state_.Value(owner))},
                  false)) {
        return {};
      }
    }

    const auto output = tap.pins.at("tap_scan_out");
    const auto root = ids_.find({output, nodes[output].left});
    if (root == ids_.end()) return {};
    const auto visible = [](const ConcretePath& path, size_t reg) {
      return std::any_of(path.registers.begin(), path.registers.end(),
                         [reg](const auto& item) { return item.first == reg; });
    };
    std::vector<Operation> batch;
    for (size_t i = 0; i < gates.size(); ++i) {
      const auto gate = gates[i];
      const auto next = i + 1 < gates.size() ? gates[i + 1] : id;
      NetworkState snapshot(state_);
      snapshot.SetTapOutput(tap.ir_select, '0');
      snapshot.SetTapOutput(other.ir_select, '0');
      const auto path = TraceSerialPath(snapshot, root->second, false);
      if (!visible(path, gate) || visible(path, next)) return {};
      // A one-bit predecessor can be ordinary data. Only changing this
      // gate's update bit from zero to one must expose the next stage.
      snapshot.SetRegister(gate, state_.Value(gate, true), "1");
      if (!visible(TraceSerialPath(snapshot, root->second, false), next)) {
        return {};
      }
      batch.push_back(load(gate, "1"));
      if (!append(batch, !park && path.width < gates.size())) return {};
    }
    batch.push_back(write);
    if (!append(std::move(batch), false)) return {};
    return steps;
  }

  bool SelectorNetwork() const {
    return instruction_registers_.size() == 2 && parallel_chains_ &&
           !shared_tap_input_ && tap_clocks_.size() == 1 && clients_.empty() &&
           inserted_bypass_registers_.empty() && netlist_.serial_taps.empty() &&
           tap_ready_ && !feedback_resets_ && overrides_.pins.empty() &&
           end_states_.empty() && state_.DataRegisters().order.empty();
  }

  bool SelfCapturingTarget(size_t id) const {
    const auto& node = netlist_.nodes[id];
    return node.kind == "ScanRegister" && node.Width() <= 256 &&
           register_taps_.count(id) && node.inputs.count("CaptureSource") &&
           node.inputs.at("CaptureSource") ==
               ResolvePdlTarget(netlist_, node.name).bits;
  }

  // Recognize a visible wide access or an explicit selector-opening frame.
  // This only selects an encoding. Every requested operation still has to
  // solve and replay in a single frame, including the peer comparisons.
  bool WideSelectorFrame(const std::vector<Operation>& operations,
                         const std::set<size_t>& required,
                         const std::map<size_t, std::string>& goals) const {
    for (const auto& op : operations) {
      const auto found = netlist_.node_ids.find(op.arguments.front());
      if (found == netlist_.node_ids.end() ||
          netlist_.nodes[found->second].kind != "ScanRegister") {
        return false;
      }
    }
    for (size_t id : registers_) {
      if (netlist_.nodes[id].Width() < 64 || !SelfCapturingTarget(id)) continue;
      const auto gates = SelectorGates(id);
      if (gates.empty()) continue;
      if (required.count(id)) {
        if (!std::all_of(gates.begin(), gates.end(), [&](size_t gate) {
              return state_.Value(gate) == "1";
            })) {
          return false;
        }
      } else {
        const auto first = goals.find(gates.front());
        if (first == goals.end() || first->second != "1") continue;
      }
      // A serial predecessor may be payload, even if it is only one bit.
      const auto routing = RoutingBits(false);
      return std::all_of(gates.begin(), gates.end(),
                         [&](size_t gate) { return routing.count(gate); });
    }
    return false;
  }

  std::optional<std::vector<ScanStep>> TryAdjacentRead(
      const std::vector<Operation>& writes, ReadAhead next_read) {
    const auto& read = *next_read.read;
    if (!SelectorNetwork() || (next_read.idle_count && stil_) ||
        writes.front().command != "iWrite" ||
        writes.front().arguments.size() != 2 || read.command != "iRead" ||
        read.arguments.empty() ||
        writes.front().arguments.front() != read.arguments.front()) {
      return {};
    }
    const auto target = netlist_.node_ids.find(read.arguments.front());
    if (target == netlist_.node_ids.end()) return {};
    const auto id = target->second;
    const auto& node = netlist_.nodes[id];
    if (node.name != read.arguments.front() || !SelfCapturingTarget(id)) {
      return {};
    }
    uint64_t cycles = 0;
    if (next_read.idle_count) {
      try {
        cycles = PdlCycleCount(context_, *next_read.idle_count);
      } catch (const std::runtime_error&) {
        // Leave a later operand error to the caller in execution order.
        return {};
      }
      if (!cycles) return {};
    }
    // Retry a rejected greedy proposal from the original TAP state. A
    // visible target needs neither planner.
    for (bool greedy : {true, false}) {
      if (!greedy && node.Width() > 128) break;
      if (greedy && stil_) continue;
      try {
        Impl trial(*this);
        if (!trial.PrepareShiftHistory() || !trial.HiddenTarget(id)) return {};
        std::optional<std::vector<ScanStep>> steps;
        if (greedy) {
          steps = trial.GreedySelectorWrite(writes.front(), id);
        } else {
          trial.next_capture_ = id;
          steps = trial.Solve(writes, false, trial.lookahead_frames_, {}, false,
                              {}, true, true);
        }
        if (!steps || steps->size() < 3) continue;
        // Use a normal one-frame solve on a separate copy. Only the real
        // read may report comparisons or advance the TAPs past the write.
        Impl preview(trial);
        if (cycles) {
          // Check both idle edges, then replay the actual pin drives and fill
          // changes on the preview only. The caller still owns the real wait.
          preview.CheckStationaryTap({});
          preview.Idle(cycles, {}, false, nullptr);
          if (!preview.state_.SameState(trial.state_) ||
              preview.fill_ != trial.fill_) {
            continue;
          }
        }
        if (greedy && node.Width() >= 64 && !preview.PrepareShiftHistory()) {
          continue;
        }
        if (preview.Solve({read}, false, 1, {}, false, {}, true, true).size() !=
            1) {
          continue;
        }
        state_.Restore(trial.state_);
        fill_ = std::move(trial.fill_);
        execution_ = std::move(trial.execution_);
        return steps;
      } catch (const std::runtime_error&) {
        // Retain the original state and ordinary scheduler diagnostics.
      }
    }
    return {};
  }

  std::vector<ScanStep> ApplyNative(
      const std::vector<Operation>& operations, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      std::optional<size_t> permitted_tap_data, bool physical,
      const PioObservation& observe, bool allow_selectors,
      std::chrono::steady_clock::time_point start) {
    if (physical && !tap_) {
      throw std::runtime_error(
          "physical PDL requires one exact physical TAP CSU");
    }
    if (physical && !end_states_.empty()) {
      throw std::runtime_error("physical PDL cannot use iApplyEndState");
    }
    const auto previous_fill = fill_;
    try {
      for (const auto& [id, bits] : end_states_) {
        for (size_t i = 0; i < bits.size(); ++i) {
          if (bits[i] != 'x') fill_.at(id)[i] = bits[i];
        }
      }
      // Match Solve's empty-apply exit before constructing an event proof.
      if (operations.empty() && !NeedsEndState(end_states_)) return {};
      const auto solve = [&] {
        return Solve(operations, together, shared_tap_input_ ? 1 : kMaxSteps,
                     {}, true, preserved, explicit_writes, std::nullopt,
                     permitted_tap_data, physical, observe, nullptr,
                     allow_selectors, start);
      };
      if (!together && !physical && !permitted_tap_data && !observe &&
          explicit_writes && preserved.empty() && operations.size() == 1 &&
          CanReuseTapPlan(operations.front())) {
        const auto& arguments = operations.front().arguments;
        for (const auto& plan : tap_plans_) {
          if (arguments == plan->arguments && fill_ == plan->initial_fill &&
              plan->controls.Match(*this) &&
              state_.SameState(plan->initial_state) &&
              execution_->SameState(plan->initial_tap)) {
            if (auto steps = ReplayTapPlan(*plan)) return std::move(*steps);
            break;
          }
        }
        NetworkState initial_state(state_);
        TapExecution initial_tap(*execution_);
        TapPlanControls controls{control_masks_, data_control_masks_,
                                 control_seen_};
        auto steps = solve();
        // ReplayTapPlan clocks every edge. A plan that needs compact replay
        // must go through the fixed-chain proof again on the next apply.
        if (controls.Match(*this) && steps.size() > 1 &&
            std::all_of(steps.begin(), steps.end(), [&](const auto& step) {
              return step.lanes.empty() && !step.serial.empty() &&
                     FitsTapReplay(step);
            })) {
          try {
            auto plan = std::make_shared<const TapPlan>(
                TapPlan{arguments, std::move(initial_state), state_,
                        std::move(initial_tap), *execution_, previous_fill,
                        fill_, std::move(controls), steps});
            constexpr size_t kPlanLimit = 4;
            if (tap_plans_.size() == kPlanLimit) {
              tap_plans_.erase(tap_plans_.begin());
            }
            tap_plans_.push_back(std::move(plan));
          } catch (const std::bad_alloc&) {
            // The successful apply already committed before memoization.
          }
        }
        return steps;
      }
      return solve();
    } catch (const std::exception& error) {
      fill_ = previous_fill;
      std::string message = together ? "iApply -together: " : "";
      message += error.what();
      for (const auto& [id, value] : preserved) {
        message += "\n  reserved " + netlist_.nodes.at(id).name + " = " + value;
      }
      for (const auto& operation : operations) {
        message += "\n  " + operation.origin + ": " + operation.command;
        for (const auto& arg : operation.arguments) message += " " + arg;
        for (const auto& frame : operation.call_stack) {
          message += "\n    while " + frame;
        }
      }
      throw std::runtime_error(message);
    }
  }

  std::vector<std::vector<Operation>> ResetPrerequisites(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& unwritten,
      const ResetPreview* preview) {
    ValidateOpaquePreserved(preserved);
    ValidateOpaquePreserved(unwritten);
    std::set<size_t> targets;
    if (preview) {
      for (const auto& entry : preview->blocked) targets.insert(entry.first);
    } else {
      targets = ResetTargets(operations);
    }
    std::set<size_t> controls;
    std::vector<size_t> pending(targets.begin(), targets.end());
    while (!pending.empty()) {
      const auto id = pending.back();
      pending.pop_back();
      const auto pins = reset_pins_.find(id);
      if (pins != reset_pins_.end()) {
        controls.insert(pins->second.begin(), pins->second.end());
      }
      const auto found = reset_dependencies_.find(id);
      if (found == reset_dependencies_.end()) continue;
      for (size_t parent : found->second) {
        if (controls.insert(parent).second) pending.push_back(parent);
      }
    }
    if (controls.empty()) return {};
    targets.insert(controls.begin(), controls.end());
    z3::optimize solver(context_);
    z3::params parameters(context_);
    parameters.set("timeout", 2000U);
    solver.set(parameters);
    Values assignments;
    std::map<size_t, SymbolicValue> choices;
    std::vector<z3::expr> tie_breaks;
    auto changes = context_.int_val(0);
    size_t total_bits = 0;
    for (const auto& [name, id] : netlist_.node_ids) {
      const auto& node = netlist_.nodes[id];
      if (controls.count(id) && node.kind == "DataRegister" &&
          !state_.DataRegisters().writes.count(id)) {
        assignments.emplace(id,
                            SymbolicValue::Literal(context_, state_.Value(id)));
      } else if (controls.count(id)) {
        const bool pin = PrimaryInput(node);
        if ((!pin && node.kind != "ScanRegister" &&
             node.kind != "DataRegister") ||
            instruction_registers_.count(id)) {
          throw std::runtime_error(
              "local-reset control is not a writable register: " + name);
        }
        total_bits += node.Width();
        if (total_bits > 4096) {
          throw std::runtime_error("local-reset solver bit limit exceeded");
        }
        const auto bits =
            context_.bv_const(("reset_" + name).c_str(), node.Width());
        auto known =
            SymbolicValue::Literal(context_, std::string(node.Width(), '1'))
                .bits;
        const auto previous =
            SymbolicValue::Literal(context_, state_.Value(id));
        if (pin) {
          // Leave unknown and unrelated input bits untouched unless needed.
          known = previous.known |
                  context_.bv_const(("drive_" + name).c_str(), node.Width());
          solver.add((bits & ~known) == 0);
        }
        const auto frozen = unwritten.find(id);
        if (frozen != unwritten.end()) {
          const auto mask = SymbolicValue::Literal(context_, frozen->second);
          known = (known & ~mask.bits) | (previous.known & mask.bits);
          solver.add((bits & mask.bits) == (previous.bits & mask.bits));
        }
        const SymbolicValue value{bits, known};
        assignments.emplace(id, value);
        choices.emplace(id, value);
        const auto held = preserved.find(id);
        if (held != preserved.end()) {
          solver.add(
              Matches(value, SymbolicValue::Literal(context_, held->second)));
        }
        changes =
            changes + z3::ite(bits == previous.bits && previous.known == known,
                              context_.int_val(0), context_.int_val(1));
        const auto fill = SymbolicValue::Literal(context_, fill_.at(id));
        if (pin) {
          tie_breaks.push_back((bits ^ previous.bits) |
                               (known ^ previous.known));
        }
        tie_breaks.push_back(bits ^ fill.bits);
      } else if (node.model == ModelKind::kRegister || state_.IsDriven(id)) {
        assignments.emplace(id,
                            SymbolicValue::Literal(context_, state_.Value(id)));
      }
    }
    SymbolicNetwork values(netlist_, context_, std::move(assignments),
                           global_resets_);
    for (size_t id : targets) {
      const auto& node = netlist_.nodes[id];
      if (!node.reset) continue;
      // Evaluate this access after the call's earlier pin writes. Keep the
      // caller variables and their reservation constraints at entry values.
      Values applied, restore;
      if (preview && preview->blocked.count(id)) {
        for (const auto& [pin, bits] : preview->blocked.at(id)) {
          const auto& entry = choices.at(pin);
          const auto supplied = SymbolicValue::Literal(context_, bits);
          applied.emplace(
              pin, SymbolicValue{(entry.bits & ~supplied.known) | supplied.bits,
                                 entry.known | supplied.known});
          restore.emplace(pin, entry);
        }
      }
      values.Assign(applied);
      solver.add(Known(values.Read(*node.reset), false));
      values.Assign(restore);
    }
    solver.minimize(changes);
    for (const auto& tie : tie_breaks) solver.minimize(tie);
    const auto result = solver.check();
    if (result != z3::sat) {
      std::string message =
          result == z3::unsat
              ? "local-reset requirements cannot be released together before "
                "this write/call"
              : "local-reset solver limit; release feasibility not proved";
      for (size_t id : controls) {
        if (netlist_.nodes[id].kind == "DataRegister" && !choices.count(id)) {
          message += "\n  fixed DataRegister reset control " +
                     netlist_.nodes[id].name + " = " + state_.Value(id);
        }
      }
      for (const auto& [id, value] : preserved) {
        if (controls.count(id)) {
          message +=
              "\n  reserved " + netlist_.nodes.at(id).name + " = " + value;
        }
      }
      for (const auto& [id, mask] : unwritten) {
        if (controls.count(id)) {
          message +=
              "\n  taken-but-unwritten resource " + netlist_.nodes.at(id).name;
        }
      }
      throw std::runtime_error(message);
    }
    const auto model = solver.get_model();
    std::map<size_t, std::string> replacements;
    for (const auto& [id, choice] : choices) {
      const auto bits = Decode(model, choice);
      if (bits != state_.Value(id)) replacements.emplace(id, bits);
    }
    return GroupResetWrites(replacements, &unwritten);
  }

  std::vector<std::vector<Operation>> GroupResetWrites(
      const std::map<size_t, std::string>& replacements,
      const std::map<size_t, std::string>* unwritten = nullptr) const {
    // Component numbers are topological. Visit only components being
    // written, even when a long program releases one control at a time.
    std::set<size_t> groups_to_write;
    for (const auto& [id, bits] : replacements) {
      if (!PrimaryInput(netlist_.nodes.at(id))) {
        groups_to_write.insert(reset_component_.at(id));
      }
    }
    std::map<size_t, size_t> levels;
    for (size_t group : groups_to_write) {
      const auto& component = reset_components_.at(group);
      size_t level = 0;
      for (size_t id : component) {
        const auto pins = reset_pins_.find(id);
        if (pins != reset_pins_.end() &&
            std::any_of(pins->second.begin(), pins->second.end(),
                        [&](size_t pin) { return replacements.count(pin); })) {
          level = std::max(level, size_t{1});
        }
        for (size_t parent : reset_dependencies_.at(id)) {
          const auto found = levels.find(reset_component_.at(parent));
          if (found != levels.end()) level = std::max(level, found->second + 1);
        }
      }
      levels.emplace(group, level);
    }
    std::map<size_t, std::vector<Operation>> layers;
    for (const auto& [id, bits] : replacements) {
      const auto& node = netlist_.nodes[id];
      const bool pin = PrimaryInput(node);
      const size_t level = pin ? 0 : levels.at(reset_component_.at(id));
      std::string skip(node.Width(), '0');
      if (!unwritten) {
        // A recorded release uses x for bits outside the release.
        for (size_t i = 0; i < bits.size(); ++i) {
          if (bits[i] == 'x') skip[i] = '1';
        }
      } else if (pin) {
        const auto previous = state_.Value(id);
        for (size_t i = 0; i < bits.size(); ++i) {
          if (bits[i] == previous[i]) skip[i] = '1';
        }
      } else if (unwritten->count(id)) {
        skip = unwritten->at(id);
      }
      if (skip.find('1') == std::string::npos) {
        layers[level].push_back(
            {"iWrite", {node.name, "0b" + bits}, node.origin, {}});
      } else {
        // Do not turn a taken-but-unwritten bit into a protected assignment.
        for (size_t begin = 0; begin < bits.size();) {
          if (skip[begin] == '1') {
            ++begin;
            continue;
          }
          size_t end = begin + 1;
          while (end < bits.size() && skip[end] == '0') ++end;
          const auto index = [&](size_t offset) {
            return node.left + (node.left <= node.right
                                    ? static_cast<int64_t>(offset)
                                    : -static_cast<int64_t>(offset));
          };
          std::string name =
              node.BaseName() + "[" + std::to_string(index(begin));
          if (end > begin + 1) name += ":" + std::to_string(index(end - 1));
          name += "]";
          layers[level].push_back(
              {"iWrite",
               {name, "0b" + bits.substr(begin, end - begin)},
               node.origin,
               {}});
          begin = end;
        }
      }
    }
    std::vector<std::vector<Operation>> groups;
    for (auto& [level, group] : layers) {
      std::sort(group.begin(), group.end(), [](const auto& a, const auto& b) {
        return a.arguments[0] < b.arguments[0];
      });
      groups.push_back(std::move(group));
    }
    return groups;
  }
  void CheckLocalResets(const std::vector<Operation>& operations,
                        ResetPreview* preview) const {
    for (size_t id : ResetTargets(operations)) {
      const auto found = reset_dependencies_.find(id);
      const auto& node = netlist_.nodes[id];
      if ((reset_pins_.count(id) ||
           (found != reset_dependencies_.end() && !found->second.empty())) &&
          node.reset && state_.Read(*node.reset) != '0') {
        if (preview) {
          auto [access, first] = preview->blocked.try_emplace(id);
          if (first && reset_pins_.count(id)) {
            for (size_t pin : reset_pins_.at(id)) {
              const auto& input = netlist_.nodes.at(pin);
              auto it = preview->written.lower_bound(
                  {pin, std::numeric_limits<int64_t>::min()});
              if (it == preview->written.end() || it->first != pin) continue;
              const auto value = state_.Value(pin);
              std::string bits(input.Width(), 'x');
              for (; it != preview->written.end() && it->first == pin; ++it) {
                const size_t offset = Offset(input, it->second);
                bits[offset] = value[offset];
              }
              access->second.emplace(pin, std::move(bits));
            }
          }
          continue;
        }
        throw std::runtime_error(
            node.origin + ": local-reset remains active or unknown for " +
            node.name +
            "; cannot repair this access without changing a procedure or "
            "pending group");
      }
    }
  }

 private:
  std::map<size_t, std::string> DesiredPreserved(
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& end_goals, bool explicit_writes,
      const std::vector<Operation>& operations) {
    auto desired = preserved;
    for (const auto& [id, value] : preserved) {
      const auto& node = netlist_.nodes.at(id);
      if (!IsReservableResource(node) || value.size() != node.Width() ||
          value.find_first_not_of("01x") != std::string::npos) {
        throw std::runtime_error("invalid reserved resource value");
      }
    }
    // Physical goals may include mapped child enables. Only original logical
    // assignments may replace taken bits; a child write is not a parent write.
    if (explicit_writes && !preserved.empty()) {
      for (const auto& operation : operations) {
        if (operation.command != "iWrite") continue;
        const auto target =
            ResolvePdlTarget(netlist_, operation.arguments.at(0));
        if (std::none_of(
                target.bits.begin(), target.bits.end(),
                [&](const auto& bit) { return desired.count(bit.node); })) {
          continue;
        }
        const auto bits =
            PdlDataValue(context_, netlist_, target, operation.arguments.at(1));
        for (size_t i = 0; i < bits.size(); ++i) {
          const auto& ref = target.bits[i];
          if (!desired.count(ref.node) || bits[i] == 'x') continue;
          auto& value = desired.at(ref.node).at(
              Offset(netlist_.nodes[ref.node], ref.index));
          if (value != 'x') {
            value = ref.inverted ? (bits[i] == '1' ? '0' : '1') : bits[i];
          }
        }
      }
    }
    for (const auto& [id, value] : desired) {
      const auto& node = netlist_.nodes.at(id);
      const auto defaults = end_goals.find(id);
      if (defaults != end_goals.end()) {
        for (size_t i = 0; i < value.size(); ++i) {
          if (value[i] != 'x' && defaults->second[i] != 'x' &&
              defaults->second[i] != value[i]) {
            throw std::runtime_error(
                node.origin + ": iApplyEndState conflicts with reserved " +
                node.name);
          }
        }
      }
    }
    return desired;
  }
  void ConstrainPreserved(z3::optimize& solver, SymbolicNetwork& state,
                          const std::map<size_t, std::string>& preserved,
                          const std::map<size_t, std::string>& desired,
                          std::map<size_t, z3::expr>& changed) {
    for (const auto& [id, previous] : preserved) {
      const auto old = SymbolicValue::Literal(context_, previous);
      const auto wanted = SymbolicValue::Literal(context_, desired.at(id));
      const auto value = state.Value(id);
      solver.add((!changed.at(id) && Matches(value, old)) ||
                 Matches(value, wanted));
      changed.at(id) = changed.at(id) || Matches(value, wanted);
    }
  }
  void CheckPreserved(const NetworkState& state,
                      std::map<size_t, std::string>& held,
                      const std::map<size_t, std::string>& desired) const {
    for (auto& [id, previous] : held) {
      const auto actual = Masked(state.Value(id), previous);
      if (actual != previous && actual != desired.at(id)) {
        throw std::runtime_error("concrete replay changed reserved resource " +
                                 netlist_.nodes.at(id).name);
      }
      previous = actual;
    }
  }
  void AppendReadScope(const NetlistNode& node, const std::string& comparison,
                       const std::set<Key>& scope,
                       std::map<std::string, std::string>* expected) const {
    const auto target = ResolvePdlTarget(netlist_, node.name);
    const auto requested = [&](size_t i) {
      return scope.count({target.bits[i].node, target.bits[i].index});
    };
    const auto index = [&](size_t i) {
      return node.left + (node.left <= node.right ? static_cast<int64_t>(i)
                                                  : -static_cast<int64_t>(i));
    };
    for (size_t begin = 0; begin < target.bits.size();) {
      if (!requested(begin)) {
        ++begin;
        continue;
      }
      size_t end = begin + 1;
      while (end < target.bits.size() && requested(end)) ++end;
      std::string name = node.name;
      if (begin != 0 || end != target.bits.size()) {
        name += "[" + std::to_string(index(begin));
        if (end != begin + 1) name += ":" + std::to_string(index(end - 1));
        name += "]";
      }
      expected->insert_or_assign(name, comparison.substr(begin, end - begin));
      begin = end;
    }
  }
  struct AccessGroup {
    bool read = false;
    std::set<size_t> members, requested;
  };
  std::tuple<std::string, std::set<size_t>, std::vector<size_t>, bool>
  CheckAccessGroups(
      const std::map<std::pair<size_t, bool>, AccessGroup>& groups) const {
    std::string access_context;
    std::set<size_t> grouped_reads;
    bool independent_instructions = false;
    for (const auto& [key, group] : groups) {
      const auto irs = std::count_if(
          group.members.begin(), group.members.end(),
          [&](size_t id) { return instruction_registers_.count(id); });
      if (irs != 0 && static_cast<size_t>(irs) != group.members.size()) {
        const auto& members = group.members;
        const bool separate = std::all_of(
            group.members.begin(), group.members.end(), [&](size_t id) {
              const auto owner = register_taps_.find(id);
              return owner != register_taps_.end() &&
                     (instruction_registers_.count(id) ||
                      !members.count(owner->second));
            });
        if (!separate) {
          throw std::runtime_error(
              "IR and DR registers cannot share a simultaneous access");
        }
        for (size_t ir : group.members) {
          if (!instruction_registers_.count(ir)) continue;
          const auto mode =
              instruction_registers_.at(ir)->pins.at("tap_scan_mode");
          for (size_t id : group.members) {
            if (instruction_registers_.count(id)) continue;
            const auto owner = register_taps_.at(id);
            if (instruction_registers_.at(owner)->pins.at("tap_scan_mode") ==
                mode) {
              throw std::runtime_error(
                  "IR and DR registers cannot share a simultaneous access "
                  "on shared TMS");
            }
          }
        }
        independent_instructions = true;
      }
      if (group.read) {
        grouped_reads.insert(group.requested.begin(), group.requested.end());
      }
      if (key.first != kMissing) {
        access_context += " AccessTogether " + netlist_.nodes[key.first].name;
      }
    }
    std::vector<size_t> read_order(grouped_reads.begin(), grouped_reads.end());
    std::sort(read_order.begin(), read_order.end(), [&](size_t a, size_t b) {
      return netlist_.nodes[a].name < netlist_.nodes[b].name;
    });
    return {access_context, grouped_reads, read_order,
            independent_instructions};
  }
  std::optional<std::vector<ScanStep>> TryNativeScan(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& expected,
      const std::set<size_t>& required, const std::set<Key>& read_scope,
      bool together, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved,
      std::optional<size_t> permitted_tap_data = std::nullopt,
      const Observation& observe = {}) {
    if (tap_) {
      auto result = TryNativeTapScan(goals, expected, required, together,
                                     preserved, desired_preserved, false,
                                     permitted_tap_data, observe);
      if (result && !permitted_tap_data) {
        for (auto& step : *result) {
          const auto physical = std::exchange(step.expected, {});
          for (const auto& [name, bits] : physical) {
            AppendReadScope(netlist_.nodes[netlist_.node_ids.at(name)], bits,
                            read_scope, &step.expected);
          }
        }
      }
      return result;
    }
    if (global_resets_ != "00" || (goals.empty() && expected.empty())) {
      return std::nullopt;
    }
    for (const auto& [id, mask] : preserved) {
      if (netlist_.nodes.at(id).kind != "ScanRegister") return std::nullopt;
    }
    std::vector<ScanStep> result;
    std::map<size_t, std::string> captured;
    if (observe) {
      for (const auto& [id, bits] : expected) captured.emplace(id, "");
    }
    try {
      const auto& profile = RawChain();
      for (const auto id : required) {
        if (!profile.indices.count(id)) return std::nullopt;
      }
      ScanStep step;
      const auto endpoint = [&](size_t id) {
        const auto& node = netlist_.nodes[id];
        return node.BaseName() +
               (node.indexed ? "[" + std::to_string(node.left) + "]" : "");
      };
      step.input = endpoint(profile.input);
      step.output = endpoint(profile.output);
      step.together = together && !goals.empty();
      std::string input(profile.width, 'x'), compare(profile.width, 'x');
      for (size_t i = 0; i < profile.registers.size(); ++i) {
        const auto [id, suffix] = profile.registers[i];
        const auto& node = netlist_.nodes[id];
        const auto goal = goals.find(id);
        const auto bits = goal == goals.end() ? WriteFill(id) : goal->second;
        if (bits.find_first_not_of("01") != std::string::npos) {
          return std::nullopt;
        }
        step.loads.emplace(node.name, bits);
        step.writes.emplace(node.name, bits);
        input.replace(profile.offsets[i], node.Width(),
                      InvertBits(bits, profile.inverted != suffix));
        const auto read = expected.find(id);
        if (read != expected.end()) {
          if (permitted_tap_data) {
            step.expected.emplace(node.name, read->second);
          } else {
            AppendReadScope(node, read->second, read_scope, &step.expected);
          }
          compare.replace(profile.offsets[i], node.Width(),
                          InvertBits(read->second, suffix));
        }
      }
      step.serial.assign(input.rbegin(), input.rend());
      step.serial_expected.assign(compare.rbegin(), compare.rend());
      result.push_back(std::move(step));
      auto physical = operations.front();
      physical.command = "iScan";
      physical.arguments = {netlist_.nodes[profile.client].name,
                            std::to_string(profile.width),
                            "-si",
                            "0b" + input,
                            "-so",
                            "0b" + compare};
      ReplayScan(physical, {}, preserved, {}, false, &desired_preserved,
                 captured.empty() ? nullptr : &captured);
    } catch (const std::runtime_error&) {
      return std::nullopt;
    }
    if (!captured.empty()) {
      std::vector<BitReference> bits;
      std::string values;
      for (const auto& [id, actual] : captured) {
        const auto& node = netlist_.nodes[id];
        for (size_t offset = 0; offset < actual.size(); ++offset) {
          const auto index = node.left <= node.right
                                 ? node.left + static_cast<int64_t>(offset)
                                 : node.left - static_cast<int64_t>(offset);
          bits.push_back({id, index});
        }
        values += actual;
      }
      observe(bits, values);
    }
    return result;
  }
  bool NativeTapControls(const ConcretePath& path, bool selected = true,
                         const TapRuntimeModel* target = nullptr) {
    const auto& tap = target ? *target : *tap_;
    auto roles = tap.controls;
    roles.emplace("clock", tap.pins.at("tap_scan_clock"));
    const std::map<std::string, std::string> kinds = {
        {"CaptureEnPort", "capture"},
        {"ShiftEnPort", "shift"},
        {"UpdateEnPort", "update"},
        {"TCKPort", "clock"}};
    std::optional<SymbolicNetwork> selection;
    if (selected) {
      Values immutable;
      immutable.emplace(tap.instruction_register,
                        SymbolicValue::Literal(
                            context_, state_.Value(tap.instruction_register)));
      selection.emplace(netlist_, context_, std::move(immutable), "00");
    }
    const auto check = [&](const auto& interfaces) {
      for (const auto& interface : interfaces) {
        for (const auto& [kind, pins] : interface) {
          const auto role = kinds.find(kind);
          if (role == kinds.end() && kind != "SelectPort") continue;
          for (const auto& [port, index] : pins) {
            if (kind == "SelectPort") {
              if (selection && !Known(selection->Read({port, index}), true)
                                    .simplify()
                                    .is_true()) {
                return false;
              }
            } else {
              const auto target = roles.at(role->second);
              const auto source = EndStateSource({port, index}, target);
              if (source.node != target || source.inverted ||
                  source.index != netlist_.nodes[target].left) {
                return false;
              }
            }
          }
        }
      }
      return true;
    };
    const auto check_register = [&](size_t id) {
      const auto& ports = execution_->RegisterInterfaces();
      const auto found = ports.find(id);
      return found == ports.end() || check(found->second);
    };
    if (selected) {
      for (const auto& [id, suffix] : path.registers) {
        if (!check_register(id)) return false;
      }
    } else if (target) {
      if (!check_register(tap.instruction_register)) return false;
      for (const auto id :
           execution_->RegisterOwners().at(tap.instruction_register)) {
        if (!check_register(id)) return false;
      }
    } else {
      for (const auto& [id, interfaces] : execution_->RegisterInterfaces()) {
        if (!check(interfaces)) return false;
      }
    }
    return true;
  }
  bool NativeTapShape(bool physical = false, bool targeted = false,
                      std::optional<size_t> cycles = std::nullopt,
                      bool defer_cost = false) {
    if (!tap_ ||
        (!targeted && (netlist_.taps.size() != 1 || roots_.size() != 1)) ||
        !tap_ready_ || global_resets_ != "00" ||
        (!physical && !(targeted && shared_tap_input_) &&
         std::any_of(registers_.begin(), registers_.end(), [&](size_t id) {
           const auto& reset = netlist_.nodes[id].reset;
           return reset && (reset->node != kMissing ||
                            reset->virtual_signal == VirtualSignal::kNone ||
                            reset->inverted);
         }))) {
      return false;
    }
    // Logical scans are charged once their active route is known.
    if (defer_cost) return true;
    if ((cycles ? *cycles : MaximumScanLength() + 1) >
        1048576 / EventWorkSize()) {
      if (physical) {
        throw std::runtime_error("physical TAP scan event-work limit exceeded");
      }
      return false;
    }
    return true;
  }
  bool FitsTapReplay(const ScanStep& step) const {
    return step.serial.size() + (step.instruction ? 6 : 5) <=
           1048576 / EventWorkSize();
  }

  // Each register must receive the preceding shift bit unconditionally.
  bool DirectShiftInput(size_t vertex, const ConcretePath& path,
                        size_t previous, size_t ir) const {
    size_t v = vertex;
    do {
      if (netlist_.nodes[graph_[v].bit.node].inputs.count("Enable"))
        return false;
      const auto& edges = graph_[v].edges;
      if (edges.size() != 1 || edges[0].inverted) return false;
      if (edges[0].choice != kMissing) {
        // RawTapPath already selected the ingress mux. Its sole
        // enable must depend only on the latched instruction.
        const auto& mux = netlist_.nodes[graph_[v].bit.node];
        if (previous != kMissing || mux.kind != "ScanMux") return false;
        for (auto bit : mux.inputs.at("SelectedBy"))
          if (EndStateSource(bit, ir).node != ir) return false;
      }
      v = edges[0].next;
      if (graph_[v].bit.node == kMissing) return false;
    } while (graph_[v].bit.node != path.input.node &&
             netlist_.nodes[graph_[v].bit.node].kind != "ScanRegister");
    return graph_[v].bit.node ==
           (previous == kMissing ? path.input.node : previous);
  }

  // The visible return may bypass a suffix of a physically clocked chain.
  // Only collapse write-only self loops with direct, invariant CSU controls.
  std::vector<size_t> FixedShiftChain(const ConcretePath& path) {
    if (tap_->inserted_controller || path.inverted ||
        !state_.DataRegisters().order.empty() ||
        !netlist_.serial_taps.empty() ||
        (stil_ && stil_->HasDifferentTimeplates()))
      return {};
    ConcretePath all;
    std::vector<size_t> chain;
    size_t last = kMissing;
    for (auto vertex : order_) {
      const auto id = graph_[vertex].bit.node;
      if (id == kMissing || netlist_.nodes[id].kind != "ScanRegister" ||
          instruction_registers_.count(id) || tap_data_registers_.count(id))
        continue;
      const auto& ports = execution_->RegisterInterfaces();
      if (!ports.count(id) || ports.at(id).empty()) return {};
      // Without an explicit select, a bypassed receiver may be inactive.
      if (chain.size() >= path.registers.size() &&
          std::none_of(ports.at(id).begin(), ports.at(id).end(),
                       [](const auto& p) { return p.count("SelectPort"); }))
        return {};
      if (!DirectShiftInput(vertex, path, last, tap_->instruction_register))
        return {};
      chain.push_back(id);
      all.registers.emplace_back(id, false);
      last = id;
    }
    if (chain.size() < path.registers.size() ||
        chain.size() + tap_data_registers_.size() + 1 != registers_.size() ||
        !NativeTapControls(all))
      return {};
    size_t index = path.registers.size();
    for (const auto& [id, inverted] : path.registers)
      if (inverted || chain[--index] != id) return {};
    return chain;
  }

  std::optional<size_t> FixedOverlap(const std::string& capture,
                                     const std::string& wanted, size_t minimum,
                                     size_t& work) const {
    const auto n = wanted.size();
    std::vector<size_t> cared;
    for (size_t pos = minimum; pos < n; ++pos) {
      if (++work > 1048576) return {};
      if (wanted[pos] != 'x') cared.push_back(pos);
    }
    // Sparse masks and early mismatches need no packed index.
    size_t first = 0, length = minimum;
    const auto scalar_limit = work + 8 * n;
    for (; length < n && work < scalar_limit; ++length) {
      while (first < cared.size() && cared[first] < length) ++first;
      size_t i = first;
      for (; i < cared.size(); ++i) {
        if (++work > 1048576) return {};
        const auto pos = cared[i];
        if (wanted[pos] != capture[pos - length]) break;
      }
      if (i == cared.size()) return length;
    }
    if (length >= n) return length;

    // Reverse the capture so one word tests 64 consecutive lengths.
    // Unknown bits mismatch both values. Zero padding beyond the last
    // bit permits every length that overwrites the cared position.
    work += n;
    if (work > 1048576) return {};
    const auto words = (n + 63) / 64 + 1;
    std::vector<uint64_t> mismatch[2] = {std::vector<uint64_t>(words),
                                         std::vector<uint64_t>(words)};
    for (size_t i = 0; i < n; ++i) {
      const char bit = capture[n - 1 - i];
      const auto mask = uint64_t{1} << (i % 64);
      if (bit != '0') mismatch[0][i / 64] |= mask;
      if (bit != '1') mismatch[1][i / 64] |= mask;
    }
    for (; length < n; length += 64) {
      while (first < cared.size() && cared[first] < length) ++first;
      uint64_t possible = ~uint64_t{0};
      for (size_t i = first; possible && i < cared.size(); ++i) {
        if (++work > 1048576) return {};
        const auto pos = cared[i];
        const auto& bits = mismatch[wanted[pos] == '1'];
        const auto offset = n - 1 - pos + length;
        const auto word = offset / 64, shift = offset % 64;
        uint64_t reject = bits[word] >> shift;
        if (shift) reject |= bits[word + 1] << (64 - shift);
        possible &= ~reject;
      }
      if (possible) {
        while (!(possible & 1)) {
          ++length;
          possible >>= 1;
        }
        return length;
      }
    }
    return n;
  }

  bool ExtendFixedShift(const std::vector<size_t>& chain,
                        const std::map<size_t, std::string>& preserved,
                        ScanStep& step) const {
    std::string capture, wanted;
    for (size_t id : chain) {
      const auto& node = netlist_.nodes[id];
      const auto source = node.inputs.find("CaptureSource");
      if (source == node.inputs.end()) {
        capture.append(node.Width(), 'x');
      } else {
        for (const auto& bit : source->second)
          if (bit.node != kMissing && bit.node != id) return false;
        capture += state_.ReadBits(source->second);
      }
      const auto load = step.loads.find(node.name);
      if (load != step.loads.end()) {
        wanted += load->second;
      } else if (preserved.count(id)) {
        step.extended_holds.emplace(id, preserved.at(id));
        wanted += preserved.at(id);
      } else {
        wanted.append(node.Width(), 'x');
      }
    }
    if (step.extended_holds.empty()) return true;
    size_t work = 12 * EventWorkSize() + 3 * wanted.size();
    if (work > 1048576) return false;
    const auto overlap =
        FixedOverlap(capture, wanted, step.serial.size(), work);
    if (!overlap) return false;
    const size_t length = *overlap;
    if (length == step.serial.size()) {
      step.extended_holds.clear();
      return true;
    }
    wanted.resize(length);
    std::replace(wanted.begin(), wanted.end(), 'x', '0');
    step.serial.assign(wanted.rbegin(), wanted.rend());
    step.serial_expected.resize(length, 'x');
    return true;
  }

  enum class InsertedScan { kNone, kInternal, kInstrument };
  std::optional<std::vector<ScanStep>> TryNativeTapScan(
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& expected,
      const std::set<size_t>& required, bool together,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved,
      bool physical = false,
      std::optional<size_t> permitted_tap_data = std::nullopt,
      const Observation& observe = {}, const std::string* lane = nullptr,
      InsertedScan mode = InsertedScan::kNone, bool named_raw = false) {
    const bool inserted_access = mode == InsertedScan::kInstrument;
    const bool internal = mode != InsertedScan::kNone;
    const bool cascade = lane && !netlist_.serial_taps.empty();
    const bool exact = physical || permitted_tap_data.has_value() || cascade ||
                       inserted_access;
    // An isolated internal scan traverses one known register and at most
    // six TAP navigation cycles, irrespective of the inactive chain lengths.
    const auto cycles =
        internal && required.size() == 1
            ? std::optional<size_t>{netlist_.nodes[*required.begin()].Width() +
                                    6}
            : std::nullopt;
    if (required.empty() ||
        (!inserted_access &&
         !NativeTapShape(exact, lane != nullptr, cycles, !exact))) {
      return std::nullopt;
    }
    const auto& name = lane ? *lane : netlist_.taps.begin()->first;
    const auto& tap = netlist_.taps.at(name);
    std::vector<ScanStep> result;
    std::vector<BitReference> observed_bits;
    std::string observed_values;
    bool replaying_shared = false;
    try {
      std::set<size_t> instructions;
      const auto members = TapPrefix(name);
      for (const auto& member : members) {
        instructions.insert(netlist_.taps.at(member).instruction_register);
      }
      const auto ir = [&](size_t id) { return instructions.count(id); };
      const auto only_ir = [&](const auto& entry) { return ir(entry.first); };
      const bool instruction =
          std::all_of(required.begin(), required.end(), ir) &&
          std::all_of(goals.begin(), goals.end(), only_ir) &&
          std::all_of(expected.begin(), expected.end(), only_ir);
      const auto path = RawTapPath(instruction, physical, lane);
      // A selected instrument path is bounded by its actual shifted length.
      if (inserted_access && !NativeTapShape(true, true, path.width + 6)) {
        return std::nullopt;
      }
      if (tap.serial_predecessor) {
        for (const auto& member : members) {
          const auto& device = netlist_.taps.at(member);
          const auto local = DeviceScanPath(state_, device, instruction);
          if (!NativeTapControls({}, false, &device) ||
              (!instruction && !NativeTapControls(local, true, &device))) {
            throw std::runtime_error(
                "cascaded TAP controls do not match the selected path");
          }
        }
      } else if (!internal && !NativeTapControls(path, !instruction,
                                                 lane ? &tap : nullptr)) {
        if (physical) {
          throw std::runtime_error(
              "physical TAP controls do not match direct scan phases");
        }
        return std::nullopt;
      }
      std::map<size_t, ScanControl> controls;
      ScanStep step;
      step.instruction = instruction;
      const auto endpoint = [&](size_t id) {
        const auto& node = netlist_.nodes[id];
        return node.name +
               (node.indexed ? "[" + std::to_string(node.left) + "]" : "");
      };
      step.input = endpoint(path.input.node);
      step.output = endpoint(tap.pins.at("tap_scan_out"));
      step.together = together && !goals.empty();
      for (const auto& [id, suffix] : path.registers) {
        if (netlist_.serial_taps.empty() && tap_data_registers_.count(id) &&
            permitted_tap_data != std::optional<size_t>{id}) {
          if (physical) {
            throw std::runtime_error(
                "physical TAP route selects synthetic data storage");
          }
          return std::nullopt;
        }
        const auto& name = netlist_.nodes[id].name;
        const auto goal = goals.find(id);
        auto bits = goal != goals.end() ? goal->second
                    : cascade           ? state_.Value(id)
                                        : WriteFill(id);
        if (goal == goals.end() && CascadeTransitRegister(id)) {
          // Tessent fills unspecified SAMPLE and BYPASS transit bits with zero.
          const auto ir = register_taps_.at(id);
          const auto& owner = *instruction_registers_.at(ir);
          const auto bypass = owner.data_registers.find("BYPASS");
          const auto codes = owner.bsdl.opcodes.find("SAMPLE");
          const auto code = state_.Value(ir);
          if ((bypass != owner.data_registers.end() && bypass->second == id) ||
              (codes != owner.bsdl.opcodes.end() &&
               std::find(codes->second.begin(), codes->second.end(), code) !=
                   codes->second.end())) {
            std::replace(bits.begin(), bits.end(), 'x', '0');
          }
        }
        if (bits.find_first_not_of("01") != std::string::npos) {
          if (physical) {
            throw std::runtime_error(
                "physical TAP scan load is not fully binary: " + name + " (" +
                bits + ")");
          }
          return std::nullopt;
        }
        step.loads.emplace(name, bits);
        const auto input = InvertBits(bits, path.inverted != suffix);
        step.serial.append(input.rbegin(), input.rend());
        const auto read = expected.find(id);
        auto compare = std::string(bits.size(), 'x');
        if (read != expected.end()) {
          step.expected.emplace(name, read->second);
          compare = InvertBits(read->second, suffix);
        }
        step.serial_expected.append(compare.rbegin(), compare.rend());
        controls.emplace(id, ScanControl{'1', '0', '0', '1'});
      }
      for (size_t id : required) {
        if (!controls.count(id)) {
          if (physical) {
            throw std::runtime_error(
                "physical target outside current TAP route: " +
                netlist_.nodes[id].name);
          }
          return std::nullopt;
        }
      }
      std::vector<size_t> compact;
      if (!exact && !lane && !instruction && expected.empty() &&
          (path.width >= 32 || std::any_of(preserved.begin(), preserved.end(),
                                           [](const auto& hold) {
                                             return hold.second.size() >= 32;
                                           })) &&
          std::all_of(
              preserved.begin(), preserved.end(), [&](const auto& hold) {
                return netlist_.nodes[hold.first].kind == "ScanRegister";
              })) {
        compact = FixedShiftChain(path);
        if (!compact.empty() && !ExtendFixedShift(compact, preserved, step))
          return std::nullopt;
      }
      // Charge navigation and both boundary clocks at full cost. Interior
      // clocks only materialize the shifted bits and optional tester vectors.
      if (step.serial.size() < 3) compact.clear();
      if (!exact) {
        if (compact.empty()) {
          if (!FitsTapReplay(step)) return std::nullopt;
        } else {
          const auto bits = EventWorkSize();
          if (bits > 1048576 / 12 ||
              step.serial.size() > (1048576 - 12 * bits) / 3)
            return std::nullopt;
        }
      }
      auto run = std::make_unique<TapExecution>(*execution_);
      std::set<size_t> instrument;
      if (inserted_access && !instruction) {
        for (const auto& [id, suffix] : path.registers) instrument.insert(id);
      }
      if (internal) run->PrepareInternalScan(instrument);
      run->TakeControlEvents();
      run->TakeResetEvents();
      auto held = preserved;
      std::map<size_t, std::string> external_reset_storage;
      if (internal) {
        for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
          if (netlist_.nodes[id].reset && id != tap.instruction_register &&
              id != tap.data_registers.at("BYPASS") &&
              id != permitted_tap_data && !instrument.count(id)) {
            external_reset_storage.emplace(id, state_.Value(id));
          }
        }
      }
      const auto check_state = [&](const NetworkState& state, auto& held) {
        CheckPreserved(state, held, desired_preserved);
        for (const auto& [id, original] : external_reset_storage) {
          if (state.Value(id) != original) {
            throw std::runtime_error(
                "internal TAP scan changed external reset storage " +
                netlist_.nodes[id].name);
          }
        }
      };
      const auto check = [&](const NetworkState& state) {
        check_state(state, held);
      };
      check(run->State());
      NetworkState::Check timed_check;
      if (named_raw && cascade && !together && !internal && stil_ &&
          stil_->HasDifferentTimeplates()) {
        timed_check = [&,
                       timed_held = held](const NetworkState& state) mutable {
          check_state(state, timed_held);
        };
      }
      std::string returned;
      if (observe) returned.reserve(step.serial.size());
      const auto sample = [&](size_t tick, const NetworkState&) {
        const char expected_bit = step.serial_expected[tick];
        if (!observe && (expected_bit == 'x' ||
                         ((cascade || inserted_access) && !physical))) {
          return;
        }
        const char observed = run->ReadTdo(name);
        if (observe) {
          returned += observed;
          return;
        }
        if (observed != expected_bit) {
          throw std::runtime_error(
              "TAP capture comparison differs at serial bit " +
              std::to_string(tick) + ": expected " +
              std::string(1, expected_bit) + ", observed " +
              std::string(1, observed));
        }
      };
      const std::vector<std::pair<BitReference, ScanLane>> lanes = {
          {path.input,
           {step.input, step.output, step.serial, step.serial_expected}}};
      replaying_shared = lane && shared_tap_input_ && !exact;
      const auto [writable, reset_held] =
          ReplayTapStep(step, lanes, controls, run.get(), check, sample, lane,
                        internal, timed_check, compact);
      const auto history = run->TakeControlEvents();
      const auto resets = run->TakeResetEvents();
      if (!exact && !resets.empty()) return std::nullopt;
      for (const auto& [id, event] : history) {
        // Off-path shift/update events change hardware but do not replace
        // controlling fill. Match UpdateStorageFill for a non-reset scan.
        if (!exact && !controls.count(id) &&
            (instruction || !event || !register_taps_.count(id) ||
             register_taps_.at(id) != tap.instruction_register ||
             !NativeTapControls({{}, {{id, false}}}, true, &tap)))
          return std::nullopt;
      }
      auto fill = fill_;
      for (const auto& [id, control] : controls) {
        const auto& name = netlist_.nodes[id].name;
        const auto event = history.find(id);
        // IR updates come from the TAP controller, not NetworkState events.
        if (!exact &&
            (!writable.count(id) ||
             (!instruction && (event == history.end() || !event->second ||
                               *event->second != step.loads.at(name))) ||
             run->State().Value(id) != step.loads.at(name))) {
          return std::nullopt;
        }
        if (inserted_access &&
            (!writable.count(id) ||
             run->State().Value(id) != step.loads.at(name) ||
             (!instruction && (event == history.end() || !event->second ||
                               *event->second != step.loads.at(name))))) {
          throw std::runtime_error("inserted TAP scan update differs for " +
                                   name);
        }
        step.writes.emplace(name, step.loads.at(name));
        fill[id] = exact ? run->State().Value(id) : step.loads.at(name);
      }
      if (inserted_access) {
        // Internal replay excludes off-path CSU. Preserve first-load and
        // previous-load fill for untouched segments (6.4.8 m-o).
        for (const auto id : resets) {
          if (!controls.count(id) && fill.count(id)) {
            fill[id] = physical ? run->State().Value(id) : ResetFill(id);
          }
        }
      } else if (exact) {
        // Bypassed storage can update to X without a binary control event.
        for (size_t id : registers_) fill.at(id) = run->State().Value(id);
      }
      if (observe) {
        size_t offset = 0;
        for (const auto& [id, suffix] : path.registers) {
          const auto& node = netlist_.nodes[id];
          if (expected.count(id)) {
            auto actual = returned.substr(offset, node.Width());
            std::reverse(actual.begin(), actual.end());
            observed_values += InvertBits(actual, suffix);
            for (size_t bit = 0; bit < node.Width(); ++bit) {
              const auto index = node.left <= node.right
                                     ? node.left + static_cast<int64_t>(bit)
                                     : node.left - static_cast<int64_t>(bit);
              observed_bits.push_back({id, index});
            }
          }
          offset += node.Width();
        }
      }
      state_.Restore(run->State());
      execution_ = std::move(run);
      fill_ = std::move(fill);
      result.push_back(std::move(step));
    } catch (const std::runtime_error&) {
      if (physical || cascade || inserted_access || replaying_shared) throw;
      return std::nullopt;
    }
    if (!observed_bits.empty()) observe(observed_bits, observed_values);
    return result;
  }
  std::set<size_t> ResetTargets(
      const std::vector<Operation>& operations) const {
    std::set<size_t> targets, aliases;
    bool canceled = false;
    for (auto it = operations.rbegin(); it != operations.rend(); ++it) {
      const auto& operation = *it;
      if (operation.callback) continue;
      if (operation.command == "iReset") canceled = true;
      if (operation.command == "iApply") canceled = false;
      if (canceled) continue;
      if (operation.command != "iWrite" && operation.command != "iRead") {
        continue;
      }
      const auto target = ResolvePdlTarget(opaque_model_ ? source_ : netlist_,
                                           operation.arguments.at(0));
      for (const auto& bit : target.bits) {
        if (bit.node != kMissing && netlist_.nodes[bit.node].reset) {
          targets.insert(bit.node);
        }
      }
      aliases.insert(target.access_together.begin(),
                     target.access_together.end());
    }
    std::vector<size_t> pending(aliases.begin(), aliases.end());
    while (!pending.empty()) {
      const auto id = pending.back();
      pending.pop_back();
      const auto target = ResolvePdlTarget(netlist_, netlist_.nodes[id].name);
      for (size_t alias : target.access_together) {
        if (aliases.insert(alias).second) pending.push_back(alias);
      }
      for (const auto& bit : target.bits) {
        if (bit.node != kMissing && netlist_.nodes[bit.node].reset) {
          targets.insert(bit.node);
        }
      }
    }
    return targets;
  }
  static bool PrimaryInput(const NetlistNode& node) {
    return node.scope == 0 &&
           (node.kind == "DataInPort" || node.kind == "AddressPort" ||
            node.kind == "WriteEnPort" || node.kind == "ReadEnPort") &&
           !node.inputs.count("Source");
  }
  static bool ParallelControl(const NetlistNode& node) {
    return node.kind == "AddressPort" || node.kind == "ReadEnPort" ||
           node.kind == "WriteEnPort";
  }
  static bool DataPort(const NetlistNode& node) {
    return node.kind == "DataInPort" || node.kind == "DataOutPort" ||
           ParallelControl(node);
  }
  bool FixedOneHotPadding(BitReference ref) const {
    std::set<Key> visited;
    while (ref.node != kMissing &&
           visited.insert({ref.node, ref.index}).second) {
      const auto& node = netlist_.nodes.at(ref.node);
      const size_t offset = Offset(node, ref.index);
      if (node.kind == "OneHotDataGroup") {
        return !node.one_hot_sources.empty() &&
               std::all_of(node.one_hot_sources.begin(),
                           node.one_hot_sources.end(),
                           [&](const OneHotSource& source) {
                             return source.kind == OneHotSourceKind::kPort &&
                                    offset < node.Width() - source.bits.size();
                           });
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end()) break;
      ref = source->second.at(offset);
    }
    return false;
  }
  std::string WriteFill(size_t id) const {
    auto goal = DefaultFill(id);
    const auto& node = netlist_.nodes[id];
    for (size_t bit = 0; bit < goal.size(); ++bit) {
      const int64_t index =
          node.left + (node.left <= node.right ? static_cast<int64_t>(bit)
                                               : -static_cast<int64_t>(bit));
      // Tessent permits X on structurally padded bits; disabled ports are
      // not padding and retain their distinct 0/1 controlling state.
      if (FixedOneHotPadding({id, index})) goal[bit] = 'x';
    }
    return goal;
  }
  BitReference WriteReference(
      BitReference ref, std::unique_ptr<AddressResolver>* controls) const {
    if (ref.node == kMissing) return ref;
    const auto& node = netlist_.nodes.at(ref.node);
    if (node.scope != 0 &&
        (node.kind == "ReadEnPort" || node.kind == "WriteEnPort")) {
      if (!*controls) *controls = std::make_unique<AddressResolver>(netlist_);
      auto terminal = (*controls)->ResolveEnable(
          node.scope, node.kind == "ReadEnPort" ? AddressOperation::kRead
                                                : AddressOperation::kWrite);
      terminal.inverted = terminal.inverted != ref.inverted;
      return terminal;
    }
    return ref;
  }

  struct FeedbackWrite {
    size_t id;
    SymbolicValue active, load, value, old_fill, fill;
    z3::expr enabled;
  };
  struct FeedbackResult {
    Values state, fill;
  };
  std::string ResetFill(size_t id) const {
    auto fill = initial_fill_.at(id);
    const auto& node = netlist_.nodes[id];
    if (node.kind == "ScanRegister" && node.constants.count("ResetValue")) {
      const auto& bits = node.constants.at("ResetValue").data;
      for (size_t bit = 0; bit < bits.size(); ++bit) {
        if (bits[bit] != 'x') fill[bit] = bits[bit];
      }
    }
    return fill;
  }
  SymbolicValue FeedbackSnapshot(SymbolicValue value, const SymbolicValue& old,
                                 z3::optimize* solver) {
    const auto bind = [&](z3::expr expression, const z3::expr& previous) {
      if (expression.is_numeral() || z3::eq(expression, previous)) {
        return expression;
      }
      const z3::expr named(context_, Z3_mk_fresh_const(context_, "feedback",
                                                       expression.get_sort()));
      solver->add(named == expression);
      return named;
    };
    return {bind(value.bits, old.bits), bind(value.known, old.known)};
  }
  void SettleFeedbackResets(
      const DataRegisterGroup& group, SymbolicNetwork* values,
      FeedbackResult* result, const z3::expr& event, z3::optimize* solver,
      size_t* remaining,
      const std::function<void(SymbolicNetwork&)>& state_check) {
    if (event.is_false()) return;
    std::set<size_t> pending(group.reset_targets.begin(),
                             group.reset_targets.end());
    while (!pending.empty()) {
      Values next;
      std::set<size_t> changed;
      for (size_t id : pending) {
        const auto& node = netlist_.nodes[id];
        if (node.Width() > *remaining) {
          throw ScheduleLimit(
              "data-register feedback reset symbolic work limit");
        }
        *remaining -= node.Width();
        const auto reset = Choose(event, values->Read(*node.reset),
                                  SymbolicValue::Literal(context_, "0"));
        const auto& previous = result->state.at(id);
        auto updated =
            ResetValue(reset,
                       SymbolicValue::Literal(
                           context_, node.constants.at("ResetValue").data),
                       previous);
        updated = {(updated.bits & updated.known).simplify(),
                   updated.known.simplify()};
        if (!z3::eq(updated.bits, previous.bits) ||
            !z3::eq(updated.known, previous.known)) {
          changed.insert(id);
        }
        updated = FeedbackSnapshot(std::move(updated), previous, solver);
        next.emplace(id, std::move(updated));
        auto fill = Choose(Known(reset, true),
                           SymbolicValue::Literal(context_, ResetFill(id)),
                           result->fill.at(id));
        result->fill.at(id) = FeedbackSnapshot(
            {(fill.bits & fill.known).simplify(), fill.known.simplify()},
            result->fill.at(id), solver);
      }
      values->Assign(next);
      for (auto& [id, value] : next) result->state.at(id) = std::move(value);
      pending.clear();
      for (size_t id : changed) {
        const auto consumers = group.reset_consumers.find(id);
        if (consumers != group.reset_consumers.end()) {
          pending.insert(consumers->second.begin(), consumers->second.end());
        }
      }
      if (!changed.empty()) state_check(*values);
    }
  }
  FeedbackResult SettleDataFeedback(
      const DataRegisterGroup& group, SymbolicNetwork* values,
      const z3::expr& data_event, const z3::expr& event, const Values& fills,
      z3::optimize* solver, size_t* remaining,
      const std::function<void(const FeedbackWrite&)>& write_check,
      const std::function<void(SymbolicNetwork&)>& state_check) {
    FeedbackResult result;
    for (size_t id : group.nodes) {
      const auto value = values->Value(id);
      result.state.emplace(
          id, SymbolicValue{value.bits.simplify(), value.known.simplify()});
      result.fill.emplace(id, fills.at(id));
    }
    const auto previous = result.state;
    for (size_t id : group.reset_targets) {
      const auto value = values->Value(id);
      result.state.emplace(
          id, SymbolicValue{value.bits.simplify(), value.known.simplify()});
      result.fill.emplace(id, fills.at(id));
    }
    std::vector<SymbolicValue> reset_levels;
    for (const auto& reset : group.external_resets) {
      reset_levels.push_back(values->Read(reset));
    }
    const auto& plan = state_.DataRegisters();
    // With fixed external inputs and no downstream reset state, each
    // three-valued word determines its successor. After a repeated word
    // a deterministic cycle cannot reach a new fixed point.
    size_t rounds = kDataRegisterDeltaLimit;
    if (group.reset_targets.empty()) {
      size_t states = 1;
      for (size_t id : group.nodes) {
        for (size_t i = 0; i < netlist_.nodes[id].Width() && states < rounds;
             ++i) {
          states *= 3;
        }
        if (states >= rounds) break;
      }
      rounds = std::min(rounds, states);
    }
    auto stable = context_.bool_val(false);
    for (size_t round = 0; round < rounds; ++round) {
      for (size_t id : group.nodes) {
        const auto width = netlist_.nodes[id].Width();
        if (width > *remaining) {
          throw ScheduleLimit("data-register feedback symbolic work limit at " +
                              netlist_.nodes[group.nodes.front()].name +
                              "; fixed point not proved");
        }
        *remaining -= width;
      }
      Values next = result.state;
      stable = context_.bool_val(true);
      for (size_t id : group.nodes) {
        const auto& node = netlist_.nodes[id];
        const auto active =
            Choose(data_event, values->Active(plan.writes.at(id)),
                   SymbolicValue::Literal(context_, "0"));
        const auto load = values->Bits(node.inputs.at("WriteDataSource"));
        const auto known_load = load.known == ~context_.bv_val(0, node.Width());
        auto updated = ResetValue(active, load, result.state.at(id));
        auto enabled = Known(active, true);
        auto definite = enabled || Known(active, false);
        const auto old_fill = result.fill.at(id);
        auto fill = Choose(enabled && known_load, load, old_fill);
        if (node.reset) {
          const auto reset = values->Read(*node.reset);
          updated =
              ResetValue(reset,
                         SymbolicValue::Literal(
                             context_, node.constants.at("ResetValue").data),
                         updated);
          enabled = enabled && Known(reset, false);
          definite = definite || Known(reset, true);
          fill = Choose(Known(reset, true),
                        SymbolicValue::Literal(context_, initial_fill_.at(id)),
                        Choose(enabled && known_load, load, old_fill));
        }
        updated = Choose(event, updated, result.state.at(id));
        updated = {(updated.bits & updated.known).simplify(),
                   updated.known.simplify()};
        fill = Choose(event, fill, old_fill);
        fill = {(fill.bits & fill.known).simplify(), fill.known.simplify()};
        const FeedbackWrite write{
            id,
            Choose(event, active, SymbolicValue::Literal(context_, "0")),
            load,
            updated,
            old_fill,
            fill,
            event && enabled};
        solver->add(z3::implies(event, definite));
        write_check(write);
        stable = stable && updated.bits == result.state.at(id).bits &&
                 updated.known == result.state.at(id).known;
        next.at(id) =
            group.reset_targets.empty()
                ? updated
                : FeedbackSnapshot(updated, result.state.at(id), solver);
        result.fill.at(id) =
            group.reset_targets.empty()
                ? fill
                : FeedbackSnapshot(fill, result.fill.at(id), solver);
      }
      result.state = std::move(next);
      values->Assign(result.state);
      for (size_t i = 0; i < group.external_resets.size(); ++i) {
        const auto reset = values->Read(group.external_resets[i]);
        solver->add(reset.bits == reset_levels[i].bits &&
                    reset.known == reset_levels[i].known);
      }
      stable = stable.simplify();
      if (!stable.is_true()) state_check(*values);
      SettleFeedbackResets(group, values, &result, event, solver, remaining,
                           state_check);
      if (stable.is_true()) break;
    }
    solver->add(stable);
    for (size_t id : group.nodes) {
      solver->add(z3::implies(
          event, (result.state.at(id).known & previous.at(id).known) ==
                     previous.at(id).known));
    }
    return result;
  }
  const std::optional<std::vector<size_t>>& PrimaryStateCandidates() {
    if (primary_state_indexed_) return primary_state_candidates_;
    primary_state_indexed_ = true;
    std::vector<bool> omitted(netlist_.nodes.size(), false);
    size_t count = 0;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.kind == "DataRegister" &&
          (node.read_callback || node.write_callback) &&
          !node.inputs.count("WriteDataSource") && !node.reset &&
          !node.constants.count("ResetValue")) {
        omitted[id] = true;
        ++count;
      }
    }
    if (!count) return primary_state_candidates_;
    std::vector<size_t> aliases;
    std::vector<bool> seen_aliases(netlist_.nodes.size(), false);
    const auto retain = [&](size_t id) {
      if (id >= omitted.size()) return;
      if (omitted[id]) {
        omitted[id] = false;
        --count;
      }
      if (netlist_.nodes[id].model == ModelKind::kAlias && !seen_aliases[id]) {
        seen_aliases[id] = true;
        aliases.push_back(id);
      }
    };
    const auto retain_bits = [&](const std::vector<BitReference>& bits) {
      for (const auto& bit : bits) retain(bit.node);
    };
    const auto retain_ids = [&](const auto& ids) {
      for (const auto& [name, id] : ids) retain(id);
    };
    for (const auto& node : netlist_.nodes) {
      // A PDL-only alias is not a hardware dependency.
      if (node.model == ModelKind::kAlias) continue;
      for (const auto& [role, bits] : node.inputs) retain_bits(bits);
      if (node.reset) retain(node.reset->node);
      for (const auto& choice : node.choices) retain_bits(choice.source);
      for (const auto& source : node.one_hot_sources) {
        retain_bits(source.bits);
        if (source.kind == OneHotSourceKind::kRegister) retain(source.object);
      }
      for (const auto& term : node.logic) retain_bits(term.signals);
      if (node.scan_interface) {
        retain_bits(node.scan_interface->ports);
        for (const auto& chain : node.scan_interface->chains) {
          retain_bits(chain.ports);
        }
      }
    }
    for (const auto& [name, tap] : netlist_.taps) {
      for (size_t id : {tap.instruction_register, tap.scan_input,
                        tap.scan_output, tap.ir_select}) {
        retain(id);
      }
      retain_ids(tap.instruction_selects);
      retain_ids(tap.data_registers);
      retain_ids(tap.scan_returns);
      retain_ids(tap.pins);
      retain_ids(tap.controls);
    }
    for (size_t i = 0; i < aliases.size(); ++i) {
      for (const auto& [role, bits] : netlist_.nodes[aliases[i]].inputs) {
        retain_bits(bits);
      }
    }
    if (!count) return primary_state_candidates_;
    // Unreferenced callback storage has no event or constraint in this query.
    primary_state_candidates_.emplace();
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (!omitted[id] &&
          (node.model == ModelKind::kRegister || IsInputPort(node.kind))) {
        primary_state_candidates_->push_back(id);
      }
    }
    return primary_state_candidates_;
  }

  Values ObservationValues(const Values& current,
                           const NetworkState& original) {
    auto values = current;
    for (auto& [id, value] : values) {
      if (netlist_.nodes[id].model == ModelKind::kRegister) {
        value = SymbolicValue::Literal(context_, original.Value(id));
      }
    }
    return values;
  }

  struct PrimaryDataLoad {
    size_t pin;
    std::string bits;
  };
  std::optional<PrimaryDataLoad> ExactPrimaryDataLoad(
      const DataRegisterPlan& data_plan,
      const std::map<size_t, std::string>& goals) const {
    if (goals.size() != 1 || data_plan.groups.size() != 1 ||
        data_plan.groups.front().feedback || data_reset_dependencies_) {
      return std::nullopt;
    }
    const auto& [id, goal] = *goals.begin();
    if (!data_plan.writes.count(id) || goal.find('x') != std::string::npos ||
        state_.Value(id) == goal) {
      return std::nullopt;
    }
    const auto& node = netlist_.nodes[id];
    if (node.reset &&
        (node.reset->node != kMissing || state_.Read(*node.reset) != '0')) {
      return std::nullopt;
    }
    const auto& data = node.inputs.at("WriteDataSource");
    const auto first =
        std::find_if(data.begin(), data.end(),
                     [](const auto& bit) { return bit.node != kMissing; });
    if (first == data.end()) return std::nullopt;
    const size_t pin = first->node;
    const auto& input = netlist_.nodes.at(pin);
    if (!PrimaryInput(input) || input.Width() > data.size()) {
      return std::nullopt;
    }
    std::string bits(input.Width(), 'x');
    for (size_t offset = 0; offset < data.size(); ++offset) {
      const auto& bit = data[offset];
      if (bit.node == kMissing) {
        if (bit.virtual_signal != VirtualSignal::kNone ||
            state_.Read(bit) != goal[offset]) {
          return std::nullopt;
        }
        continue;
      }
      if (bit.node != pin) return std::nullopt;
      auto& value = bits.at(Offset(input, bit.index));
      const char required =
          bit.inverted ? (goal[offset] == '0' ? '1' : '0') : goal[offset];
      if (value != 'x' && value != required) return std::nullopt;
      value = required;
    }
    // Repeats can agree on one value. Unmapped pin bits still need the solver.
    if (bits.find('x') != std::string::npos) return std::nullopt;
    return PrimaryDataLoad{pin, std::move(bits)};
  }

  std::vector<ScanStep> SolvePrimaryWrites(
      const std::vector<Operation>& operations, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      const PioObservation& observe = {},
      const NetworkState* read_origin = nullptr) {
    if (!read_origin) read_origin = &state_;
    const auto& data_plan = state_.DataRegisters();
    const bool independent_resets = HasOnlyFeedbackResetSinks();
    std::map<size_t, std::string> goals;
    std::map<size_t, std::map<int64_t, char>> reads;
    std::unique_ptr<AddressResolver> controls;
    for (const auto& operation : operations) {
      const bool read = operation.command == "iRead";
      if ((!read && operation.command != "iWrite") ||
          operation.arguments.empty() || operation.arguments.size() > 2 ||
          (!read && operation.arguments.size() != 2)) {
        throw std::runtime_error(
            "primary-input scheduling requires literal iWrite/iRead "
            "target/value");
      }
      const auto target = ResolvePdlTarget(netlist_, operation.arguments[0]);
      if (!target.access_together.empty()) {
        throw std::runtime_error(
            "AccessTogether primary-port groups are not implemented");
      }
      const auto bits = operation.arguments.size() == 1
                            ? std::string(target.bits.size(), 'x')
                            : PdlDataValue(context_, netlist_, target,
                                           operation.arguments[1]);
      for (size_t i = 0; i < bits.size(); ++i) {
        auto ref = target.bits[i];
        if (!read) ref = WriteReference(ref, &controls);
        if (read) {
          if (ref.node == kMissing ||
              (netlist_.nodes.at(ref.node).kind != "DataRegister" &&
               netlist_.nodes.at(ref.node).kind != "DataOutPort")) {
            throw std::runtime_error(
                "primary read requires a DataRegister or DataOutPort");
          }
          const char value = ref.inverted && bits[i] != 'x'
                                 ? (bits[i] == '1' ? '0' : '1')
                                 : bits[i];
          reads[ref.node][ref.index] = value;
          continue;
        }
        if (ref.node == kMissing ||
            (netlist_.nodes.at(ref.node).kind != "DataInPort" &&
             netlist_.nodes.at(ref.node).kind != "DataOutPort" &&
             !ParallelControl(netlist_.nodes.at(ref.node)) &&
             !PrimaryInput(netlist_.nodes.at(ref.node)) &&
             !data_plan.writes.count(ref.node))) {
          throw std::runtime_error(
              "primary write requires a data port or its Alias");
        }
        auto found = goals.find(ref.node);
        if (found == goals.end()) {
          auto goal = WriteFill(ref.node);
          found = goals.emplace(ref.node, std::move(goal)).first;
        }
        if (bits[i] != 'x') {
          found->second.at(Offset(netlist_.nodes[ref.node], ref.index)) =
              ref.inverted ? (bits[i] == '1' ? '0' : '1') : bits[i];
        }
      }
    }
    const DataReadRoutes* routes = nullptr;
    bool fixed_read_routes = true;
    std::map<size_t, std::set<size_t>> pending_reads;
    if (!reads.empty()) {
      if (!data_read_routes_) {
        data_read_routes_ = std::make_unique<DataReadRoutes>(netlist_);
      }
      routes = data_read_routes_.get();
      for (const auto& [id, bits] : reads) {
        for (const auto& [index, expected] : bits) {
          if (!routes->routes.count({id, index})) {
            throw std::runtime_error("unobservable data read target " +
                                     netlist_.nodes[id].name);
          }
          fixed_read_routes =
              fixed_read_routes && routes->routes.at({id, index}).size() == 1;
          if (netlist_.nodes[id].kind == "DataRegister") {
            pending_reads[id].insert(id);
          } else {
            for (const auto& route : routes->routes.at({id, index})) {
              const auto found =
                  routes->storage.find({route.output.node, route.output.index});
              if (found != routes->storage.end()) {
                for (size_t reg : found->second) pending_reads[reg].insert(id);
              }
            }
          }
        }
      }
    }
    struct ReadChoice {
      Key bit;
      size_t route;
      z3::expr selected;
    };
    struct PrimaryFrame {
      Values state, fill, activation;
      std::map<size_t, z3::expr> drives;
      std::vector<ReadChoice> reads;
    };
    std::vector<size_t> pins;
    size_t total_bits = 0;
    bool fixed_primary_choices = fixed_read_routes;
    for (const auto& [name, id] : netlist_.node_ids) {
      if (!PrimaryInput(netlist_.nodes[id])) continue;
      pins.push_back(id);
      total_bits += netlist_.nodes[id].Width();
      const auto goal = goals.find(id);
      fixed_primary_choices =
          fixed_primary_choices && goal != goals.end() &&
          goal->second.find_first_not_of("01") == std::string::npos;
    }
    if (pins.size() > 256 || total_bits > 4096) {
      throw std::runtime_error(
          "primary-input scheduler resource limit exceeded");
    }
    const auto end_goals = EndGoals(operations);
    std::set<size_t> explicit_goals;
    for (const auto& [id, goal] : goals) explicit_goals.insert(id);
    const auto desired_preserved =
        DesiredPreserved(preserved, end_goals, explicit_writes, operations);
    const auto started = std::chrono::steady_clock::now();
    const size_t limit =
        data_plan.order.empty() && !data_reset_dependencies_ ? 1 : kMaxSteps;
    // A feasible observation with no pin drives already minimizes the event
    // and data-deviation costs. Fixed routes preserve the read choice.
    const bool try_read_only =
        goals.empty() && !reads.empty() && !NeedsEndState(end_goals) &&
        (fixed_read_routes || !data_plan.feedback_reset_targets.empty());
    const bool try_requested_pin =
        goals.size() == 1 && reads.empty() && !NeedsEndState(end_goals) &&
        data_plan.groups.size() == 1 && !data_plan.groups.front().feedback &&
        !data_reset_dependencies_ &&
        PrimaryInput(netlist_.nodes.at(goals.begin()->first)) &&
        goals.begin()->second.find('x') == std::string::npos;
    const auto data_load = ExactPrimaryDataLoad(data_plan, goals);
    const bool data_pin_already_matches =
        data_load && state_.Value(data_load->pin) == data_load->bits;
    for (size_t attempt = (try_read_only || try_requested_pin) ? 0 : 1;
         attempt <= limit; ++attempt) {
      const size_t horizon = std::max(size_t{1}, attempt);
      const bool read_only = attempt == 0 && try_read_only;
      const bool requested_pin_only = attempt == 0 && try_requested_pin;
      if (std::chrono::steady_clock::now() - started >
              std::chrono::seconds(15) ||
          horizon * (netlist_.nodes.size() + total_bits) > 262144) {
        throw std::runtime_error(
            "primary-input scheduling resource limit; reachability not proved");
      }
      if (data_reset_dependencies_ && horizon * reset_work_ > 1048576) {
        throw std::runtime_error(
            "reset resource limit; fixed point not proved");
      }
      z3::optimize solver(context_);
      size_t feedback_remaining = kDataRegisterFeedbackBits;
      z3::params parameters(context_);
      parameters.set("timeout", 2000U);
      solver.set(parameters);
      std::map<size_t, z3::expr> reserved_changed;
      for (const auto& [id, value] : preserved) {
        reserved_changed.emplace(id, context_.bool_val(false));
      }
      Values state, fills;
      const auto seed_state = [&](size_t id) {
        if (netlist_.nodes[id].model == ModelKind::kRegister ||
            PrimaryInput(netlist_.nodes[id]) || state_.IsDriven(id)) {
          state.emplace(id, SymbolicValue::Literal(context_, state_.Value(id)));
          if (data_plan.writes.count(id) ||
              data_plan.feedback_reset_targets.count(id)) {
            fills.emplace(id, SymbolicValue::Literal(context_, fill_.at(id)));
          }
        }
      };
      const auto& candidates = PrimaryStateCandidates();
      if (candidates) {
        std::set<size_t> selected(candidates->begin(), candidates->end());
        const auto include = [&](const auto& values) {
          for (const auto& [id, value] : values) selected.insert(id);
        };
        include(goals);
        include(reads);
        include(end_goals);
        include(preserved);
        include(desired_preserved);
        for (size_t id : selected) seed_state(id);
      } else {
        for (size_t id = 0; id < netlist_.nodes.size(); ++id) seed_state(id);
      }
      std::map<size_t, z3::expr> touched;
      for (const auto& [id, goal] : goals) {
        bool satisfied = data_plan.writes.count(id);
        const auto actual = state_.Value(id);
        for (size_t bit = 0; bit < goal.size(); ++bit) {
          satisfied =
              satisfied && (goal[bit] == 'x' || goal[bit] == actual[bit]);
        }
        touched.emplace(id, context_.bool_val(satisfied));
      }
      std::map<size_t, z3::expr> read_done;
      for (const auto& [id, bits] : reads) {
        read_done.emplace(id, context_.bool_val(false));
      }
      auto simultaneous = context_.bool_val(false);
      auto count = context_.int_val(0);
      std::vector<z3::expr> deviations, data_deviations;
      std::vector<PrimaryFrame> frames;
      for (size_t time = 0; time < horizon; ++time) {
        PrimaryFrame frame;
        Values next = state;
        auto any_drive = context_.bool_val(false);
        for (size_t id : pins) {
          const auto& node = netlist_.nodes[id];
          const auto suffix = node.name + "_" + std::to_string(time);
          const auto goal = goals.find(id);
          const bool exact_data_pin = data_load && id == data_load->pin;
          const std::string* fixed_goal = nullptr;
          if (horizon == 1) {
            if (exact_data_pin) {
              fixed_goal = &data_load->bits;
            } else if ((requested_pin_only ||
                        !data_plan.feedback_reset_targets.empty()) &&
                       goal != goals.end() &&
                       goal->second.find('x') == std::string::npos) {
              fixed_goal = &goal->second;
            }
          }
          const bool unrequested_pin =
              requested_pin_only && goal == goals.end();
          if (unrequested_pin) fixed_goal = &fill_.at(id);
          // Use literal values for pin assignments proved by the frame.
          const bool optional_data_drive =
              exact_data_pin && fixed_goal && data_pin_already_matches;
          const bool fixed_drive = fixed_goal && !optional_data_drive;
          const auto drive =
              read_only || unrequested_pin ? context_.bool_val(false)
              : fixed_drive ? context_.bool_val(true)
                            : context_.bool_const(("drive_" + suffix).c_str());
          const auto bits =
              fixed_goal
                  ? SymbolicValue::Literal(context_, *fixed_goal).bits
                  : context_.bv_const(("pin_" + suffix).c_str(), node.Width());
          const auto known = ~context_.bv_val(0, node.Width());
          next.insert_or_assign(id, Choose(drive, {bits, known}, state.at(id)));
          frame.drives.emplace(id, drive);
          any_drive = any_drive || drive;
          count =
              count + z3::ite(drive, context_.int_val(1), context_.int_val(0));
          // Keep solver tie choices unless every pin and read route is fixed.
          if (!read_only && (horizon != 1 || !fixed_primary_choices)) {
            const auto difference =
                bits ^ SymbolicValue::Literal(context_, fill_.at(id)).bits;
            // An undriven pin can choose its fill at zero cost.
            deviations.push_back(optional_data_drive
                                     ? ConditionalDeviation(drive, difference)
                                     : difference);
          }
          if (touched.count(id)) touched.at(id) = touched.at(id) || drive;
        }
        Values before_data;
        if (data_reset_dependencies_) {
          SettleResets(&next, &fills, &any_drive, &solver);
          before_data = next;
        }
        auto values = std::make_unique<SymbolicNetwork>(netlist_, context_,
                                                        next, global_resets_);
        for (size_t id : data_plan.order) {
          const auto& node = netlist_.nodes[id];
          const auto suffix = node.name + "_" + std::to_string(time);
          next.insert_or_assign(
              id, SymbolicValue{context_.bv_const(("data_" + suffix).c_str(),
                                                  node.Width()),
                                context_.bv_const(("known_" + suffix).c_str(),
                                                  node.Width())});
        }
        for (const auto& data_group : data_plan.groups) {
          if (data_group.feedback) {
            const auto inputs =
                data_plan.primary_inputs.find(data_group.nodes.front());
            bool explicit_pins = false;
            if (inputs != data_plan.primary_inputs.end()) {
              for (size_t pin : inputs->second) {
                explicit_pins = explicit_pins || goals.count(pin);
              }
            }
            const auto write_check = [&](const FeedbackWrite& write) {
              const auto& node = netlist_.nodes[write.id];
              if (!explicit_pins) {
                if (independent_resets && !goals.count(write.id)) {
                  const auto care = SymbolicValue::Literal(
                      context_, data_control_masks_.count(write.id)
                                    ? data_control_masks_.at(write.id)
                                    : std::string(node.Width(), '0'));
                  solver.add(z3::implies(
                      write.enabled,
                      (write.load.bits & write.load.known & ~care.bits) ==
                          (write.old_fill.bits & write.load.known &
                           ~care.bits)));
                } else {
                  data_deviations.push_back(ConditionalDeviation(
                      write.enabled, write.load.bits ^ write.old_fill.bits));
                }
              }
              auto active =
                  frame.activation
                      .emplace(write.id, SymbolicValue::Literal(context_, "0"))
                      .first;
              active->second = Or(active->second, write.active);
              const auto waiting = pending_reads.find(write.id);
              if (waiting != pending_reads.end()) {
                for (size_t read : waiting->second) {
                  solver.add(z3::implies(
                      !read_done.at(read),
                      write.value.bits == state.at(write.id).bits &&
                          write.value.known == state.at(write.id).known));
                }
              }
              if (touched.count(write.id)) {
                touched.at(write.id) = touched.at(write.id) || write.enabled;
              }
            };
            const auto state_check = [&](SymbolicNetwork& current) {
              ConstrainPreserved(solver, current, preserved, desired_preserved,
                                 reserved_changed);
            };
            const auto settled = SettleDataFeedback(
                data_group, values.get(), any_drive, any_drive, fills, &solver,
                &feedback_remaining, write_check, state_check);
            Values assignments;
            for (size_t id : data_group.nodes) {
              solver.add(next.at(id).bits == settled.state.at(id).bits &&
                         next.at(id).known == settled.state.at(id).known);
              fills.at(id) = settled.fill.at(id);
              assignments.emplace(id, next.at(id));
            }
            for (size_t id : data_group.reset_targets) {
              next.insert_or_assign(id, settled.state.at(id));
              fills.at(id) = settled.fill.at(id);
              assignments.emplace(id, settled.state.at(id));
            }
            values->Assign(assignments);
            continue;
          }
          const size_t id = data_group.nodes.front();
          const auto& node = netlist_.nodes[id];
          const auto active =
              Choose(any_drive, values->Active(data_plan.writes.at(id)),
                     SymbolicValue::Literal(context_, "0"));
          const auto load = values->Bits(node.inputs.at("WriteDataSource"));
          auto updated = ResetValue(
              active, load,
              data_reset_dependencies_ ? before_data.at(id) : state.at(id));
          auto enabled = Known(active, true);
          auto definite_event = enabled || Known(active, false);
          if (node.reset) {
            const auto reset = values->Read(*node.reset);
            updated =
                ResetValue(reset,
                           SymbolicValue::Literal(
                               context_, node.constants.at("ResetValue").data),
                           updated);
            enabled = enabled && Known(reset, false);
            definite_event = definite_event || Known(reset, true);
          }
          // A read-only frame emits no event, including no reset evaluation.
          updated = Choose(any_drive, updated, state.at(id));
          // An emitted input event must not leave unrequested storage exposed
          // to an unknown write-enable (and silently destroy known values).
          solver.add(definite_event);
          solver.add(next.at(id).bits == updated.bits &&
                     next.at(id).known == updated.known);
          solver.add(z3::implies(
              enabled, load.known == ~context_.bv_val(0, node.Width())));
          const auto inputs = data_plan.primary_inputs.find(id);
          const bool explicit_pins =
              inputs != data_plan.primary_inputs.end() &&
              std::any_of(inputs->second.begin(), inputs->second.end(),
                          [&](size_t pin) { return goals.count(pin); });
          if (!explicit_pins) {
            if (independent_resets && !goals.count(id)) {
              const auto care = SymbolicValue::Literal(
                  context_, data_control_masks_.count(id)
                                ? data_control_masks_.at(id)
                                : std::string(node.Width(), '0'));
              solver.add(
                  z3::implies(enabled, (load.bits & ~care.bits) ==
                                           (fills.at(id).bits & ~care.bits)));
            } else {
              auto load_bits = load.bits;
              const auto goal = goals.find(id);
              if (horizon == 1 && !data_reset_dependencies_ &&
                  goal != goals.end() &&
                  goal->second.find('x') == std::string::npos) {
                // An enabled write's load equals the fully known final goal.
                load_bits = SymbolicValue::Literal(context_, goal->second).bits;
              }
              data_deviations.push_back(
                  ConditionalDeviation(enabled, load_bits ^ fills.at(id).bits));
            }
          }
          auto fill = Choose(enabled, load, fills.at(id));
          if (node.reset) {
            fill = Choose(
                any_drive && Known(values->Read(*node.reset), true),
                SymbolicValue::Literal(context_, initial_fill_.at(id)), fill);
          }
          fills.at(id) = fill;
          frame.activation.emplace(id, active);
          if (touched.count(id)) {
            touched.at(id) = touched.at(id) || enabled;
          }
          values->Assign({{id, next.at(id)}});
        }
        if (data_reset_dependencies_) {
          SettleResets(&next, &fills, &any_drive, &solver);
          values = std::make_unique<SymbolicNetwork>(netlist_, context_, next,
                                                     global_resets_);
        }
        for (const auto& [id, readers] : pending_reads) {
          for (size_t read : readers) {
            solver.add(
                z3::implies(!read_done.at(read),
                            next.at(id).bits == state.at(id).bits &&
                                next.at(id).known == state.at(id).known));
          }
        }
        std::optional<SymbolicNetwork> original_observations;
        if (!reads.empty()) {
          original_observations.emplace(netlist_, context_,
                                        ObservationValues(next, *read_origin),
                                        global_resets_, nullptr, values.get());
        }
        auto all_reads = context_.bool_val(true);
        std::map<std::pair<Key, char>, z3::expr> output_comparisons;
        for (const auto& [id, bits] : reads) {
          const auto observe = context_.bool_const(
              ("observe_" + std::to_string(id) + "_" + std::to_string(time))
                  .c_str());
          solver.add(z3::implies(observe, !read_done.at(id)));
          all_reads = all_reads && observe;
          for (const auto& [index, expected] : bits) {
            const Key key{id, index};
            const auto actual = values->Read({id, index});
            const auto original = original_observations->Read({id, index});
            solver.add(
                z3::implies(observe, actual.bits == original.bits &&
                                         actual.known == original.known));
            const auto& choices = routes->routes.at(key);
            auto selected_count = context_.int_val(0);
            for (size_t route = 0; route < choices.size(); ++route) {
              const auto& path = choices[route];
              const auto selected = context_.bool_const(
                  ("read_route_" + std::to_string(id) + "_" +
                   std::to_string(index) + "_" + std::to_string(time) + "_" +
                   std::to_string(route))
                      .c_str());
              auto valid = context_.bool_val(true);
              for (const auto& guard : path.guards) {
                valid = valid && DataReadGuardActive(*values, guard);
              }
              solver.add(z3::implies(selected, valid));
              selected_count =
                  selected_count +
                  z3::ite(selected, context_.int_val(1), context_.int_val(0));
              frame.reads.push_back({key, route, selected});
              if (expected != 'x') {
                const char compare = path.output.inverted
                                         ? (expected == '1' ? '0' : '1')
                                         : expected;
                const auto physical = std::make_pair(
                    Key{path.output.node, path.output.index}, compare);
                const auto found = output_comparisons.find(physical);
                if (found == output_comparisons.end()) {
                  output_comparisons.emplace(physical, selected);
                } else {
                  found->second = found->second || selected;
                }
              }
            }
            solver.add(selected_count == z3::ite(observe, context_.int_val(1),
                                                 context_.int_val(0)));
          }
          read_done.at(id) = read_done.at(id) || observe;
        }
        for (const auto& [key, selected] : output_comparisons) {
          const auto opposite = output_comparisons.find(
              {key.first, key.second == '1' ? '0' : '1'});
          if (opposite != output_comparisons.end()) {
            solver.add(!(selected && opposite->second));
          }
        }
        auto complete = context_.bool_val(true);
        for (const auto& [id, goal] : goals) {
          const auto wanted = SymbolicValue::Literal(context_, goal);
          const auto actual = values->Value(id);
          complete = complete &&
                     (actual.known & wanted.known) == wanted.known &&
                     (actual.bits & wanted.known) == wanted.bits;
          if (frame.drives.count(id)) {
            complete = complete && frame.drives.at(id);
          }
          if (frame.activation.count(id)) {
            complete = complete && Known(frame.activation.at(id), true);
          }
        }
        simultaneous = simultaneous || (complete && all_reads);
        ConstrainPreserved(solver, *values, preserved, desired_preserved,
                           reserved_changed);
        auto emitted = any_drive;
        for (const auto& choice : frame.reads) {
          emitted = emitted || choice.selected;
        }
        ConstrainPrimaryEndStates(solver, *values, emitted, any_drive);
        for (const auto& [id, defaults] : end_states_) {
          if (netlist_.nodes[id].kind != "ScanRegister") continue;
          // A primary frame cannot serialize a temporary scan override.
          solver.add(z3::implies(
              emitted, Matches(values->Value(id),
                               SymbolicValue::Literal(context_, defaults))));
        }
        frame.state = next;
        frame.fill = fills;
        frames.push_back(std::move(frame));
        state = std::move(next);
      }
      SymbolicNetwork final(netlist_, context_, state, global_resets_);
      for (const auto& [id, done] : read_done) solver.add(done);
      for (const auto& [id, goal] : goals) {
        const auto wanted = SymbolicValue::Literal(context_, goal);
        const auto actual = final.Value(id);
        solver.add((actual.known & wanted.known) == wanted.known &&
                   (actual.bits & wanted.known) == wanted.bits);
        if (PrimaryInput(netlist_.nodes[id]) || data_plan.writes.count(id)) {
          solver.add(touched.at(id));
        }
      }
      for (const auto& [id, bits] : end_goals) {
        const auto wanted = SymbolicValue::Literal(context_, bits);
        const auto actual = final.Value(id);
        solver.add((actual.known & wanted.known) == wanted.known &&
                   (actual.bits & wanted.known) == wanted.bits);
      }
      if (together) solver.add(simultaneous);
      // One requested drive attains the minimum only when no data-deviation
      // objective can prefer an extra event.
      if (requested_pin_only && !data_deviations.empty()) continue;
      MinimizeBits(&solver, data_deviations);
      solver.minimize(count);
      MinimizeBits(&solver, deviations);
      const auto status = solver.check();
      if (status == z3::unsat || (attempt == 0 && status == z3::unknown)) {
        continue;
      }
      if (status != z3::sat) {
        throw std::runtime_error("primary-input solver resource limit reached");
      }
      const auto model = solver.get_model();
      std::map<std::pair<unsigned, unsigned>, std::string> decoded;
      const auto decode =
          [&](const SymbolicValue& value) -> const std::string& {
        const auto key = std::make_pair(value.bits.id(), value.known.id());
        auto found = decoded.find(key);
        if (found == decoded.end()) {
          found = decoded.emplace(key, Decode(model, value)).first;
        }
        return found->second;
      };
      NetworkState replay(state_);
      auto replayed_preserved = preserved;
      auto fill = fill_;
      std::vector<ScanStep> steps;
      for (const auto& frame : frames) {
        replay.TakeControlEvents();
        ScanStep step;
        step.together = together;
        std::map<size_t, std::string> driven;
        for (const auto& [id, drive] : frame.drives) {
          if (!model.eval(drive, true).is_true()) continue;
          const auto bits = decode(frame.state.at(id));
          driven.emplace(id, bits);
          fill.at(id) = bits;
          step.writes.emplace(netlist_.nodes[id].name, bits);
        }
        if (!driven.empty()) {
          replay.ApplyInputs(driven, [&](const NetworkState& current) {
            CheckPreserved(current, replayed_preserved, desired_preserved);
          });
        }
        const auto control_events = replay.TakeControlEvents();
        CheckPreserved(replay, replayed_preserved, desired_preserved);
        Values concrete;
        for (const auto& [id, value] : frame.state) {
          concrete.emplace(id,
                           SymbolicValue::Literal(context_, replay.Value(id)));
        }
        SymbolicNetwork observed(netlist_, context_, std::move(concrete),
                                 global_resets_);
        std::map<size_t, std::string> logical_reads;
        std::set<Key> read_scope;
        for (const auto& choice : frame.reads) {
          if (!model.eval(choice.selected, true).is_true()) continue;
          if (observe) {
            step.primary_reads.push_back(
                {{choice.bit.first, choice.bit.second}, choice.route});
          }
          const auto& route = routes->routes.at(choice.bit).at(choice.route);
          for (const auto& guard : route.guards) {
            if (!DataReadGuardActive(observed, guard).simplify().is_true()) {
              throw std::runtime_error(
                  "symbolic/concrete data read route mismatch");
            }
          }
          const char expected =
              reads.at(choice.bit.first).at(choice.bit.second);
          const auto& target = netlist_.nodes[choice.bit.first];
          auto& comparisons =
              logical_reads.try_emplace(choice.bit.first, target.Width(), 'x')
                  .first->second;
          read_scope.insert(choice.bit);
          if (expected != 'x') {
            comparisons.at(Offset(target, choice.bit.second)) = expected;
          }
        }
        for (const auto& [id, bits] : logical_reads) {
          AppendReadScope(netlist_.nodes[id], bits, read_scope, &step.expected);
        }
        for (const auto& [id, value] : frame.state) {
          if (replay.Value(id) != decode(value)) {
            throw std::runtime_error(
                "symbolic/concrete primary replay mismatch at " +
                netlist_.nodes[id].name);
          }
        }
        if (observe) {
          std::vector<BitReference> bits;
          for (const auto& choice : frame.reads) {
            if (model.eval(choice.selected, true).is_true()) {
              bits.push_back({choice.bit.first, choice.bit.second});
            }
          }
          if (!bits.empty()) observe(bits, replay.ReadBits(bits));
        }
        auto replay_targets = data_plan.order;
        replay_targets.insert(replay_targets.end(),
                              data_plan.feedback_reset_targets.begin(),
                              data_plan.feedback_reset_targets.end());
        for (size_t id : replay_targets) {
          const auto event = control_events.find(id);
          if (event != control_events.end()) {
            fill.at(id) = event->second ? *event->second : ResetFill(id);
          }
          if (fill.at(id) != decode(frame.fill.at(id))) {
            throw std::runtime_error(
                "symbolic/concrete primary data fill mismatch");
          }
          const auto goal = goals.find(id);
          if (goal != goals.end() && event != control_events.end() &&
              event->second && replay.Value(id) == goal->second) {
            AppendDataGoalIntent(id, goal->second, &step);
          }
        }
        AppendDataEndOverrides(replay, true, &step);
        if (!step.writes.empty() || !step.expected.empty()) {
          steps.push_back(std::move(step));
        }
      }
      for (const auto& [id, goal] : goals) {
        const auto actual = replay.Value(id);
        for (size_t i = 0; i < goal.size(); ++i) {
          if (goal[i] != 'x' && actual[i] != goal[i]) {
            throw std::runtime_error(
                "symbolic/concrete primary goal mismatch at " +
                netlist_.nodes[id].name);
          }
          if (goal[i] != 'x') fill.at(id)[i] = goal[i];
        }
      }
      state_.Restore(replay);
      fill_ = std::move(fill);
      return steps;
    }
    throw std::runtime_error(
        "cannot justify primary-input write requirements within the scan "
        "budget");
  }

  void AppendDataGoalIntent(size_t id, const std::string& goal,
                            ScanStep* step) const {
    const auto& plan = state_.DataRegisters();
    const auto written = [&](const auto& sources) {
      const auto found = sources.find(id);
      return found != sources.end() &&
             std::any_of(
                 found->second.begin(), found->second.end(),
                 [&](size_t driver) {
                   return step->writes.count(netlist_.nodes[driver].name);
                 });
    };
    // Retain data-goal intent unless emitted controller writes carry it.
    if (!written(plan.primary_inputs) && !written(plan.scan_inputs)) {
      step->writes.emplace(netlist_.nodes[id].name, goal);
    }
  }
  // Return whether a parallel comparison holds a scan-driven override.
  bool AppendDataEndOverrides(const NetworkState& replay, bool parallel,
                              ScanStep* step) const {
    const bool read_only = step->writes.empty();
    if (read_only && (!parallel || step->expected.empty() || step->together)) {
      return false;
    }
    bool scan_override = false;
    const auto& data_plan = replay.DataRegisters();
    for (const auto& [id, defaults] : end_states_) {
      const auto& node = netlist_.nodes[id];
      if (!data_plan.writes.count(id) && !PrimaryInput(node)) {
        continue;
      }
      const auto bits = replay.Value(id);
      bool overridden = false;
      for (size_t bit = 0; bit < bits.size(); ++bit) {
        overridden = overridden || (defaults[bit] != 'x' && bits[bit] != 'x' &&
                                    defaults[bit] != bits[bit]);
      }
      if (!overridden) continue;
      if (read_only) {
        const auto controllers = data_plan.scan_inputs.find(id);
        // An explicit DataRegister write would require another scan update.
        if (controllers != data_plan.scan_inputs.end() &&
            !controllers->second.empty()) {
          scan_override = true;
          continue;
        }
        if ((node.reset && replay.Read(*node.reset) != '0') ||
            bits.find('x') != std::string::npos) {
          continue;
        }
      }
      step->writes.emplace(node.name, bits);
    }
    return scan_override;
  }
  z3::expr DataReadGuardActive(SymbolicNetwork& values,
                               const DataReadGuard& guard) {
    const auto& node = netlist_.nodes[guard.node];
    if (guard.choice == kMissing) {
      return Known(values.Read(node.inputs.at("Enable").at(0)), true);
    }
    auto valid = context_.bool_val(true);
    if (node.kind == "OneHotDataGroup") {
      for (size_t i = 0; i < node.one_hot_sources.size(); ++i) {
        valid = valid && Known(values.OneHotActive(node.one_hot_sources[i]),
                               i == guard.choice);
      }
    } else {
      const auto selector = values.Bits(node.inputs.at("SelectedBy"));
      valid = selector.known ==
              ~context_.bv_val(0, selector.bits.get_sort().bv_size());
      for (size_t i = 0; i < node.choices.size(); ++i) {
        auto match = context_.bool_val(false);
        for (const auto& code : node.choices[i].codes) {
          const auto wanted = SymbolicValue::Literal(context_, code.data);
          match = match || ((selector.bits ^ wanted.bits) & wanted.known) ==
                               context_.bv_val(0, code.data.size());
        }
        valid = valid && (i == guard.choice ? match : !match);
      }
    }
    return valid;
  }

  struct Edge {
    size_t next, choice;
    bool inverted;
  };
  struct Vertex {
    BitReference bit;
    std::vector<Edge> edges;
    bool input = false;
  };
  // Resolve only routes that cannot change during a shift. Use the same
  // edge (including inversion) for ownership, scheduling and concrete replay.
  void FixScanMuxRoutes() {
    std::map<size_t, const MuxChoice*> routes;
    for (auto& vertex : graph_) {
      if (vertex.bit.node == kMissing) continue;
      const auto& node = netlist_.nodes[vertex.bit.node];
      if (node.kind != "ScanMux" || node.choices.empty()) continue;
      auto [route, inserted] = routes.try_emplace(vertex.bit.node, nullptr);
      if (inserted) {
        route->second = node.FixedMuxChoice();
        const auto& rows = node.choices;
        if (!route->second &&
            std::all_of(rows.begin(), rows.end(),
                        [&](const auto& row) {
                          return row.source == rows.front().source;
                        }) &&
            MuxChoicesCoverSelector(
                rows.data(), rows.size(),
                std::string(node.inputs.at("SelectedBy").size(), 'x'))) {
          route->second = &rows.front();
        }
      }
      if (route->second) {
        auto chosen = vertex.edges.at(route->second - node.choices.data());
        chosen.choice = kMissing;
        vertex.edges = {chosen};
      }
    }
  }
  size_t Add(BitReference bit) {
    // Serial graph expansion is iterative: real corpora have long scan chains.
    const Key requested{bit.node, bit.index};
    if (ids_.count(requested)) return ids_.at(requested);
    std::vector<std::pair<BitReference, bool>> pending{{bit, false}};
    std::set<Key> visiting;
    while (!pending.empty()) {
      const auto [current, expanded] = pending.back();
      pending.pop_back();
      const Key key{current.node, current.index};
      if (expanded) {
        visiting.erase(key);
        order_.push_back(ids_.at(key));
        continue;
      }
      if (visiting.count(key)) {
        throw std::runtime_error("cyclic serial scan path");
      }
      if (ids_.count(key)) continue;
      const size_t id = graph_.size();
      ids_[key] = id;
      graph_.push_back({current, {}, false});
      if (graph_.size() > 65536) {
        throw std::runtime_error("scan graph resource limit exceeded");
      }
      visiting.insert(key);
      pending.emplace_back(current, true);
      if (current.node == kMissing) continue;
      const auto& node = netlist_.nodes.at(current.node);
      std::vector<std::pair<BitReference, size_t>> sources;
      if (node.kind == "ScanRegister") {
        if (current.index != node.right) {
          throw std::runtime_error(node.origin +
                                   ": intermediate serial taps require "
                                   "overlapping-storage scheduling");
        }
        sources.emplace_back(node.inputs.at("ScanInSource").at(0), kMissing);
      } else if (node.kind == "ScanMux") {
        for (size_t c = 0; c < node.choices.size(); ++c) {
          sources.emplace_back(
              node.choices[c].source.at(Offset(node, current.index)), c);
        }
      } else if (node.kind == "OneHotScanGroup") {
        for (size_t c = 0; c < node.one_hot_sources.size(); ++c) {
          sources.emplace_back(
              node.OneHotSourceBit(c, Offset(node, current.index)), c);
        }
      } else if (node.inputs.count("Source")) {
        sources.emplace_back(
            node.inputs.at("Source").at(Offset(node, current.index)), kMissing);
      } else if (node.kind == "ScanInPort" && node.scope == 0) {
        graph_[id].input = true;
      }
      // Allocate edges on the expanded pass after source identities exist.
      source_edges_[id] = sources;
      for (const auto& [source, choice] : sources) {
        pending.emplace_back(source, false);
      }
    }
    for (const auto& [id, sources] : source_edges_) {
      if (!graph_[id].edges.empty()) continue;
      for (const auto& [source, choice] : sources) {
        graph_[id].edges.push_back(
            {ids_.at({source.node, source.index}), choice, source.inverted});
      }
    }
    return ids_.at(requested);
  }
  void AddControl(BitReference initial) {
    CollectControls({initial}, control_masks_, &data_control_masks_,
                    control_seen_);
  }
  void CollectControls(std::vector<BitReference> pending,
                       std::map<size_t, std::string>& scan_masks,
                       std::map<size_t, std::string>* data_masks,
                       std::set<Key>& seen, std::set<Key>* reset = nullptr,
                       bool active = false, size_t* budget = nullptr) const {
    while (!pending.empty()) {
      if (budget) {
        if (pending.size() > *budget) {
          throw ScheduleLimit("control traversal limit");
        }
        --*budget;
      }
      const auto bit = pending.back();
      pending.pop_back();
      if (!reset && netlist_.taps.size() > 1 &&
          bit.virtual_signal != VirtualSignal::kNone) {
        throw std::runtime_error(
            "multiple TAPs require explicit reset connectivity");
      }
      if (bit.node == kMissing || !seen.insert({bit.node, bit.index}).second) {
        continue;
      }
      const auto& node = netlist_.nodes.at(bit.node);
      if (netlist_.IsTapFsmOutput(bit.node)) continue;
      if (reset && (node.model == ModelKind::kRegister ||
                    (!node.scope && node.kind == "DataInPort"))) {
        if (bit.node < source_.nodes.size()) {
          reset->insert({bit.node, bit.index});
        }
        continue;
      }
      if (reset && node.model == ModelKind::kMux) {
        // Snapshot all possible drivers, then attribute a transition only
        // through the selected rows and the selector bits those rows use.
        const auto& selectors = node.inputs.at("SelectedBy");
        const auto values = active ? state_.ReadBits(selectors)
                                   : std::string(selectors.size(), 'x');
        for (const auto& row : node.choices) {
          bool selected = false;
          for (const auto& code : row.codes) {
            if (!std::equal(code.data.begin(), code.data.end(), values.begin(),
                            values.end(), [](char pattern, char value) {
                              return pattern == 'x' || value == 'x' ||
                                     pattern == value;
                            })) {
              continue;
            }
            selected = true;
            for (size_t i = 0; i < selectors.size(); ++i) {
              if (code.data[i] != 'x') pending.push_back(selectors[i]);
            }
          }
          if (selected) {
            pending.push_back(row.source.at(Offset(node, bit.index)));
          }
        }
        continue;
      }
      if (data_masks && node.kind == "DataRegister") {
        auto& mask =
            data_masks->try_emplace(bit.node, node.Width(), '0').first->second;
        mask.at(Offset(node, bit.index)) = '1';
      }
      if (node.kind == "ScanRegister") {
        auto entry = scan_masks.try_emplace(bit.node, node.Width(), '0').first;
        entry->second.at(Offset(node, bit.index)) = '1';
        continue;
      }
      // A narrow one-hot contributor's enable can invalidate even the
      // padded bits. Per-bit traversal cannot prove a sparse cover here.
      if (budget && !node.one_hot_sources.empty()) {
        throw ScheduleLimit("one-hot selector requires general planning");
      }
      for (const auto& [name, refs] : node.inputs) {
        if (name == "Source") {
          pending.push_back(refs.at(Offset(node, bit.index)));
        } else {
          pending.insert(pending.end(), refs.begin(), refs.end());
        }
      }
      for (const auto& choice : node.choices) {
        pending.push_back(choice.source.at(Offset(node, bit.index)));
      }
      for (size_t source = 0; source < node.one_hot_sources.size(); ++source) {
        pending.push_back(
            node.OneHotSourceBit(source, Offset(node, bit.index)));
      }
      for (const auto& instruction : node.logic) {
        pending.insert(pending.end(), instruction.signals.begin(),
                       instruction.signals.end());
      }
    }
  }
  void BuildResetOrder() {
    std::vector<size_t> storage;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      if (netlist_.nodes[id].model == ModelKind::kRegister) {
        storage.push_back(id);
      }
    }
    size_t budget = 4 * 1024 * 1024;
    OneHotReadResolver one_hot(netlist_, &budget);
    auto& dependencies = reset_dependencies_;
    for (size_t id : storage) {
      const auto& node = netlist_.nodes[id];
      if (!node.reset) continue;
      std::vector<size_t> pending;
      if (node.reset->node != kMissing) pending.push_back(node.reset->node);
      std::set<size_t> seen;
      while (!pending.empty()) {
        if (!budget--) {
          throw std::runtime_error("reset dependency resource limit exceeded");
        }
        const auto next = pending.back();
        pending.pop_back();
        if (!seen.insert(next).second) continue;
        const auto& source = netlist_.nodes.at(next);
        if (PrimaryInput(source)) {
          // Pins can be driven before storage, but have no reset event of their
          // own.
          reset_pins_[id].insert(next);
          continue;
        }
        if (source.model == ModelKind::kRegister) {
          dependencies[id].insert(next);
          data_reset_dependencies_ =
              data_reset_dependencies_ || source.kind == "DataRegister";
          continue;
        }
        for (const auto& [name, refs] : source.inputs) {
          for (const auto& ref : refs) {
            if (ref.node != kMissing) pending.push_back(ref.node);
          }
        }
        for (const auto& choice : source.choices) {
          for (const auto& ref : choice.source) {
            if (ref.node != kMissing) pending.push_back(ref.node);
          }
        }
        for (const auto& contributor : source.one_hot_sources) {
          for (const auto& bit : contributor.bits) {
            if (bit.node != kMissing) pending.push_back(bit.node);
          }
          for (const auto& condition : one_hot.Resolve(contributor)) {
            if (condition.enable.node != kMissing) {
              pending.push_back(condition.enable.node);
            }
            if (condition.signals) {
              for (const auto& bit : *condition.signals) {
                if (bit.node != kMissing) pending.push_back(bit.node);
              }
            }
          }
        }
        for (const auto& instruction : source.logic) {
          for (const auto& ref : instruction.signals) {
            if (ref.node != kMissing) pending.push_back(ref.node);
          }
        }
      }
    }
    std::map<size_t, size_t> remaining;
    std::map<size_t, std::vector<size_t>> children;
    std::set<size_t> ready;
    for (size_t id : storage) {
      remaining[id] = dependencies[id].size();
      if (remaining[id] == 0) ready.insert(id);
      for (size_t parent : dependencies[id]) children[parent].push_back(id);
    }
    // Visit each dependency once, even for reverse-declared reset chains.
    while (!ready.empty()) {
      const size_t id = *ready.begin();
      ready.erase(ready.begin());
      reset_order_.push_back(id);
      for (size_t child : children[id]) {
        if (--remaining[child] == 0) ready.insert(child);
      }
    }
    feedback_resets_ = reset_order_.size() != storage.size();
    const bool feedback = feedback_resets_;
    if (!feedback) {
      for (size_t id : reset_order_) reset_components_.push_back({id});
    } else {
      reset_components_ =
          toolsets::StrongComponents(storage, dependencies, children);
      reset_order_.clear();
      for (const auto& component : reset_components_) {
        reset_order_.insert(reset_order_.end(), component.begin(),
                            component.end());
      }
    }
    std::vector<size_t> depths(reset_components_.size());
    size_t bits = netlist_.nodes.size();
    for (size_t group = 0; group < reset_components_.size(); ++group) {
      const auto& component = reset_components_[group];
      const bool cyclic =
          component.size() > 1 ||
          dependencies[component.front()].count(component.front());
      for (size_t id : component) reset_component_[id] = group;
      size_t depth = 0;
      for (size_t id : component) {
        bits += netlist_.nodes[id].Width();
        for (size_t parent : dependencies[id]) {
          const size_t ancestor = reset_component_.at(parent);
          if (ancestor != group) depth = std::max(depth, depths.at(ancestor));
        }
      }
      // A reset-only vector moves at most V -> join(V, R) -> R.
      depths[group] = depth + (cyclic ? 2 * component.size()
                               : netlist_.nodes[component.front()].reset ? 1
                                                                         : 0);
      reset_passes_ = std::max(reset_passes_, depths[group]);
    }
    // Observe reset/fill events after the final changing feedback snapshot.
    if (feedback) ++reset_passes_;
    reset_work_ = reset_passes_ * bits;
  }

  z3::expr Match(SymbolicNetwork& values, const NetlistNode& node,
                 size_t choice) {
    if (node.kind == "OneHotScanGroup") {
      auto match = context_.bool_val(true);
      for (size_t i = 0; i < node.one_hot_sources.size(); ++i) {
        match = match && Known(values.OneHotActive(node.one_hot_sources[i]),
                               i == choice);
      }
      return match;
    }
    auto match = context_.bool_val(false);
    for (const auto& code : node.choices.at(choice).codes) {
      auto term = context_.bool_val(true);
      for (size_t i = 0; i < code.data.size(); ++i) {
        if (code.data[i] != 'x') {
          term = term && Known(values.Read(node.inputs.at("SelectedBy").at(i)),
                               code.data[i] == '1');
        }
      }
      match = match || term;
    }
    return match;
  }
  bool Match(const NetworkState& values, const NetlistNode& node,
             size_t choice) {
    if (node.kind == "OneHotScanGroup") {
      for (size_t i = 0; i < node.one_hot_sources.size(); ++i) {
        char active = '0';
        for (const auto& condition :
             one_hot_.Resolve(node.one_hot_sources[i])) {
          const char bit = values.Read(condition.enable);
          active = active == '1' || bit == '1'   ? '1'
                   : active == 'x' || bit == 'x' ? 'x'
                                                 : '0';
        }
        if (active != (i == choice ? '1' : '0')) return false;
      }
      return true;
    }
    for (const auto& code : node.choices.at(choice).codes) {
      bool match = true;
      for (size_t bit = 0; bit < code.data.size(); ++bit) {
        if (code.data[bit] != 'x' &&
            values.Read(node.inputs.at("SelectedBy").at(bit)) !=
                code.data[bit]) {
          match = false;
        }
      }
      if (match) return true;
    }
    return false;
  }
  struct CaptureComparison {
    BitReference output;
    Key target;
    char expected;
    z3::expr selected;
    size_t route;
  };
  struct Frame {
    Values state, loads, fill;
    std::map<Key, SymbolicValue> extended_inputs;
    std::vector<size_t> extended_holds;
    std::vector<CaptureComparison> comparisons;
    Values instructions;
    std::optional<z3::expr> parallel;
    std::optional<z3::expr> clocks;
    std::map<size_t, z3::expr> drives;
    std::map<size_t, z3::expr> active, read, needs_write;
    std::map<size_t, z3::expr> known_data_writes;
    std::map<Key, std::pair<z3::expr, z3::expr>> inputs;
    std::vector<z3::expr> selected, clients;
    std::set<size_t> client_group;
  };
  void SettleResets(Values* state, Values* fills = nullptr,
                    const z3::expr* event = nullptr,
                    z3::optimize* solver = nullptr) {
    if (event && event->is_false()) return;
    if (reset_work_ > 1048576) {
      throw std::runtime_error("reset resource limit; fixed point not proved");
    }
    for (size_t pass = 0; pass < reset_passes_; ++pass) {
      SymbolicNetwork values(netlist_, context_, *state, global_resets_);
      auto next = *state;
      bool changed = false;
      const auto settle = [&](size_t id) {
        const auto& node = netlist_.nodes[id];
        if (!node.reset) return;
        const auto reset = event ? Choose(*event, values.Read(*node.reset),
                                          SymbolicValue::Literal(context_, "0"))
                                 : values.Read(*node.reset);
        const auto& bits = node.constants.at("ResetValue").data;
        auto updated = ResetValue(reset, SymbolicValue::Literal(context_, bits),
                                  state->at(id));
        updated.bits = updated.bits.simplify();
        updated.known = updated.known.simplify();
        changed = changed || !z3::eq(updated.bits, state->at(id).bits) ||
                  !z3::eq(updated.known, state->at(id).known);
        if (solver && feedback_resets_) {
          const auto bind = [&](z3::expr value, const z3::expr& previous) {
            if (value.is_numeral() || z3::eq(value, previous)) return value;
            // Name snapshots so cyclic reset expressions do not keep expanding.
            const z3::expr named(context_, Z3_mk_fresh_const(context_, "reset",
                                                             value.get_sort()));
            solver->add(named == value);
            return named;
          };
          updated.bits = bind(updated.bits, state->at(id).bits);
          updated.known = bind(updated.known, state->at(id).known);
        }
        next.at(id) = std::move(updated);
        if (fills && fills->count(id)) {
          auto initial = initial_fill_.at(id);
          for (size_t bit = 0; bit < bits.size(); ++bit) {
            if (bits[bit] != 'x') initial[bit] = bits[bit];
          }
          auto fill =
              Choose(Known(reset, true),
                     SymbolicValue::Literal(context_, initial), fills->at(id));
          fill.bits = fill.bits.simplify();
          fill.known = fill.known.simplify();
          fills->at(id) = std::move(fill);
        }
      };
      // Match concrete simultaneous passes, including transient assertions.
      for (size_t id : reset_order_) settle(id);
      *state = std::move(next);
      if (!changed) break;
    }
  }
  void SelectClients(Frame& frame, size_t time) {
    for (size_t i = 0; i < clients_.size(); ++i) {
      frame.clients.push_back(context_.bool_const(
          ("client_" + std::to_string(time) + "_" + std::to_string(i))
              .c_str()));
    }
  }
  void ClientSelections(Values* pins, const Frame& frame,
                        const std::string& phase) {
    for (const auto& [key, clients] : client_selectors_) {
      auto active = context_.bool_val(false);
      for (size_t id : clients) active = active || frame.clients.at(id);
      if (netlist_.nodes.at(key.first).kind == "ShiftEnPort" &&
          phase != "shift") {
        active = context_.bool_val(false);
      }
      const auto bit = BooleanValue(active);
      auto& value = pins->at(key.first);
      const auto& node = netlist_.nodes.at(key.first);
      const auto width = static_cast<unsigned>(node.Width());
      const auto shift =
          context_.bv_val(width - 1 - Offset(node, key.second), width);
      const auto mask = z3::shl(context_.bv_val(1, width), shift);
      const SymbolicValue selected{
          (value.bits & ~mask) | z3::shl(z3::zext(bit.bits, width - 1), shift),
          value.known | mask};
      value =
          frame.parallel ? Choose(!*frame.parallel, selected, value) : selected;
    }
  }
  // Only the private lookahead uses the signed bounds from PrepareShiftHistory.
  z3::expr ScanCount(size_t n) {
    return next_capture_ == kMissing ? context_.int_val(n)
                                     : context_.bv_val(n, scan_count_bits_);
  }
  z3::expr ShiftTick(size_t tick) {
    return ScanCount(shift_thresholds_.empty() ? tick
                                               : shift_thresholds_[tick]);
  }

  void SelectScan(z3::optimize& solver, SymbolicNetwork& values, size_t time,
                  Frame& frame) {
    if (!clients_.empty()) {
      auto count = context_.int_val(0);
      for (size_t i = 0; i < clients_.size(); ++i) {
        count = count + z3::ite(frame.clients.at(i), context_.int_val(1),
                                context_.int_val(0));
        auto enabled = context_.bool_val(true);
        for (const auto& [node, index] : clients_[i]) {
          if (netlist_.nodes.at(node).kind == "ShiftEnPort") {
            auto selected = context_.bool_val(false);
            for (size_t client : client_selectors_.at({node, index})) {
              selected = selected || frame.clients.at(client);
            }
            enabled = enabled && selected;
          } else {
            enabled = enabled && Known(values.Read({node, index}), true);
          }
        }
        solver.add(z3::implies(
            frame.parallel ? !*frame.parallel : context_.bool_val(true),
            enabled == frame.clients.at(i)));
      }
      if (frame.client_group.empty()) {
        solver.add(count == (frame.parallel
                                 ? z3::ite(*frame.parallel, context_.int_val(0),
                                           context_.int_val(1))
                                 : context_.int_val(1)));
      } else {
        solver.add(frame.parallel
                       ? z3::ite(*frame.parallel, count == 0, count >= 1)
                       : count >= 1);
        for (size_t i = 0; i < clients_.size(); ++i) {
          if (!frame.client_group.count(i)) {
            solver.add(z3::implies(count > 1, !frame.clients[i]));
          }
        }
      }
    }
    const bool paired_inputs =
        std::any_of(client_route_counts_.begin(), client_route_counts_.end(),
                    [](size_t count) { return count > 1; });
    std::vector<z3::expr> viable, observed, lengths, input_lengths, sources;
    for (size_t i = 0; i < graph_.size(); ++i) {
      if (paired_inputs) {
        sources.push_back(
            graph_[i].input
                ? context_.int_val(i)
                : context_.int_const(("scan_input_" + std::to_string(time) +
                                      "_" + std::to_string(i))
                                         .c_str()));
      }
      viable.push_back(context_.bool_val(false));
      observed.push_back(context_.bool_val(false));
      lengths.push_back(ScanCount(0));
      input_lengths.push_back(ScanCount(0));
    }
    std::vector<std::vector<z3::expr>> gates(graph_.size());
    for (size_t id : order_) {
      const auto& vertex = graph_[id];
      viable[id] = context_.bool_val(vertex.input);
      for (const auto& edge : vertex.edges) {
        const auto gate =
            edge.choice == kMissing
                ? context_.bool_val(true)
                : Match(values, netlist_.nodes.at(vertex.bit.node), edge.choice)
                      .simplify();
        gates[id].push_back(gate);
        viable[id] = viable[id] || (gate && viable[edge.next]);
        lengths[id] = z3::ite(gate, lengths[edge.next], lengths[id]);
      }
      if (vertex.bit.node != kMissing) {
        const auto& node = netlist_.nodes.at(vertex.bit.node);
        if (node.kind == "ScanRegister") {
          lengths[id] = lengths[id] + ScanCount(node.Width());
        }
        const auto enable = node.inputs.find("Enable");
        if (enable != node.inputs.end()) {
          viable[id] =
              viable[id] && Known(values.Read(enable->second.at(0)), true);
        }
      }
      // Overlapping selectors do not define a unique serial transaction.
      for (size_t a = 0; a < gates[id].size(); ++a) {
        for (size_t b = a + 1; b < gates[id].size(); ++b) {
          viable[id] = viable[id] && !(gates[id][a] && gates[id][b]);
        }
      }
    }
    auto count = context_.int_val(0);
    for (size_t i = 0; i < roots_.size(); ++i) {
      auto selected = context_.bool_const(
          ("scan_" + std::to_string(time) + "_" + std::to_string(i)).c_str());
      frame.selected.push_back(selected);
      if (!clients_.empty()) {
        const auto& bit = graph_[roots_[i]].bit;
        auto enabled = context_.bool_val(false);
        for (const auto& [client, input] :
             client_routes_.at({bit.node, bit.index})) {
          enabled = enabled || frame.clients.at(client);
          if (paired_inputs) {
            const auto found = ids_.find(input);
            const auto source = found == ids_.end()
                                    ? context_.int_val(-1)
                                    : context_.int_val(found->second);
            solver.add(z3::implies(frame.clients.at(client),
                                   sources[roots_[i]] == source));
          }
        }
        solver.add(selected == enabled);
      }
      solver.add(z3::implies(selected, viable[roots_[i]]));
      observed[roots_[i]] = observed[roots_[i]] || selected;
      input_lengths[roots_[i]] = lengths[roots_[i]];
      count =
          count + z3::ite(selected, context_.int_val(1), context_.int_val(0));
    }
    auto chains = context_.int_val(parallel_chains_ ? roots_.size() : 1);
    if (paired_inputs || !frame.client_group.empty()) {
      chains = context_.int_val(0);
      for (size_t i = 0; i < clients_.size(); ++i) {
        chains = chains + z3::ite(frame.clients.at(i),
                                  context_.int_val(client_route_counts_[i]),
                                  context_.int_val(0));
      }
    }
    if (next_capture_ != kMissing) {
      // Both parallel TAP outputs are mandatory, with no client or pin choice.
      for (const auto& root : frame.selected) solver.add(root);
    } else {
      solver.add(count == (frame.parallel ? z3::ite(*frame.parallel,
                                                    context_.int_val(0), chains)
                                          : chains));
    }
    auto clocks = ScanCount(0);
    for (size_t i = 0; i < roots_.size(); ++i) {
      clocks = z3::ite(frame.selected[i] && lengths[roots_[i]] > clocks,
                       lengths[roots_[i]], clocks);
    }
    frame.clocks = clocks;
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
      const size_t id = *it;
      const auto& vertex = graph_[id];
      if (vertex.input) {
        const Key key{vertex.bit.node, vertex.bit.index};
        frame.inputs.emplace(key,
                             std::make_pair(observed[id], input_lengths[id]));
        if (!clients_.empty() && !paired_inputs) {
          auto allowed = context_.bool_val(false);
          const auto clients = client_inputs_.find(key);
          if (clients != client_inputs_.end()) {
            for (size_t client : clients->second) {
              allowed = allowed || frame.clients.at(client);
            }
          }
          solver.add(z3::implies(observed[id], allowed));
        }
      }
      if (vertex.bit.node != kMissing &&
          netlist_.nodes.at(vertex.bit.node).kind == "ScanRegister") {
        const auto old = frame.active.find(vertex.bit.node);
        if (old == frame.active.end()) {
          frame.active.emplace(vertex.bit.node, observed[id]);
        } else {
          old->second = old->second || observed[id];
        }
      }
      for (size_t e = 0; e < vertex.edges.size(); ++e) {
        // A fixed bypass must not grow the observation formula at every
        // reconvergence. In particular, all first-frame gates may be known.
        const auto& gate = gates[id][e];
        if (gate.is_false() || observed[id].is_false()) continue;
        const auto enabled =
            gate.is_true() ? observed[id] : observed[id] && gate;
        const size_t next = vertex.edges[e].next;
        if (paired_inputs) {
          solver.add(z3::implies(enabled, sources[id] == sources[next]));
        }
        // Coincident TAP lanes use the longest active suffix on their TDI.
        const auto longer =
            shared_tap_input_
                ? enabled && input_lengths[id] > input_lengths[next]
                : enabled;
        input_lengths[next] =
            z3::ite(longer, input_lengths[id], input_lengths[next]);
        observed[next] =
            observed[next].is_false() ? enabled : observed[next] || enabled;
      }
    }
  }
  ConcretePath TraceSerialPath(const NetworkState& snapshot, size_t root,
                               bool check_enables, size_t stop = kMissing,
                               std::set<size_t>* muxes = nullptr) {
    std::vector<std::pair<size_t, bool>> registers;
    bool inverted = false;
    size_t vertex = root;
    while (vertex != stop && !graph_[vertex].input) {
      const auto& current = graph_[vertex];
      if (current.bit.node == kMissing) {
        throw std::runtime_error("solver chose disconnected serial input");
      }
      const auto& node = netlist_.nodes.at(current.bit.node);
      const auto enable = node.inputs.find("Enable");
      if (check_enables && enable != node.inputs.end() &&
          snapshot.Read(enable->second.at(0)) != '1') {
        throw std::runtime_error("unknown or disconnected replay scan path");
      }
      if (node.kind == "ScanRegister") {
        registers.emplace_back(current.bit.node, inverted);
      } else if (muxes && node.kind == "ScanMux") {
        muxes->insert(current.bit.node);
      }
      size_t selected = kMissing;
      for (size_t e = 0; e < current.edges.size(); ++e) {
        const auto& edge = current.edges[e];
        const bool active =
            edge.choice == kMissing || Match(snapshot, node, edge.choice);
        if (active) {
          if (selected != kMissing) {
            throw std::runtime_error("ambiguous replay scan path");
          }
          selected = e;
        }
      }
      if (selected == kMissing) {
        throw std::runtime_error("unknown or disconnected replay scan path");
      }
      inverted = inverted != current.edges[selected].inverted;
      vertex = current.edges[selected].next;
    }
    const auto input_bit = graph_[vertex].bit;
    size_t width = 0;
    for (const auto& [id, suffix] : registers) {
      width += netlist_.nodes[id].Width();
    }
    return {input_bit, std::move(registers), inverted, width};
  }
  std::optional<std::set<size_t>> ActivePath(
      const NetworkState& snapshot, const ScanInterface* client = nullptr) {
    if (roots_.size() != 1) return std::nullopt;
    try {
      const auto path = TraceSerialPath(snapshot, roots_.front(), true);
      if (client) {
        const auto& output = graph_[roots_.front()].bit;
        for (const auto& port : client->ports) {
          const auto& kind = netlist_.nodes[port.node].kind;
          if (kind != "ScanInPort" && kind != "ScanOutPort") continue;
          const auto& terminal = kind == "ScanInPort" ? path.input : output;
          if (port.node != terminal.node || port.index != terminal.index) {
            return std::nullopt;
          }
        }
      }
      std::set<size_t> active;
      for (const auto& [id, suffix] : path.registers) active.insert(id);
      return active;
    } catch (const std::runtime_error&) {
      return std::nullopt;
    }
  }
  std::optional<std::vector<ScanStep>> TryAddressedWrites(
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& preserved, bool explicit_writes) {
    const auto& data = state_.DataRegisters();
    const std::vector<BitReference>* address = nullptr;
    std::map<std::string, std::vector<size_t>> batches;
    std::vector<size_t> satisfied;
    for (const auto& [id, goal] : goals) {
      const auto access = data.writes.find(id);
      if (access == data.writes.end() || !access->second.signals) {
        return std::nullopt;
      }
      const auto& signals = *access->second.signals;
      if (!address) address = &signals;
      if (signals.size() != address->size()) return std::nullopt;
      for (size_t bit = 0; bit < signals.size(); ++bit) {
        const auto& a = signals[bit];
        const auto& b = address->at(bit);
        if (a.node == kMissing ||
            netlist_.nodes[a.node].kind != "ScanRegister" || a.node != b.node ||
            a.index != b.index || a.inverted != b.inverted ||
            a.virtual_signal != b.virtual_signal) {
          return std::nullopt;
        }
      }
      auto code = access->second.value.data;
      code.insert(0, signals.size() - code.size(), '0');
      if (state_.Value(id) == goal) {
        satisfied.push_back(id);
      } else {
        batches[code].push_back(id);
      }
    }
    // Already-satisfied data still requires its controllers' UpdateEn, but
    // not a separate address transaction. Include it in the first batch.
    auto& first = batches.empty() ? batches[""] : batches.begin()->second;
    first.insert(first.end(), satisfied.begin(), satisfied.end());
    // One physical address bus cannot issue different address codes on the
    // same update. Avoid searching permutations of these necessary batches.
    const auto started = std::chrono::steady_clock::now();
    Impl trial(netlist_);
    trial.state_.Restore(state_);
    trial.fill_ = fill_;
    trial.global_resets_ = global_resets_;
    trial.tap_ready_ = tap_ready_;
    if (execution_) {
      trial.execution_ = std::make_unique<TapExecution>(*execution_);
    }
    std::vector<ScanStep> steps;
    auto held = preserved;
    for (auto& [code, members] : batches) {
      if (std::chrono::steady_clock::now() - started >
              std::chrono::seconds(15) ||
          steps.size() * (graph_.size() + data.order.size()) > 262144) {
        return std::nullopt;
      }
      std::sort(members.begin(), members.end(), [&](size_t a, size_t b) {
        return netlist_.nodes[a].name < netlist_.nodes[b].name;
      });
      std::vector<Operation> operations;
      for (size_t id : members) {
        const auto& node = netlist_.nodes[id];
        // Goals include the original slice/X fill, before any prerequisite.
        operations.push_back(
            {"iWrite", {node.name, "0b" + goals.at(id)}, node.origin, {}});
      }
      try {
        auto scans = trial.Solve(operations, false, kMaxSteps, {}, false, held,
                                 explicit_writes);
        for (auto& [id, value] : held) {
          value = Masked(trial.state_.Value(id), value);
        }
        steps.insert(steps.end(), std::make_move_iterator(scans.begin()),
                     std::make_move_iterator(scans.end()));
      } catch (const ScheduleLimit&) {
        return std::nullopt;
      }
    }
    // Cross-address reset/control dependencies may invalidate earlier goals.
    // Only publish a complete replayed candidate; otherwise use joint solving.
    for (const auto& [id, goal] : goals) {
      if (trial.state_.Value(id) != goal) return std::nullopt;
    }
    state_.Restore(trial.state_);
    fill_ = std::move(trial.fill_);
    execution_ = std::move(trial.execution_);
    return steps;
  }
  void KeepVisibleSelectors(const std::set<size_t>& active,
                            std::map<size_t, std::string>* fixed) const {
    for (const auto& [id, mask] : control_masks_) {
      if (!active.count(id) || fixed->count(id)) continue;
      const auto& fill = fill_.at(id);
      if (fill.find('x') == std::string::npos && state_.Value(id) == fill) {
        fixed->emplace(id, fill);
      }
    }
  }

  z3::expr BetterPrerequisiteTie(const std::vector<z3::expr>& ties,
                                 const z3::model& candidate) {
    auto better = context_.bool_val(false);
    for (auto it = ties.rbegin(); it != ties.rend(); ++it) {
      const auto value = candidate.eval(*it, true);
      better = z3::ult(*it, value) || (*it == value && better);
    }
    return better;
  }

  std::vector<z3::expr> ForbiddenPrerequisites(
      const std::map<size_t, z3::expr>& drives,
      const std::set<size_t>& allowed) {
    std::vector<z3::expr> off;
    for (const auto& [id, drive] : drives) {
      if (!allowed.count(id)) off.push_back(!drive);
    }
    return off;
  }

  std::vector<size_t> PrerequisiteConflict(
      const z3::solver& proof, const std::map<size_t, z3::expr>& drives) {
    const auto core = proof.unsat_core();
    if (core.size() > 8) return {};
    std::vector<size_t> conflict;
    for (const auto& ban : core) {
      const auto drive = ban.arg(0);
      const auto it = std::find_if(
          drives.begin(), drives.end(),
          [&](const auto& item) { return z3::eq(item.second, drive); });
      if (it == drives.end()) return {};
      conflict.push_back(it->first);
    }
    return conflict;
  }

  // A conflict among forbidden drives needs at least one of them enabled.
  // Recompute a cover as new conflicts expose shared controls.
  std::optional<z3::model> GreedyPrerequisites(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      unsigned count, std::chrono::steady_clock::time_point deadline) {
    std::vector<std::vector<size_t>> conflicts;
    std::set<size_t> picked;
    constexpr unsigned kMaxConflicts = 16;
    for (unsigned step = 0; step <= kMaxConflicts; ++step) {
      auto off = ForbiddenPrerequisites(drives, picked);
      if (std::chrono::steady_clock::now() >= deadline) break;
      const auto status = proof.check(off.size(), off.data());
      if (status == z3::sat) return proof.get_model();
      if (status != z3::unsat || step == kMaxConflicts) break;
      conflicts.push_back(PrerequisiteConflict(proof, drives));
      if (conflicts.back().empty()) break;

      picked.clear();
      while (picked.size() < count) {
        std::map<size_t, unsigned> scores;
        for (const auto& group : conflicts) {
          if (std::any_of(group.begin(), group.end(),
                          [&](size_t id) { return picked.count(id); })) {
            continue;
          }
          for (size_t id : group) ++scores[id];
        }
        if (scores.empty()) break;
        const auto best = std::max_element(
            scores.begin(), scores.end(), [&](const auto& a, const auto& b) {
              if (a.second != b.second) return a.second < b.second;
              return netlist_.nodes[a.first].name <
                     netlist_.nodes[b.first].name;
            });
        picked.insert(best->first);
      }
    }
    return std::nullopt;
  }

  std::optional<z3::model> PrerequisiteCandidate(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      const std::vector<z3::expr>& ties, unsigned count,
      std::chrono::steady_clock::time_point deadline) {
    // Keep the smallest feasible prefix, probing only bits that are one.
    auto best = proof.get_model();
    proof.push();
    unsigned probes = 0;
    for (const auto& tie : ties) {
      for (unsigned bit = tie.get_sort().bv_size(); bit-- > 0;) {
        auto zero = tie.extract(bit, bit) == context_.bv_val(0, 1);
        if (!best.eval(zero, true).is_true()) {
          if (++probes > 32) {
            proof.pop();
            return GreedyPrerequisites(proof, drives, count, deadline);
          }
          if (std::chrono::steady_clock::now() >= deadline) {
            proof.pop();
            return std::nullopt;
          }
          const auto result = proof.check(1, &zero);
          if (result == z3::unknown) {
            proof.pop();
            return std::nullopt;
          }
          if (result == z3::unsat) continue;
          best = proof.get_model();
        }
        proof.add(zero);
      }
    }
    proof.pop();
    return best;
  }

  // Above the disjoint bound a minimum can use drives outside every core.
  // Try successive counts on the original constraints with all drives free.
  std::optional<z3::model> OverlappingPrerequisites(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      const std::vector<z3::expr>& ties, unsigned lower_bound,
      std::chrono::steady_clock::time_point deadline) {
    z3::expr_vector all(context_);
    for (const auto& [id, drive] : drives) all.push_back(drive);
    for (unsigned count = lower_bound + 1; count <= kMaxPrerequisiteWrites;
         ++count) {
      if (std::chrono::steady_clock::now() >= deadline) return std::nullopt;
      proof.push();
      proof.add(z3::atmost(all, count));
      const auto status = std::chrono::steady_clock::now() < deadline
                              ? proof.check()
                              : z3::unknown;
      if (status == z3::unknown) {
        proof.pop();
        return std::nullopt;
      }
      if (status == z3::unsat) {
        proof.pop();
        continue;
      }

      auto best = PrerequisiteCandidate(proof, drives, ties, count, deadline);
      if (best) {
        // Only the count remains constrained. No greedy choice can hide a tie.
        proof.add(BetterPrerequisiteTie(ties, *best));
        if (std::chrono::steady_clock::now() >= deadline ||
            proof.check() != z3::unsat) {
          best.reset();
        }
      }
      proof.pop();
      return best;
    }
    return std::nullopt;
  }

  struct PrerequisiteGroup {
    std::vector<size_t> members;
    unsigned minimum = 1;
  };

  z3::expr_vector PrerequisiteDrives(const PrerequisiteGroup& group,
                                     const std::map<size_t, z3::expr>& drives) {
    z3::expr_vector selected(context_);
    for (size_t id : group.members) selected.push_back(drives.at(id));
    return selected;
  }

  unsigned StrengthenPrerequisiteGroups(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      std::vector<PrerequisiteGroup>* groups, std::set<size_t>* relaxed,
      unsigned lower_bound, std::chrono::steady_clock::time_point deadline) {
    for (auto& group : *groups) {
      if (lower_bound == kMaxPrerequisiteWrites ||
          std::chrono::steady_clock::now() >= deadline) {
        break;
      }
      if (group.members.size() == 1) continue;
      // Only drives outside every existing group can enter this conflict.
      auto off = ForbiddenPrerequisites(drives, *relaxed);
      proof.push();
      proof.add(z3::atmost(PrerequisiteDrives(group, drives), 1));
      const auto status = std::chrono::steady_clock::now() < deadline
                              ? proof.check(off.size(), off.data())
                              : z3::unknown;
      auto extra = status == z3::unsat ? PrerequisiteConflict(proof, drives)
                                       : std::vector<size_t>{};
      proof.pop();
      if (status != z3::unsat || group.members.size() + extra.size() > 8 ||
          std::chrono::steady_clock::now() >= deadline) {
        continue;
      }

      auto expanded = group;
      expanded.members.insert(expanded.members.end(), extra.begin(),
                              extra.end());
      // The scoped conflict proposes a group. Prove its bound with every
      // other drive unrestricted before counting it.
      proof.push();
      proof.add(z3::atmost(PrerequisiteDrives(expanded, drives), 1));
      const auto verified = std::chrono::steady_clock::now() < deadline
                                ? proof.check()
                                : z3::unknown;
      proof.pop();
      if (verified == z3::unsat) {
        expanded.minimum = 2;
        group = std::move(expanded);
        relaxed->insert(extra.begin(), extra.end());
        ++lower_bound;
      }
    }
    return lower_bound;
  }

  unsigned JoinPrerequisiteGroups(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      std::vector<PrerequisiteGroup>* groups, unsigned lower_bound,
      std::chrono::steady_clock::time_point deadline) {
    while (groups->size() > 1 && lower_bound < kMaxPrerequisiteWrites) {
      // Ask which groups cannot all stay at their minima. Leave
      // ungrouped drives free, and never enumerate subsets of groups.
      z3::expr_vector limits(context_);
      for (const auto& group : *groups) {
        limits.push_back(
            z3::atmost(PrerequisiteDrives(group, drives), group.minimum));
      }
      if (std::chrono::steady_clock::now() >= deadline ||
          proof.check(limits) != z3::unsat) {
        break;
      }
      const auto core = proof.unsat_core();
      if (core.size() < 2 || core.size() > 8) break;
      std::vector<size_t> conflict;
      PrerequisiteGroup joined{{}, 0};
      for (unsigned i = 0; i < limits.size(); ++i) {
        for (const auto& limit : core) {
          if (!z3::eq(limits[i], limit)) continue;
          const auto& group = groups->at(i);
          if (joined.members.size() + group.members.size() > 8) {
            return lower_bound;
          }
          conflict.push_back(i);
          joined.members.insert(joined.members.end(), group.members.begin(),
                                group.members.end());
          joined.minimum += group.minimum;
          break;
        }
      }
      if (conflict.size() != core.size()) break;

      // The conflict only proposes a join. Prove the combined bound
      // without any of the individual limits or drive preferences.
      auto cap = z3::atmost(PrerequisiteDrives(joined, drives), joined.minimum);
      if (std::chrono::steady_clock::now() >= deadline ||
          proof.check(1, &cap) != z3::unsat) {
        break;
      }
      ++joined.minimum;
      groups->at(conflict.front()) = std::move(joined);
      for (size_t i = conflict.size() - 1; i > 0; --i) {
        groups->erase(groups->begin() + conflict[i]);
      }
      ++lower_bound;
    }
    return lower_bound;
  }

  std::optional<z3::model> TightPrerequisites(
      z3::solver& proof, const std::map<size_t, z3::expr>& drives,
      const std::vector<z3::expr>& ties,
      const std::vector<PrerequisiteGroup>& groups,
      const std::vector<z3::expr>& off,
      std::chrono::steady_clock::time_point deadline, bool* impossible) {
    *impossible = false;
    proof.push();
    z3::expr_vector hints(context_);
    // At the bound each group uses its minimum, with no other writes.
    unsigned count = 0;
    for (const auto& ban : off) proof.add(ban);
    for (const auto& group : groups) {
      count += group.minimum;
      if (group.members.size() == 1) continue;
      proof.add(z3::atmost(PrerequisiteDrives(group, drives), group.minimum));
      auto members = group.members;
      std::sort(members.begin(), members.end(), [&](size_t a, size_t b) {
        return netlist_.nodes[a].name > netlist_.nodes[b].name;
      });
      for (unsigned i = 0; i < group.minimum; ++i) {
        hints.push_back(drives.at(members[i]));
      }
    }
    std::optional<z3::model> best;
    for (unsigned step = 0; step < 4; ++step) {
      if (std::chrono::steady_clock::now() >= deadline) break;
      // Later names are a starting preference. Retry without that preference
      // before ruling out the count or accepting the best unsigned tie.
      const auto status = step == 0 ? proof.check(hints) : proof.check();
      if (step == 0 && status != z3::sat) continue;
      if (status == z3::unsat) {
        *impossible = !best;
        proof.pop();
        return best;
      }
      if (status != z3::sat || step == 3) break;
      // A joined group can have many equal-count choices. Use the bounded
      // prefix search for the last proposal before the unhinted tie check.
      if (step == 2) {
        best = PrerequisiteCandidate(proof, drives, ties, count, deadline);
        if (!best) break;
      } else {
        best = proof.get_model();
      }
      proof.add(BetterPrerequisiteTie(ties, *best));
    }
    proof.pop();
    return std::nullopt;
  }

  // Each disjoint core of forbidden writes requires at least one drive.
  // Discover them before imposing any choices on the proof solver.
  std::optional<z3::model> ForcedPrerequisites(
      const z3::optimize& solver, const std::map<size_t, z3::expr>& drives,
      const Values& choices, const std::vector<z3::expr>& ties) {
    if (drives.size() < 32) return std::nullopt;
    z3::solver proof(context_);
    proof.set("timeout", 100U);
    proof.add(solver.assertions());
    std::set<size_t> relaxed;
    std::vector<PrerequisiteGroup> groups;
    // Leave room for one last 100 ms check within the old five-probe budget.
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
    // Prepare the fixed assertions once within the shared deadline. Each
    // timed check then applies drive assumptions to this same snapshot.
    proof.push();
    proof.pop();
    for (unsigned lower_bound = 0; lower_bound <= kMaxPrerequisiteWrites;
         ++lower_bound) {
      auto off = ForbiddenPrerequisites(drives, relaxed);
      if (std::chrono::steady_clock::now() >= deadline) break;
      const auto status = proof.check(off.size(), off.data());
      if (status == z3::unknown) break;
      if (status == z3::unsat) {
        if (lower_bound == kMaxPrerequisiteWrites) break;
        auto core = PrerequisiteConflict(proof, drives);
        if (core.empty()) break;
        relaxed.insert(core.begin(), core.end());
        groups.push_back({std::move(core)});
        continue;
      }
      if (std::any_of(groups.begin(), groups.end(), [](const auto& group) {
            return group.members.size() > 1;
          })) {
        bool impossible = false;
        auto best = TightPrerequisites(proof, drives, ties, groups, off,
                                       deadline, &impossible);
        if (best || !impossible) return best;

        const auto stronger = StrengthenPrerequisiteGroups(
            proof, drives, &groups, &relaxed, lower_bound, deadline);
        if (stronger > lower_bound) {
          off = ForbiddenPrerequisites(drives, relaxed);
          best = TightPrerequisites(proof, drives, ties, groups, off, deadline,
                                    &impossible);
          if (best || !impossible) return best;
        }
        const auto joined =
            JoinPrerequisiteGroups(proof, drives, &groups, stronger, deadline);
        if (joined > stronger) {
          best = TightPrerequisites(proof, drives, ties, groups, off, deadline,
                                    &impossible);
          if (best || !impossible) return best;
        }
        return OverlappingPrerequisites(proof, drives, ties, joined, deadline);
      }
      const auto candidate = proof.get_model();
      auto same = context_.bool_val(true);
      for (const auto& [id, drive] : drives) {
        if (!candidate.eval(drive, true).is_true()) continue;
        const auto& load = choices.at(id).bits;
        same = same && drive && load == candidate.eval(load, true);
      }
      auto different = !same;
      if (std::chrono::steady_clock::now() < deadline &&
          proof.check(1, &different) == z3::unsat) {
        return candidate;
      }
      break;
    }
    return std::nullopt;
  }

  std::optional<std::map<size_t, std::string>> SparseCover(
      const std::set<size_t>& required, const std::set<size_t>& visible,
      const std::map<size_t, std::string>& held,
      const std::map<size_t, std::string>& desired) {
    if (required.size() > 64 || control_masks_.size() < 32 ||
        control_masks_.size() > 4096 || !clients_.empty() ||
        !state_.DataRegisters().order.empty()) {
      return {};
    }
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
    for (const auto& [id, mask] : control_masks_) {
      if (mask != "1" || !visible.count(id) || state_.Value(id) != "0" ||
          fill_.at(id) != "0") {
        return {};
      }
    }

    // Every way into a hidden target must be a currently blocked mux
    // edge. At least one control in the union of those edges must change.
    std::map<size_t, std::set<size_t>> alternatives;
    for (size_t id : required) {
      if (!visible.count(id)) alternatives.try_emplace(id);
    }
    if (alternatives.empty()) return {};
    size_t budget = 65536;
    std::set<size_t> participants;
    for (const auto& vertex : graph_) {
      for (const auto& edge : vertex.edges) {
        auto row = alternatives.find(graph_[edge.next].bit.node);
        if (row == alternatives.end()) continue;
        if (edge.choice == kMissing || vertex.bit.node == kMissing ||
            std::chrono::steady_clock::now() >= deadline) {
          return {};
        }
        const auto& mux = netlist_.nodes[vertex.bit.node];
        if (mux.kind != "ScanMux" || Match(state_, mux, edge.choice)) return {};
        const auto& selectors = mux.inputs.at("SelectedBy");
        if (selectors.size() > budget) return {};
        std::map<size_t, std::string> controls;
        std::set<Key> seen;
        CollectControls(selectors, controls, nullptr, seen, nullptr, false,
                        &budget);
        for (const auto& [id, mask] : controls) {
          if (!control_masks_.count(id)) return {};
          if (held.count(id)) {
            if (held.at(id) != "0" || desired.at(id) != "0") return {};
            continue;
          }
          row->second.insert(id);
          participants.insert(id);
          if (row->second.size() > 8 || participants.size() > 64) return {};
        }
      }
    }

    std::vector<size_t> ids(participants.begin(), participants.end());
    std::sort(ids.begin(), ids.end(), [&](size_t a, size_t b) {
      return netlist_.nodes[a].name > netlist_.nodes[b].name;
    });
    std::vector<uint64_t> rows;
    for (const auto& [target, controls] : alternatives) {
      if (controls.empty()) return {};
      uint64_t row = 0;
      for (size_t i = 0; i < ids.size(); ++i) {
        if (controls.count(ids[i])) row |= uint64_t{1} << i;
      }
      rows.push_back(row);
    }
    const auto picked = MinimumSparseCover(rows, ids.size(), deadline);
    if (!picked) return {};

    // Dependencies are necessary, but changing a single input of an
    // AND may not open the path. Check all targets together before replay.
    NetworkState preview(state_);
    std::map<size_t, std::string> result;
    for (size_t i = 0; i < ids.size(); ++i) {
      if (!(*picked & (uint64_t{1} << i))) continue;
      const auto id = ids[i];
      preview.SetRegister(id, state_.Value(id, true), "1");
      result.emplace(id, "1");
    }
    const auto path = ActivePath(preview);
    if (!path || !std::includes(path->begin(), path->end(), required.begin(),
                                required.end())) {
      return {};
    }
    return result;
  }

  static unsigned RemainingScanTime(
      std::chrono::steady_clock::time_point start) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        start + std::chrono::seconds(15) - std::chrono::steady_clock::now());
    if (left.count() <= 0)
      throw ScheduleLimit(
          "scan scheduling resource limit; reachability not proved");
    return static_cast<unsigned>(std::min<int64_t>(left.count(), 2000));
  }

  std::optional<std::vector<ScanStep>> TryGreedy(
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& goals,
      const std::set<size_t>& required, bool together,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved,
      bool explicit_writes, bool events, bool prepare_only = false,
      std::chrono::steady_clock::time_point start =
          std::chrono::steady_clock::now()) {
    // shortcut: multi-TAP planning stays joint until greedy has a multi-path
    // proof.
    if (netlist_.taps.size() > 1) return std::nullopt;
    NetworkState current(state_);
    if (tap_) current.SetTapOutput(tap_->ir_select, '0');
    const auto visible = ActivePath(current);
    const bool independent =
        visible && !events && !tap_ && !client_controls_ &&
        shared_input_paths_.empty() &&
        std::all_of(preserved.begin(), preserved.end(),
                    [&](const auto& hold) {
                      return netlist_.nodes.at(hold.first).kind ==
                             "ScanRegister";
                    }) &&
        std::all_of(reset_order_.begin(), reset_order_.end(), [&](size_t id) {
          const auto& node = netlist_.nodes[id];
          return node.kind == "ScanRegister" &&
                 (!node.reset || (node.reset->node == kMissing &&
                                  current.Read(*node.reset) == '0'));
        });
    if (visible &&
        std::all_of(required.begin(), required.end(), [&](size_t id) {
          const auto& node = netlist_.nodes[id];
          return visible->count(id) &&
                 (!node.reset || current.Read(*node.reset) == '0');
        })) {
      // Already expanded patterns need no prerequisite configuration solve.
      if (prepare_only) return std::vector<ScanStep>{};
      // With a single scan path and independent register holds, changing
      // another selector can only increase the cost of this final update.
      // A held output or a derived reset could couple multiple selectors.
      if (independent) {
        std::map<size_t, std::string> fixed;
        KeepVisibleSelectors(*visible, &fixed);
        for (const auto& [id, goal] : goals) fixed.erase(id);
        if (!fixed.empty()) {
          try {
            return Solve(operations, together, 1, fixed, false, preserved,
                         explicit_writes, events, std::nullopt, false, {},
                         nullptr, false, start);
          } catch (const ScheduleLimit&) {
            // Retry without assumptions about the controls.
          }
        }
      }
      try {
        return Solve(operations, together, 1, {}, false, preserved,
                     explicit_writes, events, std::nullopt, false, {}, nullptr,
                     false, start);
      } catch (const ScheduleLimit&) {
        // A visible target can still need other state/control preparation.
      }
    }
    const auto replay = [&](const auto& configuration) {
      return ReplayPrerequisites(configuration, operations, goals, required,
                                 together, preserved, explicit_writes, events,
                                 prepare_only, start);
    };
    if (independent && !prepare_only && RemainingScanTime(start) >= 400) {
      try {
        if (auto cover =
                SparseCover(required, *visible, preserved, desired_preserved)) {
          if (auto steps = replay(*cover)) return steps;
        }
      } catch (const std::runtime_error&) {
        // Discard the trial and retain the general planner's diagnostics.
      }
    }
    RemainingScanTime(start);
    z3::optimize solver(context_);
    Values assignments, choices;
    std::map<size_t, z3::expr> drives;
    std::vector<z3::expr> ties;
    auto count = context_.int_val(0);
    size_t bits = 0;
    for (const auto& [name, id] : netlist_.node_ids) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister") {
        if (node.model == ModelKind::kRegister || state_.IsDriven(id)) {
          assignments.emplace(
              id, SymbolicValue::Literal(context_, state_.Value(id)));
        }
        continue;
      }
      const auto previous = SymbolicValue::Literal(context_, state_.Value(id));
      const auto mask = control_masks_.find(id);
      if (mask == control_masks_.end()) {
        assignments.emplace(id, previous);
        continue;
      }
      bits += node.Width();
      if (bits > 4096) return std::nullopt;
      const auto drive =
          context_.bool_const(("prerequisite_write_" + name).c_str());
      const auto load = context_.bv_const(
          ("prerequisite_value_" + name).c_str(), node.Width());
      const auto allowed = SymbolicValue::Literal(context_, mask->second);
      const auto fill = SymbolicValue::Literal(context_, fill_.at(id));
      if (preserved.count(id)) {
        const auto held = SymbolicValue::Literal(context_, preserved.at(id));
        const auto desired =
            SymbolicValue::Literal(context_, desired_preserved.at(id));
        solver.add((load & held.known) == held.bits ||
                   (load & desired.known) == desired.bits);
      } else {
        solver.add((load & ~allowed.bits) == (fill.bits & ~allowed.bits));
      }
      SymbolicValue value{load, ~context_.bv_val(0, node.Width())};
      assignments.emplace(id, Choose(drive, value, previous));
      choices.emplace(id, value);
      drives.emplace(id, drive);
      count = count + z3::ite(drive, context_.int_val(1), context_.int_val(0));
      ties.push_back(load ^ fill.bits);
    }
    if (tap_) {
      assignments.insert_or_assign(tap_->ir_select,
                                   SymbolicValue::Literal(context_, "0"));
    }
    Frame frame;
    SelectClients(frame, 0);
    if (client_controls_) {
      assignments = EventPins(assignments, frame, "capture");
    }
    // Qualified raw preparation has only immutable inactive root resets.
    if (!prepare_only) SettleResets(&assignments, nullptr, nullptr, &solver);
    SymbolicNetwork values(netlist_, context_, assignments, global_resets_);
    SelectScan(solver, values, 0, frame);
    for (size_t id : required) {
      if (!frame.active.count(id)) return std::nullopt;
      solver.add(frame.active.at(id));
      const auto& node = netlist_.nodes[id];
      if (node.reset) solver.add(Known(values.Read(*node.reset), false));
    }
    for (const auto& [id, drive] : drives) {
      const auto& node = netlist_.nodes[id];
      if (node.reset) {
        solver.add(z3::implies(drive, Known(values.Read(*node.reset), false)));
      }
    }
    std::optional<z3::model> model;
    // The optional proof reserves 400 ms plus a final 100 ms check.
    if (RemainingScanTime(start) >= 500)
      model = ForcedPrerequisites(solver, drives, choices, ties);
    if (!model) {
      solver.minimize(count);
      MinimizeBits(&solver, ties);
      z3::params parameters(context_);
      parameters.set("timeout", RemainingScanTime(start));
      solver.set(parameters);
      if (solver.check() != z3::sat) return std::nullopt;
      model = solver.get_model();
    }
    std::map<size_t, std::string> configuration;
    for (const auto& [id, drive] : drives) {
      if (model->eval(drive, true).is_true()) {
        configuration.emplace(id, Decode(*model, choices.at(id)));
      }
    }

    return replay(configuration);
  }

  std::optional<std::vector<ScanStep>> ReplayPrerequisites(
      const std::map<size_t, std::string>& configuration,
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& goals,
      const std::set<size_t>& required, bool together,
      const std::map<size_t, std::string>& preserved, bool explicit_writes,
      bool events, bool prepare_only,
      std::chrono::steady_clock::time_point start) {
    // Speculative scans never change live hardware or controlling fill state.
    Impl trial(prepare_only ? source_ : netlist_,
               prepare_only ? opaque_model_ : nullptr);
    trial.stil_ = stil_;
    trial.state_.Restore(state_);
    trial.fill_ = fill_;
    if (prepare_only) trial.opaque_queues_ = opaque_queues_;
    trial.global_resets_ = global_resets_;
    trial.tap_ready_ = tap_ready_;
    if (execution_) {
      trial.execution_ = std::make_unique<TapExecution>(*execution_);
    }
    std::vector<ScanStep> steps;
    auto held = preserved;
    const bool direct =
        tap_ && !tap_->inserted_controller && events && !prepare_only;
    if (direct && configuration.count(tap_->instruction_register)) {
      RemainingScanTime(start);
      const auto ir = tap_->instruction_register;
      const auto& code = configuration.at(ir);
      if (trial.state_.Value(ir) != code) {
        auto setup = trial.TryNativeTapScan(
            {{ir, code}}, {{ir, tap_->bsdl.capture}}, {ir}, false, held, held);
        if (setup) steps = std::move(*setup);
      }
    }
    size_t previous_pending = configuration.size() + 1;
    for (size_t batch = 0; batch <= configuration.size(); ++batch) {
      RemainingScanTime(start);
      NetworkState preview(trial.state_);
      if (tap_) {
        preview.SetTapOutput(tap_->ir_select, '0');
        const auto ir = configuration.find(tap_->instruction_register);
        if (ir != configuration.end()) {
          preview.SetRegister(ir->first, preview.Value(ir->first, true),
                              ir->second);
        }
      }
      const auto active = ActivePath(preview);
      if (!active) return std::nullopt;
      const auto writable = [&](size_t id) {
        const auto& node = netlist_.nodes[id];
        return active->count(id) &&
               (!node.reset || preview.Read(*node.reset) == '0');
      };
      const bool ready =
          std::all_of(required.begin(), required.end(), writable);
      if (ready && prepare_only) {
        state_.Restore(trial.state_);
        fill_ = std::move(trial.fill_);
        opaque_queues_ = std::move(trial.opaque_queues_);
        execution_ = std::move(trial.execution_);
        return steps;
      }
      auto fixed = configuration;
      // The prerequisite solve already chose the controls that must move.
      // Keep the other visible selectors at their known fill during replay.
      if (!events && !tap_ && !prepare_only) {
        trial.KeepVisibleSelectors(*active, &fixed);
      }
      std::vector<Operation> next;
      size_t pending = 0;
      std::map<size_t, std::string> loads;
      std::set<size_t> wanted;
      if (ready) {
        if (direct) {
          loads = goals;
          wanted = required;
        }
        next = operations;
        // Explicit final writes may close selectors after the target update.
        for (const auto& [id, goal] : goals) {
          fixed.erase(id);
          // Freeze slice/X fill from before prerequisites, retaining the
          // original operations above for their AccessTogether obligations.
          next.push_back({"iWrite",
                          {netlist_.nodes[id].name, "0b" + goal},
                          operations.front().origin,
                          {}});
        }
      } else {
        for (const auto& [id, desired] : configuration) {
          if (instruction_registers_.count(id)) continue;
          const auto& mask = control_masks_.at(id);
          const auto actual = trial.state_.Value(id);
          auto load = trial.fill_.at(id);
          bool satisfied = true;
          for (size_t bit = 0; bit < mask.size(); ++bit) {
            if (mask[bit] == '1') {
              satisfied = satisfied && actual[bit] == desired[bit];
              load[bit] = desired[bit];
            }
          }
          if (preserved.count(id)) {
            const auto& mask = preserved.at(id);
            for (size_t bit = 0; bit < mask.size(); ++bit) {
              if (mask[bit] != 'x') load[bit] = desired[bit];
            }
          }
          if (satisfied && !prepare_only) continue;
          if (!satisfied) ++pending;
          if (writable(id)) {
            if (direct) {
              loads.emplace(id, load);
              wanted.insert(id);
            }
            const auto& node = netlist_.nodes[id];
            next.push_back(
                {"iWrite", {node.name, "0b" + load}, node.origin, {}});
          }
        }
        if (next.empty() || pending >= previous_pending) return std::nullopt;
        previous_pending = pending;
      }
      try {
        if (prepare_only) trial.InvalidateRawRoute();
        std::optional<std::vector<ScanStep>> native;
        if (direct) {
          for (const auto& [id, bits] : fixed) {
            if (active->count(id)) loads.emplace(id, bits);
          }
          const auto desired = ready
                                   ? trial.DesiredPreserved(
                                         held, {}, explicit_writes, operations)
                                   : held;
          native = trial.TryNativeTapScan(loads, {}, wanted, ready && together,
                                          held, desired);
        }
        auto scans =
            native ? std::move(*native)
            : prepare_only
                ? trial.Apply(next, false, held, false, std::nullopt, false, {},
                              true, false, start)
                : trial.Solve(next, ready && together, tap_ ? 2 : 1, fixed,
                              false, held, explicit_writes, events,
                              std::nullopt, false, {}, nullptr, false, start);
        if (prepare_only) trial.InvalidateRawRoute();
        for (auto& [id, value] : held) {
          value = Masked(trial.state_.Value(id), value);
        }
        steps.insert(steps.end(), std::make_move_iterator(scans.begin()),
                     std::make_move_iterator(scans.end()));
      } catch (const ScheduleLimit&) {
        return std::nullopt;
      }
      if (ready) {
        state_.Restore(trial.state_);
        fill_ = std::move(trial.fill_);
        execution_ = std::move(trial.execution_);
        return steps;
      }
    }
    return std::nullopt;
  }
  using Events = std::map<std::string, std::map<size_t, z3::expr>>;
  std::map<size_t, std::string> ClientPins(
      const std::string& phase, bool before = false,
      const std::map<Key, char>& selections = {}) const {
    std::map<size_t, std::string> pins;
    for (const auto& [id, role] : client_pins_) {
      bool active = role == "select" || role == phase ||
                    (role == "clock" && phase != "update" && phase != "idle");
      if (before && role == "clock") active = !active;
      auto bits = state_.Value(id);
      for (size_t offset : client_pin_bits_.at(id)) {
        const auto& node = netlist_.nodes.at(id);
        const int64_t index = node.left + (node.left <= node.right ? 1 : -1) *
                                              static_cast<int64_t>(offset);
        const auto selected = selections.find({id, index});
        bits[offset] =
            selected == selections.end()
                ? (active ? '1' : '0')
                : (role == "shift" && phase != "shift" ? '0'
                                                       : selected->second);
      }
      pins.emplace(id, std::move(bits));
    }
    return pins;
  }
  Values EventPins(const Values& state, const Frame& frame,
                   const std::string& phase) {
    auto pins = state;
    if (!tap_) {
      for (const auto& [id, bits] : ClientPins(phase)) {
        auto value = SymbolicValue::Literal(context_, bits);
        if (frame.parallel) {
          const auto old = state.find(id);
          value = Choose(!*frame.parallel, value,
                         old == state.end() ? SymbolicValue::Literal(
                                                  context_, state_.Value(id))
                                            : old->second);
        }
        pins.insert_or_assign(id, std::move(value));
      }
      ClientSelections(&pins, frame, phase);
      return pins;
    }
    for (const auto& [name, tap] : netlist_.taps) {
      const auto ir =
          Known(frame.instructions.at(tap.instruction_register), true);
      for (const auto& [role, id] : tap.controls) {
        pins.insert_or_assign(
            id, BooleanValue(!ir && context_.bool_val(role == phase)));
      }
    }
    for (size_t id : tap_clocks_) {
      pins.insert_or_assign(
          id, SymbolicValue::Literal(context_, phase == "update" ? "0" : "1"));
    }
    return pins;
  }
  Events ControlEvents(z3::optimize& solver, const Values& state,
                       const Frame& frame, bool shadows) {
    Events result;
    const auto scan =
        frame.parallel ? !*frame.parallel : context_.bool_val(true);
    const auto& bindings =
        tap_ ? execution_->RegisterInterfaces() : register_ports_;
    for (const std::string phase : {"capture", "shift", "update", "idle"}) {
      auto pins = EventPins(state, frame, phase);
      SymbolicNetwork after(netlist_, context_, pins, global_resets_);
      if (tap_) {
        for (size_t id : tap_clocks_) {
          pins.insert_or_assign(
              id,
              SymbolicValue::Literal(context_, phase == "update" ? "1" : "0"));
        }
      } else {
        for (const auto& [id, bits] : ClientPins(phase, true)) {
          pins.insert_or_assign(id, SymbolicValue::Literal(context_, bits));
        }
      }
      if (!tap_) ClientSelections(&pins, frame, phase);
      SymbolicNetwork before(netlist_, context_, pins, global_resets_);
      for (size_t id : registers_) {
        if (instruction_registers_.count(id)) continue;
        const auto owner = register_taps_.find(id);
        const auto ir = tap_ && owner != register_taps_.end()
                            ? Known(frame.instructions.at(owner->second), true)
                            : context_.bool_val(false);
        const auto active = frame.active.count(id) ? frame.active.at(id)
                                                   : context_.bool_val(false);
        const auto entry = bindings.find(id);
        std::vector<TapExecution::InterfacePorts> defaults;
        if (entry == bindings.end()) {
          defaults.emplace_back();
        }
        const auto& interfaces =
            entry == bindings.end() ? defaults : entry->second;
        for (const auto& [kind, role] :
             std::map<std::string, std::string>{{"CaptureEnPort", "capture"},
                                                {"ShiftEnPort", "shift"},
                                                {"UpdateEnPort", "update"}}) {
          // Tessent's inserted BYPASS has capture and shift storage only.
          if (role == "update" && inserted_bypass_registers_.count(id)) {
            if (phase == role) {
              result[role].emplace(id, context_.bool_val(false));
            }
            continue;
          }
          auto effective = SymbolicValue::Literal(context_, "0");
          for (const auto& ports : interfaces) {
            const auto control = [&](const std::string& type,
                                     const z3::expr& fallback) {
              const auto found = ports.find(type);
              if (found == ports.end()) return BooleanValue(fallback);
              auto enabled = SymbolicValue::Literal(context_, "1");
              for (const auto& [port, index] : found->second) {
                const auto value =
                    !netlist_.nodes[port].inputs.count("Source") &&
                            !state_.IsDriven(port) && !client_pins_.count(port)
                        ? BooleanValue(fallback)
                        : after.Read({port, index});
                enabled = And(enabled, value);
              }
              return enabled;
            };
            auto enabled = control("SelectPort", active);
            const auto clocks = ports.find("TCKPort");
            if (clocks != ports.end()) {
              for (const auto& [port, index] : clocks->second) {
                const auto prior = before.Read({port, index});
                const auto next = after.Read({port, index});
                const bool falling =
                    phase == "update" || (!tap_ && phase == "idle");
                const auto edge =
                    Known(prior, falling) && Known(next, !falling);
                const auto reverse =
                    Known(prior, !falling) && Known(next, falling);
                solver.add(z3::implies(scan, !reverse));
                const auto absent =
                    Known(prior, !falling) || Known(next, falling);
                const SymbolicValue clocked{BooleanValue(edge).bits,
                                            BooleanValue(edge || absent).bits};
                enabled = And(enabled, clocked);
              }
            }
            effective =
                Or(effective,
                   And(enabled,
                       control(kind, !ir && context_.bool_val(role == phase))));
          }
          solver.add(
              z3::implies(scan, effective.known == context_.bv_val(1, 1)));
          const auto enabled = scan && Known(effective, true);
          if (!shadows || phase != role) {
            solver.add(z3::implies(
                scan, enabled ==
                          (active && !ir && context_.bool_val(role == phase))));
          }
          if (phase == role) {
            result[role].emplace(id, enabled);
            if (shadows && role != "capture" &&
                !(role == "update" && overrides_.no_update.count(id))) {
              solver.add(z3::implies(active && !ir, enabled));
            }
          }
        }
      }
    }
    if (shadows && tap_) {
      for (const std::string role : {"capture", "shift", "update"}) {
        for (const auto& [id, tap] : instruction_registers_) {
          result[role].emplace(id,
                               scan && Known(frame.instructions.at(id), true));
        }
      }
    }
    return result;
  }
  z3::expr BindShift(z3::optimize& solver, const z3::expr& value) {
    z3::expr snapshot(context_,
                      Z3_mk_fresh_const(context_, "shift", value.get_sort()));
    solver.add(snapshot == value);
    return snapshot;
  }

  // Keep the next frame from expanding all preceding shift histories.
  // Search and proof both retain the defining equalities.
  void BindLookaheadState(z3::optimize& solver, Values& next, Values& shifts,
                          Values& fills) {
    auto bind = [&](SymbolicValue& value) {
      value = {BindShift(solver, value.bits), BindShift(solver, value.known)};
    };
    for (size_t id : registers_) {
      bind(next.at(id));
      bind(shifts.at(id));
      bind(fills.at(id));
    }
  }

  Events ConstrainScanControls(z3::optimize& solver, const Values& state,
                               Frame& frame, size_t time, bool events) {
    Events result;
    if (tap_ || client_controls_) {
      result = ControlEvents(solver, state, frame, events);
    }
    // Keep route and event formulas out of the per-tick shift expressions.
    // The defining equalities are present in both search and proof.
    if (!shift_lengths_.empty()) {
      frame.clocks = BindShift(solver, *frame.clocks);
      for (auto& [key, input] : frame.inputs) {
        input.first = BindShift(solver, input.first);
        input.second = BindShift(solver, input.second);
      }
      for (auto& [role, enables] : result) {
        for (auto& [id, enable] : enables) enable = BindShift(solver, enable);
      }
    }
    if (!client_controls_) return result;
    for (const std::string phase : {"shift", "update"}) {
      const auto pins = EventPins(state, frame, phase);
      SymbolicNetwork during(netlist_, context_, pins, global_resets_);
      Frame selected;
      selected.parallel = frame.parallel;
      selected.clients = frame.clients;
      selected.client_group = frame.client_group;
      SelectScan(solver, during, time, selected);
      for (const auto& [id, active] : frame.active) {
        solver.add(active == selected.active.at(id));
      }
    }
    return result;
  }
  z3::expr CaptureReady(const Events& events, size_t id) {
    if ((tap_ || client_controls_) && !instruction_registers_.count(id) &&
        netlist_.nodes[id].inputs.count("CaptureSource")) {
      return events.at("capture").at(id);
    }
    return context_.bool_val(true);
  }
  void ConstrainPrimaryEndStates(z3::optimize& solver, SymbolicNetwork& state,
                                 const z3::expr& emitted,
                                 const z3::expr& event) {
    for (const auto& [id, defaults] : end_states_) {
      if (!PrimaryInput(netlist_.nodes[id])) continue;
      const auto value = state.Value(id);
      const auto fallback = SymbolicValue::Literal(context_, defaults);
      // Unknown primary values cannot be emitted as temporary overrides.
      solver.add(z3::implies(emitted,
                             (value.known & fallback.known) == fallback.known &&
                                 (event || Matches(value, fallback))));
    }
  }
  void ConstrainEndStateFrames(z3::optimize& solver, const Frame& frame,
                               const Values& state, SymbolicNetwork& before,
                               const z3::expr& event) {
    auto emitted = event;
    for (const auto& comparison : frame.comparisons) {
      emitted = emitted || comparison.selected;
    }
    SymbolicNetwork serialized(netlist_, context_, state, global_resets_);
    ConstrainPrimaryEndStates(solver, serialized, emitted, event);
    for (const auto& [id, defaults] : end_states_) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister") continue;
      const auto value = serialized.Value(id);
      const auto fallback = SymbolicValue::Literal(context_, defaults);
      const auto overridden = !Matches(value, fallback);
      auto represented = frame.active.count(id) ? frame.active.at(id)
                                                : context_.bool_val(false);
      represented = represented && Matches(value, frame.loads.at(id));
      if (node.reset) {
        represented = represented && Known(before.Read(*node.reset), false) &&
                      Known(serialized.Read(*node.reset), false);
      }
      // Each emitted apply must explicitly retain a temporary override.
      solver.add(z3::implies(emitted && overridden, represented));
    }
  }
  z3::expr ScanEventsDiffer(const Frame& frame, const Events& events) {
    auto differs = context_.bool_val(false);
    for (size_t id : registers_) {
      const auto active = frame.active.count(id) ? frame.active.at(id)
                                                 : context_.bool_val(false);
      for (const std::string role : {"capture", "shift", "update"}) {
        const auto expected =
            role == "update" && inserted_bypass_registers_.count(id)
                ? context_.bool_val(false)
                : active;
        differs = differs || events.at(role).at(id) != expected;
      }
    }
    return differs;
  }

  bool NeedsScanEvents(const std::set<size_t>& client_group = {}) {
    Values state;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      const auto& node = netlist_.nodes[id];
      if (node.model == ModelKind::kRegister || PrimaryInput(node)) {
        state.emplace(
            id, SymbolicValue{
                    context_.bv_const(("event_probe_" + node.name).c_str(),
                                      node.Width()),
                    ~context_.bv_val(0, node.Width())});
      } else if (state_.IsDriven(id)) {
        state.emplace(id, SymbolicValue::Literal(context_, state_.Value(id)));
      }
    }
    const auto ir = context_.bv_const("event_probe_ir", 1);
    z3::optimize solver(context_);
    constexpr unsigned kEventTimeoutMs = 250;
    z3::params parameters(context_);
    parameters.set("timeout", kEventTimeoutMs);
    Frame frame;
    frame.client_group = client_group;
    SelectClients(frame, 0);
    if (tap_) {
      for (const auto& [id, tap] : instruction_registers_) {
        state.insert_or_assign(tap->ir_select,
                               SymbolicValue{ir, context_.bv_val(1, 1)});
        frame.instructions.emplace(id,
                                   SymbolicValue{ir, context_.bv_val(1, 1)});
      }
    } else {
      state = EventPins(state, frame, "capture");
      SettleResets(&state, nullptr, nullptr, &solver);
    }
    SymbolicNetwork values(netlist_, context_, state, global_resets_);
    SelectScan(solver, values, 0, frame);
    const auto events = ControlEvents(solver, state, frame, true);
    auto differs = ScanEventsDiffer(frame, events);
    if (netlist_.taps.size() > 1 && parallel_chains_ && clients_.empty() &&
        client_group.empty() && !frame.parallel) {
      // SelectScan requires every root here. Dropping the other constraints
      // can expose extra mismatches, so only unsat proves equivalence.
      z3::expr_vector roots(context_), selected(context_);
      for (const auto& root : frame.selected) {
        roots.push_back(root);
        selected.push_back(context_.bool_val(true));
      }
      z3::optimize probe(context_);
      probe.set(parameters);
      probe.add(differs.substitute(roots, selected).simplify());
      const auto start = std::chrono::steady_clock::now();
      if (probe.check() == z3::unsat) return false;
      const auto elapsed =
          std::chrono::duration_cast<std::chrono::milliseconds>(
              std::chrono::steady_clock::now() - start);
      if (elapsed.count() >= kEventTimeoutMs) return true;
      parameters.set("timeout",
                     kEventTimeoutMs - static_cast<unsigned>(elapsed.count()));
    }
    solver.set(parameters);
    solver.add(differs);
    // An unproved fast-path equivalence must use the concrete event model.
    return solver.check() != z3::unsat;
  }
  // Collect the input depth of each protected register in the same pass
  // that bounds the ordinary event model, including hidden mux arms.
  size_t MaximumScanLength(std::map<size_t, size_t>* depths = nullptr) const {
    std::vector<size_t> lengths(graph_.size());
    for (size_t id : order_) {
      for (const auto& edge : graph_[id].edges) {
        lengths[id] = std::max(lengths[id], lengths[edge.next]);
      }
      const auto reg = graph_[id].bit.node;
      if (reg != kMissing && netlist_.nodes[reg].kind == "ScanRegister") {
        lengths[id] += netlist_.nodes[reg].Width();
        if (depths) {
          auto found = depths->find(reg);
          if (found != depths->end())
            found->second = std::max(found->second, lengths[id]);
        }
      }
    }
    size_t maximum = 0;
    for (size_t root : roots_) maximum = std::max(maximum, lengths[root]);
    return maximum;
  }
  // Project each cared position onto either a captured bit or an input
  // tick. This only nominates lengths. ScanEvents checks actual enables,
  // routing and update effects, including clocked but unobserved branches.
  std::vector<size_t> CandidateLengths(
      const std::map<size_t, size_t>& depths,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& goals) {
    if (depths.empty()) return {};
    struct Projection {
      Key pin;
      size_t offset;
      std::string capture, wanted;
    };
    std::vector<Projection> paths;
    NetworkState snapshot(state_);
    for (const auto& [ir, owner] : instruction_registers_)
      snapshot.SetTapOutput(owner->ir_select, '0');
    size_t minimum = 1, maximum = 0, work = 0;
    const auto project = [&](size_t id, const std::string& bits) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister") return true;
      work += graph_.size();
      if (work > 1048576) return false;
      const auto path =
          TraceSerialPath(snapshot, ids_.at({id, node.right}), false);
      work += path.width;
      if (work > 1048576 || path.width < bits.size()) return false;
      Projection p{{path.input.node, path.input.index},
                   path.width - bits.size(),
                   {},
                   InvertBits(bits, path.inverted)};
      for (auto it = path.registers.rbegin(); it != path.registers.rend();
           ++it) {
        const auto& reg = netlist_.nodes[it->first];
        const auto source = reg.inputs.find("CaptureSource");
        if (source == reg.inputs.end()) {
          p.capture.append(reg.Width(), 'x');
        } else {
          p.capture += InvertBits(snapshot.ReadBits(source->second),
                                  it->second != path.inverted);
        }
      }
      maximum = std::max(maximum, path.width);
      paths.push_back(std::move(p));
      return true;
    };
    try {
      for (auto root : roots_)
        minimum =
            std::max(minimum, TraceSerialPath(snapshot, root, false).width);
      for (const auto& [id, depth] : depths)
        if (depth && !project(id, preserved.at(id))) return {};
      for (const auto& [id, bits] : goals)
        if (!project(id, bits)) return {};
    } catch (const std::runtime_error&) {
      // A disconnected or unknown pre-scan route still has the event solver.
      return {};
    }
    // A dormant child can make the structural depth larger than every
    // active projection. Include the full active path before that fallback.
    for (size_t length = minimum; length <= maximum; ++length) {
      std::map<Key, std::string> inputs;
      bool valid = true;
      for (const auto& p : paths) {
        work += length + p.wanted.size();
        if (work > 1048576) return {};
        auto& input = inputs.try_emplace(p.pin, length, 'x').first->second;
        for (size_t bit = 0; bit < p.wanted.size(); ++bit) {
          const char value = p.wanted[bit];
          if (value == 'x') continue;
          const size_t pos = p.offset + bit;
          if (pos >= length) {
            valid = p.capture[pos - length] == value;
          } else {
            auto& drive = input[length - 1 - pos];
            valid = drive == 'x' || drive == value;
            drive = value;
          }
          if (!valid) break;
        }
        if (!valid) break;
      }
      if (valid) return {length};
    }
    return {};
  }

  Values SerialPins(const Values& state, const Frame& frame, size_t time,
                    size_t tick) {
    auto pins = EventPins(state, frame, "shift");
    SymbolicNetwork before(netlist_, context_, pins, global_resets_);
    for (const auto& [key, path] : frame.inputs) {
      const auto& [active, length] = path;
      const auto& node = netlist_.nodes[key.first];
      const auto name = "serial_" + std::to_string(time) + "_" +
                        std::to_string(tick) + "_" + node.name + "_" +
                        std::to_string(key.second);
      const auto cycle = ShiftTick(tick);
      const auto incoming =
          frame.extended_inputs.empty()
              ? Choose(
                    cycle < *frame.clocks - length,
                    SymbolicValue::Literal(context_, "0"),
                    {context_.bv_const(name.c_str(), 1), context_.bv_val(1, 1)})
              : SymbolicValue{
                    frame.extended_inputs.at(key).bits.extract(tick, tick),
                    context_.bv_val(1, 1)};
      const auto value = Choose(active && cycle < *frame.clocks, incoming,
                                before.Read({key.first, key.second}));
      auto found = pins.find(key.first);
      if (found == pins.end()) {
        found = pins.emplace(key.first, before.Value(key.first)).first;
      }
      const auto width = static_cast<unsigned>(node.Width());
      const auto shift =
          context_.bv_val(width - 1 - Offset(node, key.second), width);
      const auto mask = z3::shl(context_.bv_val(1, width), shift);
      found->second = {(found->second.bits & ~mask) |
                           z3::shl(z3::zext(value.bits, width - 1), shift),
                       (found->second.known & ~mask) |
                           z3::shl(z3::zext(value.known, width - 1), shift)};
    }
    return pins;
  }
  // Check the actual independent IR/DR choices, including unrequested peers.
  // A common-mode probe cannot rule out cross-lane enables in a mixed scan.
  bool CanLoadTapFrame(const z3::optimize& solver, const Frame& frame,
                       const Events& events, SymbolicNetwork& before) {
    if (shared_tap_input_ || feedback_resets_ || !overrides_.pins.empty() ||
        !inserted_bypass_registers_.empty() ||
        frame.inputs.size() != netlist_.taps.size()) {
      return false;
    }
    for (size_t id : registers_) {
      const auto& reset = netlist_.nodes[id].reset;
      if (reset && !Known(before.Read(*reset), false).simplify().is_true()) {
        return false;
      }
    }
    z3::solver proof(context_);
    proof.set("timeout", 250u);
    proof.add(solver.assertions());
    proof.add(ScanEventsDiffer(frame, events));
    return proof.check() == z3::unsat;
  }

  Values ScanEvents(z3::optimize& solver, const Values& state,
                    const Frame& frame, Values* shifts, size_t time,
                    size_t maximum, const z3::expr& event, const Events& events,
                    bool single_tap_frame) {
    auto pins = EventPins(state, frame, "capture");
    SymbolicNetwork capture(netlist_, context_, pins, global_resets_, shifts);
    for (const auto& [key, path] : frame.inputs) {
      if (!pins.count(key.first)) {
        pins.emplace(key.first, capture.Value(key.first));
      }
    }
    Values captured;
    const auto clocks = *frame.clocks;
    for (size_t id : registers_) {
      const auto& node = netlist_.nodes[id];
      const auto found = node.inputs.find("CaptureSource");
      const auto value =
          instruction_registers_.count(id)
              ? SymbolicValue::Literal(
                    context_, instruction_registers_.at(id)->bsdl.capture)
          : found != node.inputs.end()
              ? capture.Bits(found->second)
              : SymbolicValue::Literal(context_,
                                       std::string(node.Width(), 'x'));
      captured.emplace(
          id, Choose(events.at("capture").at(id), value, shifts->at(id)));
    }
    *shifts = std::move(captured);
    if (feedback_resets_) SettleResets(&pins, nullptr, &event, &solver);
    const auto before_update = pins;
    SymbolicNetwork before(netlist_, context_, before_update, global_resets_);
    if (single_tap_frame && CanLoadTapFrame(solver, frame, events, before)) {
      // CheckIndependentChains guarantees disjoint storage and inputs. Each
      // lane takes its load on the last shifts, and no later frame needs the
      // discarded shift state. Concrete replay still clocks every bit.
      *shifts = frame.loads;
      maximum = 0;
    }
    // Early selector frames often shift only the IR width. Keep the full
    // history unless the frame constraints rule out every longer shift.
    if (single_tap_frame && !shift_lengths_.empty() &&
        next_capture_ == kMissing && maximum >= 64) {
      z3::solver proof(context_);
      proof.set("timeout", 100u);
      proof.add(solver.assertions());
      proof.add(clocks > ScanCount(16));
      if (proof.check() == z3::unsat) maximum = 16;
    }
    Values history, stopped;
    if (!shift_lengths_.empty() && maximum) stopped = *shifts;
    const auto initial = stopped;
    for (size_t tick = 0; tick < maximum; ++tick) {
      pins = SerialPins(pins, frame, time, tick);
      const auto shifting = ShiftTick(tick) < clocks;
      SymbolicNetwork values(netlist_, context_, pins, global_resets_, shifts);
      Values next;
      const bool can_stop = shift_lengths_.count(tick + 1);
      for (size_t id : registers_) {
        const auto& node = netlist_.nodes[id];
        const auto incoming =
            values.Read(node.inputs.at("ScanInSource").at(0), true);
        const auto& previous = shifts->at(id);
        if (!stopped.empty()) {
          const auto& start = initial.at(id);
          const auto& enabled = events.at("shift").at(id);
          const bool live = node.Width() == 1 || shift_producers_.count(id);
          auto shifted = incoming;
          if (node.Width() > 1) {
            auto [it, first] = history.try_emplace(id, incoming);
            auto& stream = it->second;
            if (!first) {
              stream = {z3::concat(incoming.bits, stream.bits),
                        z3::concat(incoming.known, stream.known)};
            }
            if (!live && !can_stop) {
              next.emplace(id, previous);
              continue;
            }
            const auto high = node.Width() + tick;
            shifted = {
                z3::concat(stream.bits, start.bits).extract(high, tick + 1),
                z3::concat(stream.known, start.known).extract(high, tick + 1)};
          }
          // Only the exact stop commits. Consumers see the preceding
          // tick, so later speculative shifts cannot affect that result.
          if (can_stop) {
            auto& result = stopped.at(id);
            result = Choose(clocks == ScanCount(tick + 1) && enabled, shifted,
                            result);
          }
          next.emplace(id, live ? Choose(enabled, shifted, start) : previous);
          continue;
        }
        const auto shifted =
            node.Width() == 1
                ? incoming
                : SymbolicValue{
                      z3::concat(incoming.bits,
                                 previous.bits.extract(node.Width() - 1, 1)),
                      z3::concat(incoming.known,
                                 previous.known.extract(node.Width() - 1, 1))};
        next.emplace(id, Choose(shifting && events.at("shift").at(id), shifted,
                                previous));
      }
      *shifts = std::move(next);
    }
    if (!stopped.empty()) *shifts = std::move(stopped);
    Values next = before_update;
    if (!tap_) {
      for (const auto& [key, path] : frame.inputs) {
        next.insert_or_assign(key.first, pins.at(key.first));
      }
    }
    for (size_t id : registers_) {
      const auto& node = netlist_.nodes[id];
      if (frame.active.count(id)) {
        const auto& load = frame.loads.at(id);
        solver.add(z3::implies(frame.active.at(id),
                               shifts->at(id).known == load.known &&
                                   shifts->at(id).bits == load.bits));
      }
      auto value = Choose(events.at("update").at(id), shifts->at(id),
                          before_update.at(id));
      if (node.reset) {
        value = ResetValue(before.Read(*node.reset),
                           SymbolicValue::Literal(
                               context_, node.constants.at("ResetValue").data),
                           value);
      }
      next.insert_or_assign(id, Choose(event, value, state.at(id)));
      // Shift storage becomes unspecified once UpdateEn has been removed.
      shifts->at(id) = Choose(
          events.at("update").at(id),
          SymbolicValue::Literal(context_, std::string(node.Width(), 'x')),
          shifts->at(id));
    }
    return next;
  }
  size_t EventWorkSize() const {
    size_t bits = netlist_.nodes.size();
    for (const auto& node : netlist_.nodes) {
      if (node.kind == "ScanRegister" ||
          (node.kind == "ScanInPort" && node.scope == 0)) {
        bits += node.Width();
      }
    }
    return bits;
  }
  std::pair<std::vector<size_t>, size_t> MixedPrimaryInputs(
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& end_goals,
      std::set<size_t> requested_pins) {
    std::vector<size_t> pins;
    size_t pin_bits = 0;
    for (const auto& [id, goal] : goals) {
      if (PrimaryInput(netlist_.nodes[id])) requested_pins.insert(id);
    }
    for (const auto& [id, bits] : end_goals) {
      if (PrimaryInput(netlist_.nodes[id]) && NeedsEndState({{id, bits}})) {
        requested_pins.insert(id);
      }
    }
    for (const auto& [name, id] : netlist_.node_ids) {
      if (!PrimaryInput(netlist_.nodes[id])) continue;
      if (tap_pins_.count(id)) {
        continue;
      }
      const auto control =
          control_seen_.lower_bound({id, std::numeric_limits<int64_t>::min()});
      if (!requested_pins.count(id) &&
          (control == control_seen_.end() || control->first != id)) {
        continue;
      }
      pins.push_back(id);
      pin_bits += netlist_.nodes[id].Width();
    }
    if (pins.size() > 256 || pin_bits > 4096) {
      throw std::runtime_error(
          "mixed-I/O primary-input resource limit exceeded");
    }
    return {std::move(pins), pin_bits};
  }

  std::map<size_t, std::set<size_t>> PortDrivers(
      const std::set<size_t>& ports) {
    std::map<size_t, std::set<size_t>> result;
    size_t remaining = 4 * 1024 * 1024;
    const auto& data = state_.DataRegisters();
    for (size_t id : ports) {
      const auto& port = netlist_.nodes[id];
      for (size_t offset = 0; offset < port.Width(); ++offset) {
        AddControl({id, port.left + (port.left <= port.right
                                         ? static_cast<int64_t>(offset)
                                         : -static_cast<int64_t>(offset))});
      }
      auto& drivers = result[id];
      std::vector<size_t> pending{id};
      std::set<size_t> visited;
      while (!pending.empty()) {
        const size_t current = pending.back();
        pending.pop_back();
        if (!remaining--) {
          throw std::runtime_error("port driver dependency resource limit");
        }
        if (current == kMissing || !visited.insert(current).second) continue;
        const auto& node = netlist_.nodes[current];
        if (node.model == ModelKind::kRegister || PrimaryInput(node)) {
          drivers.insert(current);
          const auto scans = data.scan_inputs.find(current);
          if (scans != data.scan_inputs.end()) {
            drivers.insert(scans->second.begin(), scans->second.end());
          }
          continue;
        }
        for (const auto& [name, refs] : node.inputs) {
          for (const auto& ref : refs) pending.push_back(ref.node);
        }
        for (const auto& choice : node.choices) {
          for (const auto& ref : choice.source) pending.push_back(ref.node);
        }
        for (const auto& source : node.one_hot_sources) {
          for (const auto& ref : source.bits) pending.push_back(ref.node);
          for (const auto& access : one_hot_.Resolve(source)) {
            AddControl(access.enable);
            pending.push_back(access.enable.node);
            if (access.signals) {
              for (const auto& ref : *access.signals) {
                AddControl(ref);
                pending.push_back(ref.node);
              }
            }
          }
        }
        for (const auto& term : node.logic) {
          for (const auto& ref : term.signals) pending.push_back(ref.node);
        }
      }
    }
    return result;
  }

  void ActivatePorts(const std::map<size_t, std::set<size_t>>& ports,
                     SymbolicNetwork& before, SymbolicNetwork& after,
                     const Values& state, size_t time, Frame* frame,
                     std::map<size_t, z3::expr>* touched) {
    std::map<size_t, std::unique_ptr<SymbolicNetwork>> alternatives;
    std::map<std::tuple<size_t, int64_t, bool>, z3::expr> cache;
    size_t remaining = 262144;
    std::function<z3::expr(BitReference, size_t, bool)> access;
    access = [&](BitReference bit, size_t depth, bool control) -> z3::expr {
      if (!remaining-- || depth > 256) {
        throw std::runtime_error("port activity dependency resource limit");
      }
      if (bit.node == kMissing) {
        return context_.bool_val(!control &&
                                 (bit.constant == '0' || bit.constant == '1'));
      }
      const auto key = std::make_tuple(bit.node, bit.index, control);
      const auto cached = cache.find(key);
      if (cached != cache.end()) return cached->second;
      const auto& node = netlist_.nodes[bit.node];
      const size_t offset = Offset(node, bit.index);
      auto active = context_.bool_val(false);
      if (node.model == ModelKind::kRegister || PrimaryInput(node)) {
        const auto event = frame->active.find(bit.node);
        if (event != frame->active.end()) active = event->second;
        if (node.reset) {
          active = active && Known(before.Read(*node.reset), false) &&
                   Known(after.Read(*node.reset), false);
        }
      } else if (node.inputs.count("Source")) {
        active =
            access(node.inputs.at("Source").at(offset), depth + 1, control);
      } else if (node.kind == "DataMux") {
        auto select = context_.bool_val(false);
        for (const auto& ref : node.inputs.at("SelectedBy")) {
          select = select || access(ref, depth + 1, true);
        }
        for (size_t choice = 0; choice < node.choices.size(); ++choice) {
          active = active ||
                   (DataReadGuardActive(after, {bit.node, choice}) &&
                    (select || access(node.choices[choice].source.at(offset),
                                      depth + 1, control)));
        }
      } else if (node.kind == "OneHotDataGroup") {
        auto select = context_.bool_val(false);
        for (const auto& source : node.one_hot_sources) {
          for (const auto& condition : one_hot_.Resolve(source)) {
            select = select || access(condition.enable, depth + 1, true);
            if (condition.signals) {
              for (const auto& ref : *condition.signals) {
                select = select || access(ref, depth + 1, true);
              }
            }
          }
        }
        for (size_t choice = 0; choice < node.one_hot_sources.size();
             ++choice) {
          active =
              active || (DataReadGuardActive(after, {bit.node, choice}) &&
                         (select || access(node.OneHotSourceBit(choice, offset),
                                           depth + 1, control)));
        }
      } else if (node.model == ModelKind::kLogic) {
        auto& alternative = alternatives[bit.node];
        if (!alternative) {
          const size_t work = state.size() + netlist_.nodes.size();
          if (work > remaining) {
            throw std::runtime_error("port activity dependency resource limit");
          }
          remaining -= work;
          auto varied = state;
          for (const auto& [id, event] : frame->active) {
            const auto& driver = netlist_.nodes[id];
            if (driver.model != ModelKind::kRegister && !PrimaryInput(driver)) {
              continue;
            }
            auto enabled = event;
            if (driver.reset) {
              enabled = enabled && Known(before.Read(*driver.reset), false) &&
                        Known(after.Read(*driver.reset), false);
            }
            const auto name = "port_event_" + std::to_string(time) + "_" +
                              std::to_string(bit.node) + "_" + driver.name;
            const auto bits = context_.bv_const(name.c_str(), driver.Width());
            const auto known =
                context_.bv_const((name + "_known").c_str(), driver.Width());
            varied.at(id) = Choose(enabled, {bits, known}, state.at(id));
          }
          alternative = std::make_unique<SymbolicNetwork>(
              netlist_, context_, std::move(varied), global_resets_);
        }
        // Vary updated drivers' values and knownness: an update can establish
        // a known result even when all known input values give the same result.
        // Shared references and masks use the real signal evaluator.
        const auto actual = after.Value(bit.node);
        const auto possible = alternative->Value(bit.node);
        active = actual.known != possible.known ||
                 ((actual.bits ^ possible.bits) & actual.known &
                  possible.known) != context_.bv_val(0, 1);
        const bool constant =
            std::all_of(node.logic.begin(), node.logic.end(),
                        [](const auto& term) { return term.signals.empty(); });
        active = active || context_.bool_val(constant && !control);
      }
      const auto enable = node.inputs.find("Enable");
      if (enable != node.inputs.end()) {
        active = (active || access(enable->second.at(0), depth + 1, true)) &&
                 Known(after.Read(enable->second.at(0)), true);
      }
      return cache.emplace(key, active).first->second;
    };
    for (const auto& [id, drivers] : ports) {
      const auto& node = netlist_.nodes[id];
      auto all = context_.bool_val(true), any = context_.bool_val(false);
      for (size_t offset = 0; offset < node.Width(); ++offset) {
        const BitReference ref{
            id, node.left + (node.left <= node.right
                                 ? static_cast<int64_t>(offset)
                                 : -static_cast<int64_t>(offset))};
        const auto active = FixedOneHotPadding(ref) ? context_.bool_val(true)
                                                    : access(ref, 0, false);
        all = all && active;
        any = any || active;
      }
      frame->active.emplace(id, all);
      const auto found = touched->find(id);
      if (found != touched->end()) found->second = found->second || any;
    }
  }

  void ConstrainPortControllers(z3::optimize& solver, SymbolicNetwork& values,
                                const std::set<size_t>& ports,
                                const std::set<size_t>& requested,
                                const std::map<size_t, z3::expr>& updated) {
    using Requirements = std::map<size_t, z3::expr>;
    using Key = std::pair<size_t, int64_t>;
    std::map<Key, Requirements> cache;
    std::set<Key> visiting;
    size_t remaining = 262144;
    const auto spend = [&] {
      if (!remaining--) {
        throw std::runtime_error("port controller dependency resource limit");
      }
    };
    std::function<const Requirements&(BitReference, size_t)> trace;
    trace = [&](BitReference bit, size_t depth) -> const Requirements& {
      spend();
      const Key key{bit.node, bit.index};
      const auto cached = cache.find(key);
      if (cached != cache.end()) return cached->second;
      if (depth > 256 || !visiting.insert(key).second) {
        throw std::runtime_error(
            "port controller dependency cycle/depth limit");
      }
      Requirements result;
      const auto merge = [&](BitReference ref, const z3::expr& guard) {
        for (const auto& [id, condition] : trace(ref, depth + 1)) {
          spend();
          const auto selected = (guard && condition).simplify();
          const auto [entry, inserted] = result.emplace(id, selected);
          if (!inserted) entry->second = (entry->second || selected).simplify();
        }
      };
      const auto always = context_.bool_val(true);
      if (bit.node != kMissing) {
        const auto& node = netlist_.nodes[bit.node];
        if (node.kind == "ScanRegister") {
          result.emplace(bit.node, always);
        } else if (node.kind == "DataRegister") {
          const auto& controls = state_.DataRegisters().scan_inputs;
          const auto found = controls.find(bit.node);
          if (found != controls.end()) {
            for (size_t id : found->second) {
              spend();
              result.emplace(id, always);
            }
          }
        } else {
          const auto enable = node.inputs.find("Enable");
          if (enable != node.inputs.end()) merge(enable->second.at(0), always);
          if (node.inputs.count("Source")) {
            merge(node.inputs.at("Source").at(Offset(node, bit.index)), always);
          } else if (node.kind == "DataMux") {
            for (const auto& ref : node.inputs.at("SelectedBy")) {
              merge(ref, always);
            }
            for (size_t choice = 0; choice < node.choices.size(); ++choice) {
              merge(node.choices[choice].source.at(Offset(node, bit.index)),
                    DataReadGuardActive(values, {bit.node, choice}));
            }
          } else if (node.kind == "OneHotDataGroup") {
            for (size_t choice = 0; choice < node.one_hot_sources.size();
                 ++choice) {
              for (const auto& access :
                   one_hot_.Resolve(node.one_hot_sources[choice])) {
                merge(access.enable, always);
                if (access.signals) {
                  for (const auto& ref : *access.signals) merge(ref, always);
                }
              }
              merge(node.OneHotSourceBit(choice, Offset(node, bit.index)),
                    DataReadGuardActive(values, {bit.node, choice}));
            }
          } else if (node.model == ModelKind::kLogic) {
            for (const auto& term : node.logic) {
              for (const auto& ref : term.signals) merge(ref, always);
            }
          }
        }
      }
      visiting.erase(key);
      return cache.emplace(key, std::move(result)).first->second;
    };
    // Cache each bit's guarded controllers, rather than enumerate paths through
    // reconvergent logic. A controller shared by mux branches combines guards.
    for (size_t id : ports) {
      const auto& node = netlist_.nodes[id];
      if (!requested.count(id) || node.kind != "DataInPort") continue;
      for (size_t offset = 0; offset < node.Width(); ++offset) {
        const BitReference bit{
            id, node.left + (node.left <= node.right
                                 ? static_cast<int64_t>(offset)
                                 : -static_cast<int64_t>(offset))};
        for (const auto& [controller, selected] : trace(bit, 0)) {
          solver.add(z3::implies(selected, updated.at(controller)));
        }
      }
    }
  }

  void CheckScanConnectivity(const std::set<size_t>& required) const {
    // Check SI/SO connectivity independently of unknown selector values.
    std::vector<bool> connected(graph_.size());
    std::set<size_t> reachable;
    for (size_t id : order_) {
      connected[id] = graph_[id].input;
      for (const auto& edge : graph_[id].edges) {
        connected[id] = connected[id] || connected[edge.next];
      }
      if (connected[id]) reachable.insert(graph_[id].bit.node);
    }
    for (size_t id : required) {
      if (!reachable.count(id)) {
        throw std::runtime_error(netlist_.nodes[id].origin +
                                 ": disconnected scan input/output for " +
                                 netlist_.nodes[id].name);
      }
    }
  }

  void CheckReservedGoals(const std::map<size_t, std::string>& goals,
                          const std::map<size_t, std::string>& desired) const {
    for (const auto& [id, held] : desired) {
      const auto goal = goals.find(id);
      if (goal == goals.end()) continue;
      const auto& node = netlist_.nodes[id];
      for (size_t i = 0; i < held.size(); ++i) {
        const char required = goal->second.at(i);
        if (held[i] == 'x' || required == 'x' || held[i] == required) continue;
        const auto offset = static_cast<int64_t>(i);
        const auto index =
            node.left + (node.left <= node.right ? offset : -offset);
        throw std::runtime_error("reserved goal conflict: " + node.name + "[" +
                                 std::to_string(index) + "] held at " +
                                 held[i] + ", required " + required);
      }
    }
  }

  // A pending self-capture cannot recover a bit which every selection resets.
  // Leave all storage, instructions and external inputs free, including X.
  void CheckCaptureReset(const std::set<Key>& scope,
                         const NetworkState& origin) {
    if (!tap_ || scope.empty()) return;
    const auto& bindings = execution_->RegisterInterfaces();
    std::optional<SymbolicNetwork> values;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
    std::string original;
    size_t cached = kMissing, previous = kMissing;
    for (const auto& [id, index] : scope) {
      const auto& node = netlist_.nodes[id];
      if (id == previous || !node.reset || node.reset->node == kMissing ||
          node.kind != "ScanRegister" || !node.inputs.count("CaptureSource") ||
          !bindings.count(id) || bindings.at(id).empty())
        continue;
      const auto& source =
          node.inputs.at("CaptureSource").at(Offset(node, index));
      if (source.node != id) continue;
      const auto offset = Offset(node, source.index);
      const char reset = node.constants.at("ResetValue").data.at(offset);
      if (cached != id) {
        original = origin.Value(id);
        cached = id;
      }
      const char initial = original.at(offset);
      if (initial == 'x' || reset == 'x' || reset == initial) continue;
      previous = id;
      if (std::chrono::steady_clock::now() >= deadline) return;
      if (!values) {
        Values free;
        for (size_t n = 0; n < netlist_.nodes.size(); ++n) {
          const auto& terminal = netlist_.nodes[n];
          if (terminal.model != ModelKind::kRegister &&
              !(IsInputPort(terminal.kind) &&
                !terminal.inputs.count("Source")) &&
              !netlist_.IsTapFsmOutput(n))
            continue;
          const auto sort = context_.bv_sort(terminal.Width());
          const auto any = [&] {
            return z3::expr(context_,
                            Z3_mk_fresh_const(context_, "capture", sort));
          };
          free.emplace(n, SymbolicValue{any(), any()});
        }
        values.emplace(netlist_, context_, std::move(free), global_resets_);
      }
      auto selected = context_.bool_val(false);
      for (const auto& ports : bindings.at(id)) {
        auto enabled = context_.bool_val(true);
        if (ports.count("SelectPort")) {
          for (const auto& [pin, bit] : ports.at("SelectPort")) {
            if (netlist_.nodes[pin].inputs.count("Source")) {
              enabled = enabled && Known(values->Read({pin, bit}), true);
            }
          }
        }
        selected = selected || enabled;
      }
      z3::solver proof(context_);
      proof.set("timeout", 100u);
      proof.add(selected);
      auto released = !Known(values->Read(*node.reset), true);
      if (proof.check(1, &released) == z3::unsat && proof.check() == z3::sat) {
        throw std::runtime_error("selection resets " + node.name +
                                 " before capture of bit " +
                                 std::to_string(source.index));
      }
    }
  }

  void CheckHeldTapInstruction(
      size_t target, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired) const {
    if (netlist_.taps.size() != 1 || roots_.size() != 1 || opaque_model_ ||
        graph_[roots_.front()].bit.node != tap_->pins.at("tap_scan_out")) {
      return;
    }
    const size_t ir = tap_->instruction_register;
    const auto held = preserved.find(ir);
    const auto owner = register_taps_.find(target);
    if (held == preserved.end() || held->second != desired.at(ir) ||
        held->second.find_first_of("01") == std::string::npos ||
        Masked(state_.Value(ir), held->second) != held->second ||
        target == ir || tap_data_registers_.count(target) ||
        owner == register_taps_.end() || owner->second != ir) {
      return;
    }

    // Compare only literal opcode bits selected directly by the held IR.
    // Leave every other select (including SIBs) unconstrained. An absent
    // path in this overapproximation is impossible for any setup sequence.
    const auto permits = [&](const NetlistNode& mux, const Edge& edge) {
      if (mux.kind != "ScanMux") return true;
      const auto& selectors = mux.inputs.at("SelectedBy");
      const auto& codes = mux.choices.at(edge.choice).codes;
      return std::any_of(codes.begin(), codes.end(), [&](const Constant& code) {
        for (size_t i = 0; i < selectors.size(); ++i) {
          const auto& bit = selectors[i];
          if (bit.node != ir || code.data[i] == 'x') continue;
          const char locked =
              held->second.at(Offset(netlist_.nodes[ir], bit.index));
          if (locked == 'x') continue;
          const bool required_one = (code.data[i] == '1') != bit.inverted;
          if (required_one != (locked == '1')) return false;
        }
        return true;
      });
    };
    std::vector<bool> unrestricted(graph_.size()), permitted(graph_.size());
    for (const size_t id : order_) {
      const auto& vertex = graph_[id];
      if (vertex.bit.node == target) {
        unrestricted[id] = permitted[id] = true;
      } else {
        for (const auto& edge : vertex.edges) {
          if (!unrestricted[edge.next]) continue;
          unrestricted[id] = true;
          if (permitted[edge.next] &&
              permits(netlist_.nodes[vertex.bit.node], edge)) {
            permitted[id] = true;
            break;
          }
        }
      }
    }
    const auto root = roots_.front();
    if (unrestricted[root] && !permitted[root]) {
      throw std::runtime_error(
          "reserved " + netlist_.nodes[ir].name + " = " + held->second +
          " excludes every serial route to " + netlist_.nodes[target].name);
    }
  }

  void UpdatePortFill(const NetworkState& replay,
                      const std::map<size_t, std::string>& goals,
                      const std::set<size_t>& ports,
                      std::map<size_t, std::string>* fill) const {
    for (const auto& [id, goal] : goals) {
      if (!ports.count(id)) continue;
      const auto actual = replay.Value(id);
      for (size_t bit = 0; bit < goal.size(); ++bit) {
        if (goal[bit] == 'x') continue;
        if (actual[bit] != goal[bit]) {
          throw std::runtime_error("symbolic/concrete port goal mismatch at " +
                                   netlist_.nodes[id].name);
        }
        fill->at(id)[bit] = goal[bit];
      }
    }
  }

  std::pair<Values, Values> InitialValues(const std::vector<size_t>& storage,
                                          const std::vector<size_t>& pins) {
    Values state, fills;
    for (size_t id : storage) {
      state.emplace(id, SymbolicValue::Literal(context_, state_.Value(id)));
      fills.emplace(id, SymbolicValue::Literal(context_, fill_.at(id)));
    }
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      if (state_.IsDriven(id)) {
        state.emplace(id, SymbolicValue::Literal(context_, state_.Value(id)));
      }
    }
    for (size_t id : pins) {
      state.insert_or_assign(
          id, SymbolicValue::Literal(context_, state_.Value(id)));
      fills.insert_or_assign(id,
                             SymbolicValue::Literal(context_, fill_.at(id)));
    }
    return {std::move(state), std::move(fills)};
  }
  bool CascadeTransitRegister(size_t id) const {
    return cascade_transit_registers_.count(id);
  }

  // Select a BSDL instruction whose local DR route reaches every requested
  // register. For transit through the midpoint, SAMPLE leaves chip IO passive.
  std::string SelectTapOpcode(const TapRuntimeModel& tap,
                              const std::set<size_t>& needed,
                              const std::map<size_t, std::string>& preserved,
                              bool shared_pins = false) {
    const size_t ir = tap.instruction_register;
    std::vector<std::string> candidates;
    const auto sample = tap.bsdl.opcodes.find("SAMPLE");
    if (needed.empty() && sample != tap.bsdl.opcodes.end()) {
      candidates = sample->second;
    }
    const auto bypass = tap.bsdl.opcodes.find("BYPASS");
    if (needed.empty() && shared_pins && bypass != tap.bsdl.opcodes.end()) {
      candidates.insert(candidates.begin(), bypass->second.begin(),
                        bypass->second.end());
    }
    candidates.push_back(state_.Value(ir));
    for (const auto& [name, output] : tap.scan_returns) {
      const auto& codes = tap.bsdl.opcodes.at(name);
      candidates.insert(candidates.end(), codes.begin(), codes.end());
    }
    // Direct register PDL from Tessent can explicitly request the boundary
    // cell.
    if (sample != tap.bsdl.opcodes.end()) {
      candidates.insert(candidates.end(), sample->second.begin(),
                        sample->second.end());
    }
    if (!netlist_.serial_taps.empty() && bypass != tap.bsdl.opcodes.end()) {
      candidates.insert(candidates.end(), bypass->second.begin(),
                        bypass->second.end());
    }
    std::set<std::string> tried;
    for (const auto& code : candidates) {
      if (code.find_first_not_of("01") != std::string::npos ||
          !tried.insert(code).second) {
        continue;
      }
      if (tried.size() > 1048576 / netlist_.nodes.size()) {
        throw std::runtime_error("TAP instruction search exceeds work limit");
      }
      const auto lock = preserved.find(ir);
      if (lock != preserved.end() &&
          Masked(code, lock->second) != lock->second) {
        continue;
      }
      NetworkState preview(state_);
      preview.SetRegister(ir, preview.Value(ir, true), code);
      try {
        const auto route = DeviceScanPath(preview, tap, false);
        std::set<size_t> active;
        for (const auto& [id, inverted] : route.registers) {
          if (tap_data_registers_.count(id) && !CascadeTransitRegister(id)) {
            break;
          }
          active.insert(id);
        }
        if (active.size() == route.registers.size() &&
            std::includes(active.begin(), active.end(), needed.begin(),
                          needed.end())) {
          return code;
        }
      } catch (const std::runtime_error&) {
        // Other declared instructions may select a complete path.
      }
    }
    throw std::runtime_error("no accessible TAP instruction for " +
                             netlist_.nodes[ir].name);
  }

  // Replay a single inserted controller against the selected path. Functional
  // data clocks stay idle while the TAP scans an IR or its host instrument.
  std::vector<ScanStep> SolveInserted(
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& expected,
      const std::set<size_t>& required, bool together,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, bool physical,
      const Observation& observe,
      const std::map<size_t, std::string>& fixed_loads, size_t max_steps) {
    const auto ir = tap_->instruction_register;
    const auto& lane = netlist_.taps.begin()->first;
    Impl trial(*this);
    std::vector<ScanStep> steps;
    const auto scan = [&](const auto& loads, const auto& reads,
                          const auto& wanted, bool grouped, bool strict,
                          const Observation& sample) {
      auto frame = trial.TryNativeTapScan(
          loads, reads, wanted, grouped, preserved, desired, strict, {}, sample,
          &lane, InsertedScan::kInstrument);
      if (!frame) {
        throw std::runtime_error(
            "inserted TAP requires an exact instrument scan");
      }
      steps.push_back(std::move(frame->front()));
    };
    if (!physical && !required.count(ir)) {
      const auto code = SelectTapOpcode(*tap_, required, preserved);
      if (state_.Value(ir) != code) {
        const std::map<size_t, std::string> load{{ir, code}},
            read{{ir, tap_->bsdl.capture}};
        scan(load, read, std::set<size_t>{ir}, false, true, {});
      }
    }
    std::vector<BitReference> captured;
    std::string values;
    Observation sample;
    if (observe) {
      sample = [&](const auto& bits, const auto& data) {
        captured = bits;
        values = data;
      };
    }
    scan(goals, expected, required, together, physical, sample);
    // Greedy batches can include constraints for selectors behind closed
    // SIBs. Check every selector actually shifted before committing the trial.
    if (steps.size() > max_steps) {
      throw std::runtime_error("inserted TAP step limit");
    }
    for (const auto& step : steps) {
      for (const auto& [name, bits] : step.loads) {
        const auto id = netlist_.node_ids.at(name);
        const auto fixed = fixed_loads.find(id);
        if (fixed != fixed_loads.end() && fixed->second != bits) {
          throw std::runtime_error("inserted TAP prerequisite differs for " +
                                   name);
        }
      }
    }
    state_.Restore(trial.state_);
    execution_ = std::move(trial.execution_);
    fill_ = std::move(trial.fill_);
    if (!captured.empty()) observe(captured, values);
    return steps;
  }

  // A chip can be reached only through an observable return. Peers on the
  // same TCK and TMS as an active chip must be part of that scan.
  const std::string* CascadeEndpoint(const std::set<size_t>& owners) const {
    std::map<std::string, size_t> hits;
    for (const auto& name : netlist_.serial_taps) {
      const auto& tap = netlist_.taps.at(name);
      const size_t covered =
          owners.count(tap.instruction_register) +
          (tap.serial_predecessor ? hits.at(*tap.serial_predecessor) : 0);
      hits.emplace(name, covered);
      if (covered != owners.size() ||
          netlist_.nodes[tap.pins.at("tap_scan_out")].scope) {
        continue;
      }
      std::set<size_t> clocks, modes, members;
      for (const auto& member : TapPrefix(name)) {
        const auto& active = netlist_.taps.at(member);
        members.insert(active.instruction_register);
        clocks.insert(active.pins.at("tap_scan_clock"));
        modes.insert(active.pins.at("tap_scan_mode"));
      }
      if (std::none_of(netlist_.taps.begin(), netlist_.taps.end(),
                       [&](const auto& item) {
                         const auto& peer = item.second;
                         return !members.count(peer.instruction_register) &&
                                clocks.count(peer.pins.at("tap_scan_clock")) &&
                                modes.count(peer.pins.at("tap_scan_mode"));
                       })) {
        return &name;
      }
    }
    return nullptr;
  }
  std::vector<ScanStep> SolveCascade(
      const std::map<size_t, std::string>& goals,
      const std::map<size_t, std::string>& expected,
      const std::set<size_t>& required, bool together,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, bool physical,
      const Observation& observe, const std::set<Key>* read_scope,
      bool split = false) {
    std::map<size_t, std::set<size_t>> by_owner;
    for (size_t id : required) {
      const auto owner = register_taps_.find(id);
      if (owner == register_taps_.end()) {
        throw std::runtime_error("register has no cascaded TAP owner: " +
                                 netlist_.nodes[id].name);
      }
      by_owner[owner->second].insert(id);
    }
    std::set<size_t> owners;
    for (const auto& [ir, ids] : by_owner) owners.insert(ir);
    const auto* endpoint = CascadeEndpoint(owners);
    if (!endpoint) {
      const auto fail = [] {
        throw std::runtime_error(
            "cascaded TAP requests cannot share one scan load");
      };
      if (!split || physical || owners.size() < 2) fail();
      // Cared reads can span several loads. An explicit write group must
      // still share one load, even when other branches also need a read.
      std::set<size_t> joint;
      if (together) {
        for (const auto& [id, bits] : goals) {
          joint.insert(register_taps_.at(id));
        }
      }
      if (!joint.empty() && !CascadeEndpoint(joint)) fail();
      Impl trial(*this);
      std::vector<ScanStep> steps;
      std::vector<std::pair<std::vector<BitReference>, std::string>> captured;
      Observation sample;
      if (observe) {
        sample = [&](const auto& bits, const auto& values) {
          captured.emplace_back(bits, values);
        };
      }
      const auto access = [&](const std::set<size_t>& subset, bool grouped,
                              std::optional<bool> instruction) {
        std::map<size_t, std::string> loads, reads;
        std::set<size_t> needed;
        for (size_t ir : subset) {
          for (size_t id : by_owner.at(ir)) {
            if (instruction &&
                *instruction != instruction_registers_.count(id)) {
              continue;
            }
            needed.insert(id);
            if (goals.count(id)) loads.emplace(id, goals.at(id));
            if (expected.count(id)) reads.emplace(id, expected.at(id));
          }
        }
        if (needed.empty()) return;
        auto part = trial.SolveCascade(loads, reads, needed, grouped, preserved,
                                       desired, false, sample, read_scope);
        steps.insert(steps.end(), std::make_move_iterator(part.begin()),
                     std::make_move_iterator(part.end()));
      };
      // DR preparation can change transit instructions. Complete explicit IR
      // writes after the DR transactions so every queued write survives.
      for (bool instruction : {false, true}) {
        for (const auto& name : netlist_.serial_taps) {
          const auto ir = netlist_.taps.at(name).instruction_register;
          if (owners.count(ir) && !joint.count(ir)) {
            access({ir}, false, instruction);
          }
        }
      }
      if (!joint.empty()) access(joint, true, std::nullopt);
      for (const auto& [id, bits] : goals) {
        if (Masked(trial.state_.Value(id), bits) != bits) {
          throw std::runtime_error("cascaded TAP update differs for " +
                                   netlist_.nodes[id].name);
        }
      }
      state_.Restore(trial.state_);
      execution_ = std::move(trial.execution_);
      fill_ = std::move(trial.fill_);
      for (const auto& [bits, data] : captured) observe(bits, data);
      return steps;
    }
    const auto& lane = *endpoint;
    const auto members = TapPrefix(lane);
    const bool instruction = std::any_of(
        required.begin(), required.end(),
        [&](size_t id) { return instruction_registers_.count(id); });
    Impl trial(*this);
    std::vector<ScanStep> steps;
    const auto scan = [&](const auto& loads, const auto& reads,
                          const auto& wanted, const std::string& endpoint,
                          bool grouped, const Observation& observation,
                          bool strict) {
      auto result =
          trial.TryNativeTapScan(loads, reads, wanted, grouped, preserved,
                                 desired, strict, {}, observation, &endpoint);
      if (!result) {
        throw std::runtime_error(
            "cascaded TAP access requires an exact serial route");
      }
      for (const auto& [name, bits] : result->front().writes) {
        const size_t id = netlist_.node_ids.at(name);
        if (trial.state_.Value(id) != bits) {
          throw std::runtime_error("cascaded TAP update differs for " + name);
        }
      }
      steps.push_back(std::move(result->front()));
    };
    if (!physical && !instruction) {
      std::map<size_t, std::string> codes, captures;
      std::set<size_t> changed;
      const auto& endpoint_pins = netlist_.taps.at(lane).pins;
      for (size_t i = 0; i < members.size(); ++i) {
        const auto& device = netlist_.taps.at(members[i]);
        const size_t ir = device.instruction_register;
        // Tessent chooses BYPASS for unaddressed devices when the serial
        // chain shares TCK and TMS.
        const bool shared_pins = members.size() > 1 &&
                                 device.pins.at("tap_scan_clock") ==
                                     endpoint_pins.at("tap_scan_clock") &&
                                 device.pins.at("tap_scan_mode") ==
                                     endpoint_pins.at("tap_scan_mode");
        codes[ir] =
            SelectTapOpcode(device, by_owner[ir], preserved, shared_pins);
        captures[ir] = device.bsdl.capture;
        if (codes[ir] != state_.Value(ir)) {
          changed.insert(ir);
        }
      }
      if (!changed.empty()) {
        // An internal device's IR is shifted through the nearest usable
        // downstream return, along with the instructions of all transit chips.
        const auto* prep = CascadeEndpoint(changed);
        if (!prep ||
            std::find(members.begin(), members.end(), *prep) == members.end()) {
          prep = &lane;
        }
        const auto prefix = TapPrefix(*prep);
        for (size_t i = prefix.size(); i < members.size(); ++i) {
          const auto ir = netlist_.taps.at(members[i]).instruction_register;
          codes.erase(ir);
          captures.erase(ir);
        }
        scan(codes, captures, changed, *prep, false, {}, true);
      }
    }
    // Raw iScan handles arbitrary built-in DRs separately. Every register
    // emitted as an iWrite here must be addressable on the next PDL replay.
    for (const auto& [id, inverted] :
         trial.CascadePath(lane, instruction).registers) {
      if (tap_data_registers_.count(id) && !CascadeTransitRegister(id)) {
        throw std::runtime_error(
            "cascaded register access selects synthetic TAP data storage");
      }
    }
    std::vector<BitReference> captured;
    std::string values;
    const Observation sample =
        observe ? Observation{[&](const auto& bits, const auto& data) {
          captured = bits;
          values = data;
        }}
                : Observation{};
    scan(goals, expected, required, lane, together, sample, physical);
    if (read_scope) {
      auto& reads = steps.back().expected;
      reads.clear();
      for (const auto& [id, comparison] : expected) {
        AppendReadScope(netlist_.nodes[id], comparison, *read_scope, &reads);
      }
    }
    for (const auto& member : members) {
      if (member == lane) break;
      const auto& head = netlist_.taps.at(member);
      for (size_t id :
           execution_->RegisterOwners().at(head.instruction_register)) {
        if (!goals.count(id) && !tap_data_registers_.count(id) &&
            id != head.instruction_register &&
            state_.Value(id) != trial.state_.Value(id)) {
          throw std::runtime_error(
              "cascaded TAP access changed upstream register " +
              netlist_.nodes[id].name);
        }
      }
    }
    state_.Restore(trial.state_);
    execution_ = std::move(trial.execution_);
    fill_ = std::move(trial.fill_);
    if (!captured.empty()) observe(captured, values);
    return steps;
  }
  struct ScanTargets {
    bool direct_writes = true;
    std::map<size_t, std::string> goals, expected;
    std::map<size_t, std::map<int64_t, char>> data_reads;
    std::set<size_t> required, group_pins, port_goals;
    std::map<std::pair<size_t, bool>, AccessGroup> groups;
    std::set<size_t> explicit_goals;
    std::vector<size_t> data_write_goals;
    std::map<size_t, std::set<size_t>> pending_reads, port_drivers;
    const DataReadRoutes* routes = nullptr;
  };

  ScanTargets ResolveScanTargets(const std::vector<Operation>& operations,
                                 bool physical,
                                 std::optional<size_t> permitted_tap_data,
                                 bool mixed) {
    ScanTargets targets;
    const auto& data_plan = state_.DataRegisters();
    std::unique_ptr<AddressResolver> controls;
    for (const auto& operation : operations) {
      const bool read = operation.command == "iRead";
      if ((!read && operation.command != "iWrite") ||
          operation.arguments.empty() || operation.arguments.size() > 2 ||
          (!read && operation.arguments.size() != 2)) {
        throw std::runtime_error(
            "serial apply requires literal iWrite/iRead target/value "
            "operations");
      }
      const auto target = ResolvePdlTarget(netlist_, operation.arguments[0]);
      for (size_t alias : target.access_together) {
        auto& group = targets.groups[{alias, read}];
        group.read = read;
        if (group.members.empty()) {
          std::set<size_t> pending{alias}, expanded;
          while (!pending.empty()) {
            const size_t current = *pending.begin();
            pending.erase(pending.begin());
            if (!expanded.insert(current).second) continue;
            const auto full =
                ResolvePdlTarget(netlist_, netlist_.nodes[current].name);
            pending.insert(full.access_together.begin(),
                           full.access_together.end());
            for (auto bit : full.bits) {
              if (!read) bit = WriteReference(bit, &controls);
              if (bit.node == kMissing ||
                  (netlist_.nodes.at(bit.node).kind != "ScanRegister" &&
                   !data_plan.writes.count(bit.node) &&
                   !(read ? netlist_.nodes.at(bit.node).kind == "DataOutPort"
                          : DataPort(netlist_.nodes.at(bit.node))))) {
                throw std::runtime_error(
                    "AccessTogether " + netlist_.nodes[alias].name +
                    " requires accessible registers or primary ports");
              }
              group.members.insert(bit.node);
              if (read && (data_plan.writes.count(bit.node) ||
                           netlist_.nodes[bit.node].kind == "DataOutPort")) {
                targets.data_reads[bit.node].emplace(bit.index, 'x');
              } else if (PrimaryInput(netlist_.nodes[bit.node])) {
                targets.group_pins.insert(bit.node);
              } else if (DataPort(netlist_.nodes[bit.node])) {
                targets.port_goals.insert(bit.node);
              } else if (data_plan.writes.count(bit.node)) {
                // DataRegister update qualification is modeled in each frame.
              } else {
                targets.required.insert(bit.node);
              }
            }
          }
        }
        for (const auto& bit : target.bits) {
          if (group.members.count(bit.node)) group.requested.insert(bit.node);
        }
      }
      const auto bits = operation.arguments.size() == 1
                            ? std::string(target.bits.size(), 'x')
                            : PdlDataValue(context_, netlist_, target,
                                           operation.arguments[1]);
      if (shared_tap_input_) {
        const auto& name = operation.arguments[0];
        if (read || target.declaration >= netlist_.nodes.size() ||
            netlist_.nodes[target.declaration].kind != "ScanRegister" ||
            name.compare(0, name.find_first_of("[("),
                         netlist_.nodes[target.declaration].name) != 0)
          targets.direct_writes = false;
      }
      if (physical && !read && bits.find('x') != std::string::npos) {
        throw std::runtime_error("physical PDL requires binary scan loads");
      }
      for (size_t i = 0; i < bits.size(); ++i) {
        auto ref = target.bits[i];
        if (!read) ref = WriteReference(ref, &controls);
        if (read && ref.node != kMissing &&
            (netlist_.nodes[ref.node].kind == "DataRegister" ||
             netlist_.nodes[ref.node].kind == "DataOutPort")) {
          const char value = ref.inverted && bits[i] != 'x'
                                 ? (bits[i] == '1' ? '0' : '1')
                                 : bits[i];
          targets.data_reads[ref.node][ref.index] = value;
          continue;
        }
        if (ref.node == kMissing ||
            (netlist_.nodes.at(ref.node).kind != "ScanRegister" &&
             (read || (!data_plan.writes.count(ref.node) &&
                       !DataPort(netlist_.nodes[ref.node]))))) {
          throw std::runtime_error(
              "write target requires a register or data port; reads require "
              "observable storage or outputs");
        }
        if (tap_data_registers_.count(ref.node) &&
            !CascadeTransitRegister(ref.node) &&
            permitted_tap_data != std::optional<size_t>{ref.node}) {
          throw std::runtime_error(
              "synthetic TAP data registers are not PDL targets");
        }
        if (netlist_.nodes[ref.node].kind == "ScanRegister") {
          targets.required.insert(ref.node);
        } else if (!read && DataPort(netlist_.nodes[ref.node]) &&
                   !PrimaryInput(netlist_.nodes[ref.node])) {
          targets.port_goals.insert(ref.node);
        }
        auto& values = read ? targets.expected : targets.goals;
        auto entry = values.find(ref.node);
        if (entry == values.end()) {
          entry = values
                      .emplace(ref.node,
                               read ? std::string(
                                          netlist_.nodes[ref.node].Width(), 'x')
                                    : WriteFill(ref.node))
                      .first;
        }
        if (read || bits[i] != 'x') {
          entry->second.at(Offset(netlist_.nodes[ref.node], ref.index)) =
              ref.inverted && bits[i] != 'x' ? (bits[i] == '1' ? '0' : '1')
                                             : bits[i];
        }
      }
    }
    if (!targets.data_reads.empty()) {
      auto& cache = mixed ? mixed_read_routes_ : scan_read_routes_;
      if (!cache) {
        cache = std::make_unique<DataReadRoutes>(
            netlist_, mixed ? DataReadMode::kBoth : DataReadMode::kScan);
      }
      targets.routes = cache.get();
      OneHotReadResolver resolver(netlist_);
      for (const auto& [id, bits] : targets.data_reads) {
        for (const auto& [index, expected] : bits) {
          const auto found = targets.routes->routes.find({id, index});
          if (found == targets.routes->routes.end()) {
            throw std::runtime_error("unobservable data read target " +
                                     netlist_.nodes[id].name);
          }
          for (const auto& route : found->second) {
            const auto stored = targets.routes->storage.find(
                {route.output.node, route.output.index});
            if (stored != targets.routes->storage.end()) {
              for (size_t reg : stored->second) {
                targets.pending_reads[reg].insert(id);
              }
            }
            for (const auto& guard : route.guards) {
              const auto& node = netlist_.nodes[guard.node];
              if (node.kind != "OneHotDataGroup" || guard.choice == kMissing) {
                continue;
              }
              for (const auto& access :
                   resolver.Resolve(node.one_hot_sources.at(guard.choice))) {
                AddControl(access.enable);
                if (access.signals) {
                  for (const auto& bit : *access.signals) AddControl(bit);
                }
              }
            }
          }
        }
      }
    }

    targets.port_drivers = PortDrivers(targets.port_goals);
    return targets;
  }

  void AddScanGoals(ScanTargets& targets, bool together,
                    const std::map<size_t, std::string>& end_goals) {
    const auto& data_plan = state_.DataRegisters();
    for (const auto& [id, tap] : instruction_registers_) {
      if (!targets.required.count(id)) continue;
      const auto& instruction =
          targets.goals.count(id) ? targets.goals.at(id) : fill_.at(id);
      if (instruction.find('x') != std::string::npos) {
        throw std::runtime_error(
            "ambiguous instruction after reset; explicitly write its unknown "
            "bits before reading or partially updating the IR");
      }
    }
    if (together && !targets.goals.empty()) {
      // Shared TDI groups already passed the all-lane isolation check.
      // Their event model enforces one input value on each coincident edge.
      if (!shared_tap_input_ && netlist_.taps.size() > 1 &&
          netlist_.serial_taps.empty()) {
        std::optional<size_t> first;
        for (const auto& [id, bits] : targets.goals) {
          const auto owner = register_taps_.find(id);
          if (owner == register_taps_.end() ||
              !instruction_registers_.at(owner->second)
                   ->exported_boundary_scan) {
            continue;
          }
          if (first && *first != owner->second) {
            throw std::runtime_error(
                "writes on separate Tessent TAP interfaces cannot share one "
                "scan load");
          }
          first = owner->second;
        }
      }

      auto& group = targets.groups[{kMissing, false}];
      for (const auto& [id, goal] : targets.goals) group.members.insert(id);
    }
    for (const auto& [id, goal] : targets.goals) {
      targets.explicit_goals.insert(id);
    }
    for (const auto& [id, bits] : end_goals) {
      if (netlist_.nodes[id].kind != "ScanRegister" &&
          !data_plan.writes.count(id) && !PrimaryInput(netlist_.nodes[id])) {
        throw std::runtime_error(
            "mixed primary/scan iApplyEndState scheduling is not implemented");
      }
      if (NeedsEndState({{id, bits}})) {
        targets.goals.emplace(id, fill_.at(id));
        if (netlist_.nodes[id].kind == "ScanRegister") {
          targets.required.insert(id);
        }
      }
    }

    for (const auto& group : data_plan.groups) {
      for (size_t id : group.nodes) {
        if (targets.explicit_goals.count(id)) {
          targets.data_write_goals.push_back(id);
        }
      }
    }
  }

  void SharedInputControls(const ScanTargets& targets,
                           const std::map<size_t, std::string>& end_goals,
                           std::set<size_t>& shared_registers,
                           std::map<size_t, std::string>& requested_controls) {
    const auto& data_plan = state_.DataRegisters();
    if (!shared_input_paths_.empty()) {
      for (const auto& paths : shared_input_paths_) {
        for (const auto& path : paths) {
          for (const auto& [id, suffix] : path.registers) {
            shared_registers.insert(id);
          }
        }
      }
      // Unrelated consumers cannot make an omitted shared load writable.
      std::vector<BitReference> roots;
      const auto append = [&](const auto& refs) {
        roots.insert(roots.end(), refs.begin(), refs.end());
      };
      std::set<size_t> nodes;
      for (const auto& vertex : graph_) {
        if (vertex.bit.node != kMissing) nodes.insert(vertex.bit.node);
      }
      if (targets.routes) {
        for (const auto& [id, bits] : targets.data_reads) {
          for (const auto& [index, value] : bits) {
            for (const auto& route : targets.routes->routes.at({id, index})) {
              for (const auto& guard : route.guards) nodes.insert(guard.node);
            }
          }
        }
      }
      for (size_t id : nodes) {
        const auto& node = netlist_.nodes[id];
        for (const auto* property : {"SelectedBy", "Enable"}) {
          const auto found = node.inputs.find(property);
          if (found != node.inputs.end()) append(found->second);
        }
        for (const auto& source : node.one_hot_sources) {
          for (const auto& access : one_hot_.Resolve(source)) {
            roots.push_back(access.enable);
            if (access.signals) append(*access.signals);
          }
        }
      }
      for (size_t id : targets.required) {
        if (netlist_.nodes[id].reset) {
          roots.push_back(*netlist_.nodes[id].reset);
        }
      }
      for (const auto& [id, bits] : targets.goals) {
        if (netlist_.nodes[id].reset) {
          roots.push_back(*netlist_.nodes[id].reset);
        }
      }
      for (size_t id : targets.data_write_goals) {
        append(netlist_.nodes[id].inputs.at("WriteDataSource"));
        const auto& access = data_plan.writes.at(id);
        roots.push_back(access.enable);
        if (access.signals) append(*access.signals);
      }
      for (size_t id : targets.port_goals) {
        const auto& node = netlist_.nodes[id];
        for (size_t offset = 0; offset < node.Width(); ++offset) {
          roots.push_back(
              {id, node.left + (node.left <= node.right
                                    ? static_cast<int64_t>(offset)
                                    : -static_cast<int64_t>(offset))});
        }
      }
      for (const auto& [id, bits] : end_goals) {
        const auto& node = netlist_.nodes[id];
        for (size_t offset = 0; offset < bits.size(); ++offset) {
          if (bits[offset] == 'x') continue;
          roots.push_back(
              {id, node.left + (node.left <= node.right
                                    ? static_cast<int64_t>(offset)
                                    : -static_cast<int64_t>(offset))});
        }
      }
      std::set<Key> seen;
      CollectControls(std::move(roots), requested_controls, nullptr, seen);
    }
  }

  // Preview only visible controls. Actual Update-DR can change a hidden
  // selector, so each subsequent proposal starts from a fresh trace.
  using SelectorLoads = std::map<size_t, std::string>;
  std::optional<SelectorLoads> SharedSelector(const std::string& lane,
                                              const std::set<size_t>& needed,
                                              NetworkState snapshot,
                                              const SelectorLoads& preserved,
                                              size_t& work) {
    if (needed.size() != 1 || work > 1048576) return {};
    const auto& tap = netlist_.taps.at(lane);
    const auto target = *needed.begin();
    if (target == tap.instruction_register) return {};
    snapshot.SetTapOutput(tap.ir_select, '0');
    const auto out = tap.pins.at("tap_scan_out");
    const auto root = ids_.at({out, netlist_.nodes[out].left});
    std::set<size_t> muxes;
    ConcretePath path;
    try {
      path = TraceSerialPath(snapshot, root, false, kMissing, &muxes);
    } catch (const std::runtime_error&) {
      return {};
    }
    if (path.registers.empty()) return {};
    SelectorLoads visible;
    for (const auto& [id, inverted] : path.registers) {
      if (id == target) return {};
      if (control_masks_.count(id) && !instruction_registers_.count(id) &&
          !tap_data_registers_.count(id))
        visible.emplace(id, WriteFill(id));
    }
    if (visible.empty()) return {};
    const auto cost = EventWorkSize() + graph_.size();
    const auto advances = [&](const SelectorLoads& loads) {
      work += cost;
      if (work > 1048576 || loads.empty()) return false;
      NetworkState preview(snapshot);
      for (const auto& [id, bits] : loads) {
        if (bits.find_first_not_of("01") != std::string::npos ||
            (preserved.count(id) &&
             Masked(bits, preserved.at(id)) != preserved.at(id)))
          return false;
        const auto before = snapshot.Value(id);
        for (size_t i = 0; i < bits.size(); ++i)
          if (before[i] == 'x' && control_masks_.at(id)[i] == '1') return false;
        preview.SetRegister(id, preview.Value(id, true), bits);
      }
      try {
        const auto opened = TraceSerialPath(preview, root, false);
        for (const auto& [id, inverted] : opened.registers)
          if (id == target) return true;
        // A longer route must extend the same tail toward the target.
        if (opened.registers.size() <= path.registers.size() ||
            !control_masks_.count(opened.registers.front().first))
          return false;
        const auto full = TraceSerialPath(
            preview, ids_.at({target, netlist_.nodes[target].right}), false);
        const auto suffix = [](const ConcretePath& shorter,
                               const ConcretePath& longer) {
          return shorter.registers.size() < longer.registers.size() &&
                 std::equal(
                     shorter.registers.rbegin(), shorter.registers.rend(),
                     longer.registers.rbegin(),
                     [](auto a, auto b) { return a.first == b.first; });
        };
        return suffix(path, opened) && suffix(opened, full);
      } catch (const std::runtime_error&) {
        return false;
      }
    };
    // Try the leading gate first on ordinary nested paths.
    for (const auto& [gate, inverted] : path.registers) {
      if (!visible.count(gate)) continue;
      const auto before = snapshot.Value(gate);
      const auto& mask = control_masks_.at(gate);
      for (size_t i = 0; i < mask.size() && work <= 1048576; ++i) {
        if (mask[i] != '1' || before[i] == 'x') continue;
        SelectorLoads loads{{gate, visible.at(gate)}};
        loads.at(gate)[i] = before[i] == '1' ? '0' : '1';
        if (advances(loads)) return loads;
      }
    }
    // Map literal mux rows directly, retaining fill for don't-care bits.
    for (auto mux : muxes) {
      const auto& node = netlist_.nodes[mux];
      const auto& selectors = node.inputs.at("SelectedBy");
      for (const auto& row : node.choices) {
        for (const auto& code : row.codes) {
          work += selectors.size();
          if (work > 1048576) return {};
          SelectorLoads loads;
          for (size_t i = 0; i < selectors.size(); ++i) {
            const auto& bit = selectors[i];
            if (code.data[i] == 'x' || !visible.count(bit.node)) continue;
            auto& bits =
                loads.try_emplace(bit.node, visible.at(bit.node)).first->second;
            bits[Offset(netlist_.nodes[bit.node], bit.index)] =
                (code.data[i] == '1') != bit.inverted ? '1' : '0';
          }
          if (advances(loads)) return loads;
        }
      }
    }
    // Logic between registers and a selector can require two changes.
    std::vector<std::pair<size_t, size_t>> bits;
    for (const auto& [id, load] : visible) {
      const auto& mask = control_masks_.at(id);
      for (size_t i = 0; i < mask.size(); ++i)
        if (mask[i] == '1') bits.emplace_back(id, i);
    }
    for (size_t i = 0; i < bits.size(); ++i) {
      for (size_t j = i + 1; j < bits.size(); ++j) {
        if (work > 1048576) return {};
        SelectorLoads loads;
        for (auto [id, offset] : {bits[i], bits[j]}) {
          auto& value = loads.try_emplace(id, visible.at(id)).first->second;
          value[offset] = snapshot.Value(id)[offset] == '1' ? '0' : '1';
        }
        if (advances(loads)) return loads;
      }
    }
    return {};
  }

  std::optional<ScanStep> OpenSharedSelector(const std::string& lane,
                                             const std::set<size_t>& needed,
                                             const SelectorLoads& preserved,
                                             size_t& work,
                                             std::set<size_t>& opened) {
    const auto load = SharedSelector(lane, needed, state_, preserved, work);
    if (!load) return {};
    std::set<size_t> required;
    for (const auto& [gate, bits] : *load) {
      if (!opened.insert(gate).second)
        throw ScheduleLimit("shared selector did not advance");
      required.insert(gate);
    }
    auto step = TryNativeTapScan(*load, {}, required, false, preserved,
                                 preserved, false, {}, {}, &lane);
    if (!step)
      throw ScheduleLimit("unresolved shared TAP selector preparation");
    return std::move(step->front());
  }

  struct UnsupportedSelectorPath {};

  std::map<size_t, std::string> SharedPathLoads(
      const ConcretePath& path, const ScanTargets& action,
      bool selector_retry = false) const {
    std::map<size_t, std::string> loads;
    for (const auto& [id, suffix] : path.registers) {
      if (tap_data_registers_.count(id) || instruction_registers_.count(id) ||
          (!selector_retry && control_masks_.count(id)))
        throw ScheduleLimit("shared TAP dependency needs a fixed data path");
      const auto goal = action.goals.find(id);
      const auto& bits = goal != action.goals.end() ? goal->second
                         : selector_retry && control_masks_.count(id)
                             ? state_.Value(id)
                             : WriteFill(id);
      if (bits.size() != netlist_.nodes[id].Width() ||
          bits.find_first_not_of("01") != std::string::npos ||
          !loads.emplace(id, bits).second) {
        if (selector_retry) throw UnsupportedSelectorPath{};
        throw ScheduleLimit("unresolved shared TAP path load");
      }
    }
    return loads;
  }

  static std::string SharedPathStream(
      const ConcretePath& path, const std::map<size_t, std::string>& loads) {
    std::string stream;
    stream.reserve(path.width);
    for (const auto& [id, suffix] : path.registers) {
      const auto bits = InvertBits(loads.at(id), path.inverted != suffix);
      stream.append(bits.rbegin(), bits.rend());
    }
    return stream;
  }

  bool DirectSharedPath(const ConcretePath& path,
                        const TapRuntimeModel& tap) const {
    const auto ir = tap.instruction_register;
    if (path.inverted ||
        state_.Value(ir).find_first_not_of("01") != std::string::npos)
      return false;
    size_t previous = kMissing;
    for (auto it = path.registers.rbegin(); it != path.registers.rend(); ++it) {
      const auto id = it->first;
      if (it->second || instruction_registers_.count(id) ||
          tap_data_registers_.count(id) || register_taps_.at(id) != ir ||
          !DirectShiftInput(ids_.at({id, netlist_.nodes[id].right}), path,
                            previous, ir))
        return false;
      previous = id;
    }
    return true;
  }

  // TDO can bypass a reserved register which still shifts and updates.
  // Accept only a single direct extension of the entire visible chain.
  std::optional<size_t> SharedHiddenHold(const TapRuntimeModel& tap,
                                         const ConcretePath& visible,
                                         const SelectorLoads& loads,
                                         const SelectorLoads& preserved,
                                         size_t& work) {
    std::optional<size_t> hidden;
    for (const auto& [id, bits] : preserved) {
      const auto owner = register_taps_.find(id);
      if (owner == register_taps_.end() ||
          owner->second != tap.instruction_register ||
          id == tap.instruction_register || loads.count(id))
        continue;
      const auto& node = netlist_.nodes[id];
      if (hidden || bits.size() != node.Width() ||
          bits.find_first_of("01") == std::string::npos)
        throw UnsupportedSelectorPath{};
      const size_t cost = graph_.size() + bits.size();
      if (work > 1048576 || cost > 1048576 - work)
        throw ScheduleLimit("shared TAP shift work limit");
      work += cost;
      auto snapshot = state_;
      snapshot.SetTapOutput(tap.ir_select, '0');
      ConcretePath full;
      try {
        full = TraceSerialPath(snapshot, ids_.at({id, node.right}), true);
      } catch (const std::runtime_error&) {
        throw UnsupportedSelectorPath{};
      }
      if (full.input.node != visible.input.node ||
          full.input.index != visible.input.index ||
          full.registers.size() != visible.registers.size() + 1 ||
          full.registers.front().first != id ||
          !std::equal(visible.registers.begin(), visible.registers.end(),
                      full.registers.begin() + 1) ||
          !DirectSharedPath(full, tap) || !NativeTapControls(full, true, &tap))
        throw UnsupportedSelectorPath{};
      hidden = id;
    }
    return hidden;
  }

  struct SharedShiftConflict : ScheduleLimit {
    SharedShiftConflict()
        : ScheduleLimit("no schedule for shared TAP subset") {}
  };

  struct HiddenLoad {
    size_t lane;
    std::string bits;
  };

  // Retry a fixed write only when the greedy drive exceeds the replay
  // budget. A shortest drive for the first two distinct streams is also
  // shortest for the group if every other stream fits as a subsequence.
  std::string ShortestSharedDrive(std::vector<ScanLane>& lanes, size_t& work,
                                  std::chrono::steady_clock::time_point start) {
    const auto& a = lanes.front().serial;
    const auto peer =
        std::find_if(lanes.begin() + 1, lanes.end(),
                     [&](const auto& lane) { return lane.serial != a; });
    if (peer == lanes.end()) throw ScheduleLimit("shared TAP shift work limit");
    const auto& b = peer->serial;
    const size_t rows = a.size() + 1, cols = b.size() + 1;
    constexpr size_t limit = 1048576;
    if (work > limit || rows > (limit - work) / cols)
      throw ScheduleLimit("shared TAP shift work limit");
    work += rows * cols;
    std::vector<uint32_t> lengths(rows * cols);
    auto length = [&](size_t i, size_t j) -> uint32_t& {
      return lengths[i * cols + j];
    };
    for (size_t i = rows; i-- > 0;) {
      RemainingScanTime(start);
      for (size_t j = cols; j-- > 0;) {
        if (i == a.size() || j == b.size())
          length(i, j) = (a.size() - i) + (b.size() - j);
        else if (a[i] == b[j])
          length(i, j) = 1 + length(i + 1, j + 1);
        else
          length(i, j) = 1 + std::min(length(i + 1, j), length(i, j + 1));
      }
    }
    const size_t slots = length(0, 0);
    if (slots > (limit - work) / lanes.size() ||
        !NativeTapShape(false, true, slots + 5))
      throw ScheduleLimit("shared TAP shift work limit");
    work += lanes.size() * slots;

    std::string drive;
    drive.reserve(slots);
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
      // A tie advances the first physical lane. Equal heads pulse both.
      const char bit =
          j == b.size() ||
                  (i < a.size() &&
                   (a[i] == b[j] || length(i + 1, j) <= length(i, j + 1)))
              ? a[i]
              : b[j];
      drive += bit;
      if (i < a.size() && a[i] == bit) ++i;
      if (j < b.size() && b[j] == bit) ++j;
    }
    // Taking the earliest matching slot leaves the largest possible
    // suffix for the remaining bits of this lane.
    for (auto& lane : lanes) {
      RemainingScanTime(start);
      lane.shift_enable.clear();
      size_t next = 0;
      for (char bit : drive) {
        const bool pulse =
            next < lane.serial.size() && lane.serial[next] == bit;
        lane.shift_enable += pulse ? '1' : '0';
        if (pulse) ++next;
      }
      if (next != lane.serial.size())
        throw ScheduleLimit("shared TAP shift work limit");
    }
    return drive;
  }

  // Keep the longest remaining path moving. On ties prefer the bit that
  // advances more TAPs, then the first lane in stable physical order.
  void PlanSharedShifts(std::vector<ScanLane>& lanes,
                        std::map<size_t, HiddenLoad>& hidden, bool fixed_write,
                        size_t& work,
                        std::chrono::steady_clock::time_point start) {
    std::vector<size_t> next(lanes.size());
    std::string drive;
    for (;;) {
      size_t longest = 0, count[2] = {};
      char bit = '0';
      for (size_t i = 0; i < lanes.size(); ++i) {
        auto& stream = lanes[i].serial;
        const auto left = stream.size() - next[i];
        if (!left) continue;
        // Only the two-TAP hidden retry admits free data. Match the
        // peer so both clocks can pulse, or drive zero if both are free.
        auto& digit = stream[next[i]];
        if (digit == 'x') {
          if (lanes.size() != 2) throw UnsupportedSelectorPath{};
          const size_t peer = 1 - i;
          const auto& other = lanes[peer].serial;
          digit =
              next[peer] < other.size() && other[next[peer]] == '1' ? '1' : '0';
        }
        ++count[digit - '0'];
        if (left > longest) {
          longest = left;
          bit = digit;
        }
      }
      if (!longest) break;
      if (work > 1048576 || lanes.size() > 1048576 - work)
        throw ScheduleLimit("shared TAP shift work limit");
      work += lanes.size();
      RemainingScanTime(start);
      for (size_t i = 0; i < lanes.size(); ++i) {
        const auto& stream = lanes[i].serial;
        if (stream.size() - next[i] == longest &&
            count[stream[next[i]] - '0'] > count[bit - '0'])
          bit = stream[next[i]];
      }
      drive += bit;
      for (size_t i = 0; i < lanes.size(); ++i) {
        auto& lane = lanes[i];
        const bool pulse =
            next[i] < lane.serial.size() && lane.serial[next[i]] == bit;
        lane.shift_enable += pulse ? '1' : '0';
        if (pulse) ++next[i];
      }
    }
    if (!NativeTapShape(false, true, drive.size() + 5)) {
      if (!fixed_write || lanes.size() < 2)
        throw ScheduleLimit("shared TAP shift work limit");
      drive = ShortestSharedDrive(lanes, work, start);
    }
    // Save the local shift prefix before replacing it with the shared drive.
    for (auto& [id, load] : hidden) {
      const auto& stream = lanes[load.lane].serial;
      std::copy_n(stream.begin(), load.bits.size(), load.bits.rbegin());
    }
    for (auto& lane : lanes) {
      lane.serial = drive;
      const auto expected = std::move(lane.serial_expected);
      lane.serial_expected.clear();
      size_t pos = 0;
      for (char enable : lane.shift_enable)
        lane.serial_expected += enable == '1' ? expected[pos++] : 'x';
    }
  }

  enum class SharedPathMode { Fixed, OpenSelector, SelectorRetry };

  // A shorter coincident lane retains the shared suffix. A preferred
  // selector value alone cannot rule out a different coincident load.
  static bool RequiredSuffixConflict(const std::string& a,
                                     const std::string& b) {
    for (size_t k = 1; k <= std::min(a.size(), b.size()); ++k) {
      const char x = a[a.size() - k], y = b[b.size() - k];
      if (x != 'x' && y != 'x' && x != y) return true;
    }
    return false;
  }

  ScanStep SharedSubset(const ScanTargets& targets,
                        const std::set<std::string>& participants,
                        const std::map<size_t, std::string>& preserved,
                        const std::map<size_t, std::string>& desired,
                        const std::set<Key>& scope,
                        const PioObservation& observe,
                        size_t* shift_work = nullptr,
                        std::chrono::steady_clock::time_point start = {},
                        SharedPathMode mode = SharedPathMode::Fixed) {
    const bool selector_path = mode != SharedPathMode::Fixed;
    const bool open = mode == SharedPathMode::OpenSelector;
    std::vector<std::string> required_streams;
    const auto reject = [] {
      throw ScheduleLimit("no schedule for shared TAP subset");
    };
    const auto ineligible = [&] {
      // Ineligible selector paths defer to the original solver.
      if (selector_path) throw UnsupportedSelectorPath{};
      reject();
    };
    ScanStep step;
    step.together = true;
    std::map<size_t, ScanControl> controls;
    std::vector<std::pair<BitReference, ScanLane>> lanes;
    struct Capture {
      std::string lane;
      size_t id;
      bool inverted;
      size_t offset;
      std::string bits;
      size_t index, cursor = 0;
    };
    std::vector<Capture> captures;
    std::map<size_t, HiddenLoad> hidden_loads;
    std::set<size_t> physical;
    std::set<size_t> modes, active;
    for (const auto& [name, tap] : netlist_.taps) {
      if (!modes.insert(tap.pins.at("tap_scan_mode")).second) ineligible();
      if (!participants.count(name)) continue;
      active.insert(tap.instruction_register);
      ConcretePath path;
      try {
        path = RawTapPath(false, false, &name);
      } catch (const std::runtime_error&) {
        if (!selector_path && !targets.groups.empty()) throw;
        // A hidden path may still be accessible via isolated setup.
        ineligible();
      }
      if (path.registers.empty() || !NativeTapControls(path, true, &tap) ||
          (!lanes.empty() && (lanes.front().first.node != path.input.node ||
                              lanes.front().first.index != path.input.index)))
        ineligible();
      if (selector_path) {
        const size_t cost = graph_.size() + path.width;
        if (*shift_work > 1048576 || cost > 1048576 - *shift_work)
          throw ScheduleLimit("shared TAP shift work limit");
        *shift_work += cost;
        if (!DirectSharedPath(path, tap)) throw UnsupportedSelectorPath{};
      }
      const auto loads = SharedPathLoads(path, targets, selector_path);
      const auto output = tap.pins.at("tap_scan_out");
      ScanLane lane{netlist_.nodes[path.input.node].name,
                    netlist_.nodes[output].name,
                    SharedPathStream(path, loads),
                    {}};
      if (open) required_streams.emplace_back();
      bool payload = false;
      for (const auto& [id, suffix] : path.registers) {
        if (!physical.insert(id).second) ineligible();
        const auto& bits = loads.at(id);
        const auto& node = netlist_.nodes[id];
        if (open) {
          if (control_masks_.count(id)) {
            // Native TAP controls hold the route through capture and shift.
            // Only a requested selector may change at the common update.
            const auto current = state_.Value(id);
            if (current.find_first_not_of("01") != std::string::npos ||
                (bits != current && !targets.explicit_goals.count(id)))
              ineligible();
          } else {
            if (!targets.required.count(id)) ineligible();
            payload = true;
          }
          // Solve requires the full resolved load, including controlling
          // fill for slices and X bits. An omitted selector is still free.
          if (targets.required.count(id))
            required_streams.back().append(bits.rbegin(), bits.rend());
          else
            required_streams.back().append(bits.size(), 'x');
        }
        step.loads.emplace(node.name, bits);
        if (targets.required.count(id) ||
            (selector_path && control_masks_.count(id)))
          step.writes.emplace(node.name, bits);
        controls.emplace(id, ScanControl{'1', '0', '0', '1'});
        const auto offset = lane.serial_expected.size();
        const auto read = targets.expected.find(id);
        if (read == targets.expected.end()) {
          lane.serial_expected.append(bits.size(), 'x');
          continue;
        }
        AppendReadScope(node, read->second, scope, &step.expected);
        const auto compare = InvertBits(read->second, suffix);
        lane.serial_expected.append(compare.rbegin(), compare.rend());
        if (observe)
          captures.push_back({name, id, suffix, offset,
                              std::string(bits.size(), 'x'), lanes.size()});
      }
      if (lane.serial.size() != path.width) ineligible();
      if (open && !payload) ineligible();
      if (mode == SharedPathMode::SelectorRetry) {
        if (auto id =
                SharedHiddenHold(tap, path, loads, preserved, *shift_work)) {
          // Only unprotected data may be chosen during the full overwrite.
          // Keep the original reservation for regenerated PDL.
          const auto& mask = preserved.at(*id);
          auto bits = state_.Value(*id);
          if (bits.find_first_not_of("01x") != std::string::npos ||
              Masked(bits, mask) != mask ||
              (control_masks_.count(*id) &&
               bits.find('x') != std::string::npos))
            throw UnsupportedSelectorPath{};
          lane.serial.insert(lane.serial.begin(), bits.rbegin(), bits.rend());
          lane.serial_expected.append(bits.size(), 'x');
          hidden_loads.emplace(*id, HiddenLoad{lanes.size(), std::move(bits)});
          step.extended_holds.emplace(*id, mask);
        }
      }
      lanes.emplace_back(path.input, std::move(lane));
    }
    if (lanes.empty() ||
        !std::includes(physical.begin(), physical.end(),
                       targets.required.begin(), targets.required.end()))
      ineligible();
    const auto& stream = std::max_element(lanes.begin(), lanes.end(),
                                          [](const auto& a, const auto& b) {
                                            return a.second.serial.size() <
                                                   b.second.serial.size();
                                          })
                             ->second.serial;
    if (!NativeTapShape(false, true, stream.size() + 5) ||
        stream.size() > 1048576 / lanes.size()) {
      if (selector_path) throw ScheduleLimit("shared TAP shift work limit");
      reject();
    }
    const bool aligned =
        std::all_of(lanes.begin(), lanes.end(), [&](const auto& entry) {
          const auto& bits = entry.second.serial;
          return stream.compare(stream.size() - bits.size(), bits.size(),
                                bits) == 0;
        });
    if (selector_path &&
        std::none_of(physical.begin(), physical.end(),
                     [&](size_t id) { return control_masks_.count(id); }))
      ineligible();
    if (mode == SharedPathMode::SelectorRetry && aligned) ineligible();
    if (open && !aligned &&
        (required_streams.size() != 2 ||
         !RequiredSuffixConflict(required_streams[0], required_streams[1])))
      ineligible();
    if (!aligned && !shift_work) throw SharedShiftConflict();
    for (auto& [input, lane] : lanes) {
      if (aligned) {
        lane.serial = stream;
        lane.serial_expected.resize(stream.size(), 'x');
      }
      step.lanes.push_back(lane);
    }
    if (!aligned) {
      PlanSharedShifts(
          step.lanes, hidden_loads,
          mode != SharedPathMode::SelectorRetry && targets.expected.empty(),
          *shift_work, start);
      for (size_t i = 0; i < lanes.size(); ++i) lanes[i].second = step.lanes[i];
    }
    auto held = preserved;
    auto run = std::make_unique<TapExecution>(*execution_);
    run->TakeControlEvents();
    run->TakeResetEvents();
    const auto check = [&](const NetworkState& state) {
      CheckPreserved(state, held, desired);
    };
    std::function<void(size_t, const NetworkState&)> sample;
    if (!captures.empty() || !aligned)
      sample = [&](size_t tick, const NetworkState&) {
        if (!aligned) RemainingScanTime(start);
        for (auto& read : captures) {
          if (!aligned && step.lanes[read.index].shift_enable[tick] != '1')
            continue;
          const auto pos = read.cursor++;
          if (pos >= read.offset && pos - read.offset < read.bits.size())
            read.bits[read.bits.size() - 1 - (pos - read.offset)] =
                run->ReadTdo(read.lane);
        }
      };
    const auto [writable, reset] =
        ReplayTapStep(step, lanes, controls, run.get(), check, sample, nullptr,
                      false, {}, {}, &participants);
    const auto events = run->TakeControlEvents();
    if (!run->TakeResetEvents().empty() ||
        events.size() != controls.size() + step.extended_holds.size() ||
        writable != physical)
      reject();
    for (const auto& [id, ir] : register_taps_) {
      const bool hidden = step.extended_holds.count(id);
      if (controls.count(id) || hidden) {
        // Update consumes the shift contents. The following idle edge
        // invalidates that shadow, so compare the sampled control event.
        const auto bits = run->State().Value(id);
        if (!events.count(id) || events.at(id) != bits ||
            (hidden ? hidden_loads.at(id).bits != bits
                    : step.loads.at(netlist_.nodes[id].name) != bits))
          reject();
      } else if (run->State().Value(id) != state_.Value(id) ||
                 (!active.count(ir) &&
                  run->State().Value(id, true) != state_.Value(id, true)))
        reject();
    }
    if (open || !aligned) RemainingScanTime(start);
    for (const auto& read : captures) {
      const auto target =
          ResolvePdlTarget(netlist_, netlist_.nodes[read.id].name);
      observe(target.bits, InvertBits(read.bits, read.inverted));
    }
    for (auto id : physical) fill_[id] = step.loads.at(netlist_.nodes[id].name);
    state_.Restore(run->State());
    execution_ = std::move(run);
    return step;
  }

  // AddScanGoals inserts defaults after it records the explicit group.
  // Only an otherwise idle owner may be restored independently.
  std::set<size_t> RestorationOnly(const ScanTargets& targets) const {
    std::set<size_t> result, busy;
    for (size_t id : targets.required) {
      const auto owner = register_taps_.find(id);
      if (owner == register_taps_.end()) return {};
      if (end_states_.count(id) && targets.goals.count(id) &&
          !targets.explicit_goals.count(id) && !targets.expected.count(id))
        result.insert(id);
      else
        busy.insert(owner->second);
    }
    for (size_t id : result)
      if (busy.count(register_taps_.at(id))) return {};
    return result;
  }

  std::vector<ScanStep> SharedApply(
      const std::vector<Operation>& operations, const ScanTargets& targets,
      bool together, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, const std::set<Key>& scope,
      const PioObservation& observe,
      std::chrono::steady_clock::time_point start) {
    if (!together || end_states_.empty() || targets.explicit_goals.empty() ||
        !targets.expected.empty() || !targets.groups.count({kMissing, false}) ||
        !targets.port_goals.empty() || !targets.data_reads.empty() ||
        !targets.port_drivers.empty())
      return SharedAccess(operations, targets, together, preserved, desired,
                          scope, observe, start);

    const auto idle = RestorationOnly(targets);
    // The joint write also covers any AccessTogether alias contained
    // within it. Never split an alias member out as idle cleanup.
    if (idle.empty() ||
        targets.required.size() !=
            idle.size() + targets.explicit_goals.size() ||
        std::any_of(targets.groups.begin(), targets.groups.end(),
                    [&](const auto& entry) {
                      const auto& members = entry.second.members;
                      return !std::includes(targets.explicit_goals.begin(),
                                            targets.explicit_goals.end(),
                                            members.begin(), members.end());
                    }))
      return SharedAccess(operations, targets, together, preserved, desired,
                          scope, observe, start);

    std::set<size_t> owners;
    for (auto id : targets.required) owners.insert(register_taps_.at(id));
    if (owners.size() == netlist_.taps.size() &&
        (!stil_ || !stil_->HasDifferentTimeplates())) {
      try {
        return SharedAccess(operations, targets, true, preserved, desired,
                            scope, observe, start);
      } catch (const ScheduleLimit&) {
        // A cleanup load can conflict with a requested bit on the shared pin.
        RemainingScanTime(start);
      }
    }
    ScanTargets cleanup, group = targets;
    for (auto id : idle) {
      cleanup.required.insert(id);
      cleanup.goals.insert(group.goals.extract(id));
      group.required.erase(id);
    }
    Impl trial(*this);
    auto steps = trial.SharedAccess(operations, cleanup, false, preserved,
                                    preserved, {}, {}, start);
    // A standalone cleanup apply would also restore a pending bit on
    // an explicit owner. Let the group infer these clocks on replay.
    const bool implicit = trial.NeedsEndState(end_states_);
    auto final = trial.SharedAccess(operations, group, true, preserved, desired,
                                    scope, {}, start);
    if (steps.size() + final.size() > kMaxSteps ||
        trial.NeedsEndState(EndGoals(operations)))
      throw ScheduleLimit("unresolved shared TAP restoration");
    if (implicit) {
      for (auto& step : steps) {
        step.implicit_setup = true;
        final.back().extended_holds.merge(step.extended_holds);
      }
    }
    steps.insert(steps.end(), std::make_move_iterator(final.begin()),
                 std::make_move_iterator(final.end()));
    state_.Restore(trial.state_);
    fill_ = std::move(trial.fill_);
    execution_ = std::move(trial.execution_);
    return steps;
  }

  bool SameCaptureSource(const NetworkState& trial,
                         const std::set<Key>& scope) const {
    for (const auto& [id, index] : scope) {
      const auto& node = netlist_.nodes[id];
      const auto capture = node.inputs.find("CaptureSource");
      if (capture == node.inputs.end()) continue;
      const auto& bit = capture->second.at(Offset(node, index));
      if (state_.Read(bit) != trial.Read(bit)) return false;
    }
    return true;
  }

  std::optional<std::vector<ScanStep>> PrepareSharedLane(
      const std::string& lane, const std::string& code,
      const std::map<size_t, std::string>& preserved) {
    const auto& tap = netlist_.taps.at(lane);
    const auto ir = tap.instruction_register;
    auto prep =
        TryNativeTapScan({{ir, code}}, {{ir, tap.bsdl.capture}}, {ir}, false,
                         preserved, preserved, false, {}, {}, &lane);
    // Explicit IR applies restore pending defaults before the data access.
    if (prep && NeedsEndState(end_states_)) prep->front().implicit_setup = true;
    return prep;
  }

  std::vector<ScanStep> PrepareSharedGroup(
      const std::vector<Operation>& setup, bool joint,
      const std::map<size_t, std::string>& codes,
      const std::map<size_t, std::string>& preserved,
      std::chrono::steady_clock::time_point start) {
    if (joint) {
      auto prepare = setup;
      for (const auto& [ir, bits] : codes) {
        prepare.push_back({"iRead",
                           {netlist_.nodes[ir].name,
                            "0b" + instruction_registers_.at(ir)->bsdl.capture},
                           setup.front().origin,
                           {}});
      }
      return Solve(prepare, true, 1, {}, false, preserved, false, true, {},
                   false, {}, nullptr, false, start);
    }
    if (codes.size() >= kMaxSteps)
      throw ScheduleLimit("shared TAP instruction step limit");
    std::vector<ScanStep> steps;
    for (const auto& [lane, tap] : netlist_.taps) {
      if (!codes.count(tap.instruction_register)) continue;
      RemainingScanTime(start);
      auto prep = PrepareSharedLane(lane, codes.at(tap.instruction_register),
                                    preserved);
      if (!prep) throw ScheduleLimit("unresolved shared TAP preparation");
      steps.push_back(std::move(prep->front()));
    }
    return steps;
  }

  void CommitShared(Impl& trial, std::vector<ScanStep>& steps,
                    const std::map<size_t, std::string>& preserved,
                    const std::map<size_t, std::string>& end) {
    if (trial.NeedsEndState(end))
      throw ScheduleLimit("unresolved shared TAP restoration");
    // Implicit instructions are selected again on PDL replay. Keep the
    // bits that constrained their selection through the emitted apply.
    for (const auto& step : steps) {
      if (!step.implicit_setup || !step.instruction) continue;
      for (const auto& [name, bits] : step.loads) {
        const auto ir = netlist_.node_ids.at(name);
        if (preserved.count(ir)) {
          auto emitted =
              std::find_if(steps.rbegin(), steps.rend(),
                           [](const ScanStep& s) { return !s.implicit_setup; });
          if (emitted == steps.rend())
            throw ScheduleLimit("unresolved shared TAP restoration");
          emitted->extended_holds.emplace(ir, preserved.at(ir));
        }
      }
    }
    state_.Restore(trial.state_);
    fill_ = std::move(trial.fill_);
    execution_ = std::move(trial.execution_);
  }

  struct BlockedOrder {
    std::vector<size_t> choices;
    size_t prefix_steps;
  };

  std::optional<std::vector<ScanStep>> ScheduleSharedGroups(
      const std::vector<Operation>& operations, const ScanTargets& targets,
      bool together, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, const std::set<Key>& scope,
      const PioObservation& observe,
      std::chrono::steady_clock::time_point start) {
    // Rebuild the prefix on a fresh trial. Its successful unchanged-fill
    // reads and batches must consume the same obligations before the retry.
    std::vector<size_t> order;
    std::optional<BlockedOrder> blocked;
    bool replay = false;
    size_t work = 0;
    for (size_t attempt = 0; attempt < kMaxSteps; ++attempt) {
      RemainingScanTime(start);
      auto plan =
          TrySharedOrder(operations, targets, together, preserved, desired,
                         scope, observe, start, work, order, blocked, replay);
      if (plan || replay) return plan;
      if (order.empty()) {
        if (!blocked) return {};
        order = std::move(blocked->choices);
        replay = true;
      }
    }
    throw ScheduleLimit("unresolved shared TAP order within retry limit");
  }

  std::optional<std::vector<ScanStep>> TrySharedOrder(
      const std::vector<Operation>& operations, const ScanTargets& targets,
      bool together, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, const std::set<Key>& scope,
      const PioObservation& observe,
      std::chrono::steady_clock::time_point start, size_t& work,
      std::vector<size_t>& order, std::optional<BlockedOrder>& blocked,
      bool replay) {
    if (targets.required.size() > kMaxSteps) return {};
    const auto cleanup = RestorationOnly(targets);
    if (NeedsEndState(end_states_) && cleanup.empty()) return {};
    std::map<size_t, std::string> lanes;
    std::map<std::string, std::set<size_t>> owners;
    for (const auto& [name, tap] : netlist_.taps)
      for (auto id : targets.required)
        if (register_taps_.at(id) == tap.instruction_register) {
          if (instruction_registers_.count(id) || control_masks_.count(id))
            return {};
          lanes.emplace(id, name);
          owners[name].insert(id);
        }

    bool joint = false;
    auto setup = PrepareInstructions(targets.required, operations, preserved,
                                     &joint, &work);
    std::map<size_t, std::string> codes;
    for (const auto& op : setup)
      codes.emplace(netlist_.node_ids.at(op.arguments[0]),
                    op.arguments[1].substr(2));
    Impl trial(*this);
    auto steps = trial.PrepareSharedGroup(
        setup,
        joint && cleanup.empty() &&
            (!stil_ || !stil_->HasDifferentTimeplates()),
        codes, preserved, start);
    std::map<std::string, std::map<size_t, std::string>> loads;
    std::map<std::string, std::string> streams;
    for (const auto& [lane, requested] : owners) {
      const auto path = trial.RawTapPath(false, false, &lane);
      auto physical = trial.SharedPathLoads(path, targets);
      for (auto id : requested)
        if (!physical.count(id))
          throw ScheduleLimit("target outside shared TAP data path");
      streams.emplace(lane, SharedPathStream(path, physical));
      loads.emplace(lane, std::move(physical));
    }

    std::vector<std::pair<std::vector<BitReference>, std::string>> samples;
    const auto collect = [&](const auto& bits, const auto& data) {
      if (observe) samples.emplace_back(bits, data);
    };
    // A common capture does not require the subsequent writes to share
    // an update. Merge overlapping obligations separately for each kind.
    using Groups = std::map<size_t, std::set<size_t>>;
    const auto join = [](Groups& groups, const std::set<size_t>& members) {
      std::set<size_t> joined = members;
      for (auto id : members) {
        const auto& prior = groups[id];
        joined.insert(prior.begin(), prior.end());
      }
      for (auto id : joined) groups[id] = joined;
    };
    Groups writes, captures;
    for (auto id : targets.explicit_goals) writes[id].insert(id);
    for (const auto& [key, group] : targets.groups) {
      for (auto id : group.members)
        if (!lanes.count(id) || cleanup.count(id)) return {};
      join(group.read ? captures : writes, group.members);
    }
    for (const auto& [id, bits] : targets.expected) captures[id].insert(id);
    // Prefer a single capture and update wherever the streams permit it.
    const auto combined = [&] {
      auto groups = writes;
      for (const auto& [id, members] : captures)
        if (id == *members.begin()) join(groups, members);
      // A scan updates all storage on that owner's selected path.
      for (const auto& [lane, requested] : owners) {
        if (requested.size() < 2) continue;
        std::set<size_t> active;
        for (auto id : requested)
          if (groups.count(id)) active.insert(id);
        join(groups, active);
      }
      return groups;
    };
    auto groups = combined();

    auto remaining = scope;
    auto pending = targets.required;
    for (auto id : cleanup) pending.erase(id);
    auto reads = targets.expected;
    const auto participants_for = [&](const std::set<size_t>& members) {
      std::set<std::string> result;
      for (auto id : members) result.insert(lanes.at(id));
      return result;
    };
    std::vector<size_t> chosen;
    size_t branch = 0;
    const auto retry = [&] {
      if (replay) return false;
      if (!branch) {
        order.clear();
        return blocked.has_value();
      }
      chosen.resize(branch);
      ++chosen.back();
      order = std::move(chosen);
      return true;
    };
    const auto cost = EventWorkSize();
    const bool skew = stil_ && stil_->HasDifferentTimeplates();
    bool independent = false;
    const auto run = [&](const std::set<size_t>& members, bool read_only) {
      ScanTargets action;
      const auto participants = participants_for(members);
      if (read_only)
        for (const auto& lane : participants)
          for (const auto& [id, bits] : loads.at(lane))
            if (trial.WriteFill(id) != trial.state_.Value(id))
              throw ScheduleLimit("shared TAP read changes transit storage");
      for (auto id : members) {
        action.required.insert(id);
        action.goals.emplace(id, read_only ? trial.WriteFill(id)
                                           : loads.at(lanes.at(id)).at(id));
        if (reads.count(id)) action.expected.emplace(id, reads.at(id));
      }
      if (participants.size() > 1) {
        steps.push_back(
            trial.SharedSubset(action, participants, preserved, desired, scope,
                               collect, independent ? &work : nullptr, start));
      } else {
        auto scan = trial.TryNativeTapScan(
            action.goals, action.expected, members,
            together && !read_only &&
                targets.explicit_goals.count(*members.begin()),
            preserved, desired, false, {}, collect, &*participants.begin());
        if (!scan) throw ScheduleLimit("unresolved shared TAP data access");
        auto& step = scan->front();
        OmitSharedTransit(step, members);
        step.expected.clear();
        for (const auto& [id, bits] : action.expected)
          AppendReadScope(netlist_.nodes[id], bits, scope, &step.expected);
        steps.push_back(std::move(step));
      }
      for (auto id : members) {
        if (!read_only || !writes.count(id)) pending.erase(id);
        reads.erase(id);
        captures.erase(id);
      }
      for (auto it = remaining.begin(); it != remaining.end();)
        if (members.count(it->first))
          it = remaining.erase(it);
        else
          ++it;
    };

    while (!pending.empty()) {
      RemainingScanTime(start);
      if (steps.size() >= kMaxSteps ||
          !SameCaptureSource(trial.state_, remaining)) {
        if (retry()) return {};
        throw ScheduleLimit("unresolved shared TAP capture order");
      }
      const auto safe = [&](const std::set<size_t>& members) {
        work += cost + remaining.size();
        if (work > 1048576)
          throw ScheduleLimit("shared TAP dependency work limit");
        auto projected = trial.state_;
        for (const auto& lane : participants_for(members))
          for (const auto& [reg, bits] : loads.at(lane))
            projected.SetRegister(reg, bits, bits);
        auto later = remaining;
        for (auto it = later.begin(); it != later.end();)
          if (members.count(it->first))
            it = later.erase(it);
          else
            ++it;
        return SameCaptureSource(projected, later);
      };
      std::set<size_t> candidate;
      const auto first =
          chosen.size() < order.size() ? order[chosen.size()] : 0;
      for (auto it = pending.lower_bound(first); it != pending.end(); ++it) {
        const auto& members = groups.at(*it);
        if (*members.begin() == *it && safe(members)) {
          candidate = members;
          chosen.push_back(*it);
          // Once captures are complete, permuting disjoint writes
          // cannot resolve a stream conflict within a required group.
          if (!remaining.empty() &&
              std::any_of(std::next(it), pending.end(), [&](size_t id) {
                return *groups.at(id).begin() == id;
              }))
            branch = chosen.size();
          break;
        }
      }
      if (candidate.empty() && first) {
        if (retry()) return {};
        throw ScheduleLimit("unresolved shared TAP capture order");
      }
      // Several independent cycles can require different data on TDI.
      // Each possible longest stream determines one compatible batch.
      if (candidate.empty() && pending.size() > 2) {
        std::vector<std::set<size_t>> batches;
        std::set<std::pair<std::string, size_t>> tried;
        for (auto seed : pending) {
          const auto& stream = streams.at(lanes.at(seed));
          const auto clock = [&](size_t id) {
            return netlist_.taps.at(lanes.at(id)).pins.at("tap_scan_clock");
          };
          if (!tried.emplace(stream, skew ? clock(seed) : kMissing).second)
            continue;
          std::set<size_t> batch;
          for (auto id : pending) {
            const auto& members = groups.at(id);
            if (*members.begin() != id) continue;
            if (std::all_of(members.begin(), members.end(), [&](auto member) {
                  const auto& bits = streams.at(lanes.at(member));
                  work += bits.size();
                  if (work > 1048576)
                    throw ScheduleLimit("shared TAP dependency work limit");
                  return bits.size() <= stream.size() &&
                         stream.compare(stream.size() - bits.size(),
                                        bits.size(), bits) == 0 &&
                         (!skew || !stil_->HasDifferentTimeplates(
                                       {clock(seed), clock(member)}));
                }))
              batch.insert(members.begin(), members.end());
          }
          if (batch.size() > 1 && batch.count(seed) &&
              std::find(batches.begin(), batches.end(), batch) == batches.end())
            batches.push_back(std::move(batch));
        }
        std::stable_sort(
            batches.begin(), batches.end(),
            [](const auto& a, const auto& b) { return a.size() > b.size(); });
        for (const auto& batch : batches)
          if (safe(batch)) {
            candidate = batch;
            break;
          }
      }
      if (candidate.empty()) candidate = pending;
      independent = replay && steps.size() >= blocked->prefix_steps;
      bool mismatch = false;
      try {
        run(candidate, false);
        continue;
      } catch (const SharedShiftConflict&) {
        mismatch = true;
      } catch (const ScheduleLimit&) {
        RemainingScanTime(start);
        if (independent || candidate.size() == 1) throw;
      }
      // Consume one whole capture group with unchanged fill. A successful
      // scan removes its capture obligation but leaves all writes intact.
      bool sampled = false;
      for (auto id : candidate) {
        if (!captures.count(id) || id != *captures.at(id).begin()) continue;
        const auto members = captures.at(id);
        work += cost + members.size();
        if (work > 1048576)
          throw ScheduleLimit("shared TAP dependency work limit");
        if (!std::all_of(members.begin(), members.end(), [&](size_t member) {
              return trial.WriteFill(member) == trial.state_.Value(member);
            }))
          continue;
        try {
          run(members, true);
          sampled = true;
          break;
        } catch (const ScheduleLimit&) {
          if (independent) throw;
          RemainingScanTime(start);
        }
      }
      if (!sampled) {
        // Revisit the first blocked stream only after ordinary orders fail.
        if (mismatch && !blocked) blocked = BlockedOrder{chosen, steps.size()};
        if (retry()) return {};
        throw ScheduleLimit("unresolved shared TAP capture cycle");
      }
      groups = combined();
    }
    if (!cleanup.empty() || trial.NeedsEndState(end_states_)) {
      // A separate apply restores the driver early. Rebuild one logical
      // request from the resolved bits, keeping aliases and the original
      // grouping. Physical fill on a reader is not a joint write.
      for (auto& step : steps)
        if (!step.instruction) step.implicit_setup = true;
      auto& logical = steps.back();
      logical.implicit_setup = false;
      logical.together = together;
      logical.writes.clear();
      logical.expected.clear();
      for (const auto& op : operations) {
        const bool read = op.command == "iRead";
        const auto& name = op.arguments.front();
        const auto& values = read ? targets.expected : targets.goals;
        std::string bits;
        for (const auto& bit : ResolvePdlTarget(netlist_, name).bits) {
          if (!values.count(bit.node))
            throw ScheduleLimit("unresolved shared TAP replay target");
          char value = values.at(bit.node).at(
              Offset(netlist_.nodes[bit.node], bit.index));
          if (bit.inverted && value != 'x') value = value == '0' ? '1' : '0';
          bits += value;
        }
        (read ? logical.expected : logical.writes)[name] = std::move(bits);
      }
      for (auto id : cleanup) {
        RemainingScanTime(start);
        if (steps.size() >= kMaxSteps)
          throw ScheduleLimit("shared TAP cleanup step limit");
        run({id}, false);
        steps.back().implicit_setup = true;
      }
    }
    CommitShared(trial, steps, preserved, EndGoals(operations));
    for (const auto& [bits, data] : samples) observe(bits, data);
    return steps;
  }

  // Replay infers fixed transit fill from the same state. Keep those bits
  // in the physical load without adding logical targets to a joint write.
  void OmitSharedTransit(ScanStep& step,
                         const std::set<size_t>& required) const {
    for (const auto& [name, bits] : step.loads) {
      const auto id = netlist_.node_ids.at(name);
      if (!required.count(id) && !control_masks_.count(id) &&
          !instruction_registers_.count(id) && !tap_data_registers_.count(id))
        step.writes.erase(name);
    }
  }

  // The all-owner solver assumes coincident shifts. Keep that path unless
  // fixed data streams demonstrably disagree on a shared suffix.
  bool SharedStreamMismatch(const ScanTargets& targets,
                            const std::set<std::string>& participants) {
    std::string longest;
    bool conflict = false;
    std::set<size_t> covered;
    for (const auto& name : participants) {
      try {
        const auto path = RawTapPath(false, false, &name);
        const auto loads = SharedPathLoads(path, targets);
        for (const auto& [id, bits] : loads) covered.insert(id);
        auto stream = SharedPathStream(path, loads);
        if (stream.size() > longest.size()) longest.swap(stream);
        if (longest.compare(longest.size() - stream.size(), stream.size(),
                            stream))
          conflict = true;
      } catch (const std::runtime_error&) {
        // Dynamic and non-data paths still need the general solver.
        return false;
      }
    }
    return conflict &&
           std::includes(covered.begin(), covered.end(),
                         targets.required.begin(), targets.required.end());
  }

  std::vector<ScanStep> SharedAccess(
      const std::vector<Operation>& operations, const ScanTargets& targets,
      bool together, const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired, const std::set<Key>& scope,
      const PioObservation& observe,
      std::chrono::steady_clock::time_point start) {
    const auto unsupported = [] {
      throw std::runtime_error(
          "shared TAP input requires one raw scan per apply or compatible "
          "logical accesses on isolated TAPs");
    };
    std::map<size_t, std::set<size_t>> owners;
    for (size_t id : targets.required) {
      const auto owner = register_taps_.find(id);
      if (owner == register_taps_.end()) unsupported();
      owners[owner->second].insert(id);
    }
    if (owners.empty() || !targets.port_goals.empty() ||
        !targets.data_reads.empty() || !targets.port_drivers.empty())
      unsupported();
    const bool all = owners.size() == netlist_.taps.size();
    const bool simultaneous =
        all && (!stil_ || !stil_->HasDifferentTimeplates());
    const bool writes = targets.expected.empty();
    // Keep the isolated peer path for reads through longer scan chains.
    const bool peer_read =
        owners.size() == 2 && !together && targets.groups.empty() &&
        targets.required.size() == 2 && targets.expected.size() == 1 &&
        !instruction_registers_.count(targets.expected.begin()->first) &&
        RestorationOnly(targets).size() == 1;
    const bool alias_group = std::any_of(
        targets.groups.begin(), targets.groups.end(),
        [](const auto& group) { return group.first.first != kMissing; });
    if (owners.size() > 1 && !peer_read &&
        ((!writes && (!together || targets.explicit_goals.size() <
                                       targets.required.size())) ||
         (alias_group && !all && !together))) {
      if (auto plan =
              ScheduleSharedGroups(operations, targets, together, preserved,
                                   desired, scope, observe, start))
        return std::move(*plan);
    }
    if (owners.size() > 1 && !writes && !peer_read) {
      for (const auto& [ir, members] : owners)
        if (std::none_of(members.begin(), members.end(),
                         [&](size_t id) { return targets.goals.count(id); }))
          unsupported();
    }
    // With identical preparation, one joint DR frame strictly beats one
    // per owner. Keep aliases, control writes and defaults out of this trial.
    const bool direct = !all && owners.size() > 1 &&
                        targets.required == targets.explicit_goals;
    const bool optional =
        direct && writes && !together && targets.groups.empty() &&
        end_states_.empty() && operations.size() == targets.required.size() &&
        std::all_of(
            operations.begin(), operations.end(), [&](const Operation& op) {
              const auto id = netlist_.node_ids.find(op.arguments.front());
              return op.command == "iWrite" && id != netlist_.node_ids.end() &&
                     targets.required.count(id->second) &&
                     !control_masks_.count(id->second);
            });
    const bool subset = optional || (direct && together &&
                                     targets.groups.count({kMissing, false}));
    if (owners.size() > 1 && ((!writes && !together && !peer_read) ||
                              (together && !simultaneous && !subset)))
      unsupported();
    bool joint_setup = false;
    size_t selector_work = 0;
    const auto setup = PrepareInstructions(
        targets.required, operations, preserved, &joint_setup, &selector_work);
    const auto open = [&](Impl& trial, const std::string& lane,
                          std::vector<ScanStep>& steps) {
      if (!writes) return;
      RemainingScanTime(start);
      const auto ir = netlist_.taps.at(lane).instruction_register;
      std::set<size_t> opened;
      while (auto step = trial.OpenSharedSelector(
                 lane, owners.at(ir), preserved, selector_work, opened)) {
        RemainingScanTime(start);
        if (trial.NeedsEndState(end_states_)) unsupported();
        // A hidden branch can still receive Update-DR. Do not let setup
        // establish a known new data bit before its simultaneous peer.
        if (together && owners.size() > 1) {
          for (size_t id : owners.at(ir)) {
            const auto before = state_.Value(id);
            const auto after = trial.state_.Value(id);
            for (size_t i = 0; i < after.size(); ++i)
              if (after[i] != 'x' && after[i] != before[i])
                throw ScheduleLimit(
                    "shared selector changes grouped data early");
          }
        }
        steps.push_back(std::move(*step));
        if (steps.size() >= kMaxSteps) unsupported();
      }
    };
    const bool fixed_group =
        together && simultaneous && targets.required == targets.explicit_goals;
    std::set<std::string> participants;
    if (subset || fixed_group)
      for (const auto& [lane, tap] : netlist_.taps)
        if (owners.count(tap.instruction_register)) participants.insert(lane);
    const bool selector_pair =
        fixed_group && writes && participants.size() == 2 &&
        end_states_.empty() && overrides_.broadcast.empty() &&
        overrides_.pins.empty();
    const auto joint_scan = [&](Impl& trial) {
      std::vector<ScanStep> steps;
      try {
        steps = trial.Solve(operations, true, 1, {}, false, preserved, true,
                            true, {}, false, observe, &state_, false, start);
      } catch (const CoincidentMiss& miss) {
        if (!selector_pair) throw;
        RemainingScanTime(start);
        try {
          steps.push_back(trial.SharedSubset(
              targets, participants, preserved, desired, scope, {},
              &selector_work, start, SharedPathMode::SelectorRetry));
        } catch (const UnsupportedSelectorPath&) {
          throw miss;
        }
      }
      for (auto& step : steps) OmitSharedTransit(step, targets.required);
      return steps;
    };
    const bool independent = fixed_group && setup.empty() &&
                             SharedStreamMismatch(targets, participants);
    // An already selected explicit group needs no speculative scheduler copy.
    if (together && simultaneous && setup.empty() && !independent &&
        (!writes ||
         std::none_of(netlist_.taps.begin(), netlist_.taps.end(),
                      [&](const auto& item) {
                        return SharedSelector(
                                   item.first,
                                   owners.at(item.second.instruction_register),
                                   state_, preserved, selector_work)
                            .has_value();
                      }))) {
      // An already visible path needs no symbolic setup. Prove the
      // joint frame directly before spending the scan deadline on Solve.
      if (selector_pair && targets.direct_writes && preserved.empty()) {
        try {
          return {SharedSubset(targets, participants, preserved, desired, scope,
                               {}, &selector_work, start,
                               SharedPathMode::OpenSelector)};
        } catch (const UnsupportedSelectorPath&) {
          // The solver may choose a different selector value.
        } catch (const ScheduleLimit&) {
          RemainingScanTime(start);
        }
      }
      return joint_scan(*this);
    }
    std::map<size_t, std::string> codes;
    for (const auto& op : setup)
      codes.emplace(netlist_.node_ids.at(op.arguments[0]),
                    op.arguments[1].substr(2));
    const auto end = EndGoals(operations);
    // Group only matching waveforms. The existing one-frame solver enforces
    // the same TDI on every coincident edge, including any leading clocks.
    if ((simultaneous && (end.empty() || together)) || subset) {
      Impl trial(*this);
      try {
        auto steps = trial.PrepareSharedGroup(setup, joint_setup && end.empty(),
                                              codes, preserved, start);
        if (subset || independent ||
            (fixed_group && !setup.empty() &&
             trial.SharedStreamMismatch(targets, participants))) {
          RemainingScanTime(start);
          if (!SameCaptureSource(trial.state_, scope))
            throw ScheduleLimit("shared TAP setup changes a requested capture");
          std::vector<std::pair<std::vector<BitReference>, std::string>>
              samples;
          PioObservation collect;
          if (observe)
            collect = [&](const auto& bits, const auto& data) {
              samples.emplace_back(bits, data);
            };
          steps.push_back(trial.SharedSubset(
              targets, participants, preserved, desired, scope, collect,
              together ? &selector_work : nullptr, start));
          CommitShared(trial, steps, preserved, end);
          for (const auto& [bits, data] : samples) observe(bits, data);
          return steps;
        }
        for (const auto& [lane, tap] : netlist_.taps) open(trial, lane, steps);
        auto final = joint_scan(trial);
        steps.insert(steps.end(), std::make_move_iterator(final.begin()),
                     std::make_move_iterator(final.end()));
        CommitShared(trial, steps, preserved, end);
        return steps;
      } catch (const ScheduleLimit&) {
        if (together) throw;
      }
    }
    // Keep the common update when all lanes agree. Otherwise an alias
    // may still share one update while independent writers run separately.
    if (all && owners.size() > 1 && alias_group && writes && !together) {
      if (auto plan =
              ScheduleSharedGroups(operations, targets, together, preserved,
                                   desired, scope, observe, start))
        return std::move(*plan);
    }
    if (owners.size() > 1 && (together || !targets.groups.empty()))
      unsupported();
    if (owners.size() + codes.size() > kMaxSteps) unsupported();
    std::vector<std::string> lanes;
    for (const auto& [name, tap] : netlist_.taps)
      if (owners.count(tap.instruction_register)) lanes.push_back(name);
    // Restore outstanding defaults before exposing another apply boundary.
    const auto pending = [&](const std::string& lane) {
      const auto ir = netlist_.taps.at(lane).instruction_register;
      for (auto id : owners.at(ir))
        if (end_states_.count(id) && NeedsEndState({{id, end_states_.at(id)}}))
          return true;
      return false;
    };
    if (!end.empty())
      std::stable_partition(lanes.begin(), lanes.end(), pending);
    // No operation can move past a capture, alias group or apply boundary.
    for (int order = 0; order < (lanes.size() > 1 ? 2 : 1); ++order) {
      if (order) std::reverse(lanes.begin(), lanes.end());
      Impl trial(*this);
      std::vector<ScanStep> steps;
      std::vector<std::pair<std::vector<BitReference>, std::string>> samples;
      PioObservation collect;
      // A logical read records a comparison even if no modeled readback
      // was requested. Only the instruction setup verifies a fixed value.
      if (!writes)
        collect = [&](const auto& bits, const auto& data) {
          if (observe) samples.emplace_back(bits, data);
        };
      bool valid = true, captured = false;
      const std::map<size_t, std::string> no_reads;
      for (const auto& lane : lanes) {
        const auto& tap = netlist_.taps.at(lane);
        const auto ir = tap.instruction_register;
        if (codes.count(ir)) {
          RemainingScanTime(start);
          auto prep = trial.PrepareSharedLane(lane, codes.at(ir), preserved);
          if (!prep) {
            valid = false;
            break;
          }
          steps.push_back(std::move(prep->front()));
        }
        const bool reading =
            !writes && (!peer_read ||
                        owners.at(ir).count(targets.expected.begin()->first));
        if (reading && !SameCaptureSource(trial.state_, scope)) {
          if (!peer_read)
            throw ScheduleLimit(
                "shared TAP setup changes a requested capture; "
                "reachability not proved");
          valid = false;
          break;
        }
        open(trial, lane, steps);
        if (steps.size() >= kMaxSteps) unsupported();
        std::map<size_t, std::string> loads;
        for (auto id : owners.at(ir))
          if (targets.goals.count(id)) loads.emplace(id, targets.goals.at(id));
        RemainingScanTime(start);
        auto scan = trial.TryNativeTapScan(
            loads, reading ? targets.expected : no_reads, owners.at(ir),
            together, preserved, desired, false, {},
            reading ? collect : PioObservation{}, &lane);
        if (!scan) {
          valid = false;
          break;
        }
        auto& step = scan->front();
        auto expected = std::exchange(step.expected, {});
        for (const auto& [name, bits] : expected)
          AppendReadScope(netlist_.nodes[netlist_.node_ids.at(name)], bits,
                          scope, &step.expected);
        OmitSharedTransit(step, owners.at(ir));
        // A following lane can still be part of this override or cleanup.
        step.defer_apply = !peer_read && lane != lanes.back() &&
                           trial.NeedsEndState(end_states_);
        if (peer_read && reading) {
          // Keep transit fill in the physical load. Regeneration infers it
          // from the same state without adding another requested register.
          const auto& target =
              netlist_.nodes[targets.expected.begin()->first].name;
          for (const auto& [name, bits] : step.loads)
            if (name != target) step.writes.erase(name);
          captured = true;
        } else if (peer_read) {
          // Avoid restoring twice after a read or prematurely restoring
          // the read owner when both defaults are pending.
          step.implicit_setup = captured || trial.NeedsEndState(end_states_);
        }
        steps.push_back(std::move(step));
      }
      if (!valid) continue;
      CommitShared(trial, steps, preserved, end);
      for (const auto& [bits, data] : samples) observe(bits, data);
      return steps;
    }
    throw ScheduleLimit("no isolated shared TAP scan; reachability not proved");
  }

  std::vector<std::string> SharedOpcodes(
      const std::string& name, const std::set<size_t>& needed,
      const std::map<size_t, std::string>& preserved, size_t& work,
      bool* reuse = nullptr) {
    const auto& tap = netlist_.taps.at(name);
    const auto ready = [&](const NetworkState& snapshot) {
      std::set<size_t> active;
      for (size_t root : roots_) {
        try {
          for (const auto& [id, inverted] :
               TraceSerialPath(snapshot, root, false).registers) {
            active.insert(id);
          }
        } catch (const std::runtime_error&) {
          // Other lanes can still need joint preparation.
        }
      }
      return std::all_of(needed.begin(), needed.end(),
                         [&](size_t id) { return active.count(id); });
    };
    std::vector<std::string> choices, gated;
    const auto hold = preserved.find(tap.instruction_register);
    for (const auto& [instruction, output] : tap.scan_returns) {
      for (const auto& code : tap.bsdl.opcodes.at(instruction)) {
        work += netlist_.nodes.size();
        if (work > 1048576) break;
        if (code.find_first_not_of("01") != std::string::npos) continue;
        if (hold != preserved.end() &&
            Masked(code, hold->second) != hold->second)
          continue;
        NetworkState preview(state_);
        for (const auto& [ir, owner] : instruction_registers_) {
          preview.SetTapOutput(owner->ir_select, '0');
        }
        preview.SetRegister(tap.instruction_register,
                            preview.Value(tap.instruction_register, true),
                            code);
        if (!ready(preview)) {
          if (shared_tap_input_ &&
              SharedSelector(name, needed, preview, preserved, work))
            gated.push_back(code);
          continue;
        }
        choices.push_back(code);
        if (!shared_tap_input_) return choices;
      }
      if (work > 1048576) break;
    }
    if (choices.empty()) {
      if (reuse)
        *reuse =
            std::find(gated.begin(), gated.end(),
                      state_.Value(tap.instruction_register)) != gated.end();
      choices = std::move(gated);
    }
    std::sort(choices.begin(), choices.end());
    return choices;
  }

  std::vector<Operation> PrepareInstructions(
      const std::set<size_t>& required,
      const std::vector<Operation>& operations,
      const std::map<size_t, std::string>& preserved = {},
      bool* joint = nullptr, size_t* shared_work = nullptr) {
    std::map<size_t, std::vector<std::string>> options;
    std::vector<Operation> preparation;
    std::set<size_t> reusable;
    const bool hidden_write =
        shared_work &&
        std::all_of(operations.begin(), operations.end(),
                    [](const Operation& op) { return op.command == "iWrite"; });
    size_t local_work = 0;
    auto& work = shared_work ? *shared_work : local_work;
    for (const auto& [name, tap] : netlist_.taps) {
      std::set<size_t> needed;
      for (size_t id : required) {
        const auto owner = register_taps_.find(id);
        if (id != tap.instruction_register && owner != register_taps_.end() &&
            owner->second == tap.instruction_register) {
          needed.insert(id);
        }
      }
      const auto active = execution_->ActiveDataRegisters(name);
      if (std::all_of(needed.begin(), needed.end(), [&](size_t id) {
            const auto found = active.find(id);
            return found != active.end() && found->second == '1';
          })) {
        continue;
      }
      bool reuse = false;
      auto choices = SharedOpcodes(name, needed, preserved, work,
                                   hidden_write ? &reuse : nullptr);
      if (choices.empty()) return {};
      if (reuse && !required.count(tap.instruction_register))
        reusable.insert(tap.instruction_register);
      options.emplace(tap.instruction_register, std::move(choices));
    }

    // A shorter IR retains the last shifts, i.e. the MSBs of the longest
    // opcode when represented in register order (LSB shifted first).
    std::string common;
    // Broadcast only when it saves a frame over retaining the active IRs.
    if (joint && options.size() == netlist_.taps.size() &&
        options.size() - reusable.size() > 1) {
      const auto widest = std::max_element(
          options.begin(), options.end(), [](const auto& a, const auto& b) {
            return a.second.front().size() < b.second.front().size();
          });
      for (const auto& candidate : widest->second) {
        if (work > 1048576) break;
        if (std::all_of(options.begin(), options.end(), [&](const auto& item) {
              const auto& choices = item.second;
              const auto width = choices.front().size();
              work += width;
              return work <= 1048576 &&
                     std::binary_search(choices.begin(), choices.end(),
                                        candidate.substr(0, width));
            })) {
          common = candidate;
          *joint = true;
          break;
        }
      }
    }
    for (const auto& [ir, choices] : options) {
      if (common.empty() && reusable.count(ir)) continue;
      const auto& first = choices.front();
      preparation.push_back(
          {"iWrite",
           {netlist_.nodes[ir].name,
            "0b" + (common.empty() ? first : common.substr(0, first.size()))},
           operations.empty() ? "instruction setup" : operations.front().origin,
           {}});
    }
    return preparation;
  }

  void ConstrainDataUpdates(
      z3::optimize& solver, const ScanTargets& targets, Frame& frame,
      const Values& state, Values& next, Values& fills, const z3::expr& event,
      const z3::expr& data_event,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved,
      std::map<size_t, z3::expr>& reserved_changed,
      const std::map<size_t, z3::expr>& data_read_done,
      std::map<size_t, z3::expr>& touched, size_t& feedback_remaining) {
    const auto& data_plan = state_.DataRegisters();
    // Data storage settles after Update, in dependency order. Capture
    // uses the pre-update state and cannot be satisfied by these writes.
    SymbolicNetwork data(netlist_, context_, next, global_resets_);
    for (const auto& data_group : data_plan.groups) {
      if (data_group.feedback) {
        const auto id = data_group.nodes.front();
        const auto scans = data_plan.scan_inputs.find(id);
        const bool explicit_scan =
            scans != data_plan.scan_inputs.end() &&
            std::any_of(scans->second.begin(), scans->second.end(),
                        [&](size_t scan) {
                          return targets.explicit_goals.count(scan);
                        });
        const auto pins = data_plan.primary_inputs.find(id);
        const bool explicit_pin =
            pins != data_plan.primary_inputs.end() &&
            std::any_of(
                pins->second.begin(), pins->second.end(),
                [&](size_t pin) { return targets.explicit_goals.count(pin); });
        const auto write_check = [&](const FeedbackWrite& write) {
          const auto& node = netlist_.nodes[write.id];
          if (!targets.goals.count(write.id) && !explicit_scan &&
              !explicit_pin) {
            const auto care = SymbolicValue::Literal(
                context_, data_control_masks_.count(write.id)
                              ? data_control_masks_.at(write.id)
                              : std::string(node.Width(), '0'));
            solver.add(z3::implies(
                write.enabled,
                (write.load.bits & write.load.known & ~care.bits) ==
                    (write.old_fill.bits & write.load.known & ~care.bits)));
          }
          const auto waiting = targets.pending_reads.find(write.id);
          if (waiting != targets.pending_reads.end()) {
            for (size_t read : waiting->second) {
              solver.add(z3::implies(
                  !data_read_done.at(read),
                  write.value.bits == state.at(write.id).bits &&
                      write.value.known == state.at(write.id).known));
            }
          }
          const auto active =
              frame.active.emplace(write.id, context_.bool_val(false)).first;
          active->second = active->second || write.enabled;
          const auto known = frame.known_data_writes
                                 .emplace(write.id, context_.bool_val(false))
                                 .first;
          known->second =
              known->second ||
              (write.enabled &&
               write.load.known == ~context_.bv_val(0, node.Width()));
          if (touched.count(write.id)) {
            touched.at(write.id) = touched.at(write.id) || write.enabled;
          }
        };
        const auto state_check = [&](SymbolicNetwork& current) {
          ConstrainPreserved(solver, current, preserved, desired_preserved,
                             reserved_changed);
          for (size_t target : data_group.reset_targets) {
            const auto waiting = targets.pending_reads.find(target);
            if (waiting == targets.pending_reads.end()) continue;
            const auto value = current.Value(target);
            for (size_t read : waiting->second) {
              solver.add(
                  z3::implies(!data_read_done.at(read),
                              value.bits == state.at(target).bits &&
                                  value.known == state.at(target).known));
            }
          }
        };
        const auto settled = SettleDataFeedback(
            data_group, &data, data_event, event, fills, &solver,
            &feedback_remaining, write_check, state_check);
        for (const auto& [member, value] : settled.state) {
          next.insert_or_assign(member, value);
          fills.at(member) = settled.fill.at(member);
        }
        continue;
      }
      const size_t id = data_group.nodes.front();
      const auto& node = netlist_.nodes[id];
      const auto active =
          Choose(data_event, data.Active(data_plan.writes.at(id)),
                 SymbolicValue::Literal(context_, "0"));
      const auto load = data.Bits(node.inputs.at("WriteDataSource"));
      auto enabled = Known(active, true);
      auto definite = enabled || Known(active, false);
      auto updated = ResetValue(active, load, next.at(id));
      auto fill = Choose(enabled, load, fills.at(id));
      if (node.reset) {
        const auto reset = data.Read(*node.reset);
        updated =
            ResetValue(reset,
                       SymbolicValue::Literal(
                           context_, node.constants.at("ResetValue").data),
                       updated);
        enabled = enabled && Known(reset, false);
        definite = definite || Known(reset, true);
        fill = Choose(Known(reset, true),
                      SymbolicValue::Literal(context_, initial_fill_.at(id)),
                      Choose(enabled, load, fills.at(id)));
      }
      updated = Choose(event, updated, next.at(id));
      fill = Choose(event, fill, fills.at(id));
      solver.add(definite);
      solver.add(z3::implies(enabled,
                             load.known == ~context_.bv_val(0, node.Width())));
      const auto source_scans = data_plan.scan_inputs.find(id);
      const bool explicit_scan =
          source_scans != data_plan.scan_inputs.end() &&
          std::any_of(
              source_scans->second.begin(), source_scans->second.end(),
              [&](size_t scan) { return targets.explicit_goals.count(scan); });
      const auto primary_inputs = data_plan.primary_inputs.find(id);
      const bool explicit_pin =
          primary_inputs != data_plan.primary_inputs.end() &&
          std::any_of(
              primary_inputs->second.begin(), primary_inputs->second.end(),
              [&](size_t pin) { return targets.explicit_goals.count(pin); });
      if (!targets.goals.count(id) && !explicit_scan && !explicit_pin) {
        const auto care = SymbolicValue::Literal(
            context_, data_control_masks_.count(id)
                          ? data_control_masks_.at(id)
                          : std::string(node.Width(), '0'));
        solver.add(z3::implies(enabled, (load.bits & ~care.bits) ==
                                            (fills.at(id).bits & ~care.bits)));
      }

      const auto waiting = targets.pending_reads.find(id);
      if (waiting != targets.pending_reads.end()) {
        for (size_t read : waiting->second) {
          solver.add(z3::implies(!data_read_done.at(read),
                                 updated.bits == state.at(id).bits &&
                                     updated.known == state.at(id).known));
        }
      }
      next.insert_or_assign(id, updated);
      data.Assign({{id, updated}});
      fills.at(id) = fill;
      frame.active.insert_or_assign(id, enabled);
      if (touched.count(id)) touched.at(id) = touched.at(id) || enabled;
    }
  }

  std::vector<ScanStep> ReplaySolution(
      const std::vector<Frame>& frames, const z3::model& model,
      const ScanTargets& targets, bool events,
      const std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved,
      const PioObservation& observe, std::optional<size_t> permitted_tap_data,
      bool scoped_reads, const std::set<Key>& read_scope,
      bool independent_instructions, const std::set<size_t>& client_group,
      const std::string& access_context) {
    const auto& data_plan = state_.DataRegisters();
    const auto& expected = targets.expected;
    // Replay into a copy: a failed model must not partially change state.
    NetworkState replay(state_);
    auto tap_replay =
        execution_ ? std::make_unique<TapExecution>(*execution_) : nullptr;
    auto fill = fill_;
    std::vector<ScanStep> steps;
    auto replayed_preserved = preserved;
    std::vector<bool> simultaneous_replayed(targets.groups.size());
    bool comparison_needs_restore = false;
    std::map<std::string, std::string> intervening_drives;
    for (size_t index = 0; index < frames.size(); ++index) {
      const auto& frame = frames[index];
      replay.TakeControlEvents();
      replay.TakeResetEvents();
      if (tap_replay) {
        tap_replay->TakeControlEvents();
        tap_replay->TakeResetEvents();
      }
      std::set<size_t> reset;
      for (size_t id : registers_) {
        if (netlist_.nodes[id].reset &&
            replay.Read(*netlist_.nodes[id].reset) == '1') {
          reset.insert(id);
        }
      }
      const bool parallel =
          frame.parallel && model.eval(*frame.parallel, true).is_true();
      const bool event =
          !parallel ||
          std::any_of(frame.drives.begin(), frame.drives.end(),
                      [&](const auto& drive) {
                        return model.eval(drive.second, true).is_true();
                      });
      auto step = parallel
                      ? ReplayParallel(frame, model, &replay, tap_replay.get(),
                                       replayed_preserved, desired_preserved)
                      : Replay(frame, model, expected, targets.required, events,
                               &replay, tap_replay.get(), replayed_preserved,
                               desired_preserved, observe);
      for (size_t id : replay.TakeResetEvents()) reset.insert(id);
      const auto control_events = replay.TakeControlEvents();
      for (const auto& [id, drive] : frame.drives) {
        if (model.eval(drive, true).is_true()) fill[id] = replay.Value(id);
        if (replay.Value(id) != Decode(model, frame.state.at(id))) {
          throw std::runtime_error(
              "symbolic/concrete mixed-input replay mismatch");
        }
      }
      if (observe && parallel) {
        for (const auto& comparison : frame.comparisons) {
          if (model.eval(comparison.selected, true).is_true()) {
            step.primary_reads.push_back(
                {{comparison.target.first, comparison.target.second},
                 comparison.route});
          }
        }
        std::vector<BitReference> bits;
        for (const auto& [id, requested] : targets.data_reads) {
          if (!model.eval(frame.read.at(id), true).is_true()) continue;
          for (const auto& [index, expected] : requested) {
            bits.push_back({id, index});
          }
        }
        if (!bits.empty()) observe(bits, replay.ReadBits(bits));
      }
      step.together =
          step.together ||
          std::count_if(frame.clients.begin(), frame.clients.end(),
                        [&](const auto& selected) {
                          return model.eval(selected, true).is_true();
                        }) > 1;
      if (scoped_reads) {
        // Physical capture routes are not logical observation requests.
        std::map<std::string, std::string> logical_reads;
        for (const auto& [name, bits] : step.expected) {
          const auto id = netlist_.node_ids.at(name);
          const auto requested = expected.find(id);
          if (requested != expected.end() &&
              model.eval(frame.read.at(id), true).is_true()) {
            AppendReadScope(netlist_.nodes[id], requested->second, read_scope,
                            &logical_reads);
          } else if ((read_scope.empty() ||
                      (!independent_instructions && client_group.empty())) &&
                     instruction_registers_.count(id) &&
                     requested == expected.end()) {
            // Write-only scans retain every implicit IR check. Mixed reads
            // keep their existing logical scope.
            logical_reads.emplace(name, bits);
          }
        }
        step.expected = std::move(logical_reads);
        for (const auto& [id, requested] : targets.data_reads) {
          if (!model.eval(frame.read.at(id), true).is_true()) continue;
          const auto& node = netlist_.nodes[id];
          std::string comparison(node.Width(), 'x');
          for (const auto& [index, bit] : requested) {
            comparison.at(Offset(node, index)) = bit;
          }
          AppendReadScope(node, comparison, read_scope, &step.expected);
        }
      }
      size_t group_index = 0;
      for (const auto& [key, group] : targets.groups) {
        bool complete = true;
        for (size_t id : group.members) {
          const auto& name = netlist_.nodes[id].name;
          if (group.read) {
            if (targets.data_reads.count(id)) {
              complete =
                  complete && model.eval(frame.read.at(id), true).is_true();
            } else {
              complete = complete && step.loads.count(name) &&
                         (!group.requested.count(id) ||
                          model.eval(frame.read.at(id), true).is_true());
            }
          } else {
            if (data_plan.writes.count(id) || targets.port_drivers.count(id)) {
              complete = complete &&
                         model.eval(frame.active.at(id), true).is_true() &&
                         (!targets.goals.count(id) ||
                          replay.Value(id) == targets.goals.at(id));
            } else {
              const auto found = step.writes.find(name);
              complete = complete && found != step.writes.end() &&
                         (!targets.goals.count(id) ||
                          found->second == targets.goals.at(id));
            }
          }
        }
        if (complete && !simultaneous_replayed[group_index]) {
          // Preserve the verified update grouping after alias names are
          // inlined.
          step.together = step.together || !group.read;
          if (group.read && scoped_reads) {
            const auto& alias = netlist_.nodes[key.first];
            const auto target = ResolvePdlTarget(netlist_, alias.name);
            std::string comparison;
            for (const auto& bit : target.bits) {
              const auto& node = netlist_.nodes[bit.node];
              const auto found = expected.find(bit.node);
              char value = found == expected.end()
                               ? 'x'
                               : found->second.at(Offset(node, bit.index));
              const auto data = targets.data_reads.find(bit.node);
              if (data != targets.data_reads.end() &&
                  data->second.count(bit.index)) {
                value = data->second.at(bit.index);
              }
              if (bit.inverted && value != 'x') {
                value = value == '0' ? '1' : '0';
              }
              comparison += value;
            }
            // Retain capture grouping without exposing unrequested history.
            AppendReadScope(alias, comparison, read_scope, &step.expected);
          }
          simultaneous_replayed[group_index] = true;
        }
        ++group_index;
      }
      for (const auto& [name, bits] : step.loads) {
        const size_t id = netlist_.node_ids.at(name);
        if (!inserted_bypass_registers_.count(id)) fill[id] = bits;
      }
      UpdateStorageFill(frame, model, replay, reset, control_events, step,
                        event, fill);
      if (!step.writes.empty()) {
        // Retain data-goal intent unless emitted controller writes carry it.
        for (size_t id : targets.data_write_goals) {
          if (model.eval(frame.active.at(id), true).is_true() &&
              replay.Value(id) == targets.goals.at(id)) {
            AppendDataGoalIntent(id, targets.goals.at(id), &step);
          }
        }
      }
      // Joining a -together group must not add any writes to it.
      const bool can_join = comparison_needs_restore &&
                            (!step.together || steps.back().writes.empty());
      const bool pin_drive = can_join && parallel && step.expected.empty() &&
                             !step.writes.empty() && index + 2 == frames.size();
      if (pin_drive) intervening_drives = step.writes;
      const bool scan_override =
          AppendDataEndOverrides(replay, parallel, &step);
      FilterTapData(&step, parallel, permitted_tap_data);
      // An intervening iApply would restore the default before the
      // serialized update, duplicating it on replay.
      if (pin_drive) {
        const bool restored = step.writes == intervening_drives;
        if (restored || step.together) {
          // If the drive restored the default, keep the scan separate.
          steps.back().defer_apply = restored;
          intervening_drives.clear();
        } else {
          // Only independent pins may move into the final scan group.
          for (const auto& [id, pins] : data_plan.primary_inputs) {
            for (size_t pin : pins) {
              if (intervening_drives.count(netlist_.nodes[pin].name)) {
                intervening_drives.clear();
              }
            }
          }
        }
      } else if (index + 1 == frames.size() && !step.writes.empty()) {
        if (can_join) {
          steps.back().defer_apply = true;
        } else if (!intervening_drives.empty() && !parallel && !step.together) {
          steps.back().writes = std::exchange(intervening_drives, {});
          steps.back().defer_apply = true;
          steps[steps.size() - 2].defer_apply = true;
        }
      }
      comparison_needs_restore = scan_override && !step.expected.empty();
      if (!step.writes.empty() || !step.expected.empty()) {
        steps.push_back(std::move(step));
      }
    }
    if (std::find(simultaneous_replayed.begin(), simultaneous_replayed.end(),
                  false) != simultaneous_replayed.end()) {
      throw std::runtime_error(
          "concrete replay has no simultaneous access cycle" + access_context);
    }
    UpdatePortFill(replay, targets.goals, targets.port_goals, &fill);
    state_.Restore(replay);
    execution_ = std::move(tap_replay);
    fill_ = std::move(fill);
    return steps;
  }

  z3::expr DataCapture(z3::optimize& solver, Values state, size_t time,
                       size_t id, bool hidden) {
    Frame frame;
    for (const auto& [ir, tap] : instruction_registers_) {
      const auto data = SymbolicValue::Literal(context_, "0");
      frame.instructions.emplace(ir, data);
      state.insert_or_assign(tap->ir_select, data);
    }
    SettleResets(&state);
    SymbolicNetwork values(netlist_, context_, state, global_resets_);
    SelectScan(solver, values, time, frame);
    const auto events = ConstrainScanControls(solver, state, frame, time, true);
    if (!frame.active.count(id)) return context_.bool_val(false);
    if (hidden) {
      return !frame.active.at(id) && events.at("shift").at(id) &&
             events.at("update").at(id);
    }
    return frame.active.at(id) && CaptureReady(events, id);
  }

  bool HiddenTarget(size_t id) {
    z3::optimize solver(context_);
    auto hidden =
        DataCapture(solver, InitialValues(registers_, {}).first, 0, id, true);
    z3::solver check(context_);
    check.set("timeout", 500u);
    check.add(solver.assertions());
    check.add(hidden);
    return check.check() == z3::sat;
  }

  z3::solver LookaheadSolver(const z3::expr_vector& assertions) {
    // Keep the shared control variables through SAT preprocessing.
    z3::params params(context_);
    params.set("elim_vars", false);
    auto solver = (z3::tactic(context_, "simplify") &
                   z3::tactic(context_, "propagate-values") &
                   z3::tactic(context_, "bit-blast") &
                   z3::with(z3::tactic(context_, "sat"), params))
                      .mk_solver();
    solver.set("timeout", 500u);
    solver.add(assertions);
    return solver;
  }

  std::optional<z3::model> LookaheadModel(z3::optimize& solver,
                                          const Values& state,
                                          const std::vector<Frame>& frames,
                                          const z3::expr& cycles,
                                          const z3::expr& changes) {
    const auto base = solver.assertions();
    if (frames.size() >= 3) {
      solver.add(
          DataCapture(solver, state, frames.size(), next_capture_, false));
      if (auto model = AdjacentLoads(solver, frames, cycles, changes)) {
        return model;
      }
    }
    // Advance only if even the unrestricted write needs more frames.
    if (frames.size() == lookahead_frames_ ||
        LookaheadSolver(base).check() != z3::unsat) {
      throw ScheduleLimit("unproved adjacent read schedule");
    }
    return {};
  }

  // Greedily supply enough padding to flush an unknown selector capture.
  // Reuse the peer instruction, or select IDCODE in a common IR scan.
  std::optional<z3::model> AdjacentLoads(const z3::optimize& solver,
                                         const std::vector<Frame>& frames,
                                         const z3::expr& cycles,
                                         const z3::expr& changes) {
    const auto owner = register_taps_.at(next_capture_);
    const auto peer = instruction_registers_.begin()->first == owner
                          ? instruction_registers_.rbegin()->first
                          : instruction_registers_.begin()->first;
    const auto& tap = *instruction_registers_.at(peer);
    const bool common =
        tap.pins.at("tap_scan_mode") ==
        instruction_registers_.at(owner)->pins.at("tap_scan_mode");
    // A downstream register can supply padding as gates open. Shorten
    // the mixed prefix while it saves clocks, then prove just one model.
    const bool downstream = shift_producers_.count(next_capture_);
    std::optional<z3::model> candidate;
    for (size_t preparations = common ? 1 : frames.size() - 2; preparations > 0;
         --preparations) {
      // Keep each frame's control and mode hints together. Changing the
      // assertion order can exhaust the proof budget on wide registers.
      auto search = LookaheadSolver(solver.assertions());
      // Leave the last gate and target scans in data mode. Shared TMS
      // instead needs one common IR scan to park the peer on IDCODE.
      for (size_t i = 0; i < frames.size(); ++i) {
        for (const auto& [id, mask] : control_masks_) {
          const auto it = frames[i].loads.find(id);
          if (it == frames[i].loads.end() || !frames[i].active.count(id)) {
            continue;
          }
          const auto& bits = it->second.bits;
          const auto active = frames[i].active.at(id);
          search.add(z3::implies(
              !active,
              (bits & SymbolicValue::Literal(context_, mask).bits) == 0));
          if (!instruction_registers_.count(id) && register_taps_.count(id) &&
              register_taps_.at(id) == peer) {
            search.add(z3::implies(
                active,
                bits == SymbolicValue::Literal(context_, fill_.at(id)).bits));
          }
        }
        for (const auto& [ir, mode] : frames[i].instructions) {
          const bool instruction = i < preparations && (ir == peer || common);
          search.add(Known(mode, instruction));
          if (!instruction) continue;
          auto code = state_.Value(ir);
          if (common && ir == peer && tap.bsdl.opcodes.count("IDCODE") &&
              !tap.bsdl.opcodes.at("IDCODE").empty()) {
            code = tap.bsdl.opcodes.at("IDCODE").front();
          }
          search.add(frames[i].loads.at(ir).bits ==
                     SymbolicValue::Literal(context_, code).bits);
        }
      }
      if (candidate) search.add(z3::ult(cycles, candidate->eval(cycles, true)));
      if (search.check() != z3::sat) break;
      candidate = search.get_model();
      if (!downstream) break;
    }
    if (!candidate) return {};
    // Build the lexicographic test from the last tie back to cycle cost.
    // A fresh solver sees the read obligation and none of the greedy hints.
    const auto& model = *candidate;
    auto better = context_.bool_val(false);
    for (auto f = frames.rbegin(); f != frames.rend(); ++f) {
      for (auto it = netlist_.node_ids.rbegin(); it != netlist_.node_ids.rend();
           ++it) {
        const auto entry = f->loads.find(it->second);
        if (entry == f->loads.end()) continue;
        const auto bits = entry->second.bits;
        const auto value = model.eval(bits, true);
        better = z3::ult(bits, value) || (bits == value && better);
      }
    }
    for (const auto& cost : {changes, cycles}) {
      const auto value = model.eval(cost, true);
      better = z3::ult(cost, value) || (cost == value && better);
    }
    // Partition long proofs by the first peer mode that differs from
    // the candidate. The final query covers the all-matching prefix.
    const size_t data_frames = frames.size() - (common ? 1 : 0);
    const bool deep = data_frames >= (downstream ? 4 : 5);
    const size_t splits = deep ? 3 : (common ? 1 : 0);
    auto prefix = context_.bool_val(true);
    for (size_t i = 0; i <= splits; ++i) {
      auto match = context_.bool_val(false);
      auto different = context_.bool_val(true);
      if (i < splits) {
        const auto& mode = frames[i].instructions.at(peer).bits;
        const auto value = model.eval(mode, true);
        // Equalities on the one-bit mode propagate before bit blasting.
        match = mode == value;
        different = mode == ~value;
      }
      auto proof = LookaheadSolver(solver.assertions());
      proof.add(better && prefix && different);
      if (proof.check() != z3::unsat) return {};
      prefix = prefix && match;
    }
    return model;
  }

  // Parallel lanes often need just one load, possibly after selecting the
  // instrument. Try the smallest concrete routing opcode for each setup IR.
  // These are assumptions for finding a candidate only, never for proving it.
  std::optional<z3::model> MinimumTapLoads(const z3::optimize& solver,
                                           const std::vector<Frame>& frames,
                                           const z3::expr& cycles,
                                           const z3::expr& changes) {
    z3::params parameters(context_);
    parameters.set("timeout", 500u);
    const auto constraints = solver.assertions();
    z3::solver search(context_);
    search.set(parameters);
    search.add(constraints);
    z3::expr_vector hints(context_);
    if (frames.size() == 2) {
      for (const auto& [ir, tap] : instruction_registers_) {
        const std::string* first = nullptr;
        for (const auto& [name, output] : tap->scan_returns) {
          for (const auto& code : tap->bsdl.opcodes.at(name)) {
            if ((!first || code < *first) &&
                code.find_first_not_of("01") == std::string::npos) {
              first = &code;
            }
          }
        }
        if (first) {
          hints.push_back(frames.front().loads.at(ir).bits ==
                          SymbolicValue::Literal(context_, *first).bits);
        }
      }
    }
    if (search.check(hints) != z3::sat) return {};
    const auto candidate = search.get_model();
    // If no individual cost can decrease, the candidate also minimizes
    // the entire lexicographic tuple. Otherwise use the joint optimizer.
    auto better = cycles < candidate.eval(cycles, true) ||
                  changes < candidate.eval(changes, true);
    for (const auto& frame : frames) {
      for (const auto& [id, value] : frame.loads) {
        better =
            better || z3::ult(value.bits, candidate.eval(value.bits, true));
      }
    }
    // Give the unhinted cost proof a fresh preprocessing pass.
    z3::optimize proof(context_);
    proof.set(parameters);
    proof.add(constraints);
    proof.add(better);
    if (proof.check() == z3::unsat) return candidate;
    return {};
  }

  std::vector<ScanStep> Solve(
      const std::vector<Operation>& operations, bool together,
      size_t max_steps = kMaxSteps,
      const std::map<size_t, std::string>& fixed_loads = {},
      bool allow_greedy = true,
      const std::map<size_t, std::string>& preserved = {},
      bool explicit_writes = true, std::optional<bool> event_mode = false,
      std::optional<size_t> permitted_tap_data = std::nullopt,
      bool physical = false, const PioObservation& observe = {},
      const NetworkState* read_origin = nullptr, bool allow_selectors = false,
      std::chrono::steady_clock::time_point start =
          std::chrono::steady_clock::now()) {
    RemainingScanTime(start);
    if (!read_origin) read_origin = &state_;
    const auto end_goals = EndGoals(operations);
    if (operations.empty() && !NeedsEndState(end_goals)) return {};
    const auto& data_plan = state_.DataRegisters();
    const bool primary_resets =
        HasOnlyFeedbackResetSinks() &&
        std::all_of(
            operations.begin(), operations.end(), [&](const auto& operation) {
              if ((operation.command != "iWrite" &&
                   operation.command != "iRead") ||
                  operation.arguments.empty()) {
                return false;
              }
              const auto target =
                  ResolvePdlTarget(netlist_, operation.arguments[0]);
              return target.access_together.empty() &&
                     std::all_of(target.bits.begin(), target.bits.end(),
                                 [&](const auto& bit) {
                                   if (bit.node == kMissing) return false;
                                   const auto& node = netlist_.nodes[bit.node];
                                   return operation.command == "iWrite"
                                              ? PrimaryInput(node)
                                              : node.kind == "DataOutPort";
                                 });
            });
    if (primary_resets) {
      std::vector<std::pair<std::vector<BitReference>, std::string>>
          observations;
      PioObservation collect;
      if (observe) {
        collect = [&](const auto& bits, const auto& values) {
          observations.emplace_back(bits, values);
        };
      }
      std::optional<std::vector<ScanStep>> primary;
      try {
        primary = SolvePrimaryWrites(operations, together, preserved,
                                     explicit_writes, collect, read_origin);
      } catch (const std::runtime_error&) {
        // Reset sinks can still require scan preparation to enable a read.
      }
      if (primary) {
        for (const auto& [bits, values] : observations) observe(bits, values);
        return std::move(*primary);
      }
    }
    if (roots_.empty() && registers_.empty() && !tap_ &&
        std::none_of(
            operations.begin(), operations.end(), [&](const auto& operation) {
              return !operation.arguments.empty() &&
                     !ResolvePdlTarget(netlist_, operation.arguments[0])
                          .access_together.empty();
            })) {
      return SolvePrimaryWrites(operations, together, preserved,
                                explicit_writes, observe, read_origin);
    }
    if (tap_ && !tap_ready_) {
      throw std::runtime_error(
          "TAP state is unknown; explicit iReset is required");
    }
    for (size_t id : data_plan.order) {
      const auto& node = netlist_.nodes[id];
      for (const auto& bit : node.inputs.at("WriteDataSource")) AddControl(bit);
      const auto& access = data_plan.writes.at(id);
      AddControl(access.enable);
      if (access.signals) {
        for (const auto& bit : *access.signals) AddControl(bit);
      }
    }
    for (const auto& bit : data_plan.implicit_controls) AddControl(bit);
    bool mixed =
        std::any_of(netlist_.nodes.begin(), netlist_.nodes.end(),
                    [&](const auto& node) { return PrimaryInput(node); }) ||
        std::any_of(netlist_.nodes.begin(), netlist_.nodes.end(),
                    [](const auto& node) {
                      return node.scope == 0 && node.kind == "DataOutPort";
                    });
    std::vector<size_t> storage = registers_;
    for (size_t id = 0; id < netlist_.nodes.size(); ++id) {
      if (netlist_.nodes[id].kind == "DataRegister") storage.push_back(id);
    }

    auto targets =
        ResolveScanTargets(operations, physical, permitted_tap_data, mixed);
    const auto& goals = targets.goals;
    const auto& expected = targets.expected;
    const auto& data_reads = targets.data_reads;
    const auto& required = targets.required;
    const auto& groups = targets.groups;
    const auto& port_goals = targets.port_goals;
    const auto& port_drivers = targets.port_drivers;

    const auto* routes = targets.routes;
    const auto [pins, pin_bits] =
        MixedPrimaryInputs(goals, end_goals, targets.group_pins);
    mixed = !pins.empty() || !port_drivers.empty();
    if (routes) {
      for (const auto& [id, bits] : data_reads) {
        for (const auto& [index, expected] : bits) {
          const auto& choices = routes->routes.at({id, index});
          mixed = mixed ||
                  std::any_of(choices.begin(), choices.end(),
                              [&](const auto& route) {
                                return netlist_.nodes[route.output.node].kind ==
                                       "DataOutPort";
                              });
        }
      }
    }

    AddScanGoals(targets, together, end_goals);
    const auto& explicit_goals = targets.explicit_goals;
    // A held pin can accompany a requested scan. A pin-only apply must
    // actually drive the pins, even when their values already match.
    const bool pins_only =
        mixed && required.empty() && data_reads.empty() &&
        std::all_of(goals.begin(), goals.end(), [&](const auto& goal) {
          return PrimaryInput(netlist_.nodes[goal.first]);
        });
    // IEEE 7.9.14(a): matching stored data does not waive UpdateEn on
    // the scan registers controlling an explicit DataRegister write.
    std::set<size_t> data_controllers;
    for (size_t id : explicit_goals) {
      const auto inputs = data_plan.scan_inputs.find(id);
      if (inputs != data_plan.scan_inputs.end()) {
        data_controllers.insert(inputs->second.begin(), inputs->second.end());
      }
    }
    auto tracked_controllers = data_controllers;
    for (const auto& [id, drivers] : port_drivers) {
      if (!explicit_goals.count(id) ||
          netlist_.nodes[id].kind != "DataInPort") {
        continue;
      }
      for (size_t source : drivers) {
        if (netlist_.nodes[source].kind == "ScanRegister") {
          tracked_controllers.insert(source);
        }
      }
    }
    targets.required.insert(data_controllers.begin(), data_controllers.end());
    std::set<size_t> shared_registers;
    std::map<size_t, std::string> requested_controls;

    SharedInputControls(targets, end_goals, shared_registers,
                        requested_controls);
    const auto [access_context, grouped_reads, read_order,
                grouped_instructions] = CheckAccessGroups(groups);
    const bool independent_instructions =
        grouped_instructions || next_capture_ != kMissing;
    if (next_capture_ != kMissing &&
        (mixed || !groups.empty() || goals.size() != 1 ||
         !goals.count(next_capture_))) {
      return {};
    }
    std::set<size_t> client_group;
    std::map<std::pair<size_t, bool>, std::set<size_t>> client_read_groups;
    for (const auto& [key, group] : groups) {
      std::set<size_t> owners;
      bool eligible = true;
      for (size_t id : group.members) {
        const auto found = independent_clients_.find(id);
        if (found == independent_clients_.end()) {
          eligible = false;
          break;
        }
        owners.insert(found->second);
      }
      if (eligible && owners.size() > 1) {
        client_group.insert(owners.begin(), owners.end());
        if (group.read) client_read_groups.emplace(key, std::move(owners));
      }
    }
    // Write-only applies must not expose incidental captures as logical reads.
    const bool scoped_reads = !physical && !permitted_tap_data;
    std::set<Key> read_scope;
    if (scoped_reads) {
      for (const auto& operation : operations) {
        if (operation.command != "iRead") continue;
        const auto resolved =
            ResolvePdlTarget(netlist_, operation.arguments[0]);
        for (const auto& bit : resolved.bits) {
          read_scope.emplace(bit.node, bit.index);
        }
      }
    }
    CheckScanConnectivity(required);
    const auto desired_preserved =
        DesiredPreserved(preserved, end_goals, explicit_writes, operations);
    if (!event_mode.has_value()) {
      CheckReservedGoals(goals, desired_preserved);
      CheckCaptureReset(read_scope, *read_origin);
    }
    if (shared_tap_input_ && !event_mode.has_value()) {
      if (mixed || physical || !tap_ready_ ||
          (!explicit_writes && !operations.empty()) || permitted_tap_data)
        throw std::runtime_error(
            "shared TAP input requires isolated logical scans");
      return SharedApply(operations, targets, together, preserved,
                         desired_preserved, read_scope, observe, start);
    }
    if (tap_ && preserved.count(tap_->instruction_register) && !mixed &&
        required.size() == 1 && !goals.count(tap_->instruction_register)) {
      const size_t target = *required.begin();
      if (explicit_goals.count(target) || expected.count(target)) {
        CheckHeldTapInstruction(target, preserved, desired_preserved);
      }
    }
    if (tap_ && tap_->inserted_controller && netlist_.taps.size() == 1 &&
        !required.empty() &&
        (!data_plan.order.empty() || (!mixed && !permitted_tap_data)) &&
        data_reads.empty() &&
        std::all_of(goals.begin(), goals.end(),
                    [&](const auto& goal) {
                      return netlist_.nodes[goal.first].kind == "ScanRegister";
                    }) &&
        end_states_.empty() &&
        std::all_of(groups.begin(), groups.end(), [](const auto& group) {
          return group.first.first == kMissing;
        })) {
      try {
        auto steps = SolveInserted(goals, expected, required, together,
                                   preserved, desired_preserved, physical,
                                   observe, fixed_loads, max_steps);
        if (scoped_reads) {
          auto& reads = steps.back().expected;
          reads.clear();
          for (const auto& [id, comparison] : expected) {
            AppendReadScope(netlist_.nodes[id], comparison, read_scope, &reads);
          }
        }
        return steps;
      } catch (const std::runtime_error&) {
        // Logical accesses can need route or local-reset preparation.
        if (physical) throw;
      }
    }
    if (!netlist_.serial_taps.empty()) {
      if (required.empty() || mixed || !data_plan.order.empty() ||
          !data_reads.empty() || !end_states_.empty() || !fixed_loads.empty()) {
        throw std::runtime_error(
            "cascaded TAP access requires scan-only register operations");
      }
      const bool split = std::all_of(
          groups.begin(), groups.end(),
          [](const auto& group) { return group.first.first == kMissing; });
      return SolveCascade(goals, expected, required, together, preserved,
                          desired_preserved, physical, observe,
                          scoped_reads ? &read_scope : nullptr, split);
    }
    if (independent_instructions && !physical && !event_mode && allow_greedy &&
        max_steps > 1) {
      auto preparation = PrepareInstructions(required, operations);
      if (!preparation.empty()) {
        Impl trial(*this);
        std::vector<std::pair<std::vector<BitReference>, std::string>>
            observations;
        PioObservation collect;
        if (observe) {
          collect = [&](const auto& bits, const auto& values) {
            observations.emplace_back(bits, values);
          };
        }
        std::optional<std::vector<ScanStep>> prepared;
        try {
          // Replay a real common-phase IR preparation before the mixed access.
          auto steps = trial.Solve(preparation, false, 1, {}, false, preserved,
                                   false, true);
          auto requests = operations;
          for (const auto& [id, goal] : goals) {
            requests.push_back({"iWrite",
                                {netlist_.nodes[id].name, "0b" + goal},
                                operations.front().origin,
                                {}});
          }
          auto final =
              trial.Solve(requests, together, max_steps - 1, fixed_loads, false,
                          preserved, explicit_writes, true, permitted_tap_data,
                          physical, collect, read_origin);
          steps.insert(steps.end(), std::make_move_iterator(final.begin()),
                       std::make_move_iterator(final.end()));
          prepared = std::move(steps);
        } catch (const std::runtime_error&) {
          // A route candidate is only a hint; retain the joint solver fallback.
        }
        if (prepared) {
          state_.Restore(trial.state_);
          fill_ = std::move(trial.fill_);
          execution_ = std::move(trial.execution_);
          for (const auto& [bits, values] : observations) observe(bits, values);
          return std::move(*prepared);
        }
      }
    }
    if (physical) {
      const bool ungrouped = std::all_of(
          groups.begin(), groups.end(),
          [](const auto& entry) { return entry.first.first == kMissing; });
      if (!mixed && data_plan.order.empty() && data_reads.empty() &&
          ungrouped) {
        const std::string* lane = nullptr;
        if (netlist_.taps.size() > 1 && !required.empty()) {
          // Use the same parking and isolation checks as a named raw scan.
          const auto owner = register_taps_.find(*required.begin());
          const auto belongs_to_owner = [&](size_t id) {
            const auto other = register_taps_.find(id);
            return other != register_taps_.end() &&
                   other->second == owner->second;
          };
          if (owner == register_taps_.end() ||
              !std::all_of(required.begin(), required.end(),
                           belongs_to_owner)) {
            throw std::runtime_error(
                "physical PDL requires one exact physical TAP CSU");
          }
          const auto target = std::find_if(
              netlist_.taps.begin(), netlist_.taps.end(),
              [&](const auto& entry) {
                return entry.second.instruction_register == owner->second;
              });
          if (target != netlist_.taps.end()) lane = &target->first;
        }
        auto native = TryNativeTapScan(goals, expected, required, together,
                                       preserved, desired_preserved, true,
                                       permitted_tap_data, observe, lane);
        if (native) return std::move(*native);
      }
      throw std::runtime_error(
          "physical PDL requires one exact physical TAP CSU");
    }
    const bool client_events =
        !client_group.empty() && NeedsScanEvents(client_group);
    bool events =
        independent_instructions || client_events || event_mode.value_or(false);
    if (shared_tap_input_ || !overrides_.pins.empty() ||
        (netlist_.strict_ieee && !independent_clients_.empty())) {
      events = true;
    } else if (!event_mode) {
      const bool native_groups = std::all_of(
          groups.begin(), groups.end(),
          [](const auto& entry) { return entry.first.first == kMissing; });
      if (fixed_loads.empty() && !mixed && data_plan.order.empty() &&
          end_states_.empty() && data_reads.empty() && native_groups) {
        auto native = TryNativeScan(
            operations, goals, expected, required, read_scope, together,
            preserved, desired_preserved, permitted_tap_data, observe);
        if (native) return std::move(*native);
      }
      events = independent_instructions || client_events ||
               (client_group.empty() && (tap_ || client_controls_) &&
                NeedsScanEvents());
      if (events) {
        const bool wide = allow_selectors && !mixed && !stil_ &&
                          !opaque_model_ && explicit_writes &&
                          fixed_loads.empty() && preserved.empty() &&
                          !permitted_tap_data && data_reads.empty() &&
                          read_origin == &state_ && SelectorNetwork() &&
                          WideSelectorFrame(operations, required, goals);
        if (wide || RegularReads(operations)) {
          auto steps = TryBoundedScan(operations, together, preserved,
                                      explicit_writes, observe, wide);
          if (steps) return std::move(*steps);
        }
      }
    }
    if (allow_greedy && !mixed && !events && goals.size() >= 4 && !together &&
        groups.empty() && end_states_.empty() && expected.empty() &&
        data_reads.empty()) {
      auto planned = TryAddressedWrites(goals, preserved, explicit_writes);
      if (planned) return std::move(*planned);
    }
    // Include TryGreedy's one-frame attempt before it starts looking for
    // prerequisites. A destructive first update cannot be repaired later.
    std::map<size_t, size_t> depths;
    if (events && !preserved.empty() && (!event_mode || max_steps == 1) &&
        fixed_loads.empty() && !physical && !permitted_tap_data &&
        next_capture_ == kMissing && shift_lengths_.empty() &&
        (!opaque_model_ || (!mixed && InactiveOpaqueShift())) &&
        overrides_.broadcast.empty() && !goals.empty() && data_reads.empty() &&
        data_plan.order.empty() &&
        ((!mixed && end_states_.empty()) || netlist_.taps.size() <= 1)) {
      for (const auto& [id, bits] : preserved) {
        if (!required.count(id) && !instruction_registers_.count(id) &&
            netlist_.nodes[id].kind == "ScanRegister" &&
            bits.find_first_of("01") != std::string::npos)
          depths.emplace(id, 0);
      }
    }
    const size_t maximum =
        events ? MaximumScanLength(depths.empty() ? nullptr : &depths) : 0;
    std::vector<size_t> lengths;
    for (const auto& [id, depth] : depths) {
      if (depth > 1) lengths.push_back(depth);
    }
    std::sort(lengths.begin(), lengths.end(), std::greater<size_t>());
    lengths.erase(std::unique(lengths.begin(), lengths.end()), lengths.end());
    if (lengths.size() > 4) lengths.resize(4);
    for (auto candidate : CandidateLengths(depths, preserved, goals)) {
      lengths.erase(std::remove(lengths.begin(), lengths.end(), candidate),
                    lengths.end());
      lengths.insert(lengths.begin(), candidate);
    }
    // Keep joint optimization for small networks; wide event histories need
    // replayed prerequisite batches to bound cross-frame expression growth.
    if (allow_greedy && !mixed && data_plan.order.empty() &&
        end_states_.empty() && (maximum > 32 || registers_.size() >= 32) &&
        expected.empty() && data_reads.empty()) {
      auto planned =
          TryGreedy(operations, goals, required, together, preserved,
                    desired_preserved, explicit_writes, events, false, start);
      if (planned) return std::move(*planned);
    }
    const size_t event_bits = events ? EventWorkSize() : 0;
    // Only narrow an otherwise over-budget single frame. RawChain proves
    // the scalar route from stable update controls. The solver below also
    // has to exclude every private CSU event, including off-path fanout.
    const bool short_parent =
        events && !tap_ && !mixed && opaque_model_ && roots_.size() == 1 &&
        fixed_loads.empty() && shift_lengths_.empty() &&
        maximum + 1 > 1048576 / event_bits && InactiveOpaqueShift();
    bool exhausted = max_steps == 1 && next_capture_ == kMissing;
    // Try ordinary scans before bounded repairs with one scan frame.
    for (size_t attempt = 1; attempt <= max_steps + lengths.size(); ++attempt) {
      const bool extend = attempt > 1 && attempt <= lengths.size() + 1;
      const size_t depth = extend ? lengths[attempt - 2] : 0;
      const bool bounded = short_parent && (attempt == 1 || extend);
      const size_t event_length = extend && roots_.size() == 1 ? depth
                                  : bounded ? RawChain().width
                                            : maximum;
      // A primary drive and a scan use distinct physical frames. Let the
      // same solver choose their order, including any end-state restoration.
      const size_t horizon =
          extend ? (mixed && max_steps > 1 ? 2 : 1)
                 : (attempt == 1 ? 1 : attempt - lengths.size());
      if (horizon * reset_work_ > 1048576) {
        throw std::runtime_error(
            "client reset resource limit; fixed point not proved");
      }
      if (events && ((bounded ? event_length : maximum) + 1) >
                        1048576 / horizon / event_bits) {
        throw std::runtime_error(
            "scan event resource limit; reachability not proved");
      }
      if (horizon * (graph_.size() + storage.size() + pin_bits) > 262144) {
        throw std::runtime_error(
            "scan scheduling resource limit; reachability not proved");
      }
      RemainingScanTime(start);
      z3::optimize solver(context_);
      auto initial_values = InitialValues(storage, pins);
      auto& state = initial_values.first;
      auto& fills = initial_values.second;
      size_t feedback_remaining = kDataRegisterFeedbackBits;
      Values shifts;
      if (events) {
        for (size_t id : registers_) {
          shifts.emplace(
              id, SymbolicValue::Literal(context_, state_.Value(id, true)));
        }
      }
      std::map<size_t, z3::expr> reserved_changed;
      for (const auto& [id, value] : preserved) {
        reserved_changed.emplace(id, context_.bool_val(false));
      }
      std::map<size_t, z3::expr> touched;
      for (const auto& [id, goal] : goals) {
        touched.emplace(id, context_.bool_val(data_plan.writes.count(id) &&
                                              state_.Value(id) == goal));
      }
      std::map<size_t, z3::expr> controller_updated;
      for (size_t id : tracked_controllers) {
        controller_updated.emplace(id, context_.bool_val(false));
      }
      std::map<size_t, z3::expr> read;
      for (const auto& [id, bits] : expected) {
        read.emplace(id, context_.bool_val(false));
      }
      std::map<size_t, z3::expr> data_read_done;
      for (const auto& [id, bits] : data_reads) {
        data_read_done.emplace(id, context_.bool_val(false));
      }
      std::vector<Frame> frames;
      std::vector<z3::expr> simultaneous(groups.size(),
                                         context_.bool_val(false));
      auto cycles = ScanCount(0), changes = ScanCount(0);
      for (size_t time = 0; time < horizon; ++time) {
        Frame frame;
        frame.client_group = client_group;
        SelectClients(frame, time);
        auto scan = context_.bool_val(true);
        auto any_drive = context_.bool_val(false);
        if (mixed) {
          frame.parallel =
              context_.bool_const(("parallel_" + std::to_string(time)).c_str());
          scan = !*frame.parallel;
          for (size_t id : pins) {
            const auto& node = netlist_.nodes[id];
            const auto suffix = node.name + "_" + std::to_string(time);
            const auto drive = context_.bool_const(("drive_" + suffix).c_str());
            const auto bits =
                context_.bv_const(("pin_" + suffix).c_str(), node.Width());
            solver.add(z3::implies(drive, *frame.parallel));
            frame.drives.emplace(id, drive);
            any_drive = any_drive || drive;
            state.insert_or_assign(
                id, Choose(drive, {bits, ~context_.bv_val(0, node.Width())},
                           state.at(id)));
            fills.at(id) = Choose(drive, state.at(id), fills.at(id));
            changes = changes +
                      z3::ite(drive, context_.int_val(1), context_.int_val(0));
            if (touched.count(id)) touched.at(id) = touched.at(id) || drive;
          }
          cycles = cycles + z3::ite(*frame.parallel, context_.int_val(1),
                                    context_.int_val(0));
        }
        if (tap_) {
          const auto common_ir =
              context_.bv_const(("ir_" + std::to_string(time)).c_str(), 1);
          auto any_ir = context_.bool_val(false);
          std::map<size_t, z3::expr> modes;
          for (const auto& [id, tap] : instruction_registers_) {
            const auto ir =
                independent_instructions
                    ? context_.bv_const(("ir_" + std::to_string(time) + "_" +
                                         std::to_string(id))
                                            .c_str(),
                                        1)
                    : common_ir;
            const auto instruction = Choose(scan, {ir, context_.bv_val(1, 1)},
                                            state.at(tap->ir_select));
            state.insert_or_assign(tap->ir_select, instruction);
            frame.instructions.emplace(id, instruction);
            any_ir = any_ir || ir == context_.bv_val(1, 1);
            const auto [mode, inserted] =
                modes.emplace(tap->pins.at("tap_scan_mode"), ir);
            if (!inserted) solver.add(z3::implies(scan, mode->second == ir));
          }
          cycles = cycles + z3::ite(scan,
                                    z3::ite(any_ir, ScanCount(6), ScanCount(5)),
                                    ScanCount(0));
        }
        if (client_controls_) state = EventPins(state, frame, "capture");
        const auto event = scan || any_drive;
        const auto before_capture =
            (tap_ || client_controls_) ? event : any_drive;
        SettleResets(&state, &fills, &before_capture, &solver);
        SymbolicNetwork values(netlist_, context_, state, global_resets_);
        std::optional<SymbolicNetwork> original_observations;
        if (!data_reads.empty() || !expected.empty()) {
          original_observations.emplace(netlist_, context_,
                                        ObservationValues(state, *read_origin),
                                        global_resets_, nullptr, &values);
        }
        SelectScan(solver, values, time, frame);
        const auto scan_events =
            ConstrainScanControls(solver, state, frame, time, events);
        if (bounded && !extend)
          solver.add(*frame.clocks <= ScanCount(event_length));
        if (opaque_model_ && (extend || bounded)) {
          // RawTemplate restricts routing to stable update controls. No
          // private interval may participate before the opening update.
          for (const auto& interval : opaque_model_->intervals) {
            const auto id = interval.storage;
            solver.add(!frame.active.at(id));
            for (const auto* phase : {"capture", "shift", "update"})
              solver.add(!scan_events.at(phase).at(id));
          }
        }
        if (extend) {
          // A peer may span several registers. Keep its entire selected
          // length and allow programmable leading ticks on shorter lanes.
          const auto candidate = ScanCount(depth);
          if (roots_.size() == 1) {
            solver.add(*frame.clocks <= candidate);
            frame.clocks = candidate;
          } else {
            frame.clocks =
                z3::ite(*frame.clocks > candidate, *frame.clocks, candidate);
          }
          auto any_hidden = context_.bool_val(false);
          for (const auto& [id, length] : depths) {
            // Even an idle peer can affect which lengths are tried and
            // whether capture shortening applies. Retain it for replay.
            frame.extended_holds.push_back(id);
            if (length < depth) continue;
            const auto hidden = !frame.active.at(id) &&
                                scan_events.at("shift").at(id) &&
                                scan_events.at("update").at(id);
            any_hidden = any_hidden || hidden;
          }
          solver.add(z3::implies(scan, any_hidden));
          if (mixed && time == 1)
            solver.add(*frame.parallel != *frames.front().parallel);
          for (const auto& [key, path] : frame.inputs) {
            const auto name = "extended_" + netlist_.nodes[key.first].name +
                              "_" + std::to_string(key.second);
            frame.extended_inputs.emplace(
                key,
                SymbolicValue{context_.bv_const(name.c_str(), event_length),
                              ~context_.bv_val(0, event_length)});
          }
        }
        auto data_event = scan || any_drive;
        if (tap_ || client_controls_) {
          data_event = any_drive;
          const auto updates = scan_events.find("update");
          if (updates != scan_events.end()) {
            for (const auto& [id, enabled] : updates->second) {
              if (!instruction_registers_.count(id)) {
                data_event = data_event || enabled;
              }
            }
          }
        }
        for (const auto& [id, drive] : frame.drives) {
          frame.active.emplace(id, drive);
          if (!pins_only && touched.count(id)) {
            touched.at(id) = touched.at(id) || scan;
          }
        }
        auto before_update = state;
        if (feedback_resets_) {
          SettleResets(&before_update, &fills, &scan, &solver);
        }
        SymbolicNetwork update_values(netlist_, context_, before_update,
                                      global_resets_);
        Values next = before_update;
        for (size_t id : registers_) {
          const auto& node = netlist_.nodes[id];
          const auto active = frame.active.count(id) ? frame.active.at(id)
                                                     : context_.bool_val(false);
          if (read.count(id)) {
            // Incidental prerequisite captures do not fulfill a grouped read.
            const auto ready =
                grouped_reads.count(id)
                    ? context_.bool_const(
                          ("read_" + std::to_string(time) + "_" + node.name)
                              .c_str())
                    : context_.bool_val(true);
            frame.read.emplace(id, active && ready && !read.at(id) &&
                                       CaptureReady(scan_events, id));
            const auto capture = node.inputs.find("CaptureSource");
            if (capture != node.inputs.end()) {
              for (const auto& bit : read_scope) {
                if (bit.first != id) continue;
                const auto source =
                    capture->second.at(Offset(node, bit.second));
                const auto actual = values.Read(source);
                const auto original = original_observations->Read(source);
                solver.add(z3::implies(frame.read.at(id),
                                       actual.bits == original.bits &&
                                           actual.known == original.known));
              }
            }
            read.at(id) = read.at(id) || frame.read.at(id);
          }
          const auto loaded = context_.bv_const(
              ("load_" + std::to_string(time) + "_" + node.name).c_str(),
              node.Width());
          const auto& masks =
              shared_registers.count(id) ? requested_controls : control_masks_;
          const auto allowed = SymbolicValue::Literal(
              context_,
              masks.count(id) ? masks.at(id) : std::string(node.Width(), '0'));
          auto requested = goals.count(id)
                               ? SymbolicValue::Literal(context_, goals.at(id))
                               : fills.at(id);
          if (node.reset && goals.count(id)) {
            const auto writable = Known(update_values.Read(*node.reset), false);
            requested = Choose(writable, requested, fills.at(id));
            solver.add(z3::implies(!writable, loaded == fills.at(id).bits));
          }
          solver.add((loaded & ~allowed.bits) ==
                     (requested.bits & ~allowed.bits));
          const auto fixed = fixed_loads.find(id);
          if (fixed != fixed_loads.end()) {
            solver.add((loaded & allowed.bits) ==
                       (SymbolicValue::Literal(context_, fixed->second).bits &
                        allowed.bits));
          }
          const SymbolicValue load{loaded, ~context_.bv_val(0, node.Width())};
          frame.loads.emplace(id, load);
          if (node.reset) {
            frame.needs_write.emplace(id, loaded != fills.at(id).bits);
          }
          auto value = inserted_bypass_registers_.count(id)
                           ? before_update.at(id)
                           : Choose(active, load, before_update.at(id));
          if (node.reset) {
            value =
                ResetValue(update_values.Read(*node.reset),
                           SymbolicValue::Literal(
                               context_, node.constants.at("ResetValue").data),
                           value);
          }
          next.insert_or_assign(id, Choose(event, value, state.at(id)));
          const auto desired = SymbolicValue::Literal(context_, fill_.at(id));
          changes = changes + z3::ite(active && loaded != desired.bits,
                                      ScanCount(1), ScanCount(0));
          if (controller_updated.count(id)) {
            controller_updated.at(id) = controller_updated.at(id) || active;
          }
          if (touched.count(id)) {
            touched.at(id) =
                touched.at(id) ||
                (active &&
                 (!node.reset ? context_.bool_val(true)
                              : Known(update_values.Read(*node.reset), false)));
          }
        }
        // Short lanes receive the final ticks of the longest physical stream.
        for (const auto& paths : shared_input_paths_) {
          std::optional<z3::expr> shared;
          for (const auto& path : paths) {
            std::optional<z3::expr> stream;
            for (const auto& [id, suffix] : path.registers) {
              auto bits = frame.loads.at(id).bits;
              if (path.inverted != suffix) bits = ~bits;
              stream = stream ? z3::concat(bits, *stream) : bits;
            }
            if (!stream) continue;
            if (shared) {
              solver.add(z3::implies(
                  scan,
                  *stream == shared->extract(
                                 shared->get_sort().bv_size() - 1,
                                 shared->get_sort().bv_size() - path.width)));
            } else {
              shared = stream;
            }
          }
        }
        for (size_t id : fanout_reset_checks_) {
          solver.add(z3::implies(
              scan,
              Known(update_values.Read(*netlist_.nodes[id].reset), false)));
        }
        cycles = cycles + *frame.clocks;
        if (events) {
          // Include the greedy one-scan IR preparation as well as its final
          // mixed IR/DR update. Longer solutions need the shift history.
          const bool single_tap_frame =
              horizon == 1 && netlist_.taps.size() > 1 && !mixed && !physical &&
              (independent_instructions || max_steps == 1);
          next = ScanEvents(solver, state, frame, &shifts, time, event_length,
                            event, scan_events, single_tap_frame);
        }
        if (client_controls_) next = EventPins(next, frame, "update");
        SymbolicNetwork scan_after(netlist_, context_, next, global_resets_);
        for (size_t id : registers_) {
          const auto active = frame.active.count(id) ? frame.active.at(id)
                                                     : context_.bool_val(false);
          auto fill = inserted_bypass_registers_.count(id)
                          ? fills.at(id)
                          : Choose(active, frame.loads.at(id), fills.at(id));
          const auto& node = netlist_.nodes[id];
          if (node.reset) {
            auto reset_fill = initial_fill_.at(id);
            const auto& reset_bits = node.constants.at("ResetValue").data;
            for (size_t i = 0; i < reset_fill.size(); ++i) {
              if (reset_bits[i] != 'x') reset_fill[i] = reset_bits[i];
            }
            fill =
                Choose(event && (Known(update_values.Read(*node.reset), true) ||
                                 Known(scan_after.Read(*node.reset), true)),
                       SymbolicValue::Literal(context_, reset_fill), fill);
          }
          fills.at(id) = fill;
        }
        // Native scan updates precede simultaneous reset propagation.
        SettleResets(&next, &fills, &event, &solver);
        // Route comparisons through the value present at Capture, before
        // this scan's new write-data/address/enable bits reach Update.
        std::map<std::pair<Key, char>, z3::expr> physical_reads;
        for (const auto& [id, bits] : expected) {
          const auto& node = netlist_.nodes[id];
          for (size_t bit = 0; bit < bits.size(); ++bit) {
            if (bits[bit] == 'x') continue;
            const int64_t index =
                node.left +
                (node.left <= node.right ? 1 : -1) * static_cast<int64_t>(bit);
            physical_reads.emplace(std::make_pair(Key{id, index}, bits[bit]),
                                   frame.read.at(id));
          }
        }
        for (const auto& [id, bits] : data_reads) {
          const auto observe = context_.bool_const(
              ("capture_" + std::to_string(id) + "_" + std::to_string(time))
                  .c_str());
          solver.add(z3::implies(observe, !data_read_done.at(id)));
          for (const auto& [index, expected] : bits) {
            // Preserve the requested data under its actual capture controls,
            // independently of comparison bits or unrelated observation arms.
            const auto actual = values.Read({id, index});
            const auto original = original_observations->Read({id, index});
            solver.add(
                z3::implies(observe, actual.bits == original.bits &&
                                         actual.known == original.known));
            auto count = context_.int_val(0);
            const auto& choices = routes->routes.at({id, index});
            for (size_t route = 0; route < choices.size(); ++route) {
              const auto& path = choices[route];
              const auto selected = context_.bool_const(
                  ("capture_route_" + std::to_string(id) + "_" +
                   std::to_string(index) + "_" + std::to_string(time) + "_" +
                   std::to_string(route))
                      .c_str());
              const bool primary =
                  netlist_.nodes[path.output.node].kind == "DataOutPort";
              auto valid = primary && mixed
                               ? (*frame.parallel && !any_drive)
                               : (frame.active.count(path.output.node)
                                      ? frame.active.at(path.output.node)
                                      : context_.bool_val(false));
              for (const auto& guard : path.guards) {
                valid = valid && DataReadGuardActive(values, guard);
              }
              const auto& output = netlist_.nodes[path.output.node];
              if (output.reset) {
                valid = valid && Known(values.Read(*output.reset), false);
              }
              solver.add(z3::implies(
                  selected,
                  valid && CaptureReady(scan_events, path.output.node)));
              count = count + z3::ite(selected, context_.int_val(1),
                                      context_.int_val(0));
              const char compare = path.output.inverted && expected != 'x'
                                       ? (expected == '1' ? '0' : '1')
                                       : expected;
              frame.comparisons.push_back(
                  {path.output, {id, index}, compare, selected, route});
              if (compare != 'x') {
                const auto key = std::make_pair(
                    Key{path.output.node, path.output.index}, compare);
                const auto found = physical_reads.find(key);
                if (found == physical_reads.end()) {
                  physical_reads.emplace(key, selected);
                } else {
                  found->second = found->second || selected;
                }
              }
            }
            solver.add(count == z3::ite(observe, context_.int_val(1),
                                        context_.int_val(0)));
          }
          frame.read.emplace(id, observe);
          data_read_done.at(id) = data_read_done.at(id) || observe;
        }
        for (const auto& [key, selected] : physical_reads) {
          const auto opposite =
              physical_reads.find({key.first, key.second == '1' ? '0' : '1'});
          if (opposite != physical_reads.end()) {
            solver.add(!(selected && opposite->second));
          }
        }
        // A primary output can expose scan storage directly. Keep its old
        // held value until the selected observation, just as for data storage.
        for (const auto& [id, readers] : targets.pending_reads) {
          if (netlist_.nodes[id].kind != "ScanRegister") continue;
          for (size_t reader : readers) {
            solver.add(
                z3::implies(!data_read_done.at(reader),
                            next.at(id).bits == state.at(id).bits &&
                                next.at(id).known == state.at(id).known));
          }
        }

        ConstrainDataUpdates(solver, targets, frame, state, next, fills, event,
                             data_event, preserved, desired_preserved,
                             reserved_changed, data_read_done, touched,
                             feedback_remaining);
        if (data_reset_dependencies_) {
          SettleResets(&next, &fills, &event, &solver);
        }
        for (const auto& [id, previous] : preserved) {
          if (!frame.loads.count(id)) continue;
          const auto old = SymbolicValue::Literal(context_, previous);
          const auto wanted =
              SymbolicValue::Literal(context_, desired_preserved.at(id));
          const auto active = frame.active.count(id) ? frame.active.at(id)
                                                     : context_.bool_val(false);
          const auto& load = frame.loads.at(id);
          solver.add(z3::implies(
              active, (!reserved_changed.at(id) && Matches(load, old)) ||
                          Matches(load, wanted)));
        }
        SymbolicNetwork after(netlist_, context_, next, global_resets_);
        ConstrainResetLoads(solver, frame, update_values, after, events);
        ActivatePorts(port_drivers, values, after, next, time, &frame,
                      &touched);
        ConstrainPreserved(solver, after, preserved, desired_preserved,
                           reserved_changed);
        auto client_capture = context_.bool_val(false);
        size_t group_index = 0;
        for (const auto& [key, group] : groups) {
          auto complete = context_.bool_val(true);
          for (size_t id : group.members) {
            const auto active = frame.active.count(id)
                                    ? frame.active.at(id)
                                    : context_.bool_val(false);
            complete = complete &&
                       (group.read && data_reads.count(id) ? frame.read.at(id)
                                                           : active);
            if (group.read) {
              if (group.requested.count(id)) {
                complete = complete && frame.read.at(id);
              }
            } else {
              if (goals.count(id)) {
                const auto requested =
                    SymbolicValue::Literal(context_, goals.at(id));
                complete = complete && Matches(after.Value(id), requested);
                if (netlist_.nodes[id].kind == "ScanRegister") {
                  complete = complete && Matches(frame.loads.at(id), requested);
                }
              }
              const auto& node = netlist_.nodes[id];
              if (node.reset) {
                complete = complete &&
                           Known(update_values.Read(*node.reset), false) &&
                           Known(after.Read(*node.reset), false);
              }
            }
          }
          const auto clients = client_read_groups.find(key);
          if (clients != client_read_groups.end()) {
            auto represented = complete;
            for (size_t i = 0; i < frame.clients.size(); ++i) {
              if (!clients->second.count(i)) {
                represented = represented && !frame.clients[i];
              }
            }
            client_capture = client_capture || represented;
          }
          simultaneous[group_index] = simultaneous[group_index] || complete;
          ++group_index;
        }
        if (!client_group.empty()) {
          std::vector<z3::expr> writable(frame.clients.size(),
                                         context_.bool_val(false));
          for (const auto& [id, owner] : independent_clients_) {
            if (!frame.loads.count(id)) continue;
            const auto& node = netlist_.nodes[id];
            auto active = frame.active.at(id);
            if (node.reset) {
              active = active &&
                       Known(update_values.Read(*node.reset), false) &&
                       Known(after.Read(*node.reset), false);
            }
            writable[owner] = writable[owner] || active;
          }
          auto represented = context_.bool_val(true);
          auto count = context_.int_val(0);
          for (size_t i = 0; i < frame.clients.size(); ++i) {
            represented =
                represented && z3::implies(frame.clients[i], writable[i]);
            count = count + z3::ite(frame.clients[i], context_.int_val(1),
                                    context_.int_val(0));
          }
          // Multiple selections need common writes or one capture alias.
          solver.add(count <= 1 || represented || client_capture);
        }
        // Each emitted TAP scan finishes in Run-Test/Idle, where IR select is
        // inactive. A following parallel frame must see that idle snapshot.
        for (const auto& [id, tap] : instruction_registers_) {
          next.insert_or_assign(tap->ir_select,
                                SymbolicValue::Literal(context_, "0"));
        }
        if (client_controls_) next = EventPins(next, frame, "idle");
        ConstrainEndStateFrames(solver, frame, next, update_values, event);
        if (next_capture_ != kMissing) {
          BindLookaheadState(solver, next, shifts, fills);
        }
        frame.fill = fills;
        frame.state = next;
        frames.push_back(std::move(frame));
        state = std::move(next);
      }
      SymbolicNetwork final(netlist_, context_, state, global_resets_);
      for (const auto& [id, goal] : goals) {
        const auto expected = SymbolicValue::Literal(context_, goal);
        solver.add(touched.at(id) && Matches(final.Value(id), expected));
      }
      for (const auto& [id, bits] : end_goals) {
        const auto wanted = SymbolicValue::Literal(context_, bits);
        solver.add((state.at(id).known & wanted.known) == wanted.known &&
                   (state.at(id).bits & wanted.known) == wanted.bits);
      }
      for (size_t id : data_controllers) solver.add(controller_updated.at(id));
      ConstrainPortControllers(solver, final, port_goals, explicit_goals,
                               controller_updated);
      for (const auto& [id, observed] : read) solver.add(observed);
      for (const auto& [id, observed] : data_read_done) solver.add(observed);
      for (const auto& complete : simultaneous) solver.add(complete);
      const bool lookahead = next_capture_ != kMissing;
      if (lookahead || (!extend && horizon <= 2 && netlist_.taps.size() > 1 &&
                        !mixed && read_order.empty())) {
        auto model =
            lookahead ? LookaheadModel(solver, state, frames, cycles, changes)
                      : MinimumTapLoads(solver, frames, cycles, changes);
        if (model) {
          return ReplaySolution(
              frames, *model, targets, events, preserved, desired_preserved,
              observe, permitted_tap_data, scoped_reads, read_scope,
              independent_instructions, client_group, access_context);
        }
        if (lookahead) continue;
      }
      solver.minimize(cycles);
      solver.minimize(changes);
      // Deterministic tie-breaking, independent of source/flat node numbering.
      for (const auto& frame : frames) {
        for (const auto& [name, id] : netlist_.node_ids) {
          const auto value = frame.loads.find(id);
          if (value != frame.loads.end()) {
            solver.minimize(z3::bv2int(value->second.bits, false));
          }
          if (frame.drives.count(id)) {
            solver.minimize(z3::bv2int(
                frame.state.at(id).bits ^
                    SymbolicValue::Literal(context_, fill_.at(id)).bits,
                false));
          }
        }
      }
      if (extend) {
        for (const auto& frame : frames)
          for (const auto& [key, stream] : frame.extended_inputs)
            solver.minimize(z3::bv2int(stream.bits, false));
      }
      // Prefer the earliest legal grouped comparisons after scan/load costs.
      for (const auto& frame : frames) {
        for (size_t id : read_order) {
          solver.maximize(z3::ite(frame.read.at(id), context_.int_val(1),
                                  context_.int_val(0)));
        }
      }
      z3::params parameters(context_);
      parameters.set("timeout", RemainingScanTime(start));
      solver.set(parameters);
      const auto result = solver.check();
      if (extend && result == z3::unknown) {
        exhausted = false;
        continue;
      }
      if (result == z3::unknown) {
        throw std::runtime_error(
            "scan solver resource limit; reachability not proved");
      }
      if (result == z3::unsat) continue;

      return ReplaySolution(
          frames, solver.get_model(), targets, events, preserved,
          desired_preserved, observe, permitted_tap_data, scoped_reads,
          read_scope, independent_instructions, client_group, access_context);
    }
    const auto message = "no schedule within " + std::to_string(max_steps) +
                         " scans; reachability not proved (unknown "
                         "control, reset, or blocked path)" +
                         access_context;
    if (exhausted && shared_tap_input_) throw CoincidentMiss(message);
    throw ScheduleLimit(message);
  }
  void ConstrainResetLoads(z3::optimize& solver, const Frame& frame,
                           SymbolicNetwork& before, SymbolicNetwork& after,
                           bool events) {
    for (const auto& [id, needed] : frame.needs_write) {
      const auto active = frame.active.find(id);
      if (active == frame.active.end()) continue;
      const auto reset = *netlist_.nodes[id].reset;
      const auto old_reset = before.Read(reset);
      const auto writable = Known(old_reset, false) &&
                            Known(after.Read(reset), false) &&
                            Matches(after.Value(id), frame.loads.at(id));
      const auto ignored = !events && Known(old_reset, true);
      solver.add(z3::implies(active->second && needed, writable || ignored));
    }
  }
  void UpdateStorageFill(const Frame& frame, const z3::model& model,
                         const NetworkState& replay,
                         const std::set<size_t>& reset,
                         const NetworkState::ControlEvents& control_events,
                         const ScanStep& step, bool event,
                         std::map<size_t, std::string>& fill) const {
    for (size_t id : state_.DataRegisters().order) {
      if (replay.Value(id) != Decode(model, frame.state.at(id))) {
        throw std::runtime_error(
            "symbolic/concrete DataRegister replay mismatch at " +
            netlist_.nodes[id].name);
      }
      const auto history = control_events.find(id);
      const auto known = frame.known_data_writes.find(id);
      const auto& expected = known == frame.known_data_writes.end()
                                 ? frame.active.at(id)
                                 : known->second;
      if (history != control_events.end()) {
        fill[id] = history->second ? *history->second : initial_fill_.at(id);
      } else if (model.eval(expected, true).is_true()) {
        throw std::runtime_error("missing concrete DataRegister write event");
      }
      if (fill.at(id) != Decode(model, frame.fill.at(id))) {
        throw std::runtime_error("symbolic/concrete data fill mismatch");
      }
    }
    for (size_t id : registers_) {
      const auto& node = netlist_.nodes[id];
      const auto history = control_events.find(id);
      const bool planned = step.loads.count(node.name) != 0;
      if (history != control_events.end() && history->second && planned) {
        fill[id] = *history->second;
      }
      const bool recorded_reset =
          history != control_events.end() &&
          (!history->second || (!planned && reset.count(id)));
      const bool fallback_reset =
          history == control_events.end() &&
          ((reset.count(id) && !step.writes.count(node.name)) ||
           (node.reset && replay.Read(*node.reset) == '1'));
      if (event && node.reset && (recorded_reset || fallback_reset)) {
        fill[id] = initial_fill_.at(id);
        const auto& reset_bits = node.constants.at("ResetValue").data;
        for (size_t i = 0; i < reset_bits.size(); ++i) {
          if (reset_bits[i] != 'x') fill[id][i] = reset_bits[i];
        }
      }
      if (fill.at(id) != Decode(model, frame.fill.at(id))) {
        throw std::runtime_error("symbolic/concrete controlling fill mismatch");
      }
    }
  }
  void FilterTapData(ScanStep* step, bool parallel,
                     std::optional<size_t> permitted_tap_data) const {
    for (size_t id : tap_data_registers_) {
      if (permitted_tap_data == std::optional<size_t>{id}) continue;
      const auto& name = netlist_.nodes[id].name;
      const auto comparison = step->expected.find(name);
      if (comparison != step->expected.end() &&
          comparison->second.find_first_not_of('x') != std::string::npos) {
        throw ScheduleLimit(
            "synthetic TAP comparison requires raw scan output at " + name);
      }
      step->writes.erase(name);
      step->expected.erase(name);
    }
    if (!parallel && step->writes.empty() && step->expected.empty()) {
      throw ScheduleLimit(
          "TAP scan has no expressible PDL access; raw scan output is "
          "required");
    }
  }
  ScanStep ReplayParallel(
      const Frame& frame, const z3::model& model, NetworkState* replay,
      TapExecution* tap_replay, std::map<size_t, std::string>& preserved,
      const std::map<size_t, std::string>& desired_preserved) {
    ScanStep step;
    std::map<size_t, std::string> driven;
    for (const auto& [id, drive] : frame.drives) {
      if (!model.eval(drive, true).is_true()) continue;
      const auto bits = Decode(model, frame.state.at(id));
      driven.emplace(id, bits);
      step.writes.emplace(netlist_.nodes[id].name, bits);
    }
    const auto check = [&](const NetworkState& current) {
      CheckPreserved(current, preserved, desired_preserved);
    };
    if (!driven.empty()) {
      if (tap_replay) {
        tap_replay->ApplyInputs(driven, check);
        replay->Restore(tap_replay->State());
      } else {
        replay->ApplyInputs(driven, check);
      }
    }
    CheckPreserved(*replay, preserved, desired_preserved);
    for (const auto& comparison : frame.comparisons) {
      if (!model.eval(comparison.selected, true).is_true()) continue;
      const auto& output = netlist_.nodes[comparison.output.node];
      auto& bits = step.expected.try_emplace(output.name, output.Width(), 'x')
                       .first->second;
      if (comparison.expected != 'x') {
        bits.at(Offset(output, comparison.output.index)) = comparison.expected;
      }
    }
    for (const auto& [id, value] : frame.state) {
      // Protocol pins (TDI/TMS/clock) belong to concrete TAP/scan replay, not
      // the parallel data event. Check every storage element and planned PI.
      if (netlist_.nodes[id].model != ModelKind::kRegister &&
          !frame.drives.count(id)) {
        continue;
      }
      if (replay->Value(id) != Decode(model, value)) {
        throw std::runtime_error(
            "symbolic/concrete parallel replay mismatch at " +
            netlist_.nodes[id].name);
      }
    }
    return step;
  }
  std::map<size_t, ScanControl> ClientControls(
      NetworkState* state, const std::set<size_t>& active,
      const std::string& phase, const std::map<Key, char>& selections,
      const std::function<char(const BitReference&)>& read = {},
      const std::function<void(const NetworkState&)>& check = {}) const {
    const bool falling = phase == "update";
    const auto pins = ClientPins(phase, false, selections);
    for (const auto& [id, bits] : ClientPins(phase, true, selections)) {
      state->Drive(id, bits);
    }
    state->Reset();
    if (check) check(*state);
    const auto value = [&](const BitReference& bit) {
      return read ? read(bit) : state->Read(bit);
    };
    std::map<Key, char> clocks;
    for (const auto& pin : client_clocks_) {
      clocks.emplace(pin, value({pin.first, pin.second}));
    }
    for (const auto& [id, bits] : pins) {
      if (client_pins_.at(id) == "clock") state->Drive(id, bits);
    }
    if (check) check(*state);
    for (auto& [pin, before] : clocks) {
      const char after = value({pin.first, pin.second});
      const char from = falling ? '1' : '0', to = falling ? '0' : '1';
      if (before == to && after == from) {
        throw std::runtime_error("inverted client TCK phase is not supported");
      }
      before = before == to || after == from   ? '0'
               : before == from && after == to ? '1'
                                               : 'x';
    }
    std::map<size_t, ScanControl> controls;
    const std::vector<TapExecution::InterfacePorts> empty;
    for (size_t id : registers_) {
      const auto found = register_ports_.find(id);
      controls.emplace(
          id, EffectiveScanControl(
                  netlist_, *state,
                  found == register_ports_.end() ? empty : found->second,
                  {phase == "capture" ? '1' : '0', phase == "shift" ? '1' : '0',
                   falling ? '1' : '0', active.count(id) ? '1' : '0'},
                  clocks, read));
    }
    if (phase == "shift" && netlist_.strict_ieee &&
        !independent_clients_.empty()) {
      for (const auto& [id, owner] : independent_clients_) {
        if (active.count(id) || overrides_.shadows.count(id) ||
            !register_ports_.count(id)) {
          continue;
        }
        for (const auto& interface : register_ports_.at(id)) {
          auto select = interface.find("SelectPort");
          if (select != interface.end() && !select->second.empty() &&
              std::all_of(select->second.begin(), select->second.end(),
                          [&](const auto& pin) {
                            return value({pin.first, pin.second}) == '1';
                          })) {
            throw std::runtime_error("inactive client remains selected: " +
                                     netlist_.nodes[id].name);
          }
        }
      }
    }
    if (!overrides_.broadcast.empty() &&
        std::any_of(overrides_.targets.begin(), overrides_.targets.end(),
                    [&](auto id) { return active.count(id) != 0; })) {
      for (size_t id : overrides_.targets) {
        if (!active.count(id)) {
          throw std::runtime_error("broadcast requires active target lanes");
        }
      }
      for (size_t id : overrides_.shadows) {
        const auto& control = controls.at(id);
        const auto& node = netlist_.nodes[id];
        if (active.count(id) || (phase == "shift" && control.shift != '1') ||
            (phase == "update" &&
             (control.update != '1' ||
              (node.reset && state->Read(*node.reset) != '0')))) {
          throw std::runtime_error(
              "broadcast follower did not receive the required transfer");
        }
      }
    }
    return controls;
  }
  std::pair<std::set<size_t>, std::set<size_t>> ReplayTapStep(
      ScanStep& step,
      const std::vector<std::pair<BitReference, ScanLane>>& lanes,
      const std::map<size_t, ScanControl>& controls, TapExecution* tap_replay,
      const std::function<void(const NetworkState&)>& check,
      const std::function<void(size_t, const NetworkState&)>& observe = {},
      const std::string* lane = nullptr, bool internal = false,
      const NetworkState::Check& timed_check = {},
      const std::vector<size_t>& compact = {},
      const std::set<std::string>* participants = nullptr) {
    const bool targeted = lane || participants;
    const size_t clocks = lanes.front().second.serial.size();
    std::set<size_t> writable, reset_held;
    std::map<size_t, std::string> parked;
    std::set<size_t> clock, modes;
    if (shared_tap_input_) {
      if (lanes.size() != (participants ? participants->size()
                           : lane       ? 1u
                                        : netlist_.taps.size())) {
        throw std::runtime_error("incomplete shared TAP scan group");
      }
      for (const auto& [name, tap] : netlist_.taps) {
        const auto reset = tap.pins.find("tap_scan_reset");
        if (reset != tap.pins.end() &&
            tap_replay->State().Value(reset->second) != "1") {
          throw std::runtime_error(
              "shared TAP input requires inactive TRST on " + name);
        }
      }
    }
    if (targeted) {
      if (!tap_replay->InRunTestIdle()) {
        throw std::runtime_error(
            "targeted raw TAP scan requires idle controllers");
      }
      std::set<size_t> active;
      const auto activate = [&](const auto& member) {
        const auto& tap = netlist_.taps.at(member);
        active.insert(tap.instruction_register);
        clock.insert(tap.pins.at("tap_scan_clock"));
        modes.insert(tap.pins.at("tap_scan_mode"));
      };
      if (participants) {
        for (const auto& member : *participants) activate(member);
        if (stil_ && stil_->HasDifferentTimeplates(clock))
          throw ScheduleLimit(
              "simultaneous STIL TCK pulses require matching timing");
      } else {
        for (const auto& member : TapPrefix(*lane)) activate(member);
      }
      for (const auto& [name, other] : netlist_.taps) {
        if (active.count(other.instruction_register)) continue;
        // An unclocked peer is independent only if its registers use its own
        // controller's clock and phase controls.
        try {
          if (!NativeTapControls({}, false, &other)) {
            throw std::runtime_error("clock or CSU has a different driver");
          }
        } catch (const std::runtime_error& error) {
          throw std::runtime_error(
              "targeted raw TAP scan cannot isolate peer controls of " + name +
              ": " + error.what());
        }
        if (!clock.count(other.pins.at("tap_scan_clock"))) continue;
        const auto mode = other.pins.at("tap_scan_mode");
        if (modes.count(mode)) {
          throw std::runtime_error(
              "targeted raw TAP scan cannot isolate shared TCK and TMS");
        }
        // A clocked peer stays in Run-Test/Idle while its TMS is held low.
        parked.emplace(mode, "0");
      }
    }
    std::unique_ptr<TapExecution> retiming;
    if (stil_ && !targeted && stil_->HasDifferentTimeplates()) {
      retiming = std::make_unique<TapExecution>(*tap_replay);
    }
    std::optional<TapStil::CascadeCycle> skew;
    if (timed_check) {
      if (!stil_ || !lane) {
        throw std::logic_error("timed TAP replay requires STIL and a lane");
      }
      skew = stil_->CascadeTiming(TapPrefix(*lane), clock, *tap_replay);
      if (skew) {
        const size_t cycles = clocks + (step.instruction ? 6 : 5);
        if (cycles > 1048576 / EventWorkSize() / skew->events.size()) {
          throw std::runtime_error(
              "serial TAP STIL scan event-work limit exceeded");
        }
        retiming = std::make_unique<TapExecution>(*tap_replay);
      }
    }
    const auto cycle =
        [&](char tms, std::map<size_t, std::string> pins = {},
            const std::function<void(const NetworkState&)>& sample = {},
            std::optional<size_t> shift = std::nullopt,
            const std::set<size_t>* pulses = nullptr) {
          const auto& edges = pulses ? *pulses : targeted ? clock : tap_clocks_;
          TapVector nominal;
          std::function<void(const NetworkState&)> record;
          if (stil_) {
            record = [&](const NetworkState& state) {
              if (sample) sample(state);
              auto vector = stil_->Capture(state, edges);
              if (shift) {
                for (const auto& [input, lane] : lanes) {
                  stil_->Compare(*tap_replay, lane.output,
                                 lane.serial_expected[*shift], &vector);
                }
              }
              if (skew) {
                nominal = std::move(vector);
              } else {
                step.tap_vectors.push_back(std::move(vector));
              }
            };
          }
          const auto& before_edge = stil_ ? record : sample;
          if (!targeted) {
            Cycle(tap_replay, tms, pins, check, before_edge);
            return;
          }
          pins.insert(parked.begin(), parked.end());
          for (size_t mode : modes) pins.emplace(mode, std::string(1, tms));
          pins.emplace(lane ? netlist_.taps.at(*lane).pins.at("tap_scan_in")
                            : lanes.front().first.node,
                       "0");
          PulseTap(tap_replay, edges, pins, check, before_edge, internal);
          if (skew) {
            stil_->ReplayCascadeCycle(*skew, pins, nominal, *retiming,
                                      timed_check, &step.tap_vectors);
            if (!retiming->SameState(*tap_replay)) {
              throw std::runtime_error(
                  "serial TAP STIL timing changed cycle state");
            }
          }
        };
    const auto prefix = std::string(step.instruction ? "1100" : "100");
    for (size_t tick = 0; tick < prefix.size(); ++tick) {
      if (targeted) {
        cycle(prefix[tick]);
        continue;
      }
      std::map<size_t, std::string> modes;
      for (const auto& [name, tap] : netlist_.taps) {
        const bool instruction =
            step.instruction_taps.empty()
                ? step.instruction
                : step.instruction_taps.count(tap.instruction_register);
        const auto path = instruction ? "1100" : "0100";
        const char tms = step.instruction ? path[tick] : prefix[tick];
        const auto [mode, inserted] =
            modes.emplace(tap.pins.at("tap_scan_mode"), std::string(1, tms));
        if (!inserted && mode->second != std::string(1, tms)) {
          throw std::runtime_error("conflicting TAP phases on shared TMS");
        }
      }
      cycle(prefix[tick], std::move(modes));
    }
    const bool independent = !lanes.front().second.shift_enable.empty();
    std::vector<size_t> last;
    if (independent)
      for (const auto& entry : lanes)
        last.push_back(entry.second.shift_enable.rfind('1'));
    for (size_t i = 0; i < clocks; ++i) {
      if (i == 1 && !compact.empty()) {
        const auto& [input, data] = lanes.front();
        if (stil_) {
          auto state = tap_replay->State();
          std::array<TapVector, 2> drive;
          for (char bit : {'0', '1'}) {
            state.Drive(input.node, std::string(1, bit));
            drive[bit - '0'] = stil_->Capture(state, tap_clocks_);
          }
          for (size_t tick = 1; tick + 1 < clocks; ++tick)
            step.tap_vectors.push_back(drive[data.serial[tick] - '0']);
        }
        tap_replay->ShiftData(compact, data.serial.substr(1, clocks - 2));
        i = clocks - 1;
      }
      std::map<size_t, std::string> inputs;
      for (const auto& [input, lane] : lanes) {
        inputs.emplace(input.node, std::string(1, lane.serial[i]));
      }
      std::set<size_t> pulses;
      if (independent) {
        size_t index = 0;
        for (const auto& name : *participants) {
          const auto& tap = netlist_.taps.at(name);
          if (lanes[index].second.shift_enable[i] == '1')
            pulses.insert(tap.pins.at("tap_scan_clock"));
          inputs.emplace(tap.pins.at("tap_scan_mode"),
                         last[index] == i ? "1" : "0");
          ++index;
        }
      }
      cycle(i + 1 == clocks ? '1' : '0', std::move(inputs),
            observe ? std::function<void(
                          const NetworkState&)>{[&](const NetworkState& state) {
              observe(i, state);
            }}
                    : std::function<void(const NetworkState&)>{},
            i, independent ? &pulses : nullptr);
    }
    for (const auto& [id, control] : controls) {
      const auto& node = netlist_.nodes[id];
      if (!node.reset || tap_replay->State().Read(*node.reset) == '0') {
        writable.insert(id);
      } else if (tap_replay->State().Read(*node.reset) == '1') {
        reset_held.insert(id);
      }
    }
    cycle('1');
    cycle('0');
    if (retiming && !skew) {
      stil_->Retime(&step.tap_vectors, *retiming, *tap_replay, check);
    }
    return {std::move(writable), std::move(reset_held)};
  }
  // A standalone shift changes only the serial input and shift storage.
  // Restrict route controls to logic over held update values. A port hold,
  // reset dependency or one-hot return can require checks on every tick.
  bool StableShift(const NetworkState& state,
                   const std::map<size_t, std::string>& preserved) const {
    for (const auto& [id, mask] : preserved) {
      if (netlist_.nodes[id].kind != "ScanRegister") return false;
    }
    for (const auto& [id, index] : control_seen_) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister" && node.model != ModelKind::kLogic) {
        return false;
      }
    }
    for (size_t id : reset_order_) {
      const auto& node = netlist_.nodes[id];
      if (node.kind != "ScanRegister" ||
          (node.reset &&
           (node.reset->node != kMissing || state.Read(*node.reset) != '0'))) {
        return false;
      }
    }
    return std::none_of(graph_.begin(), graph_.end(), [&](const auto& vertex) {
      return vertex.bit.node != kMissing &&
             netlist_.nodes[vertex.bit.node].kind == "OneHotScanGroup";
    });
  }

  ScanStep Replay(const Frame& frame, const z3::model& model,
                  const std::map<size_t, std::string>& expected,
                  const std::set<size_t>& required, bool events,
                  NetworkState* replay, TapExecution* tap_replay,
                  std::map<size_t, std::string>& preserved,
                  const std::map<size_t, std::string>& desired_preserved,
                  const ScanScheduler::Observation& observe) {
    std::function<void(const NetworkState&)> check;
    if (!preserved.empty() || !fanout_reset_checks_.empty()) {
      check = [&](const NetworkState& state) {
        CheckPreserved(state, preserved, desired_preserved);
        for (size_t id : fanout_reset_checks_) {
          if (state.Read(*netlist_.nodes[id].reset) != '0') {
            throw std::runtime_error(
                "fixed scan fanout requires invariant inactive resets");
          }
        }
      };
    }
    std::vector<size_t> roots;
    for (size_t i = 0; i < frame.selected.size(); ++i) {
      if (model.eval(frame.selected[i], true).is_true()) {
        roots.push_back(roots_[i]);
      }
    }
    if (roots.empty()) {
      throw std::runtime_error("solver selected no serial output");
    }
    ScanStep step;
    std::map<Key, char> selections;
    for (const auto& [key, clients] : client_selectors_) {
      char active = '0';
      for (size_t id : clients) {
        if (model.eval(frame.clients.at(id), true).is_true()) active = '1';
      }
      selections.emplace(key, active);
    }
    if (client_controls_) {
      for (const auto& [id, bits] : ClientPins("capture", false, selections)) {
        replay->Drive(id, bits);
      }
      if (!clients_.empty()) {
        replay->Reset();
        if (check) check(*replay);
      }
    }
    if (tap_) {
      for (const auto& [id, tap] : instruction_registers_) {
        const bool instruction =
            Decode(model, frame.instructions.at(id)) == "1";
        if (instruction) step.instruction_taps.insert(id);
        replay->SetTapOutput(tap->ir_select, instruction ? '1' : '0');
      }
      step.instruction = !step.instruction_taps.empty();
      // Generated register requests must retain this mixed physical phase.
      step.together = step.instruction && step.instruction_taps.size() !=
                                              instruction_registers_.size();
    }
    std::map<size_t, std::string> capture_expected;
    for (const auto& item : frame.comparisons) {
      if (!model.eval(item.selected, true).is_true()) continue;
      const auto& node = netlist_.nodes[item.output.node];
      auto& bits =
          capture_expected.try_emplace(item.output.node, node.Width(), 'x')
              .first->second;
      if (item.expected != 'x') {
        bits.at(Offset(node, item.output.index)) = item.expected;
      }
    }
    std::map<size_t, std::string> observed;
    struct ReadInterval {
      size_t start;
      bool inverted;
      std::string* bits;
    };
    struct ReadLane {
      BitReference output;
      std::vector<ReadInterval> intervals;
      size_t cursor = 0;
    };
    std::vector<ReadLane> read_lanes;
    std::map<size_t, ScanControl> controls;
    std::vector<std::pair<BitReference, ScanLane>> lanes;
    size_t clocks = 0;
    for (size_t root : roots) {
      ScanLane lane;
      const auto endpoint = [&](BitReference bit) {
        const auto& node = netlist_.nodes.at(bit.node);
        return node.BaseName() +
               (node.indexed ? "[" + std::to_string(bit.index) + "]" : "");
      };
      lane.output = endpoint(graph_[root].bit);
      const auto path = TraceSerialPath(*replay, root, false);
      const auto& registers = path.registers;
      const bool inverted = path.inverted;
      const auto input_bit = path.input;
      ReadLane read_lane{graph_[root].bit, {}, 0};
      size_t read_offset = 0;
      lane.input = endpoint(input_bit);
      for (const auto& [id, suffix] : registers) {
        const auto bits = Decode(model, frame.loads.at(id));
        step.loads.emplace(netlist_.nodes[id].name, bits);
        for (auto it = bits.rbegin(); it != bits.rend(); ++it) {
          lane.serial += inverted != suffix ? (*it == '1' ? '0' : '1') : *it;
        }
        std::string compare(bits.size(), 'x');
        if (frame.read.count(id) &&
            model.eval(frame.read.at(id), true).is_true()) {
          compare = expected.at(id);
          step.expected.emplace(netlist_.nodes[id].name, compare);
        } else if (instruction_registers_.count(id) && !required.count(id)) {
          compare = instruction_registers_.at(id)->bsdl.capture;
          step.expected.emplace(netlist_.nodes[id].name, compare);
        }
        const auto captured = capture_expected.find(id);
        if (observe && (captured != capture_expected.end() ||
                        (frame.read.count(id) &&
                         model.eval(frame.read.at(id), true).is_true()))) {
          auto& actual =
              observed.try_emplace(id, bits.size(), '?').first->second;
          read_lane.intervals.push_back({read_offset, suffix, &actual});
        }
        read_offset += bits.size();
        if (captured != capture_expected.end()) {
          for (size_t bit = 0; bit < compare.size(); ++bit) {
            if (captured->second[bit] != 'x') {
              compare[bit] = captured->second[bit];
            }
          }
          step.expected.insert_or_assign(netlist_.nodes[id].name, compare);
        }
        for (auto it = compare.rbegin(); it != compare.rend(); ++it) {
          lane.serial_expected +=
              suffix && *it != 'x' ? (*it == '1' ? '0' : '1') : *it;
        }
        controls[id] = {'1', '0', '0', '1'};
      }
      clocks = std::max(clocks, lane.serial.size());
      if (!read_lane.intervals.empty()) {
        read_lanes.push_back(std::move(read_lane));
      }
      lanes.emplace_back(input_bit, std::move(lane));
    }
    if (!frame.extended_inputs.empty()) {
      for (size_t id : frame.extended_holds)
        step.extended_holds.emplace(id, preserved.at(id));
      const auto ticks = model.eval(*frame.clocks, true).get_numeral_uint();
      for (auto& [input, lane] : lanes) {
        auto stream =
            Decode(model, frame.extended_inputs.at({input.node, input.index}));
        std::reverse(stream.begin(), stream.end());
        if (ticks > stream.size())
          throw std::logic_error("extended scan exceeds event history");
        stream.resize(ticks);
        if (stream.size() < lane.serial.size() ||
            stream.compare(stream.size() - lane.serial.size(),
                           lane.serial.size(), lane.serial) != 0) {
          throw std::runtime_error("extended scan changed the visible load");
        }
        clocks = stream.size();
        lane.serial = std::move(stream);
      }
    }
    std::map<Key, size_t> longest_lanes;
    for (size_t i = 0; i < lanes.size(); ++i) {
      const auto& [input, lane] = lanes[i];
      const auto [entry, inserted] =
          longest_lanes.emplace(Key{input.node, input.index}, i);
      if (!inserted &&
          lane.serial.size() > lanes[entry->second].second.serial.size()) {
        entry->second = i;
      }
    }
    for (auto& [input, lane] : lanes) {
      const auto& stream =
          lanes[longest_lanes.at({input.node, input.index})].second.serial;
      if (stream.compare(stream.size() - lane.serial.size(), lane.serial.size(),
                         lane.serial) != 0) {
        throw std::runtime_error("conflicting scan streams on shared input");
      }
      lane.serial = stream;
      lane.serial.insert(0, clocks - lane.serial.size(), '0');
      lane.serial_expected.append(clocks - lane.serial_expected.size(), 'x');
      if (lanes.size() == 1) {
        step.input = lane.input;
        step.output = lane.output;
        step.serial = lane.serial;
        step.serial_expected = lane.serial_expected;
      } else {
        step.lanes.push_back(lane);
      }
    }
    std::function<void(size_t, const NetworkState&)> sample;
    if (!read_lanes.empty()) {
      sample = [&](size_t tick, const NetworkState& current) {
        std::vector<BitReference> outputs;
        std::vector<ReadInterval*> intervals;
        for (auto& lane : read_lanes) {
          while (lane.cursor < lane.intervals.size() &&
                 tick >= lane.intervals[lane.cursor].start +
                             lane.intervals[lane.cursor].bits->size()) {
            ++lane.cursor;
          }
          if (lane.cursor == lane.intervals.size() ||
              tick < lane.intervals[lane.cursor].start) {
            continue;
          }
          outputs.push_back(lane.output);
          intervals.push_back(&lane.intervals[lane.cursor]);
        }
        const auto values = current.ReadBits(outputs, true);
        for (size_t i = 0; i < intervals.size(); ++i) {
          const auto& interval = *intervals.at(i);
          char value = values[i];
          if (interval.inverted && value != 'x') {
            value = value == '1' ? '0' : '1';
          }
          interval.bits->at(interval.bits->size() - 1 -
                            (tick - interval.start)) = value;
        }
      };
    }
    std::set<size_t> writable, reset_held;
    if (tap_replay) {
      std::tie(writable, reset_held) =
          ReplayTapStep(step, lanes, controls, tap_replay, check, sample);
      replay->Restore(tap_replay->State());
    } else {
      std::set<size_t> active;
      for (const auto& [id, control] : controls) active.insert(id);
      if (client_controls_) {
        controls = ClientControls(replay, active, "capture", selections);
      }
      if (check) check(*replay);
      replay->Clock(controls, true, check);
      if (check) check(*replay);
      for (auto& [id, control] : controls) control = {'0', '1', '0', '1'};
      std::map<size_t, std::string> complete;
      if (!events && !client_controls_ && !sample && lanes.size() == 1 &&
          clocks >= 32 && StableShift(*replay, preserved)) {
        // Decode the actual stream on the post-capture route. No shift
        // storage survives a full traversal. Drive the last bit below.
        const auto path = TraceSerialPath(*replay, roots.front(), false);
        const auto& serial = lanes.front().second.serial;
        size_t offset = 0;
        for (const auto& [id, suffix] : path.registers) {
          const auto width = netlist_.nodes[id].Width();
          auto bits = serial.substr(offset, width);
          std::reverse(bits.begin(), bits.end());
          complete.emplace(id, InvertBits(bits, path.inverted != suffix));
          offset += width;
        }
      }
      for (size_t tick = complete.empty() ? 0 : clocks - 1; tick < clocks;
           ++tick) {
        std::map<size_t, std::string> inputs;
        for (const auto& [input, index] : longest_lanes) {
          auto [entry, inserted] = inputs.try_emplace(input.first);
          if (inserted) entry->second = replay->Value(input.first);
          entry->second.at(
              Offset(netlist_.nodes.at(input.first), input.second)) =
              lanes[index].second.serial[tick];
        }
        for (const auto& [input, bits] : inputs) replay->Drive(input, bits);
        if (client_controls_) {
          controls = ClientControls(replay, active, "shift", selections);
        }
        if (sample) sample(tick, *replay);
        if (complete.empty()) {
          replay->Clock(controls, true, check);
        } else {
          replay->ShiftComplete(complete, controls);
        }
        if (check) check(*replay);
      }
      for (auto& [id, control] : controls) control = {'0', '0', '1', '1'};
      if (client_controls_) {
        controls = ClientControls(replay, active, "update", selections);
      }
      for (const auto& [id, control] : controls) {
        const auto& node = netlist_.nodes[id];
        if (control.select == '1' && control.update == '1' &&
            step.loads.count(node.name) &&
            (!node.reset || replay->Read(*node.reset) == '0')) {
          writable.insert(id);
        }
        if (node.reset && replay->Read(*node.reset) == '1') {
          reset_held.insert(id);
        }
      }
      replay->Clock(controls, false, check);
      if (check) check(*replay);
      if (client_controls_) {
        for (const auto& [id, bits] : ClientPins("idle", false, selections)) {
          replay->Drive(id, bits);
        }
        replay->Reset();
        if (check) check(*replay);
      }
    }
    for (size_t id : writable) {
      const auto& node = netlist_.nodes[id];
      if ((!node.reset || replay->Read(*node.reset) == '0') &&
          replay->Value(id) == step.loads.at(node.name)) {
        step.writes.emplace(node.name, step.loads.at(node.name));
      }
    }
    // A scanned register held in reset was observed, but received no update.
    for (const auto& [name, bits] : step.loads) {
      if (!step.writes.count(name)) {
        const auto required =
            frame.needs_write.find(netlist_.node_ids.at(name));
        // Hidden storage can still consume a reset-held register's serial bits.
        if ((events || !reset_held.count(netlist_.node_ids.at(name))) &&
            required != frame.needs_write.end() &&
            model.eval(required->second, true).is_true()) {
          throw ScheduleLimit("unrepresented scan load under reset at " + name +
                              "; raw scan output is required");
        }
        step.expected.emplace(name, std::string(bits.size(), 'x'));
      }
    }
    for (size_t id : registers_) {
      if (replay->Value(id) != Decode(model, frame.state.at(id))) {
        throw std::runtime_error(
            netlist_.nodes[id].origin +
            ": symbolic/concrete scan replay mismatch at " +
            netlist_.nodes[id].name);
      }
    }
    if (observe) {
      std::vector<BitReference> bits;
      std::string values;
      for (const auto& [id, actual] : observed) {
        if (!frame.read.count(id) ||
            !model.eval(frame.read.at(id), true).is_true()) {
          continue;
        }
        const auto& node = netlist_.nodes[id];
        for (size_t offset = 0; offset < actual.size(); ++offset) {
          const auto index = node.left <= node.right
                                 ? node.left + static_cast<int64_t>(offset)
                                 : node.left - static_cast<int64_t>(offset);
          bits.push_back({id, index});
          values += actual[offset];
        }
      }
      for (const auto& comparison : frame.comparisons) {
        if (!model.eval(comparison.selected, true).is_true()) continue;
        const auto& node = netlist_.nodes[comparison.output.node];
        char value = observed.at(comparison.output.node)
                         .at(Offset(node, comparison.output.index));
        if (comparison.output.inverted && value != 'x') {
          value = value == '1' ? '0' : '1';
        }
        bits.push_back({comparison.target.first, comparison.target.second});
        values += value;
      }
      if (!bits.empty()) observe(bits, values);
    }
    return step;
  }
  const Netlist& source_;
  std::shared_ptr<const OpaqueChildModel> opaque_model_;
  const Netlist& netlist_;
  OpaqueQueues opaque_queues_;
  std::map<size_t, std::string> opaque_applied_;
  std::map<size_t, std::string> opaque_compares_;
  std::vector<Operation> opaque_notes_;
  NetworkState state_;
  OneHotReadResolver one_hot_;
  const TapRuntimeModel* tap_ = nullptr;
  std::map<size_t, const TapRuntimeModel*> instruction_registers_;
  std::map<size_t, size_t> register_taps_;
  std::set<size_t> tap_data_registers_, inserted_bypass_registers_, tap_pins_,
      tap_clocks_;
  std::unique_ptr<TapExecution> execution_;
  std::vector<std::shared_ptr<const TapPlan>> tap_plans_;
  bool client_controls_ = false;
  std::optional<ScanInterface> implicit_tap_client_;
  std::optional<RawProfile> raw_profile_, raw_current_;
  std::shared_ptr<const RawProfile> raw_history_profile_;
  std::map<size_t, RawSlice> raw_history_segments_;
  size_t raw_history_work_ = 0;
  std::map<size_t, BitReference> raw_selectors_;
  std::map<size_t, BitReference> raw_one_hot_enables_;
  std::map<size_t, size_t> raw_one_hot_returns_;
  std::map<Key, BitReference> raw_control_terminals_;
  bool raw_gated_ = false;
  std::map<size_t, RawSegment> raw_segments_;
  size_t raw_profile_work_ = 0;
  std::set<size_t> cascade_transit_registers_;
  bool parallel_chains_ = false, shared_tap_input_ = false;
  std::vector<std::vector<ConcretePath>> shared_input_paths_;
  std::set<size_t> fanout_reset_checks_;
  bool data_reset_dependencies_ = false, feedback_resets_ = false;
  bool primary_state_indexed_ = false;
  std::optional<std::vector<size_t>> primary_state_candidates_;
  std::optional<ParallelRawProfile> parallel_raw_profile_;
  size_t reset_passes_ = 0, reset_work_ = 0;
  std::vector<std::vector<Key>> clients_;
  std::vector<size_t> client_route_counts_;
  std::map<size_t, size_t> independent_clients_;
  std::map<Key, std::vector<size_t>> client_selectors_, client_inputs_;
  std::map<Key, std::vector<std::pair<size_t, Key>>> client_routes_;
  InterfaceOverride overrides_;
  std::map<size_t, std::string> client_pins_;
  std::map<size_t, std::set<size_t>> client_pin_bits_;
  std::set<Key> client_clocks_;
  std::optional<IdleClockPlan> idle_clock_plan_;
  std::set<Key> idle_selects_;
  std::map<size_t, std::vector<TapExecution::InterfacePorts>> register_ports_;
  std::unique_ptr<DataReadRoutes> data_read_routes_, scan_read_routes_,
      mixed_read_routes_;
  // Set only on the private write trial. Copies start in normal mode.
  size_t next_capture_ = kMissing;
  size_t lookahead_frames_ = 0;
  std::set<size_t> shift_producers_;
  unsigned scan_count_bits_ = 32;
  std::set<size_t> shift_lengths_;
  std::vector<size_t> shift_thresholds_;
  bool tap_ready_ = false;
  mutable bool concurrent_idle_checked_ = false;
  mutable std::optional<std::map<size_t, size_t>> timed_capture_groups_;
  const TapStil* stil_ = nullptr;
  std::string global_resets_ = "xx";
  z3::context context_;
  std::vector<size_t> registers_, roots_, order_, reset_order_;
  std::vector<std::vector<size_t>> reset_components_;
  std::map<size_t, size_t> reset_component_;
  std::map<size_t, std::string> fill_, initial_fill_, control_masks_,
      end_states_, data_control_masks_;
  std::map<size_t, std::set<size_t>> reset_dependencies_;
  std::map<size_t, std::set<size_t>> reset_pins_;
  std::set<Key> control_seen_;
  std::map<Key, size_t> ids_;
  std::vector<Vertex> graph_;
  std::map<size_t, std::vector<std::pair<BitReference, size_t>>> source_edges_;
};
ScanScheduler::ScanScheduler(const Netlist& netlist, const TapStil* stil)
    : impl_(std::make_unique<Impl>(netlist, stil)) {}
ScanScheduler::ScanScheduler(const ScanScheduler& other)
    : impl_(std::make_unique<Impl>(*other.impl_)) {}
ScanScheduler::~ScanScheduler() = default;
bool ScanScheduler::HasOpaqueChild() const { return impl_->HasOpaqueChild(); }
bool ScanScheduler::DynamicRawHistory() const {
  return impl_->DynamicRawHistory();
}
std::optional<RawHistoryProjection> ScanScheduler::ModeledRawHistory(
    const Operation& note, const Operation& root_scan) {
  return impl_->ModeledRawHistory(note, root_scan);
}
void ScanScheduler::Reset(bool synchronous, bool physical,
                          std::vector<TapVector>* vectors) {
  impl_->InvalidateRawRoute();
  impl_->Reset(synchronous, physical, vectors);
  impl_->ResetOpaqueState();
}
void ScanScheduler::CheckPhysicalWait() const { impl_->CheckPhysicalWait(); }
bool ScanScheduler::CheckActiveTckWait(bool allow_capture_links) const {
  return impl_->CheckActiveTckWait(allow_capture_links);
}
void ScanScheduler::CheckStationaryTap(
    const std::map<size_t, std::string>& preserved) const {
  impl_->CheckStationaryTap(preserved);
}
TapVector ScanScheduler::CaptureIdleTap() const {
  return impl_->CaptureIdleTap();
}
void ScanScheduler::Idle(uint64_t cycles,
                         const std::map<size_t, std::string>& preserved,
                         bool physical, TapVector* vector) {
  impl_->InvalidateRawRoute();
  impl_->Idle(cycles, preserved, physical, vector);
}
void ScanScheduler::TimedIdle(uint64_t ns, const TapClockTimings& timing,
                              const std::map<size_t, std::string>& preserved,
                              bool physical, std::vector<TapVector>* vectors) {
  impl_->InvalidateRawRoute();
  impl_->TimedIdle(ns, timing, preserved, physical, vectors);
}
void ScanScheduler::Assume(const std::string& target, const std::string& bits) {
  impl_->InvalidateRawRoute();
  impl_->Assume(target, bits);
}
void ScanScheduler::Assume(const std::string& target, const std::string& bits,
                           const std::map<size_t, std::string>& preserved) {
  if (preserved.empty()) {
    Assume(target, bits);
    return;
  }
  impl_->ValidateOpaquePreserved(preserved);
  ScanScheduler trial(*this);
  trial.Assume(target, bits);
  trial.impl_->CheckPreservedValues(preserved);
  impl_.swap(trial.impl_);
}
ReadAhead ScanScheduler::AdjacentRead(const std::vector<Operation>& operations,
                                      size_t apply) {
  if (!apply || apply >= operations.size() || operations.size() - apply < 3 ||
      operations[apply].command != "iApply" ||
      !operations[apply].arguments.empty() ||
      operations[apply - 1].command != "iWrite") {
    return {};
  }
  const auto& next = operations[apply + 1];
  const auto* idle =
      next.command == "iRunLoop" ? TckIdleCount(next.arguments) : nullptr;
  const size_t end = apply + 2 + (idle != nullptr);
  if (end >= operations.size() || operations[end].command != "iApply" ||
      !operations[end].arguments.empty()) {
    return {};
  }
  const auto& write = operations[apply - 1];
  const auto& read = operations[end - 1];
  if (read.command != "iRead" || write.arguments.empty() ||
      read.arguments.empty() ||
      write.arguments.front() != read.arguments.front()) {
    return {};
  }
  for (size_t i = apply - 1; i <= end; ++i) {
    const auto& op = operations[i];
    if (op.call_stack != write.call_stack ||
        op.procedure_scope != write.procedure_scope || op.callback ||
        op.callback_execution || op.callback_prerequisite || op.callback_fill ||
        !op.callback_preserved.empty() || op.merged_apply) {
      return {};
    }
  }
  return {&read, idle};
}

std::vector<ScanStep> ScanScheduler::Apply(
    const std::vector<Operation>& operations, bool together,
    const std::map<size_t, std::string>& preserved, bool explicit_writes,
    bool physical, const PioObservation& observe,
    const std::map<size_t, std::string>& caller_goals, ReadAhead next_read,
    bool allow_selectors) {
  impl_->InvalidateRawRoute();
  if (allow_selectors && next_read.read && !physical && explicit_writes &&
      !together && preserved.empty() && caller_goals.empty() &&
      operations.size() == 1) {
    if (auto steps = impl_->TryAdjacentRead(operations, next_read)) {
      return std::move(*steps);
    }
  }
  std::vector<std::pair<std::vector<BitReference>, std::string>> observations;
  Observation collect;
  if (observe) {
    collect = [&](const auto& bits, const auto& values) {
      observations.emplace_back(bits, values);
    };
  }
  auto steps =
      impl_->ApplyCallerGoals(operations, together, preserved, explicit_writes,
                              physical, collect, caller_goals, allow_selectors);
  // A failed native attempt may cache the pre-state before symbolic fallback.
  impl_->InvalidateRawRoute();
  // Notify after commit and route cleanup, outside the solver's fill rollback.
  for (const auto& [bits, values] : observations) observe(bits, values);
  return steps;
}
void ScanScheduler::ReplayPrimary(
    const std::vector<Operation>& operations,
    const std::vector<ScanStep>& steps,
    const std::map<size_t, std::string>& preserved,
    const PioObservation& observe,
    const std::map<size_t, std::string>& caller_goals) {
  impl_->InvalidateRawRoute();
  std::vector<std::pair<std::vector<BitReference>, std::string>> observations;
  const Observation collect =
      observe ? Observation{[&](const auto& bits, const auto& values) {
        observations.emplace_back(bits, values);
      }}
              : Observation{};
  impl_->ReplayPrimary(operations, steps, preserved, collect, caller_goals);
  impl_->InvalidateRawRoute();
  for (const auto& [bits, values] : observations) observe(bits, values);
}
ScanScheduler::ResetSources ScanScheduler::LocalResetSources() const {
  return impl_->LocalResetSources();
}
ScanScheduler::ResetControls ScanScheduler::ActiveResetControls(
    const BitReference& reset) const {
  return impl_->ResetDrivers(reset, true);
}
ScanScheduler::ResetControls ScanScheduler::ReleaseControls(
    const BitReference& reset) const {
  return impl_->ReleaseControls(reset);
}
std::string ScanScheduler::ResetLevels(
    const std::vector<BitReference>& signals) const {
  return impl_->ResetLevels(signals);
}
std::vector<std::vector<Operation>> ScanScheduler::ResetPrerequisites(
    const std::vector<Operation>& operations,
    const std::map<size_t, std::string>& preserved,
    const std::map<size_t, std::string>& unwritten,
    const ResetPreview* preview) {
  return impl_->ResetPrerequisites(operations, preserved, unwritten, preview);
}
std::vector<std::vector<Operation>> ScanScheduler::GroupResetWrites(
    const std::map<size_t, std::string>& releases) const {
  return impl_->GroupResetWrites(releases);
}
void ScanScheduler::CheckLocalResets(const std::vector<Operation>& operations,
                                     ResetPreview* preview) const {
  impl_->CheckLocalResets(operations, preview);
}
void ScanScheduler::Override(const Operation& op) { impl_->Override(op); }
void ScanScheduler::CheckOverride(const Operation& op,
                                  const std::vector<BitReference>& bits) const {
  impl_->CheckOverride(op, bits);
}
Operation ScanScheduler::NormalizeScan(const Operation& operation,
                                       bool defer_length) {
  return impl_->NormalizeScan(operation, defer_length);
}
Operation ScanScheduler::ApplyScansWithMode(
    const std::vector<Operation>& operations,
    const std::map<size_t, std::string>& preserved, std::set<size_t>* assigned,
    std::vector<ScanStep>* preparations, const RawObservation& observe,
    bool physical, std::vector<TapVector>* vectors, bool together) {
  impl_->CheckSharedInputRawCount(operations.size());
  impl_->ValidateOpaquePreserved(preserved);
  std::vector<Operation> completions;
  Impl::OpaqueQueues opaque;
  if (std::any_of(operations.begin(), operations.end(),
                  [&](const auto& operation) {
                    return impl_->ParallelRawTarget(operation);
                  })) {
    throw std::runtime_error(
        "physical raw TAP scans cannot target parallel chains");
  }
  std::vector<std::pair<Operation, std::string>> observations;
  const RawObservation sample =
      observe ? RawObservation{[&](const auto& operation, const auto& bits) {
        observations.emplace_back(operation, bits);
      }}
              : RawObservation{};
  const auto execute = [&]() -> Operation {
    const auto tap = impl_->TapScans(operations);
    if (!tap) {
      if (vectors) {
        throw std::runtime_error("STIL raw scan requires a bound TAP route");
      }
      if (!preparations) {
        opaque = impl_->OpaqueRawState(operations, preserved, completions);
        return impl_->ApplyScans(operations, preserved, assigned, sample,
                                 completions);
      }
      ScanScheduler trial(*this);
      const auto requests = trial.impl_->RawRequests(operations, true);
      auto prefix = trial.impl_->PrepareScans(requests, preserved);
      std::vector<Operation> latest;
      for (const auto& [name, operation] : requests) {
        latest.push_back(operation);
      }
      opaque = trial.impl_->OpaqueRawState(latest, preserved, completions);
      std::set<size_t> written;
      auto result = trial.impl_->ApplyScans(latest, preserved,
                                            assigned ? &written : nullptr,
                                            sample, completions);
      impl_.swap(trial.impl_);
      if (assigned) *assigned = std::move(written);
      *preparations = std::move(prefix);
      return result;
    }
    ScanScheduler trial(*this);
    auto steps =
        trial.impl_->ApplyTapScan(*tap, preserved, sample, physical, together);
    const size_t offset = tap->instruction ? 1 : 0;
    const auto input = tap->operation.arguments[3 + offset].substr(2);
    const auto expected = tap->operation.arguments[5 + offset].substr(2);
    if (steps.size() != 1 || steps[0].instruction != tap->instruction ||
        !steps[0].lanes.empty() || steps[0].input != tap->input ||
        steps[0].output != tap->output || steps[0].loads != tap->loads ||
        steps[0].writes != tap->loads || steps[0].expected != tap->expected ||
        steps[0].serial != std::string(input.rbegin(), input.rend()) ||
        steps[0].serial_expected !=
            std::string(expected.rbegin(), expected.rend())) {
      throw std::runtime_error("raw TAP scan requires one exact requested CSU");
    }
    trial.impl_->CheckRawTapStable(*tap);
    auto result = tap->operation;
    auto written = tap->assigned;
    impl_.swap(trial.impl_);
    if (assigned) *assigned = std::move(written);
    if (preparations) preparations->clear();
    if (vectors) *vectors = std::move(steps[0].tap_vectors);
    return result;
  };
  auto result = execute();
  impl_->CommitOpaqueState(std::move(opaque), completions, operations);
  impl_->FilterOpaqueAssigned(assigned);
  impl_->InvalidateRawRoute();
  for (const auto& [operation, bits] : observations) observe(operation, bits);
  return result;
}

std::vector<Operation> ScanScheduler::ApplyRawScans(
    const std::vector<Operation>& operations,
    const std::map<size_t, std::string>& preserved, std::set<size_t>* assigned,
    std::vector<ScanStep>* preparations, const RawObservation& observe,
    bool physical, std::vector<TapVector>* vectors, bool together) {
  if (physical || vectors) {
    impl_->CheckPhysicalWait(true);
    if (operations.size() != 1) {
      throw std::runtime_error(
          "physical raw TAP scans require one scan per apply");
    }
    return {ApplyScansWithMode(operations, preserved, assigned, preparations,
                               observe, true, vectors, together)};
  }
  if (std::none_of(operations.begin(), operations.end(),
                   [&](const auto& operation) {
                     return impl_->ParallelRawTarget(operation);
                   })) {
    return {ApplyScansWithMode(operations, preserved, assigned, preparations,
                               observe, false)};
  }
  ScanScheduler trial(*this);
  std::vector<std::pair<Operation, std::string>> observations;
  const RawObservation sample =
      observe ? RawObservation{[&](const auto& operation, const auto& bits) {
        observations.emplace_back(operation, bits);
      }}
              : RawObservation{};
  std::set<size_t> written;
  auto result = trial.impl_->ApplyParallelRawScans(
      operations, preserved, assigned ? &written : nullptr, sample);
  impl_.swap(trial.impl_);
  impl_->InvalidateRawRoute();
  if (assigned) *assigned = std::move(written);
  if (preparations) preparations->clear();
  for (const auto& [operation, bits] : observations) observe(operation, bits);
  return result;
}

std::vector<Operation> ScanScheduler::OpaqueScanNotes() const {
  return impl_->OpaqueScanNotes();
}
void ScanScheduler::RestoreOpaqueScanNote(const Operation& note) {
  impl_->RestoreOpaqueScanNote(note);
}
std::optional<ScanReadbackUpdate> ScanScheduler::OpaqueRawHistory(
    const Operation& note) const {
  return impl_->OpaqueRawHistory(note);
}
std::map<size_t, std::string> ScanScheduler::RoutingBits(
    bool interfaces) const {
  return impl_->RoutingBits(interfaces);
}
std::optional<size_t> ScanScheduler::TapOwner(size_t node) const {
  return impl_->TapOwner(node);
}
std::string ScanScheduler::Value(const std::string& target) const {
  return impl_->Value(target);
}
}  // namespace pattern
