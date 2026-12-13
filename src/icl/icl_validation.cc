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
  uint64_t bits = 0, mask = 0;
};
uint64_t Mask(size_t width) {
  return width >= 64 || !width ? UINT64_MAX : (uint64_t{1} << width) - 1;
}
bool Conflict(const Value& a, const Value& b) {
  auto known = [](const Value& v) {
    return v.integer ? Mask(v.width) : v.mask;
  };
  return ((a.integer.value_or(a.bits) ^ b.integer.value_or(b.bits)) & known(a) &
          known(b)) != 0;
}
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
  void Aliases(Id m);
  std::set<Id> restricted;
  std::map<Id, std::vector<std::pair<Id, size_t>>> alias_uses;
  void Interface(Id m, Id id);
  void Groups(Id m);
  void Link(Id m, Id id);
  void Primitives(Id m);
  void Logic(Id m, Id id);
  void Mux(Id m, Id id);
  std::map<Id, Value> resets;
  struct Reference;
  void Source(const Reference& ref, size_t at, const std::string& role);
  void Ports(Id m);
  Id Enum(Id id, size_t at);
  Value Choice(Id id, Slice s);
  struct Binding {
    Id module;
    Parameters env;
  };
  std::map<Id, Binding> bindings;
  struct Reference {
    Id id;
    Range range;
    bool hierarchical;
  };
  void Hierarchy();
  void Connect(Id m, Id id);
  Range Extent(Id m, const std::string& name, const Parameters* env);
  std::optional<Reference> ResolveSignal(Id m, Slice s, bool alias = false);
  Width Signals(Id m, Slice s, Width target, const std::string& role);
  struct Scope {
    std::map<std::string, std::vector<Id>> signals, ports;
    std::map<std::string, Id> instances, interfaces;
    std::vector<Id> objects;
    bool link = false, tap = false;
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
  if (result.unknown) {
    size_t step = base == 'b' ? 1 : 4;
    result.mask = digits[0] == 'x' || digits[0] == 'X' ? 0 : UINT64_MAX;
    for (char digit : digits) {
      if (digit == '_') continue;
      result.bits <<= step;
      result.mask <<= step;
      if (digit != 'x' && digit != 'X') {
        result.mask |= Mask(step);
        result.bits |= *LiteralInteger(std::string(1, digit), base);
      }
    }
    result.mask &= Mask(result.width);
  }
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
      part.bits ^= part.mask;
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
    } else if (k == "AccessLink") {
      scope.link = true;
      scope.tap |=
          T(at + 3) == "STD_1149_1_2001" || T(at + 3) == "STD_1149_1_2013";
    } else if (!Parameter(k) && k != "Enum") {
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

Range Validator::Extent(Id m, const std::string& name, const Parameters* env) {
  const auto& ids = scopes.at(m).signals.at(name);
  auto get = [&](Id i) {
    Slice h = items[i].head;
    return env ? Bounds({h.begin + 2, h.end}, *env) : ranges[i];
  };
  auto r = get(ids.front());
  if (ids.size() == 1) return r;
  auto last = get(ids.back());
  return {r.low(), last.high(), true};
}

std::optional<Validator::Reference> Validator::ResolveSignal(Id m, Slice s,
                                                             bool alias) {
  size_t i = s.begin;
  const Parameters* env = nullptr;
  Id owner = m;
  while (i + 1 < s.end && T(i + 1) == ".") {
    const auto& instances = scopes[owner].instances;
    auto it = instances.find(T(i));
    if (it == instances.end()) Fail(i, "undefined instance " + T(i));
    auto b = bindings.find(it->second);
    if (b == bindings.end()) return {};
    owner = b->second.module;
    env = b->second.env.empty() ? nullptr : &b->second.env;
    i += 2;
  }
  bool child = i != s.begin;
  auto& signals = scopes[owner].signals;
  auto it = signals.find(T(i));
  if (it == signals.end())
    Fail(i, (child ? "unknown child port " : "undefined signal ") + T(i));
  Id id = it->second.front();
  if (child && !alias && !Port(decl[id].kind)) Fail(i, "expected a child port");
  Range r = Extent(owner, T(i), env);
  auto sub = Bounds({i + 1, s.end}, params[m]);
  if (sub.indexed) {
    if (!r.indexed || sub.low() < r.low() || sub.high() > r.high())
      Fail(i, "signal index outside declared range");
    r = sub;
  }
  return Reference{id, r, child};
}

bool Name(const std::string& s) {
  return std::isalpha(static_cast<unsigned char>(s[0]));
}
Width Validator::Signals(Id m, Slice s, Width target, const std::string& role) {
  size_t total = 0;
  std::optional<Slice> unsized;
  bool deferred = false;
  for (size_t i = s.begin; i < s.end;) {
    size_t end = Find({i, s.end}, ",");
    size_t start = i;
    while (start < end && T(start) == "~") ++start;
    size_t width = 0;
    if (Name(T(start))) {
      auto ref = ResolveSignal(m, {start, end}, role == "Alias");
      if (!ref)
        deferred = true;
      else {
        width = ref->range.width();
        Source(*ref, start, role);
      }
    } else {
      auto v = Atom({start, end}, params[m]);
      if (role == "ScanInSource") Fail(start, "invalid ScanInSource literal");
      if (v.string) Fail(start, "numeric signal required");
      width = v.width;
      if (!width) {
        if (start > i) Fail(i, "cannot invert unsized number");
        if (unsized) Fail(i, "multiple unsized elements");
        unsized = Slice{start, end};
      }
    }
    if (width > SIZE_MAX - total) Fail(start, "signal width overflow");
    total += width;
    i = end + 1;
  }
  if (target && total > *target) Fail(s.begin, role + " width exceeds target");
  if (deferred) return {};
  if (unsized) {
    if (!target) return {};
    if (total >= *target) Fail(unsized->begin, "no width for unsized element");
    Constant(*unsized, params[m], *target - total);
    return target;
  }
  if (target && total != *target)
    Fail(s.begin, role + " width does not match target");
  return total;
}

void Validator::Connect(Id m, Id id) {
  const auto binding = bindings.find(id);
  bool known = binding != bindings.end();
  std::map<std::string, std::vector<Range>> connected;
  for (auto s : items[id].properties) {
    if (T(s.begin) != "InputPort") continue;
    const auto& name = T(s.begin + 1);
    size_t eq = Find(s, "=");
    auto r = Bounds({s.begin + 2, eq}, params[m]);
    Width width;
    std::string role = "InputPort";
    if (known) {
      auto& b = binding->second;
      auto& child = scopes.at(b.module);
      auto it = child.signals.find(name);
      if (it == child.signals.end() || !Input(decl[it->second.front()].kind))
        Fail(s.begin + 1, "unknown InputPort " + name);
      auto whole = Extent(b.module, name, b.env.empty() ? nullptr : &b.env);
      if (!r.indexed)
        r = whole;
      else if (!whole.indexed || r.low() < whole.low() ||
               r.high() > whole.high())
        Fail(s.begin, "InputPort index outside declared range");
      width = r.width();
      role += " " + decl[it->second.front()].kind;
    } else if (r.indexed)
      width = r.width();
    connected[name].push_back(r);
    Signals(m, {eq + 1, s.end}, width, role);
  }
  for (auto& [name, list] : connected) {
    std::sort(list.begin(), list.end(),
              [](Range a, Range b) { return a.low() < b.low(); });
    for (size_t i = 1; i < list.size(); ++i)
      if (!list[i].indexed || !list[i - 1].indexed ||
          list[i].low() <= list[i - 1].high())
        Fail(items[id].head.begin, "overlapping InputPort " + name);
  }
  if (!known) return;
  auto& b = binding->second;
  auto& child = scopes[b.module];
  for (std::string kind : {"DataInPort", "ScanInPort"}) {
    if (kind == "DataInPort" && Property(id, "AddressValue").size()) continue;
    std::set<std::string> checked;
    for (Id port : child.ports[kind]) {
      const auto& name = decl[port].name;
      if (!checked.insert(name).second) continue;
      size_t count = 0;
      for (auto r : connected[name]) count += r.width();
      if (count !=
          Extent(b.module, name, b.env.empty() ? nullptr : &b.env).width())
        Fail(items[id].head.begin, "missing InputPort connection for " + name);
    }
  }
}

void Validator::Hierarchy() {
  Graph graph;
  for (auto& [m, scope] : scopes) {
    graph.Add(m);
    for (const auto& [name, id] : scope.instances) {
      const auto& d = decl[id];
      if (d.parent != static_cast<int>(m) &&
          !Property(id, "AddressValue").size())
        Fail(items[id].head.begin, "nested Instance requires AddressValue");
      auto found = modules.find({d.target_namespace, d.target_name});
      if (found == modules.end()) continue;
      Id child = found->second;
      if (scopes[child].link &&
          (scopes[child].ports.empty() || scopes[child].tap))
        Fail(items[id].head.begin,
             "AccessLink is only allowed in a top module");
      graph.Link(m, child);
      Parameters overrides;
      for (Slice s : items[id].properties)
        if (T(s.begin) == "Parameter") {
          const auto& key = T(s.begin + 1);
          auto it = parameters[child].find(key);
          if (it == parameters[child].end() ||
              decl[it->second].kind != "Parameter")
            Fail(s.begin, "unknown or local parameter " + key);
          auto v = Constant({s.begin + 3, s.end}, params[m]);
          auto original = params[child].at(key);
          if (v.string != original.string ||
              bool(v.width) != bool(original.width))
            Fail(s.begin, "parameter override type mismatch");
          overrides[key] = v;
        }
      bindings[id] = {
          child, overrides.empty() ? Parameters{} : Resolve(child, overrides)};
    }
  }
  for (auto& c : graph.Components())
    if (c.size() > 1 || graph.parents[c[0]].count(c[0]))
      Fail(items[c[0]].head.begin, "recursive module instantiation");
  for (auto& [m, scope] : scopes) {
    for (auto& [name, id] : scope.instances) Connect(m, id);
  }
}

Id Validator::Enum(Id id, size_t at) {
  auto& table = enums[decl[id].module];
  auto it = table.find(decl[id].ref_enum);
  if (it == table.end())
    Fail(at, "missing or unknown RefEnum for " + decl[id].name);
  return it->second;
}
Value Validator::Choice(Id id, Slice s) {
  if (!Name(T(s.begin)))
    return Constant(s, params[decl[id].module], ranges[id].width());
  auto& values = members[Enum(id, s.begin)];
  auto it = values.find(T(s.begin));
  if (it == values.end()) Fail(s.begin, "unknown RefEnum member " + T(s.begin));
  return it->second;
}

// Clause 6.3.12 permits the data alternative for concatenated sources,
// whereas ScanInSource uses the narrower scan_signal production.
void Validator::Source(const Reference& ref, size_t at,
                       const std::string& role) {
  const auto& kind = decl[ref.id].kind;
  bool child = ref.hierarchical;
  if (role == "Alias" || role == "InputPort") return;
  if (kind == "Alias" && !child) {
    alias_uses[decl[ref.id].module].emplace_back(ref.id, at);
    return;
  }
  bool scan = child ? kind == "ScanOutPort"
                    : (kind == "ScanInPort" || kind == "ScanMux" ||
                       kind == "OneHotScanGroup" || kind == "ScanRegister");
  bool data = child ? (kind == "DataOutPort" || kind == "ToSelectPort")
                    : (kind == "DataInPort" || kind == "SelectPort" ||
                       kind == "DataRegister" || kind == "ScanRegister" ||
                       kind == "LogicSignal" || kind == "DataMux" ||
                       kind == "OneHotDataGroup");
  std::string type = role;
  if (role.compare(0, 10, "InputPort ") == 0) type = role.substr(10);
  if (type == "ScanOutPort" || type == "ScanInPort" || type == "ScanInSource" ||
      type == "ScanMux" || type == "OneHotScanGroup") {
    if (kind == "ScanRegister" &&
        (type == "ScanInSource" || type == "ScanOutPort") &&
        (ref.range.width() != 1 || ref.range.right != ranges[ref.id].right))
      Fail(at, role + " requires the rightmost ScanRegister bit");
    if (scan) return;
    if (type == "ScanInSource") Fail(at, "invalid ScanInSource signal");
  }
  if (type == "DifferentialInvOf") {
    if (kind == "ClockPort" || kind == "ToClockPort") return;
    Fail(at, "invalid differential clock source");
  }
  if (data) return;
  if (type == "ClockMux" || type == "ToClockPort" || type == "ClockPort") {
    if ((child ? (kind == "ToClockPort" || kind == "ToTCKPort")
               : (kind == "ClockPort" || kind == "TCKPort" ||
                  kind == "ClockMux")) &&
        !Property(ref.id, "DifferentialInvOf").size())
      return;
  }
  for (std::string control : {"TMSPort", "TCKPort", "TRSTPort", "ResetPort",
                              "CaptureEnPort", "UpdateEnPort", "ShiftEnPort"}) {
    if ((type == control || type == "To" + control || type == "DataMux") &&
        kind == (child ? "To" + control : control))
      return;
  }
  if (child && kind == "ToTRSTPort" &&
      (type == "ResetPort" || type == "ToResetPort"))
    return;
  Fail(at, "invalid " + kind + " source for " + role);
}
void Validator::Ports(Id m) {
  for (Id id : scopes[m].objects) {
    const auto& k = decl[id].kind;
    size_t width = ranges[id].width();
    if (!decl[id].ref_enum.empty()) {
      auto at = Property(id, "RefEnum").begin;
      for (auto& member : members[Enum(id, at)])
        if (member.second.width && member.second.width != width)
          Fail(at, "RefEnum width does not match " + k);
    }
    if (!Port(k) && k != "ScanRegister") continue;
    for (Slice s : items[id].properties) {
      const auto& key = T(s.begin);
      Slice rhs{s.begin + 1, s.end};
      if (key == "Source") {
        Signals(m, rhs, width, k);
        if (k == "ToShiftEnPort" && width == 1 && !Name(T(rhs.begin)) &&
            Find(rhs, ",") == rhs.end) {
          auto value = Constant(rhs, params[m], 1);
          if (value.integer == 1) Fail(s.begin, "ToShiftEnPort tied high");
        }
      } else if (key == "Enable" || key == "ScanInSource")
        Signals(m, rhs, 1, key);
      else if (key == "DifferentialInvOf")
        Signals(m, rhs, width, key);
      else if (key == "DefaultLoadValue" && k == "DataInPort")
        Choice(id, rhs);
    }
  }
}

void Validator::Logic(Id m, Id id) {
  if (ranges[id].width() != 1)
    Fail(items[id].head.begin, "LogicSignal width must be one");
  using Expr = const LogicExpression*;
  struct Type {
    Width width;
    bool unsized = false;
    bool unknown = false;
  };
  std::map<Expr, Type> types;
  std::vector<std::pair<Expr, bool>> stack{{items[id].logic, false}};
  while (!stack.empty()) {
    auto [expr, done] = stack.back();
    stack.pop_back();
    if (!expr) continue;
    const auto& op = expr->operation;
    bool comparison = op == "==" || op == "!=";
    bool choice = comparison && expr->right->operation == "reference";
    if (!done) {
      stack.emplace_back(expr, true);
      if (!choice) stack.emplace_back(expr->right, false);
      stack.emplace_back(expr->left, false);
      continue;
    }
    Slice s = Tokens(expr->span);
    auto& result = types[expr];
    if (!expr->left) {
      if (op == "reference") {
        auto ref = ResolveSignal(m, s);
        if (ref) {
          Source(*ref, s.begin, "LogicSignal");
          result.width = ref->range.width();
        }
      } else {
        auto v = Atom(s, params[m]);
        if (v.string) Fail(s.begin, "numeric logic operand required");
        result = {v.width, !v.width, v.unknown};
      }
      continue;
    }
    Type left = types[expr->left], right = types[expr->right];
    if (choice) {
      auto owner = Tokens(expr->left->span);
      if (expr->left->operation != "reference" || Find(owner, "[") != owner.end)
        Fail(s.begin, "RefEnum requires a single unranged signal");
      auto ref = ResolveSignal(m, owner);
      if (ref) Choice(ref->id, Tokens(expr->right->span));
      result.width = 1;
    } else if (op == ",") {
      if (left.unsized && right.unsized)
        Fail(s.begin, "multiple unsized logic operands");
      if (left.width && right.width) {
        if (*right.width > SIZE_MAX - *left.width)
          Fail(s.begin, "logic width overflow");
        result.width = *left.width + *right.width;
      }
      result.unsized = left.unsized || right.unsized;
    } else if (op == "&&" || op == "||" || op == "!") {
      if ((left.width && *left.width > 1) || (right.width && *right.width > 1))
        Fail(s.begin, "Boolean operand width must be one");
      result.width = 1;
    } else if (!expr->right) {
      if (op == "~") {
        if (left.unsized) Fail(s.begin, "unsized logic inversion");
        result = left;
      } else
        result.width = 1;
    } else {
      if (left.width && right.width) {
        if (left.unsized && right.unsized)
          Fail(s.begin, "cannot infer unsized operand widths");
        if (left.unsized    ? *left.width >= *right.width
            : right.unsized ? *right.width >= *left.width
                            : *left.width != *right.width)
          Fail(s.begin, "logic operand width mismatch");
      }
      result.width =
          comparison ? Width(1) : (left.unsized ? right.width : left.width);
    }
    result.unknown = left.unknown || (!comparison && right.unknown);
  }
  if (items[id].logic && types[items[id].logic].unknown)
    Fail(items[id].head.begin, "unknown logic digits outside comparison");
}

void Validator::Mux(Id m, Id id) {
  Slice h = items[id].head;
  auto selector = Find({h.begin + 2, h.end}, "SelectedBy");
  auto width = Signals(m, {selector + 1, h.end}, {}, "selector");
  for (auto s : items[id].properties) {
    size_t colon = Find(s, ":");
    for (size_t start = s.begin; start < colon;) {
      size_t last = Find({start, colon}, "|");
      try {
        Constant({start, last}, params[m], width);
      } catch (const std::runtime_error& error) {
        Fail(start, "mux code " + std::string(error.what()));
      }
      start = last + 1;
    }
    Signals(m, {colon + 1, s.end}, ranges[id].width(), decl[id].kind);
  }
}
void Validator::Primitives(Id m) {
  for (Id id : scopes[m].objects) {
    auto& k = decl[id].kind;
    if (k == "LogicSignal") Logic(m, id);
    if (k == "ClockMux" || k == "DataMux" || k == "ScanMux") Mux(m, id);
    if (k != "ScanRegister" && k != "DataRegister") continue;
    auto at = items[id].head.begin;
    if (k == "ScanRegister" && !Property(id, "ScanInSource").size())
      Fail(at, "ScanRegister requires ScanInSource");
    if (k == "DataRegister" && decl[id].parent != static_cast<int>(m) &&
        !Property(id, "AddressValue").size())
      Fail(at, "nested DataRegister requires AddressValue");
    std::optional<Value> load;
    for (auto s : items[id].properties) {
      const auto& name = T(s.begin);
      Slice rhs{s.begin + 1, s.end};
      if (name == "ResetValue") {
        if (scopes[m].ports["ResetPort"].size() > 1)
          Fail(s.begin, "ambiguous ResetPort for " + k);
        resets[id] = Choice(id, rhs);
      } else if (name == "DefaultLoadValue")
        load = Choice(id, rhs);
      else if (name == "WriteEnSource")
        Signals(m, rhs, 1, name);
      else if (name == "WriteDataSource" || name == "CaptureSource" ||
               name == "ReadDataSource") {
        if (name == "CaptureSource" && rhs.size() == 1 &&
            !decl[id].ref_enum.empty() &&
            members[Enum(id, s.begin)].count(T(rhs.begin)))
          continue;
        Signals(m, rhs, ranges[id].width(), name);
      }
    }
    if (load && resets.count(id) && Conflict(*load, resets[id]))
      Fail(Property(id, "DefaultLoadValue").begin,
           "DefaultLoadValue conflicts with ResetValue");
  }
}

void Validator::Interface(Id m, Id id) {
  auto& scope = scopes[m];
  std::map<std::string, size_t> count;
  std::map<std::string, std::map<size_t, size_t>> used;
  auto at = items[id].head.begin;
  const bool chains = !items[id].children.empty();
  auto collect = [&](Id group) {
    size_t in = 0, out = 0;
    for (Slice s : items[group].properties) {
      if (T(s.begin) != "Port") continue;
      auto ref = ResolveSignal(m, {s.begin + 1, s.end});
      if (!ref) continue;
      auto k = decl[ref->id].kind;
      auto& bits = used[decl[ref->id].name];
      auto next = bits.upper_bound(ref->range.high());
      if (next != bits.begin() && std::prev(next)->second >= ref->range.low())
        Fail(s.begin, "duplicate chain or interface port");
      bits[ref->range.low()] = ref->range.high();
      bool scan = k == "ScanInPort" || k == "ScanOutPort";
      if (group != id && !scan) Fail(s.begin, "chain requires scan ports");
      if (chains && group == id && scan)
        Fail(s.begin, "scan port outside chain");
      if (!Port(k)) Fail(s.begin, "invalid ScanInterface port");
      if (k == "ScanInPort") ++in;
      if (k == "ScanOutPort") ++out;
      ++count[k];
    }
    if (group != id && (in != 1 || out != 1))
      Fail(items[group].head.begin, "chain requires one scan input and output");
  };
  collect(id);
  for (Id chain : items[id].children) collect(chain);
  auto in = count["ScanInPort"], out = count["ScanOutPort"];
  bool host =
      count["ToTMSPort"] || count["ToSelectPort"] || count["ToShiftEnPort"];
  bool tap = count["ToTMSPort"] || count["TMSPort"];
  if (!tap && !host && !count["SelectPort"] && !count["ShiftEnPort"] &&
      scope.ports["ShiftEnPort"].size() != 1 &&
      scope.ports["ToShiftEnPort"].size() == 1)
    host = true;
  std::string prefix = host ? "To" : "";
  if (host ? (chains || in > 1 || out > 1 || (!in && !out))
           : (!in || in != out || (in > 1 && !chains)))
    Fail(at, "invalid ScanInterface chain pairing");
  if (!tap && !count[prefix + "SelectPort"] && !count[prefix + "ShiftEnPort"] &&
      scope.ports[prefix + "ShiftEnPort"].size() != 1)
    Fail(at, "ScanInterface requires shift or select control");
  for (const auto& [k, n] : count) {
    if (!n || k == "ScanInPort" || k == "ScanOutPort") continue;
    if (!tap && k == prefix + "SelectPort") continue;
    if (n == 1 &&
        (k == prefix + "TCKPort" ||
         (tap ? (k == prefix + "TMSPort" || k == prefix + "TRSTPort")
              : (k == prefix + "ShiftEnPort" || k == prefix + "UpdateEnPort" ||
                 k == prefix + "CaptureEnPort" || k == prefix + "ResetPort"))))
      continue;
    Fail(at, "invalid ScanInterface control " + k);
  }
}

void Validator::Link(Id m, Id id) {
  bool interfaces = false;
  for (auto s : items[id].properties) {
    if (T(s.begin) == "BSDLEntity" && s.size() > 1) continue;
    if ((T(s.begin) == "ScanInterface" || T(s.begin) == "ActiveSignals") &&
        s.end < tokens.size() && T(s.end) == "{") {
      interfaces = T(s.begin) == "ScanInterface";
      continue;
    }
    if (!interfaces || s.end == tokens.size() || T(s.end) != ";") continue;
    const auto& instances = scopes[m].instances;
    auto it = instances.find(T(s.begin));
    if (it == instances.end())
      Fail(s.begin, "unknown AccessLink interface instance");
    auto b = bindings.find(it->second);
    if (b == bindings.end()) continue;
    auto& table = scopes[b->second.module].interfaces;
    if (s.size() == 1) {
      if (table.size() > 1) Fail(s.begin, "ambiguous AccessLink interface");
    } else {
      auto f = table.find(T(s.end - 1));
      if (f == table.end() || items[f->second].children.size() > 1)
        Fail(s.begin, "invalid AccessLink interface or chain count");
    }
  }
}
void Validator::Groups(Id m) {
  for (Id id : scopes[m].objects) {
    auto& k = decl[id].kind;
    if (k == "ScanInterface") Interface(m, id);
    if (k == "AccessLink") Link(m, id);
    bool scan = k == "OneHotScanGroup";
    if (!scan && k != "OneHotDataGroup") continue;
    size_t width = ranges[id].width();
    for (Id child : items[id].children) {
      if (decl[child].kind == "DataRegister" && ranges[child].width() > width)
        Fail(items[child].head.begin, "register exceeds group width");
      if (bindings.count(child)) {
        auto& b = bindings.at(child);
        size_t remaining = width;
        for (Id port : scopes[b.module].ports["DataOutPort"]) {
          auto h = items[port].head;
          auto w = b.env.empty() ? ranges[port].width()
                                 : Bounds({h.begin + 2, h.end}, b.env).width();
          if (w > remaining)
            Fail(items[child].head.begin, "logical output exceeds group width");
          remaining -= w;
        }
      }
    }
    for (auto s : items[id].properties) {
      if (T(s.begin) != "Port") continue;
      size_t total = 0;
      bool deferred = false;
      for (size_t i = s.begin + 1; i < s.end;) {
        size_t end = Find({i, s.end}, ",");
        auto start = i + (T(i) == "~");
        if (!Name(T(start))) Fail(start, "expected enabled group port");
        auto ref = ResolveSignal(m, {start, end});
        i = end + 1;
        if (!ref) {
          deferred = true;
          continue;
        }
        size_t w = ref->range.width();
        if (w > width - total) Fail(start, "port exceeds group width");
        total += w;
      }
      if (scan && !deferred && total != width)
        Fail(s.begin, "scan group width mismatch");
      for (size_t i = s.begin + 1; i < s.end;) {
        auto end = Find({i, s.end}, ",");
        auto start = i + (T(i) == "~");
        auto ref = ResolveSignal(m, {start, end});
        i = end + 1;
        if (!ref || decl[ref->id].kind == k) continue;
        if (decl[ref->id].kind != (scan ? "ScanOutPort" : "DataOutPort"))
          Fail(start, "group requires enabled output port");
        if (Property(ref->id, "Enable").size()) continue;
        if (!scan && ref->hierarchical &&
            Property(scopes[m].instances.at(T(start)), "AddressValue").size())
          continue;
        auto source = Property(ref->id, "Source");
        if (!source.size() || Find(source, ".") == source.end)
          Fail(start, "group port lacks Enable");
      }
    }
  }
}

void Validator::Aliases(Id m) {
  Graph graph;
  std::map<std::pair<std::string, Id>, std::map<size_t, bool>> assigned;
  for (Id id : scopes[m].objects) {
    if (decl[id].kind != "Alias") continue;
    graph.Add(id);
    Slice h = items[id].head;
    Slice rhs{Find(h, "=") + 1, h.end};
    auto width = ranges[id].width();
    Signals(m, rhs, width, "Alias");
    std::optional<Value> end_state;
    for (auto s : items[id].properties)
      if (T(s.begin) == "iApplyEndState") {
        auto value = Constant({s.begin + 1, s.end}, params[m], width);
        if (value.unknown) Fail(s.begin, "unknown iApplyEndState value");
        if (end_state && Conflict(value, *end_state))
          Fail(s.begin, "conflicting iApplyEndState values");
        end_state = value;
      }
    size_t remaining = width;
    for (size_t i = rhs.begin; i < rhs.end;) {
      size_t end = Find({i, rhs.end}, ",");
      bool invert = T(i) == "~";
      size_t start = i + invert;
      i = end + 1;
      size_t leaf = start;
      std::string path;
      while (leaf + 1 < end && T(leaf + 1) == ".") {
        path += T(leaf) + ".";
        leaf += 2;
      }
      if (leaf > start) restricted.insert(id);
      auto ref = ResolveSignal(m, {start, end}, true);
      if (!ref) {
        end_state.reset();
        continue;
      }
      Id target = ref->id;
      const auto& k = decl[target].kind;
      if (k == "Alias" && !ref->hierarchical)
        graph.Link(target, id);
      else if (k != "DataInPort" && k != "DataOutPort" && k != "ScanRegister" &&
               k != "DataRegister" && k != "Alias")
        Fail(start, "invalid alias target " + k);
      auto r = ref->range;
      remaining -= r.width();
      if (!end_state) continue;
      if ((k == "ScanRegister" || k == "DataRegister") && !resets.count(target))
        Fail(start, "alias end state requires register reset");
      if (k == "DataOutPort" && Property(target, "Enable").size())
        Fail(start, "enabled DataOutPort cannot have an alias end state");
      if (!end_state->integer || remaining >= 64) continue;
      auto& bits = assigned[{path, target}];
      for (size_t j = 0; j < r.width() && j < 64 - remaining; ++j) {
        bool bit = ((*end_state->integer >> (remaining + j)) & 1) != invert;
        size_t index = r.left < r.right ? r.right - j : r.right + j;
        auto [it, inserted] = bits.emplace(index, bit);
        if (!inserted && it->second != bit)
          Fail(start, "conflicting alias end states");
        if (resets.count(target)) {
          auto full = ranges[target];
          auto pos =
              full.left < full.right ? full.right - index : index - full.right;
          const auto& reset = resets.at(target);
          if (pos < 64 && (reset.integer || ((reset.mask >> pos) & 1)) &&
              ((reset.integer.value_or(reset.bits) >> pos) & 1) != bit)
            Fail(start, "alias end state conflicts with register reset");
        }
      }
    }
  }
  for (auto& component : graph.Components()) {
    auto id = component.front();
    if (component.size() > 1 || graph.parents[id].count(id))
      Fail(items[id].head.begin, "alias cycle");
    for (Id parent : graph.parents[id])
      if (restricted.count(parent)) restricted.insert(id);
  }
  for (auto [id, at] : alias_uses[m])
    if (restricted.count(id))
      Fail(at, "hierarchical alias may only be referenced by another alias");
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
  Hierarchy();
  for (const auto& entry : modules) Ports(entry.second);
  for (const auto& entry : modules) Primitives(entry.second);
  for (const auto& entry : modules) Groups(entry.second);
  for (const auto& entry : modules) Aliases(entry.second);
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
