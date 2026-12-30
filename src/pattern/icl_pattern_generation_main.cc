// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include <tcl.h>

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "pattern/pattern_access_queue.h"
#include "pattern/pattern_address.h"
#include "pattern/pattern_clock.h"
#include "pattern/pattern_data.h"
#include "pattern/pattern_flatten.h"
#include "pattern/pattern_merge.h"
#include "pattern/pattern_opaque.h"
#include "pattern/pattern_readback.h"
#include "pattern/pattern_resources.h"
#include "pattern/pattern_runtime.h"
#include "pattern/pattern_scheduler.h"
#include "pattern/pattern_segment_schedule.h"
#include "pattern/pattern_state.h"
#include "pattern/pattern_stil.h"
#include "pattern/pattern_symbolic.h"
#include "pattern/pattern_tap.h"
#include "pattern/pattern_values.h"
#include "pdl/pdl_document.h"
#include "utility/file_output.h"
#include "utility/json.h"
#include "utility/text_input.h"

namespace {
struct PatternSet {
  std::string name, end_state;
  size_t first_file;
  bool reset = true;
};
struct Options {
  std::vector<std::string> icl, pdl;
  std::set<std::string> skip_child_blocks;
  std::vector<std::pair<std::string, std::string>> bsdl;
  std::string top, output, log, local_reset, local_reset_structure, stil;
  std::string local_reset_commands;
  std::optional<pattern::TapStil::Timing> stil_timing;
  std::map<std::string, pattern::TapStil::Timing> stil_clock_timing;
  pattern::ActiveTckTiming active_tck;
  std::vector<PatternSet> sets;
  std::vector<std::string> setup, end;
  std::string setup_state, end_state;
  bool strict_ieee = false;
  bool debug = false, physical = false, model_readback = false;
};
Options Parse(int argc, char** argv) {
  Options result;
  for (int i = 1; i < argc; ++i) {
    const std::string option = argv[i];
    const auto value_arg = [&]() -> std::string {
      if (i + 1 == argc || std::string(argv[i + 1]).empty() ||
          std::string(argv[i + 1]).rfind("--", 0) == 0) {
        throw std::runtime_error("missing value for " + option);
      }
      return argv[++i];
    };
    if (option == "--pattern_set") {
      const auto name = value_arg();
      if (std::any_of(result.sets.begin(), result.sets.end(),
                      [&](const auto& set) { return set.name == name; })) {
        throw std::runtime_error("duplicate pattern set " + name);
      }
      result.sets.push_back({name, "", result.pdl.size()});
      continue;
    }
    if (option == "--no_initial_ireset" || option == "--network_end_state") {
      if (result.sets.empty()) {
        throw std::runtime_error(option + " requires --pattern_set");
      }
      auto& set = result.sets.back();
      if (option == "--no_initial_ireset") {
        set.reset = false;
      } else {
        set.end_state = value_arg();
        if (set.end_state != "keep" && set.end_state != "reset" &&
            set.end_state != "initial") {
          throw std::runtime_error("invalid pattern-set network end state " +
                                   set.end_state);
        }
      }
      continue;
    }
    if (option == "--test_setup_icall" || option == "--test_end_icall") {
      auto& call = option == "--test_setup_icall" ? result.setup : result.end;
      call = {"iCall", value_arg()};
      while (i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0) {
        call.emplace_back(argv[++i]);
      }
      continue;
    }
    if (option == "--test_setup_network_end_state" ||
        option == "--test_end_network_end_state") {
      auto& mode = option == "--test_setup_network_end_state"
                       ? result.setup_state
                       : result.end_state;
      mode = value_arg();
      if (mode != "keep" && mode != "reset" && mode != "reset_all") {
        throw std::runtime_error("invalid scan procedure network end state " +
                                 mode);
      }
      continue;
    }
    if (option == "--strict-ieee") {
      result.strict_ieee = true;
      continue;
    }
    if (option == "--model_readback") {
      result.model_readback = true;
      continue;
    }
    if (option == "--physical_pdl") {
      result.physical = true;
      continue;
    }
    if (option == "--active_tck_period") {
      if (result.active_tck.period) {
        throw std::runtime_error("repeated option " + option);
      }
      const auto arg = value_arg();
      const auto end = arg.data() + arg.size();
      const auto parsed =
          std::from_chars(arg.data(), end, result.active_tck.period);
      if (parsed.ec != std::errc{} || parsed.ptr != end ||
          !result.active_tck.period) {
        throw std::runtime_error(
            "--active_tck_period requires positive whole ns");
      }
      continue;
    }
    if (option == "--stil_timing" || option == "--stil_clock_timing") {
      const auto pin = option == "--stil_clock_timing" ? value_arg() : "";
      pattern::TapStil::Timing timing;
      for (auto& value : timing) {
        const auto arg = value_arg();
        const auto end = arg.data() + arg.size();
        const auto parsed = std::from_chars(arg.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end) {
          throw std::runtime_error("STIL timing requires unsigned whole ns");
        }
      }
      pattern::TapStil::ValidateTiming(timing);
      if (pin.empty()) {
        if (result.stil_timing) {
          throw std::runtime_error("repeated option " + option);
        }
        result.stil_timing = timing;
      } else if (!result.stil_clock_timing.emplace(pin, timing).second) {
        throw std::runtime_error("duplicate STIL timing for TCK pin " + pin);
      }
      continue;
    }
    if (option == "--debug") {
      result.debug = true;
      continue;
    }
    if (option == "--bsdl") {
      if (i + 2 >= argc || std::string(argv[i + 1]).empty() ||
          std::string(argv[i + 2]).empty() ||
          std::string(argv[i + 1]).rfind("--", 0) == 0 ||
          std::string(argv[i + 2]).rfind("--", 0) == 0) {
        throw std::runtime_error("--bsdl requires ENTITY FILE");
      }
      result.bsdl.emplace_back(argv[i + 1], argv[i + 2]);
      i += 2;
      continue;
    }
    const bool skip_child_blocks = option == "--skip_child_blocks" ||
                                   option == "--skip_child_block" ||
                                   option == "--skip";
    if (option == "--icl" || option == "--pdl" || skip_child_blocks) {
      auto& files = option == "--icl" ? result.icl : result.pdl;
      const int before = i;
      while (i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0) {
        const char* path = argv[++i];
        if (skip_child_blocks) {
          result.skip_child_blocks.emplace(path);
        } else {
          files.emplace_back(path);
        }
      }
      if (i == before) {
        throw std::runtime_error("missing files for " + option);
      }
      continue;
    }
    std::string* value = nullptr;
    if (option == "--top_module") {
      value = &result.top;
    } else if (option == "--output") {
      value = &result.output;
    } else if (option == "--log") {
      value = &result.log;
    } else if (option == "--only_release_local_reset") {
      value = &result.local_reset;
    } else if (option == "--local_reset_commands") {
      value = &result.local_reset_commands;
    } else if (option == "--local_reset_structure") {
      value = &result.local_reset_structure;
    } else if (option == "--stil") {
      value = &result.stil;
    } else {
      throw std::runtime_error("unknown option " + option);
    }
    if (!value->empty()) throw std::runtime_error("repeated option " + option);
    if (i + 1 == argc || std::string(argv[i + 1]).rfind("--", 0) == 0) {
      throw std::runtime_error("missing value for " + option);
    }
    *value = argv[++i];
    if (value->empty()) throw std::runtime_error("empty value for " + option);
  }
  if ((!result.setup_state.empty() && result.setup.empty()) ||
      (!result.end_state.empty() && result.end.empty())) {
    throw std::runtime_error(
        "scan procedure end state requires its registered iCall");
  }
  if (!result.sets.empty() && (!result.setup.empty() || !result.end.empty())) {
    throw std::runtime_error(
        "named IJTAG sets and scan setup/end procedures use separate contexts");
  }
  if (result.icl.empty() ||
      (result.pdl.empty() && result.local_reset_structure.empty())) {
    throw std::runtime_error("--icl and --pdl inputs are required");
  }
  if (result.pdl.empty() &&
      (!result.output.empty() || !result.local_reset.empty() ||
       !result.local_reset_commands.empty() || result.debug ||
       result.physical || result.model_readback || !result.sets.empty() ||
       !result.setup.empty() || !result.end.empty() || !result.stil.empty() ||
       result.active_tck.period || result.stil_timing ||
       !result.stil_clock_timing.empty())) {
    throw std::runtime_error("pattern generation options require --pdl");
  }
  if (!result.skip_child_blocks.empty()) {
    const std::set<std::string> inputs(result.icl.begin(), result.icl.end());
    for (const auto& path : result.skip_child_blocks) {
      if (!inputs.count(path)) {
        throw std::runtime_error(path + " is not in --icl");
      }
    }
  }
  if (result.physical && !result.local_reset_commands.empty()) {
    throw std::runtime_error(
        "--physical_pdl cannot use --local_reset_commands");
  }
  if (result.physical && !result.local_reset.empty()) {
    throw std::runtime_error(
        "--physical_pdl cannot use --only_release_local_reset");
  }
  if (!result.stil.empty() && !result.stil_timing) {
    throw std::runtime_error("--stil requires --stil_timing");
  }
  const bool replay_timing =
      result.active_tck.period && !result.stil_clock_timing.empty();
  if (replay_timing && !result.stil_timing) {
    throw std::runtime_error(
        "per-clock active TCK timing requires --stil_timing");
  }
  if (result.stil_timing && result.stil.empty() && !replay_timing) {
    throw std::runtime_error("--stil_timing requires --stil");
  }
  if (!result.stil_clock_timing.empty() && result.stil.empty() &&
      !replay_timing) {
    throw std::runtime_error("--stil_clock_timing requires --stil");
  }
  if (!result.stil.empty() &&
      (result.model_readback || !result.local_reset.empty())) {
    throw std::runtime_error(
        "--stil cannot use modeled readback or local-reset generation");
  }
  return result;
}
void BindActiveTckTiming(Options& options, const pattern::Netlist& netlist) {
  auto& active = options.active_tck;
  if (!active.period) return;
  if (netlist.taps.empty()) {
    if (options.physical || options.stil_timing) {
      throw std::runtime_error(
          "physical and STIL active TCK waits require a bound TAP route");
    }
    return;
  }
  if (options.stil_clock_timing.empty()) return;
  auto timings = pattern::ResolveTapTimings(netlist, *options.stil_timing,
                                            options.stil_clock_timing);
  const auto first_period = timings.begin()->second[0];
  active.unequal_periods = std::any_of(
      timings.begin(), timings.end(),
      [&](const auto& entry) { return entry.second[0] != first_period; });
  if (!active.unequal_periods) {
    if (options.stil.empty() && first_period != active.period) {
      throw std::runtime_error(
          "active TCK period differs from STIL TCK period");
    }
  } else {
    for (const auto& [id, timing] : timings) {
      if (!options.stil_clock_timing.count(netlist.nodes[id].name) &&
          timing[0] != active.period) {
        throw std::runtime_error(
            "active TCK period differs from the default STIL period");
      }
    }
  }
  active.timeplates = std::move(timings);
}
std::string Read(const std::string& path) {
  std::ifstream input(path, std::ios::binary);
  std::string text;
  if (!input || !toolsets::ReadTextStream(input, &text) ||
      text.find('\0') != std::string::npos) {
    throw std::runtime_error("cannot read text input " + path);
  }
  return text;
}
std::string Command(const std::vector<std::string>& words,
                    bool in_proc = false) {
  if (words.size() == 3 && words[0] == "iNote" &&
      (words[1] == "-comment" || words[1] == "-status")) {
    std::string result = "iNote " + words[1] + " \"";
    for (char c : words[2]) {
      if (c == '\n') {
        result += "\\n";
      } else if (c == '\r') {
        result += "\\r";
      } else if (c == '\t') {
        result += "\\t";
      } else {
        if (std::string("\\\"$[]").find(c) != std::string::npos ||
            (in_proc && (c == '{' || c == '}'))) {
          result += '\\';
        }
        result += c;
      }
    }
    return result + "\"\n";
  }
  Tcl_DString list;
  Tcl_DStringInit(&list);
  for (const auto& word : words) Tcl_DStringAppendElement(&list, word.c_str());
  const std::string result = std::string(Tcl_DStringValue(&list)) + "\n";
  Tcl_DStringFree(&list);
  return result;
}
std::string PatternHeader(const std::string& top, bool strict) {
  const auto binding = Command({"iProcsForModule", top});
  if (!strict) return "iPDLLevel 0\n" + binding;
  return "iPDLLevel 0 -version STD_1687_2014\n" + binding +
         "# icl-pattern-generation entry\niProc generated_pattern {} {\n";
}

// §7.5.4 leaves the entry point to the tool. A library, even one declaring
// the same procedure, must not run implicitly alongside an explicit caller.
bool StandalonePattern(const std::string& source, const std::string& top) {
  if (source.rfind(PatternHeader(top, true), 0) != 0) {
    return false;
  }
  pdl::ParseContext raw;
  raw.analyze = false;
  const pdl::Document document(source, false, raw);
  // Combining files adds separators. A marked library followed by a
  // comment-only file must stay inert when replaying a reset rewrite.
  return document.ok() && !document.commands().empty() &&
         !document.commands().back().words.empty() &&
         document.commands().back().range.end == source.size() &&
         std::count_if(document.commands().begin(), document.commands().end(),
                       [](const auto& c) { return !c.words.empty(); }) == 3;
}

void FinishPattern(std::string& text, const std::string& top, bool modeled,
                   bool strict) {
  const auto header = PatternHeader(top, false);
  if (text.rfind(header, 0) != 0) {
    throw std::runtime_error("missing generated PDL header");
  }
  if (modeled) {
    text.insert(header.size(),
                Command({"iNote", pattern::kModeledReadbackNote}));
  }
  if (!strict) return;
  // Tcl list quoting turns indexed targets into {p[3]}. IEEE level 0
  // needs a bare p(3). Leave literal note payloads alone.
  if (text.find('[') != std::string::npos) {
    pdl::ParseContext raw;
    raw.analyze = false;
    const pdl::Document commands(text, false, raw);
    size_t start = 0;
    text.clear();
    for (const auto& command : commands.commands()) {
      if (command.words.empty() || command.words.front().value == "iNote") {
        continue;
      }
      for (const auto& word : command.words) {
        if (commands.source()[word.range.begin] != '{' ||
            word.value.find('[') == std::string::npos) {
          continue;
        }
        text.append(commands.source(), start, word.range.begin - start);
        for (char c : word.value) text += c == '[' ? '(' : c == ']' ? ')' : c;
        start = word.range.end;
      }
    }
    text.append(commands.source(), start);
  }
  if (text.size() == header.size()) text += ";\n";
  text.replace(0, header.size(), PatternHeader(top, true));
  text += "}\n";
  pdl::ParseContext context;
  context.strict_ieee = true;
  const pdl::Document checked(text, false, context);
  if (!checked.ok()) {
    throw std::runtime_error("generated strict PDL at line " +
                             std::to_string(checked.error_line()) + ": " +
                             checked.error_message());
  }
}

std::string SliceName(const pattern::NetlistNode& node, size_t begin,
                      size_t end) {
  if (!begin && end == node.Width()) return node.name;
  const auto index = [&](size_t n) {
    const auto d = static_cast<int64_t>(n);
    return node.left + (node.left <= node.right ? d : -d);
  };
  auto target = node.BaseName() + "[" + std::to_string(index(begin));
  if (end - begin > 1) target += ":" + std::to_string(index(end - 1));
  return target + "]";
}

template <typename Predicate>
void WriteSlices(std::string& out, const pattern::NetlistNode& node,
                 const std::string& bits, Predicate include) {
  // Write only changed bits; padding a slice with an unknown can otherwise
  // overwrite a sibling bit that the caller deliberately left unspecified.
  for (size_t i = 0; i < bits.size();) {
    if (!include(i)) {
      ++i;
      continue;
    }
    size_t j = i + 1;
    while (j < bits.size() && include(j)) ++j;
    const auto target = SliceName(node, i, j);
    out += Command({"iWrite", target, "0b" + bits.substr(i, j - i)});
    i = j;
  }
}
bool InformationalNote(const pattern::Operation& operation) {
  return pattern::IsRawHistoryOmissionNote(operation) ||
         pattern::IsStatusClearNote(operation) ||
         (pattern::IsModeledChildHistoryNote(operation) &&
          !operation.modeled_raw_history);
}
std::string OperationText(const pattern::Operation& operation,
                          bool modeled_named = false, bool in_proc = false) {
  if (operation.command == "iGetStatus") {
    return Command({"iNote", "-comment",
                    pattern::StatusClearNoteText(operation.arguments.at(1))});
  }
  if (operation.command == "iNote" && operation.raw_history_omitted) return "";
  std::vector<std::string> words{operation.command};
  words.insert(words.end(), operation.arguments.begin(),
               operation.arguments.end());
  if (InformationalNote(operation)) {
    // Normalization or elision must not activate an unconsumed source note.
    words[2] = "informational " + words[2];
  }
  return (operation.command == "iScan" && operation.raw_history_omitted
              ? Command(
                    {"iNote", "-comment",
                     pattern::RawHistoryOmissionText(operation, modeled_named)})
              : "") +
         Command(words, in_proc);
}
std::optional<std::string> GenerateOpaque(
    const pattern::Netlist& netlist,
    const std::vector<pattern::Operation>& operations) {
  const auto lowered = pattern::LowerOpaqueScans(netlist, operations);
  if (!lowered) return std::nullopt;
  std::string result = PatternHeader(netlist.top_module, false);
  for (const auto& operation : *lowered) {
    result += OperationText(operation, false, netlist.strict_ieee);
  }
  const pdl::Document validated(result);
  if (!validated.ok()) {
    throw std::runtime_error("generated opaque PDL failed shared parser: " +
                             validated.error_message());
  }
  return result;
}
// Validate forwarding paths before solving instrument-driven reset cones.
void ValidateResetSources(const pattern::Netlist& netlist) {
  const size_t missing = std::numeric_limits<size_t>::max();
  std::set<size_t> verified;
  for (const auto& target : netlist.nodes) {
    if (!target.reset) continue;
    auto bit = *target.reset;
    std::set<size_t> path;
    while (bit.node != missing && !verified.count(bit.node)) {
      const auto& node = netlist.nodes.at(bit.node);
      if (!path.insert(bit.node).second) {
        throw std::runtime_error(node.origin + ": cyclic local-reset path at " +
                                 node.name);
      }
      if (node.kind != "ResetPort" && node.kind != "ToResetPort") {
        break;
      }
      const auto source = node.inputs.find("Source");
      if (source == node.inputs.end() && node.kind == "ResetPort" &&
          node.scope == 0) {
        break;
      }
      if (source == node.inputs.end() || source->second.size() != 1) {
        throw std::runtime_error(
            node.origin + ": unresolved local-reset path at " + node.name);
      }
      bit = source->second.front();
    }
    if (bit.node == missing &&
        bit.virtual_signal == pattern::VirtualSignal::kNone &&
        bit.constant != '0' && bit.constant != '1') {
      throw std::runtime_error(
          target.origin + ": unknown local-reset source for " + target.name);
    }
    verified.insert(path.begin(), path.end());
  }
}
using ResetPreview = pattern::ScanScheduler::ResetPreview;
using ResetPlan = std::vector<std::vector<pattern::Operation>>;
using ResetEdits = std::map<std::pair<size_t, size_t>, std::string>;
using ResetVariants = std::map<std::pair<size_t, size_t>,
                               std::map<std::vector<std::string>, std::string>>;
using ResetOccurrences = std::map<const pattern::SourceAction*, std::string>;
struct InvocationState {
  std::string setup, cleanup, verify;
};

InvocationState InvocationEdits(
    const std::vector<std::string>& sources,
    const std::vector<pattern::SourceAction>& actions,
    const ResetOccurrences& preambles, int final_level, ResetEdits* edits) {
  const std::string prefix = "IclPatternReset";
  std::set<size_t> used;
  for (const auto& source : sources) {
    size_t offset = 0;
    while ((offset = source.find(prefix, offset)) != std::string::npos) {
      offset += prefix.size();
      const auto end = source.find_first_not_of("0123456789", offset);
      const auto length =
          (end == std::string::npos ? source.size() : end) - offset;
      size_t value = 0;
      const auto parsed = std::from_chars(
          source.data() + offset, source.data() + offset + length, value);
      if (parsed.ec == std::errc{}) used.insert(value);
      offset += length;
    }
  }
  size_t suffix = 0;
  while (used.count(suffix)) ++suffix;
  const std::string name = "::" + prefix + std::to_string(suffix);
  const auto list = [](const std::vector<std::string>& words) {
    auto result = Command(words);
    result.pop_back();
    return result;
  };
  std::string setup = "if {[namespace exists " + name +
                      "]} {error {local-reset namespace collision}}\n" +
                      Command({"namespace", "eval", name, ""}) +
                      Command({"set", name + "::position(failed)", "0"});
  std::string cleanup =
      "\n\niPDLLevel 1\nif {[set " + name +
      "::position(failed)]} {error {local-reset invocation mismatch}}\n";
  std::map<std::pair<size_t, size_t>, std::vector<const pattern::SourceAction*>>
      sites;
  for (const auto& action : actions) {
    sites[{action.source, action.offset}].push_back(&action);
  }
  size_t id = 0;
  for (const auto& [site, calls] : sites) {
    const bool needed =
        std::any_of(calls.begin(), calls.end(), [&](const auto* call) {
          const auto found = preambles.find(call);
          return found != preambles.end() && !found->second.empty();
        });
    if (!needed) continue;
    if (site.first >= sources.size()) {
      throw std::runtime_error(
          "local-reset rewrite needs a literal source write/call site");
    }
    std::map<std::pair<std::vector<std::string>, std::string>, size_t> records;
    std::vector<std::string> values, sequence;
    for (const auto* call : calls) {
      const auto found = preambles.find(call);
      const std::string preamble =
          found == preambles.end() ? "" : found->second;
      const auto key = std::make_pair(call->arguments, preamble);
      const auto [entry, inserted] = records.emplace(key, values.size());
      if (inserted) values.push_back(list({list(call->arguments), preamble}));
      sequence.push_back(std::to_string(entry->second));
    }
    const auto index = "(" + std::to_string(id++) + ")";
    const auto position = name + "::position" + index;
    const auto record = name + "::records" + index;
    const auto order = name + "::sequence" + index;
    setup += Command({"set", position, "0"}) +
             Command({"set", record, list(values)}) +
             Command({"set", order, list(sequence)});
    (*edits)[site] = "set position [set " + position + "]\nset sequence [set " +
                     order +
                     "]\n"
                     "if {$position >= [llength $sequence]} {set " +
                     name +
                     "::position(failed) 1; error {unexpected "
                     "local-reset invocation}}\n"
                     "set record [lindex [set " +
                     record +
                     "] [lindex $sequence $position]]\n"
                     "if {[lrange $args 1 end] ne [lindex $record 0]} {set " +
                     name +
                     "::position(failed) 1; error "
                     "{unrecognized local-reset caller arguments}}\n"
                     "incr " +
                     position + "\neval [lindex $record 1]\n";
    cleanup += "if {[set " + position + "] != " + std::to_string(calls.size()) +
               "} {error {missing local-reset invocation}}\n";
    cleanup += "if {![string equal [set " + record + "] " +
               list({list(values)}) + "] || ![string equal [set " + order +
               "] " + list({list(sequence)}) +
               "]} {error {local-reset namespace interference}}\n";
  }
  if (!id) return {};
  const auto variables =
      list({name + "::position", name + "::records", name + "::sequence"});
  cleanup += "if {[namespace children " + name + "] ne {} || [info commands " +
             name + "::*] ne {} || [lsort [info vars " + name + "::*]] ne " +
             list({variables}) +
             "} {error {local-reset namespace interference}}\n";
  cleanup += "if {[array size " + name +
             "::position] != " + std::to_string(id + 1) + " || [array size " +
             name + "::records] != " + std::to_string(id) + " || [array size " +
             name + "::sequence] != " + std::to_string(id) +
             "} {error {local-reset namespace interference}}\n";
  cleanup += Command({"namespace", "delete", name});
  std::string verify =
      "iPDLLevel 1\nif {[namespace exists " + name +
      "]} {error {local-reset invocation cleanup did not complete}}\n";
  if (final_level != 1) {
    cleanup += Command({"iPDLLevel", std::to_string(final_level)});
    verify += Command({"iPDLLevel", std::to_string(final_level)});
  }
  return {setup, cleanup, verify};
}
// Only the successful main schedule can publish diagnostics or shorten its
// logical PDL. Previews, merge retries and reset-only verification are private.
struct ResetOutput {
  explicit ResetOutput(const std::vector<std::string>& files) : files(files) {}
  const std::vector<std::string>& files;
  std::string report;
  std::optional<std::string> commands;
  std::vector<std::pair<size_t, size_t>> holds;
};

class LocalResetTrace {
 public:
  LocalResetTrace(const pattern::Netlist& netlist,
                  const pattern::ScanScheduler& scheduler, ResetOutput* output)
      : netlist_(netlist), scheduler_(scheduler), output_(output) {
    if (!output_) return;
    output_->report.clear();
    output_->holds.clear();
    sources_ = scheduler.LocalResetSources();
    for (const auto& [id, controls] : sources_) {
      signals_.push_back(*netlist.nodes[id].reset);
      for (const auto& bit : controls) {
        drivers_.emplace(netlist.nodes.at(bit.first).name, bit.first);
        positions_.emplace(bit, 0);
      }
    }
    for (auto& [bit, position] : positions_) {
      position = signals_.size();
      signals_.push_back({bit.first, bit.second});
    }
    if (output_->commands) {
      output_->commands->clear();
      release_levels_ = scheduler_.ResetLevels(signals_);
    }
  }

