# Hierarchical TAP fixture

Tessent Shell 2026.2 generated each `singleA/complete.icl` and `singleB/complete.icl` from the corresponding `ChipA.icl` or `ChipB.icl`, its BSDL and the shared `leaf.icl`. Each export retains the generated TAP, IR, DR mux, instruction decoders and embedded FSM. One trailing space on line 33 was trimmed in each ICL export. The two BSDL files and exported `result.pdl` files are byte-for-byte copies of the probe inputs and outputs.

The three board models forward TDI, TDO, TMS, TCK and TRST. The `board_shared` and `board_distinct` cases differ in whether their TCK ports are tied together. The operation resets the design and writes 5 to each participating instrument sequentially. Those two boards exported identical procedures, so `board_shared/result.pdl` serves both. These runs establish the ordered writes for the named wiring. They do not measure independent clock frequency or phase.

To regenerate a case, set `FIXTURE` to the absolute path of this directory and `CASE` to `singleA`, `singleB`, `boardA`, `board_shared` or `board_distinct`. In an empty output directory, run Tessent with the repository's `tests/src/pattern/probe_tessent_hierarchical_tap.tcl` as its dofile. For boards it loads the saved chip exports. Setting `REPLAY` to an absolute generated PDL path executes that PDL in the open pattern set before export.

For the two-board raw oracle, set `REPLAY` to a PDL file containing the commands below. Both clock wirings produced the same `board_shared/raw.pdl` with `-chain default` on each named interface.

```tcl
iPDLLevel 1
iReset
iScan -ir IFA 4 -si 3 -so 1
iApply
iScan -ir IFB 4 -si 15 -so 1
iApply
iScan IFB 1 -si 1 -so 0
iApply
```

In `board_midpoint`, A.TDO drives both DOUTA and B.TDI. IFA reaches A alone.
IFB shifts through A and then B. To reproduce its vendor procedure, run the
same dofile with `CASE=board_midpoint` and
`REPLAY="$FIXTURE/board_midpoint/source.pdl"`. The input writes 5 to A,
then 10 to B. The vendor's final two frames load the combined IR word
`0001_0100` and shift `0_1010` through A.BOUNDARY and B's instrument.
