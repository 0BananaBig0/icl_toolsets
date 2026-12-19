// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "icl/icl_validation.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>

#include "icl/icl_integer.h"
#include "icl/icl_semantics.h"
#include "utility/strong_components.h"

namespace icl {
namespace {
using Id = size_t;
using Width = std::optional<size_t>;
using Number = std::optional<__uint128_t>;
constexpr size_t kMagnitudeBits = std::numeric_limits<__uint128_t>::digits;
struct Slice {
  size_t begin = 0, end = 0;
  size_t Size() const { return end - begin; }
};
struct Range {
  size_t left = 0, right = 0;
  bool indexed = false;
  size_t Low() const { return std::min(left, right); }
  size_t High() const { return std::max(left, right); }
  size_t Width() const { return High() - Low() + 1; }
  size_t At(size_t offset) const {
    return left < right ? left + offset : left - offset;
  }
};
// A view starts at the least significant bit of the requested slice.
// Reversing a slice or inverting a parameter never copies its contents.
struct BitView {
  static constexpr Id kZero = 0, kX = 1;
  Id node = kZero;
  size_t pos = 0;
  bool invert = false, reverse = false;
  size_t period = 1;

  BitView Skip(size_t count) const {
    auto v = *this;
    // A view may repeat a much shorter underlying bit pattern.
    if (period > 1) {
      auto offset = count % period;
      if (reverse && offset) offset = period - offset;
      v.pos = offset >= period - pos ? offset - (period - pos) : pos + offset;
    }
    return v;
  }
  bool operator<(const BitView& other) const {
    return std::tie(node, pos, invert, reverse) <
           std::tie(other.node, other.pos, other.invert, other.reverse);
  }
};

// Keep just enough information to recognize a callback identifier after
// concatenation. Repeated references can describe exponentially long text.
enum class Spelling { kEmpty, kIdentifier, kSuffix, kInvalid };

struct Value {
  size_t width = 0;  // Zero denotes an unsized number.
  Number integer;
  bool string = false;
  bool unknown = false;
  // Unsized literals that do not fit in integer, including X digits,
  // need their spelling when they acquire a target width later.
  size_t literal = SIZE_MAX;
  BitView pattern{};
  // Either polarity of a wide constant may have a small magnitude.
  Number complement = {};
  Spelling spelling = Spelling::kEmpty;
};
__uint128_t Mask(size_t width) {
  return width >= kMagnitudeBits ? ~__uint128_t{0}
                                 : (__uint128_t{1} << width) - 1;
}

Number Concatenate(Number prefix, Number suffix, size_t suffix_width) {
  if (prefix && !*prefix) return suffix;
  if (!prefix || !suffix || suffix_width >= kMagnitudeBits ||
      *prefix > (~__uint128_t{0} >> suffix_width)) {
    return {};
  }
  return (*prefix << suffix_width) | *suffix;
}

// Compare known patterns lexicographically from the low end. Either
// ordering proves a conflict, even when other bits are unknown.
enum class Comparison {
  kEqual,
  kUnknown,
  kLess,
  kGreater,
  kConflict,
  kIncomplete
};

// Store runs of identical literal bits and share concatenated parameters.
// A large size constant adds at most one padding run. Indices into nodes_
// keep both comparison and destruction iterative even on deep chains.
class BitPatterns {
 public:
  struct Part {
    size_t end;
    BitView bits;
    bool operator<(const Part& other) const {
      return std::tie(end, bits) < std::tie(other.end, other.bits);
    }
  };
  // Each part is a whole number of periods. Keep adjacent repetitions
  // together even within a larger concatenation.
  static void Append(std::vector<Part>& parts, size_t end, BitView bits) {
    if (!parts.empty() && parts.back().bits.node == bits.node &&
        parts.back().bits.invert == bits.invert) {
      parts.back().end = end;
    } else {
      parts.push_back({end, bits});
    }
  }
  BitView Join(std::vector<Part> parts) {
    if (parts.size() == 1) return parts.front().bits;
    const size_t width = parts.back().end;
    // Re-evaluating a local parameter in another instance must give
    // identical concatenations the same identity in the binding cache.
    auto [it, added] = patterns_.try_emplace(std::move(parts), nodes_.size());
    if (added) nodes_.push_back(&it->first);
    return {it->second, 0, false, false, width};
  }

  void Literal(Value& value, const std::string& digits, char base) {
    const size_t width = value.width;
    auto& integer = value.integer;
    std::vector<Part> parts;
    size_t pos = 0;
    auto append = [&](size_t count, BitView bits) {
      if (pos == width) return;
      pos += std::min(count, width - pos);
      Append(parts, pos, bits);
    };
    auto binary = [&](__uint128_t value, size_t count) {
      for (size_t i = 0; i < count && pos < width; ++i) {
        append(1, {BitView::kZero, 0, (value & 1) != 0});
        value >>= 1;
      }
    };
    if (integer) {
      binary(*integer, BitLength(*integer));
    } else if (base == 'd') {
      for (auto word : LiteralWords(digits, base)) binary(word, 32);
    } else {
      const size_t step = base == 'b' ? 1 : 4;
      for (auto it = digits.rbegin(); it != digits.rend() && pos < width;
           ++it) {
        if (*it == '_') continue;
        if (*it == 'x' || *it == 'X') {
          append(step, {BitView::kX});
        } else {
          binary(*LiteralInteger(std::string(1, *it), base), step);
        }
      }
    }
    const bool pad_x = !integer && !digits.empty() &&
                       (digits.front() == 'x' || digits.front() == 'X');
    append(width - pos, {pad_x ? BitView::kX : BitView::kZero});
    if (!value.unknown) {
      // Literal parts are single-bit runs. Sizing may have removed every X.
      // Derive either missing magnitude before the runs are shared by joins.
      auto magnitude = [&](bool invert) -> Number {
        __uint128_t bits = 0;
        size_t start = 0;
        for (const auto& part : parts) {
          if (part.bits.invert != invert) {
            if (part.end > kMagnitudeBits) return {};
            bits |= Mask(part.end) ^ Mask(start);
          }
          start = part.end;
        }
        return bits;
      };
      if (!integer) integer = magnitude(false);
      if (!integer) {
        value.complement = magnitude(true);
      } else if (width <= kMagnitudeBits) {
        value.complement = ~*integer & Mask(width);
      }
    }
    value.pattern = Join(std::move(parts));
  }

  bool Known(BitView bits, size_t width) const {
    return Compare(bits, bits, width) == Comparison::kEqual;
  }

  // Add two known, zero-extended addresses from low to high. Within a
  // pair of constant runs the carry stabilizes after the first bit.
  std::optional<BitView> Add(Part a, Part b, size_t width, size_t& budget,
                             bool& overflow) {
    std::vector<Part> sum;
    size_t pos = 0;
    bool carry = false;
    const auto end = std::max({width, a.end, b.end});
    while (pos < end) {
      size_t count = end - pos;
      auto run = [&](Part part) {
        if (pos >= part.end) return false;
        count = std::min(count, part.end - pos);
        auto bits = part.bits.Skip(pos);
        while (bits.node > BitView::kX && budget) {
          --budget;
          bits = Child(bits, count);
        }
        return bits.invert;
      };
      const bool x = run(a), y = run(b);
      if (!budget) return {};
      --budget;
      auto emit = [&](size_t n, bool bit) {
        if (pos < width) {
          Append(sum, std::min(width, pos + n), {BitView::kZero, 0, bit});
        }
        pos += n;
        if (pos > width && bit) overflow = true;
      };
      emit(1, x ^ y ^ carry);
      if (x == y) carry = x;
      if (count > 1) emit(count - 1, x ^ y ^ carry);
    }
    overflow |= carry;
    return Join(std::move(sum));
  }

  Comparison Compare(BitView a, BitView b, size_t width,
                     bool order_unknown = false, size_t* load_budget = nullptr,
                     size_t* mux_budget = nullptr) const {
    if (order_unknown && !(a < b) && !(b < a)) return Comparison::kEqual;
    using Pair = std::tuple<BitView, BitView, size_t>;
    std::vector<Pair> pending{{a, b, width}};
    std::set<Pair> seen;
    auto result = Comparison::kEqual;
    while (!pending.empty()) {
      // A long parameter may appear in every mux code. Charge even
      // ordinary slices, independently of periodic load projections.
      if (mux_budget) {
        if (!*mux_budget) return Comparison::kIncomplete;
        --*mux_budget;
      }
      auto [left, right, count] = pending.back();
      pending.pop_back();
      // Shared parameter slices are equal in a total order. In a load
      // comparison even identical slices still have to report X bits.
      if (order_unknown && !(left < right) && !(right < left)) continue;
      if (count > left.period && count > right.period) {
        const auto common = std::gcd(left.period, right.period);
        if (order_unknown) {
          // Fine–Wilf bounds exact equality by p + q - gcd(p, q).
          // It does not apply when X can match either binary digit.
          count = right.period +
                  std::min(count - right.period, left.period - common);
        } else {
          const auto cycles = left.period / common;
          bool complete = cycles <= count / right.period;
          if (complete) count = cycles * right.period;
          // In a full joint cycle a bit meets every bit of the other
          // word with the same index modulo gcd(p, q). For shorter
          // slices, disjoint sets still prove there is no conflict.
          if (load_budget && common < std::min(left.period, right.period)) {
            if (!*load_budget) return Comparison::kIncomplete;
            --*load_budget;
            Runs l, r;
            if (Project(left, common, l, *load_budget) &&
                Project(right, common, r, *load_budget)) {
              if (!Intersect(l.zeros, r.ones) && !Intersect(l.ones, r.zeros)) {
                result = Comparison::kUnknown;
                continue;
              }
              if (complete) return Comparison::kConflict;
            }
          }
        }
      }
      if (!order_unknown &&
          (left.node == BitView::kX || right.node == BitView::kX)) {
        result = Comparison::kUnknown;
      } else if (left.node <= BitView::kX && right.node <= BitView::kX) {
        // A cache key needs a total order, including X. End states still
        // treat X as unconstrained, even when it occurs on both sides.
        int l = left.node == BitView::kX ? 2 : left.invert;
        int r = right.node == BitView::kX ? 2 : right.invert;
        if (l != r) return l > r ? Comparison::kGreater : Comparison::kLess;
      } else if (seen.emplace(left, right, count).second) {
        // Split at either operand's next boundary. Repeated parameter
        // subexpressions need only one comparison per pair of slices.
        size_t n = count;
        // Expose long blocks before splitting a shorter repeating operand.
        auto l = left.period >= right.period ? Child(left, n) : left;
        auto r = right.period >= left.period ? Child(right, n) : right;
        if (n < count) {
          pending.emplace_back(left.Skip(n), right.Skip(n), count - n);
        }
        pending.emplace_back(l, r, n);
      }
    }
    return result;
  }

 private:
  using Intervals = std::vector<std::pair<size_t, size_t>>;
  struct Runs {
    Intervals zeros, ones;
  };
  static bool Intersect(Intervals& a, Intervals& b) {
    if (a.empty() || b.empty()) return false;
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    auto i = a.begin(), j = b.begin();
    while (i != a.end() && j != b.end()) {
      if (i->second <= j->first) {
        ++i;
      } else if (j->second <= i->first) {
        ++j;
      } else {
        return true;
      }
    }
    return false;
  }

  // Load and reset values run from low to high. Account for a slice
  // starting inside the first period without copying or rotating it.
  bool Project(BitView bits, size_t step, Runs& runs, size_t& budget) const {
    using Phase = std::pair<BitView, size_t>;
    std::vector<Phase> pending{{bits, (step - bits.pos % step) % step}};
    std::set<Phase> seen;
    while (!pending.empty()) {
      auto [word, offset] = pending.back();
      pending.pop_back();
      size_t start = 0;
      for (const auto& part : *nodes_[word.node]) {
        if (!budget) return false;
        --budget;
        auto child = part.bits;
        child.invert ^= word.invert;
        const auto length = part.end - start;
        auto pos = (offset + start % step) % step;
        start = part.end;
        if (child.node == BitView::kX) continue;
        if (child.node == BitView::kZero) {
          auto& intervals = child.invert ? runs.ones : runs.zeros;
          auto end = pos + std::min(length, step);
          intervals.emplace_back(pos, std::min(end, step));
          if (end > step) intervals.emplace_back(0, end - step);
          continue;
        }
        // Stop at the first repeated phase. For a short word inside
        // a very large stride, keep the original compressed comparison.
        auto phases = std::min(length / child.period,
                               step / std::gcd(step, child.period));
        if (phases > 64 || phases > budget) return false;
        budget -= phases;
        for (size_t i = 0; i < phases; ++i) {
          if (seen.emplace(child, pos).second) pending.emplace_back(child, pos);
          pos = (pos + child.period % step) % step;
        }
      }
    }
    return true;
  }

  // Map keys have stable addresses for the lifetime of the validator.
  std::map<std::vector<Part>, Id> patterns_;
  std::vector<const std::vector<Part>*> nodes_{nullptr, nullptr};
  BitView Child(BitView v, size_t& count) const {
    if (v.node <= BitView::kX) return v;
    const auto& parts = *nodes_[v.node];
    auto it =
        std::upper_bound(parts.begin(), parts.end(), v.pos,
                         [](size_t pos, const Part& p) { return pos < p.end; });
    const auto start = it == parts.begin() ? 0 : std::prev(it)->end;
    const auto offset = v.pos - start;
    count = std::min(count, v.reverse ? offset + 1 : it->end - v.pos);
    auto child = it->bits.Skip(offset);
    child.invert ^= v.invert;
    child.reverse = v.reverse;
    return child;
  }
};
using Parameters = std::map<std::string, Value>;
// Keep the first instance separate so InputPort p inside u and a reference
// to u.p have the same key, without building a dotted name for each use.
using PortPath = std::pair<std::string_view, std::string_view>;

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
      : doc_(document),
        tokens_(doc_.driver().unit().tokens()),
        decl_(doc_.declarations()),
        items_(decl_.size()),
        ranges_(decl_.size()) {}
  bool Run(IclDriver& driver);
  SourceSpan Span() const {
    const auto& starts = doc_.line_starts();
    const auto& token = tokens_[where_];
    auto point = [&](size_t offset) {
      auto line = std::upper_bound(starts.begin(), starts.end(), offset) -
                  starts.begin();
      return std::pair<int, int>(line, 1 + offset - starts[line - 1]);
    };
    auto a = point(token.begin), b = point(token.end);
    return {a.first, b.first, a.second, b.second};
  }

 private:
  const ParsedDocument& doc_;
  const std::vector<SourceToken>& tokens_;
  const std::vector<Declaration>& decl_;
  std::vector<Item> items_;
  std::vector<Range> ranges_;
  std::map<std::pair<std::string, std::string>, Id> modules_;
  std::map<Id, Parameters> params_;
  std::map<Id, std::map<std::string, Id>> parameters_, enums_;
  struct Member {
    Value value;
    Slice literal;
  };
  std::map<Id, std::map<std::string, Member>> members_;
  size_t where_ = 0;
  BitPatterns patterns_;
  std::map<std::string, Id> unsized_literals_;
  std::map<Id, size_t> required_bits_;
  size_t RequiredBits(const Value& value);
  size_t load_budget_ = std::max<size_t>(65536, 4 * doc_.source().size());
  std::optional<size_t> incomplete_load_;