  void Queue(const pattern::Operation& op, const pattern::PdlTarget& target) {
    if (sources_.empty()) return;
    accesses_.push_back(&op);
    if (op.command != "iWrite") return;
    for (const auto& bit : target.bits) {
      if (bit.node < netlist_.nodes.size() &&
          drivers_.count(netlist_.nodes[bit.node].name)) {
        writes_[{bit.node, bit.index}] = &op;
      }
    }
  }

  // Collect candidate omissions only. The entire shortened pattern must
  // regenerate the original scan loads before any omission is accepted.
  void Load(const std::string& name, const std::string& bits, size_t begin,
            size_t end, bool other_goals) {
    const auto found = drivers_.find(name);
    if (found == drivers_.end()) return;
    const size_t id = found->second;
    const auto write =
        writes_.lower_bound({id, std::numeric_limits<int64_t>::min()});
    const bool explicit_write =
        write != writes_.end() && write->first.first == id;
    auto& last = loads_[id];
    if (!explicit_write && other_goals && last == bits &&
        bits.find('x') == std::string::npos) {
      output_->holds.emplace_back(begin, end);
    }
    last = bits;
  }

  void ObservePreparation() {
    if (!sources_.empty() && output_->commands) {
      RecordReleases(scheduler_.ResetLevels(signals_), true);
    }
  }

