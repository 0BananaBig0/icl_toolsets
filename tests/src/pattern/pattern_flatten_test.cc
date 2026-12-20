// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_flatten.h"

#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "pattern/pattern_access_link.h"
#include "pattern/pattern_logic.h"
#include "pattern/pattern_runtime.h"
#include "pattern/pattern_tap.h"
#include "utility/text_input.h"

namespace {
void Require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

void RequireGenericControllerRejected(pattern::Design& design) {
  bool rejected = false;
  try {
    pattern::BindAccessLinks(design, design.SelectTop("Top"));
  } catch (const std::runtime_error& error) {
    rejected =
        std::string(error.what()).find("unsupported generic AccessLink") !=
        std::string::npos;
  }
  Require(rejected,
          "opaque generic source must not acquire controller behavior");
}

size_t CountGenericText(const std::string& text, const std::string& needle) {
  size_t count = 0;
  for (size_t at = 0; (at = text.find(needle, at)) != std::string::npos;
       at += needle.size()) {
    ++count;
  }
  return count;
}

void TestGenericAccessLinkRoundTrip() {
  struct Case {
    std::string type, name, body;
  };
  const std::vector<Case> cases{
      {"Generic", "ctl", ""},
      {"Generic", "ctl", "literal"},
      {"Generic", "AccessLink",
       " // } ignored\n/* { also ignored } */ nested { inner { leaf } }\n"},
      {"Module", "AccessLink", R"( "quoted } { \" text" Module; )"},
      {"AccessLink", "AccessLink", " AccessLink Of AccessLink; {nested} "},
      {"DataRegister", "DataRegister", " opaque; \"UTF-8: \xc3\xa9\" "},
      {"STD_1149_1", "legacy", " BSDL_Entity E; ScanPath {a; b;} "}};
  for (const auto& item : cases) {
    pattern::Design design;
    design.AddIcl("generic_export.icl",
                  "Module Top {AccessLink /* header { fakeName } */ " +
                      item.name + " /* name */ Of /* type */ " + item.type +
                      " {" + item.body + "}}");
    RequireGenericControllerRejected(design);
    auto original = pattern::Elaborate(design, "Top");
    auto text = pattern::SerializeIcl(original);
    for (int round = 0; round < 3; ++round) {
      Require(CountGenericText(text, item.type + " {" + item.body + "}") == 1,
              "generic controller and every opaque payload byte survive");
      Require(text.find("/* header { fakeName } */") != std::string::npos &&
                  text.find("/* name */") != std::string::npos,
              "header comments do not identify the declaration name token");
      pattern::Design flat;
      flat.AddIcl("generic_export.flat.icl", text);
      RequireGenericControllerRejected(flat);
      auto restored = pattern::Elaborate(flat, "Top");
      Require(
          restored.NodeAt(item.name).model == pattern::ModelKind::kAccessLink &&
              restored.NodeAt(item.name).scope == 0,
          "generic links retain their logical name and kind");
      const auto next = pattern::SerializeIcl(restored);
      Require(next == text,
              "generic export is a chained canonical fixed point");
      text = next;
    }
  }
  for (const std::string type : {"STD_1149_1_2001", "STD_1149_1_2013"}) {
    pattern::Design design;
    design.AddIcl("standard_export.icl",
                  "Module Top {DataInPort enable; AccessLink tap Of " + type +
                      " {BSDLEntity Chip; I {ActiveSignals {enable;}}}}");
    bool rejected = false;
    try {
      pattern::SerializeIcl(pattern::Elaborate(design, "Top"));
    } catch (const std::runtime_error& error) {
      rejected =
          std::string(error.what())
              .find(
                  "unbound IEEE 1149.1 AccessLink: bind the matching BSDL "
                  "before flat export") != std::string::npos;
    }
    Require(rejected, "standard TAP source retains its serialization boundary");
  }
}

std::string ReadPatternFixture(const std::string& path) {
  std::ifstream input("tests/cases/ours/pattern_generation/" + path);
  std::string text;
  Require(input.good() && toolsets::ReadTextStream(input, &text), path);
  return text;
}

void TestUnboundStandardLinkModule() {
  const auto bsdl = ReadPatternFixture("access_link/simple.bsdl");
  for (const std::string revision : {"STD_1149_1_2001", "STD_1149_1_2013"}) {
    pattern::Design source;
    source.AddIcl("links.icl",
                  "NameSpace N; Module Top { Attribute flag; "
                  "AccessLink /* header */ port Of " +
                      revision +
                      " { BSDLEntity AccessProbe; IJTAG_ON { "
                      "ActiveSignals { enable; bus[3:0]; } } } }");
    const auto text =
        pattern::SerializeIcl(pattern::Elaborate(source, "N::Top"));
    pattern::Design flat;
    flat.AddIcl("links.flat.icl", text);
    const auto netlist = pattern::Elaborate(flat, "N::Top");
    Require(netlist.NodeAt("port").model == pattern::ModelKind::kAccessLink &&
                netlist.scopes[0].attributes.count("flag") &&
                text.find("/* header */") != std::string::npos &&
                pattern::SerializeIcl(netlist) == text,
            "standalone unbound link keeps its identity and canonical source");
    bool missing_bsdl = false;
    try {
      pattern::BindAccessLinks(flat, flat.SelectTop("N::Top"));
    } catch (const std::runtime_error& error) {
      missing_bsdl = std::string(error.what())
                         .find("no BSDL model loaded for entity AccessProbe") !=
                     std::string::npos;
    }
    Require(missing_bsdl, "unbound export does not synthesize BSDL semantics");
    flat.AddBsdl("companion.bsdl", bsdl, "AccessProbe");
    const auto links = pattern::BindAccessLinks(flat, flat.SelectTop("N::Top"));
    Require(links.size() == 1 && links[0].name == "port" &&
                links[0].standard == revision &&
                links[0].instructions.size() == 1 &&
                links[0].instructions[0].name == "IJTAG_ON" &&
                links[0].instructions[0].active_signals.size() == 2 &&
                links[0].instructions[0].active_signals[0].text == "enable" &&
                links[0].instructions[0].active_signals[1].text == "bus[3:0]",
            "flat declarations can bind to the supplied instruction model");
  }
}

void TestUnboundStandardLinkReferences() {
  pattern::Design design;
  design.AddIcl("foreign.icl", R"(
    Module Top {
      AccessLink tap Of STD_1149_1_2001 {
        BSDLEntity AccessProbe;
        IJTAG_ON { ScanInterface { /* retain this reference */ absent.client; } }
      }
      AccessLink second Of STD_1149_1_2013 {
        BSDLEntity AnotherEntity;
        IJTAG_ON { ScanInterface { other.client; } }
      }
    })");
  const auto text = pattern::SerializeIcl(pattern::Elaborate(design, "Top"));
  pattern::Design flat;
  flat.AddIcl("foreign.flat.icl", text);
  const auto model = pattern::Elaborate(flat, "Top");
  Require(model.nodes.size() == 2 && model.NodeAt("tap").scope == 0 &&
              model.NodeAt("second").scope == 0 &&
              text.find("absent.client") != std::string::npos &&
              text.find("other.client") != std::string::npos &&
              text.find("AnotherEntity") != std::string::npos &&
              pattern::SerializeIcl(model) == text,
          "unbound references retain their individual link and instance names");
  flat.AddBsdl("companion.bsdl", ReadPatternFixture("access_link/simple.bsdl"),
               "AccessProbe");
  bool missing_instance = false;
  try {
    pattern::BindAccessLinks(flat, flat.SelectTop("Top"));
  } catch (const std::runtime_error& error) {
    missing_instance =
        std::string(error.what()).find("unknown instance absent") !=
        std::string::npos;
  }
  Require(missing_instance,
          "an external BSDL cannot supply a missing ICL instance");
}

void TestImplicitMultiTapModelExport() {
  pattern::Design source;
  source.AddIcl("multiple_implicit.icl",
                ReadPatternFixture("multiple_taps/multiple_implicit.icl"));
  const auto bsdl = ReadPatternFixture("multiple_taps/models.bsdl");
  for (const auto entity : {"ProbeA", "ProbeB"}) {
    source.AddBsdl("models.bsdl", bsdl, entity);
  }
  const auto network = pattern::ElaborateTapNetwork(source, "MultiTapTop");
  const auto text = pattern::SerializeIcl(network.netlist);
  pattern::Design flat;
  flat.AddIcl("implicit.flat.icl", text);
  const auto replay = pattern::ElaborateTapNetwork(flat, "MultiTapTop");
  Require(
      replay.netlist.taps.size() == 2 &&
          replay.netlist.taps.at("tapA").bsdl.entity == "ProbeA" &&
          replay.netlist.taps.at("tapB").bsdl.entity == "ProbeB" &&
          pattern::SerializeIcl(replay.netlist) == text,
      "implicit-reset fixture exports both bound TAPs in canonical flat ICL");
}

void TestGenericAccessLinkDocuments() {
  auto network = [] {
    pattern::Design design;
    design.AddIcl("left.icl",
                  "Module Left {AccessLink ctl Of Generic {left;}}");
    design.AddIcl("right.icl",
                  "Module Right {AccessLink ctl Of Generic {right;}}");
    design.AddIcl("top.icl",
                  "Module Top {Instance left Of Left; "
                  "Instance right Of Right;}");
    RequireGenericControllerRejected(design);
    return pattern::Elaborate(design, "Top");
  }();
  auto copy = network;
  network = {};
  auto text = pattern::SerializeIcl(copy);
  for (int round = 0; round < 3; ++round) {
    auto restored = [&] {
      pattern::Design flat;
      flat.AddIcl("documents.flat.icl", text);
      RequireGenericControllerRejected(flat);
      return pattern::Elaborate(flat, "Top");
    }();
    for (const std::string scope : {"left", "right"}) {
      const auto& node = restored.NodeAt(scope + ".ctl");
      const auto& document =
          *restored.generic_access_link_documents.at(node.ast);
      const auto range = document.Range(node.ast->span());
      const std::string expected = "Of Generic {" + scope + ";}";
      Require(restored.scopes.at(node.scope).path == scope,
              "generic AccessLink retains its logical scope");
      Require(range.end - range.begin >= expected.size() &&
                  document.source().compare(range.end - expected.size(),
                                            expected.size(), expected) == 0,
              scope + ".ctl retains its own generic AccessLink payload");
    }
    const auto next = pattern::SerializeIcl(restored);
    Require(
        next == text,
        "generic source survives copies, destroyed Designs and fake scopes");
    copy = std::move(restored);
    text = next;
  }
}

void TestGenericAccessLinkScale() {
  for (const auto& dimensions : std::vector<std::pair<size_t, size_t>>{
           {1024 * 1024, 1}, {4 * 1024 * 1024, 1}, {4096, 128}}) {
    const auto bytes = dimensions.first;
    const auto instances = dimensions.second;
    const std::string body(bytes, 'v');
    auto network = [&] {
      pattern::Design design;
      std::string source =
          "Module Leaf {AccessLink ctl Of Generic {" + body + "}} Module Top {";
      for (size_t i = 0; i < instances; ++i) {
        source += "Instance child" + std::to_string(i) + " Of Leaf;";
      }
      design.AddIcl("generic_scale.icl", source + "}");
      return pattern::Elaborate(design, "Top");
    }();
    auto text = pattern::SerializeIcl(network);
    size_t rounds = 0, links = 0;
    for (; rounds < 3; ++rounds) {
      auto restored = [&] {
        pattern::Design flat;
        flat.AddIcl("generic_scale.flat.icl", text);
        return pattern::Elaborate(flat, "Top");
      }();
      links = 0;
      for (const auto& node : restored.nodes) {
        if (node.model == pattern::ModelKind::kAccessLink) ++links;
      }
      Require(links == instances &&
                  CountGenericText(text, "Generic {" + body + "}") == links,
              "large and repeated generic payloads retain every byte");
      for (size_t i = 0; i < instances; ++i) {
        const auto scope = "child" + std::to_string(i);
        const auto& node = restored.NodeAt(scope + ".ctl");
        Require(restored.scopes.at(node.scope).path == scope,
                "repeated generic instances retain distinct scope identities");
      }
      const auto next = pattern::SerializeIcl(restored);
      Require(next == text, "large generic exports remain canonical");
      network = std::move(restored);
      text = next;
    }
    std::cout << "generic flat: payload_bytes=" << body.size()
              << " links=" << links << " output_bytes=" << text.size()
              << " rounds=" << rounds << '\n';
  }
}

void TestLegacyPortGroupRoundTrip() {
  for (const std::string members :
       {"si[3:0], so, sel, LaunchEdge, si[1:0]",
        "/* before */ si[3:0] /* after */, so, // between\n"
        "sel, LaunchEdge, si[1:0]"}) {
    pattern::Design design;
    design.AddIcl("port_group_flat.icl",
                  "Module Leaf {PortGroup group {" + members +
                      "} ScanInPort si[3:0]; ScanOutPort so[3:0] {Source si;} "
                      "SelectPort sel; DataInPort LaunchEdge;} "
                      "Module Top {ScanInPort si[7:0]; SelectPort sel; "
                      "Instance left Of Leaf {InputPort si = si[7:4]; "
                      "InputPort sel = sel;} "
                      "Instance right Of Leaf {InputPort si = si[3:0]; "
                      "InputPort sel = sel;}}");
    const auto original = pattern::Elaborate(design, "Top");
    const auto text = pattern::SerializeIcl(original);
    pattern::Design flat;
    flat.AddIcl("port_group.flat.icl", text);
    const auto restored = pattern::Elaborate(flat, "Top");
    Require(pattern::SerializeIcl(restored) == text,
            "valid legacy PortGroups must canonically flatten");
    for (const std::string name : {"left.group", "right.group"}) {
      const auto& before = original.NodeAt(name);
      const auto& after = restored.NodeAt(name);
      Require(before.port_group.size() == after.port_group.size() &&
                  !before.port_group.empty(),
              "canonical group membership is nonempty and complete");
      for (size_t i = 0; i < before.port_group.size(); ++i) {
        const auto& a = before.port_group[i];
        const auto& b = after.port_group[i];
        Require(
            original.nodes.at(a.node).name == restored.nodes.at(b.node).name &&
                a.index == b.index && a.inverted == b.inverted,
            "canonical group endpoint names/indices/order are exact");
      }
      Require(before.kind == "PortGroup" && before.kind == after.kind &&
                  original.scopes[before.scope].path ==
                      restored.scopes[after.scope].path,
              "repeated legacy annotations retain original scope");
    }
  }
}

void TestLegacyPortGroupReviewGuards() {
  pattern::Design design;
  design.AddIcl(
      "group_review.icl",
      "Module Top {DataInPort p[3:0]; PortGroup g {p} DataRegister r;}");
  const auto original = pattern::Elaborate(design, "Top");
  std::string accepted;
  for (int mutation = 0; mutation < 3; ++mutation) {
    auto invalid = original;
    auto& group = invalid.nodes.at(invalid.node_ids.at("g"));
    if (mutation == 0) {
      group.one_hot_sources.push_back(
          {{}, pattern::OneHotSourceKind::kRegister, invalid.node_ids.at("r")});
    }
    if (mutation == 1) group.scan_interface = pattern::ScanInterface{};
    if (mutation == 2) {
      invalid.nodes.at(invalid.node_ids.at("p")).indexed = false;
    }
    bool rejected = false;
    try {
      pattern::SerializeIcl(invalid);
    } catch (const std::runtime_error& error) {
      rejected =
          std::string(error.what()).find("PortGroup") != std::string::npos;
    }
    if (!rejected) {
      accepted += mutation == 0   ? " contributor"
                  : mutation == 1 ? " interface"
                                  : " scalar";
    }
  }
  Require(accepted.empty(), "unrejected malformed annotations:" + accepted);
}

void TestLegacyPortGroupNativeGuards() {
  pattern::Design design;
  design.AddIcl("port_group_guard.icl",
                "Module Leaf {DataInPort p;} Module Top {DataInPort p[3:0]; "
                "PortGroup group {p} Instance child Of Leaf; DataRegister r;}");
  const auto original = pattern::Elaborate(design, "Top");
  for (int mutation = 0; mutation < 13; ++mutation) {
    auto invalid = original;
    auto& node = invalid.nodes.at(invalid.node_ids.at("group"));
    if (mutation == 0) node.port_group.clear();
    if (mutation == 1) node.model = pattern::ModelKind::kPort;
    if (mutation == 2) node.port_group[0].node = invalid.nodes.size();
    if (mutation == 3) node.port_group[0].index = 99;
    if (mutation == 4) node.port_group[0].node = invalid.node_ids.at("child.p");
    if (mutation == 5) node.port_group[0].node = invalid.node_ids.at("r");
    if (mutation == 6) node.port_group[0].node = static_cast<size_t>(-1);
    if (mutation == 7) node.port_group[0].inverted = true;
    if (mutation == 8) node.properties["LaunchEdge"] = {};
    if (mutation == 9) node.attributes["marker"] = std::nullopt;
    if (mutation == 10) node.scope = invalid.scopes.size();
    if (mutation == 11) {
      node.port_group[0].virtual_signal = pattern::VirtualSignal::kGlobalReset;
    }
    if (mutation == 12) {
      invalid.nodes.at(invalid.node_ids.at("p")).kind = "DataRegister";
    }
    bool rejected = false;
    try {
      pattern::SerializeIcl(invalid);
    } catch (const std::runtime_error& error) {
      rejected =
          std::string(error.what()).find("PortGroup") != std::string::npos;
    }
    Require(rejected,
            "malformed legacy group must fail before flat serialization");
  }
  auto misplaced = original;
  misplaced.nodes.at(misplaced.node_ids.at("p")).port_group =
      original.NodeAt("group").port_group;
  bool rejected = false;
  try {
    pattern::SerializeIcl(misplaced);
  } catch (const std::runtime_error& error) {
    rejected = std::string(error.what()).find("PortGroup") != std::string::npos;
  }
  Require(rejected, "non-group nodes cannot silently discard membership");
}

void TestLegacyLaunchEdge() {
  for (bool child : {false, true}) {
    pattern::Design design;
    const std::string leaf =
        "ScanInPort si[3:2]; ScanOutPort so[5:4] {Source ~si; "
        "Enable 1'b1; LaunchEdge /* legacy */ Falling; Attribute marker;}";
    design.AddIcl("legacy_edge.icl",
                  child ? "Module Leaf {" + leaf +
                              "} Module Top {ScanInPort si[1:0]; "
                              "Instance left Of Leaf {InputPort si = si;} "
                              "Instance right Of Leaf {InputPort si = ~si;}}"
                        : "Module Top {" + leaf + "}");
    const auto original = pattern::Elaborate(design, "Top");
    auto text = pattern::SerializeIcl(original);
    for (int round = 0; round < 3; ++round) {
      pattern::Design flat;
      flat.AddIcl("legacy_edge.flat.icl", text);
      const auto restored = pattern::Elaborate(flat, "Top");
      Require(
          pattern::SerializeIcl(restored) == text,
          "legacy launch edge remains canonical across repeated flattening");
      for (const std::string& name :
           child ? std::vector<std::string>{"left.so", "right.so"}
                 : std::vector<std::string>{"so"}) {
        const auto& before = original.NodeAt(name);
        const auto& after = restored.NodeAt(name);
        Require(after.kind == "ScanOutPort" && after.left == 5 &&
                    after.right == 4 && after.attributes.count("marker") &&
                    after.properties.count("LaunchEdge") &&
                    after.inputs.at("Enable").size() == 1 &&
                    after.inputs.at("Enable")[0].constant == '1' &&
                    original.scopes[before.scope].path ==
                        restored.scopes[after.scope].path,
                "launch edge retains vector, signals, Enable, attributes and "
                "scope");
        const auto& source = before.inputs.at("Source");
        const auto& flat_source = after.inputs.at("Source");
        Require(source.size() == flat_source.size(), "source width survives");
        for (size_t bit = 0; bit < source.size(); ++bit) {
          Require(original.nodes.at(source[bit].node).name ==
                          restored.nodes.at(flat_source[bit].node).name &&
                      source[bit].index == flat_source[bit].index &&
                      source[bit].inverted == flat_source[bit].inverted,
                  "source bit order and inversion survive");
        }
        const auto expression = after.properties.at("LaunchEdge");
        const auto& tokens = restored.scopes.at(expression.scope)
                                 .definition.document->driver()
                                 .unit()
                                 .tokens();
        Require(expression.end == expression.begin + 1 &&
                    tokens.at(expression.begin).text == "Falling",
                "restored property retains its actual accepted value");
      }
    }
  }
  pattern::Design design;
  design.AddIcl("legacy_edge_guard.icl",
                "Module Top {ScanInPort si; ScanOutPort so {Source si; "
                "LaunchEdge Falling;} SelectPort sel; "
                "ScanInterface client {Port si; Port so; Port sel;} "
                "Enum E {idle = 1'b0;} Enum Named {LaunchEdge = 1'b1;} "
                "DataInPort data; LogicSignal logic {data;} DataInPort select; "
                "ScanMux mux SelectedBy select {1'b0: si; 1'b1: si;}}");
  const auto original = pattern::Elaborate(design, "Top");
  const auto legitimate = pattern::SerializeIcl(original);
  Require(legitimate.find("LaunchEdge = 1'b1;") != std::string::npos,
          "a legitimate enum member named LaunchEdge remains valid");
  for (const std::string name : {"client", "E", "logic", "mux"}) {
    for (const std::string value : {"Source", "LaunchEdge"}) {
      auto invalid = original;
      invalid.nodes.at(invalid.node_ids.at(name)).properties["LaunchEdge"] =
          original.NodeAt("so").properties.at(value);
      bool rejected = false;
      try {
        pattern::SerializeIcl(invalid);
      } catch (const std::runtime_error& error) {
        rejected =
            std::string(error.what()).find("invalid legacy LaunchEdge") !=
            std::string::npos;
      }
      Require(rejected, name + " must not silently discard a launch property");
    }
  }
  for (int mutation = 0; mutation < 5; ++mutation) {
    auto invalid = original;
    auto& node = invalid.nodes.at(invalid.node_ids.at("so"));
    auto& expression = node.properties.at("LaunchEdge");
    if (mutation == 0) --expression.end;
    if (mutation == 1) expression = node.properties.at("Source");
    if (mutation == 2) node.kind = "DataOutPort";
    if (mutation == 3) {
      expression.begin = expression.end = static_cast<size_t>(-1);
    }
    if (mutation == 4) expression.scope = invalid.scopes.size();
    bool rejected = false;
    try {
      pattern::SerializeIcl(invalid);
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("invalid legacy LaunchEdge") !=
                 std::string::npos;
    }
    Require(rejected,
            "malformed launch property must not be coerced to Falling");
  }
}

void TestEmptyControlOutputs() {
  for (const std::string kind :
       {"ToSelectPort", "ToCaptureEnPort", "ToShiftEnPort", "ToUpdateEnPort",
        "ToTCKPort", "ToResetPort", "ToIRSelectPort", "ToClockPort"}) {
    for (bool child : {false, true}) {
      const std::string body =
          "TCKPort tck; TMSPort tms; ClockPort clock; ScanInPort si; " + kind +
          " out;";
      pattern::Design design;
      design.AddIcl(
          "empty_control.icl",
          child ? "Module Leaf {" + body +
                      "} Module Top {TCKPort tck; TMSPort tms; ClockPort clock;"
                      "Instance leaf Of Leaf {InputPort tck = tck; "
                      "InputPort tms = tms; InputPort clock = clock;}}"
                : "Module Top {" + body + "}");
      const auto original = pattern::Elaborate(design, "Top");
      const auto text = pattern::SerializeIcl(original);
      pattern::Design flat;
      flat.AddIcl("empty_control.flat.icl", text);
      const auto restored = pattern::Elaborate(flat, "Top");
      Require(pattern::SerializeIcl(restored) == text,
              kind + " default is canonical after root/child flattening");
      const auto name = child ? "leaf.out" : "out";
      const auto& before = original.NodeAt(name);
      const auto& after = restored.NodeAt(name);
      Require(
          before.kind == after.kind && original.scopes[before.scope].path ==
                                           restored.scopes[after.scope].path,
          "restored control defaults retain their original scope and kind");
      if (!child) {
        Require(text.find("\n  ScanInPort n7369 {\n  }\n") != std::string::npos,
                "unrelated empty input port retains its existing spelling");
      }
    }
  }
  for (const auto& property : {"Attribute marker;", "Source sel;"}) {
    pattern::Design design;
    design.AddIcl("nonempty_control.icl",
                  "Module Top {SelectPort sel; ToSelectPort out {" +
                      std::string(property) + "}}");
    const auto original = pattern::Elaborate(design, "Top");
    const auto text = pattern::SerializeIcl(original);
    pattern::Design flat;
    flat.AddIcl("nonempty_control.flat.icl", text);
    const auto restored = pattern::Elaborate(flat, "Top");
    Require(pattern::SerializeIcl(restored) == text,
            "nonempty control output bodies survive canonical replay");
    if (std::string(property).find("Attribute") == 0) {
      Require(restored.NodeAt("out").attributes.count("marker") == 1,
              "empty-body fix retains control output attributes");
    } else {
      Require(!restored.NodeAt("out").inputs.at("Source").empty(),
              "empty-body fix retains explicit control output sources");
    }
  }
}

void TestFlatCallbacks() {
  pattern::Design design;
  design.AddIcl("callback_flat.icl", R"(
Module Leaf {
 Parameter owner = "Top";
 Parameter value = 8'b10xx0011;
 DataRegister writable[7:0] {
  WriteCallBack $owner::api save <D> <R> "<D>" $value "a; [b] $c" 3 + 4;
 }
 DataRegister readable[7:0] {
  ReadCallBack ::Top::api load <D> <R>;
  ReadDataSource writable;
 }
}
Module Top {
 Instance first Of Leaf;
 Instance second Of Leaf { Parameter value = 8'b00110011; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design serialized;
  serialized.AddIcl("flat.icl", text);
  const auto restored = pattern::Elaborate(serialized, "Top");
  Require(pattern::SerializeIcl(restored) == text,
          "callback canonical form survives repeated flattening");
  Require(restored.scopes[restored.NodeAt("first.writable").scope].path ==
                  "first" &&
              restored.NodeAt("first.readable").read_callback->name_space ==
                  "::Top::api" &&
              restored.NodeAt("second.writable")
                      .write_callback->arguments[3]
                      .value.data == "00110011" &&
              restored.NodeAt("first.writable")
                      .write_callback->arguments[3]
                      .value.data == "10xx0011",
          "flat callback values and original scopes remain specialized");
}

void TestFlatClockInputKinds() {
  const std::pair<std::string, std::string> legacy_kinds[] = {
      {"n6368696c642e70", "DataOutPort"},
      {"n6368696c642e6e", "ClockPort"},
      {"n6368696c642e6c6561662e70", "DataOutPort"},
      {"n6368696c642e6c6561662e6e", "ClockPort"}};
  for (const std::string binding :
       {"", "InputPort p = root; InputPort n = root_n;",
        "InputPort p = root; InputPort n[1] = root_n[1];"}) {
    pattern::Design design;
    design.AddIcl(
        "flat_clock_kinds.icl",
        "Module Pair { ClockPort p[1:0]; ClockPort n[1:0] { "
        "DifferentialInvOf p; } } Module Wrapper { ClockPort p[1:0]; "
        "ClockPort n[1:0] { DifferentialInvOf p; } Instance leaf Of Pair { "
        "InputPort p = p; InputPort n = n; } } Module Top { "
        "ClockPort root[1:0]; ClockPort root_n[1:0] { DifferentialInvOf root; "
        "} "
        "Instance child Of Wrapper { " +
            binding + " } }");
    const auto original = pattern::Elaborate(design, "Top");
    const auto text = pattern::SerializeIcl(original);
    Require(
        text.find("\n  ClockPort n726f6f74[1:0]") != std::string::npos &&
            text.find("\n  ClockPort n726f6f745f6e[1:0]") != std::string::npos,
        "root clock inputs retain their input declarations");
    auto legacy = text;
    for (const auto& [name, kind] : legacy_kinds) {
      const auto marker = "ToClockPort " + name;
      Require(text.find(marker + "[1:0]") != std::string::npos,
              "internal clock inputs need typed output declarations: " + name);
      const auto at = legacy.find(marker);
      Require(at != std::string::npos, "legacy clock declaration exists");
      legacy.replace(at, marker.size(), kind + " " + name);
    }
    pattern::Design malformed;
    malformed.AddIcl("clock_wrong_kind.icl", legacy);
    bool rejected = false;
    try {
      pattern::Elaborate(malformed, "Top");
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("invalid flat object kind") !=
                 std::string::npos;
    }
    Require(rejected, "flat clock inputs require typed output declarations");
    pattern::Design serialized;
    serialized.AddIcl("clock_flat.icl", text);
    const auto restored = pattern::Elaborate(serialized, "Top");
    Require(pattern::SerializeIcl(restored) == text,
            "typed clock encodings replay unchanged");
    for (const auto& name :
         {"child.p", "child.n", "child.leaf.p", "child.leaf.n"}) {
      Require(restored.NodeAt(name).kind == "ClockPort" &&
                  restored.NodeAt(name).Width() == 2 &&
                  restored.NodeAt(name).inputs.count("Source") ==
                      original.NodeAt(name).inputs.count("Source"),
              "original clock types, widths and missing bindings survive");
    }
  }
}

void TestFlatClockInputPropertyGuards() {
  pattern::Design design;
  design.AddIcl("clock_property_guard.icl",
                "Module Child { ClockPort p; } Module Top { ClockPort root; "
                "Instance child Of Child { InputPort p = root; } }");
  auto text = pattern::SerializeIcl(pattern::Elaborate(design, "Top"));
  for (const std::string property :
       {"FreqMultiplier 2;", "FreqDivider 3;", "Period 10ns;"}) {
    auto changed = text;
    const std::string source = "Source n726f6f74;";
    const auto at = changed.find(source);
    Require(at != std::string::npos, "forwarded clock source exists");
    changed.replace(
        at, source.size(),
        property == "Period 10ns;" ? property : source + " " + property);
    pattern::Design invalid;
    invalid.AddIcl("forged_clock_flat.icl", changed);
    bool rejected = false;
    try {
      pattern::Elaborate(invalid, "Top");
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("flat") != std::string::npos;
    }
    Require(rejected,
            "original clock inputs cannot acquire output frequency semantics");
  }
}

void TestRestoredDataSourceKinds() {
  pattern::Design design;
  design.AddIcl("source_kinds.icl", R"(
Module Leaf {
  TCKPort clock;
  DataOutPort data { Source 1'b0; }
}
Module Top {
  TCKPort clock;
  Instance child Of Leaf { InputPort clock = clock; }
  DataOutPort result { Source child.data; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design valid;
  valid.AddIcl("valid_flat.icl", text);
  const auto flat = pattern::Elaborate(valid, "Top");
  Require(flat.NodeAt("child.clock").kind == "TCKPort" &&
              pattern::SerializeIcl(flat) == text,
          "internal input kinds survive their flat output-port encoding");
  for (const std::string source : {"clock", "child.clock"}) {
    auto changed = original;
    changed.nodes.at(changed.node_ids.at("result")).inputs.at("Source") = {
        {changed.node_ids.at(source), 0}};
    pattern::Design invalid;
    invalid.AddIcl("invalid_flat.icl", pattern::SerializeIcl(changed));
    bool rejected = false;
    try {
      pattern::Elaborate(invalid, "Top");
    } catch (const std::runtime_error& error) {
      rejected =
          std::string(error.what()).find("data signal") != std::string::npos;
    }
    Require(rejected, "restored clock kinds cannot masquerade as data outputs");
  }
}

void TestRestoredHardwareSourceScopes() {
  for (const std::string family :
       {"Data", "Scan", "Clock", "TCK", "Reset", "CaptureEn", "ShiftEn",
        "UpdateEn", "TMS", "TRST"}) {
    const std::string input = family == "Data"   ? "DataInPort"
                              : family == "Scan" ? "ScanInPort"
                                                 : family + "Port";
    const std::string output = family == "Data"   ? "DataOutPort"
                               : family == "Scan" ? "ScanOutPort"
                                                  : "To" + family + "Port";
    const std::string mux = family == "Scan"    ? "ScanMux"
                            : family == "Clock" ? "ClockMux"
                                                : "DataMux";
    const std::string mux_source =
        family == "TCK" || family == "ShiftEn" ? "data" : "incoming";
    const std::string force = family == "Reset" ? "1'b1" : "1'b0";
    const std::string prefix =
        "Module Leaf { " + input +
        " incoming; DataInPort mode; DataInPort data; " + mux +
        " storage SelectedBy mode { 1'b0: " + mux_source + "; 1'b1: " + force +
        "; } " + output + " out { Source incoming; } } Module Middle { " +
        input +
        " incoming; Instance leaf Of Leaf { InputPort incoming = incoming; } " +
        output +
        " out { Source leaf.out; } Alias wrapped = out; } "
        "Module Sink { " +
        input + " ctl; } Module Top { " + input +
        " control; Instance child Of Middle { InputPort incoming = control; } "
        "Alias wrapped = child.out; ";
    for (const std::string source : {"control", "child.out", "wrapped"}) {
      pattern::Design design;
      design.AddIcl("restored_scope.icl",
                    prefix + "Instance sink Of Sink { InputPort ctl = " +
                        source + "; } }");
      const auto original = pattern::Elaborate(design, "Top");
      const auto text = pattern::SerializeIcl(original);
      pattern::Design flat;
      flat.AddIcl("valid_flat.icl", text);
      Require(
          pattern::SerializeIcl(pattern::Elaborate(flat, "Top")) == text,
          "local inputs and direct-child outputs retain original/flat scope");
      if (source != "child.out") continue;
      for (const std::string driver :
           {"child.incoming", "child.leaf.incoming", "child.leaf.storage",
            "child.leaf.out", "child.wrapped"}) {
        auto changed = original;
        changed.nodes.at(changed.node_ids.at("sink.ctl"))
            .inputs.at("Source")[0] = {changed.node_ids.at(driver), 0};
        pattern::Design altered;
        altered.AddIcl("altered_scope.icl", pattern::SerializeIcl(changed));
        bool rejected = false;
        try {
          pattern::Elaborate(altered, "Top");
        } catch (const std::runtime_error& error) {
          const std::string message = error.what();
          rejected = message.find("reference scope") != std::string::npos ||
                     message.find("hierarchical source") != std::string::npos;
        }
        Require(rejected, "restored hardware scope must reject " + family +
                              " source " + driver);
      }
    }
  }
  pattern::Design vectors;
  vectors.AddIcl(
      "vector_scope.icl",
      "Module Leaf { DataInPort incoming[1:0]; DataOutPort out[1:0] { "
      "Source incoming; } } Module Sink { DataInPort ctl[1:0]; } "
      "Module Top { DataInPort control[1:0]; Instance child Of Leaf { "
      "InputPort incoming = control; } Instance sink Of Sink { "
      "InputPort ctl[1] = child.out[1]; } }");
  const auto partial = pattern::Elaborate(vectors, "Top");
  pattern::Design flat;
  const auto text = pattern::SerializeIcl(partial);
  flat.AddIcl("partial_flat.icl", text);
  Require(pattern::SerializeIcl(pattern::Elaborate(flat, "Top")) == text &&
              partial.NodeAt("sink.ctl").inputs.at("Source")[1].constant == '?',
          "partial child-output bindings preserve holes and scope");
  for (size_t offset : {0u, 1u}) {
    auto mixed = partial;
    auto& bits =
        mixed.nodes.at(mixed.node_ids.at("sink.ctl")).inputs.at("Source");
    bits[offset] = {mixed.node_ids.at("child.incoming"),
                    static_cast<int64_t>(1 - offset)};
    pattern::Design altered;
    altered.AddIcl("mixed_scope.icl", pattern::SerializeIcl(mixed));
    bool rejected = false;
    try {
      pattern::Elaborate(altered, "Top");
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("reference scope") !=
                 std::string::npos;
    }
    Require(rejected,
            "each restored vector lane checks actual reference scope");
  }
}

void TestEmptyDataRegisterRoundTrip() {
  pattern::Design design;
  design.AddIcl("empty-register.icl", R"(
Module Leaf { DataRegister empty[7:0]; }
Module Top {
  DataRegister scalar;
  DataRegister tagged[1:0] { Attribute purpose = "history"; }
  Instance child Of Leaf;
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text &&
              flat.NodeAt("child.empty").Width() == 8 &&
              flat.NodeAt("scalar").Width() == 1 &&
              flat.NodeAt("tagged").attributes.count("purpose"),
          "empty registers retain identity and attribute bodies on replay");
}

void TestHierarchyRoundTrip() {
  pattern::Design design;
  design.AddIcl("hierarchy.icl", R"(
Module Leaf {
  Parameter W = 4;
  ResetPort reset { ActivePolarity 0; }
  ScanInPort si;
  ScanRegister r[$W-1:0] { ScanInSource si; ResetValue 0; }
  LogicSignal active { r == 1; }
  ScanOutPort so { Source r[0]; }
}
Module Top {
  ScanInPort si;
  ResetPort reset;
  ScanOutPort so { Source b.so; }
  Instance a Of Leaf { InputPort si = si; }
  Instance b Of Leaf { Parameter W = 8; InputPort si = a.so; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  const icl::ParsedDocument parsed(text);
  Require(parsed.ok(), "flat ICL parses with the shared frontend");
  for (const auto& declaration : parsed.declarations()) {
    Require(declaration.kind != "Instance", "flat ICL contains no instances");
  }
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "flat ICL is byte stable on reimport");
  Require(flat.nodes.size() == original.nodes.size() &&
              flat.scopes.size() == original.scopes.size(),
          "original object and binding identities survive flattening");
  Require(flat.NodeAt("a.r").Width() == 4 && flat.NodeAt("b.r").Width() == 8,
          "parameter specializations survive flattening");
  const auto& reset = *flat.NodeAt("a.r").reset;
  Require(flat.nodes[reset.node].name == "a.reset" && reset.inverted,
          "per-register local reset domain and polarity survive flattening");
  const std::string pdl = R"(iProcsForModule Leaf
 iProc run {} { iWrite r $W; iApply }
 iCall a.run
 iCall b.run
)";
  pattern::Runtime before(design, original), after(flat_design, flat);
  before.Execute("original.pdl", pdl);
  after.Execute("original.pdl", pdl);
  before.Finish();
  after.Finish();
  Require(before.operations().size() == after.operations().size(),
          "same original PDL runs on flat ICL");
  for (size_t i = 0; i < before.operations().size(); ++i) {
    Require(
        before.operations()[i].command == after.operations()[i].command &&
            before.operations()[i].arguments == after.operations()[i].arguments,
        "flat PDL binding preserves original targets and parameter values");
  }
}
void TestPropertiesAndNames() {
  pattern::Design design;
  design.AddIcl("properties.icl", R"(
NameSpace vendor;
Module Leaf {
  Parameter TAG = "instrument";
  Attribute leaf_tag = $TAG;
  DataInPort a[1:0] { Attribute pin_tag = $TAG; }
  DataOutPort q[1:0] { Source a; }
}
Module Top {
  Attribute top_tag = "test";
  DataInPort n612e61;
  ScanInPort si;
  Enum Modes { off = 2'b00; on = 2'b11; }
  ScanRegister ctrl[1:0] { ScanInSource si; RefEnum Modes; ResetValue off; }
  Instance a Of Leaf { InputPort a = ctrl; }
  Alias status[1:0] = a.q { iApplyEndState 2'b01; Attribute note = "alias"; }
  ScanMux route SelectedBy ctrl[0] { 1'b0: si; 1'b1: ctrl[0]; }
  ScanOutPort so { Source route; }
  LogicSignal parity { ^ctrl; }
  LogicSignal same { ctrl == on; }
}
)");
  const auto original = pattern::Elaborate(design, "vendor::Top");
  const auto first = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", first);
  const auto flat = pattern::Elaborate(flat_design, "vendor::Top");
  Require(pattern::SerializeIcl(flat) == first,
          "enum, aliases, mux, logic and attributes are canonical");
  Require(flat.NodeAt("a.a").name != flat.NodeAt("n612e61").name,
          "encoded names cannot collide with original user names");
  Require(flat.NodeAt("ctrl").constants.at("ResetValue").data == "00" &&
              flat.NodeAt("status").constants.at("iApplyEndState").data == "01",
          "enumerated reset and alias end-state values survive");
  Require(flat.NodeAt("route").choices[1].codes[0].data == "1",
          "mux selection survives");
  const auto ones = [](const pattern::BitReference&) { return '1'; };
  Require(pattern::EvaluateLogic(flat.NodeAt("parity"), ones) == '0' &&
              pattern::EvaluateLogic(flat.NodeAt("same"), ones) == '1',
          "compiled logic retains its truth table");
}

void TestUnconnectedInputs() {
  pattern::Design design;
  design.AddIcl("inputs.icl", R"(
Module Leaf {
  DataInPort data[3:0];
  DataInPort unused;
  ResetPort reset;
  ScanInPort si;
  ScanRegister r { ScanInSource si; }
}

Module Top {
  ScanInPort si;
  Instance a Of Leaf { InputPort si = si; InputPort data[1:0] = 2'b10; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design design_flat;
  design_flat.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(design_flat, "Top");
  Require(pattern::SerializeIcl(flat) == text, "disconnected inputs replay");
  Require(flat.NodeAt("a.unused").inputs.empty(),
          "unconnected stays unconnected");
  const auto& data = flat.NodeAt("a.data").inputs.at("Source");
  Require(data[0].constant == '?' && data[1].constant == '?' &&
              data[2].constant == '1' && data[3].constant == '0',
          "partial input mapping keeps missing bits separate from X");
  Require(flat.NodeAt("a.reset").inputs.at("Source")[0].virtual_signal ==
              pattern::VirtualSignal::kGlobalReset,
          "implicit reset remains virtual");
}

void TestNamespaceBinding() {
  pattern::Design design;
  design.AddIcl("namespaces.icl", R"(
Module Unused { Parameter U = 5; }
NameSpace vendor1;
Module Leaf { Parameter V = 3; ScanInPort si;
  ScanRegister r[7:0] { ScanInSource si; } }
NameSpace vendor2;
Module Leaf { Parameter V = 7; ScanInPort si;
  ScanRegister r[7:0] { ScanInSource si; } }
NameSpace;
Module Top {
  Parameter V = 9;
  Attribute flag;
  ScanInPort si;
  ScanRegister root[7:0] { ScanInSource si; }
  Instance a Of vendor1::Leaf { InputPort si = si; }
  Instance b Of vendor2::Leaf { InputPort si = si; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "namespace metadata is canonical");
  const std::string pdl = R"(iProcsForModule Top
iProc root_run {} { iWrite root $V; iApply }
iCall root_run
iProcsForModule vendor1::Leaf
iProc run {} { iWrite r $V; iApply }
iCall a.run
iProc run {} { iWrite r [expr {$V+1}]; iApply }
iCall a.run
iProcsForModule vendor2::Leaf
iProc run {} { iWrite r $V; iApply }
iCall b.run
iProcsForModule Unused
iProc dormant {} { iNote $U }
)";
  pattern::Runtime before(design, original), after(flat_design, flat);
  before.Execute("binding.pdl", pdl);
  after.Execute("binding.pdl", pdl);
  before.Finish();
  after.Finish();
  Require(before.operations().size() == 8 && after.operations().size() == 8,
          "root and child procedures run before and after overrides");
  for (size_t i = 0; i < before.operations().size(); ++i) {
    Require(before.operations()[i].arguments == after.operations()[i].arguments,
            "qualified bindings preserve procedure parameters on replay");
  }
}

std::string WithMetadata(const std::string& body, const std::string& nodes,
                         const std::string& scopes = R"([["","Top",[],[]]])",
                         const std::string& contributors = "") {
  const std::string json =
      "{\"version\":1,\"modules\":[[\"Top\",[]]],"
      "\"scopes\":" +
      scopes + ",\"nodes\":" + nodes +
      (contributors.empty() ? ""
                            : ",\"instance_contributors\":" + contributors) +
      "}";
  std::string quoted;
  for (char c : json) {
    if (c == '"' || c == '\\') quoted += '\\';
    quoted += c;
  }
  return "Module Top { Attribute " +
         std::string(pattern::kFlatOriginAttribute) + " = \"" + quoted +
         "\"; " + body + " }";
}

void TestRestoredUnboundStandardLinkNames() {
  pattern::Design design;
  design.AddIcl(
      "mapped.icl",
      WithMetadata(
          "AccessLink n746170 Of STD_1149_1_2001 { "
          "BSDLEntity Chip; I { ActiveSignals {enable;} } }",
          R"([["n746170","tap",0,"AccessLink",false,null,[],false]])"));
  const auto original = pattern::Elaborate(design, "Top");
  Require(original.node_ids.count("tap"), "source has a restored link name");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat;
  flat.AddIcl("mapped.flat.icl", text);
  const auto replay = pattern::Elaborate(flat, "Top");
  Require(replay.node_ids.count("tap") && !replay.node_ids.count("n746170"),
          "a restored standard link keeps its logical identity after export");
  Require(
      text.find("AccessLink n746170") != std::string::npos &&
          text.find("enable;") != std::string::npos &&
          pattern::SerializeIcl(replay) == text,
      "canonical export preserves the physical declaration and its references");
}

void TestIndependentResetDomains() {
  pattern::Design design;
  design.AddIcl("resets.icl", R"(
Module Leaf {
  ResetPort reset;
  ScanInPort si;
  ScanRegister r { ScanInSource si; ResetValue 0; }
}
Module Top {
  ResetPort reset_a;
  ResetPort reset_b;
  ScanInPort si;
  Instance a Of Leaf { InputPort si = si; InputPort reset = reset_a; }
  Instance b Of Leaf { InputPort si = si; InputPort reset = reset_b; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "independent reset domains survive flat-module ambiguity");
  Require(flat.NodeAt("a.r").reset->node != flat.NodeAt("b.r").reset->node,
          "separate reset domains remain separate");
}

void TestInvalidMetadata() {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {WithMetadata("Enum n65 { off = 1'b0; } DataInPort n61;",
                    R"([["n65","e",0,"Enum",false,null,[],false],
                        ["n61","a",0,"DataInPort",false,
                         ["n65","0",false,0],[],false]])"),
       "non-signal reset reference"},
      {WithMetadata("DataOutPort n61 { Source 1'bx; }",
                    R"([["n61","a",0,"DataOutPort",false,null,
                        [["Source",0,1,false,false],
                         ["Source",0,2,false,false]],false]])"),
       "duplicate virtual connection"},
      {WithMetadata("DataOutPort n61 { Source 1'bx; }",
                    R"([["n61","a",0,"DataOutPort",false,null,
                        [["Source",0,0,false,false]],false]])"),
       "empty special connection"},
      {WithMetadata("ResetPort n61;",
                    R"([["n61","a",0,"ResetPort",false,null,[],true]])"),
       "polarity contradicts ICL"},
      {WithMetadata("ScanInPort n61; ScanRegister n72 { ScanInSource n61; "
                    "ResetValue 0; }",
                    R"([["n61","a",0,"ScanInPort",false,null,[],false],
                        ["n72","r",0,"ScanRegister",false,null,[],false]])"),
       "missing register reset association"},
      {"Module Top { DataInPort a { Attribute " +
           std::string(pattern::kFlatOriginAttribute) + " = \"ignored\"; } }",
       "reserved metadata on a node"}};
  std::string failures;
  for (const auto& item : cases) {
    try {
      pattern::Design design;
      design.AddIcl("malformed.icl", item.first);
      pattern::Elaborate(design, "Top");
      failures += item.second + "; ";
    } catch (const std::exception& error) {
      std::cout << "Rejected " << item.second << ": " << error.what() << '\n';
    }
  }
  Require(failures.empty(), "accepted malformed metadata: " + failures);
}

void TestScanInterfaces() {
  // IEEE 1687-2014 ScanInterface parallel-client example, completed with TDRs.
  pattern::Design design;
  design.AddIcl("interfaces.icl", R"(
Module Leaf {
  ScanInPort si1;
  ScanInPort si2;
  SelectPort sel;
  ShiftEnPort shift;
  ScanRegister r1[7:0] { ScanInSource si1; }
  ScanRegister r2[5:0] { ScanInSource si2; }
  ScanOutPort so1 { Source r1[0]; }
  ScanOutPort so2 { Source r2[0]; }
  ScanInterface bus {
    Port sel;
    Chain c1 { Attribute first; Port si1; Port so1; DefaultLoadValue 8'hda; }
    Chain c2 { Port si2; Port so2; DefaultLoadValue 6'b001001; }
  }
}
Module Top {
  ScanInPort si;
  ShiftEnPort shift;
  SelectPort sel;
  Instance a Of Leaf {
    InputPort si1 = si; InputPort si2 = si;
    InputPort shift = shift; InputPort sel = sel;
  }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "interface chains and implicit controls replay");
  const auto& interface = *flat.NodeAt("a.bus").scan_interface;
  Require(interface.kind == pattern::ScanInterfaceKind::kClient &&
              interface.ports.size() == 2 && interface.chains.size() == 2 &&
              interface.chains[0].default_load->data == "11011010" &&
              interface.chains[1].default_load->data == "001001" &&
              interface.chains[0].attributes.count("first"),
          "parallel chains preserve controls, values and attributes");
}
void TestInstanceMetadataValidation() {
  const std::string root = R"(["","Top",[],[]])";
  const auto load = [&](const std::string& scopes) {
    pattern::Design design;
    design.AddIcl("metadata.icl", WithMetadata("", "[]", scopes));
    return pattern::Elaborate(design, "Top");
  };
  const auto old = load("[" + root + "]");
  Require(old.scopes[0].instance_attributes.empty() &&
              old.scopes[0].broadcast_interfaces.empty(),
          "earlier four-field scope metadata remains readable");
  const auto addressed =
      load("[" + root + R"(,["child","Top",[],[],[],[false,true,"1000"]]])");
  Require(addressed.scopes[1].address_value &&
              addressed.scopes[1].address_value->data == "1000",
          "numeric address metadata retains its value");
  const auto text = pattern::SerializeIcl(addressed);
  pattern::Design replay;
  replay.AddIcl("replay.icl", text);
  Require(pattern::SerializeIcl(pattern::Elaborate(replay, "Top")) == text,
          "address metadata replay is canonical");
  const std::vector<std::pair<std::string, std::string>> invalid = {
      {R"([["","Top",[],[],[],null]])", "root cannot"},
      {R"([["","Top",[],[],[]]])", "scope fields"},
      {"[" + root + R"(,["child","Top",[],[],[],null,[]]])",
       "empty flat broadcast"},
      {"[" + root + R"(,["child","Top",[],[],[],null,["a.b"]]])",
       "invalid flat broadcast"},
      {"[" + root + R"(,["child","Top",[],[],[],null,["a","a"]]])",
       "invalid flat broadcast"},
      {"[" + root + R"(,["child","Top",[],[],[["a",null],["a",null]],null]])",
       "scope attribute"},
      {"[" + root + R"(,["child","Top",[],[],[["bad.name",null]],null]])",
       "scope attribute"},
      {"[" + root + R"(,["child","Top",[],[],[],[true,false,"8"]]])",
       "must be numeric"},
      {"[" + root + R"(,["child","Top",[],[],[],[false,true,"2"]]])",
       "parameter value"}};
  for (const auto& item : invalid) {
    bool rejected = false;
    try {
      load(item.first);
    } catch (const std::runtime_error& error) {
      rejected = true;
      Require(std::string(error.what()).find(item.second) != std::string::npos,
              "unexpected metadata error: " + std::string(error.what()));
    }
    Require(rejected, "malformed instance metadata must be rejected");
  }
}

void TestInstanceAttributeReplay() {
  pattern::Design design;
  design.AddIcl("instance_attributes.icl", R"(
Module Leaf {
  Parameter VALUE = 3;
  Attribute label = "module";
  DataOutPort result { Source 1'b0; }
}
Module Top {
  Parameter VALUE = 9;
  Instance child Of Leaf {
    Attribute label = "instance";
    Attribute enclosing = $VALUE;
    Attribute flag;
  }
  Instance sibling Of Leaf;
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  const auto& child = flat.scopes.at(flat.NodeAt("child.result").scope);
  const auto& sibling = flat.scopes.at(flat.NodeAt("sibling.result").scope);
  Require(
      child.attributes.at("label")->data == "module" &&
          child.instance_attributes.at("label")->data == "instance" &&
          child.instance_attributes.at("enclosing")->AsInteger() == 9 &&
          !child.instance_attributes.at("flag") &&
          sibling.instance_attributes.empty(),
      "flat replay preserves per-instance attributes and parent evaluation");
  Require(pattern::SerializeIcl(flat) == text,
          "instance attribute metadata is byte stable");
}

void TestInstanceBroadcastInterfaces() {
  const std::string head = R"(
Module Leaf {
  ScanInPort si; ScanOutPort so {Source si;} SelectPort sel;
  ScanInterface A {Port si; Port so; Port sel;}
  ScanInterface B {Port si; Port so; Port sel;}
}
Module Top {
  SelectPort pick;
  Instance left Of Leaf { InputPort sel = pick;
)";
  const std::string tail = "} Instance right Of Leaf {InputPort sel = pick;} }";
  const auto load = [](const std::string& source) {
    pattern::Design design;
    design.AddIcl("broadcast.icl", source);
    return pattern::Elaborate(design, "Top");
  };
  const auto plain = pattern::SerializeIcl(load(head + tail));
  const auto named =
      load(head + "AllowBroadcastOnScanInterface B, /* gap */ A;" + tail);
  const auto text = pattern::SerializeIcl(named);
  Require(text != plain,
          "a child broadcast declaration survives canonical serialization");
  const auto restored = load(text);
  for (const auto* model : {&named, &restored}) {
    const auto& left = model->scopes.at(model->NodeAt("left.A").scope);
    const auto& right = model->scopes.at(model->NodeAt("right.A").scope);
    Require(left.broadcast_interfaces == std::set<std::string>{"A", "B"} &&
                right.broadcast_interfaces.empty() &&
                model->scopes.front().broadcast_interfaces.empty(),
            "broadcast interface names belong only to the declaring instance");
  }
  Require(pattern::SerializeIcl(restored) == text,
          "broadcast declarations survive repeated flat serialization");
}

void TestLegacyFlatBroadcastProvenance() {
  const auto load = [](const std::string& source) {
    pattern::Design design;
    design.AddIcl("implicit_host.icl", source);
    return pattern::Elaborate(design, "Top");
  };
  const auto model = load(R"(
Module Host { ScanInPort ret; ToSelectPort gate;
  ScanInterface host { Port ret; Port gate; } }
Module Top { Instance c Of Host; }
)");
  const auto fresh = pattern::SerializeIcl(model);
  const std::string marker = R"(,\"broadcast_declarations_known\":true)";
  const auto pos = fresh.find(marker);
  Require(pos != std::string::npos,
          "flat implicit host records that source broadcast declarations were "
          "checked");
  auto legacy = fresh;
  legacy.erase(pos, marker.size());
  const auto old = load(legacy);
  Require(
      !old.broadcast_declarations_known && pattern::SerializeIcl(old) == legacy,
      "re-export of an older flat host cannot certify missing broadcast "
      "declarations");
  const auto restored = load(fresh);
  Require(restored.broadcast_declarations_known &&
              pattern::SerializeIcl(restored) == fresh,
          "new broadcast provenance survives canonical flat replay");
  Require(pattern::SerializeIcl(load("Module Top { DataInPort pin; }"))
                  .find(marker) == std::string::npos,
          "ordinary designs retain their flat encoding");
}

void TestOneHotScanGroups() {
  // Completed/cascaded IEEE 1687-2014 6.4.14 example with vector directions.
  pattern::Design design;
  design.AddIcl("one_hot_scan.icl", R"(
Module Leaf {
  ScanInPort si[1:0];
  DataInPort select;
  ScanOutPort so[1:0] { Source si; Enable select; }
}

Module Top {
  ScanInPort si[1:0];
  DataInPort selects[1:0];
  Instance a Of Leaf { InputPort si = si; InputPort select = selects[0]; }
  Instance b Of Leaf { InputPort si = si; InputPort select = selects[1]; }
  OneHotScanGroup group[1:0] { Port a.so; Port ~b.so; }
  Alias reversed[0:1] = group[0:1];
  OneHotScanGroup nested[0:1] { Port reversed; }
  ScanOutPort so[0:1] { Source nested; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(flat_design, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "cascaded one-hot scan groups replay with inverted vector sources");
  const auto& sources = flat.NodeAt("group").one_hot_sources;
  Require(sources.size() == 2 && sources[0].bits.size() == 2 &&
              flat.nodes[sources[0].bits[0].node].name == "a.so" &&
              sources[0].bits[0].index == 1 && sources[0].bits[1].index == 0 &&
              sources[1].bits[0].inverted && sources[1].bits[1].inverted,
          "all contributors, bit order and inversions survive flattening");
}
void TestAddressedGroupReplay() {
  const std::string path =
      "tests/cases/ours/pattern_generation/addressed_contributors.icl";
  std::ifstream input(path);
  std::string source;
  Require(input.good() && toolsets::ReadTextStream(input, &source),
          "read addressed contributor fixture");
  pattern::Design design;
  design.AddIcl(path, source);
  for (const std::string top :
       {"RegisterContribution", "InstanceContribution"}) {
    const auto original = pattern::Elaborate(design, top);
    Require(original.NodeAt("wide").one_hot_sources.size() == 1,
            "addressed contributors must have real bit connections");
    const auto text = pattern::SerializeIcl(original);
    pattern::Design replay;
    replay.AddIcl("flat.icl", text);
    const auto flat = pattern::Elaborate(replay, top);
    Require(pattern::SerializeIcl(flat) == text,
            "addressed contributors replay byte identically");
    const std::string name = top == "RegisterContribution" ? "r" : "child.r";
    Require(flat.NodeAt(name).constants.at("AddressValue").data == "1",
            "register address survives flat replay");
    Require(flat.NodeAt(name).inputs.count("WriteDataSource"),
            "addressed register has an implicit write-data source");
    const auto& write_data = flat.NodeAt(name).inputs.at("WriteDataSource");
    Require(write_data.size() == 8 && write_data.front().index == 7 &&
                write_data.back().index == 0 &&
                flat.nodes[write_data[0].node].name ==
                    (top == "RegisterContribution" ? "data" : "child.data"),
            "addressed register consumes its own module logical data bus");
    Require(flat.NodeAt("wide").OneHotSourceBit(0, 0).constant == 'x' &&
                flat.NodeAt("wide").OneHotSourceBit(0, 15).index == 0,
            "addressed contributors preserve padding and bit order");
    pattern::Runtime before(design, original), after(replay, flat);
    const std::string pdl = "iWrite " + name + " 0x96\niApply\n";
    before.Execute("source.pdl", pdl);
    after.Execute("source.pdl", pdl);
    before.Finish();
    after.Finish();
    Require(
        before.operations().size() == after.operations().size() &&
            before.operations()[0].arguments == after.operations()[0].arguments,
        "original PDL targets still bind on the flat addressed netlist");
  }
  const auto original = pattern::Elaborate(design, "MixedContribution");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design replay;
  replay.AddIcl("mixed_flat.icl", text);
  Require(pattern::SerializeIcl(
              pattern::Elaborate(replay, "MixedContribution")) == text,
          "width-sorted nested registers replay canonically");
  const auto split = pattern::Elaborate(design, "SplitContribution");
  const auto split_text = pattern::SerializeIcl(split);
  pattern::Design split_replay;
  split_replay.AddIcl("split_flat.icl", split_text);
  const auto flat_split = pattern::Elaborate(split_replay, "SplitContribution");
  Require(pattern::SerializeIcl(flat_split) == split_text,
          "mixed register/instance contributors replay canonically");
  const auto& bits = flat_split.NodeAt("child.r").inputs.at("WriteDataSource");
  Require(bits.size() == 8 &&
              bits[0].node == flat_split.node_ids.at("child.zfirst") &&
              bits[0].index == 3 && bits[3].index == 0 &&
              bits[4].node == flat_split.node_ids.at("child.asecond") &&
              bits[4].index == 0 && bits[7].index == 3,
          "register loads rightmost bits across declaration-ordered ports");
  const auto& outputs = flat_split.NodeAt("wide").one_hot_sources[1];
  Require(outputs.kind == pattern::OneHotSourceKind::kInstance &&
              outputs.bits.size() == 8 &&
              outputs.bits[0].node == flat_split.node_ids.at("child.zupper") &&
              outputs.bits[0].index == 3 &&
              outputs.bits[4].node == flat_split.node_ids.at("child.alower") &&
              outputs.bits[4].index == 0 && outputs.bits[7].index == 3,
          "instance contributes logicalDataOut in declaration order");
}

void TestInstanceContributorMetadata() {
  const std::string scopes = R"([["","Top",[],[]],["child","Top",[],[]]])";
  const std::string nodes =
      R"([["n67","g",0,"OneHotDataGroup",false,null,[],false],
          ["n6368696c642e6f","child.o",1,"DataOutPort",false,null,[],false]])";
  const std::string body =
      "DataOutPort n6368696c642e6f[1:0] { Source 2'b00; Enable 1'b1; } "
      "OneHotDataGroup n67[1:0] { Port n6368696c642e6f; }";
  for (const std::string contributors :
       {R"([["g",0,""]])", R"([["g",1,"child"]])",
        R"([["g",0,"child"],["g",0,"child"]])", R"([["child.o",0,"child"]])",
        R"([["g",0,"missing"]])"}) {
    bool rejected = false;
    try {
      pattern::Design design;
      design.AddIcl("invalid_origin.icl",
                    WithMetadata(body, nodes, scopes, contributors));
      pattern::Elaborate(design, "Top");
    } catch (const std::exception&) {
      rejected = true;
    }
    Require(rejected, "invalid instance contributor metadata is rejected");
  }
  for (const std::string reference :
       {"~n6368696c642e6f", "n6368696c642e6f[0:1]", "n6368696c642e6f[0]"}) {
    bool rejected = false;
    try {
      pattern::Design design;
      design.AddIcl(
          "mismatched_origin.icl",
          WithMetadata(
              "DataOutPort n6368696c642e6f[1:0] { Source 2'b00; Enable 1'b1; } "
              "OneHotDataGroup n67[1:0] { Port " +
                  reference + "; }",
              nodes, scopes, R"([["g",0,"child"]])"));
      pattern::Elaborate(design, "Top");
    } catch (const std::exception& error) {
      rejected = std::string(error.what()).find("contributor conflicts") !=
                 std::string::npos;
    }
    Require(rejected,
            "flat instance contribution must match complete logicalDataOut");
  }
}

void TestFlatAddressBudget() {
  std::string scopes = R"([["","Top",[],[]]])";
  scopes.pop_back();
  const std::string address(1048576, '0');
  for (size_t i = 0; i < 5; ++i) {
    scopes += ",[\"c" + std::to_string(i) +
              "\",\"Top\",[],[],[],[false,true,\"" + address + "\"]]";
  }
  scopes += "]";
  bool rejected = false;
  try {
    pattern::Design design;
    design.AddIcl("flat_address_budget.icl", WithMetadata("", "[]", scopes));
    pattern::Elaborate(design, "Top");
  } catch (const std::exception& error) {
    rejected = std::string(error.what()).find("address constant bit limit") !=
               std::string::npos;
  }
  Require(rejected, "flat metadata cannot bypass retained address limits");
}

void TestOneHotDataGroups() {
  pattern::Design design;
  design.AddIcl("one_hot_data.icl", R"(
Module Producer {
  DataInPort d[7:0]; DataInPort en;
  DataOutPort raw[7:0] { Source d; Enable en; }
}
Module Leaf {
  DataInPort d[7:0]; DataInPort en;
  Instance producer Of Producer { InputPort d = d; InputPort en = en; }
  DataOutPort raw[7:0] { Source producer.raw; }
  DataOutPort forwarded[7:0] { Source producer.raw; }
}
Module Top {
  DataInPort d[7:0]; DataInPort en;
  Instance child Of Leaf { InputPort d = d; InputPort en = en; }
  OneHotDataGroup g[15:0] { Port child.raw[3]; Port child.forwarded; Port ~child.raw[0:7]; }
  OneHotDataGroup cascaded[0:31] { Port g; }
  DataOutPort observed[0:31] { Source cascaded; }
}
)");
  const auto original = pattern::Elaborate(design, "Top");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design replay;
  replay.AddIcl("flat.icl", text);
  const auto flat = pattern::Elaborate(replay, "Top");
  Require(pattern::SerializeIcl(flat) == text,
          "one-hot data groups replay byte identically");
  const auto& sources = flat.NodeAt("g").one_hot_sources;
  bool scalar = false, forwarded = false, reversed = false;
  for (const auto& contributor : sources) {
    const auto& source = contributor.bits;
    const auto name = flat.nodes[source[0].node].name;
    scalar |= source.size() == 1 && name == "child.raw" && source[0].index == 3;
    forwarded |= source.size() == 8 && name == "child.forwarded";
    reversed |= source.size() == 8 && name == "child.raw" &&
                source[0].inverted && source[0].index == 0;
  }
  Require(sources.size() == 3 && scalar && forwarded && reversed &&
              flat.NodeAt("cascaded").one_hot_sources[0].bits.size() == 16,
          "short source widths, inversions and cascades survive flattening");
}

void TestSegmentedPortRoundTrip() {
  for (const auto& ports : std::vector<std::string>{
           "DataInPort p[0] { Attribute tag = \"low\"; } "
           "DataInPort p[1] { Attribute tag = \"high\"; }",
           "DataInPort p[0:1] { Attribute tag = \"low\"; } "
           "DataInPort p[2:3] { Attribute tag = \"high\"; }",
           "Enum LowNames { Lo=1'b0; } Enum HighNames { Hi=1'b1; } "
           "DataInPort p[0] { RefEnum LowNames; Attribute tag = \"low\"; } "
           "DataInPort p[1] { RefEnum HighNames; Attribute tag = \"high\"; } "
           "ToClockPort ck[1] { Period 10ns; } "
           "ToClockPort ck[0] { Period 20ns; }"}) {
    const bool ascending = ports.find("0:1") != std::string::npos;
    pattern::Design design;
    design.AddIcl("segments.icl",
                  "Module Top {" + ports + "DataOutPort out[" +
                      (ascending ? std::string("3") : std::string("1")) +
                      ":0] { Source p; } }");
    const auto original = pattern::Elaborate(design, "Top");
    const auto text = pattern::SerializeIcl(original);
    pattern::Design replay;
    replay.AddIcl("flat.icl", text);
    const auto flat = pattern::Elaborate(replay, "Top");
    Require(pattern::SerializeIcl(flat) == text,
            "grouped function identities round-trip canonically without new "
            "metadata");
    const auto before = original.ResolveSignal("p");
    const auto after = flat.ResolveSignal("p");
    Require(before.size() == after.size(),
            "restored group width matches source");
    for (size_t i = 0; i < before.size(); ++i) {
      const auto& a = original.nodes[before[i].node];
      const auto& b = flat.nodes[after[i].node];
      Require(a.name == b.name && before[i].index == after[i].index &&
                  a.kind == b.kind &&
                  a.attributes.at("tag")->data == b.attributes.at("tag")->data,
              "restored fragments keep actual index/type/attribute identity");
      Require(a.enumeration.has_value() == b.enumeration.has_value(),
              "fragment enum membership survives restoration");
      if (a.enumeration) {
        Require(original.nodes[*a.enumeration].name ==
                    flat.nodes[*b.enumeration].name,
                "different fragment enum tables keep their identities");
      }
    }
  }
}

void TestSegmentedMetadataGuards() {
  const std::vector<std::string> cases = {
      WithMetadata(
          "DataInPort n705b315d[1];",
          R"([["n705b315d","p[1]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata("DataInPort n705b315d[0]; DataInPort n705b305d[0];",
                   R"([["n705b315d","p[1]",0,"DataInPort",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata(
          "DataInPort n705b30315d[1]; DataInPort n705b305d[0];",
          R"([["n705b30315d","p[01]",0,"DataInPort",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata("ScanInPort n7369; ScanRegister n705b315d[1] { "
                   "ScanInSource n7369; } DataInPort n705b305d[0];",
                   R"([["n7369","si",0,"ScanInPort",false,null,[],false],
          ["n705b315d","p[1]",0,"ScanRegister",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata(
          "DataInPort n705b313a305d[1:0]; DataInPort n705b305d[0];",
          R"([["n705b313a305d","p[1:0]",0,"DataInPort",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata("DataInPort n705b325d[2]; DataInPort n705b305d[0];",
                   R"([["n705b325d","p[2]",0,"DataInPort",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata(
          "DataInPort n705b313a305d[1:0]; DataInPort n705b323a335d[2:3];",
          R"([["n705b313a305d","p[1:0]",0,"DataInPort",false,null,[],false],
          ["n705b323a335d","p[2:3]",0,"DataInPort",false,null,[],false]])"),
      WithMetadata(
          "DataInPort n70; DataInPort n705b315d[1]; DataInPort n705b305d[0];",
          R"([["n70","p",0,"DataInPort",false,null,[],false],
          ["n705b315d","p[1]",0,"DataInPort",false,null,[],false],
          ["n705b305d","p[0]",0,"DataInPort",false,null,[],false]])")};
  const std::vector<std::string> errors = {"invalid segmented port identity",
                                           "invalid segmented port function",
                                           "invalid segmented port function",
                                           "invalid segmented port function",
                                           "overlapping port functions",
                                           "must be contiguous",
                                           "direction conflict",
                                           "invalid segmented port identity"};
  for (size_t i = 0; i < cases.size(); ++i) {
    bool rejected = false;
    try {
      pattern::Design design;
      design.AddIcl("bad_segments.icl", cases[i]);
      pattern::Elaborate(design, "Top");
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find(errors[i]) != std::string::npos;
    }
    Require(rejected,
            "forged group identities must preserve strict metadata validation");
  }
}

void TestChildInputDefaultBindings() {
  for (bool fragmented : {false, true}) {
    for (const std::string binding : {"InputPort p=pin;", "InputPort p=~pin;",
                                      "InputPort p[3]=pin[0];", ""}) {
      pattern::Design design;
      const auto ports = fragmented
                             ? "DataInPort p[3:2] {DefaultLoadValue 2'b10;} "
                               "DataInPort p[1:0] {DefaultLoadValue 2'b01;} "
                             : "DataInPort p[3:0] {DefaultLoadValue 4'b1001;} ";
      design.AddIcl("default_bindings.icl",
                    "Module Child {" + std::string(ports) +
                        "DataOutPort q[3:0] {Source p;}} Module Top "
                        "{DataInPort pin[3:0]; "
                        "Instance a Of Child {" +
                        binding + "} DataOutPort out[3:0] {Source a.q;}}");
      const auto original = pattern::Elaborate(design, "Top");
      const auto text = pattern::SerializeIcl(original);
      pattern::Design replay;
      replay.AddIcl("flat_defaults.icl", text);
      const auto flat = pattern::Elaborate(replay, "Top");
      Require(pattern::SerializeIcl(flat) == text,
              "child defaults and bindings survive canonical associated flat "
              "replay");
      for (const auto& [name, id] : original.node_ids) {
        const auto& before = original.nodes[id];
        if (before.kind != "DataInPort" || before.scope == 0) continue;
        const auto& after = flat.NodeAt(name);
        Require(
            before.constants.at("DefaultLoadValue").data ==
                    after.constants.at("DefaultLoadValue").data &&
                before.inputs.count("Source") == after.inputs.count("Source"),
            "each real child function retains its default and binding "
            "presence");
        if (!before.inputs.count("Source")) continue;
        const auto& wanted = before.inputs.at("Source");
        const auto& got = after.inputs.at("Source");
        Require(wanted.size() == got.size(),
                "restored input binding width is exact");
        for (size_t i = 0; i < wanted.size(); ++i) {
          Require(wanted[i].index == got[i].index &&
                      wanted[i].constant == got[i].constant &&
                      wanted[i].inverted == got[i].inverted &&
                      wanted[i].virtual_signal == got[i].virtual_signal &&
                      (wanted[i].node == std::numeric_limits<size_t>::max()
                           ? got[i].node == std::numeric_limits<size_t>::max()
                           : original.nodes[wanted[i].node].name ==
                                 flat.nodes[got[i].node].name),
                  "defaults do not replace sources, inverted bits or unbound "
                  "holes");
        }
      }
    }
  }
}

void TestLegacyPortGroupMetadataGuard() {
  const auto text =
      WithMetadata("DataOutPort n702e70 {Source 1'b0;} PortGroup n67 {n702e70}",
                   R"([["n702e70","p.p",1,"DataOutPort",false,null,[],false],
          ["n67","g",0,"PortGroup",false,null,[],false]])",
                   R"([["","Top",[],[]],["p","Top",[],[]]])");
  pattern::Design design;
  design.AddIcl("group_forged_scope.icl", text);
  bool rejected = false;
  try {
    pattern::Elaborate(design, "Top");
  } catch (const std::runtime_error& error) {
    rejected = std::string(error.what()).find("PortGroup") != std::string::npos;
  }
  Require(rejected, "restored group cannot acquire a nonlocal endpoint");
}

void TestChildInputDefaultMetadataGuards() {
  const std::string body =
      "DataInPort n632e70[1:0] {DefaultLoadValue 2'b10;} "
      "DataInPort n70696e[1:0]; Enum n65 { Off=1'b0; }";
  const std::string scopes = R"([["","Top",[],[]],["c","Top",[],[]]])";
  const std::string other =
      R"(,["n70696e","pin",0,"DataInPort",false,null,[],false],)"
      R"(["n65","e",0,"Enum",false,null,[],false])";
  const auto fixture = [&](const std::string& row) {
    return WithMetadata(body, "[" + row + other + "]", scopes);
  };
  const auto elaborate = [](const std::string& text) {
    pattern::Design design;
    design.AddIcl("default_metadata.icl", text);
    return pattern::Elaborate(design, "Top");
  };
  const auto valid = elaborate(
      fixture(R"(["n632e70","c.p",1,"DataInPort",false,null,[],false,)"
              R"([["n70696e","1",false,0],["n70696e","0",true,0]]])"));
  Require(valid.NodeAt("c.p").inputs.at("Source")[1].inverted,
          "valid ninth-field default binding preserves inversion");
  const std::vector<std::pair<std::string, std::string>> cases = {
      {fixture(R"(["n632e70","c.p",1,"DataInPort",false,null,[],false])"),
       "invalid flat default input binding"},
      {fixture(
           R"(["n632e70","c.p",1,"DataInPort",true,null,[],false,["x","x"]])"),
       "invalid flat default input binding"},
      {fixture(
           R"(["n632e70","c.p",1,"DataInPort",false,null,[],false,["z","0"]])"),
       "invalid flat input constant"},
      {fixture(R"(["n632e70","c.p",1,"DataInPort",false,null,[],false,)"
               R"([["n65","0",false,0],"0"]])"),
       "invalid flat reset reference"},
      {WithMetadata(
           "DataInPort n70[1:0] {DefaultLoadValue 2'b10;}",
           R"([["n70","p",0,"DataInPort",false,null,[],false,["1","0"]]])"),
       "invalid flat differential binding"},
      {WithMetadata(
           "DataInPort n632e70[1:0];",
           R"([["n632e70","c.p",1,"DataInPort",false,null,[],false,["1","0"]]])",
           scopes),
       "invalid flat object kind"}};
  for (const auto& [text, expected] : cases) {
    bool rejected = false;
    try {
      elaborate(text);
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find(expected) != std::string::npos;
    }
    Require(rejected, "forged default binding must fail its metadata guard");
  }
}

}  // namespace

int main() {
  try {
    TestGenericAccessLinkRoundTrip();
    TestUnboundStandardLinkModule();
    TestUnboundStandardLinkReferences();
    TestRestoredUnboundStandardLinkNames();
    TestImplicitMultiTapModelExport();
    TestGenericAccessLinkDocuments();
    TestGenericAccessLinkScale();
    TestChildInputDefaultBindings();
    TestChildInputDefaultMetadataGuards();
    TestSegmentedPortRoundTrip();
    TestSegmentedMetadataGuards();
    TestLegacyPortGroupReviewGuards();
    TestLegacyPortGroupRoundTrip();
    TestLegacyPortGroupNativeGuards();
    TestLegacyPortGroupMetadataGuard();
    TestLegacyLaunchEdge();
    TestEmptyControlOutputs();
    TestFlatCallbacks();
    TestFlatClockInputKinds();
    TestFlatClockInputPropertyGuards();
    TestRestoredDataSourceKinds();
    TestRestoredHardwareSourceScopes();
    TestEmptyDataRegisterRoundTrip();
    TestHierarchyRoundTrip();
    TestPropertiesAndNames();
    TestInvalidMetadata();
    TestUnconnectedInputs();
    TestNamespaceBinding();
    TestIndependentResetDomains();
    TestScanInterfaces();
    TestOneHotScanGroups();
    TestOneHotDataGroups();
    TestAddressedGroupReplay();
    TestInstanceContributorMetadata();
    TestFlatAddressBudget();
    for (const std::string member :
         {"DataRegister r;", "Instance child Of Leaf;",
          "Instance child Of Leaf { AddressValue 0; }"}) {
      pattern::Design design;
      design.AddIcl(
          "addressed_group.icl",
          "Module Leaf {} Module M { OneHotDataGroup g { " + member + " } }");
      bool rejected = false;
      try {
        const auto netlist = pattern::Elaborate(design, "M");
        pattern::SerializeIcl(netlist);
      } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find("addressed one-hot") !=
                   std::string::npos;
      }
      Require(rejected,
              "unsupported addressed members must not disappear from flat ICL");
    }
    TestInstanceAttributeReplay();
    TestInstanceBroadcastInterfaces();
    TestLegacyFlatBroadcastProvenance();
    TestInstanceMetadataValidation();
    std::cout << "PASS: canonical flat ICL and original PDL binding\n";
  } catch (const std::exception& error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
}
