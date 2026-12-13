// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_UTILITY_WIDTH_CHECKS_H_
#define ICL_TOOLSETS_SRC_UTILITY_WIDTH_CHECKS_H_

namespace toolsets {
// Generation validates widths against the elaborated model or at iApply.
// Reporting them sooner would bypass Tcl's catch and rollback semantics.
enum class WidthChecks { kImmediate, kDuringGeneration };
}  // namespace toolsets
#endif  // ICL_TOOLSETS_SRC_UTILITY_WIDTH_CHECKS_H_
