// Copyright 2024 The ICL Format Authors.
//
// SPDX-License-Identifier: MIT
// See LICENSE in the project root for license information.
//
// The driver ties the three passes together and owns the resulting AST:
//
//   input text --[bison+flex]--> AST --[layout]--> lines --[render]--> text
//
// It also exposes the small factory helpers the grammar actions call, so the
// .yy file stays readable, and it owns the parser's diagnostic state (the
// first syntax error), which used to live in a file-scope global.

#ifndef ICL_TOOLSETS_SRC_ICL_ICL_DRIVER_H_
#define ICL_TOOLSETS_SRC_ICL_ICL_DRIVER_H_

#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "icl/format_tree.h"
#include "icl/icl_ast.h"
#include "utility/width_checks.h"

namespace icl {

// Strict generation checks token spelling up front and local constraints
// on the winning modules. It does not validate each file in isolation.
enum class GenerationMode { kDefault, kStrict };

class IclDriver {
 public:
  explicit IclDriver(
      bool skip_child_blocks = false, bool strict_ieee = false,
      toolsets::WidthChecks widths = toolsets::WidthChecks::kImmediate,
      GenerationMode generation = GenerationMode::kDefault)
      : skip_child_blocks_(skip_child_blocks),
        strict_ieee_(strict_ieee),
        widths_(widths),
        generation_(generation) {}
  void WidthError(SourceSpan span, const std::string& message) {
    if (widths_ == toolsets::WidthChecks::kImmediate) {
      ReportConstraint(span, message);
    }
  }
  bool StrictIeee() const { return strict_ieee_; }
  bool StrictTokens() const {
    return strict_ieee_ || generation_ == GenerationMode::kStrict;
  }
  // The delimiters have already been matched. A trailing slash in the
  // payload cannot borrow the closing star to start a nested comment.
  static bool NestedComment(std::string_view block) {
    return block.substr(2, block.size() - 4).find("/*") !=
           std::string_view::npos;
  }

  void Extension(SourceSpan span, const std::string& name) {
    if (strict_ieee_) {
      SetParseDiagnostic(span, name + " is not IEEE 1687-2014 syntax");
    }
  }
  void Conditional(SourceSpan span) {
    if (StrictTokens()) {
      SetParseDiagnostic(span,
                         "Tessent conditional ?: is absent from the IEEE "
                         "1687-2014 6.4.10 grammar");
    } else if (warning_message_.empty()) {
      warning_span_ = span;
      warning_message_ =
          "IEEE 1687-2014 6.4.10 mentions conditional expressions but omits "
          "their grammar. Using Tessent one-bit ?: with left grouping. "
          "An unknown selector yields X.";
    }
  }
  void ActiveSignalWarning(SourceSpan span, const std::string& name) {
    // The frontends share one warning per document. Keep the location of
    // any conditional diagnostic already issued by the grammar.
    if (warning_message_.empty()) {
      warning_span_ = {span.first_line, span.first_line, span.first_column,
                       span.first_column + static_cast<int>(name.size())};
    } else {
      warning_message_ += " ";
    }
    warning_message_ +=
        "IEEE 1687-2014 6.4.17 leaves the combined range of ActiveSignals "
        "unspecified. For " +
        name + ", using the outer bounds and the first selection's direction.";
  }
  void NestedParameterWarning(SourceSpan span, const std::string& name) {
    if (warning_message_.empty()) {
      warning_span_ = span;
    } else {
      warning_message_ += " ";
    }
    warning_message_ +=
        "Too many distinct parameter bindings, nested parameter checks "
        "incomplete starting at Module " +
        name + " on line " + std::to_string(span.first_line) + ".";
  }
  void RegisterLoadWarning(SourceSpan span) {
    if (warning_message_.empty()) {
      warning_span_ = span;
    } else {
      warning_message_ += " ";
    }
    warning_message_ +=
        "Too many X pattern comparisons, register load and reset checks "
        "incomplete starting at DefaultLoadValue on line " +
        std::to_string(span.first_line) + ".";
  }
  void GroupAddressWarning(SourceSpan span) {
    if (warning_message_.empty()) {
      warning_span_ = span;
    } else {
      warning_message_ += " ";
    }
    warning_message_ +=
        "Work limit reached, group address checks incomplete starting at "
        "OneHotDataGroup on line " +
        std::to_string(span.first_line) + ".";
  }
  const SourceSpan& warning_span() const { return warning_span_; }
  const std::string& warning_message() const { return warning_message_; }

