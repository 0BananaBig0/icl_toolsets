// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
#include "pattern/pattern_segment_pdl.h"

#include <cassert>
#include <iostream>

int main() {
  pattern::SegmentTree tree;
  tree.core = "bus";
  tree.instruction = "tap.INSTRUCTION";
  tree.capture = "01";
  tree.opcode = "10";
  tree.domains = {{"outer", "unit"}};
  tree.banks = {{"inner", "bank"}};
  tree.leaves = {{"open", "cell"}};
  tree.releases = {"stage.release"};
  tree.payload = "data";
  tree.width = 4;

  const std::string header = "iPDLLevel 0\niProcsForModule M\niReset\n";
  const std::string target = "bus.unit.bank.cell.data";
  const std::string group = "   iRead  " + target +
                            "[3:0] 0b01x1\n"
                            "   iWrite " +
                            target + " 0b1010\n   iApply\n";
  size_t count = 0;
  const auto check = [&](const pattern::SegmentFrame& frame) {
    assert(frame.reads.size() == 1 && frame.reads.at(target) == "01x1");
    assert(frame.writes.size() == 1 && frame.writes.at(target) == "1010");
    assert(frame.offset == header.size() + group.size() * count + 3);
    ++count;
    return true;
  };
  std::string program = header;
  for (size_t i = 0; i < 32769; ++i) program += group;
  assert(pattern::ReadSegmentPdl(tree, "M", program, "", check));
  assert(count == 32769);

  const std::string proc =
      "iProcsForModule M\n\niProc export {} {\n\n  iReset\n";
  const std::string setup =
      "iWrite tap.INSTRUCTION[1:0] 0b10\n"
      "iRead tap.INSTRUCTION 0b01\n"
      "iWrite bus.outer 0b1\niWrite bus.unit.inner 0b1\n"
      "iWrite bus.unit.bank.open 0b1\n"
      "iWrite bus.unit.stage.release 0b1\niApply\n";
  const auto wrapped = proc + setup + group + "\n}\n";
  count = 0;
  assert(pattern::ReadSegmentPdl(
      tree, "M", wrapped, "export", [&](const auto& frame) {
        if (count++ == 0) {
          assert(frame.writes.size() == 5 &&
                 frame.reads.at(tree.instruction) == "01");
          assert(frame.offset == proc.size());
        } else {
          assert(frame.offset == proc.size() + setup.size() + 3);
        }
        return true;
      }));
  assert(count == 2);
  count = 0;
  assert(
      !pattern::ReadSegmentPdl(tree, "M", wrapped, "export", [&](const auto&) {
        ++count;
        return false;
      }));
  assert(count == 1);

  const auto accept = [](const auto&) { return true; };
  for (const char* tail :
       {"iReset\n", "iWrite bus.outer 0b1\n",
        "iWrite bus.outer 0b1\niWrite bus.outer 0b0\niApply\n",
        "iRead bus.unknown 0b0\niApply\n", "iRead bus.outer[0:0] 0b0\niApply\n",
        "iRead bus.unit.bank.cell.data[2:0] 0b001\niApply\n",
        "iWrite bus.outer 0b10\niApply\n", "iWrite bus.outer $x\niApply\n",
        "iWrite bus.outer [exec echo 1]\niApply\n", "iApply -together\n",
        "iRunLoop 1 -tck\n"}) {
    assert(
        !pattern::ReadSegmentPdl(tree, "M", header + group + tail, "", accept));
  }
  assert(!pattern::ReadSegmentPdl(tree, "M", group, "", accept));
  assert(!pattern::ReadSegmentPdl(tree, "N", header + group, "", accept));
  assert(!pattern::ReadSegmentPdl(tree, "M", wrapped, "other", accept));
  assert(!pattern::ReadSegmentPdl(tree, "M", wrapped + "iApply\n", "export",
                                  accept));
  assert(!pattern::ReadSegmentPdl(tree, "M", proc + group, "export", accept));
  std::cout << "Segment PDL resolution and apply boundaries passed\n";
}
