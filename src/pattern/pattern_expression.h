// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_EXPRESSION_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_EXPRESSION_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "icl/icl_integer.h"

namespace pattern {
struct Constant {
  bool is_string = false;
  bool sized = false;
  // Decoded string, or most-significant-first numeric bits (0, 1, x).
  std::string data;
  // In an unsized Enum concatenation only the middle element resizes.
  // Different RefEnum users can supply different widths (6.3.11 c).
  uint32_t prefix_bits = 0;
  uint32_t suffix_bits = 0;
  bool NeedsContext() const { return prefix_bits || suffix_bits; }
  size_t MinimumWidth() const;
  int64_t AsInteger() const;
  __uint128_t AsWideInteger() const;
  Constant Sized(size_t width) const;
};

enum class ConstantUse { kValue, kEnumMember };
Constant EvaluateConstant(
    const std::vector<icl::SourceToken>& tokens, size_t begin, size_t end,
    const std::function<Constant(const std::string&)>& parameter,
    size_t context_width = 0, size_t max_string_bytes = 1024 * 1024,
    ConstantUse use = ConstantUse::kValue);

using icl::EvaluateInteger;
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_EXPRESSION_H_