  void CheckBody(const std::string& kind, const std::vector<AstNode*>& nodes,
                 SourceSpan span);
  IclDriver(const IclDriver&) = delete;
  IclDriver& operator=(const IclDriver&) = delete;

  // ---- factory helpers used by the grammar actions ----
  AstUnit& unit() { return unit_; }
  const AstUnit& unit() const { return unit_; }
  bool IsChildBlockBoundary(std::string_view comment) const;

  AstStatement* MakeStatement(const std::string& text, SourceSpan span) {
    return unit_.Make<AstStatement>(text, span);
  }

  AstStatement* MakeLogicStatement(LogicValue value, SourceSpan span) {
    return unit_.Make<AstStatement>(value.text + ";", span, NamedKind::kNone,
                                    "", std::nullopt, value.expression);
  }

  AstStatement* MakeParameter(const std::string& keyword,
                              const std::string& name, const std::string& text,
                              ParsedValue value, SourceSpan span) {
    return unit_.Make<AstStatement>(text, span,
                                    keyword == "Parameter"
                                        ? NamedKind::kParameter
                                        : NamedKind::kLocalParameter,
                                    name, std::move(value));
  }

  void CheckNamedValues(const std::vector<AstNode*>& body, bool module);

  // A `PortGroup { a, b }` with its elements in source order.
  //
  // One line when the list holds only names, several when it also holds a
  // comment: a `//` comment cannot stay inline, because it would comment out
  // the closing brace.
  AstNode* MakePortGroup(const std::string& name,
                         std::vector<PortGroupItem> items, SourceSpan span) {
    // Validate separators before folding; comments must not hide a missing
    // name.
    bool need_name = true;
    for (const auto& item : items) {
      if (item.is_name) {
        if (!need_name) {
          SetParseDiagnostic(span.first_line,
                             "expected comma between PortGroup names");
        }
        need_name = false;
      } else if (item.is_comma) {
        if (need_name) {
          SetParseDiagnostic(span.first_line,
                             "expected PortGroup name before comma");
        }
        need_name = true;
      }
    }
    if (need_name) {
      SetParseDiagnostic(span.first_line, "expected PortGroup name");
    }
    // Fold adjacent names/commas only, preserving intervening comments.
    std::vector<PortGroupItem> folded;
    for (PortGroupItem& item : items) {
      if (item.is_comma && !folded.empty() && folded.back().is_name) {
        folded.back().text += ",";
        continue;
      }
      folded.push_back(std::move(item));
    }

    bool has_comment = false;
    for (const PortGroupItem& item : folded) {
      if (!item.is_name) has_comment = true;
    }

    if (!has_comment) {
      std::string joined;
      for (const PortGroupItem& item : folded) {
        if (!joined.empty()) joined += " ";
        joined += item.text;
      }
      return unit_.Make<AstStatement>("PortGroup " + name + " {" + joined + "}",
                                      span);
    }

    std::vector<AstNode*> body;
    for (const PortGroupItem& item : folded) {
      if (item.is_name || item.is_comma) {
        body.push_back(unit_.Make<AstStatement>(item.is_comma ? "," : item.text,
                                                item.span));
      } else {
        body.push_back(item.node);
      }
    }
    AstBlock* block = unit_.Make<AstBlock>("PortGroup " + name, span);
    block->body() = std::move(body);
    return block;
  }

  AstBlock* MakeBlock(const std::string& header, std::vector<AstNode*> body,
                      SourceSpan span) {
    CheckAddressContext(header, body);
    CheckNamedValues(body, header.rfind("Module ", 0) == 0);
    AstBlock* block = unit_.Make<AstBlock>(header, span);
    block->body() = std::move(body);
    return block;
  }

  AstNode* AddComment(const std::string& text, SourceSpan span) {
    return unit_.Make<AstComment>(text, span);
  }

  // ---- parser diagnostics ----
  ParsedValue NumberLiteral(const std::string& text, int line);
  void CheckBlockItems(const std::string& kind,
                       const std::vector<AstNode*>& body, int line);
  void CheckAddressContext(const std::string& header,
                           const std::vector<AstNode*>& body);

  struct ModuleError {
    SourceSpan span;
    std::string message;
  };
  // Keep local constraints with their definition until 6.4.5(a) replacement
  // is resolved. Scanner and grammar failures still invalidate the document.
  void ReportConstraint(SourceSpan span, const std::string& message) {
    if (StrictTokens() && pending_module_) {
      module_errors_.try_emplace(pending_module_, ModuleError{span, message});
    } else {
      SetParseDiagnostic(span, message);
    }
  }
  const ModuleError* ErrorFor(const AstBlock* module) const {
    const auto it = module_errors_.find(module);
    return it == module_errors_.end() ? nullptr : &it->second;
  }

