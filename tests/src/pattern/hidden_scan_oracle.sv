// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
// Optional driver for Honza255/icl_parser's unmodified ScanRegister.
// See docs/tests/src/pattern/model-verification.md for the pinned source.
`timescale 1ns/1ps
module hidden_scan_oracle;
  bit tck, ce, se, ue, si, reset, self_capture;
  wire gate_so, target_so, tail_so;
  wire [1:0] gate, tail;
  wire [3:0] target;
  wire so = gate[0] ? tail_so : gate_so;
  bit overlap;
  wire [1:0] captured_gate = overlap ? 2'b11 : self_capture ? gate : 2'bxx;
  wire [3:0] captured_target = overlap ? 4'b1110 : 4'bxxxx;
  reg [3:0] mask;
  bit protect_tail;

  ScanRegister #(.Size(2)) g (
    si, ce, se, ue, 1'b1, reset, tck, gate_so, captured_gate, gate);
  ScanRegister #(.Size(4)) t (
    gate_so, ce, se, ue, 1'b1, reset, tck, target_so, captured_target, target);
  ScanRegister #(.Size(2)) r (
    target_so, ce, se, ue, 1'b1, reset, tck, tail_so, 2'bxx, tail);

  task automatic check_storage;
    if ((target & mask) !== ((overlap ? 4'b1111 : 4'b1011) & mask)) $fatal(1, "lost target");
    if (protect_tail && tail !== (overlap ? 2'b11 : 2'b10)) $fatal(1, "lost tail");
  endtask

  task automatic tick;
    #1 tck = 1;
    #1 check_storage();
    #1 tck = 0;
    #1 check_storage();
  endtask

  task automatic scan(input integer count, input [7:0] stream);
    ce = 1;
    tick();
    ce = 0;
    se = 1;
    for (integer i = 0; i < count; i++) begin
      si = stream[count-1-i];
      #1;
      if (self_capture && i < 2 && so !== i[0]) $fatal(1, "wrong gate read");
      tick();
    end
    se = 0;
    ue = 1;
    tick();
    ue = 0;
  endtask

  initial begin
    for (integer test = 0; test < 4; test++) begin
      mask = 0;
      protect_tail = 0;
      self_capture = 0;
      reset = 1;
      #2 reset = 0;
      // Establish gate=10, target=1011 and tail=10 before taking ownership.
      scan(8, 8'b01110101);
      if ({gate,target,tail} !== 8'b10101110) $fatal(1, "setup");
      mask = test == 1 ? 4'b0011 : 4'b1111;
      protect_tail = test == 2;
      self_capture = test == 3;
      case (test)
        0: scan(6, 6'b110100);
        1: scan(6, 6'b110000);
        2: scan(8, 8'b01110100);
        3: scan(5, 5'b10100);
      endcase
      if (gate !== 0) $fatal(1, "wrong gate update");
      $display("case %0d gate=%b target=%b tail=%b", test, gate, target, tail);
    end
    mask = 0;
    protect_tail = 0;
    self_capture = 0;
    overlap = 1;
    scan(8, 8'b11111101);
    if ({gate,target,tail} !== 8'b10111111) $fatal(1, "overlap setup");
    mask = 4'b1111;
    protect_tail = 1;
    scan(3, 3'b100);
    if ({gate,target,tail} !== 8'b00111111) $fatal(1, "overlap");
    $display("case 4 gate=%b target=%b tail=%b", gate, target, tail);
  end
endmodule
