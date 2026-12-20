// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pdl/pdl_document.h"

#include <tcl.h>

#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <functional>
#include <iterator>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

#include "icl/icl_integer.h"
#include "icl/icl_semantics.h"

namespace pdl {
namespace {

using TclCount = decltype(Tcl_Parse{}.numWords);

Tcl_Interp* ParserInterpreter() {
  // Tcl_ParseExpr uses interpreter stack storage. Never call Tcl_Init or Eval.
  static thread_local std::unique_ptr<Tcl_Interp, decltype(&Tcl_DeleteInterp)>
      interpreter(Tcl_CreateInterp(), Tcl_DeleteInterp);
  return interpreter.get();
}
const std::map<std::string, CommandSpec>& Specs() {
  static const std::map<std::string, CommandSpec> kSpecs = {
      {"iPDLLevel", {1, 3, 0}},
      {"iProcsForModule", {1, 3, 0}},
      {"iProc", {3, 3, 0}},
      {"iUseProcNameSpace", {1, 1, 0}},
      {"iPrefix", {1, 1, 0}},
      {"iCall", {1, INT_MAX, 0}},
      {"iReset", {0, 1, 0}},
      {"iRead", {1, 2, 0}},
      {"iWrite", {2, 4, 0}},
      {"iScan", {2, 11, 0}},
      {"iOverrideScanInterface", {1, INT_MAX, 0}},
      {"iApply", {0, 1, 0}},
      {"iClock", {1, 1, 0}},
      {"iClockOverride", {1, 7, 0}},
      {"iRunLoop", {1, 3, 0}},
      {"iMerge", {1, 1, 0}},
      {"iTake", {0, 2, 0}},
      {"iRelease", {1, 1, 0}},
      {"iNote", {0, INT_MAX, 0}},
      {"iState", {2, 3, 0}},
      {"iGetReadData", {1, 4, 1}},
      {"iGetMiscompares", {1, 4, 1}},
      {"iGetStatus", {0, 1, 1}},
      {"iSetFail", {1, 2, 1}}};
  return kSpecs;
}

std::string Text(const std::string& source, ByteRange range) {
  return source.substr(range.begin, range.end - range.begin);
}

bool IsEscaped(std::string_view text, size_t offset) {
  size_t begin = offset;
  while (begin && text[begin - 1] == '\\') --begin;
  return (offset - begin) % 2 != 0;
}

std::string NormalizeContinuations(std::string text) {
  size_t i = 0;
  while ((i = text.find("\\\r\n", i)) != std::string::npos) {
    // Tcl expects LF for a continuation. An escaped backslash leaves
    // the original CRLF intact, including both bytes of a comment terminator.
    if (!IsEscaped(text, i)) {
      text[i + 1] = '\n';
      text[i + 2] = ' ';
    }
    i += 3;
  }
  return text;
}

// A continuation changes whitespace, not whether a word is constant.
bool LiteralParts(const Tcl_Token& word) {
  return std::all_of(&word + 1, &word + 1 + word.numComponents,
                     [](const Tcl_Token& part) {
                       return part.type == TCL_TOKEN_TEXT ||
                              (part.type == TCL_TOKEN_BS && part.size >= 2 &&
                               part.start[1] == '\n');
                     });
}

// Tcl defers {*} expansion when it sees a backslash token, even when
// the only substitutions in a grouped list are line continuations. Give
// its list parser whitespace at those positions. Keep the original byte
// offsets so LiteralValue can recover the exact value of each element.
std::string ContinuedLists(const Tcl_Parse& parsed) {
  std::string text;
  for (TclCount i = 0; i < parsed.numTokens;) {
    const auto& word = parsed.tokenPtr[i];
    if (word.type == TCL_TOKEN_EXPAND_WORD && word.size >= 5 &&
        (word.start[3] == '{' || word.start[3] == '"') && LiteralParts(word)) {
      for (TclCount j = 1; j <= word.numComponents; ++j) {
        const auto& part = parsed.tokenPtr[i + j];
        if (part.type != TCL_TOKEN_BS) continue;
        if (text.empty()) text.assign(parsed.commandStart, parsed.commandSize);
        std::fill_n(text.begin() + (part.start - parsed.commandStart),
                    part.size, ' ');
      }
    }
    i += word.numComponents + 1;
  }
  return text;
}

std::string LiteralValue(std::string text) {
  std::string value;
  value.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\\' && i + 1 < text.size()) {
      size_t end = i + 1;
      if (text[end] == '\r' && end + 1 < text.size()) ++end;
      if (text[end] == '\n') {
        while (end + 1 < text.size() &&
               (text[end + 1] == ' ' || text[end + 1] == '\t')) {
          ++end;
        }
        value += ' ';
        i = end;
        continue;
      }
      value += text[i++];
    }
    value += text[i];
  }
  return value;
}

bool IsListSpace(char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' ||
         c == '\v';
}

// Tcl's parser recursively descends substitutions before returning tokens.
// Walk their delimiters first, leaving syntax validation to Tcl itself.
size_t ExcessiveNesting(std::string_view text, int depth, bool expression) {
  enum class Mode { kScript, kExpression, kQuote, kArray };
  struct Frame {
    Mode mode;
    bool command_start = true, word_start = true;
  };
  std::vector<Frame> frames{{expression ? Mode::kExpression : Mode::kScript}};
  for (size_t i = 0; i < text.size(); ++i) {
    auto& frame = frames.back();
    const char c = text[i];
    const bool script = frame.mode == Mode::kScript;
    const bool expr = frame.mode == Mode::kExpression;
    if (c == '\\') {
      if (i + 1 < text.size()) {
        const bool continuation = text[i + 1] == '\n';
        ++i;
        if (continuation) {
          while (i + 1 < text.size() &&
                 (text[i + 1] == ' ' || text[i + 1] == '\t')) {
            ++i;
          }
          if (script) frame.word_start = true;
          continue;
        }
      }
      frame.command_start = frame.word_start = false;
      continue;
    }
    if (script && frame.command_start && c == '#') {
      while (i < text.size() && text[i] != '\n') {
        if (text[i] == '\\' && i + 1 < text.size()) ++i;
        ++i;
      }
      continue;
    }
    if (script && (IsListSpace(c) || c == ';')) {
      frame.word_start = true;
      if (c == '\n' || c == ';') frame.command_start = true;
      continue;
    }
    if (c == ']' && script && frames.size() > 1) {
      frames.pop_back();
      --depth;
      continue;
    }
    if (c == ')' && frame.mode == Mode::kArray) {
      frames.pop_back();
      --depth;
      continue;
    }
    if (c == '"' && frame.mode == Mode::kQuote) {
      frames.pop_back();
      continue;
    }
    const bool word_start = frame.word_start;
    frame.command_start = frame.word_start = false;
    if (c == '{' && (expr || (script && word_start))) {
      if (script && text.substr(i, 3) == "{*}" && i + 3 < text.size() &&
          !IsListSpace(text[i + 3]) && text[i + 3] != ';' &&
          text[i + 3] != ']') {
        i += 2;
        frame.word_start = true;
        continue;
      }
      int braces = 1;
      while (++i < text.size()) {
        if (text[i] == '\\' && i + 1 < text.size()) {
          ++i;
        } else if (text[i] == '{') {
          ++braces;
        } else if (text[i] == '}' && --braces == 0) {
          break;
        }
      }
    } else if (c == '"' && (expr || (script && word_start))) {
      frames.push_back({Mode::kQuote});
    } else if (c == '[') {
      if (++depth > 128) return i;
      frames.push_back({Mode::kScript});
    } else if (c == '$' && i + 1 < text.size()) {
      if (text[i + 1] == '{') {
        i = text.find('}', i + 2);
        if (i == std::string_view::npos) break;
        continue;
      }
      const size_t start = i + 1;
      size_t end = start;
      while (end < text.size()) {
        const unsigned char ch = text[end];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            (ch >= '0' && ch <= '9') || ch == '_' || ch >= 128) {
          ++end;
        } else if (ch == ':' && end + 1 < text.size() && text[end + 1] == ':') {
          while (end < text.size() && text[end] == ':') ++end;
        } else {
          break;
        }
      }
      if (end > start && end < text.size() && text[end] == '(') {
        if (++depth > 128) return end;
        frames.push_back({Mode::kArray});
        i = end;
      } else {
        i = end - 1;
      }
    }
  }
  return std::string_view::npos;
}

// SplitList validates the list first; this walk only recovers original spans.
std::vector<ByteRange> ListSpans(const std::string& source, ByteRange range) {
  const auto continuation = [&](size_t i) -> size_t {
    if (source[i] != '\\' || i + 1 >= range.end) return 0;
    if (source[i + 1] == '\n') return 2;
    return i + 2 < range.end && source[i + 1] == '\r' && source[i + 2] == '\n'
               ? 3
               : 0;
  };
  std::vector<ByteRange> result;
  size_t i = range.begin;
  while (i < range.end) {
    if (const size_t length = continuation(i)) {
      i += length;
      continue;
    }
    if (IsListSpace(source[i])) {
      ++i;
      continue;
    }
    const size_t start = i;
    const bool braced = source[i] == '{', quoted = source[i] == '"';
    int depth = braced ? 1 : 0;
    if (braced || quoted) ++i;
    while (i < range.end) {
      const char c = source[i++];
      if (c == '\\' && i < range.end) {
        if (!braced && !quoted && continuation(i - 1)) {
          --i;
          break;
        }
        ++i;
        continue;
      }
      if (braced) {
        if (c == '{') ++depth;
        if (c == '}' && --depth == 0) break;
      } else if (quoted) {
        if (c == '"') break;
      } else if (IsListSpace(c)) {
        --i;
        break;
      }
    }
    result.push_back({start, i});
  }
  return result;
}

bool IsScalar(const std::string& text) {
  const auto alpha = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  };
  return !text.empty() && alpha(text[0]) &&
         std::all_of(text.begin(), text.end(), [&](char c) {
           return alpha(c) || (c >= '0' && c <= '9') || c == '_';
         });
}

bool IsNumber(const std::string& text) {
  if (text.empty()) return false;
  if (text[0] == '$') return IsScalar(text.substr(1));
  size_t start = 0;
  char base = 'd';
  if (text.size() > 1 && text[0] == '0' &&
      (text[1] == 'x' || text[1] == 'X' || text[1] == 'b' || text[1] == 'B')) {
    base = text[1] == 'x' || text[1] == 'X' ? 'h' : 'b';
    start = 2;
  }
  return start < text.size() &&
         std::all_of(
             text.begin() + start, text.end(),
             [&](char c) {
               if (base != 'd' && (c == 'x' || c == 'X')) return true;
               if (base == 'h' &&
                   ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                 return true;
               }
               return c >= '0' && c <= (base == 'b' ? '1' : '9');
             });
}

bool IsNumberOrEnum(const std::string& value) {
  return IsNumber(value) || IsScalar(value);
}

// Only a discarded one bit is significant. A dynamic or unrepresentably
// large length cannot prove truncation of a literal in this buffer.
char Radix(const std::string& text) {
  if (text.size() > 2 && text[0] == '0') {
    if (text[1] == 'x' || text[1] == 'X') return 'h';
    if (text[1] == 'b' || text[1] == 'B') return 'b';
  }
  return 'd';
}

std::optional<size_t> Number(const std::string& text) {
  if (!IsNumber(text) || text.front() == '$') return {};
  const auto radix = Radix(text);
  return icl::LiteralInteger(text.substr(radix == 'd' ? 0 : 2), radix);
}
size_t ScanLengthIndex(const std::vector<Word>& words) {
  const size_t i = words[1].value == "-ir" ? 3 : 2;
  return i < words.size() && words[i].value == "-chain" ? i + 2 : i;
}

bool DataFits(const std::string& data, const std::optional<size_t>& width) {
  const auto radix = Radix(data);
  return !width || data.front() == '$' ||
         icl::FitsWidth(data.substr(radix == 'd' ? 0 : 2), radix, *width);
}
// Vector endpoints have no machine-word limit. Keep unknown digits and
// parameter references distinct from static values, including zero.
std::vector<uint32_t> IndexWords(const std::string& text) {
  const auto base = Radix(text);
  const auto start = base == 'd' ? 0 : 2;
  if (!IsNumber(text) || text.front() == '$' ||
      text.find_first_of("xX", start) != std::string::npos) {
    return {};
  }
  return icl::LiteralWords(text.substr(start), base);
}

bool IsHierSignal(const std::string& text);
std::optional<size_t> SliceWidth(const std::string& name,
                                 bool level_zero = false) {
  const auto start = name.find_first_of("([");
  if (start == std::string::npos || !IsHierSignal(name)) return {};
  auto indices = name.substr(start + 1, name.size() - start - 2);
  auto colon = indices.find(':');
  if (colon == std::string::npos) return 1;
  // Substituting the same level-0 operand at both ends always selects
  // one bit. Distinct unresolved endpoints may still denote a wider range.
  if (level_zero && indices.front() == '$' &&
      indices.compare(0, colon, indices, colon + 1) == 0) {
    return 1;
  }
  auto a = IndexWords(indices.substr(0, colon));
  auto b = IndexWords(indices.substr(colon + 1));
  if (a.empty() || b.empty()) return {};
  if (a.size() < b.size() ||
      (a.size() == b.size() &&
       std::lexicographical_compare(a.rbegin(), a.rend(), b.rbegin(),
                                    b.rend()))) {
    a.swap(b);
  }
  // Subtract before narrowing. A borrow can cross arbitrarily many words
  // even when the two indices select just two bits.
  size_t delta = 0;
  uint64_t borrow = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    const uint64_t sub = (i < b.size() ? b[i] : 0) + borrow;
    const auto word = static_cast<uint32_t>(a[i] - sub);
    borrow = a[i] < sub;
    if (!word) continue;
    if (i >= sizeof(size_t) / sizeof(word)) return {};
    delta |= static_cast<size_t>(word) << (32 * i);
  }
  if (delta == SIZE_MAX) return {};
  return delta + 1;
}

bool IsTimeUnit(const std::string& text) {
  static const std::set<std::string> kUnits = {"s",  "ms", "us", "ns",
                                               "ps", "fs", "as"};
  return kUnits.count(text) != 0;
}

bool IsTime(const std::string& text) {
  size_t i = 0;
  const auto digits = [&]() {
    const size_t start = i;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9') ++i;
    return i > start;
  };
  if (!digits()) return false;
  const bool decimal = i < text.size() && text[i] == '.';
  if (decimal) {
    ++i;
    if (!digits()) return false;
  }
  if (i < text.size() && text[i] == 'e') {
    if (!decimal) return false;
    ++i;
    if (i == text.size() || text[i++] != '-' || !digits()) return false;
  }
  return IsTimeUnit(text.substr(i));
}

bool IsVector(const std::string& text) {
  const auto colon = text.find(':');
  return colon == std::string::npos ? IsNumber(text)
                                    : IsNumber(text.substr(0, colon)) &&
                                          IsNumber(text.substr(colon + 1));
}

bool IsHierSignal(const std::string& text) {
  if (!text.empty() && text[0] == '$') return IsScalar(text.substr(1));
  size_t begin = 0;
  while (true) {
    const auto dot = text.find('.', begin);
    if (dot == std::string::npos) break;
    if (!IsScalar(text.substr(begin, dot - begin))) return false;
    begin = dot + 1;
  }
  const auto leaf = text.substr(begin);
  const auto open = leaf.find_first_of("([");
  if (open == std::string::npos) return IsScalar(leaf);
  return IsScalar(leaf.substr(0, open)) && leaf.size() > open + 2 &&
         leaf.back() == (leaf[open] == '(' ? ')' : ']') &&
         IsVector(leaf.substr(open + 1, leaf.size() - open - 2));
}

// Sections 7.5.3 and 7.7 allow both delimiters and multiple radices
// for the same vector index. Only compare statically known clock paths.
std::optional<std::string> ClockKey(const std::string& name) {
  const auto start = name.find_first_of("([");
  if (start == std::string::npos) return name;
  const auto indices = name.substr(start + 1, name.size() - start - 2);
  const auto colon = indices.find(':');
  auto a = IndexWords(indices.substr(0, colon));
  auto b =
      colon == std::string::npos ? a : IndexWords(indices.substr(colon + 1));
  if (a.empty() || b.empty()) return {};
  // Separate the normalized words so distinct indices cannot share a key.
  auto key = name.substr(0, start) + "(";
  for (auto word : a) key += std::to_string(word) + ",";
  if (a != b) {
    key += ":";
    for (auto word : b) key += std::to_string(word) + ",";
  }
  return key + ")";
}

bool IsInstancePath(const std::string& text) {
  return text.find_first_of("([$)") == std::string::npos && IsHierSignal(text);
}

bool IsQualifiedScalar(const std::string& text) {
  const auto separator = text.find("::");
  return separator == std::string::npos
             ? IsScalar(text)
             : IsScalar(text.substr(0, separator)) &&
                   IsScalar(text.substr(separator + 2));
}

bool IsProcedurePath(const std::string& text) {
  const auto dot = text.rfind('.');
  return dot == std::string::npos ? IsQualifiedScalar(text)
                                  : IsInstancePath(text.substr(0, dot)) &&
                                        IsQualifiedScalar(text.substr(dot + 1));
}

std::string Qualify(const std::string& current, const std::string& name) {
  std::string normalized;
  normalized.reserve(name.size());
  for (size_t i = 0; i < name.size();) {
    if (name[i] == ':' && i + 1 < name.size() && name[i + 1] == ':') {
      normalized += "::";
      do {
        ++i;
      } while (i < name.size() && name[i] == ':');
    } else {
      normalized += name[i++];
    }
  }
  if (normalized.compare(0, 2, "::") == 0) return normalized.substr(2);
  return current.empty() ? normalized : current + "::" + normalized;
}

std::pair<std::string, std::string> SplitQualified(const std::string& name) {
  const auto separator = name.rfind("::");
  return separator == std::string::npos
             ? std::make_pair(std::string(), name)
             : std::make_pair(name.substr(0, separator),
                              name.substr(separator + 2));
}

