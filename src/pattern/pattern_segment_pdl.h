// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_PDL_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_PDL_H_

#include <cstddef>
#include <functional>
#include <map>
#include <string>

#include "pattern/pattern_segment_tree.h"

namespace pattern {
inline constexpr size_t kSegmentCommandBytes = 4096;
inline constexpr size_t kSegmentFrameBits = 256 * 1024;

struct SegmentFrame {
  // Whole registers by dotted path, MSB first.
  std::map<std::string, std::string> writes, reads;
  size_t offset = 0;  // Source byte offset of the first command in this group.
};

// One implicit leading reset, then static apply groups. Empty entry selects
// main. Discard all provisional results on unsupported input or callback veto.
bool ReadSegmentPdl(const SegmentTree& tree, const std::string& top,
                    const std::string& source, const std::string& entry,
                    const std::function<bool(const SegmentFrame&)>& apply);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_PDL_H_
