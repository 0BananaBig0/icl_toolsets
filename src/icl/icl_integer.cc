// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "icl/icl_integer.h"

#include <boost/multiprecision/cpp_int.hpp>
#include <cctype>
#include <limits>
#include <stdexcept>
namespace icl {
// Width metadata is bounded; an unrepresentable/unknown value stays deferred.
template <typename Integer>
static std::optional<Integer> ParseMagnitude(const std::string& digits,
                                             char base) {
  const size_t radix = base == 'd' ? 10 : base == 'b' ? 2 : 16;
  Integer value = 0;
  for (unsigned char raw : digits) {
    if (raw == '_') continue;
    const char ch = static_cast<char>(std::tolower(raw));
    if (ch == 'x') return std::nullopt;
    const size_t digit = ch <= '9' ? ch - '0' : ch - 'a' + 10;
    if (__builtin_mul_overflow(value, radix, &value) ||
        __builtin_add_overflow(value, digit, &value)) {
      return std::nullopt;
    }
  }
  return value;
}

// The strict evaluator retries only expressions that overflow native
// arithmetic. Bound the retry even for long products or decimal input.
using Extended = boost::multiprecision::checked_int1024_t;

template <>
std::optional<Extended> ParseMagnitude(const std::string& digits, char) {
  Extended value = 0;
  for (char c : digits) {
    if (c != '_') value = value * 10 + (c - '0');
  }
  return value;
}

std::optional<size_t> LiteralInteger(const std::string& digits, char base) {
  return ParseMagnitude<size_t>(digits, base);
}

std::optional<__uint128_t> WideLiteralInteger(const std::string& digits,
                                              char base) {
  return ParseMagnitude<__uint128_t>(digits, base);
}

static std::vector<uint32_t> DecimalWords(const std::string& digits,
                                          size_t width) {
  std::vector<uint32_t> limbs(1, 0);
  const size_t maximum = width / 32 + (width % 32 != 0);
  for (char ch : digits) {
    if (ch == '_') continue;
    uint64_t carry = static_cast<unsigned>(ch - '0');
    for (auto& limb : limbs) {
      carry += static_cast<uint64_t>(limb) * 10;
      limb = static_cast<uint32_t>(carry);
      carry >>= 32;
    }
    if (carry) limbs.push_back(static_cast<uint32_t>(carry));
    if (limbs.size() > maximum || (limbs.size() == maximum && width % 32 &&
                                   limbs.back() >> (width % 32))) {
      return {};
    }
  }
  return limbs;
}

size_t BitLength(__uint128_t n) {
  size_t width = 0;
  for (; n; n >>= 1) ++width;
  return width;
}

size_t SignificantBits(std::string digits, char base) {
  if (base == 'd') {
    // Bound the magnitude by [low, high] times 2^shift. Avoid constructing
    // all limbs of long decimals unless the interval spans a power of two.
    size_t low = 0, high = 0, shift = 0;
    for (char c : digits) {
      if (c == '_') continue;
      if (high > (SIZE_MAX - 9) / 10) {
        low >>= 4;
        high = (high >> 4) + 1;
        shift += 4;
      }
      low = low * 10 + (shift ? 0 : c - '0');
      high = high * 10 + (shift ? 1 : c - '0');
    }
    if (BitLength(low) == BitLength(high)) {
      return BitLength(low) + shift;
    }
  }
  // Leading unknown bits may be discarded, just like leading zeros.
  for (auto& c : digits) {
    if (c == 'x' || c == 'X') c = '0';
  }
  const auto words = LiteralWords(digits, base);
  return (words.size() - 1) * 32 + BitLength(words.back());
}

bool HasUnknown(const std::string& digits, char base, size_t width) {
  const auto last = digits.find_last_of("xX");
  if (last == std::string::npos) return false;
  if (!width) return true;
  // A hex X survives even when only its lowest bit is retained.
  const size_t step = base == 'h' ? 4 : 1;
  for (size_t i = last + 1; i < digits.size(); ++i) {
    if (digits[i] == '_') continue;
    if (width <= step) return false;
    width -= step;
  }
  return true;
}

// Literal overflow is independent of formatting and shared by both frontends.
bool FitsWidth(const std::string& digits, char base, size_t width) {
  if (base != 'd') {
    const size_t step = base == 'b' ? 1 : 4;
    size_t bit = 0;
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
      if (*it == '_') continue;
      const char ch =
          static_cast<char>(std::tolower(static_cast<unsigned char>(*it)));
      const unsigned digit = ch == 'x'   ? 0
                             : ch <= '9' ? ch - '0'
                                         : ch - 'a' + 10;
      if (digit &&
          (bit >= width || (width - bit < step && digit >> (width - bit)))) {
        return false;
      }
      bit += step;
    }
    return true;
  }
  // A decimal digit needs fewer than four bits; skip obviously generous widths.
  if (width / 4 >= digits.size()) return true;
  return !DecimalWords(digits, width).empty();
}

std::vector<uint32_t> LiteralWords(const std::string& digits, char base) {
  if (base == 'd') return DecimalWords(digits, SIZE_MAX);
  std::vector<uint32_t> words;
  const size_t step = base == 'b' ? 1 : 4;
  size_t bit = 0;
  for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
    if (*it == '_') continue;
    if (bit % 32 == 0) words.push_back(0);
    const char ch = std::tolower(static_cast<unsigned char>(*it));
    uint32_t digit = ch <= '9' ? ch - '0' : ch - 'a' + 10;
    words.back() |= digit << (bit % 32);
    bit += step;
  }
  while (words.size() > 1 && !words.back()) words.pop_back();
  return words;
}