std::string ArrayName(const std::string& name) {
  return !name.empty() && name.back() == ')' ? name.substr(0, name.find('('))
                                             : name;
}

std::string RecognizedCommand(const std::string& name) {
  if (name.rfind("::", 0) != 0) return name;
  const auto begin = name.find_first_not_of(':');
  if (begin == std::string::npos) return name;
  const auto unqualified = name.substr(begin);
  // Normalize Tcl builtins only; user namespaces and PDL commands stay intact.
  static const std::set<std::string> kBuiltins = {
      "proc",   "set",  "while",   "for",  "catch",     "if",     "try",
      "switch", "expr", "foreach", "lmap", "namespace", "global", "variable"};
  return kBuiltins.count(unqualified) ? unqualified : name;
}

bool HasExpandedArguments(const Command& command) {
  return std::any_of(command.words.begin(), command.words.end(),
                     [](const Word& word) { return word.expanded; });
}

using DeclarationFields = std::array<const Word*, 3>;

// Enumerate at most three placements of the fixed words in one or three
// slots. Collapse adjacent expansions before descending. Recursion consumes
// a fixed slot at each step, regardless of the number of {*} words.
template <class Accept>
void VisitDeclarationFields(const std::vector<Word>& words, size_t count,
                            Accept accept) {
  DeclarationFields fields{};
  auto visit = [&](auto& self, size_t i, size_t filled) -> void {
    const size_t begin = i;
    while (i < words.size() && words[i].expanded) ++i;
    const bool expanded = begin != i;
    if (i == words.size()) {
      if (expanded || filled == count) accept(fields);
      return;
    }
    for (size_t slot = filled; slot < count; ++slot) {
      fields[slot] = &words[i];
      self(self, i + 1, slot + 1);
      fields[slot] = nullptr;
      if (!expanded) break;
    }
  };
  visit(visit, 1, 0);
}

// Keep module and namespace paired for each possible argument placement.
// '*' is outside the identifier grammar. In the namespace slot it matches
// only named namespaces. Views refer to the original words.
struct ProcedureBinding {
  std::string_view module, ns;
};
std::vector<ProcedureBinding> ProcedureBindings(
    const std::vector<Word>& words) {
  std::vector<ProcedureBinding> result;
  for (size_t count : {1, 3}) {
    VisitDeclarationFields(words, count, [&](const DeclarationFields& fields) {
      const auto [module, option, ns] = fields;
      if (module && module->literal && !IsQualifiedScalar(module->value)) {
        return;
      }
      if (option && option->literal && option->value != "-iProcNameSpace") {
        return;
      }
      if (ns && ns->literal && !IsScalar(ns->value)) return;
      auto value = [](const Word* field) -> std::string_view {
        if (field && field->literal) return field->value;
        return "*";
      };
      result.push_back({value(module), count == 1 ? "" : value(ns)});
    });
  }
  return result;
}

// Match the three arguments after Tcl has folded constant lists. An unresolved
// {*} can supply zero or more fields, while a scalar supplies exactly one.
std::optional<int> ExpandedLevel(const std::vector<Word>& words) {
  const auto matches = [&](std::string_view level) {
    const std::string_view fields[] = {level, "-version", "STD_1687_2014"};
    // possible[n] tracks whether the words so far can supply n fields.
    bool possible[] = {true, false, false, false};
    for (size_t i = 1; i < words.size(); ++i) {
      const auto& word = words[i];
      if (word.expanded) {
        for (int n = 1; n <= 3; ++n) {
          possible[n] = possible[n] || possible[n - 1];
        }
      } else {
        for (int n = 3; n > 0; --n) {
          possible[n] =
              possible[n - 1] && (!word.literal || word.value == fields[n - 1]);
        }
        possible[0] = false;
      }
    }
    return possible[3];
  };
  const bool zero = matches("0"), one = matches("1");
  if (!zero && !one) return {};
  if (zero && one) return -1;
  return zero ? 0 : 1;
}

std::set<size_t> BodyWords(const Command& command,
                           std::set<size_t>* expressions, std::string* error) {
  if (HasExpandedArguments(command)) return {};
  const auto& words = command.words;
  const auto name = RecognizedCommand(words.front().value);
  const size_t size = words.size();
  const auto invalid = [&]() {
    *error = "invalid Tcl command structure for " + name;
    return std::set<size_t>{};
  };
  static const std::map<std::string, std::pair<size_t, size_t>> kWordCounts = {
      {"proc", {4, 4}},       {"set", {2, 3}},
      {"while", {3, 3}},      {"for", {5, 5}},
      {"catch", {2, 4}},      {"if", {3, INT_MAX}},
      {"try", {2, INT_MAX}},  {"switch", {3, INT_MAX}},
      {"expr", {2, INT_MAX}}, {"foreach", {4, INT_MAX}},
      {"lmap", {4, INT_MAX}}};
  const auto count = kWordCounts.find(name);
  if (count != kWordCounts.end() &&
      (size < count->second.first || size > count->second.second)) {
    return invalid();
  }
  if ((name == "iProc" || name == "proc") && size == 4) return {3};
  if (name == "foreach" || name == "lmap") {
    if (size % 2 != 0) return invalid();
    for (size_t i = 1; i + 1 < size; ++i) {
      if (!words[i].literal) continue;
      bool valid = false;
      const auto variables = SplitList(words[i].value, &valid);
      if (!valid || (i % 2 != 0 && variables.empty())) return invalid();
    }
    return {size - 1};
  }
  if (name == "for" && size == 5) return {1, 3, 4};
  if (name == "while" && size == 3) return {2};
  if (name == "catch" && size >= 2) return {1};
  if (name == "try" && size >= 2) {
    std::set<size_t> result{1};
    bool fallthrough = false;
    for (size_t i = 2; i < size; i += 4) {
      if (!words[i].literal) return result;
      const auto& handler = words[i].value;
      const auto matches = [&](const std::string& keyword) {
        return !handler.empty() &&
               keyword.compare(0, handler.size(), handler) == 0;
      };
      if (matches("finally")) {
        if (i + 2 != size || fallthrough) return invalid();
        result.insert(i + 1);
        return result;
      }
      if ((!matches("on") && !matches("trap")) || i + 3 >= size) {
        return invalid();
      }
      if (matches("on") && words[i + 1].literal) {
        static const std::set<std::string> kCodes = {"ok", "error", "return",
                                                     "break", "continue"};
        int code = 0;
        if (!kCodes.count(words[i + 1].value) &&
            Tcl_GetInt(ParserInterpreter(), words[i + 1].value.c_str(),
                       &code) != TCL_OK) {
          return invalid();
        }
      }
      for (size_t j : {i + 1, i + 2}) {
        if (j == i + 1 && !matches("trap")) continue;
        if (words[j].literal) {
          bool valid = false;
          SplitList(words[j].value, &valid);
          if (!valid) return invalid();
        }
      }
      fallthrough = words[i + 3].literal && words[i + 3].value == "-";
      if (!fallthrough) result.insert(i + 3);
    }
    if (fallthrough) return invalid();
    return result;
  }
  if (name == "namespace" && size == 4 && words[1].value == "eval") return {3};
  if (name == "if" && size >= 3) {
    std::set<size_t> result;
    size_t test = 1;
    while (true) {
      if (test + 1 >= size) return invalid();
      expressions->insert(test);
      size_t i = test + 1;
      // A dynamic word may be the optional "then" or the body itself.
      if (!words[i].literal) return result;
      if (words[i].value == "then") ++i;
      if (i >= size) return invalid();
      result.insert(i++);
      if (i == size || !words[i].literal) return result;
      if (words[i].value == "elseif") {
        test = i + 1;
        continue;
      }
      if (words[i].value == "else") ++i;
      if (i + 1 != size) return invalid();
      result.insert(i);
      return result;
    }
  }
  return {};
}

std::string ParseError(int type) {
  switch (type) {
    case TCL_PARSE_MISSING_BRACE:
      return "missing close brace";
    case TCL_PARSE_MISSING_BRACKET:
      return "missing close bracket";
    case TCL_PARSE_MISSING_PAREN:
      return "missing close parenthesis";
    case TCL_PARSE_MISSING_QUOTE:
      return "missing close quote";
    case TCL_PARSE_QUOTE_EXTRA:
      return "extra characters after close quote";
    case TCL_PARSE_BRACE_EXTRA:
      return "extra characters after close brace";
    default:
      return "invalid Tcl/PDL syntax";
  }
}

void Render(const std::string& source, const std::vector<Command>& commands,
            int depth, int width, std::string* output) {
  const std::string indent(depth * width, ' ');
  for (const auto& command : commands) {
    *output += indent;
    if (!command.comment.empty()) {
      *output += command.comment;
    } else if (command.folded || HasExpandedArguments(command)) {
      auto range = command.range;
      while (range.end > range.begin &&
             (source[range.end - 1] == '\n' || source[range.end - 1] == '\r')) {
        --range.end;
      }
      *output += Text(source, range);
    } else {
      for (size_t i = 0; i < command.words.size(); ++i) {
        if (i) *output += ' ';
        const auto& word = command.words[i];
        if (word.body) {
          *output += "{\n";
          Render(source, word.script, depth + 1, width, output);
          *output += indent + '}';
        } else {
          *output += Text(source, word.range);
        }
      }
    }
    *output += '\n';
  }
}

}  // namespace

bool IsTimeValue(const std::string& text) { return IsTime(text); }

int ClampIndentWidth(int requested) {
  return requested < 1 ? 2 : std::min(requested, 16);
}

Document::Document(std::string source, bool is_icl, const ParseContext& initial)
    : source_(std::move(source)),
      utf16_index_(source_),
      is_icl_(is_icl),
      strict_ieee_(initial.strict_ieee),
      allow_note_tcl_(initial.allow_note_tcl && !initial.strict_ieee),
      widths_(initial.widths) {
  for (size_t i = 0; i < source_.size(); ++i) {
    if (source_[i] == '\n') line_starts_.push_back(i + 1);
  }
  if (source_.size() > INT_MAX || source_.find('\0') != std::string::npos) {
    Error({}, "PDL input is too large or contains NUL bytes");
    return;
  }
  if (is_icl) {
    const icl::ParsedDocument icl_document(source_, false, strict_ieee_);
    if (strict_ieee_ && !icl_document.ok()) {
      const auto range = icl_document.Range(icl_document.driver().error_span());
      Error({range.begin, range.end}, icl_document.driver().error_message());
    } else if (icl_document.ok() && !icl_document.warning_message().empty()) {
      const auto range = icl_document.WarningRange();
      warning_range_ = {range.begin, range.end};
      warning_message_ = icl_document.warning_message();
    }
    for (const auto& item : icl_document.declarations()) {
      const auto qualified = [](const std::string& ns,
                                const std::string& name) {
        return ns.empty() ? name : ns + "::" + name;
      };
      Declare({item.name,
               item.kind,
               item.detail,
               "",
               item.name_space,
               {item.name_range.begin, item.name_range.end},
               {item.range.begin, item.range.end},
               item.module,
               qualified(item.target_namespace, item.target_name)});
    }
    return;
  }
  if (source_.find("\\\r\n") != std::string::npos) {
    parser_source_ = NormalizeContinuations(source_);
  }
  Context context;
  context.level = initial.level;
  context.binding = initial.binding;
  context.has_binding = initial.defer_binding || !initial.binding.empty();
  context.name_space = initial.procedure_namespace;
  size_t begin = 0;
  bool need_header = strict_ieee_;
  for (size_t i = 0; i <= initial.file_breaks.size(); ++i) {
    const size_t end = i == initial.file_breaks.size() ? source_.size()
                                                       : initial.file_breaks[i];
    if (end < begin || end > source_.size() ||
        (i < initial.file_breaks.size() &&
         (end == source_.size() || source_[end] != ' '))) {
      throw std::invalid_argument("invalid PDL file boundary");
    }
    auto part = Parse(begin, end, 0);
    if (initial.analyze) {
      // §7.9.3(b) scopes the declaration to the stream. File boundaries
      // end Tcl parsing, but do not reset the active level or binding.
      if (need_header) {
        const auto first = std::find_if(
            part.begin(), part.end(),
            [](const Command& command) { return !command.words.empty(); });
        if (first != part.end() || i == initial.file_breaks.size()) {
          need_header = false;
          if (first == part.end() || first->folded ||
              first->words.size() != 4 ||
              first->words.front().value != "iPDLLevel" ||
              !std::all_of(first->words.begin(), first->words.end(),
                           [](const Word& word) {
                             return word.literal && !word.expanded;
                           })) {
            Error(first == part.end() ? ByteRange{begin, begin}
                                      : first->words.front().range,
                  "expected initial iPDLLevel 0|1 -version STD_1687_2014");
          } else {
            for (const auto& word : first->words) {
              if (word.range.begin != word.content.begin) {
                Error(word.range, "unexpected quoting in iPDLLevel");
              }
            }
            context.level = first->words[1].value == "0" ? 0 : 1;
          }
        }
      }
      context = Analyze(&part, std::move(context), {begin, end}, true);
    }
    if (commands_.empty()) {
      commands_ = std::move(part);
    } else {
      commands_.insert(commands_.end(), std::make_move_iterator(part.begin()),
                       std::make_move_iterator(part.end()));
    }
    begin = end + 1;
  }
  if (!initial.analyze) return;
  if (strict_ieee_ && ok()) ValidateProcedures();
}

void Document::Error(ByteRange range, std::string message) {
  if (!ok()) return;
  error_range_ = range;
  error_message_ = std::move(message);
}

int Document::error_line() const {
  return static_cast<int>(std::upper_bound(line_starts_.begin(),
                                           line_starts_.end(),
                                           error_range_.begin) -
                          line_starts_.begin());
}

const char* Document::ParserData() const {
  return parser_source_.empty() ? source_.data() : parser_source_.data();
}

