// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#ifndef ICL_TOOLSETS_SRC_PATTERN_PATTERN_NETLIST_H_
#define ICL_TOOLSETS_SRC_PATTERN_PATTERN_NETLIST_H_

#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "pattern/pattern_design.h"
#include "pattern/pattern_expression.h"

namespace pattern {
constexpr size_t kMaxAddressBits = 4 * 1024 * 1024;

struct Expression {
  size_t scope = 0;
  size_t begin = 0, end = 0;
};

enum class VirtualSignal { kNone, kGlobalReset, kAsyncGlobalReset };
enum class ModelKind {
  kPort,
  kRegister,
  kMux,
  kLogic,
  kAlias,
  kEnum,
  kInterface,
  kGroup,
  kAccessLink
};

struct BitReference {
  // A missing node denotes a literal bit rather than an object connection.
  size_t node = std::numeric_limits<size_t>::max();
  int64_t index = 0;
  char constant = 'x';
  bool inverted = false;
  VirtualSignal virtual_signal = VirtualSignal::kNone;

  bool operator==(const BitReference& other) const {
    return node == other.node && index == other.index &&
           constant == other.constant && inverted == other.inverted &&
           virtual_signal == other.virtual_signal;
  }
};

struct MuxChoice {
  std::vector<Constant> codes;
  std::vector<BitReference> source;
};

struct SharedDataMuxProof;
struct AuthoredMux;

enum class OneHotSourceKind { kPort, kInstance, kRegister };

struct OneHotSource {
  std::vector<BitReference> bits;
  OneHotSourceKind kind = OneHotSourceKind::kPort;
  // Instance scope ID or DataRegister node ID; unused for Port contributors.
  size_t object = std::numeric_limits<size_t>::max();
};

enum class LogicOperation {
  kLiteral,
  kSignal,
  kConcat,
  kInvert,
  kNot,
  kAnd,
  kOr,
  kXor,
  kReduceAnd,
  kReduceOr,
  kReduceXor,
  kEqual,
  kNotEqual,
  kSelect
};

struct LogicInstruction {
  LogicOperation operation = LogicOperation::kLiteral;
  size_t left = 0, right = 0, width = 0;
  Constant literal;
  std::vector<BitReference> signals;
  size_t condition = 0;
};

using Attributes = std::map<std::string, std::optional<Constant>>;

enum class ScanInterfaceKind { kClient, kHost, kClientTap, kHostTap };

struct ScanChain {
  std::string name;
  std::vector<BitReference> ports;
  std::optional<Constant> default_load;
  Attributes attributes;
};

struct ScanInterface {
  ScanInterfaceKind kind = ScanInterfaceKind::kClient;
  std::vector<BitReference> ports;
  std::optional<Constant> default_load;
  std::vector<ScanChain> chains;
};

struct ClockPeriod {
  int64_t magnitude = 0;
  std::string unit = "ns";
};

enum class CallbackArgumentKind { kValue, kData, kRegister };
struct CallbackArgument {
  CallbackArgumentKind kind = CallbackArgumentKind::kValue;
  Constant value;
};
struct RegisterCallback {
  std::string name_space, procedure;
  std::vector<CallbackArgument> arguments;
};

struct NetlistNode {
  std::string name, kind, origin;
  ModelKind model = ModelKind::kPort;
  size_t scope = 0;
  const icl::AstNode* ast = nullptr;
  int64_t left = 0, right = 0;
  bool indexed = false;
  bool active_low = false;
  std::optional<size_t> enumeration;
  std::optional<ClockPeriod> clock_period;
  std::optional<RegisterCallback> read_callback, write_callback;
  std::map<std::string, Expression> properties;
  std::map<std::string, std::vector<BitReference>> inputs;
  std::map<std::string, Constant> constants;
  std::optional<BitReference> reset;
  std::vector<MuxChoice> choices;
  // Priority changes reachable sources but preserves the union of codes.
  std::shared_ptr<const AuthoredMux> authored_mux;
  const std::vector<MuxChoice>& AuthoredChoices() const;
  // Null when the selector is not a known literal or no row matches.
  const MuxChoice* FixedMuxChoice() const;
  std::shared_ptr<const SharedDataMuxProof> shared_data_mux_proof;
  // Original contributor widths; narrower data sources are right-aligned with X
  // in the leading output positions. Keep raw widths for lossless ICL replay.
  std::vector<OneHotSource> one_hot_sources;
  std::vector<LogicInstruction> logic;
  Attributes attributes;
  std::optional<ScanInterface> scan_interface;
  // Legacy named port annotations; independent of segmented port functions.
  std::vector<BitReference> port_group;
  std::string BaseName() const { return name.substr(0, name.find('[')); }
  size_t Width() const {
    return static_cast<size_t>(left > right ? left - right : right - left) + 1;
  }
  // position is an offset in group declaration order, not a numeric bit index.
  BitReference OneHotSourceBit(size_t source, size_t position) const;
  // Reuse the elaboration proof when the current mux satisfies its premises.
  const std::vector<BitReference>* SharedDataMuxPayload() const;
};

// Per-bit dependencies. Include shared control inputs once per node.
void AppendDependencySources(const NetlistNode& node, int64_t index,
                             bool controls, std::vector<BitReference>* pending);
std::string PortFunctionName(const NetlistNode& node);

struct InstanceScope {
  std::string path;
  ModuleDefinition definition;
  size_t parent = std::numeric_limits<size_t>::max();
  std::map<std::string, Constant> parameters;
  std::map<std::string, size_t> members;
  std::vector<size_t> children;
  Attributes attributes;
  Attributes instance_attributes;
  std::optional<Constant> address_value;
  std::set<std::string> broadcast_interfaces;
};

struct TapDatapathNodes {
  size_t instruction_register = 0;
  size_t scan_input = 0;
  size_t scan_output = 0;
  size_t ir_select = 0;
  std::map<std::string, size_t> instruction_selects;
  std::map<std::string, size_t> data_registers;
  std::map<std::string, size_t> scan_returns;
};

struct TapRuntimeModel : TapDatapathNodes {
  BsdlTap bsdl;
  bool inserted_controller = false, exported_boundary_scan = false;
  std::optional<size_t> test_logic_reset, state_output, tdo_enable;
  // State encodings in the IEEE transition-table order, from the port's
  // RefEnum.
  std::vector<std::string> state_codes;
  // The local TDI receives this TAP's physical TDO. pins retains tester pins.
  std::optional<std::string> serial_predecessor;
  std::map<std::string, size_t> pins;
  std::map<std::string, size_t> controls;
};

enum class ReferenceUse { kConnection, kScanInput, kAlias };

struct PortGroup {
  std::vector<size_t> members;
  int64_t left = 0, right = 0;
};

struct Netlist {
  bool strict_ieee = false;
  std::string top_module;
  std::map<std::string, std::set<std::string>> module_parameters;
  std::vector<InstanceScope> scopes;
  std::vector<NetlistNode> nodes;
  std::map<std::string, size_t> node_ids;
  std::map<std::string, PortGroup> port_groups;
  std::map<std::string, TapRuntimeModel> taps;
  // Bound controller names in upstream-to-downstream order for a serial board.
  std::vector<std::string> serial_taps;
  // Restored inputs for rebinding Tessent's explicit TAP datapath on flat
  // replay.
  std::map<std::string, BsdlTap> generated_tap_bsdls;
  std::map<std::string, std::map<std::string, size_t>> generated_tap_controls;
  // Opaque source stays tied to its AST document after logical scopes restore.
  std::map<const icl::AstNode*, std::shared_ptr<const icl::ParsedDocument>>
      generic_access_link_documents;
  // Legacy flat models cannot establish the absence of broadcast declarations
  // when an implicit host select depends on that fact.
  bool broadcast_declarations_known = true;
  std::set<std::pair<size_t, int64_t>> SelectFanIn(bool include_muxes) const;
  bool IsTapFsmOutput(size_t id) const;
  const NetlistNode& NodeAt(const std::string& path) const;
  int64_t Integer(const Expression& expression) const;
  Constant Value(const Expression& expression, size_t width = 0) const;
  Expression ExpressionAt(size_t scope, icl::SourceSpan span) const;
  std::vector<BitReference> ResolveSignal(
      const std::string& name,
      std::optional<std::pair<int64_t, int64_t>> selection = std::nullopt,
      size_t max_bits = 1024 * 1024) const;
  std::vector<BitReference> Resolve(
      const Expression& expression, size_t width = 0,
      ReferenceUse use = ReferenceUse::kConnection,
      size_t max_bits = 1024 * 1024) const;
};

// Validate and sort real port-function intervals once before resolving signals.
void IndexPortGroups(Netlist* netlist);
// Check the final hierarchy after AccessLink wiring and TAP insertion.
void CheckIeeeBindings(const Netlist& netlist);

void ValidatePortGroupMembers(const Netlist& netlist);

// Disjoint selector cubes not covered by any mux code; work is bounded.
std::vector<std::string> UncoveredMuxCodes(const NetlistNode& node);
// Prove coverage of a selector cube. Exhausting the proof budget returns false.
bool MuxChoicesCoverSelector(const MuxChoice* choices, size_t choice_count,
                             std::string selector);
bool IsInputPort(const std::string& kind);
struct ScanInterfaceBinding {
  size_t scope;
  ScanInterface interface;
  std::string origin;
};
// Includes omitted single-client declarations (IEEE 6.4.6.11/6.4.16).
std::vector<ScanInterfaceBinding> EffectiveScanInterfaces(
    const Netlist& netlist);
Netlist Elaborate(Design& design, const std::string& top);
// Substitute parsed leaf behavioral modules for top-level standard AccessLinks
// before resolving connections. Does not rewrite source/module definitions or
// wire TAP defaults. Ordinary top-selection warnings still apply.
// Model identities must be distinct from other definitions unless sharing the
// same AST. Retained ModuleDefinitions keep generated ASTs alive in the result.
// top_ports maps valid ICL identifiers to scalar TAP port kinds; matching
// existing declarations are reused, and conflicting kinds/widths are rejected.
Netlist Elaborate(
    Design& design, const std::string& top,
    const std::map<std::string, ModuleDefinition>& access_link_models,
    const std::map<std::string, std::string>& top_ports = {});
// Recheck bit-level cycles/group fan-in after adding typed connections.
void CheckCombinationalConnections(const Netlist& netlist);
}  // namespace pattern
#endif  // ICL_TOOLSETS_SRC_PATTERN_PATTERN_NETLIST_H_
