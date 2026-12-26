// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_tree.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include "pattern/pattern_design.h"
#include "utility/text_input.h"

namespace {
void Require(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

const std::string kPins = R"(
  ScanInPort i; SelectPort s; TCKPort c;
  CaptureEnPort a; ShiftEnPort b; UpdateEnPort u; ResetPort r;
)";

const std::string kDesign = "Module Cell {" + kPins + R"(
  ScanRegister word[2:0] { ScanInSource i; CaptureSource word; ResetValue 3'b000; }
  ScanOutPort o { Source word[0]; }
}
Module Row {)" + kPins + R"(
  ScanRegister choice { ScanInSource i; CaptureSource choice; ResetValue 1'b0; }
  LogicSignal grant { s & choice; }
  Instance item Of Cell {
    InputPort i = choice; InputPort s = grant;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = r;
  }
  ScanMux next SelectedBy choice { 1'b0: choice; 1'b1: item.o; }
  ScanOutPort o { Source next; }
}
Module Guard {)" + kPins + R"(
  ScanRegister allow { ScanInSource i; CaptureSource allow; ResetValue 1'b0; }
  DataMux force SelectedBy allow { 1'b0: 1'b1; 1'b1: r; }
  ToResetPort out { Source force; }
  ScanOutPort o { Source allow; }
}
Module Region {)" + kPins + R"(
  TRSTPort n;
  Instance first Of Guard {
    InputPort i = i; InputPort s = s;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = ~n;
  }
  Instance second Of Guard {
    InputPort i = first.o; InputPort s = s;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = first.out;
  }
  ToResetPort local { Source second.out; }
  ScanRegister en { ScanInSource second.o; CaptureSource en; ResetValue 1'b0; }
  LogicSignal useRow { s & en; }
  Instance row Of Row {
    InputPort i = en; InputPort s = useRow;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = r;
  }
  ScanMux tail SelectedBy en { 1'b0: en; 1'b1: row.o; }
  ScanOutPort o { Source tail; }
}
Module Chain {)" + kPins + R"(
  TRSTPort n;
  ScanRegister left { ScanInSource i; CaptureSource left; ResetValue 1'b0; }
  LogicSignal west { s & left; }
  Instance z Of Region {
    InputPort i = left; InputPort s = west;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = z.local; InputPort n = n;
  }
  ScanMux mid SelectedBy left { 1'b0: left; 1'b1: z.o; }
  ScanRegister right { ScanInSource mid; CaptureSource right; ResetValue 1'b0; }
  LogicSignal east { s & right; }
  Instance y Of Region {
    InputPort i = right; InputPort s = east;
    InputPort a = a; InputPort b = b; InputPort u = u;
    InputPort c = c; InputPort r = y.local; InputPort n = n;
  }
  ScanMux last SelectedBy right { 1'b0: right; 1'b1: y.o; }
  ScanOutPort o { Source last; }
  ScanInterface port { Port i; Port o; Port s; Port a; Port b; Port u; Port c; }
}
Module Die {
  TRSTPort TRST;
  Instance chain Of Chain { InputPort r = ~TRST; InputPort n = TRST; }
  AccessLink probe Of STD_1149_1_2001 {
    BSDLEntity AccessProbe;
    IJTAG_ON { ScanInterface { chain.port; } }
    IJTAG_OFF { ScanInterface { chain.port; } }
  }
})";

std::string ReadBsdl() {
  std::ifstream file(
      "tests/cases/ours/pattern_generation/access_link/simple.bsdl");
  std::string bsdl;
  Require(toolsets::ReadTextStream(file, &bsdl), "cannot load companion BSDL");
  return bsdl;
}

std::optional<pattern::SegmentTree> Recognize(
    const std::string& source, bool strict = false,
    const std::string& bsdl = ReadBsdl()) {
  pattern::Design design;
  design.strict_ieee = strict;
  design.AddIcl("cells.icl", source);
  design.AddBsdl("device.bsdl", bsdl, "AccessProbe");
  return pattern::CompactSegmentTree(design, design.SelectTop("Die").name());
}

void TestWiring() {
  const auto tree = Recognize(kDesign);
  Require(tree.has_value(), "missing compact tree for self-capturing chain");
  Require(tree->core == "chain" && tree->instruction == "probe.INSTRUCTION" &&
              tree->opcode == "0011" && tree->capture == "0001" &&
              tree->opcodes == std::vector<std::string>{"0011", "0100"},
          "wrong AccessLink binding");
  Require(tree->domains.size() == 2 && tree->domains[0].instance == "z" &&
              tree->domains[0].selector == "left" &&
              tree->domains[1].instance == "y" &&
              tree->domains[1].selector == "right",
          "wrong serial order");
  Require(
      tree->releases == std::vector<std::string>{"first.allow", "second.allow"},
      "wrong release order");
  Require(tree->banks.size() == 1 && tree->banks[0].instance == "row" &&
              tree->banks[0].selector == "en" && tree->leaves.size() == 1 &&
              tree->leaves[0].instance == "item" &&
              tree->leaves[0].selector == "choice" && tree->width == 3 &&
              tree->payload == "word",
          "wrong bank, leaf or payload");
}

void TestManyDomains() {
  auto source = kDesign;
  std::ostringstream extra;
  std::string previous = "last";
  for (size_t i = 2; i < 1024; ++i) {
    const auto bit = "switch" + std::to_string(i);
    const auto name = "region" + std::to_string(i);
    extra << "ScanRegister " << bit << " { ScanInSource " << previous
          << "; CaptureSource " << bit << "; ResetValue 1'b0; }\n"
          << "LogicSignal g" << i << " { s & " << bit << "; }\n"
          << "Instance " << name << " Of Region { InputPort i = " << bit
          << "; InputPort s = g" << i
          << "; InputPort a = a; InputPort b = b; InputPort u = u;"
          << " InputPort c = c; InputPort r = " << name
          << ".local; InputPort n = n; }\n"
          << "ScanMux path" << i << " SelectedBy " << bit << " { 1'b0: " << bit
          << "; 1'b1: " << name << ".o; }\n";
    previous = "path" + std::to_string(i);
  }
  const std::string tail = "ScanOutPort o { Source last; }";
  source.replace(source.find(tail), tail.size(),
                 extra.str() + "ScanOutPort o { Source path1023; }");
  const auto tree = Recognize(source);
  Require(tree && tree->domains.size() == 1024 &&
              tree->domains.back().instance == "region1023" &&
              tree->banks.size() == 1 && tree->leaves.size() == 1 &&
              tree->releases.size() == 2,
          "lost domains or expanded templates");
}

void Reject(std::string from, std::string to) {
  auto source = kDesign;
  source.replace(source.find(from), from.size(), to);
  Require(!Recognize(source), "accepted unproven connection " + to);
}

void TestFallback() {
  auto conflict = ReadBsdl();
  conflict.replace(conflict.find("of TMS"), 6, "of TDI");
  Require(!Recognize(kDesign, false, conflict), "TDI and TMS share a pin");
  Require(!Recognize(kDesign, true), "strict validation of TRST was bypassed");
  Reject("TRSTPort TRST;", "TRSTPort TRST; DataInPort extra;");
  Reject("1'b0: choice", "1'b0: i");
  Reject("1'b1: r;", "1'b1: ~r;");
  Reject("r = ~n", "r = n");
  Reject("r = y.local", "r = z.local");
  Reject("r = first.out", "r = ~n");
  Reject("Source second.out", "Source first.out");
  Reject("1'b0: 1'b1", "1'b0: 1'b0");
  Reject("~TRST", "TRST");
  Reject("s & choice", "s | choice");
  Reject("1'b1: y.o", "1'b1: z.o");
  Reject("ScanInSource mid", "ScanInSource i");
  Reject("CaptureSource word", "CaptureSource 3'b000");
  Reject("ResetValue 3'b000", "ResetValue 3'b010");
  Reject("Source word[0]", "Source word[2]");
  Reject("s = grant", "s = s");
  Reject("InputPort u = u", "InputPort u = ~u");
  Reject("IJTAG_OFF", "UNBOUND");
}
}  // namespace

int main() {
  try {
    TestWiring();
    TestManyDomains();
    TestFallback();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