std::vector<Command> Document::Parse(size_t begin, size_t end, int depth) {
  std::vector<Command> commands;
  if (depth > 128) {
    Error({begin, begin}, "script nesting exceeds 128 levels");
    return commands;
  }
  const auto excessive = ExcessiveNesting(
      std::string_view(ParserData() + begin, end - begin), depth, false);
  if (excessive != std::string_view::npos) {
    Error({begin + excessive, begin + excessive + 1},
          "script nesting exceeds 128 levels");
    return commands;
  }
  while (begin < end) {
    Tcl_Parse parsed{};
    int result =
        Tcl_ParseCommand(ParserInterpreter(), ParserData() + begin,
                         static_cast<TclCount>(end - begin), 0, &parsed);
    if (parsed.commentStart && parsed.commentSize) {
      const size_t start = parsed.commentStart - ParserData();
      std::string comment = source_.substr(start, parsed.commentSize);
      // Render supplies one terminator. A preceding continued line must
      // keep its own newline or it will swallow the next command.
      if (comment.back() == '\n') comment.pop_back();
      if (!comment.empty() && comment.back() == '\r') comment.pop_back();
      commands.push_back(
          {{start, start + static_cast<size_t>(parsed.commentSize)},
           std::move(comment),
           {}});
    }
    const size_t start =
        parsed.commandStart ? parsed.commandStart - ParserData() : begin;
    Command command;
    command.range = {
        start, std::min(end, start + static_cast<size_t>(parsed.commandSize))};
    const auto continued = strict_ieee_ && result == TCL_OK
                               ? ContinuedLists(parsed)
                               : std::string{};
    if (!continued.empty()) {
      Tcl_FreeParse(&parsed);
      result =
          Tcl_ParseCommand(ParserInterpreter(), continued.data(),
                           static_cast<TclCount>(continued.size()), 0, &parsed);
    }
    const auto offset_of = [&](const char* ptr) -> size_t {
      return continued.empty() ? ptr - ParserData()
                               : start + (ptr - continued.data());
    };
    size_t token_end = start;
    bool static_expansion = false;
    for (TclCount i = 0; i < parsed.numTokens;) {
      const auto& token = parsed.tokenPtr[i];
      Word word;
      word.range = {offset_of(token.start),
                    offset_of(token.start) + static_cast<size_t>(token.size)};
      // Tcl folds constant {*} lists into tokens, omitting the source prefix.
      static_expansion |=
          Text(source_, {token_end, word.range.begin}).find("{*}") !=
          std::string::npos;
      token_end = word.range.end;
      word.content = word.range;
      const std::string raw = Text(source_, word.range);
      const bool braced =
          raw.size() >= 2 && raw.front() == '{' && raw.back() == '}';
      const bool quoted =
          raw.size() >= 2 && raw.front() == '"' && raw.back() == '"';
      if (braced || quoted) {
        ++word.content.begin;
        --word.content.end;
      }
      word.expanded = token.type == TCL_TOKEN_EXPAND_WORD;
      word.literal = !word.expanded && (braced || LiteralParts(token));
      word.value =
          word.literal ? LiteralValue(Text(source_, word.content)) : "";
      for (TclCount j = i + 1; j <= i + token.numComponents; ++j) {
        const auto& part = parsed.tokenPtr[j];
        const size_t offset = offset_of(part.start);
        if (part.type == TCL_TOKEN_VARIABLE && j + 1 < parsed.numTokens) {
          const auto& name = parsed.tokenPtr[j + 1];
          word.variables.push_back(
              {{offset_of(name.start),
                offset_of(name.start) + static_cast<size_t>(name.size)},
               std::string(name.start, name.size)});
        }
        if (part.type == TCL_TOKEN_COMMAND && part.size >= 2) {
          const auto inside = source_.substr(offset + 1, part.size - 2);
          if (offset > word.range.begin && IsVector(inside)) {
            word.vector_substitution = true;
            word.vector_ranges.push_back(
                {offset, offset + static_cast<size_t>(part.size)});
            for (size_t k = 0; k < inside.size(); ++k) {
              if (inside[k] != '$') continue;
              const size_t first = ++k;
              while (k < inside.size() && inside[k] != ':') ++k;
              word.variables.push_back({{offset + 1 + first, offset + 1 + k},
                                        inside.substr(first, k - first)});
            }
            continue;
          }
          word.command_substitution = true;
          auto nested = Parse(offset + 1, offset + part.size - 1, depth + 1);
          word.substitutions.insert(word.substitutions.end(),
                                    std::make_move_iterator(nested.begin()),
                                    std::make_move_iterator(nested.end()));
        }
      }
      if (word.vector_substitution && word.variables.empty() &&
          !word.command_substitution) {
        word.literal = true;
        word.value = Text(source_, word.content);
      }
      command.words.push_back(std::move(word));
      i += token.numComponents + 1;
    }
    static_expansion |=
        Text(source_, {token_end, command.range.end}).find("{*}") !=
        std::string::npos;
    if (static_expansion) {
      if (command.words.empty()) {
        command.words.emplace_back();
        command.words.front().range = command.range;
      }
      // Tcl has already supplied these arguments. Validate the resulting
      // PDL words but preserve the original list and its source positions.
      auto& head = command.words.front();
      if (strict_ieee_ && head.literal && head.value != "iPDLLevel" &&
          Specs().count(head.value)) {
        command.folded = true;
      } else {
        head.expanded = true;
      }
    }
    std::set<size_t> expressions;
    std::string structure_error;
    const auto bodies =
        command.words.empty() || result != TCL_OK
            ? std::set<size_t>{}
            : BodyWords(command, &expressions, &structure_error);
    if (!structure_error.empty()) {
      Error(command.words[0].range, structure_error);
    }
    for (const size_t i : bodies) {
      auto& word = command.words[i];
      if (word.literal) {
        word.body = source_[word.range.begin] == '{';
        word.script = Parse(word.content.begin, word.content.end, depth + 1);
      }
    }
    if (result == TCL_OK && !command.words.empty() &&
        !HasExpandedArguments(command)) {
      const auto name = RecognizedCommand(command.words[0].value);
      if (name == "while" && command.words.size() > 1) {
        expressions.insert(1);
      }
      if (name == "expr" && command.words.size() == 2 &&
          command.words[1].literal) {
        ParseExpression(&command.words[1], depth);
      } else if (name == "expr" && command.words.size() > 2 &&
                 std::all_of(command.words.begin() + 1, command.words.end(),
                             [](const Word& word) {
                               return word.literal && !word.vector_substitution;
                             })) {
        std::string text;
        for (size_t i = 1; i < command.words.size(); ++i) {
          if (i > 1) text += ' ';
          text += command.words[i].value;
        }
        if (ExcessiveNesting(text, depth, true) != std::string_view::npos) {
          Error(command.range, "script nesting exceeds 128 levels");
        } else {
          Tcl_Parse expression{};
          if (Tcl_ParseExpr(ParserInterpreter(), text.data(),
                            static_cast<TclCount>(text.size()),
                            &expression) != TCL_OK) {
            Error(command.range, "invalid Tcl expression");
          }
          Tcl_FreeParse(&expression);
        }
      }
      if (name == "for" && command.words.size() == 5) expressions.insert(2);
      for (const size_t i : expressions) {
        auto& word = command.words[i];
        if (word.literal) {
          ParseExpression(&word, depth);
        }
      }
      if (name == "switch" && command.words.size() >= 3) {
        size_t i = 1;
        bool known_options = true;
        bool has_mode = false;
        bool regexp = false;
        bool requires_regexp = false;
        while (i < command.words.size()) {
          if (!command.words[i].literal) {
            // A dynamic first argument may introduce options; preserve its
            // arguments.
            known_options = false;
            break;
          }
          auto option = command.words[i].value;
          if (option.empty() || option[0] != '-') break;
          static const std::vector<std::string> kSwitchOptions = {
              "--",      "-exact",    "-glob",    "-regexp",
              "-nocase", "-matchvar", "-indexvar"};
          std::string matched;
          int matches = 0;
          for (const auto& candidate : kSwitchOptions) {
            if (candidate.compare(0, option.size(), option) == 0) {
              matched = candidate;
              ++matches;
            }
          }
          if (matches != 1) {
            Error(command.words[i].range, "invalid or ambiguous switch option");
            known_options = false;
            break;
          }
          option = matched;
          ++i;
          if (option == "--") break;
          if (option == "-exact" || option == "-glob" || option == "-regexp") {
            if (has_mode) {
              Error(command.words[i - 1].range,
                    "switch permits only one match mode");
            }
            has_mode = true;
            regexp = option == "-regexp";
          }
          if (option == "-matchvar" || option == "-indexvar") {
            requires_regexp = true;
            if (i == command.words.size()) {
              Error(command.words[i - 1].range,
                    "switch option requires a variable name");
            }
            ++i;
          }
        }
        if (known_options && requires_regexp && !regexp) {
          Error(command.words[0].range,
                "switch match/index variables require -regexp");
        }
        if (!known_options) i = command.words.size();
        if (i < command.words.size()) ++i;  // Skip the switched value.
        if (known_options && i >= command.words.size()) {
          Error(command.words[0].range,
                "switch requires a value and pattern/body pairs");
        }
        if (i + 1 == command.words.size()) {
          auto& list = command.words[i];
          if (list.literal) {
            bool valid = false;
            const auto values = SplitList(list.value, &valid);
            if (!valid || values.empty() || values.size() % 2 != 0 ||
                values.back() == "-") {
              Error(list.range, "switch expects pattern/body pairs");
            } else {
              const auto spans = ListSpans(source_, list.content);
              for (size_t k = 1; k < spans.size(); k += 2) {
                auto body = spans[k];
                const char delimiter = source_[body.begin];
                if (delimiter == '{' || delimiter == '"') {
                  ++body.begin;
                  --body.end;
                }
                // Escaped list elements need decoded-to-source mapping.
                if (delimiter != '{' &&
                    Text(source_, body).find('\\') != std::string::npos) {
                  continue;
                }
                if (Text(source_, body) == "-") continue;
                auto script = Parse(body.begin, body.end, depth + 1);
                list.substitutions.insert(
                    list.substitutions.end(),
                    std::make_move_iterator(script.begin()),
                    std::make_move_iterator(script.end()));
              }
            }
          }
        } else {
          if (known_options && i < command.words.size() &&
              ((command.words.size() - i) % 2 != 0 ||
               (command.words.back().literal &&
                command.words.back().value == "-"))) {
            Error(command.words[0].range, "switch expects pattern/body pairs");
          }
          for (size_t j = i + 1; j < command.words.size(); j += 2) {
            auto& word = command.words[j];
            if (word.literal && word.value != "-") {
              word.body = source_[word.range.begin] == '{';
              word.script =
                  Parse(word.content.begin, word.content.end, depth + 1);
            }
          }
        }
      }
    }
    if (result != TCL_OK) {
      const size_t error = parsed.incomplete ? end : start;
      Error({error, std::min(end, error + 1)}, ParseError(parsed.errorType));
    }
    const size_t next = start + static_cast<size_t>(parsed.commandSize);
    Tcl_FreeParse(&parsed);
    if (!command.words.empty()) commands.push_back(std::move(command));
    if (result != TCL_OK) break;
    if (next <= begin) break;
    begin = next;
  }
  return commands;
}

void Document::ParseExpression(Word* word, int depth) {
  if (word->vector_substitution) return;
  const auto excessive = ExcessiveNesting(
      std::string_view(ParserData() + word->content.begin,
                       word->content.end - word->content.begin),
      depth, true);
  if (excessive != std::string_view::npos) {
    const size_t offset = word->content.begin + excessive;
    Error({offset, offset + 1}, "script nesting exceeds 128 levels");
    return;
  }
  Tcl_Parse expression{};
  const int status = Tcl_ParseExpr(
      ParserInterpreter(), ParserData() + word->content.begin,
      static_cast<TclCount>(word->content.end - word->content.begin),
      &expression);
  if (status != TCL_OK) Error(word->content, "invalid Tcl expression");
  for (TclCount i = 0; i < expression.numTokens; ++i) {
    const auto& token = expression.tokenPtr[i];
    if (token.type == TCL_TOKEN_VARIABLE && i + 1 < expression.numTokens) {
      const auto& name = expression.tokenPtr[i + 1];
      word->variables.push_back(
          {{static_cast<size_t>(name.start - ParserData()),
            static_cast<size_t>(name.start - ParserData() + name.size)},
           std::string(name.start, name.size)});
    } else if (token.type == TCL_TOKEN_COMMAND && token.size >= 2) {
      const size_t begin = token.start - ParserData() + 1;
      auto nested = Parse(begin, begin + token.size - 2, depth + 1);
      word->substitutions.insert(word->substitutions.end(),
                                 std::make_move_iterator(nested.begin()),
                                 std::make_move_iterator(nested.end()));
    }
  }
  Tcl_FreeParse(&expression);
}

void Document::Declare(Declaration declaration) {
  const int index = static_cast<int>(declarations_.size());
  if (declaration.kind == "Variable") {
    const auto found = variables_.emplace(
        std::make_tuple(declaration.module, declaration.name_space,
                        declaration.name),
        index);
    if (!found.second) {
      uses_.push_back({declaration.name_range, declaration.name,
                       declaration.kind, declaration.binding,
                       declaration.name_space, declaration.module, -1});
      return;
    }
  }
  uses_.push_back({declaration.name_range, declaration.name, declaration.kind,
                   declaration.binding, declaration.name_space,
                   declaration.module, index});
  declarations_.push_back(std::move(declaration));
}

const char* Document::AnalyzeFormals(const Word& formals, bool pdl, int level,
                                     int owner) {
  // With no owner, test a possible Tcl expansion without publishing
  // diagnostics or declaring variables from a speculative argument list.
  const char* failure = nullptr;
  auto report = [&](const char* message) {
    if (!failure) failure = message;
    if (owner >= 0) Error(formals.range, message);
  };
  bool valid = true;
  const auto arguments = formals.literal ? SplitList(formals.value, &valid)
                                         : std::vector<std::string>{};
  if (!valid) report("invalid procedure argument list");
  bool had_default = false;
  const auto argument_spans = owner >= 0 ? ListSpans(source_, formals.content)
                                         : std::vector<ByteRange>{};
  const auto content = [&](ByteRange range) {
    if (range.end > range.begin &&
        (source_[range.begin] == '{' || source_[range.begin] == '"')) {
      ++range.begin;
      --range.end;
    }
    return range;
  };
  std::set<std::string> names;
  for (size_t i = 0; i < arguments.size(); ++i) {
    const auto parts = SplitList(arguments[i], &valid);
    if (!valid || parts.empty() || parts.size() > 2) {
      report("invalid procedure argument");
      continue;
    }
    if (pdl && (!IsScalar(parts[0]) ||
                (level == 0 && parts.size() == 2 && !IsNumber(parts[1]) &&
                 !IsHierSignal(parts[1])))) {
      report("invalid PDL procedure argument or default");
    }
    if (pdl && had_default && parts.size() == 1) {
      report("required iProc argument follows a default argument");
    }
    had_default |= parts.size() == 2;
    if (!names.insert(parts[0]).second) {
      if (pdl) {
        report("duplicate procedure argument");
      }
      continue;
    }
    if (owner < 0 || i >= argument_spans.size()) continue;
    const auto fields = ListSpans(source_, content(argument_spans[i]));
    if (fields.empty()) continue;
    if (strict_ieee_ && level == 0 && pdl) {
      const auto span = argument_spans[i];
      const bool pair = source_[span.begin] == '{';
      if (pair != (parts.size() == 2) || source_[span.begin] == '"' ||
          fields.size() != parts.size() ||
          !std::equal(fields.begin(), fields.end(), parts.begin(),
                      [&](ByteRange field, const std::string& decoded) {
                        return Text(source_, field) == decoded;
                      })) {
        Error(span,
              "level-0 iProc formal requires a bare name or a braced name "
              "and default");
      }
    }
    const auto name_range = content(fields.front());
    // Decoded names need a source map; never guess another occurrence.
    if (Text(source_, name_range) != parts[0]) continue;
    Declare({parts[0], "Variable", "argument " + parts[0], "", "", name_range,
             name_range, owner});
  }
  return failure;
}

DeclarationFields Document::ExpandedProcedure(const std::vector<Word>& words) {
  // Report a bad field only if every placement fails. Keep just the
  // positions on which all viable placements agree for later iCall checks.
  DeclarationFields common{};
  size_t attempts = 0;
  bool found = false;
  ByteRange where = words.front().range;
  const char* reason = "wrong number of arguments for iProc";
  VisitDeclarationFields(words, 3, [&](const DeclarationFields& fields) {
    ++attempts;
    const auto* proc = fields[0];
    if (proc && proc->literal && !IsScalar(proc->value)) {
      where = proc->range;
      reason = "invalid PDL identifier for iProc";
      return;
    }
    if (fields[1]) {
      if (const auto* error = AnalyzeFormals(*fields[1], true, 1, -1)) {
        where = fields[1]->range;
        reason = error;
        return;
      }
    }
    if (!found) {
      common = fields;
      found = true;
    } else {
      for (size_t i = 0; i < fields.size(); ++i) {
        if (common[i] != fields[i]) common[i] = nullptr;
      }
    }
  });
  if (!found) {
    if (attempts > 1) {
      Error(words.front().range,
            "no valid expansion for iProc name and argument list");
    } else {
      Error(where, reason);
    }
  }
  return common;
}

