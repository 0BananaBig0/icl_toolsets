// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_SCHEDULE_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_SCHEDULE_H_

#include "pattern/pattern_segment_tree.h"

namespace pattern {
struct SegmentSchedule {
  std::string pattern, released;
};

// A static, monotone reset-release workload or complete TAP load replay.
// Unsupported operations leave the general scheduler in charge.
std::optional<SegmentSchedule> ScheduleSegments(const SegmentTree& tree,
                                                const std::string& top,
                                                const std::string& source,
                                                const std::string& entry);
std::string SegmentResetStructure(const SegmentTree& tree);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_SEGMENT_SCHEDULE_H_
