// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_ICL_ICL_VALIDATION_H_
#define ICL_TOOLSETS_SRC_ICL_ICL_VALIDATION_H_
namespace icl {
class ParsedDocument;
class IclDriver;
bool ValidateIcl(const ParsedDocument& document, IclDriver& driver);
}  // namespace icl
#endif  // ICL_TOOLSETS_SRC_ICL_ICL_VALIDATION_H_