Document::Context Document::Analyze(std::vector<Command>* commands,
                                    Context context, ByteRange scope,
                                    bool top_level) {
  contexts_.push_back({scope, context});
  bool merging = false;
  ByteRange merge_range;
  // Tcl treats additional control characters as whitespace. Only inspect
  // source spans governed by PDL separators, leaving comments and text alone.
  auto separators = [&](ByteRange range, bool allow_newlines,
                        const std::string& where) {
    for (size_t i = range.begin; i < range.end; ++i) {
      char c = source_[i];
      if (c == '\\' && i + 1 < range.end) {
        if (source_[i + 1] == '\n') {
          ++i;
          continue;
        }
        if (source_[i + 1] == '\r' && i + 2 < range.end &&
            source_[i + 2] == '\n') {
          i += 2;
          continue;
        }
      }
      if (c == '\f' || c == '\v' || (!allow_newlines && c == '\n') ||
          (c == '\r' && (i + 1 == range.end || source_[i + 1] != '\n'))) {
        Error({i, i + 1}, "invalid level-0 separator in " + where);
        return;
      }
    }
  };
  size_t previous_end = scope.begin;
  for (auto& command : *commands) {
    size_t gap = previous_end;
    previous_end = command.range.end;
    if (command.words.empty()) {
      if (strict_ieee_ && context.level == 0) {
        separators({gap, command.range.begin}, true, "command list");
        // Tcl accepts EOF as a comment terminator and can group adjacent
        // comments. Level 0 requires LF or CRLF even at the end of a body.
        if (!command.comment.empty()) {
          const auto end = command.range.end;
          const auto& text = command.comment;
          if (source_[end - 1] != '\n' || IsEscaped(text, text.size())) {
            Error(command.range, "missing newline after level-0 comment");
          }
          for (size_t i = command.range.begin; i < end; ++i) {
            if (source_[i] == '\r' &&
                (i + 1 == end || source_[i + 1] != '\n')) {
              Error({i, i + 1}, "invalid carriage return in level-0 comment");
            }
            if (source_[i] != '\n' || i + 1 == end) continue;
            const size_t eol = source_[i - 1] == '\r' ? i - 1 : i;
            if (IsEscaped(source_, eol)) continue;
            // Tcl includes the separators between comments in this span.
            const size_t start = i + 1;
            while (i + 1 < end && source_[i + 1] != '#') ++i;
            separators({start, i + 1}, true, "command list");
          }
        }
      }
      continue;
    }
    auto& words = command.words;
    const auto name = RecognizedCommand(words[0].value);
    const auto spec = Specs().find(name);
    // An explicit declaration needs a terminator (§7.9.3). A level-1
    // list expansion is Tcl syntax, including its internal separators.
    if (strict_ieee_ &&
        (context.level == 0 || (top_level && name == "iPDLLevel" &&
                                !HasExpandedArguments(command)))) {
      for (const auto& word : words) {
        separators({gap, word.range.begin}, true, name);
        gap = word.range.end;
      }
      separators({gap, command.range.end}, true, name);
      if (name == "iProc" && words.size() > 2) {
        separators(words[2].content, false, name);
      }
      if (context.level == 0 && context.owner < 0 && name != "iPDLLevel" &&
          name != "iProc" && name != "iProcsForModule" &&
          name != "iUseProcNameSpace") {
        Error(words[0].range, "action outside a level-0 iProc: " + name);
      }
      // A continued LF or CRLF is whitespace, even at the end of a body.
      const auto end = command.range.end;
      const bool crlf =
          end >= 2 && source_[end - 1] == '\n' && source_[end - 2] == '\r';
      if (!end || (source_[end - 1] != ';' && source_[end - 1] != '\n') ||
          IsEscaped(source_, end - (crlf ? 2 : 1))) {
        Error(words[0].range, "missing command terminator for " + name);
      }
    }
    if (strict_ieee_ && context.level == 0) {
      for (size_t i = 0; i < words.size(); ++i) {
        if ((name == "iProc" && i >= 2) || (name == "iNote" && i > 0)) continue;
        if (name == "iScan" && i > 1 &&
            (words[i - 1].value == "-si" || words[i - 1].value == "-so")) {
          continue;
        }
        if (words[i].range.begin != words[i].content.begin) {
          Error(words[i].range, "unexpected quoting in " + name);
        }
      }
    }
    if (context.level == 0 && allow_note_tcl_ && name == "iNote" &&
        words[0].range.begin == command.range.begin) {
      // Parse the note arguments as Tcl without changing the surrounding
      // procedure's level. An expanded command name is still forbidden.
      auto note = context;
      note.level = 1;
      AnalyzeWords(&words, note, note);
      continue;
    }
    if (context.level == 0) {
      for (const auto& word : words) {
        if (word.command_substitution) {
          Error(word.range,
                "command substitution is not permitted in PDL level-0");
        }
      }
    }
    // A level switch takes effect after Tcl has supplied its arguments.
    const auto analyze_words = [&,
                                level = context.level](const Context& child) {
      if (context.level == level) {
        AnalyzeWords(&words, context, child);
      } else {
        auto before = context;
        before.level = level;
        AnalyzeWords(&words, before, before);
      }
    };
    const bool expanded =
        HasExpandedArguments(command) || (context.level == 0 && command.folded);
    if (strict_ieee_ && context.level == 1 && top_level && name == "iReset") {
      Error(words[0].range, "iReset requires an iProc");
    }
    if (strict_ieee_ && context.level != 0 && name == "iProc" &&
        (expanded || (words.size() == 4 && !words[1].literal))) {
      ExpandedProcedure(words);
      if (!context.has_binding) {
        Error(words[0].range, "iProc requires a preceding iProcsForModule");
      }
    }
    if (expanded) {
      if (context.level == 0) {
        Error(words[0].range,
              "argument expansion is not permitted in PDL level-0");
      }
      if (name == "iProcsForModule") {
        if (strict_ieee_ && context.level != 0 &&
            ProcedureBindings(words).empty()) {
          Error(words[0].range,
                "expected iProcsForModule module [-iProcNameSpace namespace]");
        }
        context.has_binding = true;
        context.binding.clear();
        context.namespace_known = false;
      } else if (name == "iPrefix") {
        context.prefix_known = false;
      } else if (name == "iUseProcNameSpace") {
        context.call_namespace_known = false;
      } else if (name == "iPDLLevel") {
        context.level = -1;
        if (strict_ieee_) {
          const auto level = ExpandedLevel(words);
          if (!level) {
            Error(words[0].range,
                  "expected iPDLLevel 0|1 -version STD_1687_2014");
          }
          context.level = level.value_or(-1);
        }
      }
      contexts_.push_back({{command.range.begin, scope.end}, context});
      analyze_words(context);
      continue;
    }
    if (context.level == 0 &&
        (spec == Specs().end() || spec->second.level != 0)) {
      Error(words[0].range, "command is not permitted in PDL level-0: " + name);
    }
    if (spec != Specs().end()) {
      const int count = static_cast<int>(words.size()) - 1;
      if (count < spec->second.minimum || count > spec->second.maximum) {
        Error(words[0].range, "wrong number of arguments for " + name);
      }
    }
    const auto literal = [&](size_t i) {
      if (i >= words.size()) return std::string();
      return context.level == 0 && !words[i].literal
                 ? Text(source_, words[i].content)
                 : words[i].value;
    };
    auto remember = [&](size_t index, ArgumentCheck check) {
      if (strict_ieee_ && context.level == 0 && !words[index].literal) {
        argument_checks_[words[index].range.begin] = check;
      }
    };
    const auto check_identifier = [&](size_t index,
                                      bool (*valid)(const std::string&),
                                      bool argument_ref = false) {
      if (index < words.size() &&
          (words[index].literal || context.level == 0)) {
        remember(index, valid);
        const auto value = literal(index);
        if (!valid(value) && !(argument_ref && !value.empty() &&
                               value[0] == '$' && IsNumber(value))) {
          Error(words[index].range, "invalid PDL identifier for " + name);
        }
      }
    };
    if (context.level == 0 && context.owner >= 0 &&
        (name == "iProc" || name == "iProcsForModule" || name == "iPDLLevel")) {
      Error(words[0].range,
            "declaration is not permitted inside a level-0 iProc");
    }
    if (name == "iProcsForModule") check_identifier(1, IsQualifiedScalar);
    if (name == "iProc") check_identifier(1, IsScalar);
    if (name == "iProc" && context.level == 0 && words.size() == 4) {
      if (strict_ieee_ && words[3].literal &&
          words[3].value.find_first_not_of(" \t\r") == std::string::npos) {
        Error(words[3].range,
              "level-0 iProc requires a command or empty terminator");
      }
      for (size_t i : {2U, 3U}) {
        if (source_[words[i].range.begin] != '{') {
          Error(words[i].range,
                "level-0 iProc arguments and body require braces");
        }
      }
    }
    if (name == "iCall") {
      check_identifier(1, IsProcedurePath);
      if (context.level == 0) {
        for (size_t i = 2; i < words.size(); ++i) {
          if (!IsNumber(literal(i)) && !IsHierSignal(literal(i))) {
            Error(words[i].range, "invalid PDL argument for iCall");
          }
        }
      }
    }
    if (name == "iPrefix" && literal(1) != "-") {
      check_identifier(1, IsInstancePath);
    }
    if (name == "iUseProcNameSpace" && literal(1) != "-") {
      check_identifier(1, IsScalar);
    }
    if (name == "iPDLLevel") {
      if (strict_ieee_ && words.size() != 4) {
        Error(words[0].range, "iPDLLevel requires -version STD_1687_2014");
      }
      if (words.size() < 2 ||
          ((words[1].literal || context.level == 0) && literal(1) != "0" &&
           literal(1) != "1") ||
          (words.size() != 2 && (words.size() != 4 ||
                                 ((words[2].literal || context.level == 0) &&
                                  literal(2) != "-version") ||
                                 ((words[3].literal || context.level == 0) &&
                                  literal(3) != "STD_1687_2014")))) {
        Error(words[0].range, "expected iPDLLevel 0|1 -version STD_1687_2014");
      } else {
        context.level = !words[1].literal ? -1 : (literal(1) == "0" ? 0 : 1);
      }
    } else if (name == "iProcsForModule" && words.size() >= 2) {
      context.has_binding = !words[1].literal || !literal(1).empty();
      context.binding = literal(1);
      if (!context.has_binding) {
        Error(words[1].range, "iProcsForModule requires a module name");
      }
      context.name_space.clear();
      context.namespace_known = true;
      if (words.size() == 4 && ((!words[2].literal && context.level != 0) ||
                                literal(2) == "-iProcNameSpace")) {
        check_identifier(3, IsScalar);
        context.name_space = literal(3);
        context.namespace_known = words[2].literal && words[3].literal;
      } else if (words.size() != 2) {
        Error(words[0].range,
              "expected iProcsForModule module [-iProcNameSpace namespace]");
      }
      uses_.push_back(
          {words[1].content, literal(1), "IclModule", "", "", -1, -1, ""});
    } else if (name == "iUseProcNameSpace") {
      context.call_namespace = literal(1) == "-" ? "" : literal(1);
      context.call_namespace_known = words.size() > 1 && words[1].literal;
    } else if (name == "iPrefix") {
      context.prefix = literal(1) == "-" ? "" : literal(1);
      context.prefix_known = words.size() > 1 && words[1].literal;
    }
    static const std::map<std::string, std::set<std::string>> kOptions = {
        {"iApply", {"-together", "-end_in_pause"}},
        {"iReset", {"-sync"}},
        {"iGetStatus", {"-clear"}},
        {"iMerge", {"-begin", "-end"}}};
    if (context.level == 0 || (strict_ieee_ && words[0].literal)) {
      if (merging && name != "iCall" && name != "iNote" &&
          !(name == "iMerge" && literal(1) == "-end")) {
        Error(words[0].range,
              "only iCall and iNote are permitted inside iMerge");
      }
      if (name == "iMerge" && words.size() == 2) {
        if (literal(1) == "-begin") {
          merging = true;
          merge_range = words[0].range;
        } else if (literal(1) == "-end") {
          if (!merging) {
            Error(words[0].range, "iMerge -end has no matching -begin");
          }
          merging = false;
        }
      }
    }
    const auto option = kOptions.find(name);
    if (option != kOptions.end() && words.size() == 2 &&
        (words[1].literal || context.level == 0) &&
        !option->second.count(literal(1))) {
      Error(words[1].range, "invalid option for " + name + ": " + literal(1));
    }
    if (strict_ieee_) {
      if (name == "iTake" &&
          (words.size() != 2 || (words[1].literal && (literal(1).empty() ||
                                                      literal(1)[0] == '-')))) {
        Error(words[0].range, "iTake requires one resource");
      }
      if (name == "iWrite" && words.size() > 3) {
        Error(words[3].range, "unexpected iWrite option");
      }
      if (name == "iApply" && literal(1) == "-end_in_pause") {
        Error(words[1].range, "unexpected iApply option");
      }
      if (name == "iClockOverride" && literal(2) == "-period") {
        Error(words[2].range, "unexpected iClockOverride option");
      }
      if (name == "iRunLoop" &&
          (literal(1) == "-tck" ||
           (literal(1) == "-time" && words.size() == 3 && words[2].literal &&
            literal(2).find('.') == std::string::npos))) {
        Error(words[1].range, "invalid iRunLoop cycle count or time");
      }
    }
    if (name == "iTake") {
      size_t start = 1;
      if (words.size() > 1 &&
          (!words[1].literal || literal(1).empty() || literal(1)[0] != '-')) {
        start = 2;
      }
      if (words.size() > start &&
          (words.size() != start + 1 ||
           (words[start].literal && literal(start) != "-persistent"))) {
        Error(words[start].range,
              "iTake expects a resource and/or -persistent");
      }
    }
    const auto check_options = [&](size_t start,
                                   const std::map<std::string, int>& allowed) {
      static const std::map<std::string, std::vector<std::string>> kOrder = {
          {"iScan", {"-si", "-so", "-stable"}},
          {"iClockOverride", {"-source", "-freqMultiplier", "-freqDivider"}},
          {"iOverrideScanInterface", {"-capture", "-update", "-broadcast"}}};
      std::set<std::string> seen;
      size_t next = 0;
      for (size_t i = start; i < words.size(); ++i) {
        if (!words[i].literal && context.level != 0) return;
        const auto found = allowed.find(literal(i));
        if (found == allowed.end() || !seen.insert(literal(i)).second ||
            i + found->second >= words.size()) {
          Error(words[i].range, "invalid or incomplete option for " + name);
          return;
        }
        if (strict_ieee_ && kOrder.count(name)) {
          const auto& options = kOrder.at(name);
          while (next < options.size() && options[next] != literal(i)) ++next;
          if (next == options.size()) {
            Error(words[i].range,
                  "unsupported or out-of-order option for " + name);
            return;
          }
          ++next;
        }
        i += found->second;
      }
    };
    const auto check_number = [&](size_t index, bool enumeration, bool scan,
                                  size_t length = 0) {
      if (index >= words.size() ||
          (!words[index].literal && context.level != 0)) {
        return;
      }
      std::string value = literal(index);
      if (scan) {
        try {
          if (strict_ieee_ && context.level == 0 &&
              words[index].range.begin != words[index].content.begin) {
            separators(words[index].content, true, name);
            auto prefix = value.find_first_not_of(" \t");
            if (prefix == std::string::npos ||
                Radix(value.substr(prefix)) == 'd') {
              Error(words[index].range,
                    "grouped iScan data requires a binary or hex prefix");
            }
          }
          value = NormalizeScanData(value);
        } catch (const std::runtime_error& error) {
          Error(words[index].range, error.what());
        }
      }
      auto valid = enumeration ? IsNumberOrEnum : IsNumber;
      remember(index, valid);
      if (!valid(value)) {
        Error(words[index].range, "invalid PDL value for " + name);
      } else if (scan && widths_ == toolsets::WidthChecks::kImmediate &&
                 !DataFits(value, Number(literal(length)))) {
        Error(words[index].range, "iScan data exceeds scan length");
      }
    };
    if (name == "iWrite" || name == "iRead" || name == "iState") {
      check_number(2, name != "iState", false);
      if (widths_ == toolsets::WidthChecks::kImmediate && words.size() >= 3 &&
          IsNumber(literal(2)) &&
          !DataFits(
              literal(2),
              SliceWidth(literal(1), strict_ieee_ && context.level == 0))) {
        Error(words[2].range, name + " value exceeds explicit range width");
      }
    }
    if (name == "iRunLoop" && words.size() > 1 &&
        (words[1].literal || context.level == 0) && literal(1) != "-time") {
      check_number(literal(1) == "-tck" ? 2 : 1, false, false);
    }
    if (name == "iWrite") {
      check_options(3, {{"-ignore_when_value_already_present", 1}});
      if (words.size() == 5 && words[4].literal && literal(4) != "auto" &&
          literal(4) != "off" && literal(4) != "on") {
        Error(words[4].range, "iWrite ignore option expects auto, off or on");
      }
    }
    if (name == "iClockOverride") {
      if (words.size() > 2 && literal(2) == "-period") {
        const auto concrete = [&](size_t i) {
          return words[i].literal ||
                 (context.level == 0 &&
                  !(literal(i).rfind("$", 0) == 0 && IsNumber(literal(i))));
        };
        if (words.size() != 4 && words.size() != 5) {
          Error(words[2].range,
                "period form expects one value and optional time unit");
        } else if (concrete(3) || (words.size() == 5 && concrete(4))) {
          try {
            NormalizeClockPeriod(
                concrete(3) ? literal(3) : "1",
                words.size() == 5
                    ? std::make_optional(concrete(4) ? literal(4) : "ns")
                    : std::nullopt);
          } catch (const std::runtime_error& error) {
            const size_t operand =
                words.size() == 5 && concrete(4) && !IsTimeUnit(literal(4)) ? 4
                                                                            : 3;
            Error(words[operand].range, error.what());
          }
        }
      } else {
        check_options(
            2, {{"-source", 1}, {"-freqMultiplier", 1}, {"-freqDivider", 1}});
        for (size_t i = 2; i + 1 < words.size(); i += 2) {
          if (literal(i) == "-source") {
            check_identifier(i + 1, IsHierSignal);
          } else if (literal(i) == "-freqMultiplier" ||
                     literal(i) == "-freqDivider") {
            check_number(i + 1, false, false);
          }
        }
      }
    }
    if (name == "iGetReadData" || name == "iGetMiscompares") {
      check_options(2, {{"-chain", 1}, {"-hex", 0}, {"-bin", 0}, {"-dec", 0}});
      bool had_format = false;
      for (size_t i = 2; i < words.size() && words[i].literal; ++i) {
        if (literal(i) == "-chain") {
          if (strict_ieee_) check_identifier(1, IsInstancePath);
          if (strict_ieee_ && had_format) {
            Error(words[i].range, "chain must precede format for " + name);
          }
          check_identifier(++i, IsScalar, true);
        } else if (literal(i) == "-hex" || literal(i) == "-bin" ||
                   literal(i) == "-dec") {
          if (had_format) {
            Error(words[i].range, "readback formats are mutually exclusive");
          }
          had_format = true;
        }
      }
    }
    if (name == "iState") {
      check_options(3, {{"-LastWrittenValue", 0},
                        {"-LastReadValue", 0},
                        {"-LastMiscompareValue", 0}});
    }
    if (name == "iSetFail") check_options(2, {{"-quit", 0}});
    if (name == "iRunLoop" && words.size() >= 2 &&
        (words[1].literal || context.level == 0)) {
      if (literal(1) == "-time") {
        if (words.size() != 3) {
          Error(words[1].range, "iRunLoop -time requires a time value");
        } else if ((words[2].literal || context.level == 0) &&
                   !IsTime(literal(2))) {
          Error(words[2].range, "invalid PDL time value");
        }
      } else if (literal(1) == "-tck") {
        if (words.size() != 3) {
          Error(words[1].range, "iRunLoop -tck requires a cycle count");
        }
      } else if (words.size() > 2 && (words[2].literal || context.level == 0)) {
        if ((literal(2) != "-tck" || words.size() != 3) &&
            (literal(2) != "-sck" || words.size() != 4)) {
          Error(words[2].range, "invalid iRunLoop clock option");
        }
        if (literal(2) == "-sck") check_identifier(3, IsHierSignal);
      }
    }
    if (name == "iScan" && words.size() >= 3 &&
        (words[1].literal || context.level == 0)) {
      const size_t interface = literal(1) == "-ir" ? 2 : 1;
      check_identifier(interface, IsInstancePath, true);
      size_t i = ScanLengthIndex(words);
      if (i != interface + 1) check_identifier(interface + 2, IsScalar, true);
      if (i >= words.size()) {
        Error(words[0].range, "iScan requires a scan length");
      } else if (words[i].literal || context.level == 0) {
        check_number(i, false, false);
        check_options(i + 1, {{"-si", 1},
                              {"-so", 1},
                              {"-stable", 0},
                              {"-skip_model_state_simulation", 0}});
        for (size_t j = i + 1; j + 1 < words.size(); ++j) {
          if (literal(j) == "-si" || literal(j) == "-so") {
            check_number(++j, false, true, i);
          }
        }
      }
    }
    if (name == "iOverrideScanInterface") {
      size_t i = 1;
      while (i < words.size() && (literal(i).empty() || literal(i)[0] != '-')) {
        ++i;
      }
      if (i == 1) {
        Error(words[0].range, "iOverrideScanInterface requires an interface");
      }
      for (size_t j = 1; j < i; ++j) {
        check_identifier(j, IsInstancePath, true);
      }
      check_options(i, {{"-capture", 1}, {"-update", 1}, {"-broadcast", 1}});
      for (size_t j = i + 1; j < words.size(); j += 2) {
        if ((words[j].literal || context.level == 0) && literal(j) != "on" &&
            literal(j) != "off") {
          Error(words[j].range, "scan interface options require on or off");
        }
      }
    }
    Context child = context;
    if ((name == "iProc" || name == "proc") && words.size() == 4 &&
        words[1].literal) {
      if (name == "iProc" && !context.has_binding) {
        Error(words[0].range, "iProc requires a preceding iProcsForModule");
      }
      child.owner = static_cast<int>(declarations_.size());
      child.prefix.clear();
      child.prefix_known = true;
      if (name == "iProc") {
        child.call_namespace.clear();
        child.call_namespace_known = true;
      }
      auto qualified =
          SplitQualified(Qualify(context.tcl_namespace, literal(1)));
      if (name == "proc") {
        child.tcl_namespace = qualified.first;
        child.tcl_namespace_known =
            context.tcl_namespace_known || literal(1).rfind("::", 0) == 0;
      }
      Declare({name == "proc" ? qualified.second : literal(1), name,
               name + " " + literal(1) + " " + Text(source_, words[2].range),
               name == "iProc" ? context.binding : "",
               name == "iProc" ? context.name_space : qualified.first,
               words[1].content, command.range, -1, "",
               name == "iProc" ? context.namespace_known
                               : child.tcl_namespace_known});
      AnalyzeFormals(words[2], name == "iProc", context.level, child.owner);
    } else if (name == "namespace" && literal(1) == "eval") {
      // Namespace evaluation creates a variable frame outside procedure locals.
      child.owner = -1;
      child.tcl_namespace = Qualify(context.tcl_namespace, literal(2));
      child.tcl_namespace_known =
          words.size() > 2 && words[2].literal &&
          (context.tcl_namespace_known || literal(2).rfind("::", 0) == 0);
    }
    if (name == "global" && context.owner >= 0) {
      for (size_t i = 1; i < words.size(); ++i) {
        if (!words[i].literal) continue;
        const auto qualified = SplitQualified(Qualify("", literal(i)));
        variable_bindings_[{context.owner, "", qualified.second}] = {
            -1, qualified.first, qualified.second};
        uses_.push_back({words[i].content, qualified.second, "Variable", "",
                         qualified.first, -1, -1});
      }
    }
    if (name == "set" || name == "variable") {
      const size_t end =
          name == "set" ? std::min(words.size(), size_t{2}) : words.size();
      for (size_t i = 1; i < end; i += 2) {
        const auto raw = Text(source_, words[i].content);
        const auto variable =
            ArrayName(words[i].literal ? words[i].value : raw);
        // A dynamic index still names a static array; a dynamic base does not.
        if (!words[i].literal &&
            (name != "set" || variable == raw ||
             variable.find_first_of("$[\\\"{ \t\r\n") != std::string::npos)) {
          continue;
        }
        const bool global = name == "variable" || context.owner < 0 ||
                            variable.find("::") != std::string::npos;
        const auto qualified =
            global ? SplitQualified(Qualify(context.tcl_namespace, variable))
                   : std::make_pair(std::string(), variable);
        VariableKey key{global ? -1 : context.owner, qualified.first,
                        qualified.second};
        const bool known = !global || context.tcl_namespace_known ||
                           variable.rfind("::", 0) == 0;
        // Keep an unknown namespace binding distinct from a procedure local.
        if (!known) std::get<0>(key) = -2;
        if (name == "variable" && context.owner >= 0) {
          variable_bindings_[{context.owner, "", qualified.second}] = key;
        }
        const auto binding = variable_bindings_.find(key);
        if (binding != variable_bindings_.end()) key = binding->second;
        if (std::get<0>(key) == -2) continue;
        auto range = words[i].content;
        range.end = range.begin + ArrayName(raw).size();
        if (name == "set" && words.size() == 2) {
          uses_.push_back({range, std::get<2>(key), "Variable", "",
                           std::get<1>(key), std::get<0>(key), -1});
        } else {
          Declare({std::get<2>(key), "Variable", name + " " + variable, "",
                   std::get<1>(key), range, words[i].range, std::get<0>(key)});
        }
      }
    }
    if (name == "iCall" && words.size() >= 2 && words[1].literal) {
      uses_.push_back({words[1].content, literal(1), "iProc", context.binding,
                       context.call_namespace, context.owner, -1,
                       context.prefix,
                       context.call_namespace_known && context.prefix_known});
    } else if (spec == Specs().end() && words[0].literal) {
      uses_.push_back(
          {words[0].content, words[0].value, "proc", "", context.tcl_namespace,
           context.owner, -1, "",
           context.tcl_namespace_known || words[0].value.rfind("::", 0) == 0});
    }
    static const std::set<std::string> kObjectCommands = {
        "iRead",           "iWrite", "iState",         "iTake",
        "iRelease",        "iClock", "iClockOverride", "iGetReadData",
        "iGetMiscompares", "iPrefix"};
    if (kObjectCommands.count(name) && words.size() > 1 &&
        !(name == "iPrefix" && literal(1) == "-") &&
        !(name == "iTake" && words[1].literal &&
          (literal(1).empty() || literal(1) == "-persistent"))) {
      if ((words[1].literal || context.level == 0) &&
          !IsHierSignal(literal(1))) {
        Error(words[1].range, "invalid PDL object identifier");
      }
      remember(1, IsHierSignal);
      std::string object = literal(1);
      if (!words[1].literal) {
        const auto raw = Text(source_, words[1].content);
        const auto bracket = raw.find('[');
        if (bracket != std::string::npos && raw.back() == ']' &&
            IsVector(raw.substr(bracket + 1, raw.size() - bracket - 2))) {
          const auto base = raw.substr(0, bracket);
          size_t start = 0;
          bool valid = true;
          do {
            const auto dot = base.find('.', start);
            valid &= IsScalar(base.substr(
                start, dot == std::string::npos ? dot : dot - start));
            if (dot == std::string::npos) break;
            start = dot + 1;
          } while (start <= base.size());
          if (valid) object = raw;
        }
      }
      if (!object.empty()) {
        uses_.push_back({words[1].content, object, "IclObject", context.binding,
                         "", context.owner, -1,
                         name == "iPrefix" ? "" : context.prefix,
                         name == "iPrefix" || context.prefix_known});
      }
    }
    contexts_.push_back({{command.range.begin, scope.end}, context});
    // Tcl reports a zero-length body token for an unfinished procedure.
    if ((name == "proc" || name == "iProc") && child.owner != context.owner &&
        words.size() == 4) {
      auto body = words.back().content;
      if (words.back().range.begin == words.back().range.end) {
        body.end = command.range.end;
      }
      contexts_.push_back({body, child});
    }
    analyze_words(child);
  }
  if (strict_ieee_ && context.level == 0) {
    separators({previous_end, scope.end}, true, "command list");
  }
  if (merging) Error(merge_range, "iMerge -begin has no matching -end");
  return context;
}

