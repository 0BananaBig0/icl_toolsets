// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_symbolic.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "pattern/pattern_logic.h"
#include "pattern/pattern_state.h"

namespace pattern {
namespace {
constexpr size_t kMissing = std::numeric_limits<size_t>::max();
constexpr size_t kMaxBits = 4 * 1024 * 1024;
char LiteralBit(const BitReference& bit, const std::string& global_resets) {
  char value = bit.constant == '?' ? 'x' : bit.constant;
  if (bit.virtual_signal != VirtualSignal::kNone) {
    value =
        global_resets[bit.virtual_signal == VirtualSignal::kGlobalReset ? 0
                                                                        : 1];
  }
  if (bit.inverted && (value == '0' || value == '1')) {
    value = value == '0' ? '1' : '0';
  }
  return value;
}
z3::expr BoolBit(const z3::expr& value) {
  return z3::ite(value, value.ctx().bv_val(1, 1), value.ctx().bv_val(0, 1));
}
SymbolicValue Invert(const SymbolicValue& value) {
  return {~value.bits & value.known, value.known};
}
SymbolicValue Concat(const SymbolicValue& a, const SymbolicValue& b) {
  return {z3::concat(a.bits, b.bits), z3::concat(a.known, b.known)};
}
bool IsBinaryConcat(const z3::expr& value) {
  return value.is_app() && value.decl().decl_kind() == Z3_OP_CONCAT &&
         value.num_args() == 2;
}
// The caller limits the word to 64 bits. Each step narrows the word.
char NumeralBit(const z3::expr& value, unsigned offset) {
  if (value.is_numeral()) {
    return ((value.as_uint64() >> offset) & 1U) != 0 ? '1' : '0';
  }
  if (!IsBinaryConcat(value)) return 'x';
  const auto low = value.arg(1);
  const auto width = low.get_sort().bv_size();
  return offset < width ? NumeralBit(low, offset)
                        : NumeralBit(value.arg(0), offset - width);
}
unsigned BitOffset(const NetlistNode& node, int64_t index) {
  if (index < std::min(node.left, node.right) ||
      index > std::max(node.left, node.right)) {
    throw std::runtime_error("symbolic reference index outside range");
  }
  return node.left >= node.right ? index - node.right : node.right - index;
}
SymbolicValue Select(const z3::expr& condition, const SymbolicValue& yes,
                     const SymbolicValue& no) {
  return {z3::ite(condition, yes.bits, no.bits),
          z3::ite(condition, yes.known, no.known)};
}
SymbolicValue Join(const SymbolicValue& a, const SymbolicValue& b) {
  const auto known = a.known & b.known & ~(a.bits ^ b.bits);
  return {a.bits & known, known};
}
bool IsBinaryMux(const NetlistNode& node) {
  return node.inputs.at("SelectedBy").size() == 1 && node.choices.size() == 2 &&
         node.choices[0].codes.size() == 1 &&
         node.choices[1].codes.size() == 1 &&
         node.choices[0].source.size() == node.Width() &&
         node.choices[1].source.size() == node.Width() &&
         ((node.choices[0].codes[0].data == "0" &&
           node.choices[1].codes[0].data == "1") ||
          (node.choices[0].codes[0].data == "1" &&
           node.choices[1].codes[0].data == "0"));
}
const std::vector<BitReference>* SharedMuxPayload(const NetlistNode& node) {
  if (node.model != ModelKind::kMux || node.kind != "DataMux") return nullptr;
  if (IsBinaryMux(node) && node.choices[0].source == node.choices[1].source) {
    return &node.choices[0].source;
  }
  return node.SharedDataMuxPayload();
}
// A known reset bit is invariant if no enabled write can change it.
// Use a separate solver: a write may also select other registers.
void ConstrainResetBits(const Netlist& netlist,
                        const std::map<size_t, AddressRequirement>& writes,
                        SymbolicNetwork& values, z3::solver& selection) {
  // A local reset gate can mask the declared ResetValue.
  NetworkState reset(netlist);
  reset.SetGlobalReset('1', '1');
  for (size_t id = 0; id < netlist.nodes.size(); ++id) {
    const auto& node = netlist.nodes[id];
    if (node.scope == 0 && node.kind == "ResetPort" &&
        !node.inputs.count("Source")) {
      reset.Drive(id, std::string(node.Width(), node.active_low ? '0' : '1'));
    }
  }
  reset.Reset();
  using Clock = std::chrono::steady_clock;
  const auto deadline = Clock::now() + std::chrono::seconds(2);
  z3::solver proof(selection.ctx());
  proof.set("timeout", 100u);
  std::vector<std::pair<z3::expr, z3::expr>> pending;
  size_t remaining = 4096;
  for (const auto& [id, access] : writes) {
    const auto& node = netlist.nodes[id];
    const auto data = node.inputs.find("WriteDataSource");
    if (!node.reset || data == node.inputs.end()) continue;
    const auto initial = reset.Value(id);
    const auto active = values.Active(access);
    const auto enabled = (active.known == 0 || active.bits == 1).simplify();
    const auto held = values.Value(id).bits;
    std::map<std::tuple<size_t, int64_t, bool>, z3::expr> copies;
    for (size_t i = 0; i < node.Width(); ++i) {
      // Unexamined bits stay free, so a limit cannot prove impossibility.
      if (!remaining-- || Clock::now() >= deadline) return;
      if (initial[i] == 'x') continue;
      const int bit = initial[i] - '0';
      const auto& source = data->second.at(i);
      const auto load = values.Read(source);
      const unsigned offset = node.Width() - 1 - i;
      const auto fixed = held.extract(offset, offset) == bit;
      // A vector holds, resets and loads as a unit. Bits fed by the same
      // signal with matching reset-relative polarity always agree about
      // whether they equal their reset value, even when neither is fixed.
      if (source.node != kMissing && (load.known == 1).simplify().is_true()) {
        const auto [first, inserted] = copies.emplace(
            std::make_tuple(source.node, source.index, source.inverted != bit),
            fixed);
        if (!inserted) {
          proof.add(fixed == first->second);
          selection.add(fixed == first->second);
        }
      }
      auto changes = (fixed && enabled && (load.known == 0 || load.bits != bit))
                         .simplify();
      if (!changes.is_false()) {
        const auto result = proof.check(1, &changes);
        if (result == z3::unknown) return;
        if (result == z3::sat) {
          pending.emplace_back(fixed, changes);
          continue;
        }
      }
      proof.add(fixed);
      selection.add(fixed);
    }
  }
  // Mutually dependent bits can be invariant as a group. Assume their
  // reset values for one step, then drop every bit that can change. Only
  // publish the survivors once the entire group is closed under writes.
  while (!pending.empty() && pending.size() <= remaining) {
    proof.push();
    for (const auto& candidate : pending) proof.add(candidate.first);
    std::vector<std::pair<z3::expr, z3::expr>> stable;
    remaining -= pending.size();
    for (auto& [fixed, changes] : pending) {
      if (Clock::now() >= deadline) return;
      const auto result = proof.check(1, &changes);
      if (result == z3::unknown) return;
      if (result == z3::unsat) stable.emplace_back(fixed, changes);
    }
    proof.pop();
    if (stable.size() == pending.size()) {
      for (const auto& candidate : stable) selection.add(candidate.first);
      return;
    }
    pending.swap(stable);
  }
}
}  // namespace
void CheckIndependentSelections(const Netlist& netlist) {
  // Distinct, directly driven bits already give each register an independent
  // selection. Opposite polarities of one bit still need the collective test.
  std::set<std::pair<size_t, int64_t>> direct;
  bool simple = true;
  for (const auto& node : netlist.nodes) {
    if (node.kind != "DataRegister") continue;
    const auto enable = node.inputs.find("WriteEnSource");
    if (enable == node.inputs.end()) {
      if (!node.inputs.count("WriteDataSource")) continue;
      simple = false;
      break;
    }
    const auto& bit = enable->second.front();
    if (bit.node == kMissing || netlist.nodes[bit.node].scope != 0 ||
        netlist.nodes[bit.node].kind != "DataInPort" ||
        netlist.nodes[bit.node].inputs.count("Source") ||
        !direct.emplace(bit.node, bit.index).second) {
      simple = false;
      break;
    }
  }
  if (simple) return;

  auto writes = DataRegisterPlan(netlist).writes;
  z3::context context;
  std::map<size_t, SymbolicValue> inputs;
  for (size_t id = 0; id < netlist.nodes.size(); ++id) {
    const auto& node = netlist.nodes[id];
    if (node.kind == "DataRegister" && node.inputs.count("WriteEnSource") &&
        !node.inputs.count("WriteDataSource")) {
      writes.emplace(id,
                     AddressRequirement{
                         nullptr, {}, node.inputs.at("WriteEnSource").front()});
    }
    if (node.model == ModelKind::kRegister ||
        (node.scope == 0 && IsInputPort(node.kind) &&
         !node.inputs.count("Source"))) {
      const auto bits = context.bv_const(node.name.c_str(), node.Width());
      inputs.emplace(id, SymbolicValue{bits, ~context.bv_val(0, node.Width())});
    }
  }
  // Share one at-most-one constraint. A pairwise test can miss a target
  // that always activates one of two different neighbors.
  SymbolicNetwork values(netlist, context, std::move(inputs));
  z3::solver solver(context);
  solver.set("timeout", 2000u);
  z3::expr_vector selected(context);
  bool unknown = false;
  for (const auto& [id, access] : writes) {
    const auto active = values.Active(access);
    const auto known = (active.known == 1).simplify();
    if (!known.is_true()) {
      unknown = true;
      solver.add(known);
    }
    selected.push_back((active.bits == 1).simplify());
  }
  solver.add(z3::atmost(selected, 1));
  ConstrainResetBits(netlist, writes, values, solver);
  unsigned index = 0;
  for (const auto& [id, access] : writes) {
    auto target = selected[index++];
    const auto result = solver.check(1, &target);
    if (result == z3::sat) continue;
    const auto& node = netlist.nodes[id];
    const auto prefix = node.origin + ": " + node.name;
    if (result == z3::unknown || unknown) {
      throw std::runtime_error(prefix + ": independent selection not proved (" +
                               (result == z3::unknown ? solver.reason_unknown()
                                                      : "unknown controls") +
                               ")");
    }
    throw std::runtime_error(prefix +
                             " cannot be independently selected after reset");
  }
}

SymbolicValue SymbolicValue::Literal(z3::context& context,
                                     const std::string& value) {
  if (value.empty() || value.size() > kMaxBits ||
      value.find_first_not_of("01x") != std::string::npos) {
    throw std::runtime_error(
        "symbolic literal requires bounded nonempty 0/1/x bits");
  }
  std::vector<SymbolicValue> words;
  words.reserve((value.size() + 63) / 64);
  for (size_t begin = 0; begin < value.size(); begin += 64) {
    const auto end = std::min(begin + 64, value.size());
    uint64_t bits = 0, known = 0;
    for (size_t i = begin; i < end; ++i) {
      bits = (bits << 1) | (value[i] == '1');
      known = (known << 1) | (value[i] != 'x');
    }
    words.push_back({context.bv_val(bits, end - begin),
                     context.bv_val(known, end - begin)});
  }
  auto result = words.front();
  // Keep each numeral shift at most64 bits; Z3 caches every smaller power of
  // two.
  for (size_t i = 1; i < words.size(); ++i) {
    const auto combined = Concat(result, words[i]);
    result = {combined.bits.simplify(), combined.known.simplify()};
  }
  return result;
}
SymbolicNetwork::SymbolicNetwork(const Netlist& netlist, z3::context& context,
                                 std::map<size_t, SymbolicValue> assignments,
                                 std::string global_resets,
                                 const std::map<size_t, SymbolicValue>* shifts,
                                 SymbolicNetwork* access_context)
    : netlist_(netlist),
      context_(context),
      has_shift_state_(shifts != nullptr),
      global_resets_(std::move(global_resets)),
      access_context_(access_context),
      one_hot_(netlist) {
  if (global_resets_.size() != 2 ||
      global_resets_.find_first_not_of("01x") != std::string::npos) {
    throw std::runtime_error("invalid symbolic global reset state");
  }
  size_t remaining = kMaxBits;
  for (const auto& node : netlist.nodes) {
    if (node.Width() > remaining) {
      throw std::runtime_error("symbolic network bit limit exceeded");
    }
    remaining -= node.Width();
  }
  for (auto& [id, value] : assignments) {
    CheckAssignment(id, value);
    cache_.emplace(Key{id, false},
                   SymbolicValue{value.bits & value.known, value.known});
  }
  if (access_context_) observation_assignments_ = std::move(assignments);
  if (shifts) {
    for (const auto& [id, value] : *shifts) {
      const auto& node = netlist.nodes.at(id);
      if (node.kind != "ScanRegister" || &value.bits.ctx() != &context ||
          &value.known.ctx() != &context || !value.bits.is_bv() ||
          !value.known.is_bv() ||
          value.bits.get_sort().bv_size() != node.Width() ||
          value.known.get_sort().bv_size() != node.Width()) {
        throw std::runtime_error("invalid symbolic shift-state assignment");
      }
      cache_.emplace(Key{id, true},
                     SymbolicValue{value.bits & value.known, value.known});
    }
  }
}
bool SymbolicNetwork::IsDrivenPort(size_t id) const {
  const auto& node = netlist_.nodes.at(id);
  return (IsInputPort(node.kind) && !node.inputs.count("Source")) ||
         netlist_.IsTapFsmOutput(id);
}
void SymbolicNetwork::CheckAssignment(size_t id,
                                      const SymbolicValue& value) const {
  const auto& node = netlist_.nodes.at(id);
  if (&value.bits.ctx() != &context_ || &value.known.ctx() != &context_ ||
      !value.bits.is_bv() || !value.known.is_bv() ||
      value.bits.get_sort().bv_size() != node.Width() ||
      value.known.get_sort().bv_size() != node.Width() ||
      (node.model != ModelKind::kRegister && !IsDrivenPort(id))) {
    throw std::runtime_error(node.origin +
                             ": invalid symbolic state assignment");
  }
}
void SymbolicNetwork::Assign(
    const std::map<size_t, SymbolicValue>& assignments) {
  if (assignments.empty()) return;
  for (const auto& [id, value] : assignments) CheckAssignment(id, value);
  observation_payloads_.reset();
  if (!track_derived_) {
    for (auto it = cache_.begin(); it != cache_.end();) {
      const auto& node = netlist_.nodes.at(it->first.first);
      if (node.model == ModelKind::kRegister ||
          (!it->first.second && IsDrivenPort(it->first.first))) {
        ++it;
      } else {
        it = cache_.erase(it);
      }
    }
    track_derived_ = true;
  } else {
    for (const auto& key : derived_) cache_.erase(key);
    derived_.clear();
  }
  for (const auto& [id, value] : assignments) {
    if (access_context_) observation_assignments_.insert_or_assign(id, value);
    cache_.insert_or_assign(
        Key{id, false}, SymbolicValue{value.bits & value.known, value.known});
  }
}
SymbolicValue SymbolicNetwork::Read(const BitReference& bit, bool scan) {
  if (bit.node == kMissing) {
    return SymbolicValue::Literal(
        context_, std::string(1, LiteralBit(bit, global_resets_)));
  }
  const auto& node = netlist_.nodes.at(bit.node);
  const unsigned offset = BitOffset(node, bit.index);
  const auto source = Value(bit.node, scan);
  const SymbolicValue result{source.bits.extract(offset, offset),
                             source.known.extract(offset, offset)};
  return bit.inverted ? Invert(result) : result;
}
SymbolicValue SymbolicNetwork::Bits(const std::vector<BitReference>& bits,
                                    bool scan) {
  if (bits.empty()) throw std::runtime_error("empty symbolic signal");
  // Preserve literal runs, slices and repeated bits as compact solver
  // expressions.
  size_t position = 0;
  const auto read_run = [&]() {
    const auto& bit = bits[position++];
    if (bit.node == kMissing) {
      std::string literal(1, LiteralBit(bit, global_resets_));
      while (position < bits.size() && bits[position].node == kMissing) {
        literal += LiteralBit(bits[position++], global_resets_);
      }
      return SymbolicValue::Literal(context_, literal);
    }
    const auto& node = netlist_.nodes.at(bit.node);
    const unsigned high = BitOffset(node, bit.index);
    unsigned low = high;
    unsigned repeats = 1;
    while (position < bits.size() && bits[position].node == bit.node &&
           bits[position].index == bit.index &&
           bits[position].inverted == bit.inverted) {
      ++repeats;
      ++position;
    }
    while (repeats == 1 && position < bits.size() &&
           bits[position].node == bit.node &&
           bits[position].inverted == bit.inverted) {
      const unsigned next = BitOffset(node, bits[position].index);
      if (next + 1 != low) break;
      low = next;
      ++position;
    }
    const auto source = Value(bit.node, scan);
    SymbolicValue value{source.bits.extract(high, low),
                        source.known.extract(high, low)};
    if (repeats > 1) {
      value = {value.bits.repeat(repeats), value.known.repeat(repeats)};
    }
    return bit.inverted ? Invert(value) : value;
  };
  auto result = read_run();
  while (position < bits.size()) result = Concat(result, read_run());
  return result;
}
SymbolicValue SymbolicNetwork::Active(const AddressRequirement& requirement) {
  const auto enable = Read(requirement.enable);
  if (!requirement.signals) return enable;
  const auto address = Bits(*requirement.signals);
  auto code = requirement.value.data;
  code.insert(0, requirement.signals->size() - code.size(), '0');
  const auto wanted = SymbolicValue::Literal(context_, code);
  const auto different = ((address.bits ^ wanted.bits) & address.known) !=
                         context_.bv_val(0, code.size());
  const auto defined = address.known == wanted.known;
  const SymbolicValue match{BoolBit(defined && !different),
                            BoolBit(defined || different)};
  const auto known = (enable.known & match.known) |
                     (enable.known & ~enable.bits) |
                     (match.known & ~match.bits);
  return {enable.bits & match.bits & known, known};
}
SymbolicValue SymbolicNetwork::Value(size_t node, bool scan) {
  const Key requested{node, scan && has_shift_state_ &&
                                netlist_.nodes.at(node).kind != "DataRegister"};
  if (cache_.count(requested)) return cache_.at(requested);
  struct Visit {
    Key key;
    bool expanded = false;
    const std::vector<BitReference>* shared_mux_payload = nullptr;
  };
  std::vector<Visit> stack{{requested}};
  while (!stack.empty()) {
    const auto [key, expanded, shared_mux_payload] = stack.back();
    stack.pop_back();
    if (cache_.count(key)) continue;
    const auto& object = netlist_.nodes.at(key.first);
    if (expanded) {
      cache_.emplace(key, Compute(key.first, key.second, shared_mux_payload));
      if (track_derived_) derived_.push_back(key);
      visiting_.erase(key);
      continue;
    }
    if (!visiting_.insert(key).second) {
      throw std::runtime_error(object.origin +
                               ": symbolic combinational cycle");
    }
    const auto* shared = SharedMuxPayload(object);
    stack.push_back({key, true, shared});
    if (object.model == ModelKind::kRegister) continue;
    const bool serial =
        has_shift_state_ &&
        (key.second || object.kind == "ScanMux" ||
         object.kind == "ScanInPort" || object.kind == "ScanOutPort" ||
         object.kind == "OneHotScanGroup");
    std::set<Key> dependencies;
    const auto add = [&](const BitReference& bit, bool shift = false) {
      if (bit.node != kMissing) dependencies.emplace(bit.node, shift);
    };
    for (const auto& [name, bits] : object.inputs) {
      if (shared && name == "SelectedBy") continue;
      for (const auto& bit : bits) add(bit, serial && name == "Source");
    }
    if (shared) {
      for (const auto& bit : *shared) add(bit, serial);
    } else {
      for (const auto& choice : object.choices) {
        for (const auto& bit : choice.source) add(bit, serial);
      }
    }
    for (const auto& source : object.one_hot_sources) {
      for (const auto& bit : source.bits) add(bit, serial);
      for (const auto& condition : one_hot_.Resolve(source)) {
        add(condition.enable);
        if (condition.signals) {
          for (const auto& bit : *condition.signals) add(bit);
        }
      }
    }
    for (const auto& term : object.logic) {
      for (const auto& bit : term.signals) add(bit);
    }
    for (const auto& dependency : dependencies) {
      if (!cache_.count(dependency)) stack.push_back({dependency});
    }
  }
  return cache_.at(requested);
}
SymbolicValue SymbolicNetwork::OneHotActive(const OneHotSource& source) {
  auto enabled = SymbolicValue::Literal(context_, "0");
  for (const auto& condition : one_hot_.Resolve(source)) {
    const auto value = Active(condition);
    const auto known = (enabled.known & value.known) |
                       (enabled.known & enabled.bits) |
                       (value.known & value.bits);
    enabled = {(enabled.bits | value.bits) & known, known};
  }
  return enabled;
}
SymbolicValue SymbolicNetwork::Logic(const NetlistNode& node) {
  const auto dependencies = node.inputs.find("LogicDependencies");
  bool all_numerals = true;
  const auto can_fold = [&] {
    if (dependencies == node.inputs.end()) return false;
    bool has_concat = false;
    size_t previous = kMissing;
    for (const auto& dependency : dependencies->second) {
      if (dependency.node == previous) continue;
      const auto& input = cache_.at({dependency.node, false});
      if (netlist_.nodes.at(dependency.node).Width() > 64) return false;
      if (!input.bits.is_numeral() || !input.known.is_numeral()) {
        all_numerals = false;
        has_concat = has_concat || IsBinaryConcat(input.bits) ||
                     IsBinaryConcat(input.known);
      }
      previous = dependency.node;
    }
    if (!all_numerals && !has_concat) return false;
    for (const auto& term : node.logic) {
      if (term.width > 64) return false;
      for (const auto& bit : term.signals) {
        if (bit.node == kMissing &&
            (bit.virtual_signal != VirtualSignal::kNone ||
             bit.constant == '?')) {
          return false;
        }
      }
    }
    return true;
  };
  if (can_fold()) {
    // Evaluate unresolved bits as X and keep results the operands determine.
    const char bit = EvaluateLogic(node, [&](const BitReference& reference) {
      const auto& input = cache_.at({reference.node, false});
      const auto offset =
          BitOffset(netlist_.nodes.at(reference.node), reference.index);
      if (NumeralBit(input.known, offset) != '1') return 'x';
      return NumeralBit(input.bits, offset);
    });
    if (all_numerals || bit != 'x') {
      return SymbolicValue::Literal(context_, std::string(1, bit));
    }
  }
  std::vector<SymbolicValue> values;
  for (const auto& term : node.logic) {
    if (term.operation == LogicOperation::kLiteral) {
      values.push_back(SymbolicValue::Literal(context_, term.literal.data));
      continue;
    }
    if (term.operation == LogicOperation::kSignal) {
      values.push_back(Bits(term.signals));
      continue;
    }
    const auto a = values.at(term.left);
    const auto zero = context_.bv_val(0, a.bits.get_sort().bv_size());
    const auto ones = ~zero;
    if (term.operation == LogicOperation::kInvert ||
        term.operation == LogicOperation::kNot) {
      values.push_back(Invert(a));
      continue;
    }
    if (term.operation == LogicOperation::kReduceAnd) {
      const auto all_known = a.known == ones;
      values.push_back({BoolBit(all_known && a.bits == ones),
                        BoolBit(all_known || (a.known & ~a.bits) != zero)});
      continue;
    }
    if (term.operation == LogicOperation::kReduceOr) {
      const auto any = (a.bits & a.known) != zero;
      values.push_back({BoolBit(any), BoolBit(any || a.known == ones)});
      continue;
    }
    if (term.operation == LogicOperation::kReduceXor) {
      auto parity = a.bits.extract(0, 0);
      for (unsigned i = 1; i < a.bits.get_sort().bv_size(); ++i) {
        parity = parity ^ a.bits.extract(i, i);
      }
      const auto known = BoolBit(a.known == ones);
      values.push_back({parity & known, known});
      continue;
    }
    const auto b = values.at(term.right);
    if (term.operation == LogicOperation::kConcat) {
      values.push_back(Concat(a, b));
    } else if (term.operation == LogicOperation::kSelect) {
      const auto& condition = values.at(term.condition);
      const auto yes = condition.bits == ones;
      // As in concrete evaluation, an unknown selector cannot prove an enable.
      const auto known = condition.known & z3::ite(yes, a.known, b.known);
      values.push_back({z3::ite(yes, a.bits, b.bits) & known, known});
    } else if (term.operation == LogicOperation::kEqual ||
               term.operation == LogicOperation::kNotEqual) {
      const auto different = ((a.bits ^ b.bits) & a.known & b.known) != zero;
      const auto missing = (b.known & ~a.known) != zero;
      auto equal = SymbolicValue{BoolBit(!different && !missing),
                                 BoolBit(different || !missing)};
      values.push_back(
          term.operation == LogicOperation::kEqual ? equal : Invert(equal));
    } else if (term.operation == LogicOperation::kAnd) {
      const auto known =
          (a.known & b.known) | (a.known & ~a.bits) | (b.known & ~b.bits);
      values.push_back({a.bits & b.bits & known, known});
    } else if (term.operation == LogicOperation::kOr) {
      const auto known =
          (a.known & b.known) | (a.known & a.bits) | (b.known & b.bits);
      values.push_back({(a.bits | b.bits) & known, known});
    } else if (term.operation == LogicOperation::kXor) {
      const auto known = a.known & b.known;
      values.push_back({(a.bits ^ b.bits) & known, known});
    } else {
      throw std::runtime_error("unsupported symbolic logic instruction");
    }
  }
  if (values.empty() || values.back().bits.get_sort().bv_size() != 1) {
    throw std::runtime_error("invalid symbolic LogicSignal");
  }
  return values.back();
}
SymbolicValue SymbolicNetwork::Compute(
    size_t id, bool scan, const std::vector<BitReference>* shared_mux_payload) {
  const auto& node = netlist_.nodes.at(id);
  const auto unknown =
      SymbolicValue::Literal(context_, std::string(node.Width(), 'x'));
  if (node.model == ModelKind::kRegister) return unknown;
  const auto driven = cache_.find({id, false});
  if (driven != cache_.end() && IsDrivenPort(id)) {
    return driven->second;
  }
  if (node.model == ModelKind::kLogic) return Logic(node);
  const bool serial =
      has_shift_state_ &&
      (scan || node.kind == "ScanMux" || node.kind == "ScanInPort" ||
       node.kind == "ScanOutPort" || node.kind == "OneHotScanGroup");
  auto result = unknown;
  if (shared_mux_payload) {
    result = Bits(*shared_mux_payload, serial);
  } else if (node.model == ModelKind::kMux) {
    const auto selector = Bits(node.inputs.at("SelectedBy"));
    const auto zero = context_.bv_val(0, selector.bits.get_sort().bv_size());
    const auto defined = selector.known == ~zero;
    const bool fully_known = defined.simplify().is_true();
    if (IsBinaryMux(node) && fully_known) {
      const size_t first = node.choices[0].codes[0].data == "0" ? 0 : 1;
      const auto when_zero = Bits(node.choices[first].source, serial);
      const auto when_one = Bits(node.choices[1 - first].source, serial);
      result = Select(selector.bits != zero, when_one, when_zero);
      if (z3::eq(when_zero.known, when_one.known)) {
        result.known = when_zero.known;
      }
    } else {
      auto found = context_.bool_val(false);
      for (const auto& choice : node.choices) {
        auto match = context_.bool_val(false);
        for (const auto& code : choice.codes) {
          const auto pattern = SymbolicValue::Literal(context_, code.data);
          match = match || ((selector.bits ^ pattern.bits) & pattern.known &
                            selector.known) == zero;
        }
        const auto next = Bits(choice.source, serial);
        result = Select(match, Select(found, Join(result, next), next), result);
        found = found || match;
      }
      if (!fully_known) {
        auto uncovered = context_.bool_val(false);
        for (const auto& code : UncoveredMuxCodes(node)) {
          const auto pattern = SymbolicValue::Literal(context_, code);
          uncovered = uncovered || ((selector.bits ^ pattern.bits) &
                                    pattern.known & selector.known) == zero;
        }
        result = Select(uncovered, unknown, result);
      }
    }
  } else if (node.model == ModelKind::kGroup) {
    auto* payloads = this;
    if (access_context_) {
      if (!observation_payloads_) {
        observation_payloads_ = std::make_unique<SymbolicNetwork>(
            netlist_, context_, observation_assignments_, global_resets_);
      }
      // A group's selection is observed data, including its old port enables.
      payloads = observation_payloads_.get();
    }
    auto found = context_.bool_val(false), uncertain = context_.bool_val(false);
    const auto pad = [&](const SymbolicValue& value, unsigned width) {
      const auto size = value.bits.get_sort().bv_size();
      if (size == width) return value;
      const auto zero = context_.bv_val(0, width - size);
      return Concat({zero, zero}, value);
    };
    result = {unknown.bits.extract(0, 0), unknown.known.extract(0, 0)};
    // Sources are sorted widest first; accumulate narrow payloads before
    // padding.
    for (size_t source = node.one_hot_sources.size(); source-- > 0;) {
      const auto& descriptor = node.one_hot_sources[source];
      const auto enabled = OneHotActive(descriptor);
      const auto known = enabled.known == context_.bv_val(1, 1);
      const auto active = known && enabled.bits == context_.bv_val(1, 1);
      uncertain = uncertain || !known || (found && active);
      node.OneHotSourceBit(source, 0);
      const auto next = payloads->Bits(descriptor.bits, serial);
      const auto width = std::max(result.bits.get_sort().bv_size(),
                                  next.bits.get_sort().bv_size());
      result = Select(active, pad(next, width), pad(result, width));
      found = found || active;
    }
    result = Select(found && !uncertain, pad(result, node.Width()), unknown);
  } else {
    const auto source = node.inputs.find("Source");
    if (source != node.inputs.end()) result = Bits(source->second, serial);
  }
  const auto enable = node.inputs.find("Enable");
  if (enable != node.inputs.end()) {
    const auto active = access_context_
                            ? access_context_->Read(enable->second.at(0))
                            : Read(enable->second.at(0));
    result = Select(active.known == context_.bv_val(1, 1) &&
                        active.bits == context_.bv_val(1, 1),
                    result, unknown);
  }
  return result;
}
}  // namespace pattern
