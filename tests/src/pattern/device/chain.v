// Reference access network only. All three scopes share ungated TCK.
module Chain(input wire si, sel, ce, se, ue, tck, reset, output wire so);
  reg outer, shadow;
  wire child_so;
  Branch child(.si(si), .sel(outer), .ce(ce), .se(se), .ue(ue),
               .tck(tck), .reset(reset), .so(child_so));
  assign so = shadow;
  always @(posedge tck)
    if (sel && ce) shadow <= outer;
    else if (sel && se) shadow <= outer ? child_so : si;
  always @(negedge tck or posedge reset)
    if (reset) outer <= 1'b0;
    else if (sel && ue) outer <= shadow;
endmodule

module Branch(input wire si, sel, ce, se, ue, tck, reset, output wire so);
  reg inner, shadow;
  wire leaf_so;
  Leaf leaf(.si(si), .sel(sel & inner), .ce(ce), .se(se), .ue(ue),
            .tck(tck), .reset(reset), .so(leaf_so));
  assign so = shadow;
  always @(posedge tck)
    if (sel && ce) shadow <= inner;
    else if (sel && se) shadow <= inner ? leaf_so : si;
  always @(negedge tck or posedge reset)
    if (reset) inner <= 1'b0;
    else if (sel && ue) inner <= shadow;
endmodule

module Leaf(input wire si, sel, ce, se, ue, tck, reset, output wire so);
  reg [2:0] payload, shadow;
  assign so = shadow[0];
  always @(posedge tck)
    if (sel && ce) shadow <= payload;
    else if (sel && se) shadow <= {si, shadow[2:1]};
  // No reset on the update register. Initial contents are unknown.
  always @(negedge tck)
    if (sel && ue) payload <= shadow;
endmodule