namespace {
// Retain distinct checks that need an argument. Substitute one call frame
// at a time, so repeated calls never require expanding a procedure body.
struct CallWidths {
  std::map<std::string, size_t> slots;
  std::vector<std::string> defaults;
  // Track a module parameter hidden by a formal at either endpoint.
  using Shadowed = std::pair<bool, bool>;

  std::string Bind(const std::string& term, const std::vector<Word>& call,
                   const std::string& source) const {
    if (term.empty() || term.front() != '$') return term;
    auto it = slots.find(term);
    // An ICL parameter in the callee must not capture a caller's formal.
    if (it == slots.end()) return {};
    auto i = it->second;
    if (i + 2 < call.size()) return Text(source, call[i + 2].content);
    const auto& value = defaults[i];
    if (!value.empty() && value.front() == '$') return {};
    return value;
  }

  std::string Target(const std::string& target, const std::vector<Word>& call,
                     const std::string& source, const CallWidths& caller,
                     std::string* clock_path,
                     Shadowed* shadowed = nullptr) const {
    // An unresolved clock selection still identifies a port. Retain that
    // path separately so its indices cannot bind in a later caller.
    auto unresolved = [&](const std::string& name) {
      if (clock_path) *clock_path += name.substr(0, name.find_first_of("(["));
      return std::string();
    };
    if (target.empty()) return {};
    if (target.front() == '$') {
      auto value = Bind(target, call, source);
      // A single index fixes the width even if its value is unknown.
      // Never resolve a default's symbolic range in the caller's scope.
      if (value.find('$') != std::string::npos &&
          (clock_path || !SliceWidth(value, true)) &&
          slots.at(target) + 2 >= call.size()) {
        return unresolved(value);
      }
      return value;
    }
    auto start = target.find_first_of("([");
    if (start == std::string::npos) return {};
    auto indices = target.substr(start + 1, target.size() - start - 2);
    auto colon = indices.find(':');
    if (colon == std::string::npos) {
      if (!clock_path) return target;
      auto a = Bind(indices, call, source);
      if (!IsNumber(a)) return unresolved(target);
      return target.substr(0, start + 1) + a + target.back();
    }
    // Local calls share a module. A parameter can prove equality even
    // without its value, but must never bind to a same-named caller slot.
    auto endpoint = [&](const std::string& term, bool& hidden) {
      if (!hidden) {
        auto value = Bind(term, call, source);
        if (!value.empty() || clock_path) return value;
      }
      auto it = slots.find(term);
      const auto& value =
          hidden || it == slots.end() ? term : defaults[it->second];
      hidden = caller.slots.count(value) != 0;
      return value;
    };
    Shadowed local{};
    auto& [left, right] = shadowed ? *shadowed : local;
    auto a = endpoint(indices.substr(0, colon), left);
    auto b = endpoint(indices.substr(colon + 1), right);
    if (!IsNumber(a) || !IsNumber(b)) {
      return unresolved(target);
    }
    return target.substr(0, start + 1) + a + ":" + b + target.back();
  }
};

// Each static clock has two effects: a declaration supplied on return,
// and a first use that requires a declaration on entry. Store them in a
// sparse binary tree keyed by interned path. Appending a call reuses its
// unchanged subtrees instead of copying all transitive clocks. Depth is
// bounded by the number of bits in a path ID. Substitution may produce
// more paths than source bytes, so leaves retain the entire ID.
struct ClockEffects {
  using Tree = std::shared_ptr<const ClockEffects>;
  Tree left, right;
  std::optional<ByteRange> need;
  bool supplied = false;
  size_t id = SIZE_MAX;
  // A path used before its first declaration needs one entry clock,
  // even when a later declaration supplies it on return.
  size_t needs = left || right
                     ? (left ? left->needs : 0) + (right ? right->needs : 0)
                     : need.has_value();

  static Tree Branch(Tree left, Tree right) {
    auto need = left ? left->need : std::nullopt;
    if (right && right->need && (!need || right->need->begin < need->begin)) {
      need = right->need;
    }
    return std::make_shared<ClockEffects>(ClockEffects{left, right, need});
  }

  static Tree Single(size_t key, std::optional<ByteRange> use) {
    return std::make_shared<ClockEffects>(ClockEffects{{}, {}, use, !use, key});
  }

  // Split a leaf only when another ID shares its path.
  static Tree Child(const Tree& node, bool right, size_t depth) {
    if (node->id == SIZE_MAX) return right ? node->right : node->left;
    return ((node->id >> depth) & 1) == right ? node : nullptr;
  }

  std::optional<ByteRange> FirstUse(size_t key) const {
    const auto* node = this;
    for (size_t depth = 0; node && node->id == SIZE_MAX; ++depth) {
      node = ((key >> depth) & 1 ? node->right : node->left).get();
    }
    return node && node->id == key ? node->need : std::nullopt;
  }

  static bool SuppliesAny(const Tree& available, const Tree& choices,
                          size_t depth = 0) {
    if (!available || !choices) return false;
    if (available->id != SIZE_MAX && choices->id != SIZE_MAX) {
      return available->supplied && available->id == choices->id;
    }
    for (bool right : {false, true}) {
      if (SuppliesAny(Child(available, right, depth),
                      Child(choices, right, depth), depth + 1)) {
        return true;
      }
    }
    return false;
  }

  static Tree Append(const Tree& first, const Tree& second,
                     bool needs_only = false, size_t depth = 0) {
    // No later use can depend on a final block's declarations. Prune
    // entire shared subtrees even if a sibling contains a requirement.
    if (!second || first == second || (needs_only && !second->need)) {
      return first;
    }
    if (!first) return second;
    if (first->id != SIZE_MAX && first->id == second->id) {
      // A later declaration cannot satisfy an earlier read.
      if (first->supplied || !second->supplied) return first;
      return std::make_shared<ClockEffects>(
          ClockEffects{{}, {}, first->need, true, first->id});
    }
    auto left = Append(Child(first, false, depth), Child(second, false, depth),
                       needs_only, depth + 1);
    auto right = Append(Child(first, true, depth), Child(second, true, depth),
                        needs_only, depth + 1);
    if (first->left == left && first->right == right) return first;
    if (second->left == left && second->right == right) return second;
    return Branch(left, right);
  }
};

// The path tree is ordered by ID, not by execution. Keep the order of
// first uses separately. Joining two blocks adds at most one link and
// shares both call histories, even in a branching graph of helpers.
struct ClockBlock {
  ClockEffects::Tree tree;
  size_t order = SIZE_MAX;
};

struct ClockOrder {
  // A leaf holds (SIZE_MAX, path ID). A join holds two earlier links.
  std::vector<std::pair<size_t, size_t>> links;

  ClockBlock Single(size_t id, std::optional<ByteRange> use) {
    ClockBlock block{ClockEffects::Single(id, use)};
    if (use) {
      block.order = links.size();
      links.emplace_back(SIZE_MAX, id);
    }
    return block;
  }

  void Append(ClockBlock& tail, const ClockBlock& block) {
    const auto previous = tail.tree ? tail.tree->needs : 0;
    tail.tree = ClockEffects::Append(tail.tree, block.tree);
    if (!tail.tree || tail.tree->needs == previous) return;
    if (!previous) {
      tail.order = block.order;
    } else {
      links.emplace_back(tail.order, block.order);
      tail.order = links.size() - 1;
    }
  }
};

// A whole clock argument has one relative path per invocation. Index
// declarations by prefix so a use never has to scan all the arguments.
struct ClockBindings {
  struct Binding;
  struct Scope {
    std::set<Binding*> unbound;
    std::set<std::string_view> supplied;
  };
  struct Binding {
    std::string_view value;
    std::vector<Scope*> scopes;
    size_t order = 0;
  };
  // Map entries stay in place. Reuse their addresses so a long argument
  // name is compared only at its declarations, not at every possible use.
  using Choice = std::pair<Binding*, std::string_view>;
  struct Need {
    ByteRange at;
    std::vector<Choice> choices;

    bool Satisfied() const {
      return std::any_of(choices.begin(), choices.end(),
                         [](const Choice& choice) {
                           return choice.first->value == choice.second;
                         });
    }
  };
  std::map<std::string_view, Scope> scopes;
  std::map<std::string_view, Binding> bindings;
  std::set<std::string, std::less<>> indexed;
  std::vector<Need> ambiguous;

  void Declare(std::string_view prefix, std::string_view term) {
    auto& scope = scopes[prefix];
    auto& binding = bindings[term];
    if (!binding.order) binding.order = bindings.size();
    if (binding.value.empty()) {
      scope.unbound.insert(&binding);
      binding.scopes.push_back(&scope);
    } else {
      scope.supplied.insert(binding.value);
    }
  }

  static constexpr size_t kMaxChoices = 16;

  bool CanSupply(std::string_view path, ByteRange at) {
    // An unresolved selection on this port may already supply the use.
    if (indexed.count(path.substr(0, path.find('(')))) return true;
    std::vector<Choice> choices;
    for (size_t start = 0;;) {
      auto it = scopes.find(path.substr(0, start));
      if (it != scopes.end()) {
        const auto& scope = it->second;
        const auto suffix = path.substr(start);
        if (scope.supplied.count(suffix)) return true;
        // Defer wide choices instead of expanding every declaration at
        // every loop. Never retain a partial list as if it were complete.
        if (scope.unbound.size() > kMaxChoices - choices.size()) return true;
        for (auto* binding : scope.unbound) {
          choices.emplace_back(binding, suffix);
        }
      }
      const auto dot = path.find('.', start);
      if (dot == path.npos) break;
      start = dot + 1;
    }
    if (choices.empty()) return false;
    if (choices.size() > 1) {
      ambiguous.push_back({at, std::move(choices)});
      return true;
    }
    const auto [binding, value] = choices.front();
    binding->value = value;
    for (auto* scope : binding->scopes) {
      scope->unbound.erase(binding);
      scope->supplied.insert(value);
    }
    return true;
  }

  static constexpr size_t kWindow = 12;
  using JointPaths = std::array<const Need*, kWindow>;

  enum class Reduction { kNone, kGlobal, kLocal };

  std::optional<ByteRange> Shortage() {
    std::vector<Choice> forced;
    auto reduced = Reduction::kNone;
    auto missing = CheckCoverage(&forced, &reduced);
    // All first uses have been collected. Recheck once with the values
    // proved necessary by those uses, preserving earlier diagnostics.
    if (!missing && !forced.empty()) {
      for (const auto& [binding, value] : forced) binding->value = value;
      missing = CheckCoverage(nullptr, &reduced);
    }
    // Check the original reduction before a smaller family can displace
    // any of its first uses. Each reduction runs at most once.
    if (!missing && reduced == Reduction::kGlobal) {
      missing = CheckCoverage(nullptr, &reduced);
    }
    if (missing || reduced != Reduction::kLocal) return missing;
    return CheckCoverage(nullptr, nullptr);
  }

