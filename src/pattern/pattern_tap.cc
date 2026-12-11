// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_tap.h"

#include <algorithm>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace pattern {
bool TapController::SameState(const TapController& other) const {
  return std::tie(states_, trst_, tdo_enabled_, ir_select_,
                  registered_capture_dr_, registered_shift_dr_,
                  registered_tdo_enable_) ==
         std::tie(other.states_, other.trst_, other.tdo_enabled_,
                  other.ir_select_, other.registered_capture_dr_,
                  other.registered_shift_dr_, other.registered_tdo_enable_);
}

bool TapInstructionRegister::SameState(
    const TapInstructionRegister& other) const {
  return controller_.SameState(other.controller_) &&
         std::tie(capture_, shift_bits_, reset_codes_, codes_, shift_head_,
                  shift_valid_, has_trst_) ==
             std::tie(other.capture_, other.shift_bits_, other.reset_codes_,
                      other.codes_, other.shift_head_, other.shift_valid_,
                      other.has_trst_);
}

namespace {
void ValidateTapInput(char value) {
  if (value != '0' && value != '1' && value != 'x') {
    throw std::invalid_argument("TAP input must be 0, 1 or x");
  }
}

char StateActive(uint16_t states, uint16_t mask) {
  if (!(states & mask)) return '0';
  return (states & mask) == states ? '1' : 'x';
}

char ClockAction(uint16_t states, TapState state, char trst) {
  const char active = StateActive(states, TapStateBit(state));
  if (trst == '0' || active == '0') return '0';
  return trst == 'x' ? 'x' : active;
}

constexpr size_t kMaxModelBytes = 16 * 1024 * 1024;
constexpr size_t kMaxActiveBits = 1024 * 1024;
constexpr size_t kMaxInstructionAlternatives = 65536;

void AddInstructionCode(std::set<std::string>* codes, size_t* bits,
                        const std::string& code, const std::string& origin) {
  if (codes->size() == 1 &&
      codes->begin()->find_first_not_of('x') == std::string::npos) {
    return;
  }
  if (codes->count(code)) return;
  // A wholly unknown value already includes every other possible encoding.
  if (code.find_first_not_of('x') == std::string::npos) {
    codes->clear();
    *bits = 0;
  }
  if (codes->size() >= kMaxInstructionAlternatives ||
      code.size() > kMaxActiveBits - *bits) {
    throw std::runtime_error(origin + ": instruction state limit exceeded");
  }
  codes->insert(code);
  *bits += code.size();
}

struct SignalRange {
  bool indexed = false;
  int64_t left = 0, right = 0;
};
struct Signal : SignalRange {
  std::vector<std::vector<size_t>> instructions;
};
bool Identifier(const std::string& name) {
  const auto letter = [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  };
  if (name.empty() || !letter(name[0])) return false;
  for (char c : name) {
    if (!letter(c) && !(c >= '0' && c <= '9') && c != '_') return false;
  }
  return true;
}
class Builder {
 public:
  explicit Builder(const AccessLink& link) : link_(link) {}
  TapDatapathModel Run(const std::string& module_name) {
    if (!link_.bsdl) throw std::runtime_error("missing bound BSDL metadata");
    ReadSignalRanges();
    const auto input = Fresh("tdi");
    const auto reg = Fresh("INSTRUCTION");
    const auto width = std::to_string(link_.bsdl->instruction_width);
    Append("Module " + module_name + " {\nScanInPort " + input + ";\n");
    Append("ScanRegister " + reg + "[" +
           std::to_string(link_.bsdl->instruction_width - 1) +
           ":0] { ScanInSource " + input + "; CaptureSource " + width + "'b" +
           link_.bsdl->capture + "; }\n");
    std::map<std::string, std::string> decoders;
    std::vector<std::string> decoder_names;
    size_t remaining_bits = kMaxActiveBits;
    for (const auto& instruction : link_.instructions) {
      const auto name = Fresh("instruction_select");
      std::vector<std::string> alternatives;
      for (const auto& code : link_.bsdl->opcodes.at(instruction.name)) {
        alternatives.push_back(reg + " == " + width + "'b" + code);
      }
      Append("LogicSignal " + name + " { " + Or(std::move(alternatives)) +
             "; }\n");
      decoders.emplace(instruction.name, name);
      const size_t instruction_id = decoder_names.size();
      decoder_names.push_back(name);
      std::set<std::string> seen;
      for (const auto& signal : instruction.active_signals) {
        if (!seen.insert(signal.text).second) continue;
        const auto& range = ranges_.at(signal.text);
        auto& output = signals_.at(BaseName(signal.text));
        const auto lower = std::min(output.left, output.right);
        const auto first = std::min(range.left, range.right);
        const size_t width = std::max(range.left, range.right) - first + 1;
        if (width > remaining_bits) {
          throw std::runtime_error(signal.origin +
                                   ": ActiveSignal selection limit exceeded");
        }
        remaining_bits -= width;
        for (size_t offset = 0; offset < width; ++offset) {
          auto& selected = output.instructions[first - lower + offset];
          if (!selected.empty() && selected.back() == instruction_id) continue;
          selected.push_back(instruction_id);
        }
      }
    }
    std::map<std::vector<size_t>, std::string> shared_sources;
    for (const auto& entry : signals_) {
      const auto& signal = entry.second;
      std::string sources;
      for (size_t offset = 0; offset < signal.instructions.size(); ++offset) {
        const size_t index = signal.left > signal.right
                                 ? signal.instructions.size() - 1 - offset
                                 : offset;
        const auto& selected = signal.instructions[index];
        std::string source = "1'b0";
        if (selected.size() == 1) {
          source = decoder_names[selected.front()];
        } else if (!selected.empty()) {
          auto found = shared_sources.find(selected);
          if (found == shared_sources.end()) {
            std::vector<std::string> terms;
            for (size_t id : selected) terms.push_back(decoder_names[id]);
            source = Fresh("active_signal");
            Append("LogicSignal " + source + " { " + Or(std::move(terms)) +
                   "; }\n");
            found = shared_sources.emplace(selected, source).first;
          }
          source = found->second;
        }
        const size_t separator = sources.empty() ? 0 : 1;
        if (source.size() + separator > kMaxModelBytes - sources.size()) {
          throw std::runtime_error("ActiveSignal source text limit exceeded");
        }
        if (separator) sources += ",";
        sources += source;
      }
      const auto range = signal.indexed
                             ? "[" + std::to_string(signal.left) + ":" +
                                   std::to_string(signal.right) + "]"
                             : "";
      Append("DataOutPort " + entry.first + range + " { Source " + sources +
             "; }\n");
    }
    const auto ir_select = Fresh("ir_select");
    const auto output = Fresh("tdo");
    std::map<std::string, std::string> registers, returns;
    BuildDataPath(input, reg, width, ir_select, output, &registers, &returns);
    Append("}\n");
    Design design;
    design.AddIcl(link_.origin + " (TAP datapath)", text_);
    TapDatapathModel model;
    model.netlist = Elaborate(design, module_name);
    model.instruction_register = model.netlist.node_ids.at(reg);
    model.scan_input = model.netlist.node_ids.at(input);
    model.scan_output = model.netlist.node_ids.at(output);
    model.ir_select = model.netlist.node_ids.at(ir_select);
    for (const auto& entry : registers) {
      model.data_registers.emplace(entry.first,
                                   model.netlist.node_ids.at(entry.second));
    }
    for (const auto& entry : returns) {
      model.scan_returns.emplace(entry.first,
                                 model.netlist.node_ids.at(entry.second));
    }
    for (const auto& decoder : decoders) {
      model.instruction_selects.emplace(
          decoder.first, model.netlist.node_ids.at(decoder.second));
    }
    return model;
  }