  [[noreturn]] void Fail(size_t at, const std::string& message) {
    where_ = at;
    throw std::runtime_error(message);
  }
  const std::string& T(size_t i) const { return tokens_[i].text; }
  size_t Find(Slice s, const std::string& token) const {
    while (s.begin < s.end && T(s.begin) != token) ++s.begin;
    return s.begin;
  }
  PortPath SignalPath(size_t start, size_t end) const {
    // ResolveSignal has verified that the path is contiguous. Keep all
    // instance names, including descendants of an external alias target.
    auto last = Find({start, end}, "[") - 1;
    auto begin = tokens_[start + 2].begin;
    return {T(start), std::string_view(doc_.source())
                          .substr(begin, tokens_[last].end - begin)};
  }
  Slice Tokens(SourceSpan span) const {
    auto index = [&](size_t byte) {
      return static_cast<size_t>(
          std::lower_bound(
              tokens_.begin(), tokens_.end(), byte,
              [](const SourceToken& t, size_t x) { return t.begin < x; }) -
          tokens_.begin());
    };
    const auto r = doc_.Range(span);
    return {index(r.begin), index(r.end)};
  }
  void Index(const AstNode* node, int owner, const std::map<size_t, Id>& ids);
  const Value& Lookup(const Parameters& env, const std::string& name,
                      size_t at) {
    auto it = env.find(name);
    if (it == env.end()) Fail(at, "undefined parameter $" + name);
    return it->second;
  }
  __uint128_t Integer(Slice s, const Parameters& env);
  Range Bounds(Slice s, const Parameters& env);
  Value Atom(Slice s, const Parameters& env);
  Value Constant(Slice s, const Parameters& env, Width target = {},
                 bool defer_unsized = false, size_t* minimum = nullptr);
  Parameters Resolve(Id module, const Parameters& overrides);
  void Values(Id m);
  struct Binding;
  // Each term adds an unknown nonnegative number of bits to base. Whole
  // ports share a term within a binding. Unsized numbers grow independently.
  struct WidthSum {
    size_t base = 1;
    std::vector<Id> terms;
    void Append(WidthSum&& other) {
      base += other.base;
      if (terms.size() < other.terms.size()) terms.swap(other.terms);
      terms.insert(terms.end(), other.terms.begin(), other.terms.end());
    }
  };
  struct WidthExtent {
    size_t low = SIZE_MAX, high = 0;
    size_t fixed = 0;
    size_t Extra() const { return low == SIZE_MAX ? 0 : high - low; }
  };
  using WidthKey = std::tuple<Id, const Binding*, PortPath>;
  std::map<WidthKey, Id> width_ids_;
  std::map<WidthKey, std::pair<WidthKey, size_t>> nested_widths_;
  std::vector<WidthExtent> extents_;
  void External(WidthSum& sum, Id m, const Binding* local, PortPath path,
                Range range);
  using ExternalKey =
      std::tuple<std::string_view, std::string_view, std::string_view>;
  std::map<ExternalKey, bool> external_inputs_, external_interfaces_;
  void ExternalMember(Id instance, size_t at, bool interface);
  std::map<ExternalKey, std::pair<bool, bool>> external_types_;
  struct PortEvent {
    size_t bit, at;
    unsigned allowed;
    int delta;
  };
  std::map<Id, std::vector<PortEvent>> port_events_;
  void ExternalUse(Id m, const Binding* local, PortPath path, Range range,
                   size_t at, const std::string& role);
  void CheckExternalUses();
  void AllowGrowth(WidthSum& sum) {
    sum.terms.push_back(extents_.size());
    extents_.emplace_back();
  }
  struct WidthCheck {
    size_t at;
    __int128_t remaining;
    using Factors = std::map<Id, int64_t>;
    Factors factors;
    size_t negatives = 0;
    bool Mixed() const { return negatives && negatives < factors.size(); }
    bool Forced() const {
      // A one-sided sum of nonnegative increments can only be zero
      // when every increment is zero.
      return factors.size() == 1 ||
             (!factors.empty() && !remaining && !Mixed());
    }
  };
  std::vector<WidthCheck> width_checks_;
  void EqualWidth(const WidthSum& left, const WidthSum& right, size_t at);
  std::vector<size_t> ReduceWidths();
  void CheckWidths();
  void Aliases(Id m, const Binding* local = nullptr);
  struct AliasPart {
    Id target;
    Range range;
    bool invert;
    size_t at;
    std::vector<Id> instances;
  };
  struct AliasData {
    std::map<Id, std::map<size_t, AliasPart>> parts;
    std::map<Id, Value> states;
    std::vector<Id> write_sources;
    template <typename Visit>
    void EachPart(Id alias, size_t pos, size_t width, Visit visit) const {
      auto found = this->parts.find(alias);
      if (found == this->parts.end()) return;
      const auto& parts = found->second;
      auto it = parts.upper_bound(pos);
      if (it != parts.begin()) --it;
      for (; it != parts.end() && it->first < pos + width; ++it) {
        const auto& part = it->second;
        const size_t begin = std::max(pos, it->first);
        const size_t end =
            std::min(pos + width, it->first + part.range.Width());
        if (begin >= end) continue;
        visit(part, begin - it->first, end - begin, begin - pos);
      }
    }
  };
  using AliasScope = std::pair<Id, const Binding*>;
  std::map<AliasScope, AliasData> aliases_;
  enum class AliasRole { kAddress, kScanIn, kScanOut, kWrite, kDataBus, kData };
  struct AliasUse {
    Id id;
    Range bits;
    size_t at;
    AliasRole role;
    size_t writer = SIZE_MAX;
  };
  static constexpr auto kWriteError =
      "WriteDataSource requires data inputs or a single register";
  void WriteSource(Id& origin, Id part, size_t at);
  std::map<AliasScope, std::vector<AliasUse>> alias_slices_;
  void EndStates();
  std::set<Id> restricted_;
  std::set<Id> deep_aliases_;
  std::map<Id, std::vector<std::pair<Id, size_t>>> alias_uses_;
  struct InterfaceInputs {
    std::vector<std::pair<Id, Range>> selects, scans;
    bool scan_output = false;
  };
  std::map<std::pair<const Binding*, Id>, InterfaceInputs> interface_inputs_;
  // A present but empty set denotes the sole implicit scan interface.
  std::map<Id, std::set<Id>> linked_interfaces_;
  std::map<Id, std::map<std::string, Range>> active_signals_;
  std::optional<size_t> missing_client_load_;
  const InterfaceInputs& Interface(Id m, Id id, const Binding* local = nullptr);
  struct Output {
    Id port;
    const Binding* binding;
    Range bits;
  };
  struct Driver {
    Output source;
    size_t shift, block;
  };
  // Key the slices by their exclusive end offset from the output's left bit.
  using Drivers = std::map<size_t, Driver>;
  std::map<std::pair<Id, const Binding*>, Drivers> output_sources_;
  // A repeated port between two literals must cover the entire selection
  // if it cannot lie before the first literal or after the second.
  struct LiteralGap {
    size_t latest_left, start, width, spare, before, after;
    bool Blocks(size_t low, size_t end) const {
      if (end <= latest_left || end - low <= width) return false;
      size_t extra = end - low - width;
      // Enlarging this occurrence also consumes bits on either side.
      return extra > spare / (before + 1 + after) ||
             start + extra * before > low ||
             start + width + spare - extra * after < end;
    }
  };
  // Key by the earliest end of the right literal.
  std::map<const Drivers*, std::map<size_t, LiteralGap>> literal_gaps_;
  struct GroupOutput {
    Output output;
    size_t at, latest_start, earliest_end;
  };
  std::vector<GroupOutput> group_outputs_;
  std::vector<Id> module_order_;
  struct MovingDrivers {
    struct Span {
      size_t begin, end;
    };
    size_t shift = 0;
    std::vector<Span> disabled;
    std::vector<size_t> gaps;
    void Index(const Drivers& drivers);
    bool Blocks(size_t low, size_t end) const;
  };
  bool moving_outputs_ = false;
  void NormalizeDrivers(Drivers& drivers);
  void CheckEnables();
  void Groups(Id m, const Binding* local = nullptr);
  void Link(Id m, Id id);
  // Key by instance and declaration. A local source has no instance.
  using AddressSource = std::pair<Id, Id>;
  struct Route {
    Range selected;
    Id target;
    Range driven;
  };
  struct Contribution {
    Range bits;
    size_t guaranteed = bits.Width();
  };
  struct Addresses {
    struct Address {
      BitView bits;
      Id code;
    };
    size_t width = 0;
    std::set<Id> separate_address;
    std::map<Id, size_t> data_offsets;
    std::vector<Range> data_required;
    std::map<Id, std::vector<std::pair<Id, Range>>> explicit_data;
    std::map<AddressSource, std::vector<Route>> routes;
    std::map<Id, std::vector<std::pair<Id, Contribution>>> outputs;
    std::map<Id, Address> registers;
  };
  std::map<AliasScope, Addresses> addresses_;
  void Addressable(Id m, const Binding* local);
  size_t address_budget_ = std::max<size_t>(65536, 4 * tokens_.size());
  std::optional<size_t> incomplete_address_;
  bool AddressBudget(Id group) {
    if (address_budget_) {
      --address_budget_;
      return true;
    }
    if (!incomplete_address_) incomplete_address_ = items_[group].head.begin;
    return false;
  }
  // Evaluate only one-bit paths that can prove a tied-high shift output.
  // Input values belong to individual instances, not parameter bindings.
  using Bit = std::optional<bool>;
  using Bits = std::map<Id, Bit>;
  using ShiftInputs = std::tuple<Id, const Binding*, Bits>;
  std::set<ShiftInputs> shift_inputs_;
  std::vector<const ShiftInputs*> next_shifts_;
  void CheckShifts(Id m, const Binding* local, bool expand, Bits inputs = {});
  struct SelectedArm {
    size_t index;
    Slice source;
  };
  std::map<AliasScope, SelectedArm> selected_arms_;
  size_t constant_budget_ = std::max<size_t>(65536, 4 * tokens_.size());
  void Primitives(Id m, const Binding* local = nullptr);
  void Logic(Id m, Id id, const Binding* local);
  void Mux(Id m, Id id, const Binding* local);
  std::map<const Binding*, std::map<Id, Value>> resets_;
  struct Selection {
    Id reg, receiver;
    Range bits, destination;
    size_t at, offset;
    const Binding *binding, *destination_binding;
  };
  std::vector<Selection> selections_;
  // Per signal, index interface intervals by their high endpoint.
  std::map<std::pair<const Binding*, Id>, std::map<size_t, size_t>>
      interface_selects_;
  Id SignalGroup(Id id) const {
    const auto& port = decl_[id];
    return scopes_.at(port.module).signals.at(port.name).front();
  }
  void CheckSelections();
  struct Reference;
  // Offsets are measured from the mux's rightmost bit. Each event marks a
  // change in an input arm or in the set of output consumers.
  struct MuxInput {
    size_t end = 0;
    std::string control;
    std::optional<BitView> literal;
  };
  struct MuxChange {
    MuxInput inputs[2];
    std::map<std::string, int> outputs;
  };
  using MuxUses = std::map<size_t, MuxChange>;
  std::map<std::pair<Id, const Binding*>, MuxUses> mux_uses_;
  void CheckMux(Id id, const Binding* local, const MuxUses& uses);
  void Source(const Reference& ref, size_t at, const std::string& role,
              const Binding* local, Id receiver = SIZE_MAX);
  std::string SourcePart(Id id, bool child, size_t at, const std::string& role,
                         const Binding* local, Range bits, Id receiver);
  void Ports(Id m, const Binding* local = nullptr);
  void CheckEnums(Id m, const Binding* local);
  std::map<size_t, std::vector<Slice>> callback_args_;
  void Callback(Id id, Slice s, const Parameters& env);
  Id Enum(Id id, size_t at);
  const Member& EnumMember(Id id, Slice s);
  Value Choice(Id id, Slice s, const Binding* local = nullptr);
  struct SplitPort {
    Range range;
    std::map<size_t, Id> by_high;
  };
  struct Binding {
    Id module;
    Parameters env;
    std::map<std::string, SplitPort> split;
  };
  // The values of a module's overrides determine its local checks. Physical
  // instance paths remain distinct for connections and alias assignments.
  struct OverrideKey {
    Id parameter;
    Value value;
    const BitPatterns* patterns;
    auto Key() const {
      return std::tie(parameter, value.width, value.integer, value.literal,
                      value.spelling);
    }
    bool operator<(const OverrideKey& other) const {
      if (Key() != other.Key()) return Key() < other.Key();
      if (value.integer || !value.width) return false;
      return patterns->Compare(value.pattern, other.value.pattern, value.width,
                               true) == Comparison::kLess;
    }
  };
  std::map<std::pair<Id, std::vector<OverrideKey>>, Binding> variants_;
  std::map<Id, const Binding*> bindings_;
  std::map<std::pair<const Binding*, Id>, const Binding*> nested_;
  std::vector<const Binding*> pending_;
  // Limit extra work when distinct values multiply down both arms of a
  // hierarchy. Count the tokens of each additional module specialization.
  size_t nested_budget_ = std::max<size_t>(1'000'000, 4 * tokens_.size());
  std::optional<Id> incomplete_;
  const Binding* ChildBinding(Id id, const Binding* parent);
  struct Reference {
    Id id;
    Range range;
    bool hierarchical;
    // Each additional declaration starts at the next higher index.
    std::vector<std::pair<Id, size_t>> additional;
    const Binding* binding = nullptr;
    template <typename Visit>
    void Parts(Visit visit) const {
      auto current = id;
      auto low = range.Low();
      for (auto [part, start] : additional) {
        visit(current, Range{low, start - 1, true});
        current = part;
        low = start;
      }
      visit(current, Range{low, range.High(), range.indexed});
    }
  };
  void Hierarchy();
  void Connect(Id m, Id id, const Binding* local = nullptr);
  void Coalesce(std::vector<Range>& list, Id id = SIZE_MAX,
                const std::string& name = {});
  const Binding* Bind(Id id, Id child, const Parameters& parent, bool nested);
  Range BoundRange(Id id, const Binding* binding);
  SplitPort Split(const std::vector<Id>& group, const Parameters* env);
  Range Extent(Id m, const std::string& name, const Binding* binding);
  std::optional<Reference> ResolveSignal(Id m, Slice s, bool alias,
                                         const Binding* local,
                                         Range* external_range = nullptr);
  struct SignalLayout {
    Width width;
    size_t minimum;
    std::set<size_t> increments;
    WidthSum sum = {};
    struct Gap {
      size_t at, growth, shift;
    };
    std::vector<Gap> gaps = {};
    bool parent_address = true;
    // Move to the earliest possible offset and return its uncertainty.
    size_t Locate(size_t at, size_t& offset) const {
      auto it =
          std::lower_bound(gaps.begin(), gaps.end(), at,
                           [](const Gap& g, size_t pos) { return g.at < pos; });
      if (it == gaps.begin()) return 0;
      const auto& gap = *std::prev(it);
      offset += gap.growth;
      return gap.shift;
    }
  };
  SignalLayout Signals(Id m, Slice s, Width target, const std::string& role,
                       const Binding* local = nullptr, Id receiver = SIZE_MAX,
                       Range destination = {}, const SplitPort* split = nullptr,
                       const Binding* destination_binding = nullptr,
                       const std::vector<Range>* broadcast = nullptr,
                       bool addressed = false, size_t arm = 0);
  static constexpr auto kDataBusError =
      "addressable data input used outside addressable objects";
  void CheckDataBus(Id m, const Reference& ref, size_t at,
                    const Binding* local);
  struct Scope {
    std::map<PortPath, Id> whole_sources;
    std::map<std::string, std::vector<Id>> signals, ports;
    std::map<std::string, Id> instances, interfaces, links;
    std::vector<Id> objects;
    std::vector<Drivers*> outputs;
    std::map<std::string, SplitPort> split;
    size_t tokens = 0;
    bool top_only = false, addressed = false, black_box = true;
    bool has_shift_output = false, ambiguous_reset = false;
  };
  std::map<Id, Scope> scopes_;
  Slice Property(Id id, const std::string& name) const {
    for (Slice s : items_[id].properties) {
      if (T(s.begin) == name) return s;
    }
    return {};
  }
  void Module(Id m);
};

void Validator::Index(const AstNode* node, int owner,
                      const std::map<size_t, Id>& ids) {
  if (!node || dynamic_cast<const AstComment*>(node)) return;
  Slice s = Tokens(node->span());
  if (!s.Size()) return;
  const size_t token_count = s.Size();
  const auto* block = dynamic_cast<const AstBlock*>(node);
  if (block) {
    s.end = Find(s, "{");
  } else if (T(s.end - 1) == ";") {
    --s.end;
  }
  if (!s.Size()) return;
  auto it = ids.find(tokens_[s.begin].begin);
  if (it != ids.end()) {
    Id id = it->second;
    items_[id].head = s;
    if (decl_[id].kind == "Module") scopes_[id].tokens = token_count;
    if (owner >= 0) items_[owner].children.push_back(id);
    owner = id;
  } else if (owner >= 0) {
    items_[owner].properties.push_back(s);
    if (auto* statement = dynamic_cast<const AstStatement*>(node)) {
      if (statement->Logic()) items_[owner].logic = statement->Logic();
      if (auto* args = statement->Arguments()) {
        auto& slots = callback_args_[s.begin];
        for (auto span : *args) slots.push_back(Tokens(span));
      }
    }
  }
  if (block) {
    for (auto* child : block->body()) Index(child, owner, ids);
  }
}

__uint128_t Validator::Integer(Slice s, const Parameters& env) {
  where_ = s.begin;
  return EvaluateWideInteger(
      tokens_, s.begin, s.end, [&](const std::string& name) -> __uint128_t {
        const auto& parameter = Lookup(env, name, s.begin);
        if (parameter.string || parameter.unknown) {
          Fail(s.begin, "unsigned integer parameter required");
        }
        const auto& value = parameter.integer;
        if (!value) {
          Fail(s.begin,
               "unsigned integer parameter required within unsigned 128-bit "
               "limit");
        }
        return *value;
      });
}
Range Validator::Bounds(Slice s, const Parameters& env) {
  if (!s.Size() || T(s.begin) != "[") return {};
  size_t end = Find(s, "]"), colon = Find({s.begin, end}, ":");
  auto index = [&](Slice expression) -> size_t {
    const auto value = Integer(expression, env);
    if (value > INT64_MAX) {
      Fail(expression.begin, "ICL integer evaluation exceeds 64-bit limit");
    }
    return value;
  };
  size_t left = index({s.begin + 1, colon});
  return {left, colon < end ? index({colon + 1, end}) : left, true};
}
std::string Digits(const std::string& raw, size_t begin) {
  std::string digits;
  for (size_t i = begin; i < raw.size(); ++i) {
    if (raw.compare(i, 2, "/*") == 0) {
      i = raw.find("*/", i + 2) + 1;
    } else if (raw.compare(i, 2, "//") == 0) {
      i = raw.find('\n', i);
    } else if (!std::isspace(static_cast<unsigned char>(raw[i]))) {
      digits += raw[i];
    }
  }
  return digits;
}
Value Validator::Atom(Slice s, const Parameters& env) {
  const auto& raw = T(s.begin);
  if (raw[0] == '"') {
    Value value{0, {}, true};
    for (size_t i = 1; i + 1 < raw.size(); ++i) {
      if (raw[i] == '\\') ++i;
      unsigned char c = raw[i];
      if (!std::isalnum(c) && c != '_') {
        value.spelling = Spelling::kInvalid;
        break;
      }
      if (value.spelling == Spelling::kEmpty) {
        value.spelling =
            std::isalpha(c) ? Spelling::kIdentifier : Spelling::kSuffix;
      }
    }
    return value;
  }
  const size_t quote = raw.find('\'');
  if (s.Size() > 1) return {0, Integer(s, env)};
  if (quote == std::string::npos) {
    if (raw[0] == '$') return Lookup(env, raw.substr(1), s.begin);
  }
  Value result;
  if (quote != std::string::npos && quote) {
    if (std::isspace(static_cast<unsigned char>(raw[quote - 1])) ||
        raw[quote - 1] == '/') {
      Fail(s.begin, "number width must be adjacent to base");
    }
    auto width = raw[0] == '$'
                     ? Lookup(env, raw.substr(1, quote - 1), s.begin).integer
                     : WideLiteralInteger(raw.substr(0, quote), 'd');
    if (!width || !*width || *width > INT64_MAX) {
      Fail(s.begin, "positive integer width required");
    }
    result.width = *width;
  }
  char base = quote == std::string::npos
                  ? 'd'
                  : std::tolower(static_cast<unsigned char>(raw[quote + 1]));
  auto digits = quote == std::string::npos ? raw : Digits(raw, quote + 2);
  if (result.width && !FitsWidth(digits, base, result.width)) {
    Fail(s.begin, "number truncates significant bits");
  }
  result.integer = WideLiteralInteger(digits, base);
  if (!result.integer && !result.width) {
    std::string key(1, base);
    for (unsigned char c : digits) {
      if (c != '_') key += std::tolower(c);
    }
    result.literal =
        unsized_literals_.try_emplace(std::move(key), s.begin).first->second;
  }
  result.unknown = HasUnknown(digits, base, result.width);
  if (result.width) patterns_.Literal(result, digits, base);
  return result;
}

size_t Validator::RequiredBits(const Value& value) {
  if (value.integer) return std::max<size_t>(1, BitLength(*value.integer));
  auto [it, added] = required_bits_.try_emplace(value.literal);
  if (!added) return it->second;
  const auto& raw = T(value.literal);
  const bool based = raw.front() == '\'';
  const char base =
      based ? std::tolower(static_cast<unsigned char>(raw[1])) : 'd';
  it->second =
      std::max<size_t>(1, SignificantBits(based ? Digits(raw, 2) : raw, base));
  return it->second;
}

Value Validator::Constant(Slice s, const Parameters& env, Width target,
                          bool defer_unsized, size_t* minimum) {
  // Resolve the remainder before shifting any part. An unsized term can
  // occur at either end or between two explicitly sized operands.
  std::vector<Value> parts;
  size_t fixed = 0;
  std::optional<size_t> unsized;
  for (size_t i = s.begin; i < s.end;) {
    auto end = Find({i, s.end}, ",");
    bool invert = T(i) == "~";
    Value part = Atom({i + invert, end}, env);
    if (invert) {
      if (!part.width) Fail(i, "cannot invert unsized value");
      part.literal = SIZE_MAX;
      part.pattern.invert = !part.pattern.invert;
      std::swap(part.integer, part.complement);
    }
    if (!parts.empty() && parts.front().string != part.string) {
      Fail(i, "mixed strings and numbers");
    }
    if (!part.width && !part.string) {
      if (unsized) Fail(i, "multiple unsized elements");
      unsized = parts.size();
    }
    if (part.width > SIZE_MAX - fixed) Fail(i, "width overflow");
    fixed += part.width;
    parts.push_back(part);
    i = end + 1;
  }
  if (parts.empty()) Fail(s.begin, "empty constant");
  if (defer_unsized && unsized) {
    if (minimum) {
      auto bits = RequiredBits(parts[*unsized]);
      if (bits > SIZE_MAX - fixed) Fail(s.begin, "width overflow");
      *minimum = std::max(*minimum, fixed + bits);
    }
    return {};
  }
  if (target) {
    if (parts.front().string) Fail(s.begin, "numeric value required");
    if (unsized) {
      if (fixed >= *target) Fail(s.begin, "no width for unsized element");
      auto& part = parts[*unsized];
      part.width = *target - fixed;
      if (part.literal != SIZE_MAX) {
        const auto& raw = T(part.literal);
        const bool based = raw.front() == '\'';
        const char base =
            based ? std::tolower(static_cast<unsigned char>(raw[1])) : 'd';
        const auto digits = based ? Digits(raw, 2) : raw;
        if (!FitsWidth(digits, base, part.width)) {
          Fail(s.begin, "number truncates significant bits");
        }
        part.unknown = HasUnknown(digits, base, part.width);
        patterns_.Literal(part, digits, base);
      } else {
        if (part.integer && (*part.integer & ~Mask(part.width))) {
          Fail(s.begin, "number truncates significant bits");
        }
        patterns_.Literal(part, {}, 'd');
      }
    } else if (fixed != *target) {
      Fail(s.begin, "value width does not match target");
    }
  } else if (unsized && parts.size() > 1) {
    Fail(s.begin, "unsized concatenation requires a target width");
  }
  Value result = parts.front();
  if (parts.size() > 1 && !result.string) {
    std::vector<BitPatterns::Part> segments;
    size_t end = 0;
    for (auto it = parts.rbegin(); it != parts.rend(); ++it) {
      end += it->width;
      BitPatterns::Append(segments, end, it->pattern);
    }
    result.pattern = patterns_.Join(std::move(segments));
  }
  for (size_t i = 1; i < parts.size(); ++i) {
    const auto& part = parts[i];
    if (part.string) {
      if (result.spelling == Spelling::kEmpty ||
          part.spelling == Spelling::kInvalid) {
        result.spelling = part.spelling;
      }
      continue;
    }
    result.literal = SIZE_MAX;
    result.unknown |= part.unknown;
    result.width += part.width;
    // Complement distributes over concatenation. Carry both magnitudes
    // forward so an inversion never walks a shared parameter suffix.
    result.integer = Concatenate(result.integer, part.integer, part.width);
    result.complement =
        Concatenate(result.complement, part.complement, part.width);
  }
  return result;
}

Parameters Validator::Resolve(Id m, const Parameters& overrides) {
  Parameters result = overrides;
  Graph graph;
  for (const auto& [name, id] : parameters_[m]) {
    graph.Add(id);
    if (overrides.count(name)) continue;
    Slice s = items_[id].head;
    for (size_t i = s.begin + 3; i < s.end; ++i) {
      if (T(i)[0] == '$') {
        auto ref = T(i).substr(1, T(i).find('\'') - 1);
        auto it = parameters_[m].find(ref);
        if (it == parameters_[m].end()) Fail(i, "undefined parameter $" + ref);
        graph.Link(it->second, id);
      }
    }
  }
  for (const auto& component : graph.Components()) {
    Id id = component.front();
    if (result.count(decl_[id].name)) continue;
    Slice s = items_[id].head;
    result[decl_[id].name] = Constant({s.begin + 3, s.end}, result);
  }
  return result;
}

void Validator::Values(Id m) {
  auto& env = params_[m];
  env = Resolve(m, {});
  for (Id id : items_[m].children) {
    Slice h = items_[id].head;
    ranges_[id] = Bounds({h.begin + 2, h.end}, env);
  }
}

bool Input(const std::string& k) {
  return Port(k) && k != "DataOutPort" && k != "ScanOutPort" &&
         k.compare(0, 2, "To") != 0;
}
void Validator::Module(Id m) {
  auto& scope = scopes_[m];
  auto& ports = scope.ports;
  bool link = false;
  scope.objects = items_[m].children;
  for (Id i : items_[m].children) {
    if (decl_[i].kind == "OneHotDataGroup") {
      scope.objects.insert(scope.objects.end(), items_[i].children.begin(),
                           items_[i].children.end());
    }
  }
  for (Id i : scope.objects) {
    const auto& d = decl_[i];
    const auto& k = d.kind;
    auto at = items_[i].head.begin;
    // §6.4.5 allows port metadata on a black box. Explicit wiring or
    // internal components prevent us from inferring one here.
    if (scope.black_box && k != "ScanInterface" && k != "Alias" &&
        k != "Enum" && !Parameter(k)) {
      scope.black_box = Port(k) && !Property(i, "Source").Size();
    }
    if ((k == "DataRegister" || k == "Instance") &&
        Property(i, "AddressValue").Size()) {
      scope.addressed = true;
    }
    // Index the syntactic depth before resolving forward references.
    // Two dots in one path trigger 6.5.2(g), even for an unloaded child.
    if (k == "Alias") {
      for (size_t j = at; j + 2 < items_[i].head.end; ++j) {
        if (T(j) == "." && T(j + 2) == ".") {
          deep_aliases_.insert(i);
          break;
        }
      }
    }
    // A sole whole source has the width of its destination, even if
    // another concatenation uses it before this declaration.
    if (k == "Alias" || Port(k)) {
      auto rhs = k == "Alias" ? items_[i].head : Property(i, "Source");
      if (rhs.Size()) {
        rhs.begin = k == "Alias" ? Find(rhs, "=") + 1 : rhs.begin + 1;
        if (T(rhs.begin) == "~") ++rhs.begin;
        if (rhs.Size() == 3 && T(rhs.begin + 1) == ".") {
          scope.whole_sources.emplace(PortPath{T(rhs.begin), T(rhs.begin + 2)},
                                      i);
        }
      }
    }
    if (k == "Instance" || k == "ScanInterface") {
      if (scope.instances.count(d.name) || scope.interfaces.count(d.name)) {
        Fail(at, "duplicate instance or interface " + d.name);
      }
      (k == "Instance" ? scope.instances : scope.interfaces)[d.name] = i;
    } else if (k == "AccessLink") {
      link = true;
      if (T(at + 3) == "STD_1149_1_2001" || T(at + 3) == "STD_1149_1_2013") {
        scope.top_only = true;
        scope.links.emplace(d.name, i);
      }
    } else if (!Parameter(k) && k != "Enum") {
      auto& group = scope.signals[d.name];
      if (!group.empty()) {
        auto first = group.front();
        if (!Port(k) || !Port(decl_[first].kind) ||
            Input(k) != Input(decl_[first].kind) || !ranges_[first].indexed ||
            !ranges_[i].indexed) {
          Fail(at, "duplicate signal " + d.name);
        }
      }
      group.push_back(i);
      if (Port(k)) ports[k].push_back(i);
    }
  }
  for (auto& [name, group] : scope.signals) {
    if (group.size() < 2) continue;
    scope.split[name] = Split(group, nullptr);
  }
  // Record presence before control checks insert empty categories.
  scope.has_shift_output = ports.count("ToShiftEnPort") != 0;
  if (ports.empty()) {
    if (!link) {
      Fail(items_[m].head.begin, "Module requires a port or AccessLink");
    }
    scope.top_only = true;
  }
  auto require = [&](std::string kind, std::string mate) {
    if (!ports[kind].empty() && ports[mate].empty()) {
      Fail(items_[ports[kind][0]].head.begin, kind + " requires " + mate);
    }
  };
  require("ScanInPort", "ScanOutPort");
  require("ScanOutPort", "ScanInPort");
  require("ToTCKPort", "TCKPort");
  require("ToTMSPort", "TMSPort");
  if (!ports["ToIRSelectPort"].empty()) {
    auto at = items_[ports["ToIRSelectPort"][0]].head.begin;
    if (ports["TMSPort"].size() != 1) {
      Fail(at, "ToIRSelectPort requires exactly one TMSPort");
    }
    if (ports["TRSTPort"].size() > 1) {
      Fail(at, "ToIRSelectPort permits at most one TRSTPort");
    }
  }
  for (std::string k : {"WriteEnPort", "ReadEnPort"}) {
    if (ports[k].size() > 1) {
      Fail(items_[ports[k][1]].head.begin, "duplicate " + k);
    }
  }
  for (std::string k : {"TMSPort", "ResetPort", "TRSTPort"}) {
    if (ports[k].size() > 1) {
      for (Id id : ports["To" + k]) {
        if (!Property(id, "Source").Size()) {
          Fail(items_[id].head.begin,
               "explicit Source required with multiple " + k + " declarations");
        }
      }
    }
  }
}

Validator::SplitPort Validator::Split(const std::vector<Id>& group,
                                      const Parameters* env) {
  std::vector<std::pair<Range, Id>> parts;
  for (Id i : group) {
    auto h = items_[i].head;
    parts.emplace_back(env ? Bounds({h.begin + 2, h.end}, *env) : ranges_[i],
                       i);
  }
  std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) {
    return a.first.Low() < b.first.Low();
  });
  SplitPort result;
  int direction = 0;
  size_t low = parts.front().first.Low(), next = low;
  for (const auto& [r, i] : parts) {
    if (next != r.Low()) {
      Fail(items_[i].head.begin,
           "split port indices must be contiguous and disjoint");
    }
    result.by_high.emplace(r.High(), i);
    next = r.High() + 1;
    if (r.Width() == 1) continue;
    int sign = r.left < r.right ? 1 : -1;
    if (direction && direction != sign) {
      Fail(items_[i].head.begin, "inconsistent port direction");
    }
    direction = sign;
  }
  // Single-bit declarations give no direction. For a whole-port reference
  // use descending order, as in Tessent, independent of declaration order.
  result.range =
      direction > 0 ? Range{low, next - 1, true} : Range{next - 1, low, true};
  return result;
}

