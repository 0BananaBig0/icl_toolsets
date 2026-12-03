// Zero-delay stubs for the generated clock and control buffers.
`timescale 1ns/1ps
module clock_buf02(input A, output Y);
  assign Y = A;
endmodule
module buf02(input A, output Y);
  assign Y = A;
endmodule

module timed_tap;
  reg [1:0] tck = 0, tms = 2'b11, tdi = 0, trst = 2'b11;
  wire [3:0] state [0:1], instruction [0:1];
  wire [1:0] ce, se, ue, tlr, ir, hs, bs, tdo, oe;
  generate for (genvar i = 0; i < 2; i = i + 1) begin: lane
    chip_top_rtl1_tessent_tap_main tap(
      .tck(tck[i]), .tms(tms[i]), .tdi(tdi[i]), .trst(trst[i]),
      .tdo(tdo[i]), .tdo_en(oe[i]), .fsm_state(state[i]),
      .host_1_from_so(1'b0), .host_bscan_from_so(1'b0),
      .capture_dr_en(ce[i]), .shift_dr_en(se[i]), .update_dr_en(ue[i]),
      .test_logic_reset(tlr[i]), .host_1_to_sel(hs[i]), .host_bscan_to_sel(bs[i])
    );
    assign ir[i] = tap.irSel;
    assign instruction[i] = tap.instruction_latch;
  end endgenerate

  integer fd, count, stamp, index, event_id, mode, bit_value, expected, peer;
  string file_name;
  initial begin
    if (!$value$plusargs("events=%s", file_name)) $fatal(1, "missing event input");
    fd = $fopen(file_name, "r");
    if (!fd) $fatal(1, "cannot read events");
    while (!$feof(fd)) begin
      count = $fscanf(fd, "%d %d %d %d %d %d", stamp, index, event_id, mode, bit_value, expected);
      if (count == 6) begin
        #(stamp - $time);
        if (expected >= 0 && (oe[index] !== 1'b1 || tdo[index] !== expected[0]))
          $fatal(1, "incorrect expected TDO at %0t on lane %d", $time, index);
        case (event_id)
          0: trst[index] = mode[0];
          1: begin tms[index] = mode[0]; tdi[index] = bit_value[0]; end
          2: tck[index] = 1;
          3: tck[index] = 0;
          default: $fatal(1, "invalid event");
        endcase
        #1;
        $write("%0d", stamp);
        for (peer = 0; peer < 2; peer = peer + 1) begin
          $write(" %b %b %b %b %b %b %b %b %b %b ",
             state[peer], oe[peer], ce[peer], se[peer], ue[peer], tlr[peer],
             ir[peer], hs[peer], bs[peer], instruction[peer]);
          if (oe[peer] === 1'b1) $write("%b", tdo[peer]); else $write("-");
        end
        $display("");
      end else if (count != -1 && !$feof(fd)) $fatal(1, "malformed event");
    end
    $fclose(fd);
  end
endmodule