  // A later forced value can rule out an earlier alternative. For each
  // remaining argument, even its best single value can cover only the
  // paths that listed that value at first use. Overlap makes the sum an
  // upper bound, so only a shortfall proves a conflict.
  std::optional<ByteRange> CheckCoverage(std::vector<Choice>* forced,
                                         Reduction* reduced) {
    struct Uses {
      size_t paths = 0;
      size_t id = 0;
    };
    struct Coverage {
      std::map<std::string_view, Uses> counts;
      size_t best = 0;
      std::string_view required_value;
      size_t group = 0;
    };
    std::map<Binding*, Coverage> coverage;
    JointPaths uses;
    size_t required = 0, capacity = 0, next_group = 0;
    for (const auto& need : ambiguous) {
      if (need.Satisfied()) continue;
      // Start a fresh table at each use. Arguments that were unavailable
      // here keep their old numbers and cannot rejoin a group later.
      std::map<std::pair<size_t, std::string_view>, size_t> groups;
      bool possible = false;
      for (const auto& [binding, value] : need.choices) {
        if (!binding->value.empty()) continue;
        possible = true;
        auto& entry = coverage[binding];
        if (ambiguous.size() > uses.size()) {
          const auto key = std::make_pair(entry.group, value);
          entry.group = groups.try_emplace(key, ++next_group).first->second;
        }
        if (++entry.counts[value].paths > entry.best) {
          ++entry.best;
          ++capacity;
        }
      }
      if (!possible || ++required > capacity) return need.at;
    }
    // Each path needs at least one choice that leaves enough capacity
    // for all the others, even granting every other argument its best value.
    const auto spare = capacity - required;
    std::set<std::string_view> required_values;
    for (const auto& need : ambiguous) {
      if (need.Satisfied()) continue;
      size_t viable = 0;
      std::string_view common;
      Coverage* only = nullptr;
      for (const auto& [binding, value] : need.choices) {
        if (!binding->value.empty()) continue;
        auto& entry = coverage.at(binding);
        if (entry.best - entry.counts.at(value).paths > spare) continue;
        if (++viable == 1) {
          common = value;
          only = &entry;
        } else if (value != common) {
          common = {};
          break;
        }
      }
      if (!viable) return need.at;
      // One viable choice fixes its argument. Several choices can still
      // require the same relative path, consuming at least one argument.
      if (viable == 1) {
        if (!only->required_value.empty() && only->required_value != common) {
          return need.at;
        }
        only->required_value = common;
      }
      if (!common.empty()) required_values.insert(common);
      if (required_values.size() > coverage.size()) return need.at;
    }
    if (required < 2) return {};
    // Arguments with identical first-use choices can supply every path
    // listing them if there is one argument per distinct relative value.
    std::map<size_t, size_t> copies;
    if (required > uses.size()) {
      for (const auto& entry : coverage) ++copies[entry.second.group];
    }
    // A group can offer several relative values for the same path.
    // Count it once, keeping all of its choices for the joint check.
    auto group_count = [&](const Need& need) -> size_t {
      if (need.Satisfied()) return 0;
      std::array<size_t, kMaxChoices> groups;
      auto end = groups.begin();
      for (const auto& [binding, value] : need.choices) {
        if (!binding->value.empty()) continue;
        const auto& entry = coverage.at(binding);
        const auto available = copies.empty() ? 1 : copies.at(entry.group);
        if (entry.counts.size() <= available) return 0;
        if (std::find(groups.begin(), end, entry.group) == end) {
          *end++ = entry.group;
        }
      }
      return end - groups.begin();
    };

    size_t count = 0;
    bool more = false;
    for (const auto& need : ambiguous) {
      if (!group_count(need)) continue;
      if (count == uses.size()) {
        more = true;
        break;
      }
      uses[count++] = &need;
    }
    if (auto missing = JointShortage(uses.data(), count); missing || !more) {
      return missing;
    }

    // Check the last paths in call order too.
    const auto first = uses;
    size_t start = count;
    for (auto it = ambiguous.rbegin(); start; ++it) {
      if (group_count(*it)) uses[--start] = &*it;
    }
    if (auto missing = JointShortage(uses.data(), count)) return missing;
    const auto last = uses;
    // The two windows can require different values for the same argument.
    // Check their union once, after all earlier diagnostics take priority.
    auto check_both = [&] {
      std::array<const Need*, 2 * kWindow> both;
      auto end = std::set_union(first.begin(), first.end(), last.begin(),
                                last.end(), both.begin());
      return JointShortage(both.data(), end - both.begin());
    };
    // With one group, ranking would select the first paths again.
    // Shared choices can still constrain paths outside that selection.
    if (copies.size() > 1) {
      // Keep the paths with the fewest groups. All pointers refer to the
      // same vector, so later uses lose ties and sort back into call order.
      std::priority_queue<std::pair<size_t, const Need*>> selected;
      for (const auto& need : ambiguous) {
        const auto groups = group_count(need);
        if (!groups) continue;
        if (selected.size() == uses.size()) {
          if (groups >= selected.top().first) continue;
          selected.pop();
        }
        selected.emplace(groups, &need);
        if (selected.size() == uses.size() && selected.top().first == 1) break;
      }
      size_t single = 0;
      while (!selected.empty()) {
        if (selected.top().first == 1) ++single;
        uses[selected.size() - 1] = selected.top().second;
        selected.pop();
      }
      // Preserve the earlier diagnostic for paths restricted to one group.
      if (single > 1 && single < count) {
        if (auto missing = JointShortage(uses.data(), single)) return missing;
      }
      std::sort(uses.begin(), uses.end());
      if (auto missing = JointShortage(uses.data(), count)) return missing;
    }
    if (!reduced) return check_both();

    // Group paths by the exact set of choices that can cover another
    // path. Without one of those choices each argument covers at most
    // one member, so a set shared by more paths than arguments is required.
    std::map<std::vector<size_t>, std::vector<Need*>> families;
    std::vector<size_t> ids;
    size_t next_id = 0;
    bool global = false;
    for (auto& need : ambiguous) {
      if (need.Satisfied()) continue;
      ids.clear();
      Choice shared;
      for (const auto& [binding, value] : need.choices) {
        if (!binding->value.empty()) continue;
        auto& option = coverage.at(binding).counts.at(value);
        if (option.paths == 1) continue;
        if (!option.id) option.id = ++next_id;
        ids.push_back(option.id);
        shared = {binding, value};
      }
      if (ids.empty()) continue;
      std::sort(ids.begin(), ids.end());
      auto& members = families[ids];
      members.push_back(&need);
      if (*reduced == Reduction::kNone && members.size() > coverage.size()) {
        global = true;
      }
      if (!forced || ids.size() != 1 || members.size() != coverage.size() + 1) {
        continue;
      }
      auto& required_value = coverage.at(shared.first).required_value;
      if (!required_value.empty() && required_value != shared.second) {
        return need.at;
      }
      required_value = shared.second;
      forced->push_back(shared);
    }
    if (forced && !forced->empty()) return {};

    // Keep the original proof position for sets that already exceed
    // the global argument count. Smaller sets can have fewer alternatives.
    auto single_use = [&](const Choice& choice) {
      return coverage.at(choice.first).counts.at(choice.second).paths == 1;
    };
    *reduced = Reduction::kNone;
    for (auto& [options, members] : families) {
      size_t at = coverage.size();
      if (members.size() <= at) {
        if (global || members.size() == 1) continue;
        // Only arguments offering a single-use alternative here can
        // replace the shared choices. Take their union across first uses.
        std::set<Binding*> alternatives;
        for (at = 0; at < members.size(); ++at) {
          for (const auto& choice : members[at]->choices) {
            if (choice.first->value.empty() && single_use(choice)) {
              alternatives.insert(choice.first);
            }
          }
          if (alternatives.size() <= at) break;
        }
        if (at == members.size()) continue;
      }
      // Every reusable choice covers every member. Retain them together
      // at the use proving that at least one is needed, then recheck once.
      *reduced = global ? Reduction::kGlobal : Reduction::kLocal;
      auto* keep = members[at];
      for (auto* member : members) {
        if (member != keep) member->choices.clear();
      }
      auto& choices = keep->choices;
      auto discard = [&](const Choice& choice) {
        return !choice.first->value.empty() || single_use(choice);
      };
      choices.erase(std::remove_if(choices.begin(), choices.end(), discard),
                    choices.end());
    }
    if (*reduced == Reduction::kNone) return check_both();
    ambiguous.erase(
        std::remove_if(ambiguous.begin(), ambiguous.end(),
                       [](const Need& n) { return n.choices.empty(); }),
        ambiguous.end());
    return {};
  }

  struct ArgumentMasks {
    std::map<std::string_view, unsigned> values;
    size_t minimum = 0;
    bool flexible = false, suffix = false;
  };
  using SingleCounts = std::array<size_t, 2 * kWindow>;
  using Prefix = std::bitset<kWindow + 1>;

  // Earlier checks cover all retained uses. Check a bounded set together
  // when overlapping choices may have counted the same path more than once.
  static std::optional<ByteRange> JointShortage(const Need* const* uses,
                                                size_t count) {
    static_assert(2 * kWindow < sizeof(unsigned) * CHAR_BIT);
    std::set<Binding*> distinct;
    for (size_t i = 0; i < count; ++i) {
      // A different argument for each path proves coverage immediately.
      for (const auto& [binding, value] : uses[i]->choices) {
        if (binding->value.empty() && distinct.insert(binding).second) break;
      }
    }
    if (distinct.size() == count) return {};

    // Use declaration order so the state budget never depends on addresses.
    std::map<size_t, ArgumentMasks> masks;
    for (size_t i = 0; i < count; ++i) {
      for (const auto& [binding, value] : uses[i]->choices) {
        if (binding->value.empty()) {
          masks[binding->order].values[value] |= 1u << i;
        }
      }
    }
    const unsigned target = (1u << count) - 1;
    // Count an argument separately if it can fill any one gap from
    // some first use onward. Leave one argument for the final scoring.
    SingleCounts singles{};
    bool track_cost = false, retry = false;
    if (count > kWindow) {
      for (auto it = masks.begin(); it != masks.end() && masks.size() > 1;) {
        unsigned paths = 0;
        bool reusable = false;
        for (const auto& [value, bits] : it->second.values) {
          if (bits & (bits - 1)) reusable = true;
          paths |= bits;
        }
        if (reusable) {
          if (paths == target) {
            it->second.flexible = true;
            track_cost = true;
          } else if ((paths | 1u) == target) {
            it->second.suffix = true;
            retry = true;
          }
          ++it;
          continue;
        }
        // Subtracting one fills the low bits before the first available
        // path. Any hole after that path must stay in the joint search.
        if (paths && (paths | (paths - 1)) == target) {
          for (size_t i = 0; i < count; ++i) {
            if (paths & (1u << i)) ++singles[i];
          }
          it = masks.erase(it);
        } else {
          ++it;
        }
      }
      // The first window already passed. To extend it by even one path,
      // the current mask must cover what later arguments cannot supply.
      // Counting overlaps twice only overestimates their capacity.
      size_t capacity = singles[kWindow];
      for (auto it = masks.rbegin(); it != masks.rend() && capacity <= kWindow;
           ++it) {
        it->second.minimum = kWindow + 1 - capacity;
        size_t best = 0;
        for (const auto& [value, bits] : it->second.values) {
          best = std::max(best, Prefix(bits).count());
        }
        capacity += best;
      }
    }
    // Explicit first-use choices can exhaust the budget on cases the
    // all-path pool solves. Retry only an incomplete search, after its
    // masks have been released, pooling from the second use instead.
    auto longest = SearchMasks(masks, singles, count, track_cost, false);
    if (!longest && retry) {
      longest = SearchMasks(masks, singles, count, true, true);
    }
    if (!longest || *longest == count) return {};
    return uses[*longest]->at;
  }

  static std::optional<size_t> SearchMasks(
      const std::map<size_t, ArgumentMasks>& masks, const SingleCounts& singles,
      size_t count, bool track_cost, bool late) {
    const unsigned target = (1u << count) - 1;
    std::vector<unsigned> covered{0};
    // Use a bitmap when a yes/no lookup suffices and it fits in the
    // space of one full window's coverage masks.
    constexpr size_t kMaxStates = 1u << kWindow;
    constexpr size_t kBitmapBits = kMaxStates * sizeof(unsigned) * CHAR_BIT;
    const bool bitmap = !track_cost && target < kBitmapBits;
    std::vector<bool> seen(bitmap ? target + 1 : 0);
    // For equal masks keep the lowest cost: the number of flexible
    // arguments already committed to specific values.
    std::unordered_map<unsigned, size_t> sparse;
    if (seen.empty()) sparse.emplace(0, 0);
    std::vector<size_t> spent;
    size_t flexible = 0;
    size_t longest = count > kWindow ? kWindow : 0;
    for (const auto& entry : masks) {
      // Combine each value only with sets from previous arguments. One
      // argument can supply several paths, but only through a single value.
      const auto prior = covered.size();
      const bool last = entry.first == masks.rbegin()->first;
      const bool defer =
          !last && (entry.second.flexible || (late && entry.second.suffix));
      // Cost improvements from this argument must not be used again
      // for a different value of the same argument.
      if (flexible) {
        spent.clear();
        for (unsigned mask : covered) spent.push_back(sparse.at(mask));
      }
      for (const auto& value : entry.second.values) {
        if (defer && !(late && (value.second & 1u)) &&
            !(value.second & (value.second - 1))) {
          continue;
        }
        for (size_t i = 0; i < prior; ++i) {
          const unsigned next = covered[i] | value.second;
          if (next == target) return count;
          const size_t used = flexible ? spent[i] : 0;
          const size_t available = flexible - used;
          // No later argument needs these masks. Adding a last choice
          // can only extend the prefix, so score it without storing it.
          if (last) {
            size_t prefix = 0, gaps = 0;
            for (; prefix < count; ++prefix) {
              if (!(next & (1u << prefix)) &&
                  ++gaps >
                      singles[prefix] + (late && !prefix ? 0 : available)) {
                break;
              }
            }
            if (prefix == count) return count;
            longest = std::max(longest, prefix);
            continue;
          }
          if (seen.empty()) {
            auto found = sparse.find(next);
            if (found != sparse.end()) {
              found->second = std::min(found->second, used + defer);
              continue;
            }
          } else if (seen[next]) {
            continue;
          }
          if (entry.second.minimum) {
            const auto filled = Prefix(next).count();
            const auto eligible = kWindow + 1 - filled - (late && !(next & 1u));
            if (filled + std::min(eligible, available) < entry.second.minimum) {
              continue;
            }
          }
          // A partial search cannot establish a shortage.
          if (covered.size() == kMaxStates) return {};
          if (seen.empty()) {
            sparse.emplace(next, used + defer);
          } else {
            seen[next] = true;
          }
          covered.push_back(next);
        }
      }
      if (defer) ++flexible;
    }
    return longest;
  }
};

}  // namespace

// A summary describes the queue left by a procedure, which checks depend
// on the caller's queue, and which clocks must be available on entry.
// Compose once per static call site, without flattening the call tree.
// A level-1 stream consisting entirely of literal PDL declarations and
// straight-line actions has the same call and queue effects as level 0.
// Any Tcl command, substitution, exit or level switch can invalidate this
// assumption, including a call in a different procedure supplying a clock.
static bool LiteralProcedures(const std::vector<Command>& commands) {
  auto literal = [](const Command& command) {
    return std::all_of(
        command.words.begin(), command.words.end(), [](const Word& w) {
          return w.literal && !w.expanded && !w.vector_substitution;
        });
  };
  bool header = false;
  for (const auto& top : commands) {
    if (top.words.empty()) continue;
    if (!literal(top)) return false;
    const auto& name = top.words[0].value;
    if (!header || name == "iPDLLevel") {
      if (name != "iPDLLevel" || top.words.size() != 4 ||
          top.words[1].value != "1") {
        return false;
      }
      header = true;
      continue;
    }
    if (name == "iProcsForModule") continue;
    if (name != "iProc" || top.words.size() != 4) return false;
    for (const auto& action : top.words[3].script) {
      if (action.words.empty()) continue;
      const auto& verb = action.words[0].value;
      // Level 1 also permits arbitrary Tcl arguments such as lists.
      if (verb == "iCall") {
        for (size_t i = 2; i < action.words.size(); ++i) {
          const auto& arg = action.words[i].value;
          if (!IsNumber(arg) && !IsHierSignal(arg)) return false;
        }
      }
      auto spec = Specs().find(verb);
      if (spec == Specs().end() || spec->second.level != 0 ||
          verb == "iPDLLevel" || verb == "iProcsForModule" || verb == "iProc" ||
          !literal(action)) {
        return false;
      }
    }
  }
  return header;
}

