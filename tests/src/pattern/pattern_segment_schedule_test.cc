// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_schedule.h"

#include <cassert>
#include <iostream>

int main() {
  pattern::SegmentTree tree;
  tree.core = "fabric";
  tree.instruction = "port.INSTRUCTION";
  tree.capture = "01";
  tree.opcode = "10";
  tree.opcodes = {"10", "11"};
  tree.domains = {{"left", "a"}, {"right", "b"}};
  tree.banks = {{"gate", "bank"}};
  tree.leaves = {{"select", "sensor"}};
  tree.releases = {"x.enable", "y.enable"};
  tree.payload = "data";
  tree.width = 2;
  const std::string header = "iPDLLevel 0\niProcsForModule Chip\niReset\n";
  const std::string release =
      "iWrite fabric.a.x.enable 0b1\niApply\n"
      "iWrite fabric.a.y.enable 0b1\niApply\n";
  const std::string use =
      "iWrite fabric.a.bank.sensor.data 0b10\niApply\n"
      "iRead fabric.a.bank.sensor.data 0b10\niApply\n";
  const auto automatic =
      pattern::ScheduleSegments(tree, "Chip", header + use, "");
  assert(automatic && automatic->released == header + release + use);
  const auto manual =
      pattern::ScheduleSegments(tree, "Chip", header + release + use, "");
  assert(manual && manual->pattern == automatic->pattern);
  const auto replay =
      pattern::ScheduleSegments(tree, "Chip", manual->pattern, "");
  assert(replay && replay->pattern == manual->pattern);
  auto wrong = manual->pattern;
  wrong.replace(wrong.find("fabric.left 0b1"), 15, "fabric.left 0b0");
  assert(!pattern::ScheduleSegments(tree, "Chip", wrong, ""));
  assert(!pattern::ScheduleSegments(
      tree, "Chip",
      header + use + "iRead fabric.a.bank.sensor.data 0b11\niApply\n", ""));
  const auto cross = pattern::ScheduleSegments(
      tree, "Chip",
      header + use +
          "iWrite fabric.b.bank.sensor.data 0b11\niApply\n"
          "iRead fabric.a.bank.sensor.data 0b10\niApply\n",
      "");
  assert(cross &&
         cross->released.find("fabric.b.y.enable") != std::string::npos);
  std::cout << "Segment scheduling and concrete replay passed\n";
}
