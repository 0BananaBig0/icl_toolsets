// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_ICL_ICL_INTEGER_H_
#define ICL_TOOLSETS_SRC_ICL_ICL_INTEGER_H_
#include <cstdint>
#include <functional>

#include "icl/icl_ast.h"
namespace icl {
std::optional<size_t> LiteralInteger(const std::string& digits, char base);
// Little-endian magnitude of a known literal, independent of its declared
// width.
std::vector<uint32_t> LiteralWords(const std::string& digits, char base);
// Width zero means the target size is still unknown.
bool HasUnknown(const std::string& digits, char base, size_t width);
bool FitsWidth(const std::string& digits, char base, size_t width);
int64_t EvaluateInteger(
    const std::vector<icl::SourceToken>& tokens, size_t begin, size_t end,
    const std::function<int64_t(const std::string&)>& parameter);
}  // namespace icl
#endif  // ICL_TOOLSETS_SRC_ICL_ICL_INTEGER_H_
