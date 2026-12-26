// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_tree.h"

#include <algorithm>
#include <charconv>
#include <deque>
#include <map>
#include <set>
#include <stdexcept>

#include "icl/icl_validation.h"
#include "pattern/pattern_access_link.h"
#include "pattern/pattern_tap.h"

namespace pattern {
namespace {
struct Unsupported {};
void Check(bool ok) {
  if (!ok) throw Unsupported{};
}

// Match complete AST members so additional attributes, port functions or
// alternate behavior always go back to ordinary elaboration.
struct Member {
  std::string name, suffix;
  size_t width = 1;
};

class Module {
 public:
  Module(const Design& design, const ModuleDefinition& module)
      : definition(module) {
    const auto& doc = *module.document;
    const auto& tokens = doc.driver().unit().tokens();
    std::set<std::string> names;
    for (const auto* ast : module.ast->body()) {
      if (dynamic_cast<const icl::AstComment*>(ast)) continue;
      const auto span = doc.Range(ast->span());
      auto first = std::lower_bound(
          tokens.begin(), tokens.end(), span.begin,
          [](const auto& token, size_t byte) { return token.begin < byte; });
      Check(tokens.end() - first >= 3 && first[2].begin < span.end);
      const auto& kind = first->text;
      Member item{first[1].text, {}};
      Check(names.insert(item.name).second);
      if (kind == "ScanRegister" && first[2].text == "[") {
        Check(tokens.end() - first >= 4);
        const auto& number = first[3].text;
        size_t msb = 0;
        const auto end = number.data() + number.size();
        const auto parsed = std::from_chars(number.data(), end, msb);
        // Match the general elaborator's per-register width bound.
        Check(parsed.ec == std::errc{} && parsed.ptr == end &&
              msb < 1024 * 1024);
        item.width = msb + 1;
      }
      for (auto it = first + 2; it != tokens.end() && it->begin < span.end;
           ++it) {
        item.suffix += it->text;
      }
      members_[kind].push_back(std::move(item));
    }
    for (auto id : module.instances) {
      const auto& name = doc.declarations()[id].name;
      children_.emplace(name, &design.ResolveInstance(module, id));
    }
  }

  bool Has(const std::string& kind) const { return members_.count(kind); }
  Member Take(const std::string& kind) {
    auto it = members_.find(kind);
    Check(it != members_.end());
    auto result = std::move(it->second.front());
    it->second.pop_front();
    if (it->second.empty()) members_.erase(it);
    return result;
  }
  std::string Pin(const std::string& kind) {
    auto pin = Take(kind);
    Check(pin.suffix == ";");
    return pin.name;
  }
  const ModuleDefinition& Child() const {
    return *children_.at(members_.at("Instance").front().name);
  }
  void Done() const { Check(members_.empty()); }
  const ModuleDefinition& definition;

 private:
  std::map<std::string, std::deque<Member>> members_;
  std::map<std::string, const ModuleDefinition*> children_;
};

struct Scan : Module {
  Scan(const Design& design, const ModuleDefinition& def)
      : Module(design, def) {}
  std::string si = Pin("ScanInPort"), sel = Pin("SelectPort"),
              tck = Pin("TCKPort"), ce = Pin("CaptureEnPort"),
              se = Pin("ShiftEnPort"), ue = Pin("UpdateEnPort"),
              reset = Pin("ResetPort"),
              trst = Has("TRSTPort") ? Pin("TRSTPort") : "";
  Member so = Take("ScanOutPort");
  std::string previous = si;

  void Finish() const {
    Check(so.suffix == "{Source" + previous + ";}");
    Done();
  }