Range Validator::BoundRange(Id id, const Binding* binding) {
  if (!binding) return ranges_[id];
  auto h = items_[id].head;
  return Bounds({h.begin + 2, h.end}, binding->env);
}

Range Validator::Extent(Id m, const std::string& name, const Binding* binding) {
  const auto& scope = scopes_.at(m);
  const auto& ids = scope.signals.at(name);
  if (ids.size() > 1) {
    return (binding ? binding->split : scope.split).at(name).range;
  }
  return BoundRange(ids.front(), binding);
}

std::optional<Validator::Reference> Validator::ResolveSignal(
    Id m, Slice s, bool alias, const Binding* local, Range* external_range) {
  size_t i = s.begin;
  const Binding* binding = local;
  Id owner = m;
  if (i + 1 < s.end && T(i + 1) == ".") {
    for (size_t j = i + 1; j < s.end; ++j) {
      if (tokens_[j - 1].end != tokens_[j].begin) {
        Fail(j, "whitespace inside hierarchical identifier");
      }
    }
  }
  auto select = [&](Range range) {
    auto sub = Bounds({i + 1, s.end}, local ? local->env : params_[m]);
    if (!sub.indexed) return range;
    if (!range.indexed || sub.Low() < range.Low() ||
        sub.High() > range.High()) {
      Fail(i, "signal index outside declared range");
    }
    return sub;
  };
  while (i + 1 < s.end && T(i + 1) == ".") {
    const auto& scope = scopes_[owner];
    auto it = scope.instances.find(T(i));
    if (it == scope.instances.end()) {
      auto link = scope.links.find(T(i));
      if (link == scope.links.end()) Fail(i, "undefined instance " + T(i));
      i += 2;
      if (i + 1 < s.end && T(i + 1) == ".") {
        Fail(i, "invalid AccessLink output path");
      }
      const auto& outputs = active_signals_.at(link->second);
      auto output = outputs.find(T(i));
      if (output == outputs.end()) Fail(i, "unknown AccessLink output " + T(i));
      return Reference{link->second, select(output->second), true, {}};
    }
    const auto* child = ChildBinding(it->second, binding);
    if (!child) {
      if (i + 3 < s.end && T(i + 3) == ".") {
        ExternalMember(it->second, i + 2, false);
      }
      if (i != s.begin) {
        WidthKey outer{m, local, SignalPath(s.begin, s.end)};
        WidthKey inner{owner, binding, SignalPath(i, s.end)};
        nested_widths_.try_emplace(outer, inner, s.begin);
      }
      // The caller owns the index expression even if a descendant's
      // definition is unavailable. An Alias can span several more hops.
      auto index = Find({i + 2, s.end}, "[");
      auto sub = Bounds({index, s.end}, local ? local->env : params_[m]);
      if (external_range) *external_range = sub;
      return {};
    }
    owner = child->module;
    binding = child->env.empty() ? nullptr : child;
    i += 2;
  }
  bool child = i != s.begin;
  auto& signals = scopes_[owner].signals;
  auto it = signals.find(T(i));
  if (it == signals.end()) {
    Fail(i, (child ? "unknown child port " : "undefined signal ") + T(i));
  }
  Id id = it->second.front();
  if (decl_[id].kind == "Alias" && deep_aliases_.count(id)) {
    Fail(i, "deep hierarchical alias cannot be referenced in ICL");
  }
  if (child && !alias && !Port(decl_[id].kind)) {
    Fail(i, "expected a child port");
  }
  Range r = select(Extent(owner, T(i), binding));
  Reference ref{id, r, child, {}, binding};
  if (it->second.size() > 1) {
    const auto& split = binding ? binding->split : scopes_[owner].split;
    const auto& parts = split.at(T(i)).by_high;
    auto part = parts.lower_bound(r.Low());
    ref.id = part->second;
    while (part->first < r.High()) {
      auto next = part->first + 1;
      ref.additional.emplace_back((++part)->second, next);
    }
  }
  return ref;
}

bool Name(const std::string& s) {
  return std::isalpha(static_cast<unsigned char>(s[0]));
}
void Validator::CheckDataBus(Id m, const Reference& ref, size_t at,
                             const Binding* local) {
  if (ref.hierarchical || !scopes_.at(m).addressed) return;
  ref.Parts([&](Id part, Range bits) {
    if (decl_[part].kind == "DataInPort") Fail(at, kDataBusError);
    if (decl_[part].kind == "Alias") {
      alias_slices_[{m, local}].push_back(
          {part, bits, at, AliasRole::kDataBus});
    }
  });
}

bool AddressInput(const std::string& role) {
  return role == "InputPort AddressPort" || role == "InputPort WriteEnPort" ||
         role == "InputPort ReadEnPort";
}

// Widening a whole external port adds its occurrence count to a
// concatenation. Find the least reachable width for each residue modulo the
// smallest count. Keep only counts that can participate in a solution.
bool ConstrainWidth(size_t remaining, std::set<size_t>& counts) {
  if (!remaining) return true;
  counts.erase(counts.upper_bound(remaining), counts.end());
  if (counts.empty()) return false;
  const auto step = *counts.begin();
  if (step == 1 || counts.size() == 1) return remaining % step == 0;
  // At most step * counts.size() edges, bounded by the number of terms.
  std::vector<size_t> least(step, SIZE_MAX);
  std::set<size_t> pending{0};
  while (!pending.empty()) {
    size_t width = *pending.begin();
    pending.erase(pending.begin());
    if (least[width % step] <= width) continue;
    least[width % step] = width;
    for (size_t count : counts) {
      if (count > remaining - width) break;
      auto next = width + count;
      if (least[next % step] > next) pending.insert(next);
    }
  }
  // A path can grow by one bit iff the other increments can fill the
  // remainder. Any multiple of step above the minimum is reachable.
  auto fits = [&](size_t width) { return least[width % step] <= width; };
  if (!fits(remaining)) return false;
  for (auto it = counts.begin(); it != counts.end();) {
    if (fits(remaining - *it)) {
      ++it;
    } else {
      it = counts.erase(it);
    }
  }
  return true;
}

void Validator::ExternalMember(Id instance, size_t at, bool interface) {
  const auto& d = decl_[instance];
  ExternalKey key{d.target_namespace, d.target_name, T(at)};
  auto [it, fresh] = external_interfaces_.emplace(key, interface);
  if (!fresh && it->second != interface) {
    Fail(at, "incompatible external member as instance and ScanInterface");
  }
}

void Validator::External(WidthSum& sum, Id m, const Binding* local,
                         PortPath path, Range range) {
  auto [it, added] =
      width_ids_.emplace(std::make_tuple(m, local, path), extents_.size());
  if (added) extents_.emplace_back();
  auto& extent = extents_[it->second];
  if (range.indexed) {
    extent.low = std::min(extent.low, range.Low());
    extent.high = std::max(extent.high, range.High());
  } else {
    sum.terms.push_back(it->second);
  }
}

// An unloaded module still has one direction per port name. Functions
// may differ across slices, so intersect them only on overlapping bits
// within a single instance and parameter binding.
void Validator::ExternalUse(Id m, const Binding* local, PortPath path,
                            Range range, size_t at, const std::string& role) {
  if (role == "Alias") return;  // A hierarchical alias may name an input.
  const auto& d = decl_[scopes_.at(m).instances.at(std::string(path.first))];
  const bool input = role == "destination";
  ExternalKey key{d.target_namespace, d.target_name, path.second};
  auto [it, added] = external_inputs_.emplace(key, input);
  if (!added && it->second != input) {
    Fail(at, "incompatible external port directions");
  }
  if (input || role == "InputPort") return;

  // A concat_* source admits data as well as the named function.
  // Reset, TMS and TRST require a local DataMux for the data alternative.
  enum : unsigned {
    kData = 1,
    kScan = 2,
    kClock = 4,
    kTck = 8,
    kReset = 16,
    kTrst = 32,
    kTms = 64,
    kShift = 128,
    kCapture = 256,
    kUpdate = 512
  };
  static const std::map<std::string, unsigned> kSources = {
      {"ScanInSource", kScan},
      {"OneHotScanGroup", kScan},
      {"ScanOutPort", kScan | kData},
      {"ScanInPort", kScan | kData},
      {"ScanMux", kScan | kData},
      {"DifferentialInvOf", kClock},
      {"ClockPort", kClock | kTck | kData},
      {"ToClockPort", kClock | kTck | kData},
      {"ClockMux", kClock | kTck | kData},
      {"TCKPort", kTck | kData},
      {"ResetPort", kReset | kTrst},
      {"ToResetPort", kReset | kTrst},
      {"TRSTPort", kTrst},
      {"ToTRSTPort", kTrst},
      {"TMSPort", kTms},
      {"ToTMSPort", kTms},
      {"ShiftEnPort", kShift | kData},
      {"ToShiftEnPort", kShift | kData},
      {"CaptureEnPort", kCapture | kData},
      {"ToCaptureEnPort", kCapture | kData},
      {"UpdateEnPort", kUpdate | kData},
      {"ToUpdateEnPort", kUpdate | kData},
      {"DataMux", kData | kReset | kTrst | kTms | kCapture | kUpdate}};
  auto source = kSources.find(
      role.compare(0, 10, "InputPort ") == 0 ? role.substr(10) : role);
  unsigned allowed =
      source == kSources.end() ? static_cast<unsigned>(kData) : source->second;
  auto& events = port_events_[width_ids_.at({m, local, path})];
  events.push_back({range.indexed ? range.Low() : 0, at, allowed, 1});
  if (range.indexed) events.push_back({range.High() + 1, at, allowed, -1});
}

void Validator::CheckExternalUses() {
  for (auto& [id, events] : port_events_) {
    if (events.size() < 2) continue;
    std::sort(events.begin(), events.end(),
              [](const PortEvent& a, const PortEvent& b) {
                return std::tie(a.bit, a.delta, a.at) <
                       std::tie(b.bit, b.delta, b.at);
              });
    std::map<unsigned, int> active;
    for (const auto& event : events) {
      if (!(active[event.allowed] += event.delta)) active.erase(event.allowed);
      if (event.delta < 0) continue;
      unsigned possible = event.allowed;
      for (const auto& entry : active) possible &= entry.first;
      if (!possible) Fail(event.at, "incompatible external port functions");
    }
  }
}

void Validator::EqualWidth(const WidthSum& left, const WidthSum& right,
                           size_t at) {
  WidthCheck check{at, __int128_t{right.base} - left.base, {}};
  for (Id term : left.terms) ++check.factors[term];
  for (Id term : right.terms) {
    if (!--check.factors[term]) check.factors.erase(term);
  }
  width_checks_.push_back(std::move(check));
}

std::vector<size_t> Validator::ReduceWidths() {
  // A difference x-y=k makes both widths grow together. For a fixed sum
  // x+y=k one must shrink when the other grows. In either case the next
  // width is a constant plus or minus the current width.
  const size_t n = extents_.size();
  struct Edge {
    Id next, at;
    bool sum;
    __int128_t constant;
  };
  std::vector<std::vector<Edge>> edges(n);
  for (const auto& check : width_checks_) {
    if (check.factors.size() != 2) continue;
    const auto& [a, x] = *check.factors.begin();
    const auto& [b, y] = *check.factors.rbegin();
    if ((x != -y && x != y) || check.remaining % x) continue;
    edges[a].push_back({b, check.at, x == y, check.remaining / y});
    edges[b].push_back({a, check.at, x == y, check.remaining / x});
  }

  // Retain one variable for each direction of growth in a component.
  // Compute their lower bounds separately. The original sums below still
  // determine how many bits the two sides can share between them.
  std::vector<Id> root(n, SIZE_MAX), group;
  std::vector<__int128_t> offset(n);
  for (Id start = 0; start < n; ++start) {
    if (root[start] != SIZE_MAX) continue;
    root[start] = start;
    group.assign(1, start);
    Id opposite = SIZE_MAX;
    bool fixed = false;
    __int128_t minimum[2] = {0, std::numeric_limits<__int128_t>::min()};
    for (size_t i = 0; i < group.size(); ++i) {
      Id term = group[i];
      bool reverse = root[term] != start;
      auto& bound = minimum[reverse];
      bound = std::max(bound, extents_[term].Extra() - offset[term]);
      for (auto [next, at, sum, constant] : edges[term]) {
        bool inverted = reverse != sum;
        auto value = constant + (sum ? -offset[term] : offset[term]);
        if (root[next] != SIZE_MAX) {
          // Reaching the same term as both x+a and b-x fixes 2*x=b-a.
          // One such equation suffices. Substitution checks all others.
          if (!fixed && inverted != (root[next] != start)) {
            auto twice = inverted ? value - offset[next] : offset[next] - value;
            width_checks_.push_back({at, twice, {{start, 2}}});
            fixed = true;
          }
          continue;
        }
        if (inverted && opposite == SIZE_MAX) opposite = next;
        root[next] = inverted ? opposite : start;
        offset[next] = value;
        group.push_back(next);
      }
    }
    for (Id term : group) offset[term] += minimum[root[term] != start];
  }

  // Substitute into every original row. This also checks edges skipped
  // during traversal, including inconsistent differences around a cycle.
  std::vector<size_t> available(n, SIZE_MAX - 1);
  for (auto& check : width_checks_) {
    WidthCheck::Factors combined;
    for (auto [term, count] : check.factors) {
      Id key = root[term];
      if (offset[term] >= SIZE_MAX) {
        Fail(check.at, "inconsistent signal widths");
      }
      size_t room = SIZE_MAX - 1 - offset[term];
      available[key] = std::min(available[key], room);
      check.remaining -= offset[term] * count;
      if (!(combined[key] += count)) combined.erase(key);
    }
    check.factors = std::move(combined);
  }
  return available;
}

