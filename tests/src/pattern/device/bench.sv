// Icarus driver for the three-scope fixture. No expected data input.
module bench;
  reg si = 0, sel = 1, ce = 0, se = 0, ue = 0, tck = 0, reset = 0;
  wire so;
  Chain dut(.*);
  integer source, log, id, width, i;
  reg [511:0] tag, target, scan_in, scan_out;
  reg [63:0] kind;
  reg [39:0] bits;
  string edges, samples;
  reg a, b;

  always @(posedge tck)
    if (ce) edges = {edges, "C"};
    else if (se) begin
      edges = {edges, "S"};
      samples = {samples, $sformatf("%b", so)};
    end
  always @(negedge tck) if (ue) edges = {edges, "U"};
  always @(posedge reset) edges = {edges, "A"};
  always @(negedge reset) edges = {edges, "R"};

  task automatic state;
    $fwrite(log, "{\"outer\":\"%b\",\"child.inner\":\"%b\",\"child.leaf.payload\":\"%b\"}",
            dut.outer, dut.child.inner, dut.child.leaf.payload);
  endtask

  initial begin
    source = $fopen("stimulus", "r");
    log = $fopen("observed", "w");
    if ($fscanf(source, "%s", tag) != 1) $fatal(1);
    $fdisplay(log, "%s", tag);
    while ($fscanf(source, "%d %s %s %s %s %d %s", id, kind, target,
                   scan_in, scan_out, width, bits) == 7) begin
      edges = "";
      samples = "";
      $fwrite(log, "{\"id\":%0d,", id);
      if (kind == "reset") begin
        #5 reset = 1;
        #5 $fwrite(log, "\"asserted\":");
        state();
        #5 reset = 0;
        #5;
      end else if (kind == "scan" && scan_in == "si" && scan_out == "so" && width <= 5) begin
        a = dut.outer;
        b = dut.child.inner;
        ce = 1;
        #5 tck = 1;
        #5 tck = 0;
        ce = 0;
        se = 1;
        for (i = width - 1; i >= 0; i = i - 1) begin
          si = bits[i*8 +: 8] == "1";
          #5 tck = 1;
          #5 tck = 0;
        end
        se = 0;
        #1 ue = 1;
        #5 tck = 1;
        #5 tck = 0;
        #1 ue = 0;
        $fwrite(log, "\"so\":\"%s\",\"route\":{\"a\":%b,\"child.b\":%b}", samples, a, b);
      end else $fatal(1);
      $fwrite(log, ",\"edges\":\"%s\",\"state\":", edges);
      state();
      $fdisplay(log, "}");
    end
    $fclose(log);
  end
endmodule
