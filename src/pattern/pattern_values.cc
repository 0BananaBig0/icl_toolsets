// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_values.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>

#include "pdl/pdl_document.h"

namespace pattern {
bool ValidatePdlApplyOptions(const std::vector<std::string>& arguments) {
  if (arguments.empty()) return false;
  if (arguments == std::vector<std::string>{"-together"}) return true;
  throw std::runtime_error("unsupported iApply option");
}
bool IsReservableResource(const NetlistNode& node) {
  return node.model == ModelKind::kRegister ||
         (node.model == ModelKind::kPort && node.kind.size() >= 4 &&
          node.kind.compare(node.kind.size() - 4, 4, "Port") == 0);
}
int64_t PdlIndex(std::string_view text) {
  // IEEE 1687 section 7.7 permits pdl_number at either endpoint. Indices
  // must be known and fit the signed coordinates used by the netlist.
  int base = 10;
  if (text.size() >= 2 && text.front() == '0') {
    if (text[1] == 'x' || text[1] == 'X') base = 16;
    if (text[1] == 'b' || text[1] == 'B') base = 2;
    if (base != 10) text.remove_prefix(2);
  }
  uint64_t result = 0;
  const auto parsed =
      std::from_chars(text.data(), text.data() + text.size(), result, base);
  if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
      result > std::numeric_limits<int64_t>::max()) {
    throw std::runtime_error("invalid PDL target bit index");
  }
  return static_cast<int64_t>(result);
}
namespace {
constexpr size_t kMaxBits = 1024 * 1024;
size_t Offset(const NetlistNode& node, int64_t index) {
  if (index < std::min(node.left, node.right) ||
      index > std::max(node.left, node.right)) {
    throw std::runtime_error(node.origin + ": PDL target index outside " +
                             node.name);
  }
  return node.left >= node.right ? node.left - index : index - node.left;
}
std::string ResizePdlBits(std::string bits, size_t width) {
  if (bits.empty() || !width || width > kMaxBits) {
    throw std::runtime_error("invalid PDL value width");
  }
  if (bits.size() > width) {
    const size_t extra = bits.size() - width;
    if (bits.substr(0, extra).find('1') != std::string::npos) {
      throw std::runtime_error("PDL value truncates significant bits");
    }
    bits.erase(0, extra);
  }
  bits.insert(0, width - bits.size(), bits[0] == 'x' ? 'x' : '0');
  return bits;
}
}  // namespace
void ValidatePdlAccessTarget(const Netlist& netlist, const PdlTarget& target,
                             bool read) {
  for (const auto& bit : target.bits) {
    if (bit.node < netlist.nodes.size()) {
      const auto& node = netlist.nodes[bit.node];
      if (node.kind == "ScanRegister" || node.kind == "DataRegister" ||
          node.kind == "DataOutPort" ||
          (!read &&
           (node.kind == "DataInPort" || node.kind == "AddressPort" ||
            node.kind == "ReadEnPort" || node.kind == "WriteEnPort"))) {
        continue;
      }
    }
    throw std::runtime_error(
        "write target requires a register or data port; reads require "
        "observable storage or outputs");
  }
}
std::string PdlNumber(z3::context& context, const std::string& text,
                      size_t width) {
  if (!width || width > kMaxBits || text.size() > kMaxBits + 2 ||
      !pdl::IsNumberLiteral(text)) {
    throw std::runtime_error("invalid or oversized PDL numeric value: " +
                             text.substr(0, 80));
  }
  std::string bits;
  if (text.size() > 2 && text[0] == '0' &&
      (text[1] == 'b' || text[1] == 'B' || text[1] == 'x' || text[1] == 'X')) {
    const size_t count = text[1] == 'b' || text[1] == 'B' ? 1 : 4;
    bits.reserve((text.size() - 2) * count);
    for (size_t i = 2; i < text.size(); ++i) {
      const char c = text[i];
      if (c == 'x' || c == 'X') {
        bits.append(count, 'x');
      } else {
        const unsigned digit = c >= 'a'   ? c - 'a' + 10
                               : c >= 'A' ? c - 'A' + 10
                                          : c - '0';
        for (size_t shift = count; shift > 0; --shift) {
          bits += digit & (1U << (shift - 1)) ? '1' : '0';
        }
      }
    }
  } else {
    const auto first = text.find_first_not_of('0');
    const auto decimal = first == std::string::npos ? "0" : text.substr(first);
    // A conservative decimal-digit bound avoids parsing obviously oversized
    // values.
    if (decimal.size() > width * 30103 / 100000 + 1) {
      throw std::runtime_error("PDL value truncates significant bits");
    }
    context.int_val(decimal.c_str()).as_binary(bits);
    if (bits.empty()) bits = "0";
  }
  return ResizePdlBits(std::move(bits), width);
}
const std::string* TckIdleCount(const std::vector<std::string>& arguments) {
  if (arguments.size() == 1) return &arguments[0];
  if (arguments.size() == 2) {
    if (arguments[1] == "-tck") return &arguments[0];
    if (arguments[0] == "-tck") return &arguments[1];
  }
  return nullptr;
}
const std::string* SckWaitTarget(const std::vector<std::string>& arguments) {
  return arguments.size() == 3 && arguments[1] == "-sck" ? &arguments[2]
                                                         : nullptr;
}
uint64_t PdlCycleCount(z3::context& context, const std::string& text) {
  if (text.find_first_of("xX", 2) != std::string::npos) {
    throw std::runtime_error("iRunLoop cycle count must be known");
  }
  uint64_t cycles = 0;
  for (char bit : PdlNumber(context, text, 64)) {
    cycles = (cycles << 1) | (bit == '1');
  }
  return cycles;
}
std::string PdlDataValue(z3::context& context, const Netlist& netlist,
                         const PdlTarget& target, const std::string& text) {
  if (pdl::IsNumberLiteral(text)) {
    return PdlNumber(context, text, target.bits.size());
  }
  if (target.declaration >= netlist.nodes.size()) {
    throw std::runtime_error("target has no unique RefEnum for value " + text);
  }
  const auto& node = netlist.nodes.at(target.declaration);
  if (!node.enumeration) {
    throw std::runtime_error(node.origin + ": " + node.name +
                             " has no RefEnum for value " + text);
  }
  const auto& table = netlist.nodes.at(*node.enumeration);
  const auto value = table.constants.find(text);
  if (value == table.constants.end()) {
    throw std::runtime_error(node.origin + ": unknown enum value " + text +
                             " in " + table.name + " for " + node.name);
  }
  if (value->second.NeedsContext()) {
    return ResizePdlBits(value->second.Sized(node.Width()).data,
                         target.bits.size());
  }
  return ResizePdlBits(value->second.data, target.bits.size());
}
PdlTarget ResolvePdlTarget(const Netlist& netlist, const std::string& text) {
  const auto open = text.find_first_of("[(");
  const auto name = text.substr(0, open);
  const auto found = netlist.node_ids.find(name);
  const auto grouped = netlist.port_groups.find(name);
  if (found == netlist.node_ids.end() && grouped == netlist.port_groups.end()) {
    throw std::runtime_error("unknown PDL target " + name);
  }
  const auto* node = found == netlist.node_ids.end()
                         ? nullptr
                         : &netlist.nodes.at(found->second);
  int64_t left = node ? node->left : grouped->second.left;
  int64_t right = node ? node->right : grouped->second.right;
  const auto lower = std::min(left, right), upper = std::max(left, right);
  std::optional<std::pair<int64_t, int64_t>> selection;
  if (open != std::string::npos) {
    if (text.back() != (text[open] == '[' ? ']' : ')')) {
      throw std::runtime_error("unclosed PDL target range");
    }
    const auto range =
        std::string_view(text).substr(open + 1, text.size() - open - 2);
    const auto colon = range.find(':');
    left = PdlIndex(range.substr(0, colon));
    right =
        colon == std::string::npos ? left : PdlIndex(range.substr(colon + 1));
    if (node && !node->indexed) {
      throw std::runtime_error("PDL scalar target cannot be indexed: " + name);
    }
    selection = std::make_pair(left, right);
  }
  if (node) {
    Offset(*node, left);
    Offset(*node, right);
  } else if (left < lower || right < lower || left > upper || right > upper) {
    throw std::runtime_error("PDL target index outside " + name);
  }
  const size_t width = left >= right ? left - right + 1 : right - left + 1;
  if (width > kMaxBits) {
    throw std::runtime_error("PDL target width limit exceeded");
  }
  PdlTarget result;
  result.bits = netlist.ResolveSignal(name, selection);
  result.declaration = node ? found->second : result.bits.front().node;
  if (!node &&
      std::any_of(result.bits.begin(), result.bits.end(), [&](const auto& bit) {
        return bit.node != result.declaration;
      })) {
    result.declaration = std::numeric_limits<size_t>::max();
  }
  for (auto& bit : result.bits) {
    size_t traversed = 0;
    while (bit.node != std::numeric_limits<size_t>::max() &&
           netlist.nodes.at(bit.node).model == ModelKind::kAlias) {
      if (++traversed > netlist.nodes.size()) {
        throw std::runtime_error("cyclic PDL alias target");
      }
      const auto& alias = netlist.nodes.at(bit.node);
      if (alias.properties.count("AccessTogether")) {
        result.access_together.insert(bit.node);
      }
      const auto source = alias.inputs.find("Source");
      if (source == alias.inputs.end()) {
        throw std::runtime_error("alias target has no source: " + alias.name);
      }
      auto next = source->second.at(Offset(alias, bit.index));
      next.inverted = next.inverted != bit.inverted;
      bit = next;
    }
  }
  return result;
}
}  // namespace pattern
