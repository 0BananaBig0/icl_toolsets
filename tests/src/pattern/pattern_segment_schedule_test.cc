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
  const auto source = "\n  " + manual->pattern;
  const auto replay = pattern::ScheduleSegments(tree, "Chip", source, "");
  assert(replay && replay->pattern == manual->pattern);
  // --only_release_local_reset must preserve an already complete caller.
  assert(replay->released == source);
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

  auto wide = tree;
  wide.width = 3970;
  wide.leaves.clear();
  for (int i = 0; i < 119; ++i) {
    wide.leaves.push_back({"s" + std::to_string(i), "p" + std::to_string(i)});
  }
  // 2 domain gates + 2 releases + 1 bank gate + 119 leaf gates +
  // 66 payloads of 3970 bits fill the reader's 256 Ki-bit frame exactly.
  std::string loads = header + release;
  const auto data = ".data 0b" + std::string(wide.width, '0') + "\niApply\n";
  for (int i = 0; i < 66; ++i) {
    loads += "iWrite fabric.a.bank.p" + std::to_string(i) + data;
  }
  const auto full = pattern::ScheduleSegments(wide, "Chip", loads, "");
  assert(full && pattern::ScheduleSegments(wide, "Chip", full->pattern, ""));
  assert(!pattern::ScheduleSegments(
      wide, "Chip", loads + "iRead fabric.a.bank.p0" + data, ""));
  assert(!pattern::ScheduleSegments(
      wide, "Chip", loads + "iWrite fabric.a.bank.p66" + data, ""));

  auto long_ir = tree;
  long_ir.instruction = std::string(4084, 'r');
  // "iWrite " + 4084-byte path + " 0b10" fills a 4096-byte command.
  const auto limit =
      pattern::ScheduleSegments(long_ir, "Chip", header + use, "");
  assert(limit &&
         pattern::ScheduleSegments(long_ir, "Chip", limit->pattern, ""));
  long_ir.instruction += 'r';
  assert(!pattern::ScheduleSegments(long_ir, "Chip", header + use, ""));
  std::cout << "Segment scheduling and concrete replay passed\n";
}