 private:
  bool ValidateRoutes(const std::map<std::string, std::string>& routes,
                      const std::string& kind = "data-register routes",
                      bool capture_masks = false) const {
    struct Route {
      size_t source;
      const std::string* instruction;
    };
    std::unordered_map<std::string_view, size_t> source_ids;
    std::vector<const std::string*> sources;
    std::map<std::string_view, std::vector<Route>> seen;
    std::vector<decltype(seen)::const_iterator> masked;
    size_t work = kMaxModelBytes;
    bool combine = false;
    const auto spend = [&](size_t amount = 1) {
      if (amount > work) {
        throw std::runtime_error(link_.bsdl->origin +
                                 ": TAP opcode overlap work limit exceeded");
      }
      work -= amount;
    };
    for (const auto& route : routes) {
      const auto& instruction = route.first;
      const auto& source = route.second;
      spend(source.size());
      const auto inserted = source_ids.emplace(source, sources.size());
      if (inserted.second) sources.push_back(&source);
      const size_t source_id = inserted.first->second;
      const auto conflict = [&](const Route& prior) {
        const auto& previous = *sources.at(prior.source);
        if (capture_masks && previous.size() == source.size()) {
          spend(source.size());
          bool compatible = true;
          for (size_t bit = 0; compatible && bit < source.size(); ++bit) {
            compatible = source[bit] == 'x' || previous[bit] == 'x' ||
                         source[bit] == previous[bit];
          }
          if (compatible) {
            combine = true;
            return;
          }
        }
        throw std::runtime_error(link_.bsdl->origin + ": conflicting " + kind +
                                 " for " + *prior.instruction + " and " +
                                 instruction);
      };
      for (const auto& code : link_.bsdl->opcodes.at(instruction)) {
        const auto duplicate = seen.find(code);
        if (duplicate != seen.end() &&
            std::any_of(
                duplicate->second.begin(), duplicate->second.end(),
                [&](const auto& prior) { return prior.source == source_id; })) {
          continue;
        }
        const auto compare = [&](const auto& prior) {
          spend();
          if (prior.source == source_id) return;
          conflict(prior);
        };
        const auto compare_entry = [&](const auto& entry) {
          // Equal source IDs need no bit-pattern or wide-capture comparison.
          spend();
          if (std::all_of(entry.second.begin(), entry.second.end(),
                          [&](const auto& prior) {
                            return prior.source == source_id;
                          })) {
            return;
          }
          for (size_t bit = 0; bit < code.size(); ++bit) {
            spend();
            if (code[bit] != 'x' && entry.first[bit] != 'x' &&
                code[bit] != entry.first[bit]) {
              return;
            }
          }
          for (const auto& prior : entry.second) compare(prior);
        };
        const bool mask = code.find('x') != std::string::npos;
        if (mask) {
          for (const auto& entry : seen) compare_entry(entry);
        } else {
          if (duplicate != seen.end()) {
            for (const auto& prior : duplicate->second) compare(prior);
          }
          for (const auto& entry : masked) compare_entry(*entry);
        }
        auto entry = seen.try_emplace(code).first;
        if (entry->second.empty() && mask) masked.push_back(entry);
        entry->second.push_back({source_id, &instruction});
      }
    }
    return combine;
  }
  std::string RegisterCapture(const std::string& reg, size_t width,
                              const std::string& instruction_reg,
                              const std::string& instruction_width,
                              const std::vector<std::string>& instructions) {
    std::map<std::string, std::string> captures;
    size_t remaining = kMaxModelBytes;
    for (const auto& instruction : instructions) {
      const auto association = link_.bsdl->registers.find(instruction);
      const bool idcode = instruction == "IDCODE";
      const bool usercode = instruction == "USERCODE";
      const bool implicit_id = reg == "DEVICE_ID" && (idcode || usercode);
      if (width > remaining) {
        throw std::runtime_error(link_.bsdl->origin +
                                 ": TAP register capture work limit exceeded");
      }
      remaining -= width;
      std::string capture(width, 'x');
      if (implicit_id) {
        const auto& value =
            usercode ? link_.bsdl->usercode : link_.bsdl->idcode;
        if (!value) {
          throw std::runtime_error(
              link_.bsdl->origin + ": missing " +
              (usercode ? "USERCODE_REGISTER" : "IDCODE_REGISTER"));
        }
        capture = *value;
      } else if (reg == "BYPASS") {
        capture = "0";
      }
      if (association != link_.bsdl->registers.end() &&
          association->second.capture) {
        if (reg == "BYPASS") {
          if (association->second.capture->find('1') != std::string::npos) {
            throw std::runtime_error(link_.bsdl->origin +
                                     ": BYPASS capture must be zero");
          }
        } else {
          capture = *association->second.capture;
        }
      }
      captures.emplace(instruction, std::move(capture));
    }
    const auto kind = reg == "DEVICE_ID" ? "identification capture values"
                                         : reg + " capture values";
    const auto& first = captures.begin()->second;
    const auto literal = [&](const std::string& bits) {
      return std::to_string(bits.size()) + "'b" + bits;
    };
    if (std::all_of(captures.begin(), captures.end(),
                    [&](const auto& entry) { return entry.second == first; })) {
      return literal(first);
    }
    const bool combine = ValidateRoutes(captures, kind, true);
    if (combine) {
      // Shared encodings constrain each cared bit; exclusive regions keep X.
      std::map<std::vector<std::string>, std::string> decoders;
      std::map<std::pair<std::string, std::string>, std::string> bits;
      const auto decode = [&](const std::vector<std::string>& codes) {
        if (codes.empty()) return std::string("1'b0");
        const auto found = decoders.find(codes);
        if (found != decoders.end()) return found->second;
        std::vector<std::string> terms;
        for (const auto& instruction : codes) {
          for (const auto& code : link_.bsdl->opcodes.at(instruction)) {
            terms.push_back(instruction_reg + " == " + instruction_width +
                            "'b" + code);
          }
        }
        const auto name = Fresh("capture_select");
        Append("LogicSignal " + name + " { " + Or(std::move(terms)) + "; }\n");
        decoders.emplace(codes, name);
        return name;
      };
      std::string source;
      for (size_t bit = 0; bit < width; ++bit) {
        std::vector<std::string> ones, zeros;
        for (const auto& [instruction, capture] : captures) {
          if (!remaining) {
            throw std::runtime_error(
                link_.bsdl->origin +
                ": TAP register capture work limit exceeded");
          }
          --remaining;
          if (capture[bit] == 'x') continue;
          auto& codes = capture[bit] == '1' ? ones : zeros;
          codes.push_back(instruction);
        }
        const auto key = std::make_pair(decode(ones), decode(zeros));
        auto found = bits.find(key);
        if (found == bits.end()) {
          const auto name = Fresh("capture_bit");
          Append("DataMux " + name + " SelectedBy " + key.first + ", " +
                 key.second + " { 2'b10: 1'b1; 2'b01: 1'b0; 2'b00: 1'bx; }\n");
          found = bits.emplace(key, name).first;
        }
        if (!source.empty()) source += ", ";
        source += found->second;
      }
      return source;
    }
    const auto name = Fresh("device_capture");
    Append("DataMux " + name + "[" + std::to_string(width - 1) +
           ":0] SelectedBy " + instruction_reg + " {\n");
    for (const auto& entry : captures) {
      bool first_code = true;
      for (const auto& code : link_.bsdl->opcodes.at(entry.first)) {
        Append((first_code ? "" : " | ") + instruction_width + "'b" + code);
        first_code = false;
      }
      Append(" : " + literal(entry.second) + ";\n");
    }
    Append("}\n");
    return name;
  }
  void BuildDataPath(const std::string& input,
                     const std::string& instruction_reg,
                     const std::string& instruction_width,
                     const std::string& ir_select, const std::string& output,
                     std::map<std::string, std::string>* registers,
                     std::map<std::string, std::string>* returns) {
    std::map<std::vector<std::pair<std::string, std::string>>, std::string>
        chains;
    for (const auto& instruction : link_.instructions) {
      if (instruction.interfaces.empty()) continue;
      std::vector<std::pair<std::string, std::string>> chain;
      for (const auto& interface : instruction.interfaces) {
        chain.emplace_back(interface.instance, interface.name);
      }
      auto found = chains.find(chain);
      if (found == chains.end()) {
        const auto name = Fresh("scan_return");
        Append("ScanInPort " + name + ";\n");
        found = chains.emplace(std::move(chain), name).first;
      }
      returns->emplace(instruction.name, found->second);
    }
    std::map<std::string, size_t> widths;
    std::map<std::string, std::string> routes;
    size_t remaining_bits = kMaxActiveBits;
    const auto& kStandardRegisters = StandardTapRegisters();
    std::map<std::string, std::vector<std::string>> register_instructions;
    std::set<std::string> explicit_captures;
    for (const auto& [instruction, codes] : link_.bsdl->opcodes) {
      if (returns->count(instruction)) continue;
      const auto association = link_.bsdl->registers.find(instruction);
      const auto standard = kStandardRegisters.find(instruction);
      if (association != link_.bsdl->registers.end()) {
        register_instructions[association->second.name].push_back(instruction);
        if (association->second.capture) {
          explicit_captures.insert(association->second.name);
        }
      } else if (standard != kStandardRegisters.end()) {
        register_instructions[standard->second].push_back(instruction);
      }
    }
    for (const auto& opcode : link_.bsdl->opcodes) {
      const auto standard = kStandardRegisters.find(opcode.first);
      const auto association = link_.bsdl->registers.find(opcode.first);
      if (standard != kStandardRegisters.end() &&
          association != link_.bsdl->registers.end()) {
        if (association->second.name != standard->second) {
          throw std::runtime_error(
              link_.bsdl->origin + ": instruction " + opcode.first +
              " requires mandated register " + standard->second);
        }
        const auto expected_width =
            standard->second == "BOUNDARY"
                ? link_.bsdl->boundary_width
                : std::optional<size_t>(standard->second == "BYPASS" ? 1 : 32);
        if (association->second.width &&
            association->second.width != expected_width) {
          throw std::runtime_error(link_.bsdl->origin +
                                   ": inconsistent width for BSDL register " +
                                   standard->second);
        }
      }
      const auto returned = returns->find(opcode.first);
      if (returned != returns->end()) {
        routes.emplace(opcode.first, returned->second);
        continue;
      }
      if (association == link_.bsdl->registers.end() &&
          standard == kStandardRegisters.end()) {
        if (link_.bsdl->private_instructions.count(opcode.first)) {
          routes.emplace(opcode.first, "1'bx");
          continue;
        }
        throw std::runtime_error(
            link_.bsdl->origin +
            ": no data-register association for instruction " + opcode.first);
      }
      const auto reg = association == link_.bsdl->registers.end()
                           ? BsdlRegister{standard->second, std::nullopt}
                           : association->second;
      auto width = reg.width;
      std::string capture;
      if (reg.name == "BYPASS") {
        width = 1;
        capture = "1'b0";
      } else if (reg.name == "BOUNDARY") {
        width = link_.bsdl->boundary_width;
      } else if (reg.name == "DEVICE_ID") {
        width = 32;
      }
      if (!width || !*width || (reg.width && reg.width != width)) {
        throw std::runtime_error(
            link_.bsdl->origin +
            ": missing or inconsistent width for BSDL register " + reg.name);
      }
      auto found = registers->find(reg.name);
      if (found == registers->end()) {
        if (*width > remaining_bits) {
          throw std::runtime_error(
              link_.bsdl->origin +
              ": TAP data-register width limit exceeded: " + reg.name);
        }
        remaining_bits -= *width;
        if (reg.name == "DEVICE_ID" || explicit_captures.count(reg.name)) {
          capture = RegisterCapture(reg.name, *width, instruction_reg,
                                    instruction_width,
                                    register_instructions.at(reg.name));
        }
        const auto name = Fresh(reg.name);
        Append("ScanRegister " + name + "[" + std::to_string(*width - 1) +
               ":0] { ScanInSource " + input + ";");
        if (!capture.empty()) {
          Append(" CaptureSource " + capture + ";");
        }
        Append(" }\n");
        found = registers->emplace(reg.name, name).first;
        widths.emplace(reg.name, *width);
      } else if (widths.at(reg.name) != *width) {
        throw std::runtime_error(link_.bsdl->origin +
                                 ": inconsistent width for BSDL register " +
                                 reg.name);
      }
      routes.emplace(opcode.first, found->second + "[0]");
    }
    ValidateRoutes(routes);
    const auto bypass = registers->find("BYPASS");
    if (bypass == registers->end()) {
      throw std::runtime_error(
          link_.bsdl->origin +
          ": missing BYPASS register for unassigned opcodes");
    }
    std::set<std::string> known_codes;
    for (const auto& opcode : link_.bsdl->opcodes) {
      known_codes.insert(opcode.second.begin(), opcode.second.end());
    }
    std::vector<std::string> known_terms;
    for (const auto& code : known_codes) {
      known_terms.push_back(instruction_reg + " == " + instruction_width +
                            "'b" + code);
    }
    const auto known = Fresh("known_instruction");
    Append("LogicSignal " + known + " { " + Or(std::move(known_terms)) +
           "; }\n");
    const auto data_mux = Fresh("data_mux");
    const auto fallback = Fresh("unassigned_mux");
    const auto ir_mux = Fresh("ir_mux");
    Append("ScanMux " + data_mux + " SelectedBy " + instruction_reg + " {\n");
    std::map<std::string, std::set<std::string>> route_codes;
    for (const auto& [instruction, codes] : link_.bsdl->opcodes) {
      route_codes[routes.at(instruction)].insert(codes.begin(), codes.end());
    }
    for (const auto& [route, codes] : route_codes) {
      bool first = true;
      for (const auto& code : codes) {
        Append((first ? "" : " | ") + instruction_width + "'b" + code);
        first = false;
      }
      Append(" : " + route + ";\n");
    }
    // IEEE 1149.1-2001 8.1.1(d). Decode coverage instead of enumerating the
    // exponentially large complement of literal/masked opcode patterns.
    Append("}\nScanMux " + fallback + " SelectedBy " + known + " { 1'b0 : " +
           bypass->second + "[0]; 1'b1 : " + data_mux + "; }\nDataInPort " +
           ir_select + ";\nScanMux " + ir_mux + " SelectedBy " + ir_select +
           " { 1'b1 : " + instruction_reg + "[0]; 1'b0 : " + fallback +
           "; }\nScanOutPort " + output + " { Source " + ir_mux + "; }\n");
  }
  static std::string BaseName(const std::string& text) {
    return text.substr(0, text.find('['));
  }
  void ReadSignalRanges() {
    // Batch range/parameter evaluation through the shared frontend, not a new
    // ActiveSignal expression parser. Temporary ports carry only their shape.
    Append("Module IclPatternSignalShapes {\n");
    std::map<std::string, std::string> origins;
    if (link_.module) {
      for (const auto* node : link_.module->ast->body()) {
        const auto* statement = dynamic_cast<const icl::AstStatement*>(node);
        if (!statement ||
            (statement->named_kind() != icl::NamedKind::kParameter &&
             statement->named_kind() != icl::NamedKind::kLocalParameter)) {
          continue;
        }
        names_.insert(statement->name());
        const auto range = link_.module->document->Range(node->span());
        Append(link_.module->document->source().substr(
                   range.begin, range.end - range.begin) +
               "\n");
      }
    }
    std::map<std::string, std::string> shape_names;
    for (const auto& instruction : link_.instructions) {
      for (const auto& signal : instruction.active_signals) {
        const auto base = BaseName(signal.text);
        if (!Identifier(base)) {
          throw std::runtime_error(signal.origin +
                                   ": invalid ActiveSignal name");
        }
        names_.insert(base);
        if (shape_names.count(signal.text)) continue;
        const auto name = Fresh("active_range");
        shape_names.emplace(signal.text, name);
        origins.emplace(name, signal.origin);
        Append("DataInPort " + name + signal.text.substr(base.size()) + ";\n");
      }
    }
    Append("}\n");
    Design design;
    design.AddIcl(link_.origin + " (ActiveSignal ranges)", text_);
    Netlist shapes;
    try {
      shapes = Elaborate(design, "IclPatternSignalShapes");
    } catch (const std::runtime_error& error) {
      std::string message = error.what();
      const auto& module = design.SelectTop("IclPatternSignalShapes");
      for (const auto& declaration : module.document->declarations()) {
        const auto origin = origins.find(declaration.name);
        if (origin == origins.end()) continue;
        const auto generated =
            module.Location(declaration.name_range.begin) + ":";
        const auto at = message.find(generated);
        if (at != std::string::npos) {
          message.replace(at, generated.size(), origin->second + ":");
          break;
        }
      }
      throw std::runtime_error(message);
    }
    size_t remaining_bits = kMaxActiveBits;
    for (const auto& instruction : link_.instructions) {
      for (const auto& signal : instruction.active_signals) {
        if (ranges_.count(signal.text)) continue;
        const auto& node = shapes.NodeAt(shape_names.at(signal.text));
        ranges_.emplace(signal.text,
                        SignalRange{node.indexed, node.left, node.right});
        const auto base = BaseName(signal.text);
        auto found = signals_.find(base);
        if (found == signals_.end()) {
          Signal output;
          output.indexed = node.indexed;
          output.left = node.left;
          output.right = node.right;
          signals_.emplace(base, std::move(output));
        } else {
          auto& output = found->second;
          if (output.indexed != node.indexed) {
            throw std::runtime_error(
                signal.origin +
                ": scalar/indexed ActiveSignal conflict: " + base);
          }
          const auto lower =
              std::min({output.left, output.right, node.left, node.right});
          const auto upper =
              std::max({output.left, output.right, node.left, node.right});
          const bool descending = output.left >= output.right;
          output.left = descending ? upper : lower;
          output.right = descending ? lower : upper;
        }
      }
    }
    for (auto& entry : signals_) {
      auto& signal = entry.second;
      const auto width =
          static_cast<size_t>(std::max(signal.left, signal.right) -
                              std::min(signal.left, signal.right)) +
          1;
      if (width > remaining_bits) {
        throw std::runtime_error("ActiveSignal width limit exceeded: " +
                                 entry.first);
      }
      remaining_bits -= width;
      signal.instructions.resize(width);
    }
    text_.clear();
  }
  std::string Fresh(const std::string& base) {
    auto name = base;
    while (!names_.insert(name).second) {
      name = base + "_" + std::to_string(next_name_++);
    }
    return name;
  }
  void Append(const std::string& text) {
    if (text.size() > kMaxModelBytes - text_.size()) {
      throw std::runtime_error("TAP instruction model text limit exceeded");
    }
    text_ += text;
  }
  static std::string Or(std::vector<std::string> terms) {
    if (terms.empty()) throw std::runtime_error("instruction has no opcode");
    while (terms.size() > 1) {
      std::vector<std::string> merged;
      for (size_t i = 0; i < terms.size(); i += 2) {
        if (i + 1 == terms.size()) {
          merged.push_back(std::move(terms[i]));
        } else {
          merged.push_back("(" + terms[i] + ") || (" + terms[i + 1] + ")");
        }
      }
      terms = std::move(merged);
    }
    return std::move(terms.front());
  }
  const AccessLink& link_;
  std::set<std::string> names_;
  std::map<std::string, SignalRange> ranges_;
  std::map<std::string, Signal> signals_;
  std::string text_;
  size_t next_name_ = 0;
};
}  // namespace
char TapController::EmbeddedIrSelect(bool include_select_ir) const {
  using S = TapState;
  return StateActive(states_,
                     (include_select_ir ? TapStateBit(S::kSelectIr) : 0) |
                         TapStateBit(S::kCaptureIr) | TapStateBit(S::kShiftIr) |
                         TapStateBit(S::kExit1Ir) | TapStateBit(S::kPauseIr) |
                         TapStateBit(S::kExit2Ir) | TapStateBit(S::kUpdateIr));
}
char TapController::InState(TapState state) const {
  return StateActive(states_, TapStateBit(state));
}
TapActions TapController::SetTrst(char value) {
  ValidateTapInput(value);
  trst_ = value;
  if (trst_ != '1') {
    for (char* enable : {&registered_capture_dr_, &registered_shift_dr_,
                         &registered_tdo_enable_}) {
      if (*enable != '0') *enable = trst_ == '0' ? '0' : 'x';
    }
  }
  if (value == '0') states_ = TapStateBit(TapState::kTestLogicReset);
  if (value == 'x') states_ |= TapStateBit(TapState::kTestLogicReset);
  TapActions actions;
  actions.reset_ir = value == '0' ? '1' : value == '1' ? '0' : 'x';
  return actions;
}