  void CheckEnumMember(const std::string& name, const ParsedValue& value,
                       int line) {
    if (!enum_members_.insert(name).second) {
      ReportConstraint(line, "duplicate Enum member: " + name);
    }
    if (value.width && enum_width_ && value.width != enum_width_) {
      ReportConstraint(line, "Enum member widths must match");
    }
    if (value.width) enum_width_ = value.width;
  }

  void CheckEnum(const std::string& name, int line) {
    if (!enum_names_.insert(name).second) {
      ReportConstraint(line, "duplicate Enum name: " + name);
    }
    enum_members_.clear();
    enum_width_ = 0;
  }

  AstBlock* OpenModule(const std::string& header, SourceSpan span) {
    pending_module_ = unit_.Make<AstBlock>(header, span);
    unit_.top_level().push_back(pending_module_);
    return pending_module_;
  }
  void AppendModuleItem(AstNode* node) {
    pending_module_->body().push_back(node);
  }
  void EndModule() {
    pending_module_ = nullptr;
    deferred_widths_.clear();
    enum_names_.clear();
    access_link_names_.clear();
  }
  void RecordMatch(const char* text, size_t size, bool icl, SourceSpan span);
  bool Parse(const std::string& text, std::string* error);
  std::string Render(int indent_width) const;

  void CheckInstructionName(const std::string& name, int line) {
    if (!instruction_names_.insert(name).second) {
      ReportConstraint(line, "duplicate AccessLink instruction: " + name);
    }
  }

  void CheckAccessLink(const std::string& name, int line) {
    if (!access_link_names_.insert(name).second) {
      ReportConstraint(line, "duplicate AccessLink name: " + name);
    }
    instruction_names_.clear();
  }

  void CheckChainName(const std::string& name, int line) {
    if (!chain_names_.insert(name).second) {
      ReportConstraint(line, "duplicate Chain name: " + name);
    }
  }
  //
  // Called by the bison error hook. Only the *first* error is kept: later ones
  // are almost always cascades of it, and reporting them buries the cause.
  void SetParseDiagnostic(int line, const std::string& message) {
    // Semantic checks with only a line number retain a whole-line range.
    SetParseDiagnostic(SourceSpan{line, line, 0, 0}, message);
  }
  void SetParseDiagnostic(SourceSpan span, const std::string& message) {
    if (has_error_) return;
    has_error_ = true;
    error_span_ = span;
    error_message_ = message;
  }

  // Source spans use 1-based byte columns; zero columns mean line-only errors.
  // Parse's return value indicates success; these accessors describe failure.
  int error_line() const { return error_span_.first_line; }
  const SourceSpan& error_span() const { return error_span_; }
  const std::string& error_message() const { return error_message_; }

  // The AST as text (`--ast`). Returned rather than printed, so that the
  // shared job layer can hand it to either front end without doing I/O.
  std::string AstToString() const;

 private:
  void ReportConstraint(int line, const std::string& message) {
    ReportConstraint(SourceSpan{line, line, 0, 0}, message);
  }
  std::unordered_map<const AstBlock*, ModuleError> module_errors_;
  struct DeferredWidth {
    std::string parameter;
    std::string digits;
    char base;
    int line;
  };
  std::vector<DeferredWidth> deferred_widths_;
  AstBlock* pending_module_ = nullptr;
  size_t scan_offset_ = 0;
  bool hierarchical_index_ = false;
  AstUnit unit_;
  std::unordered_set<std::string> enum_members_;
  std::unordered_set<std::string> enum_names_;
  size_t enum_width_ = 0;
  std::unordered_set<std::string> chain_names_;
  std::unordered_set<std::string> instruction_names_;
  std::unordered_set<std::string> access_link_names_;

  const bool skip_child_blocks_;
  const bool strict_ieee_;
  const toolsets::WidthChecks widths_;
  const GenerationMode generation_;
  bool has_error_ = false;
  SourceSpan repeated_property_;
  SourceSpan warning_span_;
  std::string warning_message_;
  SourceSpan error_span_;
  std::string error_message_;
};

}  // namespace icl

#endif  // ICL_TOOLSETS_SRC_ICL_ICL_DRIVER_H_
