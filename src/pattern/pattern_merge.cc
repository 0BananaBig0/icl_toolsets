// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_merge.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "pattern/pattern_data.h"
#include "pattern/pattern_values.h"

namespace pattern {
namespace {
class Merger {
 public:
  Merger(const Netlist& netlist, const std::vector<Operation>& operations,
         bool combine)
      : netlist_(netlist),
        operations_(operations),
        combine_(combine),
        one_hot_(netlist, &remaining_) {}

  std::vector<Operation> Run() {
    std::vector<Operation> result;
    while (position_ < operations_.size()) AppendNext(result);
    return result;
  }

 private:
  void AppendNext(std::vector<Operation>& result) {
    if (operations_[position_].command != "iMerge") {
      result.push_back(operations_[position_++]);
      return;
    }
    auto merged = Block();
    result.insert(result.end(), std::make_move_iterator(merged.begin()),
                  std::make_move_iterator(merged.end()));
  }

  bool CollectOwners(size_t root, std::set<size_t>& targets) {
    if (!remaining_) return false;
    --remaining_;
    std::vector<size_t> pending{root};
    while (!pending.empty()) {
      const auto id = pending.back();
      pending.pop_back();
      if (id == std::numeric_limits<size_t>::max() ||
          !targets.insert(id).second) {
        continue;
      }
      const auto& node = netlist_.nodes.at(id);
      if (node.model == ModelKind::kRegister ||
          (IsInputPort(node.kind) && node.scope == 0 &&
           !node.inputs.count("Source"))) {
        continue;
      }
      const auto append = [&](const std::vector<BitReference>& bits) {
        if (bits.size() > remaining_) return false;
        remaining_ -= bits.size();
        for (const auto& bit : bits) pending.push_back(bit.node);
        return true;
      };
      for (const auto& [name, bits] : node.inputs) {
        if (!append(bits)) return false;
      }
      for (const auto& choice : node.choices) {
        if (!append(choice.source)) return false;
      }
      for (const auto& source : node.one_hot_sources) {
        if (!append(source.bits)) return false;
        for (const auto& condition : one_hot_.Resolve(source)) {
          if (!remaining_) return false;
          --remaining_;
          pending.push_back(condition.enable.node);
          if (condition.signals && !append(*condition.signals)) return false;
        }
      }
      for (const auto& term : node.logic) {
        if (!append(term.signals)) return false;
      }
    }
    return true;
  }

  bool Batchable(const std::vector<Operation>& stream,
                 std::set<size_t>& targets, bool callback_owner) {
    if (!combine_ || stream.size() < 2 || stream.back().command != "iApply" ||
        !stream.back().arguments.empty()) {
      return false;
    }
    // Each stream owns whole physical objects, including controlling fill.
    try {
      bool pending = false;
      for (const auto& op : stream) {
        // Inherited context does not introduce a callback into this block.
        if (op.callback_execution && !callback_owner) return false;
        if (op.command == "iApply") {
          if (!pending || !op.arguments.empty()) return false;
          pending = false;
          continue;
        }
        const bool read = op.command == "iRead";
        if ((!read && op.command != "iWrite") ||
            (op.arguments.size() != 2 && !(read && op.arguments.size() == 1))) {
          return false;
        }
        const auto target = ResolvePdlTarget(netlist_, op.arguments[0]);
        if (op.callback) {
          if (std::any_of(
                  target.bits.begin(), target.bits.end(), [&](const auto& bit) {
                    const auto& node = netlist_.nodes.at(bit.node);
                    return (read ? node.read_callback : node.write_callback)
                        .has_value();
                  })) {
            return false;
          }
          // Filtered automatic candidates retain their original source anchors.
          continue;
        }
        if (!target.access_together.empty()) {
          return false;
        }
        ValidatePdlAccessTarget(netlist_, target, read);
        for (const auto& bit : target.bits) {
          if (!CollectOwners(bit.node, targets)) return false;
        }
        if (op.arguments.size() == 2) {
          PdlDataValue(context_, netlist_, target, op.arguments[1]);
        }
        pending = true;
      }
    } catch (const std::runtime_error&) {
      // Let normal scheduling report invalid operands with their source
      // context.
      return false;
    }
    return true;
  }