void Validator::CheckWidths() {
  if (width_checks_.empty()) return;
  constexpr auto kError = "inconsistent signal widths";
  // A deep alias may see the same external port as a source inside a
  // known descendant. Import that module's own facts into the alias path,
  // never constraints from a sibling or a different specialization.
  if (!nested_widths_.empty()) {
    std::map<Id, size_t> fixed;
    for (const auto& check : width_checks_) {
      if (check.factors.size() != 1) continue;
      auto [term, count] = *check.factors.begin();
      auto extra = check.remaining / count;
      if (extra >= 0 && extra < SIZE_MAX && check.remaining % count == 0) {
        fixed[term] = 1 + extra;
      }
    }
    for (const auto& [outer, source] : nested_widths_) {
      auto inner = width_ids_.find(source.first);
      if (inner == width_ids_.end()) continue;
      auto term = width_ids_.at(outer);
      auto& target = extents_[term];
      const auto& range = extents_[inner->second];
      target.low = std::min(target.low, range.low);
      target.high = std::max(target.high, range.high);
      if (auto w = fixed.find(inner->second); w != fixed.end()) {
        EqualWidth({1, {term}}, {w->second, {}}, source.second);
      }
    }
  }
  // Subtract all explicit extents first, even those seen in later statements.
  // A row with a forced width fixes it for all its uses. Each occurrence
  // is visited once when its width becomes known, independent of bus size.
  const auto available = ReduceWidths();
  std::vector<std::vector<Id>> uses(extents_.size());
  std::vector<Id> pending;
  for (Id i = 0; i < width_checks_.size(); ++i) {
    auto& check = width_checks_[i];
    for (auto [term, count] : check.factors) {
      check.negatives += count < 0;
      uses[term].push_back(i);
    }
    if (check.Forced()) pending.push_back(i);
  }
  while (!pending.empty()) {
    auto& check = width_checks_[pending.back()];
    pending.pop_back();
    if (check.factors.empty()) continue;
    auto [term, count] = *check.factors.begin();
    auto extra = check.remaining / count;
    if (check.remaining % count || extra < 0 || extra > available[term]) {
      Fail(check.at, kError);
    }
    for (Id i : uses[term]) {
      auto& next = width_checks_[i];
      auto it = next.factors.find(term);
      next.remaining -= extra * it->second;
      next.negatives -= it->second < 0;
      next.factors.erase(it);
      if (next.Forced()) pending.push_back(i);
    }
  }
  // After reduction, opposite directions in a component share a fixed
  // budget. If x+y=4, then 2*x+y can only be 5 through 7 (positive
  // widths). Here factors count extra bits above the known minima.
  struct Pair {
    Id other = SIZE_MAX;
    size_t spare = 0;
  };
  std::vector<Pair> pairs;
  for (const auto& check : width_checks_) {
    if (check.factors.size() != 2 || check.Mixed()) continue;
    const auto [a, x] = *check.factors.begin();
    const auto [b, y] = *check.factors.rbegin();
    if (x != y || check.remaining % x) continue;
    auto spare = check.remaining / x;
    if (spare < 0 || spare > SIZE_MAX) Fail(check.at, kError);
    if (pairs.empty()) pairs.resize(extents_.size());
    if (pairs[a].other != SIZE_MAX || pairs[b].other != SIZE_MAX) continue;
    pairs[a] = {b, static_cast<size_t>(spare)};
    pairs[b] = {a, static_cast<size_t>(spare)};
  }
  struct Limits {
    __int128_t low = std::numeric_limits<__int128_t>::min();
    __int128_t high = std::numeric_limits<__int128_t>::max();
  };
  std::map<WidthCheck::Factors, Limits> totals;
  for (auto& check : width_checks_) {
    if (check.factors.empty()) {
      if (check.remaining) Fail(check.at, kError);
      continue;
    }
    std::set<size_t> counts;
    int64_t divisor = 0;
    __int128_t minimum = 0, maximum = 0;
    bool bounded_below = true, bounded_above = true;
    for (auto [term, count] : check.factors) {
      auto step = count > 0 ? count : -count;
      counts.insert(step);
      if (pairs.empty() || pairs[term].other == SIZE_MAX) {
        divisor = std::gcd(divisor, step);
        if (count < 0) bounded_below = false;
        if (count > 0) bounded_above = false;
        continue;
      }
      const auto [other, spare] = pairs[term];
      auto it = check.factors.find(other);
      if (it != check.factors.end() && other < term) continue;
      const int64_t peer = it == check.factors.end() ? 0 : it->second;
      // Moving one spare bit between the two ports changes this sum
      // by the difference of their occurrence counts.
      divisor = std::gcd(divisor, count - peer);
      minimum += __int128_t{spare} * std::min(count, peer);
      maximum += __int128_t{spare} * std::max(count, peer);
    }
    if ((bounded_below && check.remaining < minimum) ||
        (bounded_above && check.remaining > maximum) ||
        (divisor && (check.remaining - minimum) % divisor)) {
      Fail(check.at, kError);
    }
    // One-sided growth must also fit the nonnegative remainder exactly.
    bool reverse = check.factors.begin()->second < 0;
    auto delta = reverse ? -check.remaining : check.remaining;
    if (!check.Mixed() &&
        (delta < 0 || delta > SIZE_MAX || !ConstrainWidth(delta, counts))) {
      Fail(check.at, kError);
    }
    // Terms used only here (such as spare group bits or an unsized
    // literal) can grow independently. Removing a positive term gives an
    // upper bound on the shared sum, a negative one gives a lower bound.
    bool lower = true, upper = true;
    divisor = 0;
    for (auto it = check.factors.begin(); it != check.factors.end();) {
      if (uses[it->first].size() == 1) {
        if (it->second > 0) lower = false;
        if (it->second < 0) upper = false;
        it = check.factors.erase(it);
      } else {
        divisor = std::gcd(divisor, it->second);
        ++it;
      }
    }
    if (!divisor || (!lower && !upper)) continue;
    // Normalize proportional sums, rounding inward to whole bits.
    delta = check.remaining;
    if (check.factors.begin()->second < 0) {
      divisor = -divisor;
      std::swap(lower, upper);
    }
    for (auto& entry : check.factors) {
      entry.second /= divisor;
    }
    auto& limits = totals[std::move(check.factors)];
    auto whole = delta / divisor;
    auto remainder = delta % divisor;
    if (divisor < 0) remainder = -remainder;
    if (lower) limits.low = std::max(limits.low, whole + (remainder > 0));
    if (upper) limits.high = std::min(limits.high, whole - (remainder < 0));
    if (limits.low > limits.high) Fail(check.at, kError);
  }
}

// A whole external path has one positive width throughout this list.
// Each occurrence already accounts for one bit. Explicit selections of
// that path establish a lower bound on the rest (§6.3.12(a)).
struct ExternalWidths {
  struct Port {
    size_t whole = 0, low = SIZE_MAX, high = 0, seen = 0;
    size_t fixed = 0;
    size_t forced = 0, step = 1;
    size_t Extra() const { return low == SIZE_MAX ? 0 : high - low; }
    size_t Share(size_t spare, size_t count) const {
      if (!step || spare / whole < step) return 0;
      return __uint128_t{spare} * count / whole;
    }
  };
  std::map<PortPath, Port> ports;

  // With at most one unknown (including an unsized number), the
  // destination fixes every position. Leave inconsistent widths to
  // the shared equations so existing diagnostics retain priority.
  bool Fix(size_t spare, Port* unknown) {
    for (auto& [path, port] : ports) {
      if (!port.whole) continue;
      if (!port.fixed) {
        if (unknown) return false;
        unknown = &port;
        continue;
      }
      if (port.fixed <= port.Extra()) return false;
      auto extra = port.fixed - 1 - port.Extra();
      if (extra > spare / port.whole) return false;
      spare -= extra * port.whole;
    }
    if (unknown ? spare % unknown->whole : spare) return false;
    if (unknown) unknown->forced = spare / unknown->whole;
    for (auto& [path, port] : ports) {
      if (port.whole && port.fixed) port.forced = port.fixed - 1 - port.Extra();
    }
    return true;
  }

  Port& Add(PortPath path, Range range) {
    auto& port = ports[path];
    if (range.indexed) {
      port.low = std::min(port.low, range.Low());
      port.high = std::max(port.high, range.High());
    } else {
      ++port.whole;
    }
    return port;
  }

  Width Minimum(size_t total, std::set<size_t>& counts) const {
    for (const auto& entry : ports) {
      const auto& port = entry.second;
      if (!port.whole) continue;
      auto extra = port.Extra();
      if (extra > (SIZE_MAX - total) / port.whole) return {};
      total += extra * port.whole;
      counts.insert(port.whole);
    }
    return total;
  }

  // Once feasibility is known, reserve growth common to all solutions.
  // For 2*x + 3*y = 5, x must be 1 modulo 3 and y must be 1 modulo 2.
  // Prefix and suffix GCDs give the divisor of all other counts per path.
  size_t Reserve(size_t spare, Port* number, const std::set<size_t>& counts) {
    if (!spare) return 0;
    std::vector<std::pair<Port*, size_t>> active;
    size_t prefix = 0;
    auto include = [&](Port& port) {
      if (!port.whole || port.whole > spare) return;
      if (!number && !counts.count(port.whole)) {
        port.step = 0;
        return;
      }
      active.emplace_back(&port, prefix);
      prefix = std::gcd(prefix, port.whole);
    };
    if (number) include(*number);
    for (auto& entry : ports) include(entry.second);
    if (active.size() < 2) return spare;
    size_t suffix = 0;
    for (size_t i = active.size(); i-- > 0;) {
      auto [port, before] = active[i];
      size_t others = std::gcd(before, suffix);
      suffix = std::gcd(suffix, port->whole);
      port->step = others / std::gcd(others, port->whole);
      // Fewer than step iterations, bounded by the next path's count.
      while (spare % others) {
        ++port->forced;
        spare -= port->whole;
      }
    }
    return spare;
  }
};

Validator::SignalLayout Validator::Signals(
    Id m, Slice s, Width target, const std::string& role, const Binding* local,
    Id receiver, Range destination, const SplitPort* split,
    const Binding* destination_binding, const std::vector<Range>* broadcast,
    bool addressed, size_t arm) {
  struct Connection {
    Reference ref;
    size_t at, offset, block = 0;
    std::optional<BitView> literal = {};
  };
  std::vector<Connection> connections;
  auto* forwards = (role == "DataOutPort" || role == "ScanOutPort") &&
                           !Property(receiver, "Enable").Size()
                       ? &output_sources_[{receiver, local}]
                       : nullptr;
  if (forwards) scopes_[m].outputs.push_back(forwards);
  const bool trace =
      (role == "DataOutPort" || role == "Alias") && scopes_[m].addressed;
  auto* mux = role == "DataMux" && items_[receiver].properties.size() == 2
                  ? &mux_uses_[{receiver, local}]
                  : nullptr;
  const auto& env = local ? local->env : params_[m];
  const size_t first_selection = selections_.size();
  auto* writes =
      role == "WriteDataSource" ? &aliases_[{m, local}].write_sources : nullptr;
  if (writes) writes->push_back(SIZE_MAX);
  size_t total = 0;
  std::optional<Slice> unsized;
  size_t literal_min = 1;
  auto check_shift = [&](size_t at, BitView bits, size_t width) {
    if (patterns_.Compare(bits, {}, width) == Comparison::kGreater) {
      Fail(at, "ToShiftEnPort tied high");
    }
  };
  size_t last_gap = 0;
  bool parent_address = true;
  ExternalWidths external_ports;
  WidthSum sum;
  ExternalWidths::Port number{1};
  struct Variable {
    size_t at;
    ExternalWidths::Port* port;
    size_t offset;
  };
  std::vector<Variable> gaps;
  bool deferred = false;
  for (size_t i = s.begin; i < s.end;) {
    size_t end = Find({i, s.end}, ",");
    size_t start = i;
    while (start < end && T(start) == "~") ++start;
    size_t width = 0;
    if (Name(T(start))) {
      Range external;
      auto ref =
          ResolveSignal(m, {start, end}, role == "Alias", local, &external);
      if (!ref) {
        auto path = SignalPath(start, end);
        External(sum, m, local, path, external);
        ExternalUse(m, local, path, external, start,
                    split ? "InputPort" : role);
        auto& port = external_ports.Add(path, external);
        if (external.indexed) {
          width = external.Width();
        } else {
          auto& fixed = extents_[sum.terms.back()].fixed;
          if (!fixed) {
            const auto& sources = scopes_[m].whole_sources;
            auto source = sources.find(path);
            if (source != sources.end()) {
              fixed = BoundRange(source->second, local).Width();
            }
          }
          port.fixed = fixed;
          gaps.push_back({start, &port, total});
          deferred = true;
        }
      } else {
        if (!addressed && role != "Alias") CheckDataBus(m, *ref, start, local);
        if (decl_[ref->id].kind == "ScanRegister" &&
            (role == "ScanInSource" || role == "ScanOutPort")) {
          // §6.4.8(u) permits the scalar identifier only for ScanInSource.
          if (role == "ScanInSource" && end == start + 1) {
            ref->range.left = ref->range.right;
          }
          if (ref->range.Width() != 1 ||
              ref->range.right != BoundRange(ref->id, local).right) {
            Fail(start, role + " requires the rightmost ScanRegister bit");
          }
        }
        width = ref->range.Width();
        if (addressed && !split && role == "InputPort AddressPort") {
          ref->Parts([&](Id part, Range) {
            if (decl_[part].kind != "AddressPort") parent_address = false;
          });
        }
        if (writes && !ref->hierarchical) {
          ref->Parts([&](Id part, Range bits) {
            if (decl_[part].kind == "Alias") {
              alias_slices_[{m, local}].push_back(
                  {part, bits, start, AliasRole::kWrite, writes->size() - 1});
            } else {
              WriteSource(writes->back(), part, start);
            }
          });
        }
        if (decl_[ref->id].kind == "ScanRegister" && receiver != SIZE_MAX &&
            ((role == "selector" && decl_[receiver].kind == "ScanMux") ||
             role == "ToSelectPort" || role == "InputPort SelectPort" ||
             split)) {
          selections_.push_back(
              {ref->id, receiver, ref->range, destination, start, total, local,
               role == "ToSelectPort" ? local : destination_binding});
        }
        if (split || broadcast || mux) {
          connections.push_back({std::move(*ref), start, total});
        } else {
          // The IR select exception applies to the entire selector, not
          // individual terms of a data concatenation (6.4.6.23, 6.4.11).
          const bool ir_select = role == "selector" && i == s.begin &&
                                 end == s.end && width == 1 &&
                                 decl_[ref->id].kind == "ToIRSelectPort" &&
                                 decl_[receiver].kind == "ScanMux" &&
                                 items_[receiver].properties.size() == 2;
          if (!ir_select) Source(*ref, start, role, local, receiver);
          if (forwards || trace) {
            connections.push_back({std::move(*ref), start, total, last_gap});
          }
        }
      }
    } else {
      auto v = Atom({start, end}, env);
      if (role == "ScanInSource") Fail(start, "invalid ScanInSource literal");
      if (v.string) Fail(start, "numeric signal required");
      if (role == "WriteDataSource") Fail(start, kWriteError);
      width = v.width;
      v.pattern.invert ^= start > i;
      if (width && role == "ToShiftEnPort") {
        check_shift(start, v.pattern, width);
      }
      if (split || mux || forwards) {
        // A constant can drive the data part of a split bus, but cannot
        // replace a direct address or enable connection. Size it below.
        connections.push_back(
            {{SIZE_MAX, {0, width ? width - 1 : 0, true}, false, {}},
             start,
             total,
             last_gap,
             v.pattern});
      } else if (AddressInput(role)) {
        Fail(start, role + " requires a direct parent port or ScanRegister");
      }
      if (!width) {
        if (start > i) Fail(i, "cannot invert unsized number");
        if (unsized) Fail(i, "multiple unsized elements");
        unsized = Slice{start, end};
        literal_min = RequiredBits(v);
        gaps.push_back({start, &number, total});
      }
    }
    if (!width) {
      last_gap = start;
      width = unsized && unsized->begin == start ? literal_min : 1;
    }
    if (width > SIZE_MAX - total) Fail(start, "signal width overflow");
    total += width;
    i = end + 1;
  }
  std::set<size_t> counts;
  auto minimum = external_ports.Minimum(total, counts);
  if (!minimum) Fail(s.begin, "signal width overflow");
  if (target && *minimum > *target) {
    if (unsized) {
      Fail(unsized->begin, *minimum - literal_min >= *target
                               ? "no width for unsized element"
                               : "number truncates significant bits");
    }
    Fail(s.begin, role + " width exceeds target");
  }
  // Use the raw total here. CheckWidths applies the span of all selections
  // once per occurrence, including any already present in this list.
  if (deferred || !target) {
    sum.base = total;
    if (unsized) AllowGrowth(sum);
    if (target) EqualWidth(sum, {*target, {}}, s.begin);
  }
  total = *minimum;
  BitView sized_pattern;
  // Even beside an external reference, any set bit must survive sizing
  // without truncation. The remaining width is an upper bound in that case.
  if (unsized) {
    // An unsized term can absorb any nonnegative remainder.
    if (!target) return {{}, *minimum, {1}, std::move(sum)};
    auto value = Constant(*unsized, env, *target - total + literal_min);
    sized_pattern = value.pattern;
    if (role == "ToShiftEnPort") {
      check_shift(unsized->begin, value.pattern, value.width);
    }
  } else if (target && !ConstrainWidth(*target - *minimum, counts)) {
    Fail(s.begin, role + " width does not match target");
  }
  SignalLayout layout{{}, *minimum, std::move(counts)};
  layout.parent_address = parent_address && external_ports.ports.empty();
  if (!target) layout.sum = std::move(sum);
  if (!deferred) layout.width = target.value_or(total);
  if (target && !gaps.empty()) {
    // Each path contributes its own fraction of spare bits before a cut.
    // The largest fraction bounds their weighted average. For example,
    // in x,y,d,y,x exactly half the spare bits precede d. A reverse pass
    // bounds the suffix, giving the minimum prefix without a width search.
    size_t spare = *target - total;
    if (spare && gaps.size() > 1 &&
        external_ports.Fix(spare, unsized ? &number : nullptr)) {
      spare = 0;
    }
    const auto& steps = layout.increments;
    bool pairs = !unsized && steps.size() > 1 && spare / *steps.begin() == 2;
    if (!pairs) {
      spare = external_ports.Reserve(spare, unsized ? &number : nullptr, steps);
    }
    // If at most two increments fit, each eligible count has just one
    // complement. Bound them jointly. For eight bits, 3+5 and 4+4 can
    // give the same prefix even when the individual fractions differ.
    std::map<size_t, size_t> most;
    // For small remainders keep the exact maximum for each reachable
    // budget. Seeing a path again only increases its contribution, so
    // previous maxima remain valid lower bounds. Cap work at 64 updates
    // per term, independent of the declared width.
    std::array<size_t, 65> best_prefix{};
    std::array<bool, 65> reachable{};
    bool bounded = !pairs && spare < best_prefix.size();
    if (bounded) {
      if (unsized || steps.count(1)) {
        reachable.fill(true);
      } else {
        reachable[0] = true;
        for (auto step : steps) {
          for (size_t n = step; n <= spare; ++n) {
            if (reachable[n - step]) reachable[n] = true;
          }
        }
      }
    }
    auto share = [&](const ExternalWidths::Port& port, size_t count) {
      if (bounded) {
        for (size_t n = port.whole; n <= spare; ++n) {
          if (!reachable[n - port.whole]) continue;
          best_prefix[n] =
              std::max(best_prefix[n], best_prefix[n - port.whole] + count);
        }
        return best_prefix[spare];
      }
      if (!pairs) return port.Share(spare, count);
      if (!steps.count(port.whole)) return size_t{0};
      auto& best = most[port.whole];
      best = std::max(best, count);
      return best + most[spare - port.whole];
    };
    size_t growth = 0, prefix = 0;
    layout.gaps.reserve(gaps.size());
    for (auto [at, port, offset] : gaps) {
      growth += port->Extra() + port->forced;
      ++port->seen;
      prefix = std::max(prefix, share(*port, port->seen));
      layout.gaps.push_back({at, growth, prefix});
    }
    size_t suffix = 0;
    most.clear();
    best_prefix.fill(0);
    for (size_t i = gaps.size(); i-- > 0;) {
      auto& gap = layout.gaps[i];
      gap.growth += spare - suffix;
      gap.shift -= spare - suffix;
      auto* port = gaps[i].port;
      --port->seen;
      suffix = std::max(suffix, share(*port, port->whole - port->seen));
    }
    if (forwards && connections.size() >= 2) {
      auto right = connections.begin();
      auto length = [&](const Connection& term) {
        return unsized && term.at == unsized->begin ? literal_min
                                                    : term.ref.range.Width();
      };
      growth = 0;
      for (auto [at, port, offset] : gaps) {
        auto start = offset + growth;
        auto width = 1 + port->Extra() + port->forced;
        growth += width - 1;
        if (port->whole < 2) continue;
        size_t before = port->seen++;
        while (right != connections.end() && right->at < at) ++right;
        if (right == connections.begin() || right == connections.end()) {
          continue;
        }
        auto left = std::prev(right);
        if (!left->literal || !right->literal ||
            left->offset + length(*left) != offset ||
            right->offset != offset + 1) {
          continue;
        }
        // A contiguous run of literals is one obstacle. Each run can
        // border at most two gaps.
        while (left != connections.begin()) {
          auto prev = std::prev(left);
          if (!prev->literal || prev->offset + length(*prev) != left->offset) {
            break;
          }
          left = prev;
        }
        while (std::next(right) != connections.end()) {
          auto next = std::next(right);
          if (!next->literal ||
              right->offset + length(*right) != next->offset) {
            break;
          }
          right = next;
        }
        size_t latest = left->offset;
        auto shift = layout.Locate(left->at, latest);
        size_t end = right->offset + length(*right);
        layout.Locate(right->at + 1, end);
        literal_gaps_[forwards][end] = {
            latest + shift, start,  width,
            spare,          before, port->whole - before - 1};
      }
    }
    auto keep = first_selection;
    for (auto j = first_selection; j < selections_.size(); ++j) {
      auto& sel = selections_[j];
      if (!layout.Locate(sel.at, sel.offset)) selections_[keep++] = sel;
    }
    selections_.resize(keep);
  }
  // A split input may combine distinct port functions (§6.4.5). Match each
  // source term to its destinations after any unsized term has acquired width.
  for (auto& [ref, at, offset, block, literal] : connections) {
    auto original = offset;
    size_t shift = layout.Locate(at, offset);
    if (ref.id == SIZE_MAX && unsized && at == unsized->begin) {
      literal = sized_pattern;
      if (deferred && *target > total) {
        // A literal can grow at either end. Check the common bits between
        // its latest start and earliest end. Keep both bounds for groups
        // so adjacent disabled terms can be joined even if their cut moves.
        size_t latest = offset + shift;
        size_t end = original + literal_min;
        size_t end_shift = layout.Locate(at + 1, end);
        // The mux compares values from the least significant bit. With
        // a fixed right edge, every sizing has the same low bits.
        if (mux && end_shift) continue;
        if (!forwards && latest >= end) continue;
        if (!forwards) {
          offset = latest;
          shift = 0;
        }
        ref.range.right = end - offset - 1;
      } else {
        ref.range.right = *target - total + literal_min - 1;
      }
    }
    bool exact = !shift;
    ref.Parts([&, at = at, offset = offset, block = block, &ref = ref,
               &literal = literal](Id part, Range bits) {
      auto begin = offset + (ref.range.left < ref.range.right
                                 ? bits.Low() - ref.range.left
                                 : ref.range.left - bits.High());
      if (trace && part != SIZE_MAX) {
        const auto& kind = decl_[part].kind;
        if (kind == "OneHotDataGroup" || kind == "DataRegister" ||
            kind == "Alias" || kind == "DataOutPort") {
          auto instance =
              ref.hierarchical ? scopes_[m].instances.at(T(at)) : SIZE_MAX;
          auto selected = bits;
          if (ref.range.left > ref.range.right) {
            std::swap(selected.left, selected.right);
          }
          addresses_[{m, local}].routes[{instance, part}].push_back(
              {selected,
               receiver,
               {destination.At(begin),
                destination.At(begin + bits.Width() - 1 + shift), true}});
        }
      }
      if (trace && !forwards) return;
      if (forwards) {
        // Record a disallowed driver too. Only a group selecting those bits
        // requires the output to have an enabling condition.
        Id port = SIZE_MAX;
        if (part != SIZE_MAX) {
          const auto& kind = decl_[part].kind;
          if (ref.hierarchical && kind == role) {
            if (role == "DataOutPort" &&
                Property(scopes_[m].instances.at(T(at)), "AddressValue")
                    .Size()) {
              return;
            }
            if (Property(part, "Enable").Size()) return;
            if (Property(part, "Source").Size()) port = part;
          } else if (role == "ScanOutPort" &&
                     (kind == "OneHotScanGroup" || kind == "ScanMux" ||
                      kind == "ScanInPort")) {
            // An input or mux can have an enable farther upstream.
            return;
          }
        }
        if (ref.range.left > ref.range.right) std::swap(bits.left, bits.right);
        if (!exact) moving_outputs_ = true;
        (*forwards)[begin + bits.Width()] = {
            {port, ref.binding, bits}, shift, block};
        return;
      }
      if (mux) {
        auto control =
            SourcePart(part, ref.hierarchical, at, role, local, bits, receiver);
        if (exact) {
          const size_t end = *target - begin;
          (*mux)[end - bits.Width()].inputs[arm] = {end, std::move(control),
                                                    literal};
          mux->try_emplace(end);
        }
        return;
      }
      Range driven{destination.At(begin),
                   destination.At(begin + bits.Width() - 1 + shift), true};
      if (broadcast && part != SIZE_MAX && decl_[part].kind == "ToSelectPort" &&
          !Property(part, "Source").Size()) {
        auto hit = std::lower_bound(
            broadcast->begin(), broadcast->end(), driven.Low(),
            [](Range r, size_t low) { return r.High() < low; });
        if (hit != broadcast->end() && hit->Low() <= driven.High() &&
            (exact ||
             (hit->Low() <= driven.Low() && hit->High() >= driven.High()))) {
          Fail(at, "broadcast select requires ToSelectPort Source");
        }
      }
      if (!split) {
        SourcePart(part, ref.hierarchical, at, role, local, bits, receiver);
        return;
      }
      if (!exact) {
        SourcePart(part, ref.hierarchical, at, "InputPort", local, bits,
                   receiver);
        return;
      }
      for (auto it = split->by_high.lower_bound(driven.Low());
           it != split->by_high.end(); ++it) {
        std::string input = "InputPort " + decl_[it->second].kind;
        if (addressed && input == "InputPort AddressPort" &&
            (part == SIZE_MAX || decl_[part].kind != "AddressPort")) {
          layout.parent_address = false;
        }
        // Translate only the overlap back to the selected source bits.
        const auto port = BoundRange(it->second, destination_binding);
        auto source_bit = [&](size_t index) {
          const size_t pos = destination.left < destination.right
                                 ? index - destination.left
                                 : destination.left - index;
          return ref.range.At(pos - offset);
        };
        SourcePart(part, ref.hierarchical, at, input, local,
                   {source_bit(std::max(port.Low(), driven.Low())),
                    source_bit(std::min(port.High(), driven.High())), true},
                   it->second);
        if (it->first >= driven.High()) break;
      }
    });
  }
  return layout;
}

