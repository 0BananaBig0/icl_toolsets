// Copyright 2026 The ICL Toolsets Authors.
// SPDX-License-Identifier: MIT
`timescale 1ns/1ps

module idle_wait #(parameter ACTIVE_LOW = 0) (output reg done = 0);
  reg tck = 0;
  reg reset_pin = ACTIVE_LOW;
  wire reset_asserted = reset_pin ^ ACTIVE_LOW;
  reg running = 0;
  reg [3:0] drive = 0;
  reg [3:0] forward_shadow;
  reg [3:0] forward_word = 0;
  reg [3:0] reverse_shadow;
  reg [3:0] reverse_word = 3;
  reg [3:0] side_word = 7;
  wire child_tck = forward_word[3];

  always @(posedge reset_asserted) side_word <= 5;
  always @(posedge tck) forward_shadow <= drive;
  always @(negedge tck) if (running) forward_word <= forward_shadow;
  always @(posedge child_tck) if (running) reverse_shadow <= 10;
  always @(negedge child_tck) if (running) reverse_word <= reverse_shadow;

  task pulse;
    #1 tck = 1;
    #1 tck = 0;
    #1;
  endtask

  task observe(input [3:0] side_expected, input [3:0] reverse_expected);
    if (side_word !== side_expected || reverse_word !== reverse_expected)
      $fatal(1, "reset polarity %0d: %b %b", ACTIVE_LOW, side_word, reverse_word);
    $display("%0d %04b %04b", ACTIVE_LOW, side_word, reverse_word);
  endtask

  initial begin
    #1 reset_pin = !ACTIVE_LOW;
    #1 reset_pin = ACTIVE_LOW;
    observe(5, 3);
    side_word = 7;
    running = 1;
    drive = 8;
    pulse;
    observe(7, 3);
    drive = 0;
    pulse;
    observe(7, 10);
    done = 1;
  end
endmodule

module top;
  wire done_high, done_low;
  idle_wait high(done_high);
  idle_wait #(.ACTIVE_LOW(1)) low(done_low);
  initial begin
    wait (done_high && done_low);
    $finish;
  end
endmodule