  void Observe(const pattern::Operation& op,
               const std::vector<pattern::Operation>& scans = {}) {
    if (sources_.empty()) return;
    const auto levels = scheduler_.ResetLevels(signals_);
    if (output_->commands) {
      RecordReleases(levels, op.command == "iApply" && scans.empty());
    }
    std::set<Key> changed;
    std::string affected;
    size_t index = 0;
    for (const auto& [id, controls] : sources_) {
      // Reset references are polarity-normalized by the elaborator.
      if (levels[index] == '1' && !previous_.empty() &&
          previous_[index] == '0') {
        const auto& node = netlist_.nodes[id];
        const auto& scope = netlist_.scopes.at(node.scope);
        const auto& pin = netlist_.nodes.at(signals_[index].node);
        affected +=
            "  Instance = " + (scope.path.empty() ? "<top>" : scope.path) +
            "  Module = " + scope.definition.name() + "  Reset = " + pin.name +
            "\n";
        if (controls.size() == 1) {
          changed.insert(*controls.begin());
        } else {
          const auto active = scheduler_.ActiveResetControls(signals_[index]);
          changed.insert(active.begin(), active.end());
        }
      }
      ++index;
    }
    // Lifecycle resets and routing cleanup have synthetic origins. They
    // change the next snapshot but are not commands from the user's files.
    const auto from_input = [&](const pattern::Operation& command) {
      return std::any_of(
          output_->files.begin(), output_->files.end(), [&](const auto& file) {
            return command.origin.compare(0, file.size(), file) == 0 &&
                   command.origin.size() > file.size() &&
                   command.origin[file.size()] == ':';
          });
    };
    if (!affected.empty() &&
        (from_input(op) || (op.command == "iApply" &&
                            std::any_of(accesses_.begin(), accesses_.end(),
                                        [&](const auto* access) {
                                          return from_input(*access);
                                        })))) {
      auto& report = output_->report;
      report += "\nLocal reset reasserted\n" + affected;
      std::set<const pattern::Operation*> effective;
      for (const auto& bit : changed) {
        const auto position = positions_.at(bit);
        const char before = previous_[position], after = levels[position];
        if (before == after) continue;
        const auto& node = netlist_.nodes[bit.first];
        auto name = node.name;
        if (node.indexed) {
          name = node.BaseName() + "[" + std::to_string(bit.second) + "]";
        }
        report +=
            "  Reset control = " + name + " " + before + " -> " + after + "\n";
        const auto write = writes_.find(bit);
        if (write != writes_.end()) effective.insert(write->second);
      }
      if (op.command == "iApply") {
        std::set<const pattern::Operation*> applied;
        for (const auto* access : accesses_) {
          if (!effective.empty() && !effective.count(access)) continue;
          Describe(effective.empty() ? "Queued" : "Command", *access);
          const auto* site = access->merged_apply.get();
          if (site && applied.insert(site).second) {
            Describe("Applied by", *site);
          }
        }
        for (const auto& scan : scans) Describe("Command", scan);
        if (applied.empty()) Describe("Applied by", op);
      } else {
        Describe("Command", op);
      }
    }
    if (op.command == "iApply" || op.command == "iReset") {
      accesses_.clear();
      writes_.clear();
    }
    if (op.command == "iReset" || !scans.empty()) loads_.clear();
    previous_ = levels;
    // A wait, state assumption or upstream reset can change the driver
    // without scanning it. Invalidate only the loads that changed.
    for (const auto& [bit, position] : positions_) {
      const auto load = loads_.find(bit.first);
      if (load == loads_.end()) continue;
      const auto& node = netlist_.nodes[bit.first];
      if (load->second.at(std::abs(bit.second - node.left)) !=
          levels[position]) {
        loads_.erase(load);
      }
    }
  }

  void FinishCommands() const {
    if (!output_ || !output_->commands) return;
    auto& text = *output_->commands;
    std::set<std::string> seen;
    for (const auto& [apply, releases] : releases_) {
      for (const auto& layer : scheduler_.GroupResetWrites(releases)) {
        const auto begin = text.size();
        for (const auto& write : layer) {
          auto command =
              Command({"iWrite", write.arguments[0], write.arguments[1]});
          if (seen.insert(command).second) text += command;
        }
        if (text.size() != begin) text += "iApply\n";
      }
    }
  }

 private:
  void RecordReleases(const std::string& levels, bool applied) {
    // Several applies may provide different bits of a single release.
    // Keep the original apply of each change until the reset goes inactive.
    // A global reset can leave driven pins unchanged. Invalidate only
    // changed bits, and track mixed scan preparation separately from reports.
    const auto before = std::exchange(release_levels_, levels);
    for (const auto& [bit, position] : positions_) {
      if (before[position] == levels[position]) continue;
      if (applied && levels[position] != 'x') {
        supplied_[bit] = apply_;
      } else {
        supplied_.erase(bit);
      }
    }
    if (!applied) return;
    for (size_t signal = 0; signal < sources_.size(); ++signal) {
      if (levels[signal] != '0' || before[signal] == '0') continue;
      const auto active = scheduler_.ReleaseControls(signals_[signal]);
      for (const auto& bit : active) {
        const auto supplied = supplied_.find(bit);
        if (supplied == supplied_.end()) continue;
        const auto& node = netlist_.nodes.at(bit.first);
        auto& bits = releases_[supplied->second]
                         .try_emplace(bit.first, node.Width(), 'x')
                         .first->second;
        bits.at(std::abs(bit.second - node.left)) = levels[positions_.at(bit)];
        supplied_.erase(supplied);
      }
    }
    ++apply_;
  }