const Validator::Binding* Validator::ChildBinding(Id id,
                                                  const Binding* parent) {
  auto found = bindings_.find(id);
  if (found == bindings_.end()) return nullptr;
  const auto* child = found->second;
  if (!parent || child->env.empty()) return child;
  auto [it, added] = nested_.try_emplace({parent, id});
  if (added) it->second = Bind(id, child->module, parent->env, true);
  return it->second;
}

void Validator::Coalesce(std::vector<Range>& list, Id id,
                         const std::string& name) {
  std::sort(list.begin(), list.end(),
            [](Range a, Range b) { return a.Low() < b.Low(); });
  size_t count = 0;
  for (auto r : list) {
    if (count) {
      auto& prev = list[count - 1];
      if (!name.empty() &&
          (!r.indexed || !prev.indexed || r.Low() <= prev.High())) {
        Fail(items_[id].head.begin, "overlapping InputPort " + name);
      }
      if (r.Low() <= prev.High() + 1) {
        prev = Range{prev.Low(), std::max(prev.High(), r.High()), true};
        continue;
      }
    }
    list[count++] = r;
  }
  list.resize(count);
}

void Validator::Connect(Id m, Id id, const Binding* local) {
  const auto* binding = ChildBinding(id, local);
  const auto* bound = binding && !binding->env.empty() ? binding : nullptr;
  const bool addressed = Property(id, "AddressValue").Size() != 0;
  std::map<std::string, std::vector<Range>> connected, broadcast;
  if (binding) {
    const auto& table = scopes_.at(binding->module).interfaces;
    std::set<Id> seen;
    for (auto s : items_[id].properties) {
      if (T(s.begin) != "AllowBroadcastOnScanInterface") continue;
      auto it = table.find(T(s.begin + 1));
      if (it == table.end()) Fail(s.begin + 1, "unknown broadcast interface");
      if (!seen.insert(it->second).second) continue;
      for (const auto& [port, bits] :
           Interface(binding->module, it->second, bound).selects) {
        broadcast[decl_[port].name].push_back(bits);
      }
    }
  }
  for (auto& entry : broadcast) Coalesce(entry.second);
  // §6.4.17(f) supplies the selected scan inputs. Several instructions
  // can select the same bits, but an explicit driver cannot overlap them.
  auto linked = linked_interfaces_.find(id);
  if (binding && linked != linked_interfaces_.end()) {
    if (linked->second.empty()) {
      Id port = scopes_.at(binding->module).ports.at("ScanInPort").front();
      connected[decl_[port].name].push_back(BoundRange(port, bound));
    }
    for (Id interface : linked->second) {
      const auto& inputs = Interface(binding->module, interface, bound);
      if (inputs.scans.empty() || !inputs.scan_output) {
        Fail(items_[interface].head.begin,
             "AccessLink requires a single scan pair");
      }
      for (const auto& [port, bits] : inputs.scans) {
        connected[decl_[port].name].push_back(bits);
      }
    }
    for (auto& entry : connected) Coalesce(entry.second);
  }
  for (auto s : items_[id].properties) {
    // Bind checks the right-hand side in the instantiating module. The
    // same expression must be valid even without a child declaration.
    if (!binding && T(s.begin) == "Parameter") {
      auto value =
          Constant({s.begin + 3, s.end}, local ? local->env : params_[m]);
      const auto& child = decl_[id];
      ExternalKey key{child.target_namespace, child.target_name,
                      T(s.begin + 1)};
      auto type = std::make_pair(value.string, value.width != 0);
      auto [it, added] = external_types_.emplace(key, type);
      if (!added && it->second != type) {
        Fail(s.begin + 1, "incompatible external parameter types");
      }
    }
    if (T(s.begin) != "InputPort") continue;
    const auto& name = T(s.begin + 1);
    size_t eq = Find(s, "=");
    auto r = Bounds({s.begin + 2, eq}, local ? local->env : params_[m]);
    Width width;
    std::string role = "InputPort";
    Id selected = SIZE_MAX;
    const SplitPort* destination = nullptr;
    if (binding) {
      const auto& b = *binding;
      auto& child = scopes_.at(b.module);
      auto it = child.signals.find(name);
      if (it == child.signals.end() || !Input(decl_[it->second.front()].kind)) {
        Fail(s.begin + 1, "unknown InputPort " + name);
      }
      auto whole = Extent(b.module, name, bound);
      if (!r.indexed) {
        r = whole;
      } else if (!whole.indexed || r.Low() < whole.Low() ||
                 r.High() > whole.High()) {
        Fail(s.begin, "InputPort index outside declared range");
      }
      width = r.Width();
      selected = it->second.front();
      if (it->second.size() > 1) {
        const auto& split = b.env.empty() ? child.split : b.split;
        destination = &split.at(name);
        selected = destination->by_high.lower_bound(r.Low())->second;
      }
      role += " " + decl_[selected].kind;
    } else if (r.indexed) {
      width = r.Width();
    }
    connected[name].push_back(r);
    auto active = broadcast.find(name);
    auto source = Signals(
        m, {eq + 1, s.end}, width, role, local, selected, r, destination, bound,
        active == broadcast.end() ? nullptr : &active->second, addressed);
    if (addressed && binding) {
      // A split input may combine address, data and unrelated functions.
      auto record = [&](Id port) {
        const auto& kind = decl_[port].kind;
        if (kind == "AddressPort" && !source.parent_address) {
          addresses_[{m, local}].separate_address.insert(id);
        }
        if (kind == "DataInPort") {
          addresses_[{m, local}].explicit_data[id].emplace_back(port, r);
        }
      };
      if (destination) {
        const auto& parts = destination->by_high;
        for (auto it = parts.lower_bound(r.Low()); it != parts.end(); ++it) {
          record(it->second);
          if (it->first >= r.High()) break;
        }
      } else {
        record(selected);
      }
    }
    if (!binding) {
      // A selected destination already fixed the source width above. Its
      // indices still constrain any reference to the whole child input.
      WidthSum input;
      PortPath path{decl_[id].name, name};
      External(input, m, local, path, r);
      ExternalUse(m, local, path, r, s.begin + 1, "destination");
      if (!r.indexed) EqualWidth(input, source.sum, s.begin + 1);
    }
  }
  for (auto& [name, list] : connected) Coalesce(list, id, name);
  if (!binding) return;
  auto require = [&](const std::string& name, Range required) {
    const auto& intervals = connected[name];
    auto hit =
        std::lower_bound(intervals.begin(), intervals.end(), required.Low(),
                         [](Range r, size_t low) { return r.High() < low; });
    if (hit == intervals.end() || hit->Low() > required.Low() ||
        hit->High() < required.High()) {
      Fail(items_[id].head.begin, "missing InputPort connection for " + name);
    }
  };
  auto& child = scopes_[binding->module];
  for (std::string kind : {"DataInPort", "ScanInPort"}) {
    if (kind == "DataInPort" && addressed) continue;
    for (Id port : child.ports[kind]) {
      require(decl_[port].name, BoundRange(port, bound));
    }
  }
  for (const auto& [name, selects] : broadcast) {
    for (auto bits : selects) require(name, bits);
  }
}

const Validator::Binding* Validator::Bind(Id id, Id child,
                                          const Parameters& parent,
                                          bool nested) {
  Parameters overrides;
  for (Slice s : items_[id].properties) {
    if (T(s.begin) == "Parameter") {
      const auto& key = T(s.begin + 1);
      auto it = parameters_[child].find(key);
      if (it == parameters_[child].end() ||
          decl_[it->second].kind != "Parameter") {
        Fail(s.begin, "unknown or local parameter " + key);
      }
      auto v = Constant({s.begin + 3, s.end}, parent);
      auto original = params_[child].at(key);
      if (v.string != original.string ||
          static_cast<bool>(v.width) != static_cast<bool>(original.width)) {
        Fail(s.begin, "parameter override type mismatch");
      }
      overrides[key] = v;
    }
  }
  std::vector<OverrideKey> key;
  for (const auto& [name, value] : overrides) {
    key.push_back({parameters_[child].at(name), value, &patterns_});
  }
  auto [it, added] = variants_.try_emplace({child, std::move(key)});
  auto& binding = it->second;
  if (!added) return &binding;
  if (nested) {
    const auto cost = scopes_.at(child).tokens;
    if (cost > nested_budget_) {
      // Defer the missing instance just like an external module. Keep
      // checking cached bindings and all remaining direct declarations.
      if (!incomplete_) incomplete_ = child;
      variants_.erase(it);
      return nullptr;
    }
    nested_budget_ -= cost;
  }
  binding.module = child;
  if (!overrides.empty()) {
    binding.env = Resolve(child, overrides);
    auto& scope = scopes_[child];
    for (const auto& item : scope.split) {
      binding.split[item.first] =
          Split(scope.signals.at(item.first), &binding.env);
    }
    pending_.push_back(&binding);
  }
  return &binding;
}

void Validator::Hierarchy() {
  Graph graph;
  for (auto& [m, scope] : scopes_) {
    graph.Add(m);
    size_t reset_sources = scope.ports["ResetPort"].size();
    size_t trst_sources = scope.ports["TRSTPort"].size();
    for (const auto& [name, id] : scope.instances) {
      const auto& d = decl_[id];
      if (d.parent != static_cast<int>(m) &&
          !Property(id, "AddressValue").Size()) {
        Fail(items_[id].head.begin, "nested Instance requires AddressValue");
      }
      auto found = modules_.find({d.target_namespace, d.target_name});
      if (found == modules_.end()) {
        for (auto s : items_[id].properties) {
          if (T(s.begin) == "AllowBroadcastOnScanInterface") {
            ExternalMember(id, s.begin + 1, true);
          }
        }
        continue;
      }
      Id child = found->second;
      if (scopes_[child].top_only) {
        Fail(items_[id].head.begin,
             "AccessLink is only allowed in a top module");
      }
      graph.Link(m, child);
      bindings_[id] = Bind(id, child, params_[m], false);
      // §6.3.12(b,k) also admits outputs on direct instances. A child
      // ToTRSTPort can drive either family, a ToResetPort only reset.
      auto& ports = scopes_.at(child).ports;
      reset_sources += ports["ToResetPort"].size() + ports["ToTRSTPort"].size();
      trst_sources += ports["ToTRSTPort"].size();
    }
    const auto require_source = [this, &ports = scope.ports](
                                    const std::string& kind, size_t count) {
      if (count < 2) return;
      for (Id port : ports[kind]) {
        if (!Property(port, "Source").Size()) {
          Fail(items_[port].head.begin,
               "explicit Source required with multiple signals for " + kind);
        }
      }
    };
    scope.ambiguous_reset = reset_sources > 1;
    require_source("ToResetPort", reset_sources);
    require_source("ToTRSTPort", trst_sources);
  }
  for (auto& c : graph.Components()) {
    module_order_.push_back(c.front());
    if (c.size() > 1 || graph.parents[c[0]].count(c[0])) {
      Fail(items_[c[0]].head.begin, "recursive module instantiation");
    }
  }
  // Prune entire subtrees without a shift output before tracing inputs
  // separately for each instance.
  for (auto it = module_order_.rbegin(); it != module_order_.rend(); ++it) {
    auto& scope = scopes_.at(*it);
    if (scope.has_shift_output) {
      for (Id parent : graph.parents.at(*it)) {
        scopes_.at(parent).has_shift_output = true;
      }
    }
  }
  for (auto& [m, scope] : scopes_) {
    for (const auto& link : scope.links) Link(m, link.second);
    for (auto& [name, id] : scope.instances) Connect(m, id);
  }
}

Id Validator::Enum(Id id, size_t at) {
  auto& table = enums_[decl_[id].module];
  auto it = table.find(decl_[id].ref_enum);
  if (it == table.end()) {
    Fail(at, "missing or unknown RefEnum for " + decl_[id].name);
  }
  return it->second;
}
void Validator::CheckEnums(Id m, const Binding* local) {
  const auto& env = local ? local->env : params_[m];
  std::map<Id, Width> widths;
  std::vector<std::pair<Id, Slice>> unsized;
  for (const auto& [name, id] : enums_[m]) {
    auto& width = widths[id];
    for (Id member : items_[id].children) {
      auto head = items_[member].head;
      Slice literal{head.begin + 2, head.end};
      auto v = Constant(literal, env, {}, true);
      if (v.string) Fail(head.begin, "numeric Enum value required");
      if (!v.width) {
        unsized.emplace_back(id, literal);
      } else if (width && v.width != *width) {
        Fail(head.begin, "Enum member widths must match");
      } else {
        width = v.width;
      }
      if (!local) members_[id][decl_[member].name] = {v, literal};
    }
  }
  // A fully unsized table may serve several widths. Fitting the narrowest
  // user proves that no wider user would discard a significant bit.
  std::map<Id, size_t> narrowest;
  for (Id id : scopes_[m].objects) {
    if (decl_[id].ref_enum.empty()) continue;
    auto at = Property(id, "RefEnum").begin;
    Id table = Enum(id, at);
    auto width = BoundRange(id, local).Width();
    if (widths[table] && *widths[table] != width) {
      Fail(at, "RefEnum width does not match " + decl_[id].kind);
    }
    auto& min = narrowest[table];
    if (!min || width < min) min = width;
  }
  for (auto [id, literal] : unsized) {
    auto width = widths[id];
    if (!width && narrowest.count(id)) width = narrowest.at(id);
    Constant(literal, env, width);
  }
}

const Validator::Member& Validator::EnumMember(Id id, Slice s) {
  const auto& values = members_[Enum(id, s.begin)];
  auto it = values.find(T(s.begin));
  if (it == values.end()) Fail(s.begin, "unknown RefEnum member " + T(s.begin));
  return it->second;
}

Value Validator::Choice(Id id, Slice s, const Binding* local) {
  if (Name(T(s.begin))) {
    const auto& member = EnumMember(id, s);
    if (!local && member.value.width) return member.value;
    s = member.literal;
  }
  return Constant(s, local ? local->env : params_[decl_[id].module],
                  BoundRange(id, local).Width());
}

// Clause 6.3.12 permits the data alternative for concatenated sources,
// whereas ScanInSource uses the narrower scan_signal production.
void Validator::Source(const Reference& ref, size_t at, const std::string& role,
                       const Binding* local, Id receiver) {
  ref.Parts([&](Id part, Range bits) {
    SourcePart(part, ref.hierarchical, at, role, local, bits, receiver);
  });
}

bool RequiresControlMux(const std::string& role) {
  return role == "ToResetPort" || role == "InputPort ResetPort" ||
         role == "ToTMSPort" || role == "InputPort TMSPort" ||
         role == "ToTRSTPort" || role == "InputPort TRSTPort";
}

std::string Validator::SourcePart(Id id, bool child, size_t at,
                                  const std::string& role, const Binding* local,
                                  Range bits, Id receiver) {
  if (AddressInput(role)) {
    if (id != SIZE_MAX && !child && T(at - 1) != "~" &&
        decl_[id].kind == "Alias") {
      const Id m = decl_[id].module;
      if (!local) alias_uses_[m].emplace_back(id, at);
      alias_slices_[{m, local}].push_back({id, bits, at, AliasRole::kAddress});
      return {};
    }
    if (id != SIZE_MAX && !child && T(at - 1) != "~" &&
        (decl_[id].kind == role.substr(10) ||
         decl_[id].kind == "ScanRegister")) {
      return {};
    }
    Fail(at, role + " requires a direct parent port or ScanRegister");
  }
  if (id == SIZE_MAX || role == "Alias") return {};
  const auto& kind = decl_[id].kind;
  if (kind == "DataMux") {
    const auto full = BoundRange(id, local);
    const auto pos = full.left < full.right ? full.right - bits.High()
                                            : bits.Low() - full.right;
    auto& uses = mux_uses_[{id, local}];
    ++uses[pos].outputs[role];
    --uses[pos + bits.Width()].outputs[role];
  }
  // A legal local alias can name data, but cannot itself be the
  // two-input DataMux required at a reset, TMS or TRST connection.
  const bool alias = kind == "Alias" && !child;
  if (alias && !RequiresControlMux(role)) {
    const Id m = decl_[id].module;
    if (!local) alias_uses_[m].emplace_back(id, at);
    if (role != "WriteDataSource" && role != "InputPort") {
      auto use = AliasRole::kData;
      if (role == "ScanInSource") use = AliasRole::kScanIn;
      if (role == "ScanOutPort") use = AliasRole::kScanOut;
      alias_slices_[{m, local}].push_back({id, bits, at, use});
    }
    return {};
  }
  // Even when the destination function is unknown, the alias above is
  // still an ICL use subject to the hierarchy restrictions of 6.5.2.
  if (role == "InputPort") return {};
  bool scan = child ? kind == "ScanOutPort"
                    : (kind == "ScanInPort" || kind == "ScanMux" ||
                       kind == "OneHotScanGroup" || kind == "ScanRegister");
  bool data = child ? (kind == "DataOutPort" || kind == "ToSelectPort" ||
                       kind == "AccessLink")
                    : (kind == "DataInPort" || kind == "SelectPort" ||
                       kind == "DataRegister" || kind == "ScanRegister" ||
                       kind == "LogicSignal" || kind == "DataMux" ||
                       kind == "OneHotDataGroup" || alias);
  std::string type = role;
  if (role.compare(0, 10, "InputPort ") == 0) type = role.substr(10);
  if (type == "ScanOutPort" || type == "ScanInPort" || type == "ScanInSource" ||
      type == "ScanMux" || type == "OneHotScanGroup") {
    if (scan) return {};
    if (type == "ScanInSource") Fail(at, "invalid ScanInSource signal");
  }
  if (type == "DifferentialInvOf") {
    if (kind == "ClockPort" || kind == "ToClockPort") return {};
    Fail(at, "invalid differential clock source");
  }
  if (data) {
    if (kind != "DataMux" && RequiresControlMux(role)) {
      Fail(at, role + " data source requires a DataMux");
    }
    return {};
  }
  if (type == "ClockMux" || type == "ToClockPort" || type == "ClockPort") {
    if ((child ? (kind == "ToClockPort" || kind == "ToTCKPort")
               : (kind == "ClockPort" || kind == "TCKPort" ||
                  kind == "ClockMux")) &&
        !Property(id, "DifferentialInvOf").Size()) {
      return {};
    }
  }
  for (std::string control : {"TMSPort", "TCKPort", "TRSTPort", "ResetPort",
                              "CaptureEnPort", "UpdateEnPort", "ShiftEnPort"}) {
    if (kind != (child ? "To" + control : control)) continue;
    // Reset permits inversion. The other control productions in 6.3.12
    // require a plain signal, including the control arm of a gating mux.
    if (control != "ResetPort" && T(at - 1) == "~" &&
        (type == control || type == "To" + control || type == "DataMux")) {
      Fail(at, "inverted " + control + " control source");
    }
    if (type == control || type == "To" + control) return {};
    if (type == "DataMux" && control != "TCKPort" && control != "ShiftEnPort") {
      if (items_[receiver].properties.size() != 2) {
        Fail(at, "control DataMux requires two inputs");
      }
      return control;
    }
  }
  if (child && kind == "ToTRSTPort" &&
      (type == "ResetPort" || type == "ToResetPort")) {
    return {};
  }
  Fail(at, "invalid " + kind + " source for " + role);
}
void Validator::Ports(Id m, const Binding* local) {
  CheckEnums(m, local);
  const auto& ports = scopes_[m].ports;
  for (const std::string input : {"TMSPort", "ResetPort", "TRSTPort"}) {
    const auto& sources = ports.at(input);
    const auto outputs = ports.find("To" + input);
    if (outputs == ports.end() || outputs->second.empty()) continue;
    size_t width = 1;
    if (sources.size() == 1) {
      width = BoundRange(sources.front(), local).Width();
    } else if (sources.empty() && input != "TMSPort") {
      // Hierarchy already requires explicit sources for multiple candidates.
      // Resolve the sole child output in the actual parameter binding.
      for (const auto& [name, instance] : scopes_[m].instances) {
        const auto* child = ChildBinding(instance, local);
        if (!child) continue;
        const auto& pins = scopes_.at(child->module).ports;
        const auto& resets = pins.at("ToResetPort");
        const auto& trsts = pins.at("ToTRSTPort");
        if (input == "ResetPort" && !resets.empty()) {
          width = BoundRange(resets.front(), child).Width();
          break;
        }
        if (!trsts.empty()) {
          width = BoundRange(trsts.front(), child).Width();
          break;
        }
      }
    }
    // Scalar controls fan out. A vector has no implicit bit selection.
    if (width == 1) continue;
    for (Id output : outputs->second) {
      if (!Property(output, "Source").Size() &&
          BoundRange(output, local).Width() != width) {
        Fail(items_[output].head.begin, "ambiguous implicit To" + input +
                                            " source, specify a bit selection");
      }
    }
  }
  for (Id id : scopes_[m].objects) {
    const auto& k = decl_[id].kind;
    size_t width = BoundRange(id, local).Width();
    if (!Port(k) && k != "ScanRegister") continue;
    for (Slice s : items_[id].properties) {
      const auto& key = T(s.begin);
      Slice rhs{s.begin + 1, s.end};
      if (key == "Source") {
        Signals(m, rhs, width, k, local, id, BoundRange(id, local));
      } else if (key == "Enable" || key == "ScanInSource") {
        Signals(m, rhs, 1, key, local);
      } else if (key == "DifferentialInvOf") {
        Signals(m, rhs, width, key, local);
      } else if (key == "DefaultLoadValue" && k == "DataInPort") {
        Choice(id, rhs, local);
      }
    }
  }
}

