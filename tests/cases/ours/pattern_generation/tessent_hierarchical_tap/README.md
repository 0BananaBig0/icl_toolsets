# Hierarchical TAP fixture

Tessent Shell 2026.2 generated each `singleA/complete.icl` and `singleB/complete.icl` from the corresponding `ChipA.icl` or `ChipB.icl`, its BSDL and the shared `leaf.icl`. Each export retains the generated TAP, IR, DR mux, instruction decoders and embedded FSM. One trailing space on line 33 was trimmed in each ICL export. The two BSDL files and exported `result.pdl` files are byte-for-byte copies of the probe inputs and outputs.

The three board models forward TDI, TDO, TMS, TCK and TRST. The `board_shared` and `board_distinct` cases differ in whether their TCK ports are tied together. The operation resets the design and writes 5 to each participating instrument sequentially. Those two boards exported identical procedures, so `board_shared/result.pdl` serves both. These runs establish the ordered writes for the named wiring. They do not measure independent clock frequency or phase.

The three `board_distinct/Board*.pdl` files are unedited Tessent Shell 2026.2
exports from the [2026-12-20 controls](../../../../../docs/tests/tessent-ijtag-access.md#reproduction-records),
batch `reverse`. For each case read `singleA/complete.icl`, `singleB/complete.icl`
and `board_distinct/board.icl` in that order with `read_icl -force`. Select
`Board`, enter analysis and open `oracle -no_initial_ireset`. Run a level-0
`exercise` procedure starting with `iReset`, followed by the commands below.
Close the pattern set and export it with `write_patterns result.pdl -pdl -pattern_sets oracle`.

| Export | Commands after reset |
| --- | --- |
| `BoardFree.pdl` | `iWrite cA.a.value 1`, `iWrite cB.a.value 2`, `iApply` |
| `BoardWait.pdl` | `iRunLoop -time 250ns` |
| `BoardCount.pdl` | `iRunLoop 3 -tck` |

Replay the vendor procedures with `RawBoardTap.test_tessent_distinct_clock_exports`
in `tests/src/pattern/test_raw_board_tap.py`.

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

The `board_cascade` model adds a third chip, C, using the exported ChipA
definition. Its board interfaces IFA, IFB and IFC reach respectively one, two
and three chips. The raw PDL regression loads `F2F` through IFC to select
BYPASS, IDCODE and BYPASS in physical order. The 34-bit capture is
`0x20000006`. Scanning through IFB next leaves C in idle. The ordinary
register regression writes A, C and then B, checking which boundary register
loads accompany each instrument access.

The `board_serial` case shares TCK, TMS and TRST and exposes only C's TDO.
The recorded procedure writes A to 5, C to 12 and B to 10. It uses
BYPASS through most transit devices and SAMPLE through C on the last
write. Tessent also accepts the native output, which uses BYPASS on C
during the last write. The fixture suite replays that
procedure and the `board_cascade` reference on the original and flat
ICL. The forked procedure uses the same model with C.TDI connected to A.TDO.
It writes B to 10 and C to 3 during an ordinary apply. Its two loads are
required because B and C have separate returns.

The `inserted_board` model instantiates two copies of the Tessent-generated
`chip_top_rtl1_tessent_tap_main` controller and connects a four-bit TDR to
each `HOSTIJTAG_1` return. Use the controller and matching FSM from the
Tessent ICL corpus. The physical register regression loads instruction 0
on each TAP, writes 5 and 10 to the TDRs, and compares their capture values.
It repeats on a shared TCK with separate TMS signals and checks that replay
rejects a TDR clock driven by the other TAP's domain.