  void Describe(const std::string& label, const pattern::Operation& op) {
    const auto& scope = netlist_.scopes.at(op.procedure_scope);
    auto& report = output_->report;
    report += "  " + label + " = " + OperationText(op) +
              "    Source = " + op.origin +
              "\n    Module = " + scope.definition.name() + "\n    iProc = ";
    if (op.call_stack.empty()) {
      report += "<top-level>\n";
    } else {
      report += op.call_stack.back() + "\n";
      for (size_t i = op.call_stack.size() - 1; i > 0; --i) {
        report += "    while " + op.call_stack[i - 1] + "\n";
      }
    }
  }
  const pattern::Netlist& netlist_;
  const pattern::ScanScheduler& scheduler_;
  ResetOutput* output_;
  using Key = std::pair<size_t, int64_t>;
  pattern::ScanScheduler::ResetSources sources_;
  std::map<Key, size_t> positions_;
  std::vector<pattern::BitReference> signals_;
  std::string previous_, release_levels_;
  size_t apply_ = 0;
  std::map<Key, size_t> supplied_;
  std::map<size_t, std::map<size_t, std::string>> releases_;
  std::map<std::string, size_t> drivers_;
  std::map<size_t, std::string> loads_;
  std::vector<const pattern::Operation*> accesses_;
  std::map<Key, const pattern::Operation*> writes_;
};

struct PhaseCheckpoint {
  size_t cursor = 0;
  std::unique_ptr<pattern::ScanScheduler> scheduler;
  std::unique_ptr<pattern::ResourceReservations> reservations;
  std::unique_ptr<pattern::SystemClocks> clocks;
  std::set<std::pair<size_t, int64_t>> written;
};
bool IsElapsedWait(const pattern::Operation& operation) {
  return operation.command == "iRunLoop" && operation.arguments.size() == 2 &&
         operation.arguments.front() == "-time";
}
std::string Generate(
    const pattern::Netlist& netlist,
    const std::vector<pattern::Operation>& operations,
    const std::vector<pattern::SourceAction>* actions = nullptr,
    ResetEdits* edits = nullptr,
    std::vector<pattern::Operation>* rewritten = nullptr,
    const pattern::ScanScheduler* initial = nullptr,
    const pattern::ResourceReservations* initial_reservations = nullptr,
    bool finalize = true, const pattern::SystemClocks* initial_clocks = nullptr,
    ResetVariants* variants = nullptr, bool physical = false,
    ResetOccurrences* occurrences = nullptr, bool modeled_readback = false,
    bool retain_clocks = false, PhaseCheckpoint* phase = nullptr,
    pattern::TapStil* stil = nullptr,
    const pattern::ActiveTckTiming& active_tck = {},
    ResetOutput* reset_output = nullptr, ResetPreview* blocked = nullptr) {
  retain_clocks =
      retain_clocks ||
      std::any_of(operations.begin(), operations.end(), [](const auto& op) {
        return op.command == "iClockOverride" && op.arguments.size() > 1 &&
               op.arguments[1] == "-period";
      });
  pattern::ScanScheduler::Observation observe;
  if (modeled_readback) observe = [](const auto&, const auto&) {};
  if (physical) {
    const std::set<std::string> allowed = {"iWrite",   "iRead",      "iApply",
                                           "iReset",   "iNote",      "iTake",
                                           "iRelease", "iGetStatus", "iClock"};
    for (const auto& op : operations) {
      if (op.callback || (op.command == "iScan" && !netlist.taps.empty())) {
        continue;
      }
      if (!allowed.count(op.command) &&
          !(op.command == "iRunLoop" &&
            (pattern::TckIdleCount(op.arguments) ||
             pattern::SckWaitTarget(op.arguments) ||
             (!netlist.taps.empty() && IsElapsedWait(op))))) {
        throw std::runtime_error(
            op.origin +
            ": unsupported operation in physical PDL: " + op.command);
      }
    }
  }
  if (stil) {
    const std::set<std::string> allowed = {"iWrite",   "iRead", "iApply",
                                           "iReset",   "iNote", "iTake",
                                           "iRelease", "iScan"};
    for (const auto& op : operations) {
      if (!op.callback && op.command == "iRunLoop" &&
          (pattern::TckIdleCount(op.arguments) || IsElapsedWait(op))) {
        continue;
      }
      if (op.callback || !allowed.count(op.command)) {
        throw std::runtime_error(op.origin + ": unsupported STIL operation " +
                                 op.command);
      }
    }
  }
  if (!physical && !phase && !stil) {
    if (const auto opaque = GenerateOpaque(netlist, operations)) {
      if (rewritten) *rewritten = operations;
      return *opaque;
    }
  }
  pattern::ScanScheduler scheduler =
      initial ? pattern::ScanScheduler(*initial)
              : pattern::ScanScheduler(netlist, stil);
  if (scheduler.HasOpaqueChild()) {
    if (stil) {
      throw std::runtime_error("STIL requires fully modeled scan paths");
    }
    for (const auto& operation : operations) {
      if (physical || operation.command == "iClock" ||
          operation.command == "iClockOverride" ||
          operation.command == "iOverrideScanInterface" ||
          (operation.command == "iRunLoop" &&
           !pattern::TckIdleCount(operation.arguments))) {
        throw std::runtime_error(operation.origin +
                                 ": unsupported opaque child execution mode");
      }
    }
  }
  pattern::ResourceReservations reservations =
      initial_reservations ? *initial_reservations
                           : pattern::ResourceReservations(netlist);
  pattern::SystemClocks clocks =
      initial_clocks ? *initial_clocks : pattern::SystemClocks(netlist);
  if (retain_clocks && !initial_clocks) clocks.RetainClockPrograms(operations);
  z3::context context;
  pattern::QueuedAccesses pending;
  std::map<std::tuple<bool, std::string, std::string>, pattern::Operation>
      pending_scans;
  size_t pending_scan_bits = 0;
  std::optional<pattern::Operation> last_root_scan;
  std::string result = PatternHeader(netlist.top_module, false);
  // Lifecycle checkpoints need timed state, but final replay emits the stream.
  auto* output_stil = phase ? nullptr : stil;
  LocalResetTrace resets(netlist, scheduler, reset_output);
  std::optional<std::set<std::pair<size_t, int64_t>>> selects;
  // Ordinary output drops reservations. When extra shifts depend on a hold,
  // bracket its actual assignment and last use without inventing an iState.
  // Each assigned bit has an independent origin. A new take cannot use
  // that origin until Assigned observes a fresh controlling assignment.
  std::map<std::pair<size_t, size_t>, size_t> assignments;
  std::map<std::tuple<size_t, size_t, size_t>, size_t> holds;
  const auto remember = [&](size_t id, size_t offset, size_t position) {
    const auto held = reservations.Values().find(id);
    if (held != reservations.Values().end() && held->second.at(offset) != 'x')
      assignments[{id, offset}] = position;
  };
  const auto append_steps = [&](const std::vector<pattern::ScanStep>& steps) {
    for (const auto& step : steps) {
      if (output_stil) output_stil->Append(step.tap_vectors);
      if (step.implicit_setup) continue;
      const auto start = result.size();
      for (const auto& [name, bits] : step.writes) {
        if (netlist.strict_ieee && netlist.node_ids.count(name)) {
          const auto id = netlist.node_ids.at(name);
          const auto& node = netlist.nodes[id];
          if (node.kind == "DataInPort" && bits.size() == node.Width()) {
            if (!selects) selects = netlist.SelectFanIn(false);
            // Whole-port scheduler fills can cover reserved select bits.
            WriteSlices(result, node, bits, [&](int64_t offset) {
              auto index =
                  node.left + (node.left <= node.right ? offset : -offset);
              return !selects->count({id, index});
            });
            continue;
          }
        }
        const auto begin = result.size();
        if (!reservations.Values().empty()) {
          const auto node = netlist.node_ids.find(name);
          if (node != netlist.node_ids.end() &&
              reservations.Values().count(node->second)) {
            for (size_t bit = 0; bit < bits.size(); ++bit)
              remember(node->second, bit, begin);
          }
        }
        result += Command({"iWrite", name, "0b" + bits});
        resets.Load(name, bits, begin, result.size(),
                    step.writes.size() > 1 || !step.expected.empty());
      }
      for (const auto& [name, bits] : step.expected) {
        result += Command({"iRead", name, "0b" + bits});
      }
      if (start == result.size()) {
        throw std::runtime_error(
            "scan transaction has no expressible PDL update");
      }
      if (!step.defer_apply) {
        result += step.together ? "iApply -together\n" : "iApply\n";
      }
      if (phase) continue;
      for (const auto& [id, mask] : step.extended_holds) {
        // Callback caller goals can constrain a released bit. Only a live
        // reservation authorizes replay of its earlier assignment.
        const auto live = reservations.Values().find(id);
        for (size_t bit = 0; bit < mask.size(); ++bit) {
          if (mask[bit] == 'x') continue;
          const auto origin = assignments.find({id, bit});
          if (origin == assignments.end() ||
              live == reservations.Values().end() ||
              live->second.at(bit) == 'x') {
            throw std::runtime_error(
                "extended scan requires a replayable assignment to " +
                netlist.nodes.at(id).name);
          }
          holds[{origin->second, id, bit}] = result.size();
        }
      }
    }
  };
  std::map<size_t, const pattern::SourceAction*> starts;
  if (actions) {
    for (const auto& action : *actions) {
      if (action.end > action.begin) {
        starts.emplace(action.begin, &action);
      } else if (variants) {
        (*variants)[{action.source, action.offset}].emplace(action.arguments,
                                                            "");
      }
    }
  }
  size_t covered = 0;
  const pattern::Operation* last_reset = nullptr;
  for (size_t index = 0; index < operations.size(); ++index) {
    std::string preview_failure;
    const auto& operation = operations[index];
    if (operation.command != "iNote") last_root_scan.reset();
    try {
      reservations.Enter(operation.call_stack);
      const auto entry = starts.find(index);
      if (edits && entry != starts.end() && index < covered) {
        const auto& action = *entry->second;
        const auto key = std::make_pair(action.source, action.offset);
        const auto previous = edits->find(key);
        if (previous != edits->end() && !previous->second.empty()) {
          throw std::runtime_error(
              "local-reset insertion would split a repeatedly executed pending "
              "group");
        }
        edits->emplace(key, "");
      }
      if (edits && entry != starts.end() && index >= covered) {
        const auto& action = *entry->second;
        size_t end = action.end;
        bool queued = false;
        // Hoist prerequisites before the whole queue, never insert an apply
        // that would flush a preceding user write early.
        for (size_t next = index; next < end || queued; ++next) {
          if (next >= operations.size()) {
            throw std::runtime_error("unapplied reset rewrite group");
          }
          const auto nested = starts.find(next);
          if (nested != starts.end()) end = std::max(end, nested->second->end);
          const auto& name = operations[next].command;
          if (name == "iWrite" || name == "iRead") queued = true;
          if (name == "iApply" || name == "iReset") queued = false;
          end = std::max(end, next + 1);
        }
        const std::vector<pattern::Operation> group(operations.begin() + index,
                                                    operations.begin() + end);
        const auto contains = [&](const std::string& command) {
          return std::any_of(group.begin(), group.end(), [&](const auto& op) {
            return op.command == command;
          });
        };
        // On the last rewrite attempt, retain the actual post-reset failure
        // even if planning before the call fails before reaching the target.
        const bool diagnose = occurrences && contains("iReset");
        const bool multiple =
            std::count_if(group.begin(), group.end(), [](const auto& op) {
              return op.command == "iApply";
            }) > 1;
        const bool preview_state = contains("iState") || multiple;
        const auto preview = [&](const auto& commands, ResetPreview* needed) {
          ResetEdits strict;
          Generate(netlist, commands, nullptr, &strict, nullptr, &scheduler,
                   &reservations, false, &clocks, nullptr, physical, nullptr,
                   modeled_readback, retain_clocks, nullptr, nullptr,
                   active_tck, nullptr, needed);
        };
        ResetPlan prerequisites;
        bool ready = false;
        if ((preview_state || diagnose) &&
            (contains("iWrite") || contains("iRead"))) {
          try {
            // An earlier apply or iState may supply some control bits. Collect
            // only those still blocked when their queued access takes effect.
            ResetPreview needed;
            preview(group, contains("iReset") ? nullptr : &needed);
            if (!needed.blocked.empty()) {
              prerequisites = scheduler.ResetPrerequisites(
                  group, reservations.Values(), reservations.UnwrittenBits(),
                  &needed);
              // Moving a release earlier can change a later route. Require
              // a strict replay before accepting this smaller preamble.
              std::vector<pattern::Operation> trial;
              for (const auto& layer : prerequisites) {
                reservations.CheckAutomaticWrites(layer);
                trial.insert(trial.end(), layer.begin(), layer.end());
                trial.push_back({"iApply", {}, operation.origin, {}});
              }
              trial.insert(trial.end(), group.begin(), group.end());
              preview(trial, nullptr);
            }
            ready = preview_state;
          } catch (const std::runtime_error& error) {
            // Fall back to planning the complete group at the caller.
            if (diagnose) {
              preview_failure =
                  std::string("\n  original call: ") + error.what();
            }
          }
        }
        if (!ready) {
          prerequisites = scheduler.ResetPrerequisites(
              group, reservations.Values(), reservations.UnwrittenBits());
        }
        if (!prerequisites.empty() && !pending.Empty()) {
          throw std::runtime_error(
              "local-reset insertion would flush pending user operations");
        }
        std::string preamble;
        if (!prerequisites.empty() && !action.prefix.empty()) {
          preamble += "iPrefix -\n";
        }
        for (const auto& layer : prerequisites) {
          reservations.CheckAutomaticWrites(layer);
          scheduler.CheckLocalResets(layer);
          scheduler.Apply(layer, false, reservations.Values(), false, physical,
                          observe);
          clocks.Invalidate();
          if (rewritten) {
            rewritten->insert(rewritten->end(), layer.begin(), layer.end());
            rewritten->push_back({"iApply", {}, operation.origin, {}});
          }
          for (const auto& write : layer) {
            preamble +=
                Command({"iWrite", write.arguments[0], write.arguments[1]});
          }
          preamble += "iApply\n";
        }
        if (!prerequisites.empty() && !action.prefix.empty()) {
          preamble += Command({"iPrefix", action.prefix});
        }
        if (action.source == std::numeric_limits<size_t>::max()) {
          if (!preamble.empty()) {
            throw std::runtime_error(
                "local-reset rewrite needs a literal source write/call site");
          }
        } else {
          const auto key = std::make_pair(action.source, action.offset);
          if (occurrences) {
            occurrences->emplace(&action, preamble);
            if (!preamble.empty()) {
              (*edits)[key] = preamble;
            } else {
              edits->emplace(key, "");
            }
          } else if (variants) {
            auto& alternatives = (*variants)[key];
            const auto previous = alternatives.find(action.arguments);
            if (previous != alternatives.end() &&
                previous->second != preamble) {
              throw std::runtime_error(
                  "local-reset identical caller arguments require different "
                  "releases on repeated execution");
            }
            if (!preamble.empty()) {
              (*edits)[key] = preamble;
            } else {
              edits->emplace(key, "");
            }
            alternatives.emplace(action.arguments, std::move(preamble));
          } else {
            const auto previous = edits->find(key);
            if (previous != edits->end() && previous->second != preamble) {
              throw std::runtime_error(
                  "local-reset source site requires different releases on "
                  "repeated execution");
            }
            edits->emplace(key, std::move(preamble));
          }
        }
        covered = end;
        preview_failure.clear();
      }
      if (rewritten) rewritten->push_back(operation);
      if (operation.callback) continue;
      if (operation.command == "iWrite" || operation.command == "iRead") {
        // Reset may discard this queue, but malformed operands still fail.
        const auto target =
            pattern::ResolvePdlTarget(netlist, operation.arguments.at(0));
        pattern::ValidatePdlAccessTarget(netlist, target,
                                         operation.command == "iRead");
        const auto bits = operation.arguments.size() == 2
                              ? pattern::PdlDataValue(context, netlist, target,
                                                      operation.arguments.at(1))
                              : std::string(target.bits.size(), 'x');
        scheduler.CheckOverride(operation, target.bits);
        pending.Add(operation, target, bits);
        resets.Queue(operation, target);
      } else if (operation.command == "iScan") {
        auto scan = scheduler.NormalizeScan(operation, true);
        const auto fields = pattern::ReadScanFields(scan);
        const auto payload = [](const auto& queued) {
          return queued.arguments[pattern::ReadScanFields(queued).input]
                     .size() -
                 2;
        };
        const auto key = std::make_tuple(
            fields.instruction, scan.arguments[fields.target], fields.chain);
        const auto old = pending_scans.find(key);
        const size_t replaced =
            old == pending_scans.end() ? 0 : payload(old->second);
        const size_t size = pending_scan_bits - replaced + payload(scan);
        if (size > 1024 * 1024) {
          throw std::runtime_error("raw scan queued payload resource limit");
        }
        pending_scan_bits = size;
        pending_scans[key] = std::move(scan);
      } else if (operation.command == "iApply") {
        const auto caller_values =
            reservations.CallbackValues(operation, pending);
        const auto& preserved =
            caller_values ? *caller_values : reservations.Values();
        if (!operation.callback_preserved.empty() && !pending_scans.empty()) {
          throw std::runtime_error(
              "raw scans with callback caller goals are unsupported");
        }
        const auto check_access = [&](const auto& accesses) {
          if (edits) scheduler.CheckLocalResets(accesses, blocked);
          if (!phase && !blocked) return;
          const auto [bits, values] = pending.WriteModel();
          for (size_t i = 0; i < bits.size(); ++i) {
            if (values[i] == 'x') continue;
            if (phase) phase->written.emplace(bits[i].node, bits[i].index);
            if (blocked) blocked->written.emplace(bits[i].node, bits[i].index);
          }
        };
        const bool together =
            pattern::ValidatePdlApplyOptions(operation.arguments);
        if (!pending_scans.empty()) {
          if (!pending.Empty()) {
            if (together) {
              throw std::runtime_error(
                  "mixed raw preparation cannot use iApply -together");
            }
            const bool exact = physical || stil;
            if (exact) {
              pending.CheckPhysicalRawPreparation(
                  netlist, pending_scans.size(), pending_scans.begin()->second);
            }
            const auto& accesses = pending.Operations();
            check_access(accesses);
            const auto steps = scheduler.Apply(accesses, false, preserved, true,
                                               physical, observe);
            if (exact && (steps.size() != 1 || !steps.front().instruction)) {
              throw std::runtime_error(
                  "raw data preparation requires one exact instruction scan");
            }
            clocks.Invalidate();
            reservations.Assigned(accesses, scheduler);
            append_steps(steps);
            resets.ObservePreparation();
            pending.Clear();
          }
          std::vector<pattern::Operation> scans;
          scans.reserve(pending_scans.size());
          for (const auto& [name, scan] : pending_scans) scans.push_back(scan);
          std::set<size_t> assigned;
          std::vector<pattern::ScanStep> preparations;
          std::vector<pattern::TapVector> vectors;
          auto applied = scheduler.ApplyRawScans(
              scans, preserved,
              preserved.empty() && !phase ? nullptr : &assigned, &preparations,
              modeled_readback
                  ? pattern::ScanScheduler::RawObservation{[](const auto&,
                                                              const auto&) {}}
                  : pattern::ScanScheduler::RawObservation{},
              physical, stil ? &vectors : nullptr, together);
          if (output_stil) output_stil->Append(vectors);
          if (phase) {
            for (size_t id : assigned) {
              const auto& n = netlist.nodes[id];
              for (size_t bit = 0; bit < n.Width(); ++bit) {
                const auto delta = static_cast<int64_t>(bit);
                phase->written.emplace(
                    id, n.left + (n.left <= n.right ? delta : -delta));
              }
            }
          }
          reservations.AssignedScans(assigned, scheduler);
          append_steps(preparations);
          // Raw SI refreshes an existing hold. Replay it in place inside
          // that interval, without creating an origin for an unwritten take.
          for (const auto& scan : applied) {
            result += OperationText(
                scan, !pattern::ReadScanFields(scan).chain.empty());
          }
          result += together ? "iApply -together\n" : "iApply\n";
          if (applied.size() == 1) {
            for (const auto& scan : scans) {
              if (scan.arguments.size() < 6) continue;
              const auto client = netlist.node_ids.find(scan.arguments[0]);
              if (client == netlist.node_ids.end() ||
                  !netlist.nodes[client->second].scope) {
                continue;
              }
              pattern::Operation note{
                  "iNote",
                  {"-comment",
                   std::string(scheduler.DynamicRawHistory()
                                   ? pattern::kDynamicChildHistoryNote
                                   : pattern::kModeledChildHistoryNote) +
                       applied[0].arguments[0] + " " + scan.arguments[0] + " " +
                       scan.arguments[5]},
                  scan.origin,
                  scan.call_stack};
              if (scheduler.ModeledRawHistory(note, applied[0])) {
                note.modeled_raw_history = true;
                result += OperationText(note);
              }
            }
            last_root_scan = std::move(applied.front());
          }
          for (const auto& note : scheduler.OpaqueScanNotes()) {
            result += OperationText(note);
          }
          clocks.Invalidate();
          resets.Observe(operation, scans);
          pending_scans.clear();
          pending_scan_bits = 0;
          continue;
        }
        const auto& accesses = pending.Operations();
        check_access(accesses);
        const auto steps = scheduler.Apply(
            accesses, together, preserved, true, physical, observe,
            operation.callback_preserved,
            pattern::ScanScheduler::AdjacentRead(operations, index),
            !reservations.HasReservations());
        clocks.Invalidate();
        reservations.Assigned(accesses, scheduler);
        append_steps(steps);
        if (steps.empty()) result += "iApply\n";
        resets.Observe(operation);
        pending.Clear();
      } else if (operation.command == "iReset") {
        last_reset = &operation;
        const bool synchronous = !operation.arguments.empty();
        std::vector<pattern::TapVector> vectors;
        scheduler.Reset(synchronous, physical, stil ? &vectors : nullptr);
        resets.Observe(operation);
        if (output_stil) output_stil->Append(vectors, true);
        if (phase) phase->written.clear();
        clocks.Invalidate();
        reservations.Reset();
        assignments.clear();
        pending.Clear();
        pending_scans.clear();
        pending_scan_bits = 0;
        result += synchronous ? "iReset -sync\n" : "iReset\n";
      } else if (operation.command == "iOverrideScanInterface") {
        scheduler.Override(operation);
        auto words = operation.arguments;
        words.insert(words.begin(), operation.command);
        result += Command(words);
      } else if (operation.command == "iClockOverride") {
        const bool retained =
            retain_clocks &&
            (operation.arguments.empty() ||
             clocks.RetainsClockProgram(operation.arguments.front()));
        pattern::Operation normalized;
        clocks.Override(operation, context, retained ? &normalized : nullptr);
        if (retained) {
          normalized.arguments.insert(normalized.arguments.begin(),
                                      normalized.command);
          result += Command(normalized.arguments);
        }
      } else if (operation.command == "iClock") {
        const auto& target = operation.arguments.at(0);
        const auto root = clocks.Check(target, scheduler, physical);
        const bool retained =
            retain_clocks && clocks.RetainsClockProgram(target);
        result +=
            Command({"iClock", retained ? clocks.TargetName(target) : root});
      } else if (operation.command == "iRunLoop") {
        const auto caller_values =
            reservations.CallbackValues(operation, pending);
        const auto& preserved =
            caller_values ? *caller_values : reservations.Values();
        if (!pending.Empty()) {
          throw std::runtime_error("iRunLoop has unapplied operations");
        }
        const auto& args = operation.arguments;
        if (IsElapsedWait(operation)) {
          if (!pending_scans.empty()) {
            throw std::runtime_error("iRunLoop has unapplied operations");
          }
          if (!pdl::IsTimeValue(args[1])) {
            throw std::runtime_error("invalid PDL time value");
          }
          if (active_tck.period) {
            if (stil && !active_tck.unequal_periods) {
              stil->CheckActiveTckPeriod(active_tck.period);
            }
            std::vector<pattern::TapVector> vectors;
            const auto cycles = clocks.WaitActiveTck(
                args[1], active_tck, scheduler, preserved, physical,
                output_stil ? &vectors : nullptr);
            if (!vectors.empty()) output_stil->Append(vectors);
            result +=
                cycles ? Command({"iRunLoop", std::to_string(*cycles), "-tck"})
                       : Command({"iRunLoop", "-time", args[1]});
          } else {
            clocks.CheckTimeWait(preserved, &scheduler);
            if (stil) {
              const auto cycles = pattern::ElapsedWaitCycles(
                  args[1], stil->TesterPeriod(), "STIL");
              if (output_stil && cycles) {
                auto vector = scheduler.CaptureIdleTap();
                vector.repetitions = cycles;
                output_stil->Append({std::move(vector)});
              }
            }
            result += Command({"iRunLoop", "-time", args[1]});
          }
          clocks.Invalidate();
        } else if (const auto* count = pattern::TckIdleCount(args)) {
          const auto cycles = pattern::PdlCycleCount(context, *count);
          pattern::TapVector vector;
          scheduler.Idle(cycles, preserved, physical, stil ? &vector : nullptr);
          if (output_stil && cycles) output_stil->Append({std::move(vector)});
          clocks.Invalidate();
          result += Command({"iRunLoop", std::to_string(cycles), "-tck"});
        } else if (const auto* system_clock = pattern::SckWaitTarget(args)) {
          const auto cycles = pattern::PdlCycleCount(context, args[0]);
          const auto wait =
              clocks.Wait(*system_clock, cycles, scheduler, preserved);
          const bool retained =
              retain_clocks && clocks.RetainsClockProgram(*system_clock);
          result += Command(
              {"iRunLoop", std::to_string(retained ? cycles : wait.second),
               "-sck",
               retained ? clocks.TargetName(*system_clock) : wait.first});
        } else {
          throw std::runtime_error(
              "iRunLoop -time requires absolute period models");
        }
        resets.Observe(operation);
      } else if (operation.command == "iState") {
        const bool controlling = operation.arguments.size() != 3 ||
                                 operation.arguments[2] == "-LastWrittenValue";
        const auto& name = operation.arguments.at(0);
        const auto target = pattern::ResolvePdlTarget(netlist, name);
        const auto bits = pattern::PdlNumber(context, operation.arguments.at(1),
                                             target.bits.size());
        if (controlling) {
          scheduler.Assume(
              name, bits,
              reservations.CallbackConstraints(operation, pending, &scheduler));
          clocks.Invalidate();
          pending.Assume(target, bits);
          if (blocked) {
            for (const auto& bit : target.bits) {
              blocked->written.emplace(bit.node, bit.index);
            }
          }
          resets.Observe(operation);
          reservations.Assigned({operation}, scheduler);
          if (!reservations.Values().empty()) {
            for (const auto& bit : target.bits) {
              if (!reservations.Values().count(bit.node)) continue;
              const auto& node = netlist.nodes.at(bit.node);
              remember(bit.node,
                       node.left <= node.right ? bit.index - node.left
                                               : node.left - bit.index,
                       result.size());
            }
          }
          result += Command({"iState", name, "0b" + bits});
        } else {
          for (const auto& bit : target.bits) {
            pattern::ValidateStateTarget(netlist, bit.node);
          }
          result +=
              Command({"iState", name, "0b" + bits, operation.arguments[2]});
        }
      } else if (operation.command == "iTake" ||
                 operation.command == "iRelease") {
        reservations.Change(operation);
      } else if (operation.command == "iMerge" && edits) {
        // Reset-only rewriting retains the original operation indices/text.
        // Normal output uses MergeOperations to order notes and batch calls.
      } else if (operation.command == "iNote" ||
                 operation.command == "iGetStatus") {
        if (operation.command == "iNote") {
          scheduler.RestoreOpaqueScanNote(operation);
        }
        auto note = operation;
        if (pattern::IsModeledChildHistoryNote(note)) {
          note.modeled_raw_history =
              last_root_scan && note.modeled_history_source &&
              note.modeled_history_source ==
                  last_root_scan->modeled_history_source &&
              scheduler.ModeledRawHistory(note, *last_root_scan);
          if (!note.modeled_raw_history) last_root_scan.reset();
        } else {
          last_root_scan.reset();
        }
        if (output_stil && note.command == "iNote" &&
            !note.raw_history_omitted && !note.modeled_raw_history &&
            !note.arguments.empty()) {
          output_stil->AppendNote(InformationalNote(note)
                                      ? "informational " + note.arguments.back()
                                      : note.arguments.back());
        }
        result += OperationText(note, false, netlist.strict_ieee);
      } else {
        throw std::runtime_error(
            "transaction scheduling is not implemented for " +
            operation.command);
      }
    } catch (const std::exception& error) {
      std::string message = operation.origin + ": " +
                            (operation.callback_preserved.empty()
                                 ? ""
                                 : "while preserving callback caller goals: ") +
                            error.what();
      for (const auto& frame : operation.call_stack) {
        message += "\n  while " + frame;
      }
      if (edits && operation.command == "iApply" && last_reset &&
          !operation.call_stack.empty() && !last_reset->call_stack.empty() &&
          operation.call_stack.front() == last_reset->call_stack.front()) {
        message +=
            "\n  caller-only rewrite cannot insert a release inside "
            "this call after iReset at " +
            last_reset->origin;
      }
      throw std::runtime_error(message + preview_failure);
    }
  }
  if (!pending.Empty() || !pending_scans.empty()) {
    throw std::runtime_error("unapplied PDL operations");
  }
  const bool had_transaction = std::any_of(
      operations.begin(), operations.end(), [](const auto& operation) {
        return operation.command == "iApply" || operation.command == "iReset" ||
               operation.command == "iRunLoop";
      });
  if (finalize && had_transaction) {
    try {
      append_steps(scheduler.Apply({}, false, reservations.Values(), false,
                                   physical, observe));
    } catch (const std::exception& error) {
      const auto& last = operations.back();
      std::string message =
          last.origin + ": final iApplyEndState restoration: " + error.what();
      for (const auto& frame : last.call_stack) message += "\n  while " + frame;
      throw std::runtime_error(message);
    }
  }
  resets.FinishCommands();
  if (!holds.empty()) {
    // Earlier optional load omissions use byte offsets in the original text.
    if (reset_output) reset_output->holds.clear();
    std::map<size_t, std::string> inserts;
    // In origin order, a release is inserted before a retake at the same
    // position. Merge only adjacent bits with identical lifetimes.
    for (auto it = holds.begin(); it != holds.end();) {
      const auto [begin, id, first] = it->first;
      const auto end = it->second;
      size_t last = first + 1;
      while (++it != holds.end() &&
             it->first == std::make_tuple(begin, id, last) && it->second == end)
        ++last;
      const auto name = SliceName(netlist.nodes.at(id), first, last);
      inserts[begin] += Command({"iTake", name});
      inserts[end] += Command({"iRelease", name});
    }
    std::string output;
    size_t start = 0;
    for (const auto& [pos, text] : inserts) {
      output.append(result, start, pos - start);
      output += text;
      start = pos;
    }
    output.append(result, start);
    result = std::move(output);
  }
  const pdl::Document validated(result);
  if (!validated.ok()) {
    throw std::runtime_error("generated PDL failed shared parser: " +
                             validated.error_message());
  }
  if (phase) {
    reservations.Enter({});
    phase->scheduler = std::make_unique<pattern::ScanScheduler>(scheduler);
    phase->reservations =
        std::make_unique<pattern::ResourceReservations>(reservations);
    phase->clocks = std::make_unique<pattern::SystemClocks>(clocks);
  }
  return result;
}
std::string GenerateMerged(const pattern::Netlist& netlist,
                           const std::vector<pattern::Operation>& operations,
                           bool modeled_readback = false, bool combine = true,
                           const pattern::ActiveTckTiming& active_tck = {},
                           ResetOutput* reset_output = nullptr) {
  if (std::any_of(operations.begin(), operations.end(),
                  [](const auto& op) { return op.command == "iMerge"; }) &&
      pattern::ExpandOpaqueChild(netlist)) {
    combine = false;
  }
  const bool raw =
      std::any_of(operations.begin(), operations.end(),
                  [](const auto& op) { return op.command == "iScan"; });
  const bool modeled =
      std::any_of(netlist.nodes.begin(), netlist.nodes.end(),
                  [](const auto& node) { return node.kind == "ScanRegister"; });
  if (raw && modeled) {
    const std::set<std::string> allowed = {
        "iScan",  "iApply",     "iReset", "iRunLoop",      "iNote",
        "iRead",  "iWrite",     "iTake",  "iRelease",      "iState",
        "iMerge", "iGetStatus", "iClock", "iClockOverride"};
    for (const auto& op : operations) {
      if (!allowed.count(op.command)) {
        throw std::runtime_error(
            op.origin +
            (pattern::ExpandOpaqueChild(netlist)
                 ? ": unsupported opaque child operation: "
                 : ": unsupported operation with modeled raw scans: ") +
            op.command);
      }
    }
  }
  const auto generate = [&](const auto& ordered) {
    return Generate(netlist, ordered, nullptr, nullptr, nullptr, nullptr,
                    nullptr, true, nullptr, nullptr, false, nullptr,
                    modeled_readback, false, nullptr, nullptr, active_tck,
                    reset_output);
  };
  // Inspect raw operations before merging can erase unsupported interactions.
  if (const auto opaque = GenerateOpaque(netlist, operations)) return *opaque;
  if (std::none_of(operations.begin(), operations.end(),
                   [](const auto& op) { return op.command == "iMerge"; })) {
    return generate(operations);
  }
  try {
    return generate(pattern::MergeOperations(netlist, operations, combine));
  } catch (const std::runtime_error&) {
    if (!combine) throw;
    // A joint goal may be unreachable even when separate calls are valid.
    // Generate owns a fresh scheduler, so failed trials cannot leak state.
    return generate(pattern::MergeOperations(netlist, operations, false));
  }
}
// One replay for the whole candidate, regardless of the number of holds.
// Re-expand with omissions disabled and compare every ordered scan and read.
void CompactResetLoads(const pattern::Design& design,
                       const pattern::Netlist& netlist,
                       const ResetOutput& resets, std::string& pdl) {
  if (resets.holds.empty()) return;
  std::string candidate;
  size_t offset = 0;
  for (const auto& [begin, end] : resets.holds) {
    candidate.append(pdl, offset, begin - offset);
    offset = end;
  }
  candidate.append(pdl, offset);
  try {
    auto input = candidate;
    FinishPattern(input, netlist.top_module, false, netlist.strict_ieee);
    pattern::Runtime replay(design, netlist);
    replay.Execute("reset load replay", input,
                   pattern::SourceCheck::kStandalone);
    if (netlist.strict_ieee) {
      replay.Execute("reset load replay entry", "iCall generated_pattern\n");
    }
    replay.Finish();
    ResetOutput check(resets.files);
    if (GenerateMerged(netlist, replay.operations(), false, true, {}, &check) ==
            pdl &&
        check.holds == resets.holds) {
      pdl = std::move(candidate);
    }
  } catch (const std::runtime_error&) {
    // The original schedule remains valid when a hold cannot be inferred.
  }
}

// Reuse the generator's state machine at explicit lifecycle boundaries. Each
// checkpoint advances only over operations added since the preceding boundary.
void AdvancePhase(const pattern::Netlist& netlist,
                  const pattern::Runtime& runtime, bool physical, bool modeled,
                  PhaseCheckpoint& phase, pattern::TapStil* stil,
                  const pattern::ActiveTckTiming& active_tck) {
  const auto& all = runtime.operations();
  if (phase.scheduler && phase.cursor == all.size()) return;
  std::vector<pattern::Operation> next(all.begin() + phase.cursor, all.end());
  if (std::any_of(next.begin(), next.end(),
                  [](const auto& op) { return op.command == "iMerge"; })) {
    next = pattern::MergeOperations(netlist, next, false);
  }
  Generate(netlist, next, nullptr, nullptr, nullptr, phase.scheduler.get(),
           phase.reservations.get(), false, phase.clocks.get(), nullptr,
           physical, nullptr, modeled, false, &phase, stil, active_tck);
  phase.cursor = all.size();
}

using RoutingValues = std::map<size_t, std::string>;
RoutingValues TakeRoutingSnapshot(const pattern::Netlist& netlist,
                                  const pattern::ScanScheduler& state,
                                  bool interfaces) {
  auto values = state.RoutingBits(interfaces);
  for (auto& [id, mask] : values) {
    const auto value = state.Value(netlist.nodes.at(id).name);
    for (size_t i = 0; i < mask.size(); ++i) {
      mask[i] = mask[i] == '1' ? value[i] : 'x';
    }
  }
  return values;
}

std::string RestoreRouting(const pattern::Netlist& netlist,
                           const RoutingValues& targets,
                           const PhaseCheckpoint& phase,
                           const std::string& mode, bool end, bool physical) {
  const auto& held = phase.reservations->Values();
  const auto unwritten = phase.reservations->UnwrittenBits();
  std::set<size_t> instructions;
  for (const auto& [name, tap] : netlist.taps) {
    instructions.insert(tap.instruction_register);
  }
  std::map<std::optional<size_t>, std::string> data, ir;
  for (const auto& [id, wanted] : targets) {
    const auto& node = netlist.nodes.at(id);
    const auto now = phase.scheduler->Value(node.name);
    std::string bits = now;
    for (size_t i = 0; i < bits.size(); ++i) {
      const auto delta = static_cast<int64_t>(i);
      const auto index = node.left + (node.left <= node.right ? delta : -delta);
      const bool explicit_write = phase.written.count({id, index});
      const bool taken = (held.count(id) && held.at(id)[i] != 'x') ||
                         (unwritten.count(id) && unwritten.at(id)[i] == '1');
      // A setup take still constrains the end iCall. In reset_all cleanup,
      // the end procedure retains configuration it has itself taken and set.
      const bool protect = mode == "reset_all"
                               ? taken && (!end || explicit_write)
                               : taken || explicit_write;
      if (!protect && wanted[i] != 'x') bits[i] = wanted[i];
    }
    if (bits == now) continue;
    // Exact physical replay needs a separate apply on each TAP.
    const auto owner = physical ? phase.scheduler->TapOwner(id) : std::nullopt;
    auto& out = (instructions.count(id) ? ir : data)[owner];
    WriteSlices(out, node, bits, [&](size_t i) { return bits[i] != now[i]; });
  }
  std::string cleanup;
  for (const auto* groups : {&data, &ir}) {
    for (const auto& group : *groups) cleanup += group.second + "iApply\n";
  }
  return cleanup;
}

void ExecuteInput(const Options& options, const pattern::Netlist& netlist,
                  pattern::Runtime& runtime, std::vector<std::string>& sources,
                  pattern::TapStil* stil) {
  const auto execute = [&](const std::string& origin, const std::string& text,
                           pattern::SourceCheck check =
                               pattern::SourceCheck::kFragment) {
    runtime.Execute(origin, text, check);
    if (!options.local_reset.empty()) sources.push_back(text);
  };
  const auto at_root = [&](const std::string& origin, std::string text) {
    const auto prefix = runtime.TopPrefix();
    if (!prefix.empty()) {
      text = Command({"iPrefix", "-"}) + text + Command({"iPrefix", prefix});
    }
    execute(origin, text);
  };
  auto check = pattern::SourceCheck::kFragment;
  std::vector<std::string> inputs;
  if (options.strict_ieee && options.pdl.size() == 1) {
    check = pattern::SourceCheck::kStandalone;
  } else if (options.strict_ieee && !options.pdl.empty()) {
    for (const auto& path : options.pdl) inputs.push_back(Read(path));
    if (pattern::ValidateVersionedStream(options.pdl, inputs)) {
      check = pattern::SourceCheck::kValidated;
    } else {
      check = pattern::SourceCheck::kStrictFragment;
    }
  }
  size_t file = 0;
  const auto files_until = [&](size_t limit) {
    while (file < limit) {
      const auto& path = options.pdl[file];
      const auto text = inputs.empty() ? Read(path) : std::move(inputs[file]);
      execute(path, text, check);
      if (options.pdl.size() == 1 && options.sets.empty() &&
          options.setup.empty() && options.end.empty() &&
          StandalonePattern(text, netlist.top_module)) {
        runtime.Execute(path + " entry", "iCall generated_pattern\n");
      }
      ++file;
    }
  };
  PhaseCheckpoint phase;
  const auto advance = [&] {
    AdvancePhase(netlist, runtime, options.physical, options.model_readback,
                 phase, stil, options.active_tck);
  };
  std::optional<RoutingValues> reset, initial;
  const auto begin = [&](const std::string& mode, bool named) {
    if (mode.empty() || mode == "keep") return;
    advance();
    phase.written.clear();
    if (mode == "initial") {
      initial = TakeRoutingSnapshot(netlist, *phase.scheduler, false);
    } else if (!reset) {
      // Capture the bound IR reset code through the existing controller.
      pattern::ScanScheduler defaults(netlist);
      defaults.Reset(false);
      reset = TakeRoutingSnapshot(netlist, defaults, !named);
      auto masks = defaults.RoutingBits(!named);
      for (auto& [id, bits] : *reset) {
        const auto& node = netlist.nodes.at(id);
        const auto declared = node.constants.find("ResetValue");
        if (declared == node.constants.end()) continue;
        for (size_t i = 0; i < bits.size(); ++i) {
          if (masks.at(id)[i] == '1') bits[i] = declared->second.data[i];
        }
      }
    }
  };
  const auto close = [&](const std::string& origin, const std::string& mode,
                         bool end) {
    if (runtime.HasPending()) execute(origin, "iApply\n");
    runtime.CheckBoundary();
    if (mode.empty() || mode == "keep") return;
    advance();
    const auto cleanup =
        RestoreRouting(netlist, mode == "initial" ? *initial : *reset, phase,
                       mode, end, options.physical);
    if (!cleanup.empty()) at_root(origin, cleanup);
  };
  for (size_t i = 0; i < options.sets.size(); ++i) {
    const auto& set = options.sets[i];
    files_until(set.first_file);
    const std::string origin = "pattern set " + set.name;
    runtime.CheckBoundary();
    execute(origin, Command({"iNote", "-comment", origin}) +
                        (set.reset ? "iReset\n" : ""));
    begin(set.end_state, true);
    files_until(i + 1 < options.sets.size() ? options.sets[i + 1].first_file
                                            : options.pdl.size());
    close(origin, set.end_state, false);
  }
  files_until(options.pdl.size());
  if (options.setup.empty() && options.end.empty()) return;
  runtime.CheckBoundary();
  execute("scan test setup", "iReset\n");
  const auto procedure = [&](const std::vector<std::string>& call,
                             const std::string& mode, bool end) {
    if (call.empty()) return;
    const std::string origin = end ? "test end iCall" : "test setup iCall";
    begin(mode, false);
    at_root(origin, Command(call));
    close(origin, mode, end);
  };
  procedure(options.setup,
            options.setup_state.empty() ? "reset" : options.setup_state, false);
  procedure(options.end,
            options.end_state.empty() ? "reset_all" : options.end_state, true);
}

struct ArtifactPaths {
  std::vector<std::string> inputs, outputs;
  void Check() const;
};
void ArtifactPaths::Check() const {
  const auto destination = [](const std::filesystem::path& path) {
    return std::filesystem::weakly_canonical(std::filesystem::absolute(path));
  };
  std::vector<std::filesystem::path> previous;
  for (const auto& input : inputs) previous.push_back(destination(input));
  for (const auto& output : outputs) {
    if (output.empty()) continue;
    const auto canonical = destination(output);
    for (const auto& path : previous) {
      std::error_code error;
      if (canonical == path ||
          std::filesystem::equivalent(canonical, path, error)) {
        throw std::runtime_error("output aliases another input/output: " +
                                 output);
      }
    }
    previous.push_back(canonical);
  }
}
const std::string kResetHeading = "Local reset reassertion report\n";
bool IsResetReport(const std::string& path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return false;
  std::ifstream prior(path);
  std::string marker(kResetHeading.size(), '\0');
  return prior.read(marker.data(), marker.size()) && marker == kResetHeading;
}
void WriteLog(const ArtifactPaths& paths, const std::string& path,
              const std::string& text) {
  const auto parent = std::filesystem::path(path).parent_path();
  if (!parent.empty()) std::filesystem::create_directories(parent);
  paths.Check();
  std::string error;
  if (!toolsets::WriteTextFile(path, text, &error)) {
    throw std::runtime_error(error);
  }
}
using Artifacts = std::vector<std::pair<std::string, std::string>>;
int Publish(const ArtifactPaths& paths, Artifacts& artifacts,
            const std::string& output, const std::string& log_path,
            const std::string& messages) {
  const auto success_messages = messages + "info: generated " + output + "\n";
  if (!log_path.empty()) artifacts.emplace_back(log_path, success_messages);
  for (const auto& [path, data] : artifacts) {
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent);
  }
  // Creating a parent can make a dangling symlink point to an input.
  paths.Check();
  std::vector<std::unique_ptr<toolsets::StagedTextFile>> staged;
  for (const auto& [path, data] : artifacts) {
    auto file = std::make_unique<toolsets::StagedTextFile>();
    std::string error;
    if (!file->Prepare(path, data, &error)) throw std::runtime_error(error);
    staged.push_back(std::move(file));
  }
  for (const auto& file : staged) {
    std::string error;
    if (!file->Publish(&error)) {
      throw std::runtime_error(error +
                               "; earlier artifact renames may have completed");
    }
  }
  std::cout << success_messages;
  return std::cout ? 0 : 2;
}
void AddResetReport(const Options& options, const std::string& output,
                    std::string& reassertions, ArtifactPaths& paths,
                    Artifacts& artifacts, std::string& messages,
                    std::string& log_path) {
  const auto report =
      std::filesystem::path(output).replace_extension(".rpt").string();
  std::error_code ec;
  const auto status = std::filesystem::symlink_status(report, ec);
  const bool existing =
      std::filesystem::is_regular_file(status) && IsResetReport(report);
  if (!reassertions.empty() || existing) {
    log_path.clear();
    paths.outputs.push_back(report);
    paths.Check();
    log_path = options.log;
    if (status.type() != std::filesystem::file_type::not_found && !existing) {
      throw std::runtime_error("unrelated file at reset report path: " +
                               report);
    }
    if (reassertions.empty()) {
      reassertions = "No local reset reassertions.\n";
    } else {
      messages += "info: local reset reassertions reported in " + report + "\n";
    }
    artifacts.emplace_back(report, kResetHeading + reassertions);
  }
}

