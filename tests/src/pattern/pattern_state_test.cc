// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_state.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>

#include "pattern/pattern_data.h"
#include "pattern/pattern_design.h"
#include "pattern/pattern_flatten.h"
#include "pattern/pattern_tap_execution.h"

namespace {
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

void TestCompleteShift() {
  pattern::Design design;
  design.AddIcl("complete-shift.icl", R"(Module Top {
    ScanInPort si; ResetPort reset;
    ScanRegister a[0:1] { ScanInSource si; ResetValue 2'b01; }
    ScanRegister b[2:0] { ScanInSource a[1]; ResetValue 3'b010; }
    ScanOutPort so { Source b[0]; }
  })");
  const auto netlist = pattern::Elaborate(design, "Top");
  const auto a = netlist.node_ids.at("a"), b = netlist.node_ids.at("b");
  const auto si = netlist.node_ids.at("si"),
             reset = netlist.node_ids.at("reset");
  pattern::NetworkState serial(netlist), bulk(netlist);
  const std::map<size_t, pattern::ScanControl> shift{{a, {'0', '1', '0', '1'}},
                                                     {b, {'0', '1', '0', '1'}}};
  const std::map<size_t, pattern::ScanControl> update{
      {a, {'0', '0', '1', '1'}}, {b, {'0', '0', '1', '1'}}};
  for (auto* state : {&serial, &bulk}) {
    state->SetGlobalReset('0', '0');
    state->Drive(reset, "1");
    state->Reset();
    state->Drive(reset, "0");
    state->Reset();
  }
  for (const std::string payload : {"10110", "0x1x0", "11111", "00000"}) {
    for (auto it = payload.rbegin(); it != payload.rend(); ++it) {
      serial.Drive(si, std::string(1, *it));
      serial.Clock(shift, true);
    }
    bulk.Drive(si, payload.substr(0, 1));
    bulk.ShiftComplete({{a, payload.substr(0, 2)}, {b, payload.substr(2)}},
                       shift);
    Require(serial.SameState(bulk),
            "bulk full-chain shift matches every native snapshot field");
    Require(serial.TakeControlEvents() == bulk.TakeControlEvents() &&
                serial.TakeResetEvents() == bulk.TakeResetEvents(),
            "bulk shift retains native event histories");
    serial.Clock(update, false);
    bulk.Clock(update, false);
    Require(serial.SameState(bulk),
            "bulk shift updates and repeated shadow bookkeeping match");
  }
  const pattern::NetworkState before(bulk);
  for (const std::map<size_t, std::string>& loads :
       {std::map<size_t, std::string>{{a, "01"}, {b, "10"}},
        std::map<size_t, std::string>{{a, "01"}},
        std::map<size_t, std::string>{{a, "0z"}, {b, "101"}}}) {
    bool rejected = false;
    try {
      bulk.ShiftComplete(loads, shift);
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    Require(rejected && before.SameState(bulk),
            "all bulk loads validate before any shift mutation");
  }
  auto inactive = shift;
  inactive.at(b).select = '0';
  bool invalid_control = false;
  try {
    bulk.ShiftComplete({{a, "01"}, {b, "101"}}, inactive);
  } catch (const std::runtime_error&) {
    invalid_control = true;
  }
  Require(invalid_control && before.SameState(bulk),
          "bulk control validation precedes native or vector mutation");
  for (const std::string reset_value : {"1", "x"}) {
    bulk.Drive(reset, reset_value);
    const pattern::NetworkState snapshot(bulk);
    bool rejected = false;
    try {
      bulk.ShiftComplete({{a, "01"}, {b, "101"}}, shift);
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    Require(rejected && snapshot.SameState(bulk),
            "inactive reset is a precondition of complete-shift batching");
  }
}

void TestImpliedToTckValues() {
  pattern::Design design;
  design.AddIcl("implied_clock_values.icl",
                "Module Child { TCKPort ck[3]; ToTCKPort out[0:1]; } "
                "Module M { TCKPort ck[7]; ToTCKPort out[3:0]; "
                "Instance child Of Child { InputPort ck[3] = ck[7]; } }");
  const auto original = pattern::Elaborate(design, "M");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(original));
  const auto replay = pattern::Elaborate(flat, "M");
  auto legacy = original;
  legacy.nodes.at(legacy.node_ids.at("out")).inputs.erase("Source");
  legacy.nodes.at(legacy.node_ids.at("child.out")).inputs.erase("Source");
  pattern::Design old_flat;
  old_flat.AddIcl("legacy_clock.icl", pattern::SerializeIcl(legacy));
  const auto restored_legacy = pattern::Elaborate(old_flat, "M");
  for (const auto* netlist : {&original, &replay, &restored_legacy}) {
    const auto& child_source = netlist->NodeAt("child.out").inputs.at("Source");
    Require(
        child_source.size() == 2 &&
            netlist->nodes.at(child_source[0].node).name == "child.ck",
        "restored implicit clocks reconnect within their original child scope");
    pattern::NetworkState state(*netlist);
    for (char clock : std::string("01x10")) {
      state.Drive(netlist->node_ids.at("ck"), std::string(1, clock));
      Require(
          state.Value(netlist->node_ids.at("out")) == std::string(4, clock) &&
              state.Value(netlist->node_ids.at("child.out")) ==
                  std::string(2, clock),
          "implied ToTCK connections carry concrete parent clock transitions");
    }
  }
}

void TestImpliedToTmsVectorValues() {
  pattern::Design design;
  design.AddIcl("implied_tms_values.icl", R"(
Module Child {
  TMSPort control[0:1];
  ToTMSPort forwarded[7:6];
}
Module M {
  TMSPort control[5:4];
  ToTMSPort forwarded[0:1];
  Instance child Of Child { InputPort control = control; }
}
)");
  const auto original = pattern::Elaborate(design, "M");
  const auto text = pattern::SerializeIcl(original);
  pattern::Design flat;
  flat.AddIcl("flat.icl", text);
  const auto replay = pattern::Elaborate(flat, "M");
  Require(pattern::SerializeIcl(replay) == text,
          "implicit TMS vector sources remain canonical on flat replay");
  for (const auto* netlist : {&original, &replay}) {
    pattern::NetworkState state(*netlist);
    for (const auto* value : {"10", "01", "1x", "x0"}) {
      state.Drive(netlist->node_ids.at("control"), value);
      Require(state.Value(netlist->node_ids.at("forwarded")) == value &&
                  state.Value(netlist->node_ids.at("child.forwarded")) == value,
              "implicit TMS vectors follow declaration order in both scopes");
    }
  }
}

void TestRegisterEvents() {
  pattern::Design design;
  design.AddIcl("events.icl", R"(
Module Events {
  ScanInPort si;
  DataInPort data[3:0];
  ResetPort reset;
  ScanRegister a[3:0] { ScanInSource si; CaptureSource data; ResetValue 4'b0011; }
  ScanRegister b[0:3] { ScanInSource a; ResetValue 4'b0101; }
  ScanOutPort so { Source b[3]; }
})");
  const auto netlist = pattern::Elaborate(design, "Events");
  pattern::NetworkState state(netlist);
  const auto a = netlist.node_ids.at("a"), b = netlist.node_ids.at("b");
  Require(state.Value(a) == "xxxx",
          "reset metadata does not initialize hardware");
  state.Drive(netlist.node_ids.at("reset"), "0");
  state.Drive(netlist.node_ids.at("data"), "1010");
  state.Clock({{a, {'1', '0', '0', '1'}}, {b, {'1', '0', '0', '1'}}}, true);
  Require(state.Value(a, true) == "1010" && state.Value(b, true) == "xxxx" &&
              state.Value(a) == "xxxx",
          "capture changes only shift state, missing source is X");
  state.Drive(netlist.node_ids.at("si"), "1");
  state.Clock({{a, {'0', '1', '0', '1'}}, {b, {'0', '1', '0', '1'}}}, true);
  Require(state.Value(a, true) == "1101" && state.Value(b, true) == "0xxx",
          "serial shifts sample old rightmost bit simultaneously");
  state.Clock({{a, {'0', '0', '1', '1'}}, {b, {'0', '0', '1', '0'}}}, false);
  Require(state.Value(a) == "1101" && state.Value(b) == "xxxx",
          "falling-edge update is select qualified");
  state.Drive(netlist.node_ids.at("reset"), "1");
  state.Reset();
  Require(state.TakeResetEvents() == std::set<size_t>{a, b} &&
              state.TakeResetEvents().empty(),
          "reset events are retained until consumed");
  Require(state.Value(a) == "0011" && state.Value(b) == "0101" &&
              state.Value(a, true) == "1101",
          "reset affects update state regardless of select, not shift state");
  state.Clock({{a, {'0', '1', '0', '1'}}}, true);
  Require(state.TakeResetEvents() == std::set<size_t>{a, b},
          "held reset is observed even when values already match reset");
  Require(state.Value(a, true) == "1110" && state.Value(a) == "0011",
          "held reset does not block shifting");
  state.Clock({{a, {'0', '0', '1', '1'}}}, false);
  state.Clock({}, true);
  Require(state.Value(a, true) == "xxxx",
          "shift data is not assumed retained after UpdateEn deasserts outside "
          "capture/shift");
  const auto flat = pattern::SerializeIcl(netlist);
  pattern::Design replay;
  replay.AddIcl("flat.icl", flat);
  const auto restored = pattern::Elaborate(replay, "Events");
  pattern::NetworkState copy(restored);
  copy.Drive(restored.node_ids.at("reset"), "1");
  copy.Reset();
  Require(copy.Value(restored.node_ids.at("a")) == "0011",
          "flat reset semantics replay");
}

void TestFeedbackResetSnapshots() {
  pattern::Design design;
  design.AddIcl("feedback.icl", R"(
Module Cell {
 Parameter W=1; ResetPort rst; DataRegister value[$W-1:0] { ResetValue 0; }
 DataOutPort q[$W-1:0] { Source value; }
}
Module Feedback {
 Instance a Of Cell { InputPort rst=1'b0; }
 Instance b Of Cell { InputPort rst=1'b0; }
}
Module Transient {
 DataInPort reset;
 Instance gate Of Cell { InputPort rst=1'b0; }
 LogicSignal asserted { gate.q & b.q; }
 Instance a Of Cell { InputPort rst=1'b0; }
 Instance b Of Cell { InputPort rst=1'b0; }
 Instance child Of Cell { Parameter W=4; InputPort rst=1'b0; }
}
)");
  auto netlist = pattern::Elaborate(design, "Feedback");
  // Explicit lowered circuits retain arbitrary reset feedback and unknown
  // state.
  for (const auto& [target, source] :
       std::map<std::string, std::string>{{"a.rst", "b.q"}, {"b.rst", "a.q"}}) {
    netlist.nodes.at(netlist.node_ids.at(target)).inputs["Source"] = {
        {netlist.node_ids.at(source), 0}};
  }
  pattern::CheckCombinationalConnections(netlist);
  const auto a = netlist.node_ids.at("a.value");
  const auto b = netlist.node_ids.at("b.value");
  for (const auto& initial :
       {std::string("11"), std::string("1x"), std::string("01")}) {
    pattern::NetworkState state(netlist);
    state.Assume(a, initial.substr(0, 1));
    state.Assume(b, initial.substr(1, 1));
    state.Reset();
    Require(state.Value(a) == (initial == "1x" ? "x" : "0") &&
                state.Value(b) == (initial == "01" ? "1" : "0"),
            "feedback reset retains snapshot and unknown-state semantics");
    const auto events = state.TakeControlEvents();
    Require(events.count(a) == (initial != "1x") &&
                events.count(b) == (initial != "01"),
            "reset events include unchanged storage, never unknown assertions");
  }
  auto transient = pattern::Elaborate(design, "Transient");
  for (const auto& [target, source] :
       std::map<std::string, std::string>{{"gate.rst", "reset"},
                                          {"a.rst", "asserted"},
                                          {"b.rst", "a.q"},
                                          {"child.rst", "a.q"}}) {
    transient.nodes.at(transient.node_ids.at(target)).inputs["Source"] = {
        {transient.node_ids.at(source), 0}};
  }
  pattern::CheckCombinationalConnections(transient);
  pattern::NetworkState state(transient);
  for (const std::string name : {"gate.value", "a.value", "b.value"}) {
    state.Assume(transient.node_ids.at(name), "1");
  }
  state.Assume(transient.node_ids.at("child.value"), "1001");
  state.Drive(transient.node_ids.at("reset"), "1");
  state.Reset();
  for (const std::string name : {"gate.value", "a.value", "b.value"}) {
    Require(state.Value(transient.node_ids.at(name)) == "0",
            "feedback closure retains a transient ancestor reset");
  }
  Require(state.Value(transient.node_ids.at("child.value")) == "0000",
          "transient feedback reset reaches downstream storage");
}

void TestControllingEventHistory() {
  pattern::Design design;
  design.AddIcl("control-history.icl", R"(
Module History {
 ScanInPort si; DataInPort data[3:0]; DataInPort enable; ResetPort rst;
 ScanRegister scan[3:0] { ScanInSource si; ResetValue 0; }
 DataRegister value[3:0] { WriteDataSource data; WriteEnSource enable; ResetValue 0; }
})");
  const auto netlist = pattern::Elaborate(design, "History");
  pattern::NetworkState state(netlist);
  const auto value = netlist.node_ids.at("value");
  const auto scan = netlist.node_ids.at("scan");
  const auto reset = netlist.node_ids.at("rst");
  const auto data = netlist.node_ids.at("data");
  state.Drive(reset, "0");
  state.Drive(data, "0110");
  state.Drive(netlist.node_ids.at("enable"), "1");
  state.ApplyInputs({});
  state.Drive(reset, "x");
  state.Reset();
  Require(
      state.Value(value) == "0xx0" && state.TakeControlEvents().at(value) ==
                                          std::optional<std::string>("0110"),
      "unknown reset changes hardware without erasing last known write");
  Require(state.TakeControlEvents().empty(), "history drains once");
  state.Drive(reset, "1");
  state.Reset();
  Require(!state.TakeControlEvents().at(value),
          "known reset records even unchanged reset bits");
  state.Reset();
  state.Drive(reset, "0");
  state.ApplyInputs({});
  auto events = state.TakeControlEvents();
  Require(events.at(value) == std::optional<std::string>("0110") &&
              !events.at(scan),
          "data write supersedes its earlier reset, retaining unrelated reset");
  state.ApplyInputs({});
  state.Drive(reset, "1");
  state.Reset();
  Require(!state.TakeControlEvents().at(value),
          "later reset supersedes a known write");
  state.Reset();
  state.Drive(reset, "0");
  state.Drive(data, "xxxx");
  state.ApplyInputs({});
  Require(state.Value(value) == "xxxx" && !state.TakeControlEvents().at(value),
          "unknown hardware writes do not erase controlling reset history");
  state.Assume(value, "1001");
  state.SetRegister(scan, "1010", "0101");
  Require(state.TakeControlEvents().empty(),
          "assumptions and controller synchronization emit no hardware event");
  state.Clock({{scan, {'0', '0', '1', '1'}}}, false);
  Require(
      state.TakeControlEvents().at(scan) == std::optional<std::string>("1010"),
      "known scan update payload is available to planned-write consumers");
  state.Drive(reset, "1");
  state.Reset();
  const pattern::NetworkState snapshot(state);
  state.TakeControlEvents();
  Require(!state.SameState(snapshot),
          "pending history participates in snapshot equality");
  state.Restore(snapshot);
  Require(state.SameState(snapshot) && !state.TakeControlEvents().at(value),
          "rollback restores pending controlling events");
}
void TestDataRegisterStateSnapshot() {
  pattern::Design design;
  design.AddIcl("data-state.icl", R"(
Module Snapshot {
 ScanInPort si; DataInPort data[3:0]; DataInPort enable; ResetPort rst;
 ScanRegister scan[3:0] { ScanInSource si; ResetValue 0; }
 DataRegister first[3:0] { WriteDataSource data; WriteEnSource enable; ResetValue 0; }
 DataRegister second[3:0] { WriteDataSource first; WriteEnSource enable; ResetValue 0; }
})");
  const auto netlist = pattern::Elaborate(design, "Snapshot");
  pattern::NetworkState state(netlist);
  const auto first = netlist.node_ids.at("first");
  const auto second = netlist.node_ids.at("second");
  const auto scan = netlist.node_ids.at("scan");
  state.Drive(netlist.node_ids.at("rst"), "1");
  state.Drive(netlist.node_ids.at("data"), "0110");
  state.Drive(netlist.node_ids.at("enable"), "1");
  state.SetRegister(scan, "1010", "0101");
  state.Assume(first, "1001");
  Require(state.Value(first) == "1001" && state.Value(second) == "xxxx" &&
              state.Value(scan) == "0101" &&
              state.Value(scan, true) == "1010" &&
              state.TakeResetEvents().empty(),
          "DataRegister assumption triggers no reset, cascade or scan event");
  bool rejected = false;
  try {
    state.Assume(first, "11");
  } catch (const std::exception&) {
    rejected = true;
  }
  Require(rejected && state.Value(first) == "1001",
          "invalid DataRegister snapshot preserves old storage");
  state.Assume(first, "x001");
  Require(state.Value(first) == "x001", "snapshot retains unknown data bits");
  state.Reset();
  Require(state.Value(first) == "0000" && state.Value(second) == "0000" &&
              state.Value(scan, true) == "1010",
          "an explicit later reset updates storage without clearing scan shift "
          "state");
  state.Drive(netlist.node_ids.at("rst"), "0");
  state.ApplyInputs({});
  Require(state.Value(first) == "0110" && state.Value(second) == "0110",
          "a later data event resumes normal cascade behavior");
}
void TestDataRegisterEvents() {
  pattern::Design design;
  design.AddIcl("data-events.icl", R"(
Module DataEvents {
  ScanInPort si;
  ResetPort rst;
  ScanRegister bus[4:0] { ScanInSource si; ResetValue 5'b0; }
  DataRegister first[3:0] {
    WriteDataSource bus[3:0]; WriteEnSource bus[4]; ResetValue 4'b0;
  }
  DataRegister second[3:0] { WriteDataSource first; ResetValue 4'b0; }
  DataRegister constant { WriteDataSource 1'b1; ResetValue 1'b0; }
  ScanOutPort so { Source bus[0]; }
})");
  const auto netlist = pattern::Elaborate(design, "DataEvents");
  pattern::NetworkState state(netlist);
  const auto bus = netlist.node_ids.at("bus");
  const auto first = netlist.node_ids.at("first");
  const auto second = netlist.node_ids.at("second");
  state.Drive(netlist.node_ids.at("rst"), "1");
  state.Reset();
  state.Drive(netlist.node_ids.at("rst"), "0");
  state.Clock({{bus, {'0', '0', 'x', '1'}}}, false);
  Require(state.Value(netlist.node_ids.at("constant")) == "x",
          "uncertain update joins event and no-event storage");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(netlist.node_ids.at("constant")) == "1",
          "known update loads constant data");
  state.Clock({{bus, {'0', '0', 'x', '1'}}}, false);
  Require(state.Value(netlist.node_ids.at("constant")) == "1",
          "uncertain update retains equal event and no-event values");
  state.SetRegister(bus, "11010", "00000");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(first) == "1010" && state.Value(second) == "1010",
          "selectable data-register cascades evaluate after scan update");
  state.SetRegister(bus, "10101", "11010");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(first) == "0101" && state.Value(second) == "0101",
          "active write enable loads the next update request");
  state.SetRegister(bus, "01111", "10101");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(first) == "0101" && state.Value(second) == "0101",
          "disabled selectable data register retains storage");
  state.SetRegister(bus, "x1111", "01111");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(first) == "x1x1" && state.Value(second) == "x1x1",
          "unknown enable joins retained and potentially loaded values");
  state.Drive(netlist.node_ids.at("rst"), "1");
  state.SetRegister(bus, "11111", "00000");
  state.Clock({{bus, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(first) == "0000" && state.Value(second) == "0000",
          "reset dominates data updates");
}

void TestAddressedDataEvents() {
  std::ifstream file(
      "tests/cases/tessent/pattern_generation/address_defaults.icl");
  const std::string source(std::istreambuf_iterator<char>(file), {});
  pattern::Design design;
  design.AddIcl("address-events.icl", source);
  const auto netlist = pattern::Elaborate(design, "AddressDefaultsTop");
  pattern::NetworkState state(netlist);
  const auto address = netlist.node_ids.at("address");
  const auto data = netlist.node_ids.at("data");
  const auto we = netlist.node_ids.at("we");
  const auto target = netlist.node_ids.at("child.r");
  state.ApplyInputs(
      {{address, "00000101"}, {data, "1001011000000000"}, {we, "1"}});
  Require(
      state.Value(target) == "10010110",
      "cumulative address and Tessent data-bus default update the register");
  state.ApplyInputs({{netlist.node_ids.at("re"), "1"}, {we, "0"}});
  Require(state.Value(netlist.node_ids.at("out")) == "10010110",
          "addressed instance and register contributors expose selected data");
  state.ApplyInputs(
      {{address, "00000100"}, {data, "0000000000000000"}, {we, "1"}});
  Require(state.Value(netlist.node_ids.at("out")) == "xxxxxxxx",
          "unmapped address does not drive a one-hot output");
  Require(state.Value(target) == "10010110",
          "a nonmatching address does not update storage");
  state.ApplyInputs({{address, "0000010x"}});
  Require(state.Value(target) == "x00x0xx0",
          "uncertain address joins possible update and retained state");
  pattern::NetworkState before(state);
  bool rejected = false;
  try {
    state.ApplyInputs({{we, "0"}, {data, "1"}});
  } catch (const std::exception&) {
    rejected = true;
  }
  Require(rejected && state.SameState(before),
          "invalid parallel updates are atomic");
}

void TestAmbiguousDataAddress() {
  pattern::Design design;
  design.AddIcl("ambiguous.icl", R"(
Module Ambiguous {
  AddressPort address; DataInPort data; WriteEnPort we; ReadEnPort re;
  OneHotDataGroup group {
    DataRegister a { AddressValue 0; }
    DataRegister b { AddressValue 0; }
  }
  DataOutPort out { Source group; }
})");
  const auto netlist = pattern::Elaborate(design, "Ambiguous");
  pattern::NetworkState state(netlist), before(state);
  bool rejected = false;
  try {
    state.ApplyInputs({{netlist.node_ids.at("address"), "0"},
                       {netlist.node_ids.at("data"), "1"},
                       {netlist.node_ids.at("we"), "1"}});
  } catch (const std::exception& error) {
    rejected =
        std::string(error.what()).find("ambiguous data-register address") !=
        std::string::npos;
  }
  Require(rejected && state.SameState(before),
          "colliding addressed storage rejects before mutation");
}

void TestDataCascadeScaleAndFeedback() {
  const size_t count = 1024;
  std::string source = "Module Cascade { DataInPort data;\n";
  for (size_t i = 0; i < count; ++i) {
    source += "DataRegister r" + std::to_string(i) + " { WriteDataSource " +
              (i + 1 == count ? "data" : "r" + std::to_string(i + 1)) + "; }\n";
  }
  source += "}";
  pattern::Design design;
  design.AddIcl("cascade.icl", source);
  const auto netlist = pattern::Elaborate(design, "Cascade");
  pattern::NetworkState state(netlist);
  const auto start = std::chrono::steady_clock::now();
  state.ApplyInputs({{netlist.node_ids.at("data"), "1"}});
  Require(state.Value(netlist.node_ids.at("r0")) == "1",
          "reverse-declared data cascade propagates in dependency order");
  state.ApplyInputs({{netlist.node_ids.at("data"), "0"}});
  Require(state.Value(netlist.node_ids.at("r0")) == "0",
          "cached cascade order supports subsequent transactions");
  std::cout << "data cascade: registers=" << count << " seconds="
            << std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                             start)
                   .count()
            << "\n";
  const auto position = source.rfind("WriteDataSource data");
  source.replace(position, std::string("WriteDataSource data").size(),
                 "WriteDataSource r0");
  pattern::Design cyclic;
  cyclic.AddIcl("cyclic.icl", source);
  const auto loop = pattern::Elaborate(cyclic, "Cascade");
  pattern::NetworkState failed(loop);
  failed.ApplyInputs({{loop.node_ids.at("data"), "1"}});
  Require(
      failed.Value(loop.node_ids.at("r0")) == "x",
      "unknown feedback retains X instead of choosing a binary fixed point");
  for (size_t i = 0; i < count; ++i) {
    failed.Assume(loop.node_ids.at("r" + std::to_string(i)), i % 2 ? "1" : "0");
  }
  const pattern::NetworkState before(failed);
  bool rejected = false;
  try {
    failed.ApplyInputs({{loop.node_ids.at("data"), "0"}});
  } catch (const std::exception& error) {
    rejected = std::string(error.what()).find("data-register feedback") !=
               std::string::npos;
  }
  Require(rejected && failed.SameState(before),
          "unproved feedback convergence rejects atomically");
  for (size_t i = 0; i < count; ++i) {
    failed.Assume(loop.node_ids.at("r" + std::to_string(i)), "1");
  }
  failed.ApplyInputs({{loop.node_ids.at("data"), "0"}});
  Require(
      failed.Value(loop.node_ids.at("r0")) == "1",
      "a failed feedback event can retry from an explicitly stable snapshot");
}

void TestDataRegisterFeedback() {
  for (const bool reverse : {false, true}) {
    pattern::Design design;
    const std::string a =
        "DataRegister a[3:0] {WriteDataSource b; WriteEnSource enable; "
        "ResetValue 0;}";
    const std::string b =
        "DataRegister b[3:0] {WriteDataSource 1'b0,a[3:1]; WriteEnSource "
        "enable; ResetValue 0;}";
    design.AddIcl("data_feedback.icl",
                  "Module Top {DataInPort enable; ResetPort rst;" +
                      (reverse ? b + a : a + b) +
                      "DataRegister hold[3:0] {WriteDataSource hold; "
                      "WriteEnSource enable; ResetValue 0;}"
                      "DataRegister shift[3:0] {WriteDataSource "
                      "1'b0,shift[3:1]; WriteEnSource enable; ResetValue 0;}"
                      "}");
    const auto original = pattern::Elaborate(design, "Top");
    pattern::Design replay;
    replay.AddIcl("flat.icl", pattern::SerializeIcl(original));
    const auto flat = pattern::Elaborate(replay, "Top");
    for (const auto* netlist : {&original, &flat}) {
      const auto enable = netlist->node_ids.at("enable"),
                 rst = netlist->node_ids.at("rst");
      const auto aid = netlist->node_ids.at("a"),
                 bid = netlist->node_ids.at("b");
      const auto hold = netlist->node_ids.at("hold"),
                 shift = netlist->node_ids.at("shift");
      pattern::NetworkState state(*netlist);
      state.Drive(rst, "0");
      state.Assume(hold, "1010");
      for (const auto& control : {"0", "1", "x"}) {
        state.ApplyInputs({{enable, control}});
        Require(state.Value(hold) == "1010",
                "self hold keeps its actual old value for all enables");
        const auto events = state.TakeControlEvents();
        Require(events.count(hold) == (std::string(control) == "1"),
                "only definite known self writes enter controlling history");
      }
      state.Assume(hold, "10xx");
      state.Assume(aid, "1111");
      state.Assume(bid, "1111");
      state.Assume(shift, "1111");
      state.ApplyInputs({{enable, "1"}});
      Require(state.Value(hold) == "10xx" && state.Value(shift) == "0000" &&
                  state.Value(aid) == "0000" && state.Value(bid) == "0000",
              "simultaneous feedback deltas converge independently of "
              "declaration order");
      state.Assume(aid, "xxxx");
      state.Assume(bid, "xxxx");
      state.Assume(shift, "xxxx");
      state.ApplyInputs({{enable, "1"}});
      Require(state.Value(aid) == "0000" && state.Value(bid) == "0000" &&
                  state.Value(shift) == "0000",
              "feedback convergence can establish known zero bits without "
              "inventing hold bits");
      state.Drive(rst, "1");
      state.ApplyInputs({{enable, "1"}});
      Require(state.Value(hold) == "0000" && state.Value(aid) == "0000" &&
                  state.Value(bid) == "0000" && state.Value(shift) == "0000",
              "reset priority is retained in feedback groups");
    }
  }
}

void TestDataFeedbackClockAndRollback() {
  pattern::Design design;
  design.AddIcl("feedback_clock.icl", R"(Module Top {
 ScanInPort si;
 ScanRegister enable {ScanInSource si;}
 DataRegister shift[3:0] {WriteDataSource 1'b0,shift[3:1]; WriteEnSource enable;}
 ScanRegister observed[3:0] {ScanInSource enable; CaptureSource shift;}
 ScanOutPort so {Source observed[0];}
})");
  const auto netlist = pattern::Elaborate(design, "Top");
  const auto enable = netlist.node_ids.at("enable"),
             shift = netlist.node_ids.at("shift"),
             observed = netlist.node_ids.at("observed");
  pattern::NetworkState state(netlist);
  state.SetRegister(enable, "1", "0");
  state.Assume(shift, "1111");
  state.Clock(
      {{enable, {'0', '0', '0', '1'}}, {observed, {'1', '0', '0', '1'}}}, true);
  Require(state.Value(observed, true) == "1111" && state.Value(shift) == "1111",
          "capture uses the old data snapshot before any update settling");
  state.Clock({{enable, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(shift) == "0000" && state.Value(observed, true) == "1111",
          "feedback settles only after the falling update event");

  pattern::Design oscillating;
  oscillating.AddIcl("oscillating.icl", R"(Module Top {
 DataInPort enable;
 DataRegister value {WriteDataSource ~value; WriteEnSource enable;}
})");
  const auto loop = pattern::Elaborate(oscillating, "Top");
  pattern::NetworkState failed(loop);
  const auto value = loop.node_ids.at("value"),
             gate = loop.node_ids.at("enable");
  failed.Assume(value, "0");
  failed.Drive(gate, "0");
  const pattern::NetworkState before(failed);
  bool rejected = false;
  try {
    failed.ApplyInputs({{gate, "1"}});
  } catch (const std::runtime_error& error) {
    rejected = std::string(error.what()).find("data-register feedback") !=
               std::string::npos;
  }
  Require(rejected && failed.SameState(before),
          "oscillating feedback rolls back pins, storage and events");
  failed.ApplyInputs({{gate, "0"}});
  Require(failed.Value(value) == "0",
          "disabled feedback retries without changing the saved value");
}

void TestOneHotSelectionFeedback() {
  pattern::Design design;
  design.AddIcl("one_hot_feedback.icl", R"(Module Driver {
 DataInPort gate; DataInPort data;
 DataOutPort q {Source data; Enable gate;}
}
Module Bank {
 DataInPort selector;
 Instance a Of Driver {InputPort gate = ~selector; InputPort data = 1'b1;}
 Instance b Of Driver {InputPort gate = selector; InputPort data = 1'b0;}
 OneHotDataGroup group {Port a.q; Port b.q;}
 DataOutPort q {Source group;}
}
Module Top {
 DataInPort enable;
 DataRegister value {WriteDataSource bank.q; WriteEnSource enable;}
 Instance bank Of Bank {InputPort selector = value;}
})");
  const auto netlist = pattern::Elaborate(design, "Top");
  pattern::NetworkState state(netlist);
  const auto value = netlist.node_ids.at("value"),
             enable = netlist.node_ids.at("enable");
  state.Assume(value, "0");
  state.Assume(enable, "0");
  const pattern::NetworkState before(state);
  bool rejected = false;
  try {
    state.ApplyInputs({{enable, "1"}});
  } catch (const std::runtime_error& error) {
    rejected = std::string(error.what()).find("data-register feedback") !=
               std::string::npos;
  }
  Require(rejected && state.SameState(before),
          "implicit one-hot selection feedback oscillates and rolls back");
  state.ApplyInputs({{enable, "0"}});
  Require(state.Value(value) == "0", "disabled selection feedback can retry");
}

void TestFeedbackTentativeChecks() {
  std::string source = R"(Module Top {
 DataInPort enable; ScanInPort si;
 ScanRegister bus {ScanInSource si;}
 DataRegister value[1:0] {WriteDataSource 1'b0,value[1]; WriteEnSource enable;}
 LogicSignal pulse {value[0] ^ value[1];}
 DataOutPort out {Source pulse;}
})";
  for (bool flat : {false, true}) {
    pattern::Design design;
    design.AddIcl("feedback_check.icl", source);
    const auto netlist = pattern::Elaborate(design, "Top");
    for (bool clock : {false, true}) {
      pattern::NetworkState state(netlist);
      const auto enable = netlist.node_ids.at("enable"),
                 value = netlist.node_ids.at("value");
      state.Assume(enable, clock ? "1" : "0");
      state.Assume(value, "11");
      const pattern::NetworkState before(state);
      size_t checks = 0;
      const auto check = [&](const pattern::NetworkState& tentative) {
        ++checks;
        if (tentative.Value(netlist.node_ids.at("out")) != "0") {
          throw std::runtime_error("held feedback pulse");
        }
      };
      bool rejected = false;
      try {
        if (clock) {
          state.Clock({{netlist.node_ids.at("bus"), {'0', '0', '1', '1'}}},
                      false, check);
        } else {
          state.ApplyInputs({{enable, "1"}}, check);
        }
      } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()) == "held feedback pulse";
      }
      Require(rejected && checks == 1 && state.SameState(before),
              "a scoped intermediate check rejects and rolls back a tentative "
              "event");
      state.ApplyInputs({{enable, "1"}});
      Require(state.Value(value) == "00" && checks == 1,
              "retry does not retain an expired callback");
    }
    if (!flat) source = pattern::SerializeIcl(netlist);
  }
}

void TestFeedbackResetPulse() {
  pattern::Design design;
  design.AddIcl("feedback_reset.icl", R"(Module Victim {
 ScanInPort si; ResetPort rst;
 ScanRegister value {ScanInSource si; ResetValue 0;}
 ScanOutPort so {Source value;}
}
Module Top {
 ScanInPort si; ResetPort global;
 DataInPort enable; DataInPort mask;
 DataRegister value[1:0] {WriteDataSource 1'b0,value[1]; WriteEnSource enable;}
 LogicSignal asserted {mask & (value[0] ^ value[1]);}
 DataMux gate SelectedBy asserted {1'b0: global; 1'b1: 1'b1;}
 Instance victim Of Victim {InputPort si = si; InputPort rst = gate;}
 ScanOutPort so {Source victim.so;}
})");
  const auto netlist = pattern::Elaborate(design, "Top");
  pattern::NetworkState state(netlist);
  const auto value = netlist.node_ids.at("value"),
             victim = netlist.node_ids.at("victim.value"),
             enable = netlist.node_ids.at("enable"),
             mask = netlist.node_ids.at("mask");
  state.Assume(value, "11");
  state.Assume(victim, "1");
  state.Assume(enable, "0");
  state.Assume(mask, "1");
  state.Drive(netlist.node_ids.at("global"), "0");
  const pattern::NetworkState before(state);
  state.ApplyInputs({{enable, "1"}});
  Require(state.Value(value) == "00" && state.Value(victim) == "0",
          "a transient feedback reset remains in victim storage");
  Require(state.TakeResetEvents().count(victim) &&
              !state.TakeControlEvents().at(victim).has_value(),
          "a pulse records a definite reset even after deassertion");
  state.Restore(before);
  state.ApplyInputs({{enable, "1"}, {mask, "0"}});
  Require(state.Value(value) == "00" && state.Value(victim) == "1",
          "a masked external reset preserves storage");
  state.Restore(before);
  bool rejected = false;
  try {
    state.ApplyInputs({{enable, "1"}}, [&](const auto& snapshot) {
      if (snapshot.Value(victim) != "1") {
        throw std::runtime_error("held victim");
      }
    });
  } catch (const std::runtime_error&) {
    rejected = true;
  }
  Require(rejected && state.SameState(before),
          "failed pulse preservation rolls back storage and histories");
  pattern::NetworkState copy(state);
  copy.ApplyInputs({{enable, "1"}});
  Require(state.SameState(before) && copy.Value(victim) == "0",
          "copied states share dependencies without sharing reset events");
  state.Assume(mask, "x");
  state.ApplyInputs({{enable, "1"}});
  Require(state.Value(victim) == "x" && !state.TakeResetEvents().count(victim),
          "an unknown pulse joins reset storage without a definite event");
}

void TestFeedbackResetWaves() {
  // Resetting a and b together never exposes their XOR; c follows a a wave
  // later.
  for (bool scan : {false, true}) {
    pattern::Design design;
    design.AddIcl("feedback-waves.icl",
                  R"(Module Sink {
 ScanInPort si; ResetPort rst;
 ScanRegister r {ScanInSource si; ResetValue 0;}
 DataOutPort q {Source r;}
 ScanOutPort so {Source r;}
}
Module Top {ScanInPort si; ResetPort global; DataInPort enable;
 ScanRegister bus {ScanInSource si;}
 DataRegister v[1:0] {WriteDataSource 1'b0,v[1]; WriteEnSource )" +
                      std::string(scan ? "bus" : "enable") + R"(;}
 LogicSignal pulse {v[0] ^ v[1];}
 DataMux gate SelectedBy pulse {1'b0:global; 1'b1:1'b1;}
 LogicSignal cascade_pulse {~a.q;}
 DataMux cascade_gate SelectedBy cascade_pulse {1'b0:global; 1'b1:1'b1;}
 Instance a Of Sink {InputPort si=bus; InputPort rst=gate;}
 Instance b Of Sink {InputPort si=a.so; InputPort rst=gate;}
 Instance c Of Sink {InputPort si=b.so; InputPort rst=cascade_gate;}
 LogicSignal parallel {a.q ^ b.q;}
 LogicSignal cascade {a.q ^ c.q;}
 ScanOutPort so {Source c.so;}
})");
    const auto netlist = pattern::Elaborate(design, "Top");
    const auto id = [&](const std::string& name) {
      return netlist.node_ids.at(name);
    };
    pattern::NetworkState state(netlist);
    state.Drive(id("global"), "0");
    state.Assume(id("v"), "11");
    state.Assume(id("enable"), "0");
    state.Assume(id("bus"), "0");
    if (scan) {
      state.ShiftComplete({{id("bus"), "1"}},
                          {{id("bus"), {'0', '1', '0', '1'}}});
    }
    for (const auto name : {"a.r", "b.r", "c.r"}) state.Assume(id(name), "1");
    const auto& plan = state.DataRegisters();
    Require(plan.feedback_reset_targets ==
                std::set<size_t>{id("a.r"), id("b.r"), id("c.r")},
            "reset closure includes each physical cascaded sink");
    const pattern::NetworkState before(state);
    bool rejected = false;
    const auto apply = [&](const pattern::NetworkState::Check& check) {
      if (scan) {
        state.Clock({{id("bus"), {'0', '0', '1', '1'}}}, false, check);
      } else {
        state.ApplyInputs({{id("enable"), "1"}}, check);
      }
    };
    try {
      apply([&](const auto& current) {
        if (current.Value(id("cascade")) != "0") {
          throw std::runtime_error("cascade held");
        }
      });
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    Require(rejected && state.SameState(before),
            "cascade intermediate checks roll back every event");
    apply([&](const auto& current) {
      Require(current.Value(id("parallel")) == "0",
              "parallel resets publish simultaneously");
    });
    Require(state.Value(id("v")) == "00" && state.Value(id("a.r")) == "0" &&
                state.Value(id("b.r")) == "0" && state.Value(id("c.r")) == "0",
            "both primary and falling scan updates settle reset cascades");
  }
}

void TestFeedbackResetGuards() {
  for (const std::string extra :
       {"TCKPort clock;",
        "DataRegister consumer {WriteDataSource a.q; WriteEnSource 1'b0;}",
        "DataRegister w {WriteDataSource w; WriteEnSource 1'b0;}"}) {
    pattern::Design design;
    const bool shared = extra.find(" w ") != std::string::npos;
    design.AddIcl("feedback-guard.icl", R"(Module Sink {
 ScanInPort si; ResetPort rst; ScanRegister r {ScanInSource si; ResetValue 0;}
 DataOutPort q {Source r;} ScanOutPort so {Source r;}}
Module Top {ScanInPort si; ResetPort global; DataInPort enable;
 DataRegister v[1:0] {WriteDataSource 1'b0,v[1]; WriteEnSource enable;}
 LogicSignal pulse {v[0]^v[1])" + std::string(shared ? "|w" : "") +
                                            R"(;}
 DataMux gate SelectedBy pulse {1'b0:global; 1'b1:1'b1;}
 Instance a Of Sink {InputPort si=si; InputPort rst=gate;}
 ScanOutPort so {Source a.so;}
)" + extra + "}");
    const auto netlist = pattern::Elaborate(design, "Top");
    pattern::NetworkState state(netlist);
    Require(state.DataRegisters().feedback_reset_targets.empty(),
            "shared origins, writable data consumers and clock contexts retain "
            "guards");
    state.Drive(netlist.node_ids.at("global"), "0");
    state.Assume(netlist.node_ids.at("v"), "11");
    state.Assume(netlist.node_ids.at("a.r"), "1");
    state.Assume(netlist.node_ids.at("enable"), "0");
    if (shared) state.Assume(netlist.node_ids.at("w"), "0");
    const pattern::NetworkState before(state);
    bool rejected = false;
    try {
      state.ApplyInputs({{netlist.node_ids.at("enable"), "1"}});
    } catch (const std::runtime_error& error) {
      rejected = std::string(error.what()).find("feedback reset event") !=
                 std::string::npos;
    }
    Require(rejected && state.SameState(before),
            "unqualified pulses reject atomically");
  }
}

void TestFeedbackResetDependencyEdges() {
  pattern::Design design;
  design.AddIcl("feedback-reset-one-hot.icl", R"(Module Driver {
 DataInPort gate; DataInPort data; DataOutPort q {Source data; Enable gate;}}
Module Bank {DataInPort selector;
 Instance a Of Driver {InputPort gate=~selector; InputPort data=1'b0;}
 Instance b Of Driver {InputPort gate=selector; InputPort data=1'b1;}
 OneHotDataGroup group {Port a.q; Port b.q;}
 DataOutPort out {Source group;}}
Module Sink {ScanInPort si; ResetPort rst;
 ScanRegister r {ScanInSource si; ResetValue 0;}
 ScanOutPort so {Source r;} DataOutPort q {Source r;}}
Module Top {ScanInPort si; ResetPort global; DataInPort enable;
 DataRegister v[1:0] {WriteDataSource 1'b0,v[1]; WriteEnSource enable;}
 DataRegister w {WriteDataSource w; WriteEnSource 1'b0;}
 Instance bank Of Bank {InputPort selector=w;}
 LogicSignal pulse {(v[0]^v[1]) & bank.out;}
 DataMux gate SelectedBy pulse {1'b0:global; 1'b1:1'b1;}
 Instance a Of Sink {InputPort si=si; InputPort rst=gate;}
 ScanOutPort so {Source a.so;}}
)");
  const auto netlist = pattern::Elaborate(design, "Top");
  pattern::NetworkState state(netlist);
  Require(state.DataRegisters().feedback_reset_targets.empty(),
          "OneHot read-enable ownership prevents shared reset qualification");
  const auto& plan = state.DataRegisters();
  bool found = false;
  for (const auto& group : plan.groups) {
    if (group.nodes == std::vector<size_t>{netlist.node_ids.at("w")}) {
      found = !group.external_resets.empty();
    }
  }
  Require(found, "OneHot read enable retains its changing-reset guard");
  // A scan-only reset cycle must not acquire the acyclic wave contract.
  pattern::Design cyclic;
  cyclic.AddIcl("feedback-reset-cycle.icl", R"(Module Sink {
 ScanInPort si; ResetPort rst; ScanRegister r {ScanInSource si; ResetValue 0;}
 DataOutPort q {Source r;} ScanOutPort so {Source r;}}
Module Top {ScanInPort si; ResetPort global; DataInPort enable;
 DataRegister v[1:0] {WriteDataSource 1'b0,v[1]; WriteEnSource enable;}
 LogicSignal pulse {(v[0]^v[1]) | b.q;}
 DataMux ga SelectedBy pulse {1'b0:global; 1'b1:1'b1;}
 DataMux gb SelectedBy a.q {1'b0:global; 1'b1:1'b1;}
 Instance a Of Sink {InputPort si=si; InputPort rst=ga;}
 Instance b Of Sink {InputPort si=a.so; InputPort rst=gb;}
 ScanOutPort so {Source b.so;}}
)");
  const auto loop = pattern::Elaborate(cyclic, "Top");
  Require(pattern::DataRegisterPlan(loop).feedback_reset_targets.empty(),
          "scan reset cycles retain the existing guarded behavior");
  for (const std::string path : {"alias", "forward", "mux", "unused-consumer",
                                 "mux-control", "alias-shared"}) {
    std::string source = R"(Module Sink {ScanInPort si; ResetPort rst;
 ScanRegister r {ScanInSource si; ResetValue 0;}
 ScanOutPort so {Source r;} DataOutPort q {Source r;}}
Module Top {ScanInPort si; ResetPort global; DataInPort enable;
 DataRegister v[1:0] {WriteDataSource 1'b0,v[1]; WriteEnSource enable;}
 DataRegister w {WriteDataSource w; WriteEnSource 1'b0;}
 LogicSignal pulse {v[0]^v[1];}
 DataMux gate SelectedBy pulse {1'b0:global; 1'b1:1'b1;}
 Instance a Of Sink {InputPort si=si; InputPort rst=gate;}
 ScanOutPort so {Source a.so;}})";
    std::string definitions = "Alias packed[2:0] = v,w; ";
    std::string expression = "packed[2]^packed[1]";
    if (path == "alias-shared") {
      expression = "packed[2]^packed[0]";
    } else if (path == "forward") {
      source =
          "Module Forward {DataInPort packed[2:0]; DataOutPort out[2:0] "
          "{Source packed;}}\n" +
          source;
      definitions += "Instance f Of Forward {InputPort packed=packed;} ";
      expression = "f.out[2]^f.out[1]";
    } else if (path == "mux" || path == "mux-control") {
      definitions = "DataInPort pick; DataMux packed[2:0] SelectedBy " +
                    std::string(path == "mux" ? "pick" : "w") +
                    " {1'b0:v,w; 1'b1:v,w;} ";
    } else if (path == "unused-consumer") {
      definitions =
          "LogicSignal zero {1'b0;} Alias packed[1:0] = a.q,zero; "
          "DataRegister unused {WriteDataSource packed[0]; "
          "WriteEnSource 1'b0;} ";
      expression = "v[0]^v[1]";
    }
    source.replace(source.find("v[0]^v[1]"), 9, expression);
    source.insert(source.find("LogicSignal pulse"), definitions);
    pattern::Design selected;
    selected.AddIcl("selected-reset-dependencies.icl", source);
    const auto graph = pattern::Elaborate(selected, "Top");
    pattern::NetworkState state(graph);
    const auto& plan = state.DataRegisters();
    if (path == "mux-control" || path == "alias-shared") {
      Require(plan.feedback_reset_targets.empty(),
              "selected data bits retain shared owners and real selectors");
      continue;
    }
    Require(plan.feedback_reset_targets ==
                std::set<size_t>{graph.node_ids.at("a.r")},
            "unused alias, forwarded and mux data bits create no reset owner "
            "or writable consumer");
    state.Drive(graph.node_ids.at("global"), "0");
    state.Assume(graph.node_ids.at("enable"), "0");
    state.Assume(graph.node_ids.at("v"), "11");
    state.Assume(graph.node_ids.at("w"), "0");
    state.Assume(graph.node_ids.at("a.r"), "1");
    if (graph.node_ids.count("pick")) {
      state.Assume(graph.node_ids.at("pick"), "0");
    }
    state.ApplyInputs({{graph.node_ids.at("enable"), "1"}});
    Require(state.Value(graph.node_ids.at("a.r")) == "0",
            "selected-bit reset dependencies preserve the actual pulse");
  }
}

void TestPinSnapshot() {
  pattern::Design design;
  design.AddIcl("snapshot.icl", R"(
Module Leaf {
  ResetPort rst; ScanInPort si;
  ScanRegister r { ScanInSource si; ResetValue 1'b0; }
}
Module Top {
  DataInPort reset_value; SelectPort selected;
  Instance leaf Of Leaf { InputPort rst = 1'b0; }
})");
  auto netlist = pattern::Elaborate(design, "Top");
  netlist.nodes.at(netlist.node_ids.at("leaf.rst")).inputs["Source"] = {
      {netlist.node_ids.at("reset_value"), 0}};
  pattern::CheckCombinationalConnections(netlist);
  pattern::NetworkState state(netlist);
  const auto reg = netlist.node_ids.at("leaf.r");
  const auto pin = netlist.node_ids.at("reset_value");
  state.Assume(reg, "1");
  state.Assume(pin, "1");
  state.Assume(netlist.node_ids.at("selected"), "x");
  Require(state.Value(reg) == "1" && state.TakeResetEvents().empty(),
          "iState pin assumptions do not propagate resets or execute events");
  bool rejected = false;
  try {
    state.Assume(pin, "10");
  } catch (const std::exception&) {
    rejected = true;
  }
  Require(rejected && state.Value(pin) == "1",
          "invalid pin width preserves assumed state");
  state.Reset();
  Require(state.Value(reg) == "0", "later reset replay uses assumed pins");
}

void TestLogicEvaluation() {
  pattern::Design design;
  design.AddIcl("logic-state.icl", R"(
Module LogicState {
  DataInPort a[1:0];
  LogicSignal inverted { a[1], ~a[0] == 2'b00; }
  DataMux select SelectedBy a[1] { 1'b0: ~a[0]; 1'b1: a[0]; }
  DataOutPort out { Source select; }
})");
  const auto netlist = pattern::Elaborate(design, "LogicState");
  pattern::NetworkState state(netlist);
  for (int value = 0; value < 4; ++value) {
    state.Drive(netlist.node_ids.at("a"),
                std::string{value & 2 ? '1' : '0', value & 1 ? '1' : '0'});
    Require(state.Value(netlist.node_ids.at("inverted")) ==
                (value == 1 ? "1" : "0"),
            "logic references are inverted once");
    Require(state.Value(netlist.node_ids.at("out")) ==
                (value == 0 || value == 3 ? "1" : "0"),
            "mux references are inverted once");
  }
  auto modeled = netlist;
  for (auto& term : modeled.nodes.at(modeled.node_ids.at("inverted")).logic) {
    if (!term.signals.empty()) {
      term.signals.at(0).inverted = !term.signals.at(0).inverted;
      break;
    }
  }
  pattern::NetworkState typed(modeled);
  typed.Drive(modeled.node_ids.at("a"), "01");
  pattern::Design replay;
  replay.AddIcl("logic-flat.icl", pattern::SerializeIcl(modeled));
  const auto flattened = pattern::Elaborate(replay, "LogicState");
  pattern::NetworkState copy(flattened);
  copy.Drive(flattened.node_ids.at("a"), "01");
  Require(typed.Value(modeled.node_ids.at("inverted")) ==
              copy.Value(flattened.node_ids.at("inverted")),
          "typed inverted references preserve logic through flat replay");
}
void TestResetReleaseOrdering() {
  pattern::Design design;
  design.AddIcl("reset-order.icl", R"(
Module Leaf {
  ResetPort rst; ScanInPort si;
  ScanRegister r { ScanInSource si; CaptureSource 1'b1; ResetValue 1'b0; }
}
Module Top {
  DataInPort value; ScanInPort si;
  ScanRegister reset_control { ScanInSource si; CaptureSource value; }
  Instance leaf Of Leaf { InputPort rst = 1'b0; }
})");
  auto netlist = pattern::Elaborate(design, "Top");
  netlist.nodes.at(netlist.node_ids.at("leaf.rst")).inputs["Source"] = {
      {netlist.node_ids.at("reset_control"), 0}};
  pattern::CheckCombinationalConnections(netlist);
  pattern::NetworkState state(netlist);
  const auto control = netlist.node_ids.at("reset_control"),
             target = netlist.node_ids.at("leaf.r");
  state.Drive(netlist.node_ids.at("value"), "1");
  state.Clock({{control, {'1', '0', '0', '1'}}}, true);
  state.Clock({{control, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(target) == "0",
          "asserted local reset initializes target");
  state.TakeResetEvents();
  state.Drive(netlist.node_ids.at("value"), "0");
  state.Clock({{control, {'1', '0', '0', '1'}}, {target, {'1', '0', '0', '1'}}},
              true);
  state.TakeResetEvents();
  state.Clock({{control, {'0', '0', '1', '1'}}, {target, {'0', '0', '1', '1'}}},
              false);
  Require(
      state.Value(control) == "0" && state.Value(target) == "0",
      "same-edge reset release cannot enable protected update retroactively");
  Require(state.TakeResetEvents() == std::set<size_t>{target},
          "reset on the update edge survives deassertion during that edge");
  state.Clock({{target, {'0', '0', '1', '1'}}}, false);
  Require(state.Value(target) == "1",
          "released target updates on subsequent event");
}
std::string ReadFile(const std::string& path) {
  std::ifstream input(path);
  if (!input) throw std::runtime_error("missing fixture " + path);
  std::ostringstream text;
  text << input.rdbuf();
  return text.str();
}
void TestTapExecution(bool indexed, bool clock_off = false, bool shared = false,
                      bool implicit = false) {
  const std::string directory =
      "tests/cases/ours/pattern_generation/access_link/";
  pattern::Design design;
  auto source = ReadFile(directory + "simple.icl");
  if (indexed) {
    for (const auto& [from, to] :
         std::vector<std::pair<std::string, std::string>>{
             {"SelectPort select;", "SelectPort select[4:3];"},
             {"Port select;", "Port select[3];"},
             {"InputPort mode",
              "InputPort select[4] = 1'b0; InputPort mode"}}) {
      source.replace(source.find(from), from.size(), to);
    }
  }
  if (clock_off)
    source.insert(source.find("InputPort mode"), "InputPort clock = 1'b0; ");
  if (shared)
    source = R"(
Module Shared {
  ScanInPort si1; ScanInPort si2; SelectPort sel1; SelectPort sel2;
  CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort clk;
  ScanMux input SelectedBy sel1 { 1'b1:si1; 1'b0:si2; }
  ScanRegister r[7:0] { ScanInSource input; }
  ScanOutPort so1 { Source r[0]; } ScanOutPort so2 { Source r[0]; }
  ScanInterface a { Port si1; Port so1; Port sel1; Port ce; Port se; Port ue; Port clk; }
  ScanInterface b { Port si2; Port so2; Port sel2; Port ce; Port se; Port ue; Port clk; }
}
Module AccessTop {
  Instance core Of Shared;
  AccessLink tap Of STD_1149_1_2001 {
    BSDLEntity AccessProbe;
    IJTAG_ON { ScanInterface {core.a;} }
    IJTAG_OFF { ScanInterface {core.b;} }
  }
})";
  design.AddIcl("network.icl", source);
  design.AddBsdl("simple.bsdl", ReadFile(directory + "simple.bsdl"),
                 "AccessProbe");
  const auto network = pattern::ElaborateTapNetwork(design, "AccessTop");
  const auto flat = pattern::SerializeIcl(network.netlist);
  pattern::Design replay;
  replay.AddIcl("flat.icl", flat);
  auto restored = pattern::ElaborateTapNetwork(replay, "AccessTop");
  if (implicit) {
    for (auto& node : restored.netlist.nodes)
      if (node.scan_interface &&
          restored.netlist.scopes[node.scope].path == "core")
        node.scan_interface.reset();
  }
  pattern::TapExecution run(network.netlist), copy(restored.netlist);
  Require(run.Value("core.r") == "xxxxxxxx",
          "TAP construction does not reset child hardware");
  Require(!run.InRunTestIdle() && !copy.InRunTestIdle(),
          "unknown controllers are not established idle states");
  run.Drive("TRST", "0");
  copy.Drive("TRST", "0");
  run.Drive("TRST", "1");
  copy.Drive("TRST", "1");
  const auto cycle = [&](char tms, char tdi = '0') {
    for (auto* engine : {&run, &copy}) {
      engine->Drive("TMS", std::string(1, tms));
      engine->Drive("TDI", std::string(1, tdi));
      engine->RisingEdge("TCK");
      engine->FallingEdge("TCK");
    }
    Require(run.Value("core.r") == copy.Value("core.r") &&
                run.Value("core.r", true) == copy.Value("core.r", true) &&
                run.Value("TDO") == copy.Value("TDO"),
            "flat topology and runtime produce identical events");
  };
  cycle('0');
  Require(run.InRunTestIdle() && copy.InRunTestIdle(),
          "released TAPs enter definite idle on the first low-TMS cycle");
  cycle('1');
  Require(!run.InRunTestIdle() && !copy.InRunTestIdle(),
          "a TAP starting a scan has left idle");
  for (char tms : std::string("100")) cycle(tms);
  const std::string instruction = "1100";  // IJTAG_ON = 0011, LSB first.
  for (size_t i = 0; i < instruction.size(); ++i)
    cycle(i + 1 == instruction.size() ? '1' : '0', instruction[i]);
  cycle('1');
  cycle('0');
  for (char tms : std::string("100")) cycle(tms);
  const std::string data = "10011010";  // 01011001, LSB first.
  for (size_t i = 0; i < data.size(); ++i)
    cycle(i + 1 == data.size() ? '1' : '0', data[i]);
  Require(run.Value("core.r") == "xxxxxxxx",
          "DR shift has not updated instrument data");
  cycle('1');
  Require(run.Value("core.r") == (clock_off ? "xxxxxxxx" : "01011001"),
          "TAP falling UpdateDR updates selected child register");
  const auto events = run.TakeControlEvents();
  copy.TakeControlEvents();
  if (!clock_off) {
    Require(events.at(network.netlist.node_ids.at("core.r")) ==
                std::optional<std::string>("01011001"),
            "TAP exposes its authoritative known-write event");
  }
  cycle('0');
  Require(run.TakeControlEvents().empty() && copy.TakeControlEvents().empty(),
          "the following idle frame does not resurrect drained TAP events");
  for (char tms : std::string("1100")) cycle(tms);
  const std::string bypass_instruction = "0010";  // IJTAG_OFF = 0100.
  for (size_t i = 0; i < bypass_instruction.size(); ++i) {
    cycle(i + 1 == bypass_instruction.size() ? '1' : '0',
          bypass_instruction[i]);
  }
  cycle('1');
  cycle('0');
  for (char tms : std::string("100")) cycle(tms);
  for (size_t i = 0; i < 8; ++i) cycle(i == 7 ? '1' : '0', '0');
  cycle('1');
  Require(run.Value("core.r") == (clock_off ? "xxxxxxxx" : "00000000"),
          "explicitly enabled registers execute even when a serial mux "
          "bypasses them");
}

void TestTapControlSnapshot() {
  const std::string directory =
      "tests/cases/ours/pattern_generation/access_link/";
  pattern::Design design;
  design.AddIcl("simple.icl", ReadFile(directory + "simple.icl"));
  design.AddBsdl("simple.bsdl", ReadFile(directory + "simple.bsdl"),
                 "AccessProbe");
  auto network = pattern::ElaborateTapNetwork(design, "AccessTop");
  // Feed TDI to capture as well as scan input to provoke a conflicting edge.
  auto& netlist = network.netlist;
  netlist.nodes.at(netlist.node_ids.at("core.capture")).inputs["Source"] = {
      {netlist.node_ids.at("TDI"), 0}};
  pattern::TapExecution run(netlist);
  run.Drive("TRST", "0");
  run.Drive("TRST", "1");
  const auto cycle = [&](char tms, char tdi = '0') {
    run.Drive("TMS", std::string(1, tms));
    run.Drive("TDI", std::string(1, tdi));
    run.RisingEdge("TCK");
    run.FallingEdge("TCK");
  };
  for (char tms : std::string("01100")) cycle(tms);
  const std::string instruction = "1100";  // IJTAG_ON, LSB first.
  for (size_t i = 0; i < instruction.size(); ++i) {
    cycle(i + 1 == instruction.size() ? '1' : '0', instruction[i]);
  }
  for (char tms : std::string("10100")) cycle(tms);
  cycle('0');  // Shift one known zero into unknown storage.
  const pattern::TapExecution before(run);
  pattern::TapExecution trial(run);
  trial.Drive("TDI", "1");
  bool rejected = false;
  try {
    trial.RisingEdge("TCK");
  } catch (const std::runtime_error& error) {
    const std::string message = error.what();
    rejected = message.find("CaptureEn and ShiftEn") != std::string::npos;
  }
  Require(rejected && run.SameState(before) && run.Value("TDO") == "x",
          "a conflicting trial must not change the original TAP snapshot");
  cycle('1');
  Require(run.Value("core.r", true) == "00xxxxxx" &&
              run.Value("core.r") == "xxxxxxxx",
          "the valid shift keeps partially known data separate from update");
  cycle('1');
  Require(run.Value("core.r") == "00xxxxxx" &&
              !run.TakeControlEvents().count(netlist.node_ids.at("core.r")),
          "the falling update must not record a partially known write");
}

void TestSharedTapEdge(bool producer_first, const std::string& control,
                       bool separate_clocks = false) {
  const std::string producer = producer_first ? "a_source" : "z_source";
  pattern::Design design;
  design.AddIcl("shared_edge.icl", R"(
Module EdgeCell {
  ScanInPort si; ScanOutPort so { Source r; }
  SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
  UpdateEnPort update; TCKPort clock;
  ToCaptureEnPort capture_out { Source capture; }
  ToShiftEnPort shift_out { Source shift; }
  ToUpdateEnPort update_out { Source update; }
  ScanRegister r { ScanInSource si; CaptureSource 1'b1; }
  ScanInterface client {
    Port si; Port so; Port select; Port capture; Port shift; Port update;
    Port clock;
  }
}
Module SharedEdge {
  Instance producer Of EdgeCell;
  Instance sink Of EdgeCell { InputPort )" +
                                       control + " = producer." + control +
                                       R"(_out; }
  AccessLink )" + producer + R"( Of STD_1149_1_2001 {
    BSDLEntity ProbeA;
    IJTAG_ON { ScanInterface { producer.client; } }
    IJTAG_OFF { ScanInterface { producer.client; } }
  }
  AccessLink m_sink Of STD_1149_1_2001 {
    BSDLEntity ProbeB;
    IJTAG_ON { ScanInterface { sink.client; } }
    IJTAG_OFF { ScanInterface { sink.client; } }
  }
})");
  for (const std::string suffix : {"A", "B"}) {
    auto bsdl =
        ReadFile("tests/cases/ours/pattern_generation/access_link/simple.bsdl");
    std::vector<std::string> tokens{"AccessProbe", "TDI", "TDO", "TMS", "TRST"};
    if (separate_clocks) tokens.push_back("TCK");
    for (const auto& token : tokens) {
      const auto replacement =
          token == "AccessProbe" ? "Probe" + suffix
          : token == "TCK"
              ? ((suffix == "A") == producer_first ? "TCK_A" : "TCK_Z")
              : token + suffix;
      size_t at = 0;
      while ((at = bsdl.find(token, at)) != std::string::npos) {
        bsdl.replace(at, token.size(), replacement);
        at += replacement.size();
      }
    }
    design.AddBsdl("probe" + suffix + ".bsdl", bsdl, "Probe" + suffix);
  }
  const auto network = pattern::ElaborateTapNetwork(design, "SharedEdge");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(network.netlist));
  const auto restored = pattern::ElaborateTapNetwork(flat, "SharedEdge");
  pattern::TapExecution run(network.netlist), copy(restored.netlist);
  for (auto* engine : {&run, &copy}) {
    for (const auto* reset : {"TRSTA", "TRSTB"}) {
      engine->Drive(reset, "0");
      engine->Drive(reset, "1");
    }
  }
  const auto cycle = [&](char tms, char tdi = '0') {
    for (auto* engine : {&run, &copy}) {
      engine->Drive("TMSA", std::string(1, tms));
      engine->Drive("TMSB", std::string(1, tms));
      engine->Drive("TDIA", std::string(1, tdi));
      engine->Drive("TDIB", std::string(1, tdi));
      const std::vector<std::string> clocks =
          separate_clocks ? std::vector<std::string>{"TCK_A", "TCK_Z"}
                          : std::vector<std::string>{"TCK"};
      if (separate_clocks) {
        const auto& netlist =
            engine == &run ? network.netlist : restored.netlist;
        std::set<size_t> ids;
        for (const auto& clock : clocks) ids.insert(netlist.node_ids.at(clock));
        engine->RisingEdge(ids);
        engine->FallingEdge(ids);
      } else {
        engine->RisingEdge("TCK");
        engine->FallingEdge("TCK");
      }
    }
    for (const auto* cell : {"producer.r", "sink.r"}) {
      Require(run.Value(cell) == copy.Value(cell) &&
                  run.Value(cell, true) == copy.Value(cell, true),
              "shared-edge original and flat state agree");
    }
  };
  cycle('0');
  for (char tms : std::string("1100")) cycle(tms);
  const std::string instruction = "1100";
  for (size_t i = 0; i < instruction.size(); ++i) {
    cycle(i + 1 == instruction.size() ? '1' : '0', instruction[i]);
  }
  cycle('1');
  cycle('0');
  for (char tms : std::string("100")) cycle(tms);
  Require(
      run.Value("producer.r", true) == "1" && run.Value("sink.r", true) == "1",
      "shared TCK capture uses all current controller outputs");
  cycle('1', '0');
  Require(run.Value("producer.r", true) == "0" &&
              run.Value("sink.r", true) == "0" && run.Value("sink.r") == "x",
          "shared TCK shift uses current controls without updating held data");
  cycle('1');
  Require(run.Value("producer.r") == "0" && run.Value("sink.r") == "0",
          "shared TCK update uses all current controller outputs");
  cycle('0');
  if (producer_first && control == "capture") {
    const auto started = std::chrono::steady_clock::now();
    for (size_t i = 0; i < 1000; ++i) cycle('0');
    Require(run.Value("producer.r") == "0" && run.Value("sink.r") == "0",
            "shared idle edges preserve both held registers");
    std::cout << "shared TAP replay: taps=2 roots=" << (separate_clocks ? 2 : 1)
              << " cycles=1000 forms=2 seconds="
              << std::chrono::duration<double>(
                     std::chrono::steady_clock::now() - started)
                     .count()
              << '\n';
  }
}

void TestSimultaneousClientUpdates() {
  pattern::Design design;
  design.AddIcl("clients.icl", R"(
Module Clients {
 ScanInPort si[1:0]; SelectPort sel[1:0];
 CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister a[3:0] {ScanInSource si[0]; CaptureSource a; ResetValue 0;}
 ScanRegister b[3:0] {ScanInSource si[1]; CaptureSource b; ResetValue 0;}
 ScanOutPort so0 {Source a[0];} ScanOutPort so1 {Source b[0];}
 ScanInterface first {Port si[0];Port so0;Port sel[0];Port ce;Port se;Port ue;Port ck;}
 ScanInterface second {Port si[1];Port so1;Port sel[1];Port ce;Port se;Port ue;Port ck;}
})");
  const auto network = pattern::Elaborate(design, "Clients");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(network));
  const auto restored = pattern::Elaborate(flat, "Clients");
  pattern::NetworkState original(network), copy(restored);
  pattern::TapExecution bindings(network), flat_bindings(restored);
  for (auto* state : {&original, &copy}) {
    state->SetGlobalReset('1', '1');
    state->Reset();
    state->SetGlobalReset('0', '0');
  }
  const auto edge = [&](bool rising, const std::string& serial, char capture,
                        char shift, char update) {
    for (auto* state : {&original, &copy}) {
      const auto& netlist = state == &original ? network : restored;
      const auto& ports = state == &original
                              ? bindings.RegisterInterfaces()
                              : flat_bindings.RegisterInterfaces();
      for (const auto& [name, bits] :
           std::map<std::string, std::string>{{"si", serial},
                                              {"sel", "11"},
                                              {"ce", std::string(1, capture)},
                                              {"se", std::string(1, shift)},
                                              {"ue", std::string(1, update)}}) {
        state->Drive(netlist.node_ids.at(name), bits);
      }
      const auto clock = netlist.node_ids.at("ck");
      state->Drive(clock, rising ? "0" : "1");
      const auto prior = state->Value(clock);
      state->Drive(clock, rising ? "1" : "0");
      const char tick = prior == (rising ? "0" : "1") &&
                                state->Value(clock) == (rising ? "1" : "0")
                            ? '1'
                            : '0';
      const std::map<std::pair<size_t, int64_t>, char> clocks{
          {{clock, 0}, tick}};
      std::map<size_t, pattern::ScanControl> controls;
      for (const auto* name : {"a", "b"}) {
        const auto id = netlist.node_ids.at(name);
        controls.emplace(id, pattern::EffectiveScanControl(
                                 netlist, *state, ports.at(id), {}, clocks));
      }
      state->Clock(controls, rising);
    }
    for (const auto* name : {"a", "b"}) {
      Require(original.Value(network.node_ids.at(name)) ==
                  copy.Value(restored.node_ids.at(name)),
              "simultaneous original and flat held storage agree at each edge");
    }
  };
  edge(true, "00", '1', '0', '0');
  edge(false, "00", '1', '0', '0');
  for (size_t i = 0; i < 4; ++i) {
    const std::string serial{"0110"[i], "1011"[i]};
    edge(true, serial, '0', '1', '0');
    edge(false, serial, '0', '1', '0');
  }
  edge(true, "00", '0', '0', '1');
  Require(original.Value(network.node_ids.at("a")) == "0000" &&
              original.Value(network.node_ids.at("b")) == "0000",
          "both client values remain old before the update falling edge");
  edge(false, "00", '0', '0', '1');
  Require(original.Value(network.node_ids.at("a")) == "1101" &&
              original.Value(network.node_ids.at("b")) == "0110",
          "one shared clock falling edge updates both standalone clients");
}

void TestInsertedTapStatePins() {
  const std::string base = "tests/cases/pass/tessent/eda/";
  for (const std::string chip : {"chip", "cpu"}) {
    const std::string top = chip + "_top_rtl1_tessent_tap_main";
    const auto controller_file =
        top +
        (chip == "chip" ? "_fb33604de4d0ce75.icl" : "_b7af6fb4632f65f4.icl");
    const auto fsm = top + (chip == "chip" ? "_fsm_bf20eb113a8d5606.icl"
                                           : "_fsm_d07eb7cc9449614a.icl");
    pattern::Design design;
    for (const auto& file : {controller_file, fsm})
      design.AddIcl(file, ReadFile(base + file));
    const auto source = pattern::ElaborateTapNetwork(design, top);
    Require(source.taps.size() == 1, "recognize the inserted TAP controller");
    pattern::Design flat;
    flat.AddIcl("flat.icl", pattern::SerializeIcl(source.netlist));
    const auto restored = pattern::ElaborateTapNetwork(flat, top);
    for (const auto* model : {&source.netlist, &restored.netlist}) {
      pattern::TapExecution run(*model);
      run.Drive("trst", "0");
      run.FallingEdge("tck");
      Require(run.Value("fsm_state") == "1111" && run.Value("tdo_en") == "0",
              "reset state and TDO output enable follow the declared TAP");
      run.Drive("trst", "1");
      const std::string modes = "01001";
      const std::vector<std::string> states{"1110", "0111", "0110", "0010",
                                            "0001"};
      for (size_t i = 0; i < modes.size(); ++i) {
        run.Drive("tms", std::string(1, modes[i]));
        run.RisingEdge("tck");
        Require(run.Value("fsm_state") == states[i],
                "TAP state follows its RefEnum");
        Require(
            run.Value("capture_dr_en") == (i == 3 ? "1" : "0") &&
                run.Value("tdo_en") == (i == 4 ? "1" : "0"),
            "inserted TAP holds its negative-edge enables across rising TCK");
        run.FallingEdge("tck");
        Require(run.Value("tdo_en") == (i == 3 ? "1" : "0"),
                "TDO enable follows the shift window");
        Require(run.Value("capture_dr_en") == (i == 2 ? "1" : "0"),
                "capture enable is retimed on falling TCK");
      }
      for (char mode : std::string("1011")) {
        run.Drive("tms", std::string(1, mode));
        run.RisingEdge("tck");
        run.FallingEdge("tck");
      }
      Require(run.Value("fsm_state") == "0100" && run.Value("fsm.irSel") == "0",
              "inserted TAP keeps the data path in Select-IR");
      for (unsigned step = 0; step < 2; ++step) {
        run.Drive("tms", "0");
        run.RisingEdge("tck");
        run.FallingEdge("tck");
      }
      Require(run.Value("tdo_en") == "1" && run.Value("fsm.irSel") == "1",
              "inserted TAP shifts its instruction");
      const auto& tap_name = model->taps.begin()->first;
      Require(run.ReadTdo(tap_name) == '1', "TDO presents the captured IR LSB");
      run.RisingEdge("tck");
      Require(run.Value("tdo") == "1" && run.ReadTdo(tap_name) == '1',
              "inserted TAP holds TDO while high");
      run.FallingEdge("tck");
      Require(run.ReadTdo(tap_name) == '0', "next IR bit is visible while low");
      run.ApplyInputs({{model->node_ids.at("trst"), "0"}});
      Require(
          run.Value("tdo_en") == "0" && run.Value("test_logic_reset") == "0",
          "inserted TAP disables TDO immediately on external reset");
      run.Drive("trst", "1");
      const auto cycle = [&](char mode) {
        run.Drive("tms", std::string(1, mode));
        run.RisingEdge("tck");
        run.FallingEdge("tck");
      };
      run.Drive("tdi", "0");
      for (char mode : std::string("01100000110")) cycle(mode);
      const size_t ir = model->node_ids.at("instruction");
      Require(run.InRunTestIdle() && run.Value("instruction") == "0000",
              "load a non-reset inserted TAP instruction");
      pattern::TapExecution asynchronous(run);
      asynchronous.TakeResetEvents();
      asynchronous.Drive("trst", "0");
      Require(asynchronous.Value("instruction") == "1111" &&
                  asynchronous.TakeResetEvents().count(ir) == 1,
              "external TRST resets the instruction without a clock edge");

      cycle('1');
      cycle('1');
      run.TakeResetEvents();
      run.Drive("tms", "1");
      run.RisingEdge("tck");
      Require(
          run.Value("test_logic_reset") == "0" &&
              run.Value("instruction") == "0000" &&
              run.TakeResetEvents().count(ir) == 0,
          "TMS reset leaves the inserted instruction held until falling TCK");
      run.FallingEdge("tck");
      Require(run.Value("instruction") == "1111" &&
                  run.TakeResetEvents().count(ir) == 1,
              "falling TCK applies and records the inserted instruction reset");
    }
  }
}

void TestExportedTdoPhase() {
  const std::string base =
      "tests/cases/ours/pattern_generation/tessent_hierarchical_tap/";
  pattern::Design design;
  design.AddIcl("complete.icl", ReadFile(base + "singleA/complete.icl"));
  design.AddBsdl("ProbeA.bsdl", ReadFile(base + "ProbeA.bsdl"), "ProbeA");
  const auto source = pattern::ElaborateTapNetwork(design, "ChipA");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(source.netlist));
  const auto restored = pattern::ElaborateTapNetwork(flat, "ChipA");
  for (const auto* model : {&source.netlist, &restored.netlist}) {
    pattern::TapExecution run(*model);
    run.Drive("TRSTA", "0");
    run.Drive("TRSTA", "1");
    run.Drive("TDIA", "0");
    const auto sample = [&](char expected) {
      Require(run.ReadTdo("tapA") == expected &&
                  run.Value("TDOA") == std::string(1, expected) &&
                  run.Value("TDOA", true) == std::string(1, expected) &&
                  run.Value("tapA.tdo") == std::string(1, expected),
              "TDO holds its previous bit until the falling edge");
    };
    // Capture the BSDL IDCODE ending in ...0011. Each rising edge consumes a
    // bit. Only the falling edge publishes the next serial bit at the pin.
    for (char mode : std::string("01000")) {
      run.Drive("TMSA", std::string(1, mode));
      run.RisingEdge("TCKA");
      run.FallingEdge("TCKA");
    }
    sample('1');
    run.RisingEdge("TCKA");
    sample('1');
    run.ApplyInputs({{model->node_ids.at("TDIA"), "1"}});
    sample('1');
    run.FallingEdge("TCKA");
    sample('0');
    run.Drive("TCKA", "x");
    sample('0');
    run.Drive("TCKA", "1");
    sample('0');
    run.Drive("TCKA", "0");
    // The IR capture pattern ends in 01. A parallel pin application can
    // close the TDO latch without advancing the controller.
    for (char mode : std::string("111100")) {
      run.Drive("TMSA", std::string(1, mode));
      run.RisingEdge("TCKA");
      run.FallingEdge("TCKA");
    }
    sample('1');
    run.ApplyInputs({{model->node_ids.at("TCKA"), "1"}});
    run.Drive("TRSTA", "0");
    sample('1');
  }
}

void TestMidpointTapPinEdges() {
  const std::string base =
      "tests/cases/ours/pattern_generation/tessent_hierarchical_tap/";
  const auto board = ReadFile(base + "board_midpoint/board.icl");
  const auto load = [&](const std::string& wiring) {
    pattern::Design design;
    for (const auto* file : {"singleA/complete.icl", "singleB/complete.icl"})
      design.AddIcl(file, ReadFile(base + file));
    for (const std::string entity : {"ProbeA", "ProbeB"})
      design.AddBsdl(entity + ".bsdl", ReadFile(base + entity + ".bsdl"),
                     entity);
    design.AddIcl("board.icl", wiring);
    return design;
  };
  auto extended = board;
  extended.insert(extended.rfind('}'), R"(
    Instance extra Of TapCell;
    AccessLink third Of STD_1149_1_2001 {
      BSDLEntity AccessProbe;
      IJTAG_ON { ScanInterface {extra.client;} }
      IJTAG_OFF { ScanInterface {extra.client;} }
    })");
  auto three = load(extended);
  three.AddBsdl("simple.bsdl", ReadFile(base + "../access_link/simple.bsdl"),
                "AccessProbe");
  std::string error;
  try {
    pattern::ElaborateTapNetwork(three, "Board");
  } catch (const std::exception& e) {
    error = e.what();
  }
  Require(error.find("outside the bound network") != std::string::npos,
          ("an unrelated TAP must have a bound serial path: " + error).c_str());
  auto design = load(board);
  const auto source = pattern::ElaborateTapNetwork(design, "Board");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(source.netlist));
  const auto restored = pattern::ElaborateTapNetwork(flat, "Board");
  for (const auto* net : {&source.netlist, &restored.netlist}) {
    const auto& b = net->taps.at("cB.tapA");
    Require(b.pins.at("tap_scan_in") == net->node_ids.at("DINA"),
            "both logical interfaces use the physical board input");
    const std::set<size_t> clocks{net->node_ids.at("CKA"),
                                  net->node_ids.at("CKB")};
    for (bool simultaneous : {false, true}) {
      pattern::TapExecution run(*net);
      Require(!run.RegisterOwners()
                   .at(b.instruction_register)
                   .count(net->node_ids.at("cA.a.value")),
              "the downstream TAP cannot clock the upstream instrument");
      for (const auto* reset : {"RSA", "RSB"}) {
        run.Drive(reset, "0");
        run.Drive(reset, "1");
      }
      for (const auto* clock : {"CKA", "CKB"}) run.Drive(clock, "0");
      const auto cycle = [&](char mode, char bit) {
        run.Drive("MSA", std::string(1, mode));
        run.Drive("MSB", std::string(1, mode));
        run.Drive("DINA", std::string(1, bit));
        const auto before = run.Value("DOUTA");
        if (simultaneous) {
          run.RisingEdge(clocks);
        } else {
          run.RisingEdge("CKA");
          Require(
              run.Value("cB.tapA.tdi") == before &&
                  run.Value("cB.TDIB") == before &&
                  run.Value("cB.tapA.IJTAG_ON_to_scan_in") == before,
              "B ingress holds the physical A output while A clock is high");
          run.RisingEdge("CKB");
        }
        run.FallingEdge(clocks);
      };
      for (char mode : std::string("01100")) cycle(mode, '0');
      // Load B's IJTAG_ON (0011), then A's BYPASS (1111), low bit first.
      const std::string ir = "11001111";
      for (size_t i = 0; i < ir.size(); ++i)
        cycle(i + 1 == ir.size() ? '1' : '0', ir[i]);
      cycle('1', '0');
      cycle('0', '0');
      Require(run.Value("cA.tapA.INSTRUCTION") == "1111" &&
                  run.Value("cB.tapA.INSTRUCTION") == "0011",
              "IR data passes through the upstream capture/shift register");
      for (char mode : std::string("100")) cycle(mode, '0');
      // One bypass bit precedes B's four-bit instrument.
      const std::string dr = "10101";
      for (size_t i = 0; i < dr.size(); ++i)
        cycle(i + 1 == dr.size() ? '1' : '0', dr[i]);
      cycle('1', '0');
      cycle('0', '0');
      Require(run.Value("cB.a.value") == "0101",
              "B instrument receives A's pre-edge BYPASS serial output");
    }
  }
}

void TestExportedTapControllerOutputs() {
  const std::string fixture =
      "tests/cases/ours/pattern_generation/tessent_hierarchical_tap/";
  pattern::Design design;
  for (const auto* file : {"singleA/complete.icl", "singleB/complete.icl",
                           "board_distinct/board.icl"}) {
    design.AddIcl(file, ReadFile(fixture + file));
  }
  for (const std::string entity : {"ProbeA", "ProbeB"}) {
    design.AddBsdl(entity + ".bsdl", ReadFile(fixture + entity + ".bsdl"),
                   entity);
  }
  const auto source = pattern::ElaborateTapNetwork(design, "Board");
  Require(source.taps.size() == 2, "both exported TAP FSMs must be bound");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(source.netlist));
  const auto restored = pattern::ElaborateTapNetwork(flat, "Board");
  for (const auto* model : {&source.netlist, &restored.netlist}) {
    pattern::TapExecution run(*model);
    run.Drive("RSA", "0");
    Require(run.Value("cA.tapA.fsm.tlr") == "1" &&
                run.Value("cA.tapA.fsm.irSel") == "0" &&
                run.Value("cB.tapA.fsm.tlr") == "x" &&
                run.Value("cA.tapA.IJTAG_ON_reset_inv") == "0" &&
                run.Value("cA.tapA.IJTAG_ON_capture_en") == "0",
            "only the reset TAP enters Test-Logic-Reset asynchronously");
    run.Drive("RSB", "0");
    run.Drive("RSA", "1");
    run.Drive("RSB", "1");
    // Idle, Select-DR, Select-IR, Capture, Shift, Exit1, Pause, Exit2, Update,
    // Idle.
    const std::string tms = "0110010110";
    const std::string ir = "0011111110";
    for (size_t i = 0; i < tms.size(); ++i) {
      run.Drive("MSA", std::string(1, tms[i]));
      run.RisingEdge("CKA");
      Require(run.Value("cA.tapA.fsm.irSel") == std::string(1, ir[i]) &&
                  run.Value("cA.tapA.fsm.tlr") == "0" &&
                  run.Value("cB.tapA.fsm.tlr") == "1",
              "typed TAP outputs follow only their local rising clock edge");
      run.FallingEdge("CKA");
    }
    run.Assume(model->node_ids.at("cA.a.value"), "1011");
    run.Drive("MSA", "1");
    for (int i = 0; i < 5; ++i) {
      run.RisingEdge("CKA");
      run.FallingEdge("CKA");
    }
    Require(
        run.Value("cA.tapA.fsm.tlr") == "1" &&
            run.Value("cA.a.value") == "1011",
        "TMS resets its TAP without asserting the explicit instrument TRST");
    run.Drive("DINB", "1");
    const auto clock_b = [&](char tms_b) {
      run.Drive("MSB", std::string(1, tms_b));
      run.RisingEdge("CKB");
      run.FallingEdge("CKB");
    };
    for (char mode : std::string("01100000110")) clock_b(mode);
    Require(run.Value("cB.tapA.INSTRUCTION") == "1111", "BYPASS is selected");
    clock_b('1');
    clock_b('0');
    Require(run.Value("cB.tapA.IJTAG_OFF_capture_en") == "1",
            "capture phase at host");
    clock_b('0');
    Require(run.Value("cB.tapA.IJTAG_OFF_shift_en") == "1",
            "shift phase at host");
    clock_b('1');
    clock_b('1');
    Require(run.Value("cB.tapA.IJTAG_OFF_update_en") == "1",
            "update phase at host");
    Require(run.Value("cB.tapA.BYPASS", true) == "1", "updated serial bit");
    run.RisingEdge("CKA");
    run.FallingEdge("CKA");
    Require(run.Value("cB.tapA.BYPASS", true) == "1",
            "an edge on another TAP cannot invalidate a held shift bit");
  }
}

void TestIndependentTapPhases() {
  const std::string fixture =
      "tests/cases/ours/pattern_generation/multiple_taps/";
  pattern::Design design;
  design.AddIcl("independent.icl", ReadFile(fixture + "multiple_explicit.icl"));
  for (const auto* entity : {"ProbeA", "ProbeB"}) {
    design.AddBsdl("models.bsdl", ReadFile(fixture + "models.bsdl"), entity);
  }
  const auto network = pattern::ElaborateTapNetwork(design, "MultiTapTop");
  pattern::Design flat;
  flat.AddIcl("flat.icl", pattern::SerializeIcl(network.netlist));
  const auto restored = pattern::ElaborateTapNetwork(flat, "MultiTapTop");
  pattern::TapExecution run(network.netlist), copy(restored.netlist);
  for (auto* engine : {&run, &copy}) {
    for (const auto* reset : {"TRSTA", "TRSTB"}) {
      engine->Drive(reset, "0");
      engine->Drive(reset, "1");
    }
  }
  const auto cycle = [&](char a, char b, char ai = '0', char bi = '0') {
    for (auto* engine : {&run, &copy}) {
      const auto& netlist = engine == &run ? network.netlist : restored.netlist;
      engine->Drive({{netlist.node_ids.at("TMSA"), std::string(1, a)},
                     {netlist.node_ids.at("TMSB"), std::string(1, b)},
                     {netlist.node_ids.at("TDIA"), std::string(1, ai)},
                     {netlist.node_ids.at("TDIB"), std::string(1, bi)}});
      engine->RisingEdge("TCK");
      engine->FallingEdge("TCK");
    }
    for (const auto* cell :
         {"a.value", "b.value", "tapA.INSTRUCTION", "tapB.INSTRUCTION"}) {
      Require(run.Value(cell) == copy.Value(cell) &&
                  run.Value(cell, true) == copy.Value(cell, true),
              "independent original and flat edge state agree");
    }
  };
  cycle('0', '0');
  for (char tms : std::string("1100")) cycle(tms, tms);
  for (size_t i = 0; i < 4; ++i) {
    cycle(i == 3 ? '1' : '0', i == 3 ? '1' : '0', "0100"[i], "1100"[i]);
  }
  cycle('1', '1');
  cycle('0', '0');
  Require(run.Value("tapA.INSTRUCTION") == "0010" &&
              run.Value("tapB.INSTRUCTION") == "0011",
          "independent phase setup retains different instructions");
  for (size_t i = 0; i < 4; ++i) cycle("1100"[i], "0100"[i]);
  Require(run.Value("tapA.INSTRUCTION", true) == "0001" &&
              run.Value("b.value", true) == "xxxx",
          "mixed paths reach IR and DR capture on the same rising edge");
  for (size_t i = 0; i < 4; ++i) {
    cycle(i == 3 ? '1' : '0', i == 3 ? '1' : '0', "1100"[i], "1011"[i]);
  }
  for (auto* engine : {&run, &copy}) {
    engine->Drive("TMSA", "1");
    engine->Drive("TMSB", "1");
    engine->RisingEdge("TCK");
    Require(engine->Value("tapA.INSTRUCTION") == "0010" &&
                engine->Value("b.value") == "0000",
            "both held values remain old before the shared falling edge");
    engine->FallingEdge("TCK");
    Require(
        engine->Value("tapA.INSTRUCTION") == "0011" &&
            engine->Value("b.value") == "1101" &&
            engine->Value("tapB.INSTRUCTION") == "0011" &&
            engine->Value("a.value") == "0000",
        "one falling edge updates IR and DR without changing other storage");
  }
}

void TestEquivalentClockBatch() {
  const std::string fixture =
      "tests/cases/ours/pattern_generation/multiple_taps/";
  auto source = ReadFile(fixture + "multiple_explicit.icl");
  auto models = ReadFile(fixture + "models.bsdl");
  size_t at = models.find("entity ProbeB");
  Require(at != std::string::npos, "second TAP model exists");
  while ((at = models.find("TCK", at)) != std::string::npos) {
    models.replace(at, 3, "TCKB");
    at += 4;
  }
  const auto replace = [&](const std::string& from, const std::string& to) {
    const auto position = source.find(from);
    Require(position != std::string::npos, "clock fixture substitution exists");
    source.replace(position, from.size(), to);
  };
  replace("Module TapCell {",
          "Module TapCell { DataInPort observed[3:0]; DataOutPort q[3:0] { "
          "Source value; }");
  replace("ScanInSource si; ResetValue",
          "ScanInSource si; CaptureSource observed; ResetValue");
  replace("Module MultiTapTop {", "Module MultiTapTop { TCKPort extra;");
  replace("InputPort reset = TRSTA;",
          "InputPort reset = TRSTA; InputPort clock = extra; InputPort "
          "observed = b.q;");
  replace("InputPort reset = TRSTB;",
          "InputPort reset = TRSTB; InputPort observed = a.q;");
  pattern::Design design;
  design.AddIcl("clock-batch.icl", source);
  for (const std::string entity : {"ProbeA", "ProbeB"}) {
    design.AddBsdl("models.bsdl", models, entity);
  }
  const auto netlist =
      pattern::ElaborateTapNetwork(design, "MultiTapTop").netlist;
  pattern::Design flat_design;
  flat_design.AddIcl("flat.icl", pattern::SerializeIcl(netlist));
  const auto flat =
      pattern::ElaborateTapNetwork(flat_design, "MultiTapTop").netlist;
  for (const auto* model : {&netlist, &flat}) {
    const auto id = [&](const std::string& name) {
      return model->node_ids.at(name);
    };
    pattern::TapExecution run(*model);
    run.Drive({{id("TRSTA"), "0"}, {id("TRSTB"), "0"}});
    run.Drive({{id("TRSTA"), "1"}, {id("TRSTB"), "1"}});
    const std::vector<std::set<size_t>> invalid{
        {},
        {id("extra")},
        {id("TCK"), id("TDIA")},
        {id("TCK"), id("a.clock")},
        {id("TCK"), model->nodes.size()}};
    for (const auto& clocks : invalid) {
      for (bool rising : {false, true}) {
        const pattern::NetworkState before(run.State());
        bool rejected = false;
        try {
          if (rising)
            run.RisingEdge(clocks);
          else
            run.FallingEdge(clocks);
        } catch (const std::exception&) {
          rejected = true;
        }
        Require(rejected && run.State().SameState(before),
                "invalid clock batch leaves the entire state unchanged");
      }
    }
    const auto single_cycle = [&](char tms, char tdi = '0') {
      run.Drive({{id("TMSA"), std::string(1, tms)},
                 {id("TDIA"), std::string(1, tdi)}});
      run.RisingEdge("TCK");
      run.FallingEdge("TCK");
    };
    single_cycle('0');
    for (char tms : std::string("1100")) single_cycle(tms);
    for (size_t tick = 0; tick < 4; ++tick) {
      single_cycle(tick == 3 ? '1' : '0', std::string("1100")[tick]);
    }
    single_cycle('1');
    single_cycle('0');
    Require(run.Value("tapA.INSTRUCTION") == "0011" &&
                run.Value("tapB.INSTRUCTION") == "0010" &&
                run.Value("extra") == "x",
            "singleton edges advance only the observed TAP and clock");
    const std::set<size_t> clocks{id("TCK"), id("TCKB"), id("extra")};
    const auto cycle = [&](char tms, char a = '0', char b = '0') {
      run.Drive({{id("TMSA"), std::string(1, tms)},
                 {id("TMSB"), std::string(1, tms)},
                 {id("TDIA"), std::string(1, a)},
                 {id("TDIB"), std::string(1, b)}});
      run.RisingEdge(clocks);
      run.FallingEdge(clocks);
    };
    for (size_t tick = 0; tick < 5; ++tick) cycle('1');
    cycle('0');
    Require(run.Value("tapA.INSTRUCTION") == "0010" &&
                run.Value("tapB.INSTRUCTION") == "0010" &&
                run.Value("extra") == "0",
            "batch reset clocks include extra roots without their own TAP");
    for (char tms : std::string("1100")) cycle(tms);
    for (size_t tick = 0; tick < 4; ++tick) {
      const char bit = std::string("1100")[tick];
      cycle(tick == 3 ? '1' : '0', bit, bit);
    }
    cycle('1');
    cycle('0');
    for (char tms : std::string("100")) cycle(tms);
    for (size_t tick = 0; tick < 4; ++tick) {
      cycle(tick == 3 ? '1' : '0', std::string("1010")[tick],
            std::string("0101")[tick]);
    }
    Require(run.Value("a.value") == "0000" && run.Value("b.value") == "0000" &&
                run.Value("a.value", true) == "0101" &&
                run.Value("b.value", true) == "1010",
            "equivalent roots shift separate lanes before the common update");
    cycle('1');
    Require(run.Value("a.value") == "0101" && run.Value("b.value") == "1010",
            "one batch updates both held values including the extra-root "
            "instrument");
    cycle('0');
    for (char tms : std::string("100")) cycle(tms);
    Require(run.Value("a.value", true) == "1010" &&
                run.Value("b.value", true) == "0101",
            "cross-root captures sample the old shared held state");
  }
}

void TestInstructionReset() {
  const std::string directory =
      "tests/cases/ours/pattern_generation/access_link/";
  auto source = ReadFile(directory + "simple.icl");
  source.insert(source.find("ScanRegister r"), "ResetPort rst; ");
  source.insert(
      source.find("ScanInSource si;") + std::string("ScanInSource si;").size(),
      " ResetValue 8'b0;");
  source.insert(source.find("InputPort mode"), "InputPort rst = 1'b0; ");
  pattern::Design design;
  design.AddIcl("instruction-reset.icl", source);
  design.AddBsdl("simple.bsdl", ReadFile(directory + "simple.bsdl"),
                 "AccessProbe");
  auto network = pattern::ElaborateTapNetwork(design, "AccessTop");
  // A lowered decode-driven reset isolates IR-event propagation from port
  // rules.
  network.netlist.nodes.at(network.netlist.node_ids.at("core.rst"))
      .inputs["Source"] = {{network.netlist.node_ids.at("tap.long_setup"), 0}};
  pattern::CheckCombinationalConnections(network.netlist);
  pattern::TapExecution run(network.netlist);
  run.Drive("TRST", "0");
  run.Drive("TRST", "1");
  const auto cycle = [&](char tms, char tdi = '0') {
    run.Drive("TMS", std::string(1, tms));
    run.Drive("TDI", std::string(1, tdi));
    run.RisingEdge("TCK");
    run.FallingEdge("TCK");
  };
  cycle('0');
  for (char tms : std::string("1100")) cycle(tms);
  const std::string instruction = "1100";
  for (size_t i = 0; i < instruction.size(); ++i)
    cycle(i == 3 ? '1' : '0', instruction[i]);
  Require(run.Value("core.r") == "xxxxxxxx",
          "instruction shift does not assert decoded reset");
  cycle('1');
  Require(run.Value("core.r") == "00000000",
          "instruction latch immediately propagates decoded reset");
}
void TestLongChain() {
  const size_t count = 1000;
  std::string source = R"(Module Cell {
    ScanInPort si; ScanOutPort so { Source r[0]; }
    SelectPort sel; ShiftEnPort se; CaptureEnPort ce; UpdateEnPort ue;
    ScanRegister r[7:0] { ScanInSource si; }
    ScanInterface client { Port si; Port so; Port sel; Port se; Port ce; Port ue; }
  } Module LongChain { )";
  std::string interfaces;
  for (size_t i = 0; i < count; ++i) {
    const auto name = "u" + std::to_string(i);
    source += "Instance " + name + " Of Cell;";
    interfaces += name + ".client;";
  }
  source +=
      "AccessLink tap Of STD_1149_1_2001 { BSDLEntity AccessProbe; IJTAG_ON { "
      "ScanInterface {" +
      interfaces + "} } IJTAG_OFF { ScanInterface {" + interfaces + "} } } }";
  pattern::Design design;
  design.AddIcl("long.icl", source);
  design.AddBsdl(
      "simple.bsdl",
      ReadFile("tests/cases/ours/pattern_generation/access_link/simple.bsdl"),
      "AccessProbe");
  const auto network = pattern::ElaborateTapNetwork(design, "LongChain");
  const auto started = std::chrono::steady_clock::now();
  pattern::TapExecution run(network.netlist);
  Require(run.Value("u999.r") == "xxxxxxxx",
          "large serial network retains unknown initial state");
  std::cout << "TAP runtime: interfaces=" << count << " construction seconds="
            << std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                             started)
                   .count()
            << '\n';
}
}  // namespace
int main() {
  try {
    TestCompleteShift();
    TestImpliedToTckValues();
    TestImpliedToTmsVectorValues();
    TestEquivalentClockBatch();
    TestIndependentTapPhases();
    TestExportedTdoPhase();
    TestMidpointTapPinEdges();
    TestExportedTapControllerOutputs();
    TestInsertedTapStatePins();
    TestSimultaneousClientUpdates();
    for (const auto* control : {"capture", "shift", "update"}) {
      TestSharedTapEdge(true, control);
      TestSharedTapEdge(false, control);
      TestSharedTapEdge(true, control, true);
      TestSharedTapEdge(false, control, true);
    }
    TestFeedbackResetSnapshots();
    TestControllingEventHistory();
    TestLogicEvaluation();
    TestPinSnapshot();
    TestResetReleaseOrdering();
    TestRegisterEvents();
    TestDataRegisterStateSnapshot();
    TestDataRegisterEvents();
    TestDataRegisterFeedback();
    TestDataFeedbackClockAndRollback();
    TestOneHotSelectionFeedback();
    TestFeedbackResetPulse();
    TestFeedbackResetWaves();
    TestFeedbackResetGuards();
    TestFeedbackResetDependencyEdges();
    TestFeedbackTentativeChecks();
    TestAddressedDataEvents();
    TestAmbiguousDataAddress();
    TestDataCascadeScaleAndFeedback();
    TestTapExecution(false);
    TestTapExecution(true);
    TestTapExecution(false, true);
    TestTapExecution(false, false, true);
    TestTapExecution(false, true, false, true);
    TestTapControlSnapshot();
    TestInstructionReset();
    TestLongChain();
    std::cout << "pattern state tests passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
