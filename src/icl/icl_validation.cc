// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "icl/icl_validation.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

#include "icl/icl_integer.h"
#include "icl/icl_semantics.h"
#include "utility/strong_components.h"

namespace icl {
namespace {
using Id = size_t;
using Width = std::optional<size_t>;
struct Slice {
  size_t begin = 0, end = 0;
  size_t size() const { return end - begin; }
};
struct Range {
  size_t left = 0, right = 0;
  bool indexed = false;
  size_t low() const { return std::min(left, right); }
  size_t high() const { return std::max(left, right); }
  size_t width() const { return high() - low() + 1; }
};
struct Value {
  size_t width = 0;  // Zero denotes an unsized number.
  Width integer;
  bool string = false;
  bool unknown = false;
};
using Parameters = std::map<std::string, Value>;

struct Item {
  Slice head;
  std::vector<Slice> properties;
  std::vector<Id> children;
  const LogicExpression* logic = nullptr;
};
struct Graph {
  std::vector<Id> vertices;
  std::map<Id, std::set<Id>> parents;
  std::map<Id, std::vector<Id>> children;
  void Add(Id id) {
    vertices.push_back(id);
    parents[id];
  }
  void Link(Id from, Id to) {
    parents[to].insert(from);
    children[from].push_back(to);
  }
  auto Components() const {
    return toolsets::StrongComponents(vertices, parents, children);
  }
};
bool Parameter(const std::string& kind) {
  return kind == "Parameter" || kind == "LocalParameter";
}
bool Port(const std::string& kind) {
  return kind.size() > 4 && kind.compare(kind.size() - 4, 4, "Port") == 0;
}

class Validator {
 public:
  explicit Validator(const ParsedDocument& document)
      : doc(document),
        tokens(doc.driver().unit().tokens()),
        decl(doc.declarations()),
        items(decl.size()),
        ranges(decl.size()) {}
  void Run();
  SourceSpan Span() const {
    const auto& starts = doc.line_starts();
    const auto& token = tokens[where];
    auto point = [&](size_t offset) {
      auto line = std::upper_bound(starts.begin(), starts.end(), offset) -
                  starts.begin();
      return std::pair<int, int>(line, 1 + offset - starts[line - 1]);
    };
    auto a = point(token.begin), b = point(token.end);
    return {a.first, b.first, a.second, b.second};
  }

 private:
  const ParsedDocument& doc;
  const std::vector<SourceToken>& tokens;
  const std::vector<Declaration>& decl;
  std::vector<Item> items;
  std::vector<Range> ranges;
  std::map<std::pair<std::string, std::string>, Id> modules;
  std::map<Id, Parameters> params;
  std::map<Id, std::map<std::string, Id>> parameters, enums;
  std::map<Id, std::map<std::string, Value>> members;
  size_t where = 0;

