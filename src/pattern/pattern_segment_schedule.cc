// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_schedule.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>

#include "pattern/pattern_segment_pdl.h"
#include "utility/json.h"

namespace pattern {
namespace {
const Segment* Child(const std::vector<Segment>& children, std::string* path) {
  const auto dot = path->find('.');
  if (dot == std::string::npos) return nullptr;
  const auto name = path->substr(0, dot);
  path->erase(0, dot + 1);
  for (const auto& child : children) {
    if (child.instance == name) return &child;
  }
  return nullptr;
}

bool Assignment(std::string& text, size_t& expanded, std::string_view command,
                const std::string& name, const std::string& bits) {
  constexpr std::string_view kPrefix = " 0b";
  const auto bytes =
      command.size() + name.size() + kPrefix.size() + bits.size();
  expanded += bits.size();
  if (bytes > kSegmentCommandBytes || expanded > kSegmentFrameBits) {
    return false;
  }
  text += command;
  text += name;
  text += kPrefix;
  text += bits;
  text += '\n';
  return true;
}

// Only the selected route participates in capture and shift. A closed
// subtree retains its updates, including its local release chain.
class SegmentState {
 public:
  SegmentState(const SegmentTree& tree, std::string* output)
      : tree_(tree), output_(output), zero_(tree.width, '0') {}

  bool Instruction(const SegmentFrame& frame) {
    const auto& key = tree_.instruction;
    if (frame.writes.size() != 1 || frame.reads.size() != 1 ||
        frame.reads.begin()->first != key ||
        frame.writes.begin()->first != key ||
        frame.reads.begin()->second != tree_.capture) {
      return false;
    }
    const auto& bits = frame.writes.begin()->second;
    if (std::find(tree_.opcodes.begin(), tree_.opcodes.end(), bits) ==
        tree_.opcodes.end()) {
      return false;
    }
    size_t expanded = 0;
    if (!Assignment(*output_, expanded, "iWrite ", key, bits) ||
        !Assignment(*output_, expanded, "iRead ", key, tree_.capture)) {
      return false;
    }
    *output_ += "iApply\n";
    return true;
  }

  bool Open(const std::string& path) const { return held_.count(path); }

  bool Scan(const SegmentFrame& frame, bool complete) {
    // Stage all changes. The previous path and previous reset levels stay
    // authoritative even when the load opens a gate or releases a stage.
    size_t writes = 0, reads = 0, expanded = 0;
    std::vector<std::pair<std::string, std::string>> changes;
    const auto shift = [&](const std::string& name, bool reset = false,
                           bool release = false, bool payload = false) {
      const auto value = held_.find(name);
      const auto& old =
          value == held_.end() ? (payload ? zero_ : low_) : value->second;
      const auto read = frame.reads.find(name);
      const auto write = frame.writes.find(name);
      if (read != frame.reads.end()) {
        if (read->second != old) return false;
        ++reads;
      }
      const bool load = write != frame.writes.end();
      if (load) ++writes;
      if (reset) {
        if (load || old != low_) return false;
      } else {
        if (complete && !load) return false;
        const auto& next = load ? write->second : old;
        if (next != old) {
          if (release && old == "1") return false;
          changes.emplace_back(name, next);
        }
        if (!Assignment(*output_, expanded, "iWrite ", name, next)) {
          return false;
        }
      }
      return read == frame.reads.end() ||
             Assignment(*output_, expanded, "iRead ", name, old);
    };
    const auto core = tree_.core + ".";
    for (const auto& d : tree_.domains) {
      const auto gate = core + d.selector;
      if (!shift(gate)) return false;
      if (!Open(gate)) continue;
      const auto root = core + d.instance + ".";
      bool reset = false;
      for (const auto& stage : tree_.releases) {
        const auto name = root + stage;
        if (!shift(name, reset, true)) return false;
        reset = reset || !Open(name);
      }
      for (const auto& b : tree_.banks) {
        if (!shift(root + b.selector, reset)) return false;
        if (!Open(root + b.selector)) continue;
        const auto bank = root + b.instance + ".";
        for (const auto& p : tree_.leaves) {
          if (!shift(bank + p.selector)) return false;
          if (Open(bank + p.selector) &&
              !shift(bank + p.instance + "." + tree_.payload, false, false,
                     true)) {
            return false;
          }
        }
      }
    }
    if (writes != frame.writes.size() || reads != frame.reads.size()) {
      return false;
    }
    for (const auto& [name, bits] : changes) {
      if (bits.find('1') == std::string::npos) {
        held_.erase(name);
      } else {
        held_[name] = bits;
      }
    }
    *output_ += "iApply\n";
    return true;
  }