TapActions TapController::RisingEdge(char tms) {
  ValidateTapInput(tms);
  using S = TapState;
  TapActions actions;
  actions.capture_ir = ClockAction(states_, S::kCaptureIr, trst_);
  actions.shift_ir = ClockAction(states_, S::kShiftIr, trst_);
  actions.capture_dr = ClockAction(states_, S::kCaptureDr, trst_);
  actions.shift_dr = ClockAction(states_, S::kShiftDr, trst_);
  // IEEE 1149.1-2001 Figure 6-1, indexed in TapState declaration order.
  static constexpr S kNext[][2] = {
      {S::kRunTestIdle, S::kTestLogicReset},
      {S::kRunTestIdle, S::kSelectDr},
      {S::kCaptureDr, S::kSelectIr},
      {S::kShiftDr, S::kExit1Dr},
      {S::kShiftDr, S::kExit1Dr},
      {S::kPauseDr, S::kUpdateDr},
      {S::kPauseDr, S::kExit2Dr},
      {S::kShiftDr, S::kUpdateDr},
      {S::kRunTestIdle, S::kSelectDr},
      {S::kCaptureIr, S::kTestLogicReset},
      {S::kShiftIr, S::kExit1Ir},
      {S::kShiftIr, S::kExit1Ir},
      {S::kPauseIr, S::kUpdateIr},
      {S::kPauseIr, S::kExit2Ir},
      {S::kShiftIr, S::kUpdateIr},
      {S::kRunTestIdle, S::kSelectDr},
  };
  uint16_t next = 0;
  for (unsigned state = 0; state < 16; ++state) {
    if (!(states_ & (uint16_t{1} << state))) continue;
    if (tms != '1') next |= TapStateBit(kNext[state][0]);
    if (tms != '0') next |= TapStateBit(kNext[state][1]);
  }
  states_ = next;
  actions.reset_ir = SetTrst(trst_).reset_ir;
  return actions;
}

