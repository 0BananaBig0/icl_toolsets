// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_TREE_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_TREE_H_

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace pattern {
class Design;

struct Segment {
  std::string selector, instance;
};

// One shared description per level, ordered from scan input to scan output.
struct SegmentTree {
  std::string core, instruction, capture, opcode, payload;
  size_t width = 0;
  std::vector<Segment> domains, banks, leaves;
  std::vector<std::string> releases;  // Register paths relative to each domain.
  std::vector<std::string> opcodes;   // All IR codes for this scan interface.
};

// Use the general elaborator if any connection or behavior is unproven.
std::optional<SegmentTree> CompactSegmentTree(const Design& design,
                                              const std::string& top);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_TREE_H_