void Document::ValidateProcedures() {
  const bool literal_procedures = LiteralProcedures(commands_);
  using Key = std::tuple<std::string, std::string, std::string>;
  // A formal clock can alias a literal or another formal in the caller.
  // Keep the intervening static blocks in order until arguments are known.
  struct ClockArgument {
    std::string prefix, term;
    std::optional<ByteRange> use;
    ClockBlock following;
  };
  struct Operands {
    std::map<std::string, std::set<ArgumentCheck>> checks;
    std::map<std::pair<std::string, std::string>, size_t> limits;
    // An empty data slot holds the largest literal requirement for this target.
    std::map<
        std::tuple<std::string, std::string, std::string, CallWidths::Shadowed>,
        size_t>
        pending;
    bool Empty() const {
      return checks.empty() && limits.empty() && pending.empty();
    }
  };
  struct Effects {
    size_t position = 0;
    size_t required = 0, total = 0;
    bool dynamic_binding = false;
    bool called = false, clears = false, data = false, scan = false,
         reset = false;
    bool unknown_clocks = false;
    // A short caller can inherit many requirements from a recursive
    // helper. Include subsequent substitutions in the same work limit.
    bool recursive = false;
    std::optional<ByteRange> needs_applied, needs_empty;
    ClockBlock clocks;
    std::vector<ClockArgument> clock_args;
    CallWidths widths;
    Operands operands;
  };
  // A long forwarding chain need only retain live argument summaries.
  // Using the bare name is conservative across namespaces and redefinitions.
  std::map<std::string, size_t> last_call;
  for (const auto& top : commands_) {
    if (top.words.size() != 4 || top.words[0].value != "iProc") continue;
    for (const auto& action : top.words[3].script) {
      const auto& w = action.words;
      if (w.size() >= 2 && w[0].value == "iCall" && w[1].literal) {
        last_call[SplitQualified(w[1].value).second] = w[0].range.begin;
      }
    }
  }
  std::map<Key, Effects> definitions;
  // In a literal level-1 stream no procedure runs during declaration.
  // Only the final definition survives (§7.9.5). A call to a later
  // definition can check arity once its signature is available.
  std::map<Key, size_t> last_definition;
  std::vector<std::pair<Key, const std::vector<Word>*>> forward_calls;
  if (literal_procedures) {
    for (const auto& d : declarations_) {
      if (d.kind == "iProc") {
        last_definition[{d.binding, d.name_space, d.name}] = d.range.begin;
      }
    }
  }
  auto check_arity = [&](const std::vector<Word>& w, const Effects& next) {
    if (w.size() - 2 < next.required || w.size() - 2 > next.total) {
      Error(w[1].range, "wrong number of iCall arguments for " + w[1].value);
    }
  };
  // Index only declarations with a dynamic identity. At a call, look up
  // the matching patterns instead of scanning all preceding declarations.
  using Pattern =
      std::tuple<std::string_view, std::string_view, std::string_view>;
  std::map<Pattern, size_t> possible;
  std::map<Key, size_t> deferred_calls;
  std::map<size_t, std::vector<ProcedureBinding>> dynamic_roots;
  auto matches_later = [](const auto& index, Pattern target, size_t position) {
    if (index.empty()) return false;
    constexpr std::string_view kAny = "*";
    const auto [module, space, name] = target;
    for (auto m : {module, kAny}) {
      for (auto s : {space, kAny}) {
        if (space.empty() && s == kAny) continue;
        for (auto p : {name, kAny}) {
          auto it = index.find({m, s, p});
          if (it != index.end() && it->second > position) return true;
        }
      }
    }
    return false;
  };
  std::map<std::string, size_t> clock_ids;
  ClockOrder clock_order;
  // Independent rotations of a range's endpoints and its data argument
  // can generate a product of periods. Charge the document for each
  // recursive substitution and the lengths of the operands it carries.
  size_t self_budget = std::max<size_t>(4 * 1024 * 1024, 32 * source_.size());
  std::vector<ProcedureBinding> bindings;
  std::string binding, ns;
  bool dynamic_module = false;
  bool zero = false;
  for (const auto& top : commands_) {
    const auto& words = top.words;
    if (words.empty()) continue;
    const auto& command = words[0].value;
    if (command == "iPDLLevel" && words.size() >= 2) {
      zero = HasExpandedArguments(top) ? ExpandedLevel(words) == 0
                                       : words[1].value == "0";
      continue;
    }
    if (command == "iProcsForModule" && words.size() >= 2) {
      bindings = ProcedureBindings(words);
      if (bindings.empty()) continue;
      const auto& first = bindings.front();
      dynamic_module = first.module == "*";
      ns = first.ns;
      for (const auto& candidate : bindings) {
        if (candidate.module != first.module) dynamic_module = true;
        if (candidate.ns != first.ns) ns = "*";
      }
      // Declarations under one substituted module still share that module.
      // A later Tcl substitution need not evaluate to the same value.
      binding = dynamic_module ? "@" + std::to_string(top.range.begin)
                               : std::string(first.module);
      continue;
    }
    if (command != "iProc" || bindings.empty()) continue;
    const auto [proc, formals, body] =
        HasExpandedArguments(top)
            ? ExpandedProcedure(words)
            : DeclarationFields{&words[1], &words[2], &words[3]};
    const bool named = proc && proc->literal;
    const bool dynamic_binding = dynamic_module || ns == "*";
    if (!named || dynamic_binding) {
      const std::string_view name = named ? std::string_view(proc->value) : "*";
      for (const auto& b : bindings) {
        possible[{b.module, b.ns, name}] = top.range.begin;
      }
      if (!named) continue;
    }
    const Key key{binding,
                  ns == "*" ? "@" + std::to_string(top.range.begin) : ns,
                  proc->value};
    if (literal_procedures && last_definition.at(key) != top.range.begin) {
      continue;
    }
    Effects effect;
    effect.position = top.range.begin;
    effect.dynamic_binding = dynamic_binding;
    bool valid = true;
    // A Tcl-supplied formal list can accept any argument count. A
    // literal empty list still accepts exactly zero.
    const bool known_formals = formals && formals->literal;
    if (!known_formals) effect.total = SIZE_MAX;
    for (const auto& formal : known_formals ? SplitList(formals->value, &valid)
                                            : std::vector<std::string>{}) {
      auto parts = SplitList(formal, &valid);
      if (parts.size() == 1) ++effect.required;
      if (zero && !parts.empty()) {
        effect.widths.slots["$" + parts.front()] = effect.total;
        effect.widths.defaults.push_back(parts.size() == 2 ? parts.back() : "");
      }
      ++effect.total;
    }
    auto clear = [&]() {
      effect.clears = true;
      effect.scan = effect.data = false;
    };
    auto require = [&](ByteRange at, bool merge) {
      if (effect.data || (merge && effect.scan)) {
        Error(at, merge ? "iMerge requires an empty iApply queue"
                        : "iRunLoop requires iApply after iRead or iWrite");
      }
      if (!effect.clears) {
        auto& need = merge ? effect.needs_empty : effect.needs_applied;
        if (!need) need = at;
      }
    };
    auto append_clocks = [&](const ClockBlock& block) {
      if (effect.unknown_clocks || !block.tree) return;
      auto& tail = effect.clock_args.empty()
                       ? effect.clocks
                       : effect.clock_args.back().following;
      clock_order.Append(tail, block);
    };
    std::set<std::tuple<std::string, std::string, bool>> seen_clocks;
    auto clock = [&](const std::string& prefix, const std::string& term,
                     std::optional<ByteRange> use) {
      if (effect.unknown_clocks) return;
      auto key = term.empty() || term.find('$') != std::string::npos
                     ? std::nullopt
                     : ClockKey(term);
      if (!key) {
        // Each path needs only its first use and first declaration, even
        // when a helper appears many times in a branching call graph.
        if (seen_clocks.emplace(prefix, term, use.has_value()).second) {
          effect.clock_args.push_back({prefix, term, use, {}});
        }
        return;
      }
      auto id =
          clock_ids.emplace(prefix + *key, clock_ids.size()).first->second;
      append_clocks(clock_order.Single(id, use));
    };
    Operands* changes = nullptr;
    auto check_argument = [&](const std::string& value, ArgumentCheck check,
                              ByteRange at) {
      if (value.empty()) return;
      if (value.front() == '$') {
        if (effect.widths.slots.count(value) &&
            effect.operands.checks[value].insert(check).second && changes) {
          changes->checks[value].insert(check);
        }
      } else if (!check(value)) {
        Error(at, "invalid iCall argument for level-0 operand");
      }
    };
    auto check_width = [&](const std::string& name, size_t width,
                           const std::string& data, ByteRange at,
                           size_t minimum = 0) {
      if (!minimum && !IsNumber(data)) return;
      if (!minimum && data.front() == '$') {
        if (!effect.widths.slots.count(data)) return;
        // A single argument may feed many slices. Keep its tightest limit.
        auto [it, added] =
            effect.operands.limits.emplace(std::make_pair(name, data), width);
        if (added || width < it->second) {
          it->second = width;
          if (changes) changes->limits[it->first] = width;
        }
      } else if (minimum ? minimum > width : !DataFits(data, width)) {
        Error(at, name == "iScan"
                      ? "iScan data exceeds scan length in iCall"
                      : name + " value exceeds explicit range width in iCall");
      }
    };
    auto check_target = [&](const std::string& name, const std::string& target,
                            const std::string& data, ByteRange at,
                            size_t minimum = 0,
                            CallWidths::Shadowed shadowed = {}) {
      auto width = name == "iScan"
                       ? Number(target)
                       : SliceWidth(target, shadowed.first == shadowed.second);
      if (width) {
        check_width(name, *width, data, at, minimum);
      } else if (target.find('$') != std::string::npos) {
        std::string slot;
        if (!minimum) {
          if (!IsNumber(data)) return;
          if (data.front() == '$') {
            if (!effect.widths.slots.count(data)) return;
            slot = data;
          } else {
            auto radix = Radix(data);
            minimum =
                icl::SignificantBits(data.substr(radix == 'd' ? 0 : 2), radix);
            if (!minimum) return;
          }
        }
        // Carry the target and data together. Ranges and values from
        // different substitutions must never be paired independently.
        auto [it, added] = effect.operands.pending.emplace(
            std::make_tuple(name, target, slot, shadowed), minimum);
        if (added || minimum > it->second) {
          it->second = minimum;
          if (changes) changes->pending[it->first] = minimum;
        }
      }
    };
    auto within_budget = [&](ByteRange at, size_t bytes) {
      const size_t cost = 128 + bytes;
      if (cost < self_budget) {
        self_budget -= cost;
        return true;
      }
      if (self_budget) {
        self_budget = 0;
        warning_range_ = at;
        warning_message_ = "recursive iCall operand checks incomplete";
      }
      return false;
    };
    const auto check_operands = [&](const Effects& callee,
                                    const Operands& operands,
                                    const std::vector<Word>& call) {
      if (callee.recursive && !self_budget) return;
      const auto& widths = callee.widths;
      const auto at = call[1].range;
      auto charge = [&](size_t bytes) {
        return !callee.recursive || within_budget(at, bytes);
      };
      for (const auto& [formal, rules] : operands.checks) {
        auto value = widths.Bind(formal, call, source_);
        if (!charge(formal.size() + value.size())) return;
        for (auto check : rules) check_argument(value, check, at);
      }
      for (const auto& [use, width] : operands.limits) {
        auto value = widths.Bind(use.second, call, source_);
        if (!charge(use.second.size() + value.size())) return;
        check_width(use.first, width, value, at);
      }
      for (const auto& [use, minimum] : operands.pending) {
        const auto& [op, target, data, scope] = use;
        auto shadowed = scope;
        auto resolved = widths.Target(target, call, source_, effect.widths,
                                      nullptr, &shadowed);
        auto value = widths.Bind(data, call, source_);
        if (!charge(target.size() + data.size() + resolved.size() +
                    value.size())) {
          return;
        }
        check_target(op, resolved, value, at, minimum, shadowed);
      }
    };
    bool merging = false;
    // Each iProc starts in the global call namespace (§§7.9.6, 7.9.8).
    // Its definition namespace only identifies the procedure itself.
    std::string prefix, call_ns;
    if (!zero && !literal_procedures) {
      // Tcl control flow and substitutions are not evaluated.
      effect.unknown_clocks = effect.clears = true;
    } else {
      std::vector<const std::vector<Word>*> self_calls;
      std::optional<ByteRange> merged_self;
      for (const auto& action : body->script) {
        const auto& w = action.words;
        if (w.empty()) continue;
        auto at = w[0].range;
        const auto& name = w[0].value;
        // Reuse the grammar checks for formal operands, including numeric
        // indices in a signal supplied to another procedure.
        for (const auto& word : w) {
          if (word.literal) continue;
          auto it = argument_checks_.find(word.range.begin);
          if (it == argument_checks_.end() && name != "iCall") continue;
          auto value = Text(source_, word.content);
          if (value.find_first_of("([") != std::string::npos) {
            for (const auto& variable : word.variables) {
              check_argument("$" + variable.second, IsNumber, word.range);
            }
          } else if (it != argument_checks_.end()) {
            check_argument(value, it->second, word.range);
          }
        }
        if (widths_ == toolsets::WidthChecks::kImmediate && w.size() >= 3 &&
            (name == "iWrite" || name == "iRead" || name == "iState") &&
            (!w[1].literal || !w[2].literal)) {
          check_target(name, Text(source_, w[1].content),
                       Text(source_, w[2].content), at);
        }
        if (name == "iPrefix") {
          prefix = w[1].value == "-" ? "" : w[1].value + ".";
        } else if (name == "iUseProcNameSpace") {
          call_ns = w[1].value == "-" ? "" : w[1].value;
        } else if (name == "iWrite" || name == "iRead") {
          effect.data = true;
        } else if (name == "iScan") {
          effect.scan = true;
          if (widths_ == toolsets::WidthChecks::kImmediate) {
            const auto length = ScanLengthIndex(w);
            for (size_t j = length + 1; j + 1 < w.size(); ++j) {
              if (w[j].value != "-si" && w[j].value != "-so") continue;
              ++j;
              if (w[length].literal && w[j].literal) continue;
              // Use the same folded continuations as the initial scan check.
              // A bare argument reference still needs its source spelling.
              const auto data = w[j].literal ? NormalizeScanData(w[j].value)
                                             : Text(source_, w[j].content);
              check_target(name, Text(source_, w[length].content), data, at);
            }
          }
        } else if (name == "iApply" || name == "iReset") {
          clear();
          effect.reset |= name == "iReset";
        } else if (name == "iClock") {
          clock(prefix, w[1].literal ? w[1].value : Text(source_, w[1].content),
                {});
        } else if (name == "iRunLoop") {
          require(at, false);
          if (w.size() == 4 && w[2].value == "-sck") {
            clock(prefix,
                  w[3].literal ? w[3].value : Text(source_, w[3].content),
                  w[3].range);
          }
        } else if (name == "iMerge") {
          merging = w[1].value == "-begin";
          if (merging) require(at, true);
        } else if (name == "iCall") {
          const auto dot = w[1].value.rfind('.');
          auto callee = SplitQualified(w[1].value.substr(dot + 1));
          if (callee.first.empty()) callee.first = call_ns;
          Key target{binding, callee.first, callee.second};
          if (!prefix.empty() || !w[1].literal || dot != std::string::npos) {
            // Only the ICL hierarchy can identify the target module.
            // A matching helper may inherit clocks from this caller.
            if (literal_procedures) {
              deferred_calls[{"*", callee.first, callee.second}] = SIZE_MAX;
            }
            clear();
            effect.unknown_clocks = true;
            continue;
          }
          auto found = definitions.find(target);
          if (target != key &&
              ((dynamic_module && found == definitions.end()) ||
               matches_later(
                   possible, target,
                   found == definitions.end() ? 0 : found->second.position))) {
            // Only a distinct later caller can supply an entry clock.
            // A possible self-call cannot satisfy an earlier use in its body.
            for (const auto& b : bindings) {
              deferred_calls[{std::string(b.module), callee.first,
                              callee.second}] = effect.position;
            }
            clear();
            effect.unknown_clocks = true;
            continue;
          }
          if (target != key && found == definitions.end()) {
            if (last_definition.count(target)) {
              // Defer effects across forward edges, including cycles.
              forward_calls.emplace_back(target, &w);
              clear();
              effect.unknown_clocks = true;
              continue;
            }
            Error(w[1].range, "undefined local iCall procedure " + w[1].value);
            return;
          }
          auto& next = target == key ? effect : found->second;
          check_arity(w, next);
          auto require_entry = [&]() {
            if (next.needs_applied) require(*next.needs_applied, false);
            if (next.needs_empty) require(*next.needs_empty, true);
          };
          auto bind_clock = [&](const ClockArgument& arg) {
            if (next.recursive && !self_budget) return false;
            auto path = arg.prefix;
            auto term =
                next.widths.Target(arg.term, w, source_, effect.widths, &path);
            if (next.recursive &&
                !within_budget(w[1].range,
                               arg.term.size() + path.size() + term.size())) {
              return false;
            }
            clock(path, term, arg.use);
            return true;
          };
          if (target == key) {
            // Re-entry runs the known prefix before any unknown return.
            require_entry();
            effect.recursive = true;
            self_calls.push_back(&w);
            if (merging && !merged_self) merged_self = at;
            // Literal declarations persist across re-entry. Rebind only
            // symbolic events in order. clock() appends each new event
            // once, so visit by index and discard the reference on append.
            for (size_t i = 0;
                 !effect.unknown_clocks && i < effect.clock_args.size(); ++i) {
              if (!bind_clock(effect.clock_args[i])) break;
            }
            clear();
            effect.unknown_clocks = true;
            continue;
          }
          next.called = true;
          effect.recursive |= next.recursive;
          check_operands(next, next.operands, w);
          append_clocks(next.clocks);
          for (const auto& arg : next.clock_args) {
            if (effect.unknown_clocks) break;
            if (!bind_clock(arg)) {
              effect.unknown_clocks = true;
              break;
            }
            append_clocks(arg.following);
          }
          effect.unknown_clocks |= next.unknown_clocks;
          if (last_call.at(callee.second) == at.begin) {
            next.clock_args = {};
            next.clocks = {};
            next.widths = {};
            next.operands = {};
          }
          require_entry();
          if (merging && next.reset) {
            Error(at, "iReset in procedure called from iMerge");
          }
          if (merging && (next.data || next.scan)) {
            Error(at, "iMerge call returns with unapplied operations");
          }
          effect.reset |= next.reset;
          if (next.clears) clear();
          effect.data |= next.data;
          effect.scan |= next.scan;
        }
      }
      // §7.9.18(k) applies to the whole merged procedure, including
      // resets in helpers encountered after the recursive call.
      if (merged_self && effect.reset) {
        Error(*merged_self, "iReset in procedure called from iMerge");
      }
      if (!self_calls.empty() && self_budget) {
        // Replay only new or tighter requirements. Identity calls and
        // permutations stop as soon as no slot or range gains a check.
        auto pending = effect.operands;
        while (!pending.Empty() && ok() && self_budget) {
          Operands next;
          changes = &next;
          for (auto call : self_calls) {
            check_operands(effect, pending, *call);
            if (!self_budget || !ok()) break;
          }
          changes = nullptr;
          pending = std::move(next);
        }
      }
    }
    if (dynamic_binding && (effect.clocks.tree || !effect.clock_args.empty())) {
      dynamic_roots[effect.position] = bindings;
    }
    definitions[key] = std::move(effect);
  }
  for (const auto& [target, words] : forward_calls) {
    auto& next = definitions.at(target);
    check_arity(*words, next);
    next.called = true;
  }
  // A possible caller can supply a clock but cannot define a procedure.
  // Only incorporate those calls after all availability checks are done.
  for (const auto& [target, at] : deferred_calls) {
    auto& last = possible[target];
    last = std::max(last, at);
  }
  // Also support the reverse lookup: an entry point with an unknown
  // module or namespace may be replaced by a later *literal* definition.
  // '?' indexes all modules or all named namespaces. Keep global separate.
  std::map<Pattern, size_t> changes;
  if (!dynamic_roots.empty()) {
    auto record = [&](Pattern target, size_t at) {
      constexpr std::string_view kAll = "?";
      const auto [module, space, name] = target;
      for (auto m : {module, kAll}) {
        for (auto s : {space, kAll}) {
          if (space.empty() && s == kAll) continue;
          auto& last = changes[{m, s, name}];
          last = std::max(last, at);
        }
      }
    };
    for (const auto& [target, at] : possible) record(target, at);
    for (const auto& [key, effect] : definitions) {
      if (!effect.dynamic_binding) record(key, effect.position);
    }
  }
  // A symbolic index can select its own port. A symbolic name can
  // select any port under its prefix. Intern a representative for each
  // scope so two unresolved operands can overlap without a literal clock.
  auto scope = [](const ClockArgument& arg) {
    return arg.prefix + arg.term.substr(0, arg.term.find_first_of("$(["));
  };
  for (const auto& [key, effect] : definitions) {
    if (effect.called) continue;
    for (const auto& arg : effect.clock_args) {
      clock_ids.emplace(scope(arg), clock_ids.size());
    }
  }
  struct ClockChoices {
    ClockEffects::Tree candidates, previous, combined;
    std::optional<bool> match;
  };
  std::map<std::string, ClockChoices> choices;
  std::vector<std::string_view> clock_paths(clock_ids.size());
  for (const auto& [path, id] : clock_ids) {
    clock_paths[id] = path;
  }
  auto shortage = [&](const Effects& effect) -> std::optional<ByteRange> {
    // A symbolic declaration can match many paths individually, but can
    // supply only one distinct clock in this invocation. Count literal
    // needs before expanding each declaration into all its candidates.
    auto literal = effect.clocks.tree;
    size_t declarations = 0;
    ClockBindings bindings;
    std::set<std::string_view> operands, names;
    std::set<size_t> visited, checked;
    std::vector<size_t> pending;
    for (const auto& arg : effect.clock_args) {
      if (!arg.use) {
        // Unresolved bindings can collapse several declarations into one.
        if (arg.term.empty()) break;
        ++declarations;
        operands.insert(arg.term);
        if (arg.term.front() == '$') {
          bindings.Declare(arg.prefix, arg.term);
        } else {
          bindings.indexed.insert(scope(arg));
        }
      }
      const auto previous = literal ? literal->needs : 0;
      literal = ClockEffects::Append(literal, arg.following.tree,
                                     &arg == &effect.clock_args.back());
      if (!literal || literal->needs == previous) continue;
      if (literal->needs > declarations) return literal->need;
      // A path already supplied or checked cannot introduce another
      // requirement. Visit each shared block at most once per entry.
      pending.push_back(arg.following.order);
      while (!pending.empty()) {
        const auto link = pending.back();
        pending.pop_back();
        if (!visited.insert(link).second) continue;
        const auto [left, right] = clock_order.links[link];
        if (left != SIZE_MAX) {
          pending.push_back(right);
          pending.push_back(left);
          continue;
        }
        if (!checked.insert(right).second) continue;
        const auto at = literal->FirstUse(right);
        if (!at) continue;
        const auto path = clock_paths[right];
        names.insert(path.substr(path.rfind('.') + 1));
        if (!bindings.CanSupply(path, *at)) return at;
      }
      // Prefix changes can supply a second path, but cannot change the
      // terminal port or index selected by the same argument.
      if (names.size() > operands.size()) return literal->need;
    }
    return bindings.Shortage();
  };
  auto missing_clock = [&](const Effects& effect) {
    auto clocks = effect.clocks.tree;
    // Even granting each scoped declaration every compatible path,
    // the remaining paths still need distinct unprefixed arguments.
    size_t unrestricted = 0;
    std::optional<ByteRange> missing;
    for (const auto& arg : effect.clock_args) {
      const auto path = scope(arg);
      auto advance = [&]() {
        clocks = ClockEffects::Append(clocks, arg.following.tree,
                                      &arg == &effect.clock_args.back());
      };
      if (!arg.use && path.empty()) {
        if (clocks && clocks->needs > unrestricted) break;
        if (arg.term.empty()) break;
        ++unrestricted;
        advance();
        continue;
      }
      if (arg.use && unrestricted) {
        advance();
        continue;
      }
      auto& [candidates, previous, combined, match] = choices[path];
      if (!candidates) {
        // Only a port's own selections or descendants of a dotted prefix
        // can match. Cache this set across callers sharing the same scope.
        auto it = clock_ids.find(path);
        candidates = ClockEffects::Single(it->second, {});
        const auto prefix =
            path.empty() || path.back() == '.' ? path : path + "(";
        for (it = clock_ids.lower_bound(prefix);
             it != clock_ids.end() &&
             it->first.compare(0, prefix.size(), prefix) == 0;
             ++it) {
          candidates = ClockEffects::Append(
              candidates, ClockEffects::Single(it->second, {}));
        }
      }
      // Many entry points share a clock setup. Reuse only the most
      // recent result per scope, keyed by the immutable incoming tree.
      if (previous != clocks) {
        previous = clocks;
        combined.reset();
        match.reset();
      }
      if (!arg.use) {
        if (!combined) combined = ClockEffects::Append(clocks, candidates);
        clocks = combined;
      } else {
        if (!match) match = ClockEffects::SuppliesAny(clocks, candidates);
        if (!*match && (!missing || arg.use->begin < missing->begin)) {
          missing = arg.use;
        }
      }
      advance();
    }
    if (clocks && clocks->needs > unrestricted &&
        (!missing || (!unrestricted && clocks->need->begin < missing->begin))) {
      missing = clocks->need;
    }
    // Prefer a specific unserved path over a shortage among possible matches.
    return missing ? missing : shortage(effect);
  };
  std::optional<ByteRange> earliest;
  for (const auto& entry : definitions) {
    const auto& key = entry.first;
    const auto& effect = entry.second;
    if (effect.called) continue;
    if (auto missing = missing_clock(effect)) {
      // A possible later definition can remove this entry point. Clock
      // requirements already propagated to definite callers stay there.
      const auto root = dynamic_roots.find(effect.position);
      if (root == dynamic_roots.end()) {
        if (matches_later(possible, key, effect.position)) continue;
      } else {
        const auto uncertain = [&](ProcedureBinding b) {
          return matches_later(changes,
                               {b.module == "*" ? "?" : b.module,
                                b.ns == "*" ? "?" : b.ns, std::get<2>(key)},
                               effect.position);
        };
        if (std::any_of(root->second.begin(), root->second.end(), uncertain)) {
          continue;
        }
      }
      auto at = *missing;
      if (!earliest || at.begin < earliest->begin) earliest = at;
    }
  }
  if (earliest) Error(*earliest, "iRunLoop -sck requires a prior iClock");
}