void Validator::Logic(Id m, Id id, const Binding* local) {
  const auto& env = local ? local->env : params_[m];
  if (BoundRange(id, local).Width() != 1) {
    Fail(items_[id].head.begin, "LogicSignal width must be one");
  }
  using Expr = const LogicExpression*;
  struct Type {
    // Width is exact for sized operands. Otherwise it counts one bit
    // per unsized number and unresolved port. Required also accounts
    // for significant literal bits, including inside bitwise subtrees.
    size_t width = 1, required = 1;
    WidthSum sum;
    bool unsized = false, external = false, unknown = false;
    bool Fixed() const { return !unsized && !external; }
  };
  std::map<Expr, Type> types;
  auto fit = [&](Expr root, size_t width, size_t at) {
    if (!root) return;
    const auto& type = types.at(root);
    if (type.unsized && type.width > width) {
      Fail(at, "no width for unsized logic operand");
    }
    if (type.width > width || (type.Fixed() && type.width != width)) {
      Fail(at, "logic operand width mismatch");
    }
    if (type.required > width) Fail(at, "number truncates significant bits");
    if (type.external) EqualWidth(type.sum, {width, {}}, at);
  };
  std::vector<std::pair<Expr, bool>> stack{{items_[id].logic, false}};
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
        Range external;
        auto ref = ResolveSignal(m, s, false, local, &external);
        if (ref) {
          CheckDataBus(m, *ref, s.begin, local);
          Source(*ref, s.begin, "LogicSignal", local);
          result.width = ref->range.Width();
        } else {
          result.external = !external.indexed;
          result.width = external.Width();
          auto path = SignalPath(s.begin, s.end);
          External(result.sum, m, local, path, external);
          ExternalUse(m, local, path, external, s.begin, "LogicSignal");
        }
        result.required = result.width;
      } else {
        auto v = Atom(s, env);
        if (v.string) Fail(s.begin, "numeric logic operand required");
        result.width = v.width ? v.width : 1;
        result.required = v.width ? v.width : RequiredBits(v);
        result.unknown = v.unknown;
        result.unsized = !v.width;
        if (result.unsized) AllowGrowth(result.sum);
      }
      result.sum.base = result.required;
      continue;
    }
    auto& left = types[expr->left];
    auto& right = types[expr->right];
    const bool unknown = left.unknown || (!comparison && right.unknown);
    if (choice) {
      auto owner = Tokens(expr->left->span);
      if (expr->left->operation != "reference" ||
          Find(owner, "[") != owner.end) {
        Fail(s.begin, "RefEnum requires a single unranged signal");
      }
      auto ref = ResolveSignal(m, owner, false, local);
      if (ref) {
        if (!ref->additional.empty()) {
          Fail(s.begin, "RefEnum requires a single unranged signal");
        }
        EnumMember(ref->id, Tokens(expr->right->span));
      }
    } else if (op == ",") {
      if (left.unsized && right.unsized) {
        Fail(s.begin, "multiple unsized logic operands");
      }
      if (right.required > SIZE_MAX - left.required) {
        Fail(s.begin, "logic width overflow");
      }
      result.width = left.width + right.width;
      result.required = left.required + right.required;
      result.external = left.external || right.external;
      result.unsized = left.unsized || right.unsized;
      result.sum = std::move(left.sum);
      result.sum.Append(std::move(right.sum));
    } else if (op == "&&" || op == "||" || op == "!") {
      fit(expr->left, 1, s.begin);
      fit(expr->right, 1, s.begin);
    } else if (!expr->right) {
      if (op == "~") {
        if (left.unsized) Fail(s.begin, "unsized logic inversion");
        result = std::move(left);
      } else {
        if (left.unsized) {
          Fail(s.begin, "cannot infer unsized reduction operand");
        }
      }
    } else if (left.Fixed() || right.Fixed()) {
      const auto width = left.Fixed() ? left.width : right.width;
      fit(left.Fixed() ? expr->right : expr->left, width, s.begin);
      if (!comparison) result.width = result.required = width;
    } else {
      if (comparison && left.unsized && right.unsized) {
        Fail(s.begin, "cannot infer unsized operand widths");
      }
      EqualWidth(left.sum, right.sum, s.begin);
      if (!comparison) {
        // Both sides describe the same result. Carry the shorter sum up
        // the tree so a long chain never recopies a large operand.
        result.width = std::max(left.width, right.width);
        result.required = std::max(left.required, right.required);
        result.unsized = left.unsized && right.unsized;
        result.external = left.external || right.external;
        result.sum = std::move(left.sum.terms.size() <= right.sum.terms.size()
                                   ? left.sum
                                   : right.sum);
      }
    }
    if (result.Fixed()) result.sum.base = result.required;
    result.unknown = unknown;
  }
  fit(items_[id].logic, 1, items_[id].head.begin);
  if (items_[id].logic && types[items_[id].logic].unknown) {
    Fail(items_[id].head.begin, "unknown logic digits outside comparison");
  }
}

void Validator::Mux(Id m, Id id, const Binding* local) {
  Slice h = items_[id].head;
  auto selector = Find({h.begin + 2, h.end}, "SelectedBy");
  auto select = Signals(m, {selector + 1, h.end}, {}, "selector", local, id);
  auto width = select.width;
  const auto& env = local ? local->env : params_[m];
  // All codes share the selector width. If the selector is external, the
  // first fully sized code constrains even the unsized codes preceding it.
  std::vector<Slice> pending;
  size_t minimum = 0;
  // A fully known literal selector chooses the first matching arm.
  // Compare codes with X as a wildcard, retaining source order.
  std::optional<BitView> literal;
  if (decl_[id].kind == "DataMux" && width &&
      (items_[id].properties.size() == 2 ||
       scopes_[m].ports.count("ToShiftEnPort"))) {
    Slice key{selector + 1, h.end};
    bool numeric = true;
    for (size_t i = key.begin; i < key.end; ++i) {
      if (Name(T(i))) numeric = false;
    }
    if (numeric) {
      auto value = Constant(key, env, width);
      if (!value.unknown) literal = value.pattern;
    }
  }
  SelectedArm current{};
  auto code = [&](Slice s) {
    try {
      auto value = Constant(s, env, width, !width, &minimum);
      if (literal) {
        const auto match = patterns_.Compare(*literal, value.pattern, *width,
                                             false, nullptr, &constant_budget_);
        if (match == Comparison::kIncomplete) literal.reset();
        if (match == Comparison::kEqual || match == Comparison::kUnknown) {
          selected_arms_[{id, local}] = current;
          literal.reset();
        }
      }
      if (!width) {
        if (value.string) Fail(s.begin, "numeric value required");
        if (!value.width) {
          pending.push_back(s);
        } else if (value.width < select.minimum) {
          Fail(s.begin, "width below selector minimum");
        } else if (!ConstrainWidth(value.width - select.minimum,
                                   select.increments)) {
          Fail(s.begin, "width incompatible with repeated selector signals");
        } else {
          width = value.width;
        }
      }
    } catch (const std::runtime_error& error) {
      Fail(s.begin, "mux code " + std::string(error.what()));
    }
  };
  auto& kind = decl_[id].kind;
  size_t arm = 0;
  for (auto s : items_[id].properties) {
    size_t colon = Find(s, ":");
    current = {arm, {colon + 1, s.end}};
    for (size_t start = s.begin; start < colon;) {
      size_t last = Find({start, colon}, "|");
      code({start, last});
      start = last + 1;
    }
    Signals(m, {colon + 1, s.end}, BoundRange(id, local).Width(), kind, local,
            id, {}, nullptr, nullptr, nullptr, false, arm++);
  }
  if (width) {
    for (auto s : pending) code(s);
    if (!select.sum.terms.empty()) {
      EqualWidth(select.sum, {*width, {}}, selector + 1);
    }
  } else if (!select.sum.terms.empty() && minimum > select.minimum) {
    // Without a sized code the selector must still fit the largest code.
    WidthSum required{minimum, {}};
    AllowGrowth(required);
    EqualWidth(select.sum, required, selector + 1);
  }
}

void Validator::CheckMux(Id id, const Binding* local, const MuxUses& uses) {
  const auto at = items_[id].head.begin;
  std::map<std::string, int> outputs;
  auto selected = selected_arms_.find({id, local});
  MuxInput active[2];
  for (auto it = uses.begin(); it != uses.end(); ++it) {
    const auto pos = it->first;
    for (const auto& [role, delta] : it->second.outputs) {
      if (!(outputs[role] += delta)) outputs.erase(role);
    }
    auto next = std::next(it);
    if (next == uses.end()) break;
    const auto width = next->first - pos;
    for (size_t arm : {0, 1}) {
      const auto& input = it->second.inputs[arm];
      if (input.end) active[arm] = input;
      if (active[arm].end <= pos) active[arm] = {};
    }
    const auto& control =
        active[0].control.empty() ? active[1].control : active[0].control;
    const auto& other = active[0].control.empty() ? active[0] : active[1];
    if (control.empty()) {
      // A literal zero arm suppresses an enable. A second known literal
      // cannot supply the required capture or update control.
      if (active[0].literal && active[1].literal &&
          (outputs.count("InputPort CaptureEnPort") ||
           outputs.count("InputPort UpdateEnPort")) &&
          (patterns_.Compare(*active[0].literal, {}, width) ==
               Comparison::kEqual ||
           patterns_.Compare(*active[1].literal, {}, width) ==
               Comparison::kEqual)) {
        Fail(at, "enable DataMux requires a matching control input");
      }
      if ((items_[id].properties.size() != 2 ||
           (active[0].end && active[1].end)) &&
          std::any_of(outputs.begin(), outputs.end(), [](const auto& out) {
            return RequiresControlMux(out.first);
          })) {
        Fail(at, "DataMux requires a matching control input");
      }
    } else {
      if (!other.control.empty()) Fail(at, "DataMux requires one control arm");
      if (outputs.empty() ||
          std::any_of(outputs.begin(), outputs.end(), [&](const auto& out) {
            return out.first != "InputPort" &&
                   out.first != "InputPort " + control &&
                   out.first != "To" + control;
          })) {
        Fail(at, "DataMux with " + control +
                     " input must drive the corresponding control");
      }
      // A fixed selector that always picks the data arm can never pass
      // the required control, regardless of downstream scheduling.
      if (selected != selected_arms_.end() &&
          (outputs.count("InputPort " + control) ||
           outputs.count("To" + control)) &&
          active[selected->second.index].control.empty()) {
        Fail(at, "DataMux cannot select the required " + control + " input");
      }
      if (other.end &&
          (control == "CaptureEnPort" || control == "UpdateEnPort") &&
          (!other.literal || patterns_.Compare(*other.literal, {}, width) !=
                                 Comparison::kEqual)) {
        Fail(at, "enable DataMux requires constant zero");
      }
    }
    for (auto& input : active) {
      if (input.literal) input.literal = input.literal->Skip(width);
    }
  }
}

void Validator::CheckShifts(Id m, const Binding* local, bool expand,
                            Bits bits) {
  const auto& scope = scopes_.at(m);
  if (!scope.has_shift_output) return;
  const auto& env = local ? local->env : params_[m];
  std::function<Bit(Slice, size_t)> signal;
  auto logic = [&](auto&& self, const LogicExpression* expr,
                   size_t depth) -> Bit {
    if (!expr || !depth || !constant_budget_) return {};
    --constant_budget_;
    const auto& op = expr->operation;
    if (!expr->left) return signal(Tokens(expr->span), depth - 1);
    if (op == "," || op == "==" || op == "!=" || op == "?:") return {};
    auto a = self(self, expr->left, depth - 1);
    if (!expr->right) {
      if (a && (op == "~" || op == "!")) return !*a;
      return {};
    }
    auto b = self(self, expr->right, depth - 1);
    if (op == "|" || op == "||") {
      if (a == true || b == true) return true;
      if (a && b) return false;
    } else if (op == "&" || op == "&&") {
      if (a == false || b == false) return false;
      if (a && b) return true;
    } else if (op == "^" && a && b) {
      return *a != *b;
    }
    return {};
  };
  signal = [&](Slice s, size_t depth) -> Bit {
    if (!depth || !s.Size() || s.Size() > constant_budget_) return {};
    constant_budget_ -= s.Size();
    if (Find(s, ",") != s.end) return {};
    bool invert = T(s.begin) == "~";
    if (invert) ++s.begin;
    if (!Name(T(s.begin))) {
      auto v = Atom(s, env);
      if (v.width > 1 || !v.integer || v.unknown || *v.integer > 1) return {};
      return static_cast<bool>(*v.integer) != invert;
    }
    if (s.Size() != 1) return {};
    auto found = scope.signals.find(T(s.begin));
    if (found == scope.signals.end() || found->second.size() != 1) return {};
    Id id = found->second.front();
    if (BoundRange(id, local).Width() != 1) return {};
    // A pending entry also breaks cycles without assuming a value.
    auto [it, fresh] = bits.try_emplace(id);
    if (fresh) {
      if (auto* expr = items_[id].logic) {
        it->second = logic(logic, expr, depth - 1);
      } else if (auto arm = selected_arms_.find({id, local});
                 arm != selected_arms_.end()) {
        it->second = signal(arm->second.source, depth - 1);
      }
    }
    if (!it->second) return {};
    return *it->second != invert;
  };
  if (!expand) {
    if (auto shifts = scope.ports.find("ToShiftEnPort");
        shifts != scope.ports.end()) {
      for (Id id : shifts->second) {
        if (!constant_budget_) return;
        --constant_budget_;
        auto s = Property(id, "Source");
        if (s.Size() && BoundRange(id, local).Width() == 1 &&
            signal({s.begin + 1, s.end}, 64) == true) {
          Fail(s.begin + 1, "ToShiftEnPort tied high");
        }
      }
    }
    return;
  }
  for (const auto& [name, id] : scope.instances) {
    if (!constant_budget_) break;
    --constant_budget_;
    auto* child = ChildBinding(id, local);
    if (!child) continue;
    const auto& target = scopes_.at(child->module);
    if (!target.has_shift_output) continue;
    auto* bound = child->env.empty() ? nullptr : child;
    Bits inputs;
    for (auto s : items_[id].properties) {
      if (!constant_budget_) return;
      --constant_budget_;
      if (T(s.begin) != "InputPort" || T(s.begin + 2) != "=") continue;
      const auto& group = target.signals.at(T(s.begin + 1));
      if (group.size() != 1 || BoundRange(group.front(), bound).Width() != 1) {
        continue;
      }
      auto value = signal({s.begin + 3, s.end}, 64);
      if (value) inputs.emplace(group.front(), value);
    }
    if (!inputs.empty()) {
      auto [it, fresh] =
          shift_inputs_.emplace(child->module, bound, std::move(inputs));
      if (fresh) next_shifts_.push_back(&*it);
    }
  }
}

void Validator::Callback(Id id, Slice s, const Parameters& env) {
  const auto& args = callback_args_.at(s.begin);
  size_t end = args.empty() ? s.end : args.front().begin;
  for (size_t i = s.begin + 1; i < end; ++i) {
    if (T(i)[0] == '$' &&
        Lookup(env, T(i).substr(1), i).spelling != Spelling::kIdentifier) {
      Fail(i, "invalid callback identifier");
    }
  }
  for (auto arg : args) {
    const auto& token = T(arg.begin);
    if (token == "<D>" && T(s.begin) == "ReadCallBack" &&
        !Property(id, "ReadDataSource").Size()) {
      Fail(arg.begin, "ReadCallBack <D> requires ReadDataSource");
    }
    if (token != "<R>" && token != "<D>") Atom(arg, env);
  }
}

void Validator::Primitives(Id m, const Binding* local) {
  for (Id id : scopes_[m].objects) {
    auto& k = decl_[id].kind;
    if (k == "LogicSignal") Logic(m, id, local);
    if (k == "ClockMux" || k == "DataMux" || k == "ScanMux") Mux(m, id, local);
    if (k != "ScanRegister" && k != "DataRegister") continue;
    auto at = items_[id].head.begin;
    if (k == "ScanRegister" && !Property(id, "ScanInSource").Size()) {
      Fail(at, "ScanRegister requires ScanInSource");
    }
    if (k == "DataRegister" && decl_[id].parent != static_cast<int>(m) &&
        !Property(id, "AddressValue").Size()) {
      Fail(at, "nested DataRegister requires AddressValue");
    }
    std::optional<Value> load, reset;
    for (auto s : items_[id].properties) {
      const auto& name = T(s.begin);
      Slice rhs{s.begin + 1, s.end};
      if (name == "ResetValue") {
        if (scopes_[m].ambiguous_reset) {
          Fail(s.begin, "ambiguous ResetPort for " + k);
        }
        reset = Choice(id, rhs, local);
        resets_[local][id] = *reset;
      } else if (name == "DefaultLoadValue") {
        load = Choice(id, rhs, local);
      } else if (name == "ReadCallBack" || name == "WriteCallBack") {
        Callback(id, s, local ? local->env : params_[m]);
      } else if (name == "WriteEnSource") {
        Signals(m, rhs, 1, name, local);
      } else if (name == "WriteDataSource" || name == "CaptureSource" ||
                 name == "ReadDataSource") {
        if (name == "CaptureSource" && rhs.Size() == 1 &&
            !decl_[id].ref_enum.empty() &&
            members_[Enum(id, s.begin)].count(T(rhs.begin))) {
          continue;
        }
        Signals(m, rhs, BoundRange(id, local).Width(), name, local);
      }
    }
    if (load && reset) {
      const auto at = Property(id, "DefaultLoadValue").begin;
      const bool known = !load->unknown && !reset->unknown;
      auto order = patterns_.Compare(load->pattern, reset->pattern, load->width,
                                     known, known ? nullptr : &load_budget_);
      if (order == Comparison::kIncomplete) {
        if (!incomplete_load_) incomplete_load_ = at;
      } else if (order != Comparison::kEqual && order != Comparison::kUnknown) {
        Fail(at, "DefaultLoadValue conflicts with ResetValue");
      }
    }
  }
}

void Validator::CheckSelections() {
  for (const auto& [reg, receiver, bits, dest, at, offset, binding,
                    destination_binding] : selections_) {
    const auto& resets = resets_[binding];
    const auto reset = resets.find(reg);
    if (reset != resets.end() && !reset->second.unknown) continue;
    const auto full = BoundRange(reg, binding);
    auto check = [&, at = at](Range selected) {
      if (reset != resets.end()) {
        size_t pos = full.left < full.right ? full.right - selected.High()
                                            : selected.Low() - full.right;
        if (patterns_.Known(reset->second.pattern.Skip(pos),
                            selected.Width())) {
          return;
        }
      }
      Fail(at, "ScanRegister selector requires a known ResetValue");
    };
    if (decl_[receiver].kind == "ScanMux") {
      check(bits);
      continue;
    }
    // Match the part of the destination actually used by a ScanInterface.
    Range driven{dest.At(offset), dest.At(offset + bits.Width() - 1), true};
    const auto& intervals =
        interface_selects_[{destination_binding, SignalGroup(receiver)}];
    for (auto it = intervals.lower_bound(driven.Low()); it != intervals.end();
         ++it) {
      auto low = std::max(it->second, driven.Low());
      auto high = std::min(it->first, driven.High());
      if (low <= high) {
        auto first =
            driven.left < driven.right ? low - driven.left : driven.left - high;
        check({bits.At(first), bits.At(first + high - low), true});
      }
      if (it->first >= driven.High()) break;
    }
  }
}

