// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

#include "pattern/pattern_design.h"
#include "pattern/pattern_flatten.h"
#include "pattern/pattern_tap_execution.h"

int main(int argc, char** argv) {
  if (argc != 6) {
    std::cerr
        << "usage: timed-tap-trace CONTROLLER FSM BOARD EVENTS source|flat\n";
    return 2;
  }
  try {
    pattern::Design design;
    for (int i = 1; i < 4; ++i) {
      std::ifstream input(argv[i]);
      if (!input) throw std::runtime_error("cannot open ICL input");
      design.AddIcl(argv[i],
                    std::string(std::istreambuf_iterator<char>(input), {}));
    }
    constexpr auto top = "TimedTaps";
    auto model = pattern::ElaborateTapNetwork(design, top);
    if (std::string(argv[5]) == "flat") {
      pattern::Design flat;
      flat.AddIcl("flat.icl", pattern::SerializeIcl(model.netlist));
      model = pattern::ElaborateTapNetwork(flat, top);
    }
    const auto& netlist = model.netlist;
    if (netlist.taps.size() != 2) throw std::runtime_error("expected two TAPs");
    pattern::TapExecution tap(netlist);
    for (std::string suffix : {"A", "B"}) {
      tap.Drive("ck" + suffix, "0");
      tap.Drive("ms" + suffix, "1");
      tap.Drive("di" + suffix, "0");
      tap.Drive("rs" + suffix, "1");
    }
    std::ifstream events(argv[4]);
    if (!events) throw std::runtime_error("cannot open event trace");
    int stamp, lane, event, mode, bit, expected;
    while (events >> stamp >> lane >> event >> mode >> bit >> expected) {
      const std::string suffix = lane ? "B" : "A";
      const std::string controller = "tap" + suffix;
      if (expected >= 0 && (tap.Value(controller + ".tdo_en") != "1" ||
                            tap.ReadTdo(controller) != '0' + expected))
        throw std::runtime_error("TDO mismatch on " + controller + " at " +
                                 std::to_string(stamp) + " ns");
      if (event == 0) {
        tap.ApplyInputs(
            {{netlist.node_ids.at("rs" + suffix), std::to_string(mode)}});
      } else if (event == 1) {
        tap.Drive("ms" + suffix, std::to_string(mode));
        tap.Drive("di" + suffix, std::to_string(bit));
      } else if (event == 2) {
        tap.RisingEdge("ck" + suffix);
      } else if (event == 3) {
        tap.FallingEdge("ck" + suffix);
      } else {
        throw std::runtime_error("invalid event");
      }
      std::cout << stamp;
      for (const std::string path : {"tapA", "tapB"}) {
        for (auto pin : {"fsm_state", "tdo_en", "capture_dr_en", "shift_dr_en",
                         "update_dr_en", "test_logic_reset", "fsm.irSel",
                         "host_1_to_sel", "host_bscan_to_sel", "instruction"})
          std::cout << ' ' << tap.Value(path + "." + pin);
        std::cout << ' '
                  << (tap.Value(path + ".tdo_en") == "1" ? tap.ReadTdo(path)
                                                         : '-');
      }
      std::cout << '\n';
    }
    if (!events.eof()) throw std::runtime_error("cannot read event trace");
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
