// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_pdl.h"

#include <algorithm>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "pdl/pdl_document.h"

namespace pattern {
namespace {
using View = std::string_view;

// Index the three module templates, without enumerating instance products.
struct Level {
  explicit Level(const std::vector<Segment>& segments) {
    for (const auto& segment : segments) {
      selectors.insert(segment.selector);
      children.insert(segment.instance);
    }
  }
  std::unordered_set<View> selectors, children;
};

struct Targets {
  const SegmentTree& tree;
  Level domains{tree.domains}, banks{tree.banks}, leaves{tree.leaves};

  size_t Width(View path) const {
    if (path == tree.instruction) return tree.capture.size();
    const auto dot = path.find('.');
    if (dot == View::npos || path.substr(0, dot) != tree.core) return 0;
    path.remove_prefix(dot + 1);
    for (const Level* level : {&domains, &banks, &leaves}) {
      if (level->selectors.count(path)) return 1;
      const auto end = path.find('.');
      if (end == View::npos || !level->children.count(path.substr(0, end))) {
        return 0;
      }
      path.remove_prefix(end + 1);
      if (level == &domains &&
          std::find(tree.releases.begin(), tree.releases.end(), path) !=
              tree.releases.end()) {
        return 1;
      }
    }
    return path == tree.payload ? tree.width : 0;
  }
};

struct Command {
  std::string name, target, bits;
};

bool Parse(const Targets& targets, View line, Command* command) {
  // Each cache key must be a complete Tcl command independent of surrounding
  // lines, including when nested inside a braced procedure body.
  if (line.size() > kSegmentCommandBytes ||
      line.find_first_of("\\{};\"#$") != View::npos) {
    return false;
  }
  const pdl::Document doc{std::string(line)};
  if (!doc.ok() || doc.commands().size() != 1) return false;
  const auto& words = doc.commands()[0].words;
  if (words.empty()) return false;
  for (const auto& word : words) {
    if (!word.literal || word.expanded || !word.variables.empty() ||
        (word.command_substitution && !word.vector_substitution)) {
      return false;
    }
  }
  command->name = words[0].value;
  if (command->name == "iApply" || command->name == "iReset") {
    return words.size() == 1;
  }
  const bool write = command->name == "iWrite";
  if ((!write && command->name != "iRead") || words.size() != 3) return false;
  const auto& path = words[1].value;
  const size_t index = path.find('[');
  command->target = path.substr(0, index);
  const size_t width = targets.Width(command->target);
  if (!width) return false;
  // The compact tree cannot distinguish a scalar from a one-bit vector.
  if (index != std::string::npos &&
      (width == 1 ||
       path.substr(index) != "[" + std::to_string(width - 1) + ":0]")) {
    return false;
  }
  const auto& data = words[2].value;
  if (data.size() != width + 2 || data.compare(0, 2, "0b") != 0 ||
      data.find_first_not_of(write ? "01" : "01x", 2) != std::string::npos) {
    return false;
  }
  command->bits = data.substr(2);
  return true;
}

View NextLine(View* source) {
  while (!source->empty()) {
    View line = source->substr(0, source->find('\n'));
    source->remove_prefix(std::min(source->size(), line.size() + 1));
    const auto start = line.find_first_not_of(" \t\r");
    if (start != View::npos) {
      return line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
    }
  }
  return {};
}
}  // namespace

bool ReadSegmentPdl(const SegmentTree& tree, const std::string& top,
                    const std::string& source, const std::string& entry,
                    const std::function<bool(const SegmentFrame&)>& apply) {
  View input = source;
  auto binding = NextLine(&input);
  if (binding == "iPDLLevel 0") binding = NextLine(&input);
  if (binding != "iProcsForModule " + top) return false;
  if (!entry.empty()) {
    const auto opener = NextLine(&input);
    if (opener != "iProc " + entry + " {} {") return false;
    const pdl::Document envelope(std::string(binding) + "\n" +
                                 std::string(opener) + "\n}");
    if (!envelope.ok() || envelope.commands().size() != 2) return false;
    const auto& proc = envelope.commands()[1].words;
    if (proc.size() != 4 || !proc[1].literal || proc[1].value != entry ||
        !proc[3].body) {
      return false;
    }
  }
  const Targets targets{tree};
  Command reset;
  if (!Parse(targets, NextLine(&input), &reset) || reset.name != "iReset") {
    return false;
  }

  // Repeated scan loads share validation within this input only. Retain the
  // common leading commands even when later frames visit unique registers.
  std::unordered_map<View, Command> cache;
  SegmentFrame frame;
  size_t expanded = 0;
  for (;;) {
    const auto line = NextLine(&input);
    if (line.empty()) return entry.empty() && !expanded;
    if (line == "}") {
      return !entry.empty() && !expanded && NextLine(&input).empty();
    }
    const auto found = cache.find(line);
    Command parsed;
    const Command* command;
    if (found != cache.end()) {
      command = &found->second;
    } else {
      if (!Parse(targets, line, &parsed)) return false;
      command = &parsed;
      if (cache.size() < 16384) cache.emplace(line, parsed);
    }
    if (!expanded) frame.offset = line.data() - source.data();
    if (command->name == "iApply") {
      if (!apply(frame)) return false;
      frame.writes.clear();
      frame.reads.clear();
      expanded = 0;
    } else {
      if (command->name == "iReset") return false;
      expanded += command->bits.size();
      auto& values = command->name == "iWrite" ? frame.writes : frame.reads;
      if (expanded > kSegmentFrameBits ||
          !values.emplace(command->target, command->bits).second) {
        return false;
      }
    }
  }
}
}  // namespace pattern