TapActions TapController::FallingEdge() {
  using S = TapState;
  TapActions actions;
  actions.update_ir = ClockAction(states_, S::kUpdateIr, trst_);
  actions.update_dr = ClockAction(states_, S::kUpdateDr, trst_);
  actions.reset_ir = StateActive(states_, TapStateBit(S::kTestLogicReset));
  tdo_enabled_ =
      StateActive(states_, TapStateBit(S::kShiftIr) | TapStateBit(S::kShiftDr));
  registered_capture_dr_ = InState(S::kCaptureDr);
  registered_shift_dr_ = InState(S::kShiftDr);
  registered_tdo_enable_ = tdo_enabled_;
  ir_select_ = states_ == TapStateBit(S::kShiftIr)   ? '1'
               : states_ == TapStateBit(S::kShiftDr) ? '0'
                                                     : 'x';
  return actions;
}

TapInstructionRegister::TapInstructionRegister(const BsdlTap& bsdl)
    : origin_(bsdl.origin) {
  const size_t width = bsdl.instruction_width;
  if (width < 2 || width > kMaxActiveBits || bsdl.capture.size() != width ||
      bsdl.capture.find_first_not_of("01x") != std::string::npos ||
      bsdl.capture.substr(width - 2) != "01") {
    throw std::runtime_error(origin_ + ": invalid instruction width/capture");
  }
  if (bsdl.opcodes.count("IDCODE") && !bsdl.idcode) {
    throw std::runtime_error(origin_ +
                             ": missing IDCODE_REGISTER for reset instruction");
  }
  const auto reset = bsdl.opcodes.find(bsdl.idcode ? "IDCODE" : "BYPASS");
  if (reset == bsdl.opcodes.end() || reset->second.empty()) {
    throw std::runtime_error(origin_ + ": missing reset instruction opcode");
  }
  size_t retained = 0, examined = 0;
  std::set<std::string> codes;
  for (const auto& code : reset->second) {
    if (code.size() != width ||
        code.find_first_not_of("01x") != std::string::npos) {
      throw std::runtime_error(origin_ + ": invalid reset instruction opcode");
    }
    if (code.size() > kMaxActiveBits - examined) {
      throw std::runtime_error(origin_ + ": reset opcode work limit exceeded");
    }
    examined += code.size();
    AddInstructionCode(&codes, &retained, code, origin_);
  }
  reset_codes_.assign(codes.begin(), codes.end());
  capture_ = bsdl.capture;
  shift_bits_.assign(width, 'x');
  codes_.emplace_back(width, 'x');
  has_trst_ = bsdl.ports.count("tap_scan_reset") != 0;
  if (!has_trst_) controller_.SetTrst('1');
}