namespace {
int Precedence(char op) {
  if (op == '+' || op == '-') return 1;
  if (op == '*' || op == '/' || op == '%') return 2;
  return 0;
}

template <typename Integer>
Integer Calculate(Integer left, char op, Integer right) {
  Integer result = 0;
  bool overflow = false;
  switch (op) {
    case '+':
      overflow = __builtin_add_overflow(left, right, &result);
      break;
    case '-':
      overflow = __builtin_sub_overflow(left, right, &result);
      break;
    case '*':
      overflow = __builtin_mul_overflow(left, right, &result);
      break;
    case '/':
    case '%':
      if (!right) throw std::runtime_error("division or remainder by zero");
      overflow = left == std::numeric_limits<Integer>::min() && right == -1;
      if (!overflow) result = op == '/' ? left / right : left % right;
      break;
    default:
      throw std::runtime_error("invalid ICL integer operator");
  }
  if (overflow) {
    throw std::overflow_error(
        sizeof(Integer) == 8 ? "ICL integer evaluation exceeds 64-bit limit"
                             : "ICL integer evaluation exceeds 128-bit limit");
  }
  return result;
}

template <>
Extended Calculate(Extended left, char op, Extended right) {
  switch (op) {
    case '+':
      return left + right;
    case '-':
      return left - right;
    case '*':
      return left * right;
    case '/':
    case '%':
      if (!right) throw std::runtime_error("division or remainder by zero");
      return op == '/' ? left / right : left % right;
    default:
      throw std::runtime_error("invalid ICL integer operator");
  }
}

template <typename Integer>
Integer Evaluate(const std::vector<icl::SourceToken>& tokens, size_t begin,
                 size_t end,
                 const std::function<Integer(const std::string&)>& parameter) {
  if (begin >= end || end > tokens.size()) {
    throw std::runtime_error("empty or invalid ICL integer expression");
  }
  std::vector<Integer> values;
  std::vector<char> operators;
  const auto reduce = [&] {
    if (values.size() < 2 || operators.empty()) {
      throw std::runtime_error("invalid ICL integer operands");
    }
    const auto right = values.back();
    values.pop_back();
    values.back() = Calculate(values.back(), operators.back(), right);
    operators.pop_back();
  };
  bool need_value = true;
  for (size_t i = begin; i < end; ++i) {
    const auto& token = tokens[i].text;
    if (need_value) {
      if (token == "(") {
        operators.push_back('(');
        continue;
      }
      if (!token.empty() && token[0] == '$') {
        values.push_back(parameter(token.substr(1)));
      } else {
        if (token.find_first_not_of('_') == std::string::npos ||
            token.find_first_not_of("0123456789_") != std::string::npos) {
          throw std::runtime_error(
              "expected ICL decimal integer or parameter: " + token);
        }
        auto value = ParseMagnitude<Integer>(token, 'd');
        if (!value) {
          throw std::overflow_error(
              sizeof(Integer) == 8
                  ? "ICL integer literal exceeds 64-bit limit"
                  : "ICL integer literal exceeds 128-bit limit");
        }
        values.push_back(*value);
      }
      need_value = false;
    } else if (token == ")") {
      while (!operators.empty() && operators.back() != '(') reduce();
      if (operators.empty()) {
        throw std::runtime_error("unmatched ICL integer parenthesis");
      }
      operators.pop_back();
    } else {
      if (token.size() != 1 || !Precedence(token[0])) {
        throw std::runtime_error("invalid ICL integer operator: " + token);
      }
      // Equal-precedence operators remain stacked: IEEE 6.3.12 is right
      // recursive.
      while (!operators.empty() &&
             Precedence(operators.back()) > Precedence(token[0])) {
        reduce();
      }
      operators.push_back(token[0]);
      need_value = true;
    }
  }
  if (need_value) throw std::runtime_error("missing ICL integer operand");
  while (!operators.empty()) reduce();
  if (values.size() != 1) {
    throw std::runtime_error("invalid ICL integer expression");
  }
  if (values[0] < 0) throw std::runtime_error("negative ICL integer result");
  return values[0];
}
}  // namespace

int64_t EvaluateInteger(
    const std::vector<icl::SourceToken>& tokens, size_t begin, size_t end,
    const std::function<int64_t(const std::string&)>& parameter) {
  return Evaluate(tokens, begin, end, parameter);
}

__uint128_t EvaluateWideInteger(
    const std::vector<icl::SourceToken>& tokens, size_t begin, size_t end,
    const std::function<__uint128_t(const std::string&)>& parameter) {
  try {
    return Evaluate<__int128_t>(
        tokens, begin, end, [&](const std::string& name) {
          const auto n = parameter(name);
          if (n > std::numeric_limits<__int128_t>::max()) {
            throw std::overflow_error(
                "unsigned parameter exceeds signed range");
          }
          return static_cast<__int128_t>(n);
        });
  } catch (const std::overflow_error&) {
    // A later division or remainder may still yield a small index.
  }
  try {
    const auto value = Evaluate<Extended>(tokens, begin, end, parameter);
    if (value > std::numeric_limits<__uint128_t>::max()) {
      throw std::runtime_error("ICL integer result exceeds 128-bit limit");
    }
    return static_cast<__uint128_t>(value);
  } catch (const std::overflow_error&) {
    throw std::runtime_error("ICL integer evaluation exceeds 1024-bit limit");
  }
}
}  // namespace icl