  std::string Register(size_t* width = nullptr) {
    auto reg = Take("ScanRegister");
    std::string range;
    if (width) *width = reg.width;
    if (width && reg.suffix.front() == '[') {
      range = "[" + std::to_string(reg.width - 1) + ":0]";
    }
    const auto zero =
        std::to_string(reg.width) + "'b" + std::string(reg.width, '0');
    Check(reg.suffix == range + "{ScanInSource" + previous + ";CaptureSource" +
                            reg.name + ";ResetValue" + zero + ";}");
    previous = reg.name + (range.empty() ? "" : "[0]");
    return reg.name;
  }
};

std::string Input(const std::string& pin, const std::string& source) {
  return "InputPort" + pin + "=" + source + ";";
}

std::string Connect(Scan& parent, const Scan& child, const std::string& select,
                    std::string reset, const std::string& feedback = {}) {
  Check(&parent.Child() == &child.definition);
  auto instance = parent.Take("Instance");
  if (!feedback.empty()) reset = instance.name + "." + feedback;
  Check(instance.suffix ==
        "Of" + child.definition.name() + "{" +
            Input(child.si, parent.previous) + Input(child.sel, select) +
            Input(child.ce, parent.ce) + Input(child.se, parent.se) +
            Input(child.ue, parent.ue) + Input(child.tck, parent.tck) +
            Input(child.reset, reset) +
            (child.trst.empty() ? "" : Input(child.trst, parent.trst)) + "}");
  parent.previous = instance.name + "." + child.so.name;
  return instance.name;
}

void Segments(Scan& parent, const Scan& child, std::vector<Segment>& result,
              const std::string& feedback = {}) {
  // Declaration order is usable only when every scan edge agrees with it.
  do {
    auto selector = parent.Register();
    auto gate = parent.Take("LogicSignal");
    Check(gate.suffix == "{" + parent.sel + "&" + selector + ";}");
    auto instance = Connect(parent, child, gate.name, parent.reset, feedback);
    auto mux = parent.Take("ScanMux");
    Check(mux.suffix == "SelectedBy" + selector + "{1'b0:" + selector +
                            ";1'b1:" + parent.previous + ";}");
    parent.previous = mux.name;
    result.push_back({selector, instance});
  } while (parent.Has("Instance"));
  parent.Finish();
}

std::string Releases(const Design& design, Scan& domain, SegmentTree& tree) {
  Scan stage(design, domain.Child());
  Check(stage.trst.empty());
  auto bit = stage.Register();
  auto mux = stage.Take("DataMux");
  Check(mux.suffix ==
        "SelectedBy" + bit + "{1'b0:1'b1;1'b1:" + stage.reset + ";}");
  auto output = stage.Take("ToResetPort");
  Check(output.suffix == "{Source" + mux.name + ";}");
  stage.Finish();

  // TRST reaches stage zero even when the domain's own reset is asserted.
  std::string reset = "~" + domain.trst;
  do {
    auto name = Connect(domain, stage, domain.sel, reset);
    tree.releases.push_back(name + "." + bit);
    reset = name + "." + output.name;
  } while (&domain.Child() == &stage.definition);
  auto local = domain.Take("ToResetPort");
  Check(local.suffix == "{Source" + reset + ";}");
  return local.name;
}

void Tap(const Design& design, Module& top, Scan& core, SegmentTree& tree) {
  const auto trst = top.Pin("TRSTPort");
  auto instance = top.Take("Instance");
  tree.core = instance.name;
  Check(instance.suffix == "Of" + core.definition.name() + "{" +
                               Input(core.reset, "~" + trst) +
                               Input(core.trst, trst) + "}");
  auto interface = core.Take("ScanInterface");
  std::string ports;
  for (const auto& pin :
       {core.si, core.so.name, core.sel, core.ce, core.se, core.ue, core.tck}) {
    ports += "Port" + pin + ";";
  }
  Check(interface.suffix == "{" + ports + "}");
  auto links = BindAccessLinks(design, top.definition);
  Check(links.size() == 1);
  const auto& link = links.front();
  Check(link.name == top.Take("AccessLink").name && link.bsdl &&
        link.standard == "STD_1149_1_2001" &&
        link.bsdl->ports.at("tap_scan_reset") == trst);
  top.Done();
  std::set<std::string> pins;
  for (const auto& [role, pin] : link.bsdl->ports) {
    Check(pins.insert(pin).second);
  }
  tree.capture = link.bsdl->capture;
  Check(tree.capture.find_first_not_of("01") == std::string::npos);
  for (const auto& ins : link.instructions) {
    Check(ins.active_signals.empty() && ins.interfaces.size() == 1 &&
          ins.interfaces.front().instance == tree.core &&
          ins.interfaces.front().name == interface.name);
    for (const auto& code : link.bsdl->opcodes.at(ins.name)) {
      Check(code.find_first_not_of("01") == std::string::npos);
      tree.opcodes.push_back(code);
    }
  }
  Check(!tree.opcodes.empty());
  tree.opcode = tree.opcodes.front();
  const auto tap = BuildTapDatapathModel(link);
  tree.instruction = link.name + "." +
                     tap.netlist.nodes.at(tap.instruction_register).BaseName();
}
}  // namespace

std::optional<SegmentTree> CompactSegmentTree(const Design& design,
                                              const std::string& top) {
  try {
    if (design.BsdlTaps().size() != 1) return std::nullopt;
    const auto& def = design.modules().at(top);
    for (const auto& [name, module] : design.modules()) {
      Check(module.document == def.document &&
            module.declaration().name_space.empty());
    }
    SegmentTree tree;
    Module root(design, def);
    Scan core(design, root.Child());
    Scan domain(design, core.Child());
    Check(!core.trst.empty() && !domain.trst.empty());
    Tap(design, root, core, tree);
    const auto local = Releases(design, domain, tree);
    Scan bank(design, domain.Child());
    Scan leaf(design, bank.Child());
    Check(bank.trst.empty() && leaf.trst.empty());
    tree.payload = leaf.Register(&tree.width);
    leaf.Finish();
    Segments(core, domain, tree.domains, local);
    Segments(domain, bank, tree.banks);
    Segments(bank, leaf, tree.leaves);
    // The default profile permits inverted TRST driving a ResetPort.
    if (design.strict_ieee) {
      icl::IclDriver diagnostics;
      Check(icl::ValidateIcl(*def.document, diagnostics));
    }
    return tree;
  } catch (const Unsupported&) {
  } catch (const std::out_of_range&) {
  } catch (const std::runtime_error&) {
    // The general path owns binding and elaboration diagnostics.
  }
  return std::nullopt;
}
}  // namespace pattern