std::string TapInstructionRegister::ShiftBits() const {
  if (!shift_valid_) return std::string(capture_.size(), 'x');
  return shift_bits_.substr(shift_head_) + shift_bits_.substr(0, shift_head_);
}

char TapInstructionRegister::ShiftOut() const {
  if (!shift_valid_) return 'x';
  return shift_bits_[(shift_head_ + shift_bits_.size() - 1) %
                     shift_bits_.size()];
}

std::optional<std::vector<std::string>>
TapInstructionRegister::NextInstructions(const TapActions& actions) const {
  if (actions.reset_ir == '0' && actions.update_ir == '0') return std::nullopt;
  size_t bits = 0;
  std::set<std::string> codes;
  const auto add = [&](const std::string& code) {
    AddInstructionCode(&codes, &bits, code, origin_);
  };
  if (actions.reset_ir != '1' && actions.update_ir != '1') {
    for (const auto& code : codes_) add(code);
  }
  if (actions.reset_ir != '0') {
    for (const auto& code : reset_codes_) add(code);
  }
  if (actions.update_ir != '0') add(ShiftBits());
  return std::vector<std::string>(codes.begin(), codes.end());
}

void TapInstructionRegister::Shift(const TapActions& actions, char tdi) {
  using S = TapState;
  constexpr uint16_t kDefinedShiftStates =
      TapStateBit(S::kCaptureIr) | TapStateBit(S::kShiftIr) |
      TapStateBit(S::kExit1Ir) | TapStateBit(S::kPauseIr) |
      TapStateBit(S::kExit2Ir) | TapStateBit(S::kUpdateIr);
  if (controller_.PossibleStates() & ~kDefinedShiftStates) shift_valid_ = false;
  if (actions.capture_ir == '1') {
    shift_bits_ = capture_;
    shift_head_ = 0;
    shift_valid_ = true;
  } else if (actions.shift_ir == '1') {
    if (!shift_valid_) {
      shift_bits_.assign(capture_.size(), 'x');
      shift_valid_ = true;
    }
    shift_head_ = (shift_head_ + shift_bits_.size() - 1) % shift_bits_.size();
    shift_bits_[shift_head_] = tdi;
  } else if (shift_valid_ &&
             (actions.capture_ir == 'x' || actions.shift_ir == 'x')) {
    const auto old = ShiftBits();
    auto joined = old;
    for (size_t i = 0; i < joined.size(); ++i) {
      if ((actions.capture_ir == 'x' && old[i] != capture_[i]) ||
          (actions.shift_ir == 'x' && old[i] != (i == 0 ? tdi : old[i - 1]))) {
        joined[i] = 'x';
      }
    }
    shift_bits_ = std::move(joined);
    shift_head_ = 0;
  }
}