void Document::AnalyzeWords(std::vector<Word>* words, const Context& context,
                            const Context& child) {
  for (auto& word : *words) {
    for (const auto& variable : word.variables) {
      const auto name = ArrayName(variable.second);
      const bool global =
          context.owner < 0 || name.find("::") != std::string::npos;
      const auto qualified =
          global ? SplitQualified(Qualify(context.tcl_namespace, name))
                 : std::make_pair(std::string(), name);
      auto range = variable.first;
      range.end = range.begin + name.size();
      uses_.push_back(
          {range, qualified.second, "Variable", "", qualified.first,
           global ? -1 : context.owner, -1, "",
           !global || context.tcl_namespace_known || name.rfind("::", 0) == 0});
    }
    if (!word.substitutions.empty()) {
      Analyze(&word.substitutions, context, word.content);
    }
    if (word.body || !word.script.empty()) {
      Analyze(&word.script, child, word.content);
    }
  }
}

const Document::Context& Document::ContextAt(size_t byte) const {
  for (auto it = contexts_.rbegin(); it != contexts_.rend(); ++it) {
    if (it->range.begin <= byte && byte <= it->range.end) return it->context;
  }
  static const Context kEmpty;
  return kEmpty;
}

const NameUse* Document::UseAt(size_t byte) const {
  for (const auto& use : uses_) {
    if (use.range.begin <= byte && byte < use.range.end) return &use;
  }
  return nullptr;
}

std::string Document::Format(int indent_width) const {
  if (!ok()) return "";
  std::string output;
  Render(source_, commands_, 0, ClampIndentWidth(indent_width), &output);
  return output;
}

std::string Document::Dump() const {
  std::ostringstream out;
  std::function<void(const std::vector<Command>&, int)> visit =
      [&](const auto& commands, int depth) {
        for (const auto& command : commands) {
          if (!command.words.empty()) {
            out << std::string(depth * 2, ' ') << command.words[0].value
                << '\n';
          }
          for (const auto& word : command.words) {
            visit(word.script, depth + 1);
            visit(word.substitutions, depth + 1);
          }
        }
      };
  visit(commands_, 0);
  return out.str();
}

void Workspace::Reindex() {
  procedures_.clear();
  modules_.clear();
  members_.clear();
  uris_.clear();
  for (const auto& item : documents_) {
    const auto* doc = item.second.get();
    uris_[doc] = item.first;
    std::map<ProcedureKey, size_t> last;
    for (size_t i = 0; i < doc->declarations().size(); ++i) {
      const auto& d = doc->declarations()[i];
      if (!doc->CanFormat() && d.module >= 0 && d.kind != "Module" &&
          d.kind != "EnumMember") {
        members_[doc][{d.module, d.name}].push_back({doc, i});
      }
      if (d.kind == "Module") {
        const auto key =
            d.name_space.empty() ? d.name : d.name_space + "::" + d.name;
        modules_[key].push_back({doc, i});
      }
      if (d.kind == "iProc" || d.kind == "proc") {
        // Runtime binding or namespace values have no static target.
        if (!d.static_context || (d.kind == "iProc" && d.binding.empty())) {
          continue;
        }
        last[{d.binding, d.name_space, d.name}] = i;
      }
    }
    for (const auto& entry : last) {
      procedures_[entry.first].push_back({doc, entry.second});
    }
  }
}

SymbolRef Workspace::IclModule(const std::string& name) const {
  const auto found = modules_.find(name);
  return found != modules_.end() && found->second.size() == 1
             ? found->second.front()
             : SymbolRef{};
}

SymbolRef Workspace::IclObject(const std::string& binding,
                               const std::string& path) const {
  auto scope = IclModule(binding);
  size_t begin = 0;
  while (scope && begin < path.size()) {
    const size_t dot = path.find('.', begin);
    const auto end = dot == std::string::npos ? path.size() : dot;
    std::string name = path.substr(begin, end - begin);
    name.erase(name.find_first_of("([") == std::string::npos
                   ? name.size()
                   : name.find_first_of("(["));
    const auto document = members_.find(scope.document);
    if (document == members_.end()) return {};
    const auto found =
        document->second.find({static_cast<int>(scope.index), name});
    if (found == document->second.end() || found->second.size() != 1) return {};
    const auto member = found->second.front();
    if (dot == std::string::npos) return member;
    if (member.declaration().kind != "Instance") return {};
    scope = IclModule(member.declaration().target);
    begin = dot + 1;
  }
  return scope;
}

SymbolRef Workspace::Resolve(const Document& document,
                             const NameUse& use) const {
  if (use.declaration >= 0) {
    return {&document, static_cast<size_t>(use.declaration)};
  }
  if (!use.static_context) return {};
  if (use.kind == "IclModule") return IclModule(use.name);
  if (use.kind == "iProc" && use.binding.empty()) return {};
  const auto path = use.prefix.empty() ? use.name : use.prefix + "." + use.name;
  if (use.kind == "IclObject") return IclObject(use.binding, path);
  if (use.kind == "Variable") {
    Document::VariableKey key{use.module, use.name_space, use.name};
    const auto binding = document.variable_bindings_.find(key);
    if (binding != document.variable_bindings_.end()) key = binding->second;
    const auto found = document.variables_.find(key);
    return found == document.variables_.end()
               ? SymbolRef{}
               : SymbolRef{&document, static_cast<size_t>(found->second)};
  }
  if (use.kind == "proc") {
    const auto qualified = SplitQualified(Qualify(use.name_space, use.name));
    auto found = procedures_.find({"", qualified.first, qualified.second});
    if (found == procedures_.end() && use.name.rfind("::", 0) != 0) {
      const auto global = SplitQualified(Qualify("", use.name));
      found = procedures_.find({"", global.first, global.second});
    }
    return found != procedures_.end() && found->second.size() == 1
               ? found->second.front()
               : SymbolRef{};
  }
  std::string ns = use.name_space, name = path, binding = use.binding;
  const size_t dot = name.rfind('.');
  if (dot != std::string::npos) {
    const auto instance = IclObject(binding, name.substr(0, dot));
    if (!instance || instance.declaration().kind != "Instance") return {};
    binding = instance.declaration().target;
    name.erase(0, dot + 1);
  }
  const size_t separator = name.rfind("::");
  if (separator != std::string::npos) {
    ns = name.substr(0, separator);
    name.erase(0, separator + 2);
  }
  const auto found = procedures_.find({binding, ns, name});
  if (found == procedures_.end() || found->second.size() != 1) return {};
  return found->second.front();
}

std::vector<SymbolRef> Workspace::Complete(const Document& document,
                                           size_t byte,
                                           bool* member_context) const {
  *member_context = false;
  const auto& context = document.ContextAt(byte);
  const int owner = context.owner;
  std::vector<SymbolRef> result;
  for (size_t i = 0; i < document.declarations().size(); ++i) {
    const auto& d = document.declarations()[i];
    if (d.kind == "Variable" && d.module == owner &&
        (owner >= 0 || context.tcl_namespace_known) &&
        d.name_space == (owner < 0 ? context.tcl_namespace : "")) {
      result.push_back({&document, i});
    }
  }
  for (const auto& alias : document.variable_bindings_) {
    if (std::get<0>(alias.first) != owner) continue;
    const auto found = document.variables_.find(alias.second);
    if (found != document.variables_.end()) {
      result.push_back({&document, static_cast<size_t>(found->second)});
    }
  }
  for (const auto& item : procedures_) {
    if (item.second.size() != 1) continue;
    const auto symbol = item.second.front();
    const auto& d = symbol.declaration();
    const bool visible =
        d.kind == "proc"
            ? (context.tcl_namespace_known &&
               (d.name_space == context.tcl_namespace || d.name_space.empty()))
            : (context.has_binding && !context.binding.empty() &&
               context.call_namespace_known && d.binding == context.binding &&
               d.name_space == context.call_namespace);
    if (visible) {
      result.push_back(symbol);
    }
  }
  return result;
}

std::string Workspace::Uri(const Document* document) const {
  const auto found = uris_.find(document);
  return found == uris_.end() ? "" : found->second;
}

std::string NormalizeClockPeriod(const std::string& value,
                                 const std::optional<std::string>& unit) {
  std::string result;
  if (unit) {
    if (!IsTimeUnit(*unit) || !IsTime(value + "ns")) {
      throw std::runtime_error("invalid clock period value or time unit");
    }
    result = value + *unit;
  } else if (IsTime(value)) {
    result = value;
  } else if (IsTime(value + "ns")) {
    result = value + "ns";
  } else {
    throw std::runtime_error("invalid clock period value or time unit");
  }
  const auto mantissa =
      result.substr(0, result.find_first_not_of("0123456789."));
  if (mantissa.find_first_of("123456789") == std::string::npos) {
    throw std::runtime_error("clock period must be positive");
  }
  return result;
}

const std::vector<std::string>& Keywords() {
  static const std::vector<std::string> kKeywords = [] {
    std::vector<std::string> words;
    for (const auto& entry : Specs()) words.push_back(entry.first);
    for (const auto* word :
         {"proc", "set", "if", "elseif", "else", "foreach", "for", "while",
          "switch", "return", "expr", "catch", "try", "namespace", "variable",
          "incr", "list", "lindex", "dict"}) {
      words.emplace_back(word);
    }
    return words;
  }();
  return kKeywords;
}

std::vector<std::string> SplitList(const std::string& text, bool* valid) {
  TclCount count = 0;
  const char** values = nullptr;
  *valid = Tcl_SplitList(nullptr, text.c_str(), &count, &values) == TCL_OK;
  std::vector<std::string> result;
  if (*valid) {
    for (TclCount i = 0; i < count; ++i) result.emplace_back(values[i]);
    Tcl_Free(reinterpret_cast<char*>(values));
  }
  return result;
}

const CommandSpec* FindCommandSpec(const std::string& name) {
  const auto found = Specs().find(name);
  return found == Specs().end() ? nullptr : &found->second;
}

std::string FormatOutcome::Diagnostic(const std::string& name) const {
  return name + ": line " + std::to_string(error_line) + ": " + error_message;
}

FormatOutcome FormatParsedDocument(const Document& document,
                                   const FormatRequest& request) {
  FormatOutcome result;
  if (!document.CanFormat()) {
    result.error_line = 1;
    result.error_message = "ICL documents cannot be formatted as PDL";
    return result;
  }
  result.ok = document.ok();
  if (!result.ok) {
    result.error_line = document.error_line();
    result.error_message = document.error_message();
  } else {
    result.text = document.Format(request.indent_width);
    if (request.with_ast_dump) result.ast_dump = document.Dump();
    if (!document.warning_message().empty()) {
      const auto& starts = document.line_starts();
      auto line = std::upper_bound(starts.begin(), starts.end(),
                                   document.WarningRange().begin) -
                  starts.begin();
      result.warning = "line " + std::to_string(line) +
                       ": warning: " + document.warning_message();
    }
  }
  return result;
}

FormatOutcome FormatDocument(const std::string& source,
                             const FormatRequest& request) {
  ParseContext context;
  context.strict_ieee = request.strict_ieee;
  return FormatParsedDocument(Document(source, false, context), request);
}

std::string NormalizeScanData(const std::string& value) {
  std::string digits;
  digits.reserve(value.size());
  for (size_t j = 0; j < value.size(); ++j) {
    const char c = value[j];
    if (c == '\\' && j + 1 < value.size() &&
        (value[j + 1] == '\n' ||
         (value[j + 1] == '\r' && j + 2 < value.size() &&
          value[j + 2] == '\n'))) {
      continue;
    }
    if (c != ' ' && c != '\t' && c != '\r' && c != '\n') digits += c;
  }
  // Scan whitespace may separate digits, never the prefix characters.
  const auto prefix = value.find_first_not_of(" \t\r\n");
  if (digits != value &&
      (prefix == std::string::npos || value.size() - prefix < 2 ||
       value[prefix] != '0' ||
       (value[prefix + 1] != 'x' && value[prefix + 1] != 'X' &&
        value[prefix + 1] != 'b' && value[prefix + 1] != 'B'))) {
    throw std::runtime_error(
        "multiline iScan data requires a binary or hex prefix");
  }
  return digits;
}

bool IsNumberLiteral(const std::string& text) {
  return IsNumber(text) && text[0] != '$';
}

}  // namespace pdl