  bool Request(const SegmentFrame& frame, std::string* insertions) {
    if (frame.writes.size() + frame.reads.size() != 1) return false;
    const auto& [path, bits] =
        *(frame.writes.empty() ? frame.reads : frame.writes).begin();
    if (path.compare(0, tree_.core.size() + 1, tree_.core + ".") != 0) {
      return false;
    }
    auto suffix = path.substr(tree_.core.size() + 1);
    const auto* d = Child(tree_.domains, &suffix);
    if (!d) return false;
    const auto gate = tree_.core + "." + d->selector;
    const auto root = tree_.core + "." + d->instance + ".";
    if (!Open(gate)) {
      SegmentFrame route;
      if (!active_.empty()) route.writes[active_] = "0";
      route.writes[gate] = "1";
      if (!Scan(route, false)) return false;
      active_ = gate;
    }
    for (const auto& stage : tree_.releases) {
      if (suffix == stage) {
        if (frame.writes.empty() || bits != "1") return false;
        return Scan(frame, false);
      }
      const auto control = root + stage;
      if (!Open(control)) {
        if (!insertions || !Set(control)) return false;
        size_t expanded = 0;
        if (!Assignment(*insertions, expanded, "iWrite ", control, "1")) {
          return false;
        }
        *insertions += "iApply\n";
      }
    }
    const auto* b = Child(tree_.banks, &suffix);
    const auto* leaf = Child(tree_.leaves, &suffix);
    if (!b || !leaf || suffix != tree_.payload) return false;
    const auto bank = root + b->selector;
    const auto bit = root + b->instance + "." + leaf->selector;
    return (Open(bank) || Set(bank)) && (Open(bit) || Set(bit)) &&
           Scan(frame, false);
  }

 private:
  bool Set(const std::string& name) {
    SegmentFrame frame;
    frame.writes[name] = "1";
    return Scan(frame, false);
  }

  const SegmentTree& tree_;
  std::string* output_;
  const std::string zero_, low_ = "0";
  std::unordered_map<std::string, std::string> held_;
  std::string active_;
};
}  // namespace

std::optional<SegmentSchedule> ScheduleSegments(const SegmentTree& tree,
                                                const std::string& top,
                                                const std::string& source,
                                                const std::string& entry) {
  const auto header = "iPDLLevel 0\niProcsForModule " + top + "\niReset\n";
  SegmentSchedule result{header, {}};
  SegmentState state(tree, &result.pattern);
  bool first = true, complete = false;
  size_t copied = 0;
  const auto visit = [&](const SegmentFrame& frame) {
    if (first) {
      first = false;
      complete = frame.writes.count(tree.instruction);
      if (complete) return state.Instruction(frame);
      if (!entry.empty()) return false;
      SegmentFrame ir;
      ir.writes[tree.instruction] = tree.opcode;
      ir.reads[tree.instruction] = tree.capture;
      if (!state.Instruction(ir)) return false;
    }
    if (complete) return state.Scan(frame, true);
    std::string before;
    if (!state.Request(frame, &before)) return false;
    if (!before.empty()) {
      result.released.append(source, copied, frame.offset - copied);
      result.released += before;
      copied = frame.offset;
    }
    return true;
  };
  if (!ReadSegmentPdl(tree, top, source, entry, visit) || first) {
    return std::nullopt;
  }
  if (!entry.empty()) return result;
  result.released.append(source, copied, std::string::npos);
  if (copied) {
    // Replay the published caller without automatic releases. Compare all
    // route setup, selected loads and captures, not just terminal state.
    std::string replay;
    SegmentState check(tree, &replay);
    size_t offset = result.pattern.find("iApply\n") + 7;
    if (!ReadSegmentPdl(tree, top, result.released, "",
                        [&](const SegmentFrame& frame) {
                          if (!check.Request(frame, nullptr) ||
                              result.pattern.compare(offset, replay.size(),
                                                     replay) != 0) {
                            return false;
                          }
                          offset += replay.size();
                          replay.clear();
                          return true;
                        }) ||
        offset != result.pattern.size()) {
      return std::nullopt;
    }
  }
  return result;
}

std::string SegmentResetStructure(const SegmentTree& tree) {
  std::string json = "{";
  const auto add = [&](const std::string& name, const std::string& control) {
    if (json.size() > 1) json += ',';
    json += icl::Json::String(name).Serialize() + ":" +
            icl::Json::String(control).Serialize();
  };
  for (const auto& d : tree.domains) {
    const auto root = tree.core + "." + d.instance;
    const auto control = root + "." + tree.releases.back();
    add(root, control);
    std::string previous;
    for (const auto& stage : tree.releases) {
      if (!previous.empty()) {
        add(root + "." + stage.substr(0, stage.find('.')), previous);
      }
      previous = root + "." + stage;
    }
    for (const auto& bank : tree.banks) {
      const auto path = root + "." + bank.instance;
      add(path, control);
      for (const auto& child : tree.leaves) {
        add(path + "." + child.instance, control);
      }
    }
  }
  return json + "}\n";
}
}  // namespace pattern