// Only a single static program or a literal invocation of a vendor export.
// Preserve the normal runtime for Tcl, entry selection and partial operations.
bool TrySegments(const Options& options, const pattern::Design& design,
                 const std::string& top, Artifacts& artifacts) {
  if (options.strict_ieee || options.debug || options.model_readback ||
      options.physical || options.active_tck.period || !options.stil.empty() ||
      !options.local_reset_commands.empty() || !options.sets.empty() ||
      !options.setup.empty() || !options.end.empty() ||
      !options.skip_child_blocks.empty() || options.icl.size() != 1 ||
      options.bsdl.size() != 1 || options.pdl.size() > 2) {
    return false;
  }
  const auto tree = pattern::CompactSegmentTree(design, top);
  if (!tree) return false;
  std::string entry;
  if (options.pdl.size() == 2) {
    if (!options.local_reset.empty()) return false;
    const pdl::Document call(Read(options.pdl.back()));
    if (!call.ok() || call.commands().size() != 1) return false;
    const auto& words = call.commands().front().words;
    if (words.size() != 2 || !words[0].literal || words[0].value != "iCall" ||
        !words[1].literal || words[1].value.empty() ||
        call.source() != "iCall " + words[1].value + "\n") {
      return false;
    }
    entry = words[1].value;
  }
  if (!options.pdl.empty()) {
    auto scheduled =
        pattern::ScheduleSegments(*tree, top, Read(options.pdl.front()), entry);
    if (!scheduled ||
        (!options.local_reset.empty() && scheduled->released.empty())) {
      return false;
    }
    if (!options.local_reset.empty()) {
      artifacts.emplace_back(options.local_reset,
                             std::move(scheduled->released));
    }
    artifacts.emplace_back(
        options.output.empty() ? "out/" + top + ".pdl" : options.output,
        std::move(scheduled->pattern));
  }
  if (!options.local_reset_structure.empty()) {
    artifacts.emplace_back(options.local_reset_structure,
                           pattern::SegmentResetStructure(*tree));
  }
  return true;
}
}  // namespace
int main(int argc, char** argv) {
  if (argc == 2 &&
      (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
    std::cout
        << "icl-pattern-generation " << ICL_FORMAT_VERSION
        << "\n"
           "Usage: icl-pattern-generation --icl FILE... --pdl FILE... "
           "[options]\n"
           "       icl-pattern-generation --icl FILE... "
           "--local_reset_structure PATH [options]\n"
           "  --pattern_set NAME [--no_initial_ireset] [--network_end_state "
           "keep|initial|reset]\n"
           "                       Group following --pdl files until the next "
           "set or end of input\n"
           "  --test_setup_icall PROC [ARG...] --test_end_icall PROC [ARG...]\n"
           "                       Run registered scan setup/end procedures "
           "after loading PDL\n"
           "  --test_setup_network_end_state MODE | "
           "--test_end_network_end_state MODE\n"
           "                       keep, reset, or reset_all (defaults: reset, "
           "reset_all)\n"
           "  --skip_child_blocks FILE...  Skip Tessent child sections in "
           "these --icl files\n"
           "  --skip_child_block FILE...  Alias for --skip_child_blocks\n"
           "  --skip FILE...       Alias for --skip_child_blocks\n"
           "  --bsdl ENTITY FILE   Load a TAP BSDL model (repeatable)\n"
           "  --top_module NAME    Select the elaborated top (default: unique "
           "root)\n"
           "  --output PATH        Output PDL (default: out/<top>.pdl)\n"
           "  --physical_pdl       Replay binary scan loads as one exact TAP "
           "CSU\n"
           "                       per iApply; use again when replaying "
           "output\n"
           "  --strict-ieee        Check IEEE ICL bindings, scan constraints "
           "and\n"
           "                       versioned PDL streams across files. Emit a\n"
           "                       level-0 generated_pattern procedure.\n"
           "  --model_readback     Model register/PIO readback (no live "
           "device)\n"
           "                       Includes raw interface/chain history; "
           "opaque data is x.\n"
           "                       In physical mode, count observed comparison "
           "failures.\n"
           "  --debug              Also write debug/<top>.icl beside output\n"
           "  --stil PATH          Export validated TAP vectors\n"
           "  --stil_timing PERIOD RISE FALL STROBE\n"
           "                       Set STIL vector timing in whole ns\n"
           "  --stil_clock_timing TCK PERIOD RISE FALL STROBE\n"
           "                       Set a STIL timeplate for one root TCK\n"
           "  --active_tck_period NS\n"
           "                       Pulse bound TAP clocks or one standalone "
           "client TCK\n"
           "                       at this period during elapsed waits\n"
           "                       Per-clock timeplates also apply to active "
           "waits during PDL replay\n"
           "  --log PATH           Copy diagnostics to a file\n"
           "  --local_reset_structure PATH\n"
           "                       Write JSON mapping instances to local reset "
           "iWrite targets\n"
           "                       (can run without --pdl)\n"
           "  --local_reset_commands PATH\n"
           "                       Write only local reset releases, keeping "
           "the first of each write\n"
           "  --only_release_local_reset PATH\n"
           "                       Insert only required local reset releases "
           "at caller sites\n"
           "  Local reset reassertions are reported beside the output "
           "as <stem>.rpt.\n"
           "Current logical scheduling: standalone client chains, TAP scans,\n"
           "mixed IR/DR groups across distinct TAPs, mixed data access,\n"
           "logic/one-hot paths and local resets.\n"
           "Multiple TAPs support independent lanes and qualified serial board "
           "connections.\n"
           "Mixed IR/DR groups require distinct TMS pins.\n"
           "Simultaneous clients require SelectPort, disjoint lanes and shared "
           "phase/TCK pins.\n"
           "iApply -together requires a shared update cycle for queued "
           "writes.\n"
           "Nonzero TAP waits and TAP scans require explicit iReset.\n"
           "Standalone TCK waits with opaque children require iReset and a "
           "bound TCK.\n"
           "Fully modeled standalone TCK waits need no reset.\n"
           "iClock and -sck support\n"
           "relative clock-only routes, differential partners, Period "
           "oscillators and versioned iClockOverride, including -period.\n"
           "Period-connected paths retain logical clock statements; mixed\n"
           "source overrides expand native ICL defaults when representable.\n"
           "Independent clock paths may use root-relative lowering.\n"
           "Clock-low waits support clock-independent data and TAPs that\n"
           "share one TCK and preserve all scan state in Run-Test/Idle.\n"
           "Active standalone waits require one root client "
           "TCK.\n"
           "Standalone TCK waits replay independently gated local edges.\n"
           "Independent register and data/control-port iMerge calls can "
           "combine\n"
           "ordered applies, including reads, slices, aliases and masks.\n";
    return 0;
  }
  if (argc == 2 && std::string(argv[1]) == "--version") {
    std::cout << "icl-pattern-generation " << ICL_FORMAT_VERSION << "\n";
    return 0;
  }
  std::string log_path, messages;
  ArtifactPaths paths;
  try {
    auto options = Parse(argc, argv);
    auto& inputs = paths.inputs;
    inputs = options.icl;
    inputs.insert(inputs.end(), options.pdl.begin(), options.pdl.end());
    for (const auto& [entity, path] : options.bsdl) inputs.push_back(path);
    paths.outputs = {options.output,
                     options.log,
                     options.local_reset,
                     options.local_reset_commands,
                     options.local_reset_structure,
                     options.stil};
    paths.Check();
    // A failed parse or execution can write the log before the main output
    // name is known. Protect reports from earlier runs, including aliases.
    if (!options.log.empty() && IsResetReport(options.log)) {
      throw std::runtime_error("log aliases a local reset report: " +
                               options.log);
    }
    // Log output becomes writable only after alias validation.
    log_path = options.log;
    pattern::Design design;
    design.strict_ieee = options.strict_ieee;
    for (const auto& path : options.icl) {
      design.AddIcl(path, Read(path),
                    options.skip_child_blocks.count(path) != 0);
    }
    for (const auto& [entity, path] : options.bsdl) {
      design.AddBsdl(path, Read(path), entity);
    }
    const std::string top = design.SelectTop(options.top).name();
    const auto output = options.output.empty() && !options.pdl.empty()
                            ? "out/" + top + ".pdl"
                            : options.output;
    const auto debug = options.debug
                           ? (std::filesystem::path(output).parent_path() /
                              "debug" / (top + ".icl"))
                                 .string()
                           : "";
    log_path.clear();
    paths.outputs = {output,
                     debug,
                     options.log,
                     options.local_reset,
                     options.local_reset_commands,
                     options.local_reset_structure,
                     options.stil};
    paths.Check();
    log_path = options.log;
    Artifacts artifacts;
    if (TrySegments(options, design, top, artifacts)) {
      for (const auto& warning : design.warnings()) messages += warning + "\n";
      std::string reassertions;
      if (!output.empty()) {
        AddResetReport(options, output, reassertions, paths, artifacts,
                       messages, log_path);
      }
      return Publish(paths, artifacts,
                     output.empty() ? options.local_reset_structure : output,
                     log_path, messages);
    }
    const auto network = pattern::ElaborateTapNetwork(design, "::" + top);
    if (options.strict_ieee) {
      pattern::CheckIeeeBindings(network.netlist);
      pattern::CheckIeeeAddressBindings(network.netlist);
      pattern::CheckIndependentSelections(network.netlist);
    }
    if (!options.local_reset_structure.empty()) {
      icl::Json::Members entries;
      for (const auto& [instance, target] :
           pattern::LocalResetStructure(network.netlist)) {
        pattern::ValidatePdlAccessTarget(
            network.netlist, pattern::ResolvePdlTarget(network.netlist, target),
            false);
        entries.emplace_back(instance, icl::Json::String(target));
      }
      artifacts.emplace_back(
          options.local_reset_structure,
          icl::Json::Object(std::move(entries)).Serialize() + "\n");
      if (options.pdl.empty()) {
        for (const auto& warning : design.warnings()) {
          messages += warning + "\n";
        }
        return Publish(paths, artifacts, options.local_reset_structure,
                       log_path, messages);
      }
    }
    BindActiveTckTiming(options, network.netlist);
    std::optional<pattern::TapStil> stil;
    if (!options.stil.empty()) {
      stil.emplace(network.netlist, *options.stil_timing,
                   options.stil_clock_timing);
    }
    if (options.model_readback) {
      messages += std::string(pattern::kModeledReadbackNote) + "\n";
    }
    if (!options.local_reset.empty()) ValidateResetSources(network.netlist);
    bool merge_readback_requested = false;
    size_t observed_cursor = 0;
    pattern::Runtime::Readback readback;
    pattern::Runtime::StatusReadback status_readback;
    pattern::Runtime::HistoryReadback history_readback;
    if (options.model_readback) {
      readback = [provider = pattern::MakeModeledReadback(
                      network.netlist, options.physical, &status_readback,
                      &history_readback, options.active_tck),
                  &merge_readback_requested,
                  &observed_cursor](const auto& operations, bool clear_status) {
        while (!merge_readback_requested &&
               observed_cursor < operations.size()) {
          merge_readback_requested =
              operations[observed_cursor++].command == "iMerge";
        }
        return provider(operations, clear_status);
      };
    }
    pattern::Runtime runtime(
        design, network.netlist, !options.local_reset.empty(), readback,
        status_readback, history_readback, options.active_tck.period);
    // Only finalize Tcl after Runtime has initialized it. At exit, the
    // thread-local parser and automatic solver contexts have been destroyed.
    std::atexit([] {
      Tcl_Finalize();
      Z3_finalize_memory();
    });
    std::vector<std::string> sources;
    std::string local_reset;
    // Collect only the original execution, including messages before an abort.
    const auto diagnostics = [&] {
      for (const auto& warning : design.warnings()) messages += warning + "\n";
      for (const auto& warning : runtime.warnings()) messages += warning + "\n";
    };
    try {
      ExecuteInput(options, network.netlist, runtime, sources,
                   stil ? &*stil : nullptr);
      runtime.Finish();
    } catch (...) {
      diagnostics();
      throw;
    }
    diagnostics();
    if (runtime.CallbacksExecuted()) {
      if (options.model_readback &&
          std::any_of(runtime.operations().begin(), runtime.operations().end(),
                      [](const auto& operation) {
                        return operation.callback_prerequisite;
                      })) {
        if (!pattern::CanUsePrimaryCallbackReadback(network.netlist)) {
          throw std::runtime_error(
              "modeled readback excludes callback histories");
        }
        if (!options.physical) status_readback(runtime.operations());
      }
      if (options.physical) {
        throw std::runtime_error("physical PDL callbacks are unsupported");
      }
    }
    auto modeled_operations = std::vector<pattern::Operation>{};
    const auto* output_operations = &runtime.operations();
    const auto is_model_note = [](const auto& operation) {
      return operation.command == "iNote" && operation.arguments.size() == 1 &&
             operation.arguments[0] == pattern::kModeledReadbackNote;
    };
    if (options.model_readback &&
        std::any_of(runtime.operations().begin(), runtime.operations().end(),
                    is_model_note)) {
      modeled_operations = runtime.operations();
      modeled_operations.erase(
          std::remove_if(modeled_operations.begin(), modeled_operations.end(),
                         is_model_note),
          modeled_operations.end());
      output_operations = &modeled_operations;
    }
    // Boundary snapshots and the final pattern must use the same merge order.
    const bool ordered_phases =
        (!options.setup.empty() && options.setup_state != "keep") ||
        (!options.end.empty() && options.end_state != "keep") ||
        std::any_of(options.sets.begin(), options.sets.end(),
                    [](const auto& set) {
                      return !set.end_state.empty() && set.end_state != "keep";
                    });
    ResetOutput resets(options.pdl);
    if (!options.local_reset_commands.empty()) resets.commands.emplace();
    auto pdl = [&] {
      if (stil) {
        const auto export_stil = [&](const auto& operations) {
          return Generate(network.netlist, operations, nullptr, nullptr,
                          nullptr, nullptr, nullptr, true, nullptr, nullptr,
                          options.physical, nullptr, false, false, nullptr,
                          &*stil, options.active_tck, &resets);
        };
        if ((!options.sets.empty() || !options.setup.empty() ||
             !options.end.empty()) &&
            std::any_of(
                output_operations->begin(), output_operations->end(),
                [](const auto& op) { return op.command == "iMerge"; })) {
          return export_stil(pattern::MergeOperations(
              network.netlist, *output_operations, false));
        }
        return export_stil(*output_operations);
      }
      if (options.physical) {
        return Generate(network.netlist, *output_operations, nullptr, nullptr,
                        nullptr, nullptr, nullptr, true, nullptr, nullptr, true,
                        nullptr, options.model_readback, false, nullptr,
                        nullptr, options.active_tck, &resets);
      }
      return GenerateMerged(network.netlist, *output_operations,
                            options.model_readback,
                            !merge_readback_requested && !ordered_phases,
                            options.active_tck, &resets);
    }();
    if (!options.local_reset.empty()) {
      const auto verify_source =
          [&](const std::string& source,
              const std::vector<pattern::Operation>& expected,
              const std::string& completion) {
            pattern::Runtime::StatusReadback verified_status;
            pattern::Runtime::HistoryReadback verified_history;
            const auto verified_readback =
                options.model_readback
                    ? pattern::MakeModeledReadback(
                          network.netlist, options.physical, &verified_status,
                          &verified_history, options.active_tck)
                    : pattern::Runtime::Readback{};
            pattern::Runtime verified(
                design, network.netlist, false, verified_readback,
                verified_status, verified_history, options.active_tck.period);
            verified.Execute(options.local_reset, source);
            if (StandalonePattern(source, network.netlist.top_module)) {
              verified.Execute(options.local_reset + " entry",
                               "iCall generated_pattern\n");
            }
            if (verified.Level() != runtime.Level()) {
              throw std::runtime_error(
                  "local-reset insertion changes final PDL level");
            }
            if (!completion.empty()) {
              verified.Execute(options.local_reset + " completion", completion);
            }
            verified.Finish();
            const auto& actual = verified.operations();
            if (actual.size() != expected.size() ||
                !std::equal(actual.begin(), actual.end(), expected.begin(),
                            [](const auto& a, const auto& b) {
                              return a.command == b.command &&
                                     a.arguments == b.arguments;
                            })) {
              throw std::runtime_error(
                  "local-reset insertion changes source execution order or "
                  "targets");
            }
            ResetEdits strict;
            Generate(network.netlist, actual, nullptr, &strict, nullptr,
                     nullptr, nullptr, true, nullptr, nullptr, false, nullptr,
                     options.model_readback, false, nullptr, nullptr,
                     options.active_tck);
          };
      const auto rewrite = [&](bool whole_commands, bool after_arguments,
                               bool dispatch_arguments = false,
                               bool dispatch_occurrences = false) {
        std::string rewritten_source;
        ResetEdits edits;
        ResetVariants variants;
        ResetOccurrences occurrences;
        std::vector<pattern::Operation> expected;
        const auto actions = runtime.SourceActions(whole_commands);
        Generate(network.netlist, runtime.operations(), &actions, &edits,
                 &expected, nullptr, nullptr, true, nullptr,
                 dispatch_arguments ? &variants : nullptr, false,
                 dispatch_occurrences ? &occurrences : nullptr,
                 options.model_readback, false, nullptr, nullptr,
                 options.active_tck);
        const auto state = dispatch_occurrences
                               ? InvocationEdits(sources, actions, occurrences,
                                                 runtime.Level(), &edits)
                               : InvocationState{};
        rewritten_source = state.setup;
        for (const auto& [site, alternatives] : variants) {
          std::vector<std::string> branches;
          bool needed = false;
          for (const auto& [arguments, preamble] : alternatives) {
            auto key = Command(arguments);
            key.pop_back();
            branches.push_back(std::move(key));
            branches.push_back(preamble);
            needed = needed || !preamble.empty();
          }
          if (!needed) continue;
          branches.insert(
              branches.end(),
              {"default", "error {unrecognized local-reset caller arguments}"});
          edits[site] =
              "switch -exact -- [lrange $args 1 end] " + Command(branches);
        }
        if (after_arguments) {
          for (auto& [key, text] : edits) {
            if (text.empty()) continue;
            // Evaluate original words once before releases, in caller scope.
            text =
                Command({"apply", Command({"args", text + "uplevel 1 $args"})});
            text.back() = ' ';
          }
          for (const auto& action : actions) {
            const auto edit = edits.find({action.source, action.offset});
            if (edit == edits.end() || edit->second.empty()) continue;
            for (const auto position : action.vector_brackets) {
              edits.emplace(std::make_pair(action.source, position), "\\");
            }
          }
        }
        for (size_t source = 0; source < sources.size(); ++source) {
          size_t offset = 0;
          for (auto it = edits.lower_bound({source, 0});
               it != edits.end() && it->first.first == source; ++it) {
            const size_t position = it->first.second;
            if (position < offset || position > sources[source].size()) {
              throw std::runtime_error("invalid local-reset source range");
            }
            rewritten_source.append(sources[source], offset, position - offset);
            rewritten_source += it->second;
            offset = position;
          }
          rewritten_source.append(sources[source], offset, std::string::npos);
          // Separate file evaluation boundaries, including a continued EOF
          // comment.
          if (source + 1 < sources.size()) rewritten_source += "\n\n";
        }
        rewritten_source += state.cleanup;
        verify_source(rewritten_source, expected, state.verify);
        if (runtime.CallbacksExecuted()) {
          if (options.model_readback) {
            expected.erase(
                std::remove_if(expected.begin(), expected.end(), is_model_note),
                expected.end());
          }
          // Callback expansion replaces the schedule. Recompute its load
          // offsets while keeping provenance from the original PDL.
          ResetOutput expanded(options.pdl);
          pdl =
              GenerateMerged(network.netlist, expected, options.model_readback,
                             !merge_readback_requested && !ordered_phases,
                             options.active_tck, &expanded);
          resets.holds = std::move(expanded.holds);
        }
        return rewritten_source;
      };
      try {
        for (size_t source = 0; source < sources.size(); ++source) {
          if (source) local_reset += "\n\n";
          local_reset += sources[source];
        }
        verify_source(local_reset, runtime.operations(), "");
      } catch (const std::runtime_error&) {
        try {
          local_reset = rewrite(true, false);
        } catch (const std::runtime_error&) {
          // Internal loop resets can require the original literal-site repair.
          try {
            local_reset = rewrite(false, false);
          } catch (const std::runtime_error&) {
            try {
              local_reset = rewrite(false, true);
            } catch (const std::runtime_error&) {
              try {
                local_reset = rewrite(false, true, true);
              } catch (const std::runtime_error&) {
                local_reset = rewrite(false, true, false, true);
              }
            }
          }
        }
      }
    }

    // TAP exports retain their full, externally replayable scan loads.
    if (network.netlist.taps.empty() && !options.physical && !stil &&
        !options.model_readback && !options.active_tck.period) {
      CompactResetLoads(design, network.netlist, resets, pdl);
    }
    FinishPattern(pdl, network.netlist.top_module, options.model_readback,
                  options.strict_ieee);

    // All parsing, execution, scheduling and replay finish before publication.
    if (!debug.empty()) {
      artifacts.emplace_back(debug, pattern::SerializeIcl(network.netlist));
    }
    if (!options.local_reset.empty()) {
      artifacts.emplace_back(options.local_reset, local_reset);
    }
    if (resets.commands) {
      artifacts.emplace_back(options.local_reset_commands,
                             std::move(*resets.commands));
    }
    AddResetReport(options, output, resets.report, paths, artifacts, messages,
                   log_path);
    if (stil) artifacts.emplace_back(options.stil, stil->Finish());
    artifacts.emplace_back(output, pdl);
    return Publish(paths, artifacts, output, log_path, messages);
  } catch (const std::exception& error) {
    messages += std::string("error: ") + error.what() + "\n";
    if (!log_path.empty()) {
      try {
        WriteLog(paths, log_path, messages);
      } catch (const std::exception& log_error) {
        if (std::string(log_error.what()) != error.what()) {
          messages += std::string("error: ") + log_error.what() + "\n";
        }
      }
    }
    std::cout << messages;
    return 2;
  }
}