const Validator::InterfaceInputs& Validator::Interface(Id m, Id id,
                                                       const Binding* local) {
  auto [entry, fresh] = interface_inputs_.try_emplace({local, id});
  auto& inputs = entry->second;
  if (!fresh) return inputs;
  auto& scope = scopes_[m];
  std::map<std::string, size_t> count;
  std::map<std::string, std::map<size_t, size_t>> used;
  auto at = items_[id].head.begin;
  const bool chains = !items_[id].children.empty();
  std::optional<size_t> missing_load;
  auto collect = [&](Id group) {
    size_t in = 0, out = 0;
    bool has_load = false;
    for (Slice s : items_[group].properties) {
      if (T(s.begin) == "DefaultLoadValue") {
        has_load = true;
        // The reset scan length is unknown here. Still check every term
        // against this instance's parameters before deferring its sizing.
        const auto& env = local ? local->env : params_[m];
        if (Constant({s.begin + 1, s.end}, env, {}, true).string) {
          Fail(s.begin + 1, "numeric DefaultLoadValue required");
        }
        continue;
      }
      if (T(s.begin) != "Port") continue;
      auto ref = ResolveSignal(m, {s.begin + 1, s.end}, false, local);
      if (!ref) continue;
      auto& bits = used[decl_[ref->id].name];
      auto next = bits.upper_bound(ref->range.High());
      if (next != bits.begin() && std::prev(next)->second >= ref->range.Low()) {
        Fail(s.begin, "duplicate chain or interface port");
      }
      bits[ref->range.Low()] = ref->range.High();
      // A single Port can select several declarations (§6.4.5). Count
      // each selected port even when adjacent ranges share a function.
      ref->Parts([&](Id part, Range range) {
        const auto& k = decl_[part].kind;
        if (k == "ScanInPort") inputs.scans.emplace_back(part, range);
        if (k == "ScanOutPort") inputs.scan_output = true;
        if (k == "SelectPort" || k == "ToSelectPort") {
          auto low = range.Low();
          auto high = range.High();
          if (k == "SelectPort") {
            inputs.selects.emplace_back(part, Range{low, high, true});
          }
          auto& intervals = interface_selects_[{local, SignalGroup(part)}];
          // Different interfaces may select overlapping pieces of one
          // bus. Keep disjoint intervals for the reset lookup by high bit.
          auto it = intervals.lower_bound(low);
          while (it != intervals.end() && it->second <= high) {
            low = std::min(low, it->second);
            high = std::max(high, it->first);
            it = intervals.erase(it);
          }
          intervals.emplace_hint(it, high, low);
        }
        bool scan = k == "ScanInPort" || k == "ScanOutPort";
        if (group != id && !scan) Fail(s.begin, "chain requires scan ports");
        if (chains && group == id && scan) {
          Fail(s.begin, "scan port outside chain");
        }
        if (!Port(k)) Fail(s.begin, "invalid ScanInterface port");
        if (k == "ScanInPort") ++in;
        if (k == "ScanOutPort") ++out;
        ++count[k];
      });
    }
    if (group != id && (in != 1 || out != 1)) {
      Fail(items_[group].head.begin,
           "chain requires one scan input and output");
    }
    if (!has_load && !missing_load && (group != id || !chains)) {
      missing_load = items_[group].head.begin;
    }
  };
  collect(id);
  for (Id chain : items_[id].children) collect(chain);
  auto in = count["ScanInPort"], out = count["ScanOutPort"];
  bool tap = count["ToTMSPort"] || count["TMSPort"];
  auto controls = [&](const std::string& prefix) {
    return count[prefix + "TMSPort"] || count[prefix + "SelectPort"] ||
           count[prefix + "ShiftEnPort"] || count[prefix + "CaptureEnPort"] ||
           count[prefix + "UpdateEnPort"] || count[prefix + "ResetPort"] ||
           count[prefix + "TCKPort"];
  };
  // Without explicit controls only a host can have a single endpoint.
  // When both implicit shifts fit a pair, Tessent 2026.2 treats it as a
  // client (R03). An explicit outgoing control selects a host instead.
  bool host = controls("To");
  if (!host && !controls("") && scope.ports["ToShiftEnPort"].size() == 1 &&
      (!in || !out || scope.ports["ShiftEnPort"].size() != 1)) {
    host = true;
  }
  std::string prefix = host ? "To" : "";
  if (host ? (chains || in > 1 || out > 1 || (!in && !out))
           : (!in || in != out || (in > 1 && !chains))) {
    Fail(at, "invalid ScanInterface chain pairing");
  }
  if (!tap && !count[prefix + "SelectPort"] && !count[prefix + "ShiftEnPort"] &&
      scope.ports[prefix + "ShiftEnPort"].size() != 1) {
    Fail(at, "ScanInterface requires shift or select control");
  }
  for (const auto& [k, n] : count) {
    if (!n || k == "ScanInPort" || k == "ScanOutPort") continue;
    if (!tap && k == prefix + "SelectPort") continue;
    if (n == 1 &&
        (k == prefix + "TCKPort" ||
         (tap ? (k == prefix + "TMSPort" || k == prefix + "TRSTPort")
              : (k == prefix + "ShiftEnPort" || k == prefix + "UpdateEnPort" ||
                 k == prefix + "CaptureEnPort" ||
                 k == prefix + "ResetPort")))) {
      continue;
    }
    Fail(at, "invalid ScanInterface control " + k);
  }
  if (scope.black_box && !host && !tap && !missing_client_load_) {
    missing_client_load_ = missing_load;
  }
  return inputs;
}

void Validator::Link(Id m, Id id) {
  auto& outputs = active_signals_[id];
  bool interfaces = false;
  for (auto s : items_[id].properties) {
    if ((T(s.begin) == "ScanInterface" || T(s.begin) == "ActiveSignals") &&
        s.end < tokens_.size() && T(s.end) == "{") {
      interfaces = T(s.begin) == "ScanInterface";
      continue;
    }
    if (s.end == tokens_.size() || T(s.end) != ";") continue;
    if (!interfaces) {
      if (s.Size() == 2 && T(s.begin) == "BSDLEntity") continue;
      auto bits = Bounds({s.begin + 1, s.end}, params_[m]);
      auto [it, added] = outputs.emplace(T(s.begin), bits);
      if (added) continue;
      auto& range = it->second;
      if (range.indexed != bits.indexed) {
        Fail(s.begin, "scalar/indexed ActiveSignal conflict");
      }
      // Instructions can assert different bits of one output. Match the
      // TAP model's full extent without allocating a per-bit mask.
      const auto low = std::min(range.Low(), bits.Low());
      const auto high = std::max(range.High(), bits.High());
      range = range.left < range.right ? Range{low, high, range.indexed}
                                       : Range{high, low, range.indexed};
      continue;
    }
    const auto& instances = scopes_[m].instances;
    auto it = instances.find(T(s.begin));
    if (it == instances.end()) {
      Fail(s.begin, "unknown AccessLink interface instance");
    }
    auto b = bindings_.find(it->second);
    if (b == bindings_.end()) {
      if (s.Size() == 3) ExternalMember(it->second, s.end - 1, true);
      continue;
    }
    auto& child = scopes_[b->second->module];
    const auto& table = child.interfaces;
    auto& selected = linked_interfaces_[it->second];
    auto f = table.begin();
    if (s.Size() == 1) {
      if (table.empty()) {
        if (child.ports["ScanInPort"].size() != 1 ||
            child.ports["ScanOutPort"].size() != 1) {
          Fail(s.begin, "AccessLink requires a single scan pair");
        }
        continue;
      }
      if (table.size() > 1) Fail(s.begin, "ambiguous AccessLink interface");
    } else {
      f = table.find(T(s.end - 1));
    }
    if (f == table.end() || items_[f->second].children.size() > 1) {
      Fail(s.begin, "invalid AccessLink interface or chain count");
    }
    selected.insert(f->second);
  }
}
void Validator::Addressable(Id m, const Binding* local) {
  auto bus_width = [&](const std::string& kind) {
    size_t total = 0;
    for (Id port : scopes_[m].ports[kind]) {
      size_t width = BoundRange(port, local).Width();
      if (width > SIZE_MAX - total) {
        Fail(items_[port].head.begin, kind + " width overflow");
      }
      total += width;
    }
    return total;
  };
  size_t addresses = bus_width("AddressPort");
  size_t data = bus_width("DataInPort");
  if (!scopes_[m].addressed) return;
  auto& summary = addresses_[{m, local}];
  summary.width = addresses;
  // §6.4.6.6(c) numbers the last bit of the last declaration zero.
  size_t offset = data;
  for (Id port : scopes_[m].ports["DataInPort"]) {
    offset -= BoundRange(port, local).Width();
    summary.data_offsets[port] = offset;
  }
  auto require_data = [&](size_t low, size_t high, Id child) {
    if (high >= data) {
      Fail(items_[child].head.begin,
           "register exceeds logical DataInPort width");
    }
    summary.data_required.push_back({low, high, true});
  };
  auto inherit = [&](Id group, Id child, const Addresses& source,
                     const Binding* binding) {
    if (source.data_required.empty()) return;
    // Subtract only the explicitly supplied bits. Unconnected bits keep
    // their logical positions across every level of the hierarchy.
    std::vector<Range> wired;
    for (auto [port, selected] : summary.explicit_data[child]) {
      auto full = BoundRange(port, binding);
      auto low = std::max(full.Low(), selected.Low());
      auto high = std::min(full.High(), selected.High());
      size_t first =
          source.data_offsets.at(port) +
          (full.left < full.right ? full.right - high : low - full.right);
      wired.push_back({first, first + (high - low), true});
    }
    Coalesce(wired);
    auto it = wired.begin();
    for (auto bits : source.data_required) {
      if (!AddressBudget(group)) break;
      auto low = bits.Low();
      while (it != wired.end() && it->Low() <= bits.High()) {
        if (low < it->Low()) require_data(low, it->Low() - 1, child);
        low = std::max(low, it->High() + 1);
        if (low > bits.High()) break;
        ++it;
      }
      if (low <= bits.High()) require_data(low, bits.High(), child);
    }
  };
  Id forwarded = decl_.size();
  const auto& env = local ? local->env : params_[m];
  // Use a common zero-extended width even if this fragment has no bus.
  const size_t width = addresses ? addresses : SIZE_MAX;
  // Compare the actual bits only when assigning an address. A wide pair
  // can travel together through many groups in the same binding.
  auto less = [&](BitView a, BitView b) {
    return patterns_.Compare(a, b, width, true) == Comparison::kLess;
  };
  std::map<BitView, Id, decltype(less)> codes(less);
  std::map<BitView, Id> known;
  auto remember = [&](Id reg, BitView bits) {
    auto [it, added] = known.try_emplace(bits);
    if (added) it->second = codes.try_emplace(bits, codes.size()).first->second;
    summary.registers.emplace(reg, Addresses::Address{bits, it->second});
  };
  std::map<std::pair<Id, Id>, Id> seen;
  struct Transfer {
    AddressSource source;
    Contribution contribution;
    Id reg, group;
  };
  std::vector<Transfer> work;
  auto send = [&](AddressSource source, Contribution bits, Id reg, Id group) {
    if (summary.routes.count(source)) {
      work.push_back({source, bits, reg, group});
    }
  };
  auto contribute = [&](Id group, Id reg, size_t at) {
    auto key = std::make_pair(group, summary.registers.at(reg).code);
    auto [it, added] = seen.emplace(key, reg);
    if (!added && it->second != reg) {
      Fail(at, "duplicate AddressValue in OneHotDataGroup");
    }
    if (added) send({SIZE_MAX, group}, {BoundRange(group, local)}, reg, group);
  };
  for (Id group : items_[m].children) {
    if (decl_[group].kind != "OneHotDataGroup") continue;
    for (Id child : items_[group].children) {
      Slice address = Property(child, "AddressValue");
      if (!address.Size()) continue;
      Slice rhs{address.begin + 1, address.end};
      if (decl_[child].kind == "Instance") {
        // The offset belongs to the parent, even for an external child.
        auto offset = Constant(rhs, env);
        if (offset.string) Fail(rhs.begin, "numeric value required");
        const auto* b = ChildBinding(child, local);
        if (!b) continue;
        auto found = addresses_.find({b->module, b->env.empty() ? nullptr : b});
        if (found == addresses_.end()) continue;
        const auto& source = found->second;
        // The write path is implicit even for private registers that do
        // not contribute to an output, and independent of the address.
        inherit(group, child, source, b->env.empty() ? nullptr : b);
        if (!addresses || summary.separate_address.count(child) ||
            !source.width || source.registers.empty()) {
          continue;
        }
        if (!offset.width) offset = Constant(rhs, env, width);
        if (offset.unknown) continue;
        // Two instances of one binding are distinct addressable objects.
        // Multiple outputs of one physical register are a single contributor.
        for (const auto& entry : source.registers) {
          if (!AddressBudget(group)) break;
          bool overflow = false;
          auto sum = patterns_.Add({source.width, entry.second.bits},
                                   {offset.width, offset.pattern}, width,
                                   address_budget_, overflow);
          if (!sum) {
            AddressBudget(group);
            break;
          }
          if (overflow) {
            Fail(address.begin,
                 "computed address exceeds logical AddressPort width");
          }
          // An unexported register must fit its effective address bus
          // but it does not compete for this parent's read group.
          const Id physical = forwarded++;
          remember(physical, *sum);
          auto outputs = source.outputs.find(entry.first);
          if (outputs != source.outputs.end()) {
            contribute(group, physical, address.begin);
            for (const auto& [port, slice] : outputs->second) {
              if (!AddressBudget(group)) break;
              send({child, port}, slice, physical, group);
            }
          }
        }
        continue;
      }
      if (decl_[child].kind != "DataRegister") continue;
      require_data(0, BoundRange(child, local).Width() - 1, child);
      auto value = Constant(rhs, env);
      if (addresses &&
          (value.width > addresses ||
           (value.integer && (*value.integer & ~Mask(addresses))))) {
        Fail(address.begin, "AddressValue exceeds logical AddressPort width");
      }
      if (!value.width) value = Constant(rhs, env, width);
      if (value.unknown) continue;
      if (value.width < width) {
        value.pattern =
            patterns_.Join({{value.width, value.pattern}, {width, {}}});
      }
      remember(child, value.pattern);
      contribute(group, child, address.begin);
      send({SIZE_MAX, child}, {BoundRange(child, local)}, child, group);
    }
  }
  Coalesce(summary.data_required);
  // Forward each distinct register once per group, even through diamonds
  // or cycles. A long chain can collect a new register at every level.
  while (!work.empty()) {
    auto [source, contribution, reg, group] = work.back();
    work.pop_back();
    auto [bits, guaranteed] = contribution;
    for (const auto& route : summary.routes.at(source)) {
      if (!AddressBudget(group)) return;
      const auto& from = route.selected;
      auto low = std::max(bits.Low(), from.Low());
      auto high = std::min(bits.High(), from.High());
      if (low > high) continue;
      // A contiguous source can shift within this span. Its smallest
      // overlap with the selection occurs at one of the two extremes.
      size_t lost = std::max(low - bits.Low(), bits.High() - high);
      if (lost >= guaranteed) continue;
      const auto target = route.target;
      if (decl_[target].kind == "OneHotDataGroup") {
        contribute(target, reg, items_[target].head.begin);
        continue;
      }
      // Retain the selected interval across reversed slices and aliases.
      size_t begin =
          from.left < from.right ? low - from.left : from.left - high;
      size_t shift = route.driven.Width() - from.Width();
      Contribution slice{{route.driven.At(begin),
                          route.driven.At(begin + (high - low) + shift), true},
                         std::min(guaranteed - lost, high - low + 1)};
      if (decl_[target].kind == "Alias") {
        send({SIZE_MAX, target}, slice, reg, group);
      } else {
        summary.outputs[reg].emplace_back(target, slice);
      }
    }
  }
}

// Resolve fully disabled child slices before joining adjacent terms. A
// constant forwarded through another module is still a disabled driver.
void Validator::NormalizeDrivers(Drivers& drivers) {
  auto previous = drivers.end();
  for (auto it = drivers.begin(); it != drivers.end(); ++it) {
    auto& driver = it->second;
    auto& source = driver.source;
    auto width = source.bits.Width();
    if (source.port != SIZE_MAX) {
      const auto& child = output_sources_.at({source.port, source.binding});
      auto full = BoundRange(source.port, source.binding);
      auto pos = full.left < full.right ? source.bits.Low() - full.left
                                        : full.left - source.bits.High();
      auto part = child.upper_bound(pos);
      if (part == child.end() || part->second.source.port != SIZE_MAX ||
          part->first < pos + width ||
          part->first - part->second.source.bits.Width() + part->second.shift >
              pos) {
        continue;
      }
      source.port = SIZE_MAX;
    }
    if (previous != drivers.end() && it->first - previous->first == width) {
      // A moving boundary inside one disabled run cannot expose an enabled
      // bit. Keep the first driver's latest start and the last one's end.
      driver.shift = previous->second.shift;
      width += previous->second.source.bits.Width();
      source.bits = {0, width - 1, true};
      drivers.erase(previous);
    }
    previous = it;
  }
}

// A group may fit on either side of a moving disabled slice. Between
// several such slices it must also fit in a gap. Store range maxima so
// overlapping group queries cost logarithmic time, independent of bus width.
void Validator::MovingDrivers::Index(const Drivers& drivers) {
  size_t block = 0;
  for (const auto& [end, driver] : drivers) {
    if (!driver.shift || driver.source.port != SIZE_MAX) continue;
    auto begin = end - driver.source.bits.Width();
    shift = std::max(shift, driver.shift);
    // An unknown intervening port can expand. Leave that gap unresolved.
    gaps.push_back(disabled.empty() || driver.block != block
                       ? SIZE_MAX
                       : begin - disabled.back().end);
    disabled.push_back({begin, end});
    block = driver.block;
  }
  size_t n = gaps.size();
  gaps.insert(gaps.begin(), n, 0);
  for (size_t i = n; i > 1; --i) {
    gaps[i - 1] = std::max(gaps[2 * i - 2], gaps[2 * i - 1]);
  }
}

bool Validator::MovingDrivers::Blocks(size_t low, size_t end) const {
  if (low >= end || end <= shift) return false;
  // The first obstacle at zero shift and the last one at maximum shift
  // bound all candidate gaps. One unavoidable driver is checked separately.
  auto right =
      std::upper_bound(disabled.begin(), disabled.end(), low,
                       [](size_t pos, Span span) { return pos < span.end; });
  auto left =
      std::lower_bound(disabled.begin(), disabled.end(), end - shift,
                       [](Span span, size_t pos) { return span.begin < pos; });
  if (right == disabled.end() || left == disabled.begin() || left > right) {
    return false;
  }
  size_t i = disabled.size() + (left - disabled.begin());
  size_t j = disabled.size() + (right - disabled.begin()) + 1;
  while (i < j) {
    if ((i & 1) && gaps[i++] >= end - low) return false;
    if ((j & 1) && gaps[--j] >= end - low) return false;
    i /= 2;
    j /= 2;
  }
  return true;
}

// Follow just the selected slices after all parameter bindings have been
// connected. A declaration may be used at different widths or with different
// source indices. Sharing a check is safe only within the same binding.
void Validator::CheckEnables() {
  if (group_outputs_.empty()) return;
  std::map<const Drivers*, MovingDrivers> moving;
  if (moving_outputs_) {
    for (auto m = module_order_.rbegin(); m != module_order_.rend(); ++m) {
      for (Drivers* drivers : scopes_[*m].outputs) {
        NormalizeDrivers(*drivers);
        MovingDrivers index;
        index.Index(*drivers);
        if (index.disabled.size() > 1) {
          moving.emplace(drivers, std::move(index));
        }
      }
    }
  }
  std::set<std::tuple<Id, const Binding*, size_t, size_t>> seen;
  while (!group_outputs_.empty()) {
    auto [use, at, latest_start, earliest_end] = group_outputs_.back();
    group_outputs_.pop_back();
    if (use.port == SIZE_MAX) Fail(at, "group port lacks Enable");
    if (Property(use.port, "Enable").Size()) continue;
    auto sources = output_sources_.find({use.port, use.binding});
    if (sources == output_sources_.end()) Fail(at, "group port lacks Enable");
    const auto full = BoundRange(use.port, use.binding);
    const bool ascending = full.left < full.right;
    const size_t offset =
        ascending ? use.bits.Low() - full.left : full.left - use.bits.High();
    const bool reverse = ascending != (use.bits.left < use.bits.right);
    const size_t width = use.bits.Width();
    size_t low = offset + (reverse ? width - earliest_end : latest_start);
    size_t end = offset + (reverse ? width - latest_start : earliest_end);
    if (!seen.emplace(use.port, use.binding, low, end).second) continue;
    auto& drivers = sources->second;
    auto holes = literal_gaps_.find(&drivers);
    if (holes != literal_gaps_.end() && low < end) {
      auto gap = holes->second.upper_bound(low);
      if (gap != holes->second.end() && gap->second.Blocks(low, end)) {
        Fail(at, "group port lacks Enable");
      }
    }
    auto index = moving.find(&drivers);
    if (index != moving.end() && index->second.Blocks(low, end)) {
      Fail(at, "group port lacks Enable");
    }
    // Every possible selection overlaps a driver if its earliest end is
    // past the driver's latest start and vice versa. The bounds can cross
    // when no individual bit is common to all selections.
    for (auto it = drivers.upper_bound(low); it != drivers.end();) {
      const auto& driver = it->second;
      size_t span = driver.source.bits.Width();
      size_t start = it->first - span;
      if (start + driver.shift >= end) break;
      size_t first = std::max(start, low) - start;
      size_t last = std::min(it->first, end - driver.shift) - start;
      group_outputs_.push_back({driver.source, at, first, last});
      // Overlapping consumers need not traverse a fully queued slice again.
      if (first == 0 && last == span) {
        it = drivers.erase(it);
      } else {
        ++it;
      }
    }
  }
}