TapActions TapInstructionRegister::SetTrst(char value) {
  auto next = controller_;
  const auto actions = next.SetTrst(value);
  if (!has_trst_ && value != '1') {
    throw std::runtime_error(origin_ + ": TAP has no TRST input");
  }
  auto codes = NextInstructions(actions);
  if (codes) codes_ = std::move(*codes);
  if (actions.reset_ir != '0') shift_valid_ = false;
  controller_ = next;
  return actions;
}

TapActions TapInstructionRegister::RisingEdge(char tms, char tdi) {
  ValidateTapInput(tdi);
  auto next = controller_;
  const auto actions = next.RisingEdge(tms);
  auto codes = NextInstructions(actions);
  Shift(actions, tdi);
  if (codes) codes_ = std::move(*codes);
  if (actions.reset_ir != '0') shift_valid_ = false;
  controller_ = next;
  return actions;
}

TapActions TapInstructionRegister::FallingEdge() {
  auto next = controller_;
  const auto actions = next.FallingEdge();
  auto codes = NextInstructions(actions);
  if (codes) codes_ = std::move(*codes);
  if (actions.reset_ir != '0') shift_valid_ = false;
  controller_ = next;
  return actions;
}

TapDatapathModel BuildTapDatapathModel(const AccessLink& link,
                                       const std::string& module_name) {
  try {
    return Builder(link).Run(module_name);
  } catch (const std::exception& error) {
    throw std::runtime_error(link.origin + ": AccessLink " + link.name + ": " +
                             error.what());
  }
}
}  // namespace pattern