  std::vector<Operation> Block() {
    const auto& begin = operations_.at(position_++);
    if (begin.arguments != std::vector<std::string>{"-begin"}) {
      throw std::runtime_error(begin.origin + ": unmatched iMerge");
    }
    const size_t depth = begin.call_stack.size();
    std::vector<Operation> result;
    std::vector<std::vector<Operation>> streams;
    std::string invocation;
    while (position_ < operations_.size()) {
      const auto& operation = operations_[position_];
      if (operation.command == "iMerge" &&
          operation.call_stack.size() == depth &&
          operation.arguments == std::vector<std::string>{"-end"}) {
        break;
      }
      if (operation.call_stack.size() == depth &&
          operation.command == "iNote") {
        result.push_back(operation);
        ++position_;
        continue;
      }
      if (operation.call_stack.size() <= depth) {
        throw std::runtime_error(operation.origin + ": invalid iMerge body");
      }
      const auto& call = operation.call_stack[depth];
      if (streams.empty() || call != invocation) {
        streams.emplace_back();
        invocation = call;
      }
      AppendNext(streams.back());
    }
    if (position_ == operations_.size()) {
      throw std::runtime_error(begin.origin + ": unclosed iMerge");
    }
    ++position_;

    // Clears outside all call hardware do not obstruct same-side batching.
    std::vector<Operation> trailing;
    for (auto& first : streams) {
      const auto edge = std::find_if(
          first.begin(), first.end(),
          [](const auto& op) { return op.command != "iGetStatus"; });
      result.insert(result.end(), std::make_move_iterator(first.begin()),
                    std::make_move_iterator(edge));
      first.erase(first.begin(), edge);
      if (!first.empty()) break;
    }
    for (auto last = streams.rbegin(); last != streams.rend(); ++last) {
      while (!last->empty() && last->back().command == "iGetStatus") {
        trailing.push_back(std::move(last->back()));
        last->pop_back();
      }
      if (!last->empty()) break;
    }
    std::reverse(trailing.begin(), trailing.end());

    std::set<size_t> occupied;
    std::vector<std::vector<Operation>> batch;
    const auto flush = [&] {
      if (batch.empty()) return;
      std::vector<std::pair<size_t, size_t>> active;
      for (size_t i = 0; i < batch.size(); ++i) active.emplace_back(i, 0);
      // IEEE 7.9.18(i): preserve each call's apply order. Retire exhausted
      // streams so unequal lengths do not cause repeated empty scans.
      while (!active.empty()) {
        std::vector<std::pair<size_t, size_t>> next;
        Operation apply;
        for (auto [id, position] : active) {
          auto& stream = batch[id];
          const auto begin = result.size();
          while (stream[position].command != "iApply") {
            result.push_back(std::move(stream[position++]));
          }
          apply = std::move(stream[position++]);
          if (active.size() > 1) {
            auto site = std::make_shared<Operation>(apply);
            for (size_t i = begin; i < result.size(); ++i) {
              // A nested merge already recorded the original apply.
              if (!result[i].merged_apply) result[i].merged_apply = site;
            }
          }
          if (position != stream.size()) next.emplace_back(id, position);
        }
        result.push_back(std::move(apply));
        active = std::move(next);
      }
      batch.clear();
      occupied.clear();
    };
    for (auto& stream : streams) {
      std::set<size_t> targets;
      if (!Batchable(stream, targets, begin.callback_execution)) {
        flush();
        result.insert(result.end(), std::make_move_iterator(stream.begin()),
                      std::make_move_iterator(stream.end()));
        continue;
      }
      if (std::any_of(targets.begin(), targets.end(),
                      [&](size_t target) { return occupied.count(target); })) {
        flush();
      }
      occupied.insert(targets.begin(), targets.end());
      batch.push_back(std::move(stream));
    }
    flush();
    result.insert(result.end(), std::make_move_iterator(trailing.begin()),
                  std::make_move_iterator(trailing.end()));
    return result;
  }

  const Netlist& netlist_;
  const std::vector<Operation>& operations_;
  bool combine_;
  size_t position_ = 0;
  // Exhausted analysis retains the existing serial schedule.
  size_t remaining_ = 4 * 1024 * 1024;
  OneHotReadResolver one_hot_;
  z3::context context_;
};
}  // namespace

std::vector<Operation> MergeOperations(const Netlist& netlist,
                                       const std::vector<Operation>& operations,
                                       bool combine) {
  return Merger(netlist, operations, combine).Run();
}
}  // namespace pattern