void Validator::Groups(Id m, const Binding* local) {
  for (Id id : scopes_[m].objects) {
    auto& k = decl_[id].kind;
    if (!local && k == "ScanInterface") Interface(m, id);
    bool scan = k == "OneHotScanGroup";
    if (!scan && k != "OneHotDataGroup") continue;
    size_t width = BoundRange(id, local).Width();
    for (Id child : items_[id].children) {
      if (decl_[child].kind == "DataRegister" &&
          BoundRange(child, local).Width() > width) {
        Fail(items_[child].head.begin, "register exceeds group width");
      }
      if (const auto* b = ChildBinding(child, local)) {
        size_t remaining = width;
        for (Id port : scopes_[b->module].ports["DataOutPort"]) {
          auto w = BoundRange(port, b->env.empty() ? nullptr : b).Width();
          if (w > remaining) {
            Fail(items_[child].head.begin,
                 "logical output exceeds group width");
          }
          remaining -= w;
        }
      }
    }
    for (auto s : items_[id].properties) {
      if (T(s.begin) != "Port") continue;
      size_t total = 0;
      ExternalWidths external_ports;
      WidthSum sum;
      std::vector<std::pair<size_t, Reference>> ports;
      for (size_t i = s.begin + 1; i < s.end;) {
        size_t end = Find({i, s.end}, ",");
        auto start = i + (T(i) == "~");
        if (!Name(T(start))) Fail(start, "expected enabled group port");
        Range external;
        auto ref = ResolveSignal(m, {start, end}, false, local, &external);
        i = end + 1;
        if (!ref) {
          auto path = SignalPath(start, end);
          External(sum, m, local, path, external);
          ExternalUse(m, local, path, external, start, k);
          external_ports.Add(path, external);
        }
        size_t w = ref ? ref->range.Width() : external.Width();
        if (w > width - total) Fail(start, "port exceeds group width");
        total += w;
        if (ref) ports.emplace_back(start, std::move(*ref));
      }
      std::set<size_t> counts;
      auto minimum = external_ports.Minimum(total, counts);
      if (!minimum || *minimum > width) {
        Fail(s.begin, "port exceeds group width");
      }
      if (scan && !ConstrainWidth(width - *minimum, counts)) {
        Fail(s.begin, "scan group width mismatch");
      }
      if (!sum.terms.empty()) {
        sum.base = total;
        // A data group may have unused bits. A scan group must be filled.
        if (!scan) AllowGrowth(sum);
        EqualWidth(sum, {width, {}}, s.begin);
      }
      for (const auto& [start, ref] : ports) {
        bool addressed = false;
        if (!scan && ref.hierarchical) {
          const auto& instances = scopes_[m].instances;
          auto it = instances.find(T(start));
          addressed = it != instances.end() &&
                      Property(it->second, "AddressValue").Size();
        }
        ref.Parts(
            [&, start = start, binding = ref.binding](Id part, Range bits) {
              if (decl_[part].kind == k) {
                if (!scan) {
                  addresses_[{m, local}].routes[{SIZE_MAX, part}].push_back(
                      {bits, id, {}});
                }
                return;
              }
              if (decl_[part].kind != (scan ? "ScanOutPort" : "DataOutPort")) {
                Fail(start, "group requires enabled output port");
              }
              if (addressed) {
                Id instance = scopes_[m].instances.at(T(start));
                addresses_[{m, local}].routes[{instance, part}].push_back(
                    {bits, id, {}});
              } else {
                group_outputs_.push_back(
                    {{part, binding, bits}, start, 0, bits.Width()});
              }
            });
      }
    }
  }
}

// Within one binding, 6.4.9(k) allows any combination of data inputs
// or slices of a single register. Retain one representative declaration.
void Validator::WriteSource(Id& origin, Id part, size_t at) {
  const auto& kind = decl_[part].kind;
  if (kind == "DataInPort") {
    if (origin != SIZE_MAX && decl_[origin].kind == kind) return;
  } else if (kind != "ScanRegister" && kind != "DataRegister") {
    Fail(at, kWriteError);
  }
  if (origin != SIZE_MAX && origin != part) Fail(at, kWriteError);
  origin = part;
}

void Validator::Aliases(Id m, const Binding* local) {
  auto& data = aliases_[{m, local}];
  Graph graph;
  for (Id id : scopes_[m].objects) {
    if (decl_[id].kind != "Alias") continue;
    graph.Add(id);
    Slice h = items_[id].head;
    Slice rhs{Find(h, "=") + 1, h.end};
    auto width = BoundRange(id, local).Width();
    const auto layout =
        Signals(m, rhs, width, "Alias", local, id, BoundRange(id, local));
    std::optional<Value> end_state;
    for (auto s : items_[id].properties) {
      if (T(s.begin) == "iApplyEndState") {
        auto value = Constant({s.begin + 1, s.end},
                              local ? local->env : params_[m], width);
        if (value.unknown) Fail(s.begin, "unknown iApplyEndState value");
        if (end_state && patterns_.Compare(value.pattern, end_state->pattern,
                                           width, true) != Comparison::kEqual) {
          Fail(s.begin, "conflicting iApplyEndState values");
        }
        end_state = value;
      }
    }
    size_t used = 0;
    for (size_t i = rhs.begin; i < rhs.end;) {
      size_t end = Find({i, rhs.end}, ",");
      bool invert = T(i) == "~";
      size_t start = i + invert;
      i = end + 1;
      size_t leaf = start;
      Range external;
      auto ref = ResolveSignal(m, {start, end}, true, local, &external);
      if (leaf + 1 < end && T(leaf + 1) == ".") restricted_.insert(id);
      if (!ref) {
        used += external.Width();
        continue;
      }
      Id target = ref->id;
      ref->Parts([&](Id part, Range) {
        const auto& kind = decl_[part].kind;
        if (kind == "Alias") {
          if (!ref->hierarchical) graph.Link(part, id);
        } else if (kind != "DataInPort" && kind != "DataOutPort" &&
                   kind != "ScanRegister" && kind != "DataRegister") {
          Fail(start, "invalid alias target " + kind);
        }
      });
      auto r = ref->range;
      used += r.Width();
      size_t end_offset = used;
      if (layout.Locate(start, end_offset)) continue;
      AliasPart part{target, r, invert, start, {}};
      Id owner = m;
      while (leaf + 1 < end && T(leaf + 1) == ".") {
        Id instance = scopes_[owner].instances.at(T(leaf));
        part.instances.push_back(instance);
        owner = bindings_.at(instance)->module;
        leaf += 2;
      }
      data.parts[id].emplace(width - end_offset, std::move(part));
      if (end_state) data.states[id] = *end_state;
    }
  }
  for (auto& component : graph.Components()) {
    auto id = component.front();
    if (component.size() > 1 || graph.parents[id].count(id)) {
      Fail(items_[id].head.begin, "alias cycle");
    }
    for (Id parent : graph.parents[id]) {
      if (restricted_.count(parent)) restricted_.insert(id);
    }
  }
  // A slice can be used as both a scan tap and a data or address source.
  // Follow each distinct slice once per role, without expanding its bits.
  auto& pending = alias_slices_[{m, local}];
  std::map<std::tuple<Id, size_t, size_t, AliasRole>, size_t> seen;
  while (!pending.empty()) {
    const auto use = pending.back();
    pending.pop_back();
    const auto full = BoundRange(use.id, local);
    const auto pos = full.left < full.right ? full.right - use.bits.High()
                                            : use.bits.Low() - full.right;
    auto [it, fresh] = seen.emplace(
        std::make_tuple(use.id, pos, use.bits.Width(), use.role), use.writer);
    if (!fresh) {
      // The stack finishes one root before the next. A shared write
      // slice must agree with the first writer that reached it.
      if (use.role == AliasRole::kWrite && it->second != use.writer) {
        Id prior = data.write_sources[it->second];
        if (prior != SIZE_MAX) {
          WriteSource(data.write_sources[use.writer], prior, use.at);
        }
      }
      continue;
    }
    data.EachPart(
        use.id, pos, use.bits.Width(),
        [&](const AliasPart& part, size_t offset, size_t width, size_t) {
          const auto& kind = decl_[part.target].kind;
          if (use.role == AliasRole::kAddress &&
              (part.invert || (kind != "Alias" && kind != "ScanRegister"))) {
            Fail(use.at,
                 "address or enable alias requires direct ScanRegister bits");
          }
          if (!part.instances.empty()) return;
          const auto r = part.range;
          Range selected{r.At(r.Width() - offset - 1),
                         r.At(r.Width() - offset - width), true};
          if (kind == "Alias") {
            pending.push_back(
                {part.target, selected, use.at, use.role, use.writer});
          } else if (use.role == AliasRole::kWrite) {
            WriteSource(data.write_sources[use.writer], part.target, use.at);
          } else if (use.role == AliasRole::kDataBus) {
            if (kind == "DataInPort") Fail(use.at, kDataBusError);
          } else if ((use.role == AliasRole::kScanIn ||
                      use.role == AliasRole::kScanOut) &&
                     kind == "ScanRegister") {
            if (width != 1 ||
                selected.right != BoundRange(part.target, local).right) {
              Fail(use.at,
                   "scan alias requires the rightmost ScanRegister bit");
            }
          } else if (use.role == AliasRole::kScanIn) {
            Fail(use.at, "invalid ScanInSource signal through alias");
          } else if (kind == "DataOutPort") {
            // A data source can reference an output of a child instance,
            // but an alias of this module's output is only a name for it.
            Fail(use.at, "invalid local DataOutPort source through alias");
          }
        });
  }
  // The restriction is on a declaration, independent of parameter values.
  if (local) return;
  for (auto [id, at] : alias_uses_[m]) {
    if (restricted_.count(id)) {
      Fail(at, "hierarchical alias may only be referenced by another alias");
    }
  }
}

// Collect all assignments entering an instance before following its aliases.
// Identical sets can share a check. A second constraint in one sibling must
// still be compared with that sibling's assignments and local end states.
void Validator::EndStates() {
  struct Constraint {
    const AliasPart* part;
    size_t hop, offset, width;
    BitView expected;
    auto Key() const {
      // While a path has unvisited instances, keep its source and hop.
      // At the destination only the selected interval and value matter.
      bool local = hop == part->instances.size();
      return std::make_tuple(part->target, part->range.left, part->range.right,
                             local ? SIZE_MAX : part->at, local ? 0 : hop,
                             offset, width, expected);
    }
    bool operator<(const Constraint& other) const {
      return Key() < other.Key();
    }
  };
  struct Assignment {
    size_t begin;
    BitView bits;
  };
  using Group = std::vector<Constraint>;
  using Work = std::pair<AliasScope, Group>;
  std::vector<Work> work;
  std::set<Work> checked;
  for (const auto& [scope, data] : aliases_) {
    if (!data.states.empty()) work.emplace_back(scope, Group{});
  }
  while (!work.empty()) {
    auto current = std::move(work.back());
    const auto& scope = current.first;
    auto& pending = current.second;
    work.pop_back();
    const auto [module, binding] = scope;
    if (!pending.empty() && !checked.insert(current).second) continue;
    const auto& data = aliases_.at(scope);
    std::map<Id, Group> children;
    std::map<Id, std::map<size_t, Assignment>> assigned;
    auto expand = [&](Id alias, size_t pos, size_t width, BitView bits) {
      data.EachPart(
          alias, pos, width,
          [&](const AliasPart& part, size_t offset, size_t count, size_t skip) {
            auto expected = bits.Skip(skip);
            expected.invert ^= part.invert;
            pending.push_back({&part, 0, offset, count, expected});
          });
    };
    for (const auto& [id, state] : data.states) {
      expand(id, 0, state.width, state.pattern);
    }
    while (!pending.empty()) {
      auto c = pending.back();
      pending.pop_back();
      const auto& part = *c.part;
      if (c.hop < part.instances.size()) {
        Id instance = part.instances[c.hop++];
        children[instance].push_back(c);
        continue;
      }
      const Id target = part.target;
      const auto& kind = decl_[target].kind;
      const auto& range = part.range;
      const size_t at = part.at;
      const auto full = Extent(module, decl_[target].name, binding);
      size_t a = range.At(range.Width() - 1 - c.offset);
      size_t b = range.At(range.Width() - c.offset - c.width);
      size_t pos = full.left < full.right ? full.right - std::max(a, b)
                                          : std::min(a, b) - full.right;
      auto expected = c.expected;
      if (a != b && (a > b) != (full.left < full.right)) {
        expected = expected.Skip(c.width - 1);
        expected.reverse = !expected.reverse;
      }
      auto state = data.states.find(target);
      if (state != data.states.end()) {
        if (patterns_.Compare(expected, state->second.pattern.Skip(pos),
                              c.width, true) != Comparison::kEqual) {
          Fail(at, "conflicting alias end states");
        }
        continue;
      }
      // All fragments of a split port share one logical numbering.
      auto& intervals = assigned[SignalGroup(target)];
      auto prior = intervals.upper_bound(pos);
      for (size_t bit = pos; bit < pos + c.width;) {
        auto bits = expected.Skip(bit - pos);
        if (prior == intervals.end() || bit < prior->second.begin) {
          auto limit = pos + c.width;
          if (prior != intervals.end()) {
            limit = std::min(limit, prior->second.begin);
          }
          intervals.emplace_hint(prior, limit, Assignment{bit, bits});
          if (kind == "Alias") expand(target, bit, limit - bit, bits);
          bit = limit;
        } else {
          const auto limit = std::min(pos + c.width, prior->first);
          auto previous = prior->second.bits.Skip(bit - prior->second.begin);
          if (patterns_.Compare(bits, previous, limit - bit, true) !=
              Comparison::kEqual) {
            Fail(at, "conflicting alias end states");
          }
          bit = limit;
          ++prior;
        }
      }
      if (Port(kind)) {
        const auto& split = binding ? binding->split : scopes_[module].split;
        auto port = split.find(decl_[target].name);
        if (port == split.end()) {
          if (Property(target, "Enable").Size()) {
            Fail(at, "enabled DataOutPort cannot have an alias end state");
          }
        } else {
          const auto& by_high = port->second.by_high;
          for (auto it = by_high.lower_bound(std::min(a, b));
               it != by_high.end(); ++it) {
            if (Property(it->second, "Enable").Size()) {
              Fail(at, "enabled DataOutPort cannot have an alias end state");
            }
            if (it->first >= std::max(a, b)) break;
          }
        }
      } else if (kind == "ScanRegister" || kind == "DataRegister") {
        const auto& resets = resets_[binding];
        auto reset = resets.find(target);
        if (reset == resets.end()) {
          Fail(at, "alias end state requires register reset");
        }
        auto bits = reset->second.pattern.Skip(pos);
        if (reset->second.unknown && !patterns_.Known(bits, c.width)) {
          Fail(at, "alias end state requires a known register reset");
        }
        if (patterns_.Compare(expected, bits, c.width, true) !=
            Comparison::kEqual) {
          Fail(at, "alias end state conflicts with register reset");
        }
      }
    }
    for (auto& [instance, constraints] : children) {
      const auto* child = ChildBinding(instance, binding);
      if (!child) continue;
      const auto* local = child->env.empty() ? nullptr : child;
      work.emplace_back(AliasScope{child->module, local},
                        std::move(constraints));
    }
  }
}

bool Validator::Run(IclDriver& driver) {
  std::map<size_t, Id> ids;
  for (Id i = 0; i < decl_.size(); ++i) {
    auto& d = decl_[i];
    ids[d.range.begin] = i;
    if (d.kind == "Module") {
      modules_[{d.name_space, d.name}] = i;
    } else if (Parameter(d.kind)) {
      parameters_[d.module][d.name] = i;
    } else if (d.kind == "Enum") {
      enums_[d.module][d.name] = i;
    }
  }
  for (auto* node : doc_.driver().unit().top_level()) {
    if (const auto* block = dynamic_cast<const AstBlock*>(node)) {
      if (const auto* error = doc_.driver().ErrorFor(block)) {
        const Id id = ids.at(doc_.Range(block->span()).begin);
        const auto& d = decl_[id];
        if (modules_.at({d.name_space, d.name}) == id) {
          driver.SetParseDiagnostic(error->span, error->message);
          return false;
        }
        continue;
      }
    }
    Index(node, -1, ids);
  }
  for (auto [key, m] : modules_) {
    Values(m);
    for (Id id : items_[m].children) {
      if (decl_[id].kind == "OneHotDataGroup") {
        for (Id child : items_[id].children) {
          auto h = items_[child].head;
          ranges_[child] = Bounds({h.begin + 2, h.end}, params_[m]);
        }
      }
    }
  }
  for (const auto& entry : modules_) Module(entry.second);
  Hierarchy();
  for (const auto& entry : modules_) Ports(entry.second);
  // Connect can discover new combinations of inherited parameter values.
  // Iterate by index so that deep hierarchies never consume the call stack.
  for (size_t i = 0; i < pending_.size(); ++i) {
    const auto* binding = pending_[i];
    const auto m = binding->module;
    const auto& scope = scopes_.at(m);
    Ports(m, binding);
    for (const auto& instance : scope.instances) {
      Connect(m, instance.second, binding);
    }
    Primitives(m, binding);
  }
  for (const auto& entry : modules_) Primitives(entry.second);
  // Consumers can precede or follow the mux, including child input bindings.
  for (const auto& [key, uses] : mux_uses_) {
    CheckMux(key.first, key.second, uses);
  }
  for (const auto* b : pending_) Groups(b->module, b);
  for (const auto& entry : modules_) Groups(entry.second);
  for (const auto* binding : pending_) {
    for (Id item : scopes_[binding->module].objects) {
      if (decl_[item].kind == "ScanInterface") {
        Interface(binding->module, item, binding);
      }
    }
  }
  CheckEnables();
  CheckSelections();
  for (const auto& entry : modules_) Aliases(entry.second);
  for (const auto* binding : pending_) Aliases(binding->module, binding);
  EndStates();
  // Alias and port ranges are known. Process each child binding before
  // its parents so an exported register keeps its physical identity.
  std::map<Id, std::vector<const Binding*>> variants;
  for (const auto* b : pending_) variants[b->module].push_back(b);
  for (auto it = module_order_.rbegin(); it != module_order_.rend(); ++it) {
    Addressable(*it, nullptr);
    for (const auto* b : variants[*it]) Addressable(*it, b);
  }
  CheckWidths();
  CheckExternalUses();
  // Check every output at this depth before any one sibling can spend
  // the constant evaluation budget on its children.
  for (bool expand : {false, true}) {
    for (const auto& entry : modules_) {
      CheckShifts(entry.second, nullptr, expand);
    }
    for (const auto* b : pending_) CheckShifts(b->module, b, expand);
  }
  for (size_t depth = 0; depth < 64 && !next_shifts_.empty(); ++depth) {
    std::vector<const ShiftInputs*> current;
    current.swap(next_shifts_);
    for (bool expand : {false, true}) {
      if (expand && depth == 63) break;
      for (const auto* input : current) {
        if (!constant_budget_) break;
        const auto& [module, binding, bits] = *input;
        CheckShifts(module, binding, expand, bits);
      }
    }
  }
  std::map<Id, std::vector<Slice>> attributes;
  for (Id i = 0; i < items_.size(); ++i) {
    Id m = decl_[i].kind == "Module" ? i : decl_[i].module;
    if (!params_.count(m) || decl_[i].kind == "AccessLink") continue;
    for (auto s : items_[i].properties) {
      if (T(s.begin) == "Attribute" && s.Size() > 3 && T(s.begin + 2) == "=") {
        Slice value{s.begin + 3, s.end};
        Constant(value, params_[m]);
        attributes[m].push_back(value);
      }
      for (size_t j = s.begin; j < s.end; ++j) {
        if (T(j) == "[") {
          Bounds({j, s.end}, params_[m]);
          j = Find({j, s.end}, "]");
        }
      }
    }
  }
  for (const auto* binding : pending_) {
    for (Slice value : attributes[binding->module]) {
      Constant(value, binding->env);
    }
  }
  // Diagnose the inferred black box only after checking explicit bindings.
  if (missing_client_load_) {
    Fail(*missing_client_load_, "black-box client requires DefaultLoadValue");
  }
  if (incomplete_) {
    where_ = items_[*incomplete_].head.begin;
    driver.NestedParameterWarning(Span(), decl_[*incomplete_].name);
  }
  if (incomplete_load_) {
    where_ = *incomplete_load_;
    driver.RegisterLoadWarning(Span());
  }
  if (incomplete_address_) {
    where_ = *incomplete_address_;
    driver.GroupAddressWarning(Span());
  }
  return true;
}
}  // namespace
bool ValidateIcl(const ParsedDocument& document, IclDriver& driver) {
  Validator validator(document);
  try {
    return validator.Run(driver);
  } catch (const std::runtime_error& error) {
    driver.SetParseDiagnostic(validator.Span(), error.what());
    return false;
  }
}
}  // namespace icl