  [[noreturn]] void Fail(size_t at, const std::string& message) {
    where = at;
    throw std::runtime_error(message);
  }
  const std::string& T(size_t i) const { return tokens[i].text; }
  size_t Find(Slice s, const std::string& token) const {
    while (s.begin < s.end && T(s.begin) != token) ++s.begin;
    return s.begin;
  }
  Slice Tokens(SourceSpan span) const {
    auto index = [&](size_t byte) {
      return static_cast<size_t>(
          std::lower_bound(
              tokens.begin(), tokens.end(), byte,
              [](const SourceToken& t, size_t x) { return t.begin < x; }) -
          tokens.begin());
    };
    const auto r = doc.Range(span);
    return {index(r.begin), index(r.end)};
  }
  void Index(const AstNode* node, int owner, const std::map<size_t, Id>& ids);
  const Value& Lookup(const Parameters& env, const std::string& name,
                      size_t at) {
    auto it = env.find(name);
    if (it == env.end()) Fail(at, "undefined parameter $" + name);
    return it->second;
  }
  size_t Integer(Slice s, const Parameters& env);
  Range Bounds(Slice s, const Parameters& env);
  Value Atom(Slice s, const Parameters& env);
  Value Constant(Slice s, const Parameters& env, Width target = {});
  Parameters Resolve(Id module, const Parameters& overrides);
  void Values(Id m);
  struct Scope {
    std::map<std::string, std::vector<Id>> signals, ports;
    std::map<std::string, Id> instances, interfaces;
    std::vector<Id> objects;
    bool link = false;
  };
  std::map<Id, Scope> scopes;
  Slice Property(Id id, const std::string& name) const {
    for (Slice s : items[id].properties)
      if (T(s.begin) == name) return s;
    return {};
  }
  void Module(Id m);
};

void Validator::Index(const AstNode* node, int owner,
                      const std::map<size_t, Id>& ids) {
  if (dynamic_cast<const AstComment*>(node)) return;
  Slice s = Tokens(node->span());
  if (!s.size()) return;
  const auto* block = dynamic_cast<const AstBlock*>(node);
  if (block)
    s.end = Find(s, "{");
  else if (T(s.end - 1) == ";")
    --s.end;
  if (!s.size()) return;
  auto it = ids.find(tokens[s.begin].begin);
  if (it != ids.end()) {
    Id id = it->second;
    items[id].head = s;
    if (owner >= 0) items[owner].children.push_back(id);
    owner = id;
  } else if (owner >= 0) {
    items[owner].properties.push_back(s);
    if (auto* statement = dynamic_cast<const AstStatement*>(node))
      if (statement->Logic()) items[owner].logic = statement->Logic();
  }
  if (block)
    for (auto* child : block->body()) Index(child, owner, ids);
}

size_t Validator::Integer(Slice s, const Parameters& env) {
  where = s.begin;
  return EvaluateInteger(
      tokens, s.begin, s.end, [&](const std::string& name) -> int64_t {
        const auto& value = Lookup(env, name, s.begin);
        if (!value.integer || *value.integer > INT64_MAX)
          Fail(s.begin, "unsigned integer parameter required");
        return *value.integer;
      });
}
Range Validator::Bounds(Slice s, const Parameters& env) {
  if (!s.size() || T(s.begin) != "[") return {};
  size_t end = Find(s, "]"), colon = Find({s.begin, end}, ":");
  size_t left = Integer({s.begin + 1, colon}, env);
  return {left, colon < end ? Integer({colon + 1, end}, env) : left, true};
}
Value Validator::Atom(Slice s, const Parameters& env) {
  const auto& raw = T(s.begin);
  if (raw[0] == '"') return {0, {}, true};
  const size_t quote = raw.find('\'');
  if (s.size() > 1) return {0, Integer(s, env)};
  if (quote == std::string::npos) {
    if (raw[0] == '$') return Lookup(env, raw.substr(1), s.begin);
    return {0, LiteralInteger(raw, 'd')};
  }
  Value result;
  if (quote) {
    if (std::isspace(static_cast<unsigned char>(raw[quote - 1])) ||
        raw[quote - 1] == '/')
      Fail(s.begin, "number width must be adjacent to base");
    auto width = raw[0] == '$'
                     ? Lookup(env, raw.substr(1, quote - 1), s.begin).integer
                     : LiteralInteger(raw.substr(0, quote), 'd');
    if (!width || !*width || *width > INT64_MAX)
      Fail(s.begin, "positive integer width required");
    result.width = *width;
  }
  char base = std::tolower(static_cast<unsigned char>(raw[quote + 1]));
  std::string digits;
  for (size_t i = quote + 2; i < raw.size(); ++i) {
    if (raw.compare(i, 2, "/*") == 0)
      i = raw.find("*/", i + 2) + 1;
    else if (raw.compare(i, 2, "//") == 0)
      i = raw.find('\n', i);
    else if (!std::isspace(static_cast<unsigned char>(raw[i])))
      digits += raw[i];
  }
  if (result.width && !FitsWidth(digits, base, result.width))
    Fail(s.begin, "number truncates significant bits");
  result.integer = LiteralInteger(digits, base);
  result.unknown = digits.find_first_of("xX") != std::string::npos;
  return result;
}

Value Validator::Constant(Slice s, const Parameters& env, Width target) {
  Value result;
  size_t unsized = 0;
  for (size_t i = s.begin; i < s.end;) {
    auto end = Find({i, s.end}, ",");
    bool invert = T(i) == "~";
    Value part = Atom({i + invert, end}, env);
    if (invert) {
      if (!part.width) Fail(i, "cannot invert unsized value");
      if (part.integer && part.width <= 64)
        *part.integer = ~*part.integer & (UINT64_MAX >> (64 - part.width));
      else
        part.integer.reset();
    }
    if (i == s.begin)
      result = part;
    else {
      if (result.string != part.string) Fail(i, "mixed strings and numbers");
      if (part.width > SIZE_MAX - result.width) Fail(i, "width overflow");
      result.width += part.width;
      result.unknown |= part.unknown;
      if (result.integer && part.integer && part.width < 64 &&
          result.width <= 64)
        *result.integer = (*result.integer << part.width) | *part.integer;
      else
        result.integer.reset();
    }
    if (!part.width && !part.string) ++unsized;
    i = end + 1;
  }
  if (target) {
    if (result.string) Fail(s.begin, "numeric value required");
    if (unsized && (unsized > 1 || result.width >= *target))
      Fail(s.begin, "no width for unsized element");
    if (!unsized && result.width != *target)
      Fail(s.begin, "value width does not match target");
    if (unsized && result.integer && *target < 64 &&
        (*result.integer >> *target))
      Fail(s.begin, "number truncates significant bits");
    result.width = *target;
  } else if (unsized && Find(s, ",") < s.end)
    Fail(s.begin, "unsized concatenation requires a target width");
  return result;
}

Parameters Validator::Resolve(Id m, const Parameters& overrides) {
  Parameters result = overrides;
  Graph graph;
  for (const auto& [name, id] : parameters[m]) {
    graph.Add(id);
    if (overrides.count(name)) continue;
    Slice s = items[id].head;
    for (size_t i = s.begin + 3; i < s.end; ++i)
      if (T(i)[0] == '$') {
        auto ref = T(i).substr(1, T(i).find('\'') - 1);
        auto it = parameters[m].find(ref);
        if (it == parameters[m].end()) Fail(i, "undefined parameter $" + ref);
        graph.Link(it->second, id);
      }
  }
  for (const auto& component : graph.Components()) {
    Id id = component.front();
    if (result.count(decl[id].name)) continue;
    Slice s = items[id].head;
    result[decl[id].name] = Constant({s.begin + 3, s.end}, result);
  }
  return result;
}

void Validator::Values(Id m) {
  auto& env = params[m];
  env = Resolve(m, {});
  for (Id id : items[m].children) {
    const auto& d = decl[id];
    Slice h = items[id].head;
    ranges[id] = Bounds({h.begin + 2, h.end}, env);
    if (d.kind == "Enum") {
      Width width;
      for (Id member : items[id].children) {
        Slice s = items[member].head;
        auto v = Constant({s.begin + 2, s.end}, env);
        if (v.string) Fail(s.begin, "numeric Enum value required");
        if (v.width && width && v.width != *width)
          Fail(s.begin, "Enum member widths must match");
        if (v.width) width = v.width;
        members[id][decl[member].name] = v;
      }
    }
  }
  for (Id id : items[m].children) {
    for (Slice s : items[id].properties) {
      if (T(s.begin) == "Source" && Port(decl[id].kind)) {
        size_t start = s.begin + 1;
        if (T(start) == "~") ++start;
        if (std::isdigit(static_cast<unsigned char>(T(start)[0])) &&
            Find(s, ",") < s.end) {
          bool numeric = true;
          for (size_t i = start; i < s.end; ++i)
            if (std::isalpha(static_cast<unsigned char>(T(i)[0])))
              numeric = false;
          if (numeric) Constant({s.begin + 1, s.end}, env, ranges[id].width());
        }
      }
    }
  }
}

bool Input(const std::string& k) {
  return Port(k) && k != "DataOutPort" && k != "ScanOutPort" &&
         k.compare(0, 2, "To") != 0;
}
void Validator::Module(Id m) {
  auto& scope = scopes[m];
  auto& ports = scope.ports;
  scope.objects = items[m].children;
  for (Id i : items[m].children)
    if (decl[i].kind == "OneHotDataGroup")
      scope.objects.insert(scope.objects.end(), items[i].children.begin(),
                           items[i].children.end());
  for (Id i : scope.objects) {
    const auto& d = decl[i];
    const auto& k = d.kind;
    auto at = items[i].head.begin;
    if (k == "Instance" || k == "ScanInterface") {
      if (scope.instances.count(d.name) || scope.interfaces.count(d.name))
        Fail(at, "duplicate instance or interface " + d.name);
      (k == "Instance" ? scope.instances : scope.interfaces)[d.name] = i;
    } else if (k == "AccessLink")
      scope.link = true;
    else if (!Parameter(k) && k != "Enum") {
      auto& group = scope.signals[d.name];
      if (!group.empty()) {
        auto first = group.front();
        if (!Port(k) || !Port(decl[first].kind) ||
            Input(k) != Input(decl[first].kind) || !ranges[first].indexed ||
            !ranges[i].indexed)
          Fail(at, "duplicate signal " + d.name);
      }
      group.push_back(i);
      if (Port(k)) ports[k].push_back(i);
    }
  }
  for (auto& [name, group] : scope.signals) {
    if (group.size() < 2) continue;
    std::sort(group.begin(), group.end(),
              [&](Id a, Id b) { return ranges[a].low() < ranges[b].low(); });
    int direction = 0;
    size_t next = ranges[group.front()].low();
    for (Id i : group) {
      auto r = ranges[i];
      if (next != r.low())
        Fail(items[i].head.begin,
             "split port indices must be contiguous and disjoint");
      next = r.high() + 1;
      if (r.width() == 1) continue;
      int sign = r.left < r.right ? 1 : -1;
      if (direction && direction != sign)
        Fail(items[i].head.begin, "inconsistent port direction");
      direction = sign;
    }
  }
  if (ports.empty() && !scope.link)
    Fail(items[m].head.begin, "Module requires a port or AccessLink");
  auto require = [&](std::string kind, std::string mate) {
    if (!ports[kind].empty() && ports[mate].empty())
      Fail(items[ports[kind][0]].head.begin, kind + " requires " + mate);
  };
  require("ScanInPort", "ScanOutPort");
  require("ScanOutPort", "ScanInPort");
  require("ToTCKPort", "TCKPort");
  require("ToTMSPort", "TMSPort");
  if (!ports["ToIRSelectPort"].empty()) {
    auto at = items[ports["ToIRSelectPort"][0]].head.begin;
    if (ports["TMSPort"].size() != 1)
      Fail(at, "ToIRSelectPort requires exactly one TMSPort");
    if (ports["TRSTPort"].size() > 1)
      Fail(at, "ToIRSelectPort permits at most one TRSTPort");
  }
  for (std::string k : {"WriteEnPort", "ReadEnPort"})
    if (ports[k].size() > 1)
      Fail(items[ports[k][1]].head.begin, "duplicate " + k);
  for (std::string k : {"TMSPort", "ResetPort", "TRSTPort"})
    if (ports[k].size() > 1)
      for (Id id : ports["To" + k])
        if (!Property(id, "Source").size())
          Fail(items[id].head.begin,
               "explicit Source required with multiple " + k + " declarations");
}

void Validator::Run() {
  std::map<size_t, Id> ids;
  for (Id i = 0; i < decl.size(); ++i) {
    auto& d = decl[i];
    ids[d.range.begin] = i;
    if (d.kind == "Module")
      modules[{d.name_space, d.name}] = i;
    else if (Parameter(d.kind))
      parameters[d.module][d.name] = i;
    else if (d.kind == "Enum")
      enums[d.module][d.name] = i;
  }
  for (auto* node : doc.driver().unit().top_level()) Index(node, -1, ids);
  for (auto [key, m] : modules) {
    Values(m);
    for (Id id : items[m].children) {
      if (decl[id].kind == "OneHotDataGroup")
        for (Id child : items[id].children) {
          auto h = items[child].head;
          ranges[child] = Bounds({h.begin + 2, h.end}, params[m]);
        }
    }
  }
  for (const auto& entry : modules) Module(entry.second);
  for (Id i = 0; i < items.size(); ++i) {
    Id m = decl[i].kind == "Module" ? i : decl[i].module;
    if (!params.count(m) || decl[i].kind == "AccessLink") continue;
    for (auto s : items[i].properties) {
      if (T(s.begin) == "Attribute" && s.size() > 3 && T(s.begin + 2) == "=")
        Constant({s.begin + 3, s.end}, params[m]);
      for (size_t j = s.begin; j < s.end; ++j)
        if (T(j) == "[") {
          Bounds({j, s.end}, params[m]);
          j = Find({j, s.end}, "]");
        }
    }
  }
}
}  // namespace
bool ValidateIcl(const ParsedDocument& document, IclDriver& driver) {
  Validator validator(document);
  try {
    validator.Run();
  } catch (const std::runtime_error& error) {
    driver.SetParseDiagnostic(validator.Span(), error.what());
    return false;
  }
  return true;
}
}  // namespace icl
