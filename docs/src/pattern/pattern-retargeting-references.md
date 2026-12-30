# Pattern generation reference review

Use the [model verification procedure](../../tests/src/pattern/model-verification.md)
to prepare a comparison. Find the relevant evidence by topic.

- [Clock sources](#source-terminals-and-oscillator-comparisons), [elapsed waits](#standalone-client-elapsed-waits) and [derived TCK](#derived-tck-with-a-root-reset)
- [DataMux width](#ieee-datamux-with-omitted-width), [AccessLink and BSDL](#accesslink-and-external-bsdl-dependency) and [configured corpus replay](#configured-standard-tap-corpus-replay)
- [Scheduling](#scheduling-solver-and-pdl-operand-interpretation), [wide networks](#sparse-writes-to-a-wide-scan-network) and [opaque routes](#opaque-one-hot-comparison)
- [Callback registers](#ieee-callback-register-comparison), [masked writes](#masked-downstream-writes-with-a-callback) and [capture comparisons](#capture-source-and-cared-comparisons)
- [Board replay](#tessent-hierarchical-tap-and-board-replay), [pin replay](#independent-pin-replay) and [STIL lifecycle](#pattern-lifecycle-in-stil)

## Authority

Apply [L3 in requirements](../../requirements.md#language-conformance-and-references)
in order of authority. Use only IEEE 1687-2014 and then Tessent as external
references. Compare a minimal case and a control through
the stage in question. For scheduling, record whether the tool reached
`iApply` and exported a pattern. If the evidence remains inconclusive,
document the chosen behavior, warn when it is used and test the warning.
Preserve verified behavior with [before-and-after regression tests](../../requirements.md#shared-architecture-and-code-quality).

## Ordered definitions, reset vectors and runtime declarations

These tests use IEEE 1687-2014 and local generator runs against `7d385e59`.
Run from the checkout with the built generator.

```sh
python3 -B tests/src/pattern/test_pattern_design.py build/icl-pattern-generation StrictLibraries
python3 -B tests/src/pattern/test_pattern_netlist.py build/icl-pattern-generation GeneratorProfile.test_vector_reset_forwarding GeneratorProfile.test_child_reset_sources
python3 -B tests/src/pattern/test_icl_pattern_generation_main.py build/icl-pattern-generation VersionedPdl
```

- §§6.3.3, 6.3.7 and 6.3.9, pp. 60–65. Strict generation now follows
  the strict editor on keyword case, comment termination and escapes.
  The `STRING` grammar on p. 140 also applies inside a generic
  `AccessLink` on p. 134, even in a library outside the selected hierarchy.
  The broader string description on p. 64 remains available in the
  default profile. A block ending in a slash, as in `/*//*/`, has no
  nested opener. Searching the payload alone preserves that distinction
  in ordinary ICL, generic links and numbers.
- §6.4.5(a), p. 78. The baseline rejected 28 replaced definitions
  during parsing. Each pair in `replacement_cases` exercises a named
  constraint in its own scope. Reversing the order must still produce
  that constraint's diagnostic at the original file. The shared fix
  changes which definition is checked. No BSDL opcode behavior is implied.
- §§6.3.10.4, 6.3.12, 6.4.6.13–14, 6.4.6.21–22 and 6.8.
  A vector can name one signal. For one local input of equal width,
  declaration order gives the same association as a whole-vector source.
  The eleven cases compare flat bit ranges, polarity and both replays.
  For ResetPort the modeled register starts at 1 and reads back 0 after
  reset. TRST tests stop at the connection and its active value. Preserve
  the [Tessent 2026.2 loading restriction](#source-terminals-and-oscillator-comparisons)
  in compatibility mode. The separate `test_child_reset_sources` checks
  §§6.4.6.14(d) and 6.4.6.22(e) with competing local and child sources
  and with a single child output. An active-low TRST output driving
  a default active-high reset requires inversion.
- §§7.6, 7.9.3 and 7.9.5, pp. 152, 159 and 161. Three invalid
  dynamic level cases previously succeeded. Two valid procedure calls
  failed after a caught module lookup. The tests check the effective
  binding, including an ICL parameter, and the resulting one-bit write.

Across the original 50 paired cases, all successful controls retained their generated PDL and flat model
hashes. The 44 newly accepted cases produced the same artifacts as
their controls. The other six now fail before publication in strict mode.

On Linux x86-64 under WSL2 with GCC 16.2.1, Tcl 9.0.2 and Z3 4.13.3,
seven alternating CLI runs used `--strict-ieee --debug` with a mirrored
input and output. Each additional module has a four-bit input reset and
an explicitly connected output. Each iteration writes 1, applies, reads
1 and applies again. Times are medians and memory is peak KiB from
GNU time. Outputs were byte-identical across builds.

| Modules added | Iterations | Input bytes | Baseline seconds / KiB | Updated seconds / KiB |
|---:|---:|---:|---:|---:|
| 2 | 2 | 316 | 0.0386 / 74904 | 0.0373 / 74908 |
| 4096 | 1024 | 313374 | 0.9867 / 104004 | 0.9973 / 104108 |

## PDL target indices

IEEE 1687-2014 §7.5.3 permits either delimiter. The grammar in §7.7
uses `pdl_number` for each endpoint. At `3b7613ee` the PDL parser
accepted `out(0x1)` but the generator failed to resolve the index.
The decimal control on a divide-by-three clock produced 12 root cycles
for a four-cycle request. The same conversion error affected 50 programs
linked to individual rules in the [index tests](../../../tests/src/pattern/test_pattern_values.py).

```sh
python3 -B tests/src/pattern/test_pattern_values.py build/icl-pattern-generation
python3 -B tests/src/pattern/test_clock_period_overrides.py build/icl-pattern-generation ClockPeriodOverrides.test_mixed_base_singleton_override_keeps_mux_lowering
```

The pairs use `--strict-ieee --debug --model_readback` and compare
clock counts, writes, samples or callback arguments against explicit
results. All 50 decimal controls retain their original output. Flat ICL
agrees across number bases. Generated PDL agrees byte for byte in 49
pairs. In the remaining pair `iState` preserves the original range
spelling and the next partial write produces `0111` in both runs.
Each form replays byte for byte against its own generated program and
flat model. A separate compatibility test exercises the clock override
prepass with a mux and a period override on an independent oscillator.

On x86-64 WSL2 with GCC 16.2.1 and Tcl 9.0.2, seven alternating runs
of each binary used `--strict-ieee --debug` on a single scan register.
For consecutive decimal indices starting at zero, each pair set
`iState q(i) 1 -LastReadValue` and queried `iGetReadData q(i) -bin`.
Every query returned 1. Both binaries emitted identical PDL and flat ICL.
Times are median wall seconds and memory is peak KiB from GNU time.

| Register bits | Pairs | Input bytes | Baseline seconds / KiB | Updated seconds / KiB |
| --- | --- | --- | --- | --- |
| 8 | 8 | 661 | 0.0323 / 66720 | 0.0320 / 66744 |
| 4096 | 1024 | 66564 | 0.0537 / 72432 | 0.0530 / 72496 |

## Mirrored input history and mixed reads

Run `python3 -B tests/src/pattern/test_modeled_data_readback.py
build/icl-pattern-generation MirroredReadback`. IEEE 1687-2014
§§7.9.10(a), 7.9.22(g–h) and 8.4.1–2 govern the target and its histories.
At `9fdbb1c9`, a manual last-read value of 0xa5 on input `p` returned
`0xXX` through the getter. The setter wrote the input while the getter
looked up the observable output. With a pending model update, a later
status query could also restore a superseded value. The tests compare
16 seeded histories and five ordering cases against register controls.
Under §7.9.22(c), an X in a manual read or comparison history marks
the bit as never read or never compared. The native adapter regression
in `make pattern-runtime-check` supplies several observations in one
batch and checks that each history retains its latest supplied bit.

The same revision rejected a read of a four-bit alias containing a
two-bit input and two scan registers, even when a primary output
directly mirrored both input bits. In 29 paired programs the control
names that output in place of the input. The programs check modeled
observations, comparison counts and emitted operations across writes,
resets, merges and apply boundaries. Each pair compares entire generated
PDL files and exercises original, flat and generated replay. The original
failure occurred before scheduling. The fixes extend these operations
to mixed reads. The scheduler itself is unchanged.

On x86-64 Linux, GCC 16.2.1, Tcl 9.0.2 and Z3 4.13.3, use
`--strict-ieee --debug` with eight repetitions of a manual last-read
assignment of 1 and a binary query through an inverted mirror. Over
seven alternating runs per binary, median elapsed time went from 37.1
to 36.8 ms at eight bits and from 42.0 to 43.3 ms at 4096 bits.
Peak RSS for the larger case went from 67276 to 67308 KiB. Both
versions emitted identical flat ICL. Only the corrected binary reported
the assigned bit on every query. These are local software observations.

## Standalone versioned PDL after ca2b808b

Run `python3 -B tests/src/pattern/test_icl_pattern_generation_main.py
build/icl-pattern-generation VersionedPdl`. IEEE 1687-2014 §§7.6(j) and
7.9.9(b) require an appropriate procedure for reset. The previous strict
generator accepted a bare reset both before and after a module binding.
It also exported patterns for malformed declarations that Tcl never called.
The generator now runs the shared strict source checks before execution.
The original token stream still drives Tcl.

The tests pair each rejection with accepted input. The S03 and T11 cases
exercise scope, argument binding, level changes, pending operations,
clocks and merge restrictions. Level-0 libraries check explicit width
and scan overflow under §§7.8(c), 7.9.10(b), 7.9.11(b), 7.9.12(c)
and 7.9.22(b). The S02 pairs use the operand grammar in
§§7.9 and 8.4 after literal list expansion inside an uncalled procedure.
Those pairs establish source rejection only. They cannot establish the
actual port binding, returned data format or clock timing. The three
conflicting format combinations exercise one syntax restriction. Separate
execution checks compare reset, write, apply, read and apply in order,
then compare flat ICL, retargeted PDL and generated replay byte for byte.

On x86-64 Linux with GCC, Tcl 9.0.2 and Z3 4.13.3, define `f0` through
`fN-1` on a one-bit input mirrored at the output. Each procedure writes
1 using a literal list expansion, applies, reads 1 and applies. Call
only `f0`. Across nine alternating runs of each dynamic binary with
`--strict-ieee --debug`, median wall time for one procedure went from
36.8 to 38.5 ms. For 5000 procedures (309016 input bytes)
it rose from 130 to 162 ms. Peak RSS rose from 100940 to 102588 KiB.
Both artifacts matched in all runs.

## Strict validation of split libraries after cf1f3945

Run `icl-pattern-generation --icl top.icl library.icl --top_module Chains
--pdl cmd.pdl --strict-ieee --debug --output result.pdl`. The top drives
`Cell0.d` from `p` and observes `Cell0.q` at `q`. Each `CellN` connects
its data input directly to its output. Level 1 writes 1 to `p`, applies,
reads 1 from `q` and applies again. For flat replay replace `top.icl` with
`debug/Chains.icl` and write to `again/result.pdl`. Both generated artifacts
were identical to the baseline in nine alternating runs per build. The table reports
median process wall time and maximum peak RSS on Linux x86-64 under WSL2,
GCC 16.2.1 at `-O2`, Tcl 9.0 and Z3 4.13.3.

| Top | Library modules | Input bytes | Before (s / KiB) | After (s / KiB) |
| --- | ---: | ---: | ---: | ---: |
| Authored | 1 | 209 | 0.0430 / 74832 | 0.0438 / 74912 |
| Flat | 1 | 686 | 0.0445 / 74836 | 0.0441 / 74880 |
| Authored | 1,000 | 61,040 | 0.0639 / 78984 | 0.0691 / 80696 |
| Flat | 1,000 | 78,392 | 0.0635 / 79112 | 0.0705 / 81312 |

Multi-file strict validation builds one extra parsed document for the
selected definitions. It reuses the original parse for an ordinary
single source. The [split-library cases](../../../tests/src/pattern/test_pattern_design.py)
compare the generator with its shared ICL checks. No vendor tools or
physical probes were used for this comparison.

## Flat replay and exported TAP comparisons after 9279a4f6

For strict replay, use the [generator profile test](../../../tests/src/pattern/test_pattern_netlist.py)
with a library of one or 1,000 modules. Each module `CellN` contains
`DataInPort d;` and `DataOutPort q { Source d; }`. Pass the generated
top followed by the same library, with `--strict-ieee --debug`. For the
[ProbeA test](../../../tests/src/pattern/test_raw_board_tap.py), run one
reset and repeat the write of 9 and its apply once or 32 times. Use
`--stil_timing 100 20 70 10`. Direct pins provide the baseline because
the earlier generator rejected the routed controls. The routed TMS
output matched the direct STIL stream in both cases.

| Workload | Input bytes | Applies | Before (s / KiB) | After (s / KiB) |
| --- | ---: | ---: | ---: | ---: |
| Flat replay, one library module | 459 | 2 | 0.0402 / 74572 | 0.0396 / 74792 |
| Flat replay, 1,000 library modules | 78165 | 2 | 0.0543 / 78524 | 0.0545 / 79012 |
| Direct TAP, 21 vectors | 6678 | 2 | 0.0564 / 59556 | 0.0550 / 59532 |
| Direct TAP, 300 vectors | 7484 | 33 | 0.3107 / 59708 | 0.2908 / 59664 |

The measurements include process startup on Linux x86-64 under WSL2
with GCC 16.2.1 at `-O2`, Tcl 9.0 and Z3 4.13.3. Each cell reports
median wall time and peak RSS across three runs with other checks
active. Output PDL and the corresponding debug ICL or STIL matched
byte for byte. These are local software checks with no new vendor run.

## Generator rule comparisons after 1fb33e52

The [additional generator checks](pattern-model-coverage.md#additional-generator-checks-since-1fb33e52)
use locally constructed tests against IEEE 1687-2014. The two reset examples
attach the checked-in `AccessProbe` BSDL. A four-bit broadcast load of 1001
shifts 1, 0, 0, 1. The last two shifts leave 10 in the two-bit follower.
Loading 0110 next gives 01. A final 1111 with broadcast off must leave
01 unchanged. These are modeled observations. No new licensed tool run or
hardware measurement is implied.

### Compatibility measurements

The table compares revision `1fb33e52` with the updated generator on Linux
x86-64 under WSL2, GCC 16.2.1 at `-O2`, Tcl 9.0 and Z3 4.13.3. Use
`/usr/bin/time -f %M` with `icl-pattern-generation --icl input.icl --pdl
input.pdl --top_module Chains --debug --output out.pdl`. Each entry gives
the median wall time in seconds and largest resident set in KiB for three
runs. Times include startup and solver work. Other checks were running
on the host. The generated PDL and re-exported ICL hashes matched for
every pair.

| Workload | ICL + PDL bytes | Applies | Before (s / KiB) | After (s / KiB) |
| --- | ---: | ---: | ---: | ---: |
| Shared input, 4 paths | 443 + 154 | 2 | 0.0412 / 74180 | 0.0402 / 74136 |
| Shared input, 32 paths | 3439 + 952 | 2 | 0.0584 / 90988 | 0.0609 / 90952 |
| Primary mirror, 64 bits | 66 + 50 | 2 | 0.0449 / 74888 | 0.0446 / 74948 |
| Primary mirror, 512 bits | 68 + 50 | 2 | 0.1522 / 87560 | 0.1486 / 87532 |
| Two scan lanes | 480 + 185 | 3 | 0.0429 / 74420 | 0.0447 / 74560 |
| Two scan lanes, ten repetitions | 480 + 1535 | 30 | 0.1039 / 74556 | 0.1087 / 74644 |

Use [fanout fixture](../../../tests/src/pattern/benchmark_fixed_scan_fanout_work.py)
`fixture(count, 4)`, and [two lanes](../../../tests/src/pattern/test_simultaneous_scan_chains.py)
`NETWORK` with the body starting at `iReset` repeated once or ten times.
The primary model connects descending, equally wide `DataInPort p` and
`DataOutPort q` with `Source p`. Write 3, apply, read 3 and apply.
The original primary solver hit its resource limit at 4096 bits. The
16384-bit probe exceeded its input budget. These limits remain in force.

## Source terminals and oscillator comparisons

The [source-kind and oscillator results](pattern-generation.md#embedded-oscillator-relative-waits)
apply these IEEE 1687-2014 clauses.

| Model feature | IEEE 1687-2014 |
|---|---|
| Embedded oscillator periods and waits | §§6.4.6.20(d,f,j), 7.9.15(b) |
| Oscillator source replacement | §7.9.16 |
| Clock and child TCK source kinds | §§6.3.12(e–f), 6.4.7(i) |
| Reset and local TRST bindings | §§6.3.12(b), 6.4.6.13(a), 6.4.6.14, 6.4.7(m) |
| Scan controls | §§6.3.12(g–i), 6.4.6.8–10, 6.4.7(j–l) |
| TMS, TRST and vector ports | §§6.3.10.4, 6.3.12(j–k), 6.4.5, 6.4.6.16, 6.4.6.22, 6.4.7(n–o) |
| Concatenated and direct scan sources | §§6.3.12(c–d), 6.4.6.2(b), 6.4.7(f), 6.4.8(c,u), 6.4.11 |
| Address and enable sources | §§6.4.6.24(b), 6.4.6.25(c), 6.4.6.26(d), 6.4.7(g,s–u), 6.4.9(l) |
| DataMux source and matching control use | §§6.3.12(d), 6.4.12 |

Use `make pattern-netlist-check pattern-scheduler-check` to check native
terminal kinds, including explicit lowered `ToTCKPort` sources.
For a vendor loading comparison, run
`tessent -shell -dofile run.tcl` with Tessent 2026.2 in each retained case
directory containing `model.icl` and `run.tcl`. The scripts select
`patterns -ijtag`, read the ICL, and select `Top`. Check the diagnostics
against the parent directory's `comparison.json` and submitted input hashes.
These are elaboration tests.

| Loading case | Retained inputs under `build/` | Controls and diagnostics |
|---|---|---|
| Scan terminals | `scan-terminal-qualified-vendor-probe` | Compare ICL65 source rejections and ICL68 warnings on deliberately inaccessible registers. The earlier `scan-terminal-vendor-probe` hit ICL101 at interface setup. |
| Address and enables | `address-port-source-{vendor,boundary-vendor,forwarding-vendor}-probe` | Use `all_data` and `all_scan` as domain controls. Enabled output forwarding can cause a separate ICL81 result. |
| DataMux | `data-mux-{context-vendor,context-qualified-vendor,update-write-vendor}-probe` | Use all-ones forcing for active-high reset positives and distinct rows for three-input models. For UpdateEn use both `exact_existing_fixture` and `without_typed_update_sink`. |

The clock probes use the same Tessent context, add `root` at 100 ns,
enter analysis, and open the comparison sets with `-no_initial_ireset`.
Run the archived `run.tcl` and compare the emitted waits against the
native `ours.pdl` and `comparison.json`.

- `build/oscillator-vendor-probe` exports both source and normalized
  programs. `build/oscillator-override-vendor-probe` exports the source
  program after replacing the oscillator with `root * 2`. Check the
  two old oscillator waits and the new root wait.
- `build/reset-source-vendor-probe` exports both programs with clock
  waits. The probe qualifies TRST wiring through loading and analysis.
- `build/inferred-control-vector-vendor-probe/rejected-remote` records
  ICL123 and ICL124 for vector inputs. Run the `scalar-source` case in
  the same directory tree for accepted scalar loading and the source
  export of `iClock root` followed by `iRunLoop 1 -sck root`.

[IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

### Capture and update mux loading

Copy the tracked loading probe and one variant of the model into a fresh
directory as `run.tcl` and `model.icl`. Run `tessent -shell -dofile run.tcl`.
The probe loads `Top` in
`patterns -ijtag` setup. Test a canonical control gated by zero, repeated
zero rows, a chain of two gates, select inversions and constant/parameter
ports. Use separate controls for forced one or X, a third independent
control/data source, and duplicate aliased control rows. Compare the
`ICL_TOOLSETS_DATAMUX_MODEL_LOADED` marker or the actual elaboration error.
Tessent 2026.2 rejects duplicate control rows with ICL115 and a one-data-
source mux driving a typed control output with ICL65. Preserve these
observed vendor boundaries separately from the native structural checks.
[Loading probe](../../../tests/src/pattern/probe_data_mux_gating.tcl) · [Native structural cases](../../../tests/src/pattern/pattern_netlist_test.cc)

### Source-less ToTCK forwarding

Copy `probe_totck_associations.tcl` and the source variant to the same
fresh directory as `model.icl`. Run Tessent Shell with that dofile.
The probe loads `Top`, enumerates its `out*` ports, and reports fan-ins
from both query APIs. A minimal positive is
`Module Top { TCKPort ck; ToTCKPort out[3:0]; }`.
Repeat with a single indexed clock, multiple scalar clocks, mixed scalar
and vector clocks, vector clocks only, and no local TCKPort. Tessent
2026.2 reports the one source for all output bits when there is only one
scalar or indexed scalar clock. Its queries did not expose an inferred
association for the other tested forms. IEEE 1687-2014 §§6.4.6.17–18
requires a local owner and describes equivalent TCK definitions. Native
accepts a scalar representative where available and rejects an unproved
vector-only mapping. Check forwarding in the source and canonical flat
model with the native netlist suite.
[Fan-in probe](../../../tests/src/pattern/probe_totck_associations.tcl) · [Native forwarding tests](../../../tests/src/pattern/pattern_netlist_test.cc)

### Sized and unsized source inversion

Use the exact conflicting IEEE 1687-2014 §6.3.11 known-width example
`ResetValue 1'b0, ~0, 5'h1a;` in a ten-bit ScanRegister. Use an explicitly
sized inverse with the same total width as a positive control. The normative
rule in §6.3.12(m) rejects the embedded unsized inversion, and the native
regression also checks that double inversion cannot hide it. Test an
unsized parameter and its sized counterpart in `CaptureSource` as
additional controls. Tessent Shell 2026.2 accepted the conflicting example
and the sized and unsized variants during its ICL setup/analysis probes.
Use native modeled replay for accepted sized forms and check that the
diagnostic cases preserve the prior PDL. [Source literal fixtures and assertions](../../../tests/src/pattern/test_source_literals.py) · [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

## IEEE DataMux with omitted width

IEEE 1687-2014 §6.4.12 describes an eight-bit `C_S_REG` with an optional
`[7:0]` declaration. Copy the repository example to `bare.icl` and add
`DataOutPort result[7:0] { Source C_S_REG; }` inside module `M`.
Create `ranged.icl` by changing `DataMux C_S_REG SelectedBy` to
`DataMux C_S_REG[7:0] SelectedBy`.
[IEEE 1687-2014 §6.4.12](https://studylib.net/doc/27293768/1687-2014-1-) ·
[Repository example](../../../tests/cases/standard/data_mux/command_status.icl)

Save the following commands as `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule M
iWrite status 0xA5; iWrite command 0x3C; iWrite select_bit 0; iApply
iRead result 0xA5; iApply
iWrite select_bit 1; iApply
iRead result 0x3C; iApply
```

Tessent Shell 2026.2 reports ICL52 when loading `bare.icl`. For
`ranged.icl` it elaborates the model and exports both cared observations.

```tcl
set_context patterns -ijtag
read_icl ranged.icl -force
set_current_design M
set_system_mode analysis
open_pattern_set datamux_width -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets datamux_width
```

Wrap the export with `iPDLLevel 1` and `iCall datamux_width` for native
replay. Run the generator with `--top_module M --debug` on each form of
the model and on its `debug/M.icl`. Both builds normalized the authored
and exported programs to the same 201-byte PDL on all forms. Native
modeled replay of the authored program observes `0xA5` and `0x3C` with
zero miscompares. The modeled test adds the getter after each applied read.
[Modeled DataMux regression](../../../tests/src/pattern/test_modeled_readback.py)

For a scale comparison, build `pattern_netlist_inventory` and generate
a chain of 4,096 muxes with an eight-bit input to the first row, an unsized
zero in the second row, and each downstream mux's first row driven by
the preceding mux. Declare the chain in reverse order to exercise forward
width references. Run the inventory on the bare chain and on the explicit
`[7:0]` control. Both round-tripped with 803,643 flattened bytes. The bare
chain took 0.31 s and reached 77,128 KiB peak RSS in two runs on x86-64
Linux under GCC 16.2.1 `-O2`. The explicit control took 0.30–0.34 s before
the change and 0.31 s after it.

## WarpTAP scan output endpoints

IEEE 1687-2014 §6.4.6.2(b) requires a direct `ScanOutPort` source from a
`ScanRegister` to use the rightmost bit as declared. Both the native model
inventory and Tessent Shell 2026.2 accepted `DR[0]` for `DR[2:0]` and
`DR[2]` for `DR[0:2]`. Both rejected the opposite endpoint for each
range. [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

| Corpus input | Top | Native and Tessent elaboration |
|---|---|---|
| `flat_read_write.icl` | `chip` | Both reject the sensor's `DR[2]` and controller's `SR[1]` as direct scan output sources. |
| `nested_sib.icl` | `chip_nested` | Both reject the deep instrument's `DR[1]` as a direct scan output source. |
| `scan_mux.icl` | `chip_mux` | Both reject the deep instrument's `DR[1]` and second arm's `DR[2]` as direct scan output sources. |
| `wsp1500_chain.icl` | `soc` | Native rejects the effective reset polarity at `u0.wrstn`. Tessent stops on operand widths in `blk.serial`. |

The imported files still exercise syntax and formatting.
[WarpTAP fixtures and provenance](../../../tests/cases/pass/warptap/README.md)

To reproduce, build the inventory and pass it the original ICL files in the
corpus. Inspect each module's `ok`, `stage`, and `error` fields.

```sh
make build/pattern_netlist_inventory
build/pattern_netlist_inventory tests/cases/pass/warptap/*.icl
```

Run a fresh Tessent Shell for each file and its top from the table. Use
`set_context patterns -ijtag`, `read_icl FILE`, `set_current_design TOP`,
and `set_system_mode analysis`. Compare the elaboration diagnostics.

Use this separate ICL file for the positive control. Replace `DR[0]` with
`DR[2]` for the negative control. Then change the register declaration to
`DR[0:2]` and repeat with both output sources. Run the inventory and the same
Tessent commands with `OrientationProbe` as the top.

```icl
Module OrientationProbe {
    ScanInPort SI;
    ScanOutPort SO { Source DR[0]; }
    TCKPort CK;
    SelectPort SEL;
    ShiftEnPort SE;
    CaptureEnPort CE;
    UpdateEnPort UE;
    ScanInterface client {
        Port SI; Port SO; Port CK; Port SEL; Port SE; Port CE; Port UE;
    }
    ScanRegister DR[2:0] {
        ScanInSource SI;
        CaptureSource DR;
        ResetValue 3'b000;
    }
}
```

## Netlist representation and flattening references (2026-10-29)

The following sources were inspected for architecture, not used as ICL semantic
authorities. No upstream implementation was copied or made a build dependency.

| Reference | Inspected mechanism | Application to this repository |
| --- | --- | --- |
| [Icarus Verilog netlist.h](https://github.com/steveicarus/iverilog/blob/master/netlist.h), `Link`, `NetPins`, `NetObj`, `Nexus` | Typed pins and object identity are separate from a connectivity junction; direction and attached links are explicit. | Keep `NetlistNode`, `BitReference` and scope identity separate from state and scheduling. A declaration name alone is not a connection. |
| [Verilator V3Inline.cpp](https://github.com/verilator/verilator/blob/master/src/V3Inline.cpp), module/cell graph and inlining | Reparent/rename scopes and remap cloned declarations; avoid cloning a module's last instance to reduce peak memory. | Retain one shared parsed module AST and elaborate instance-specific node/reference IDs. Preserve original hierarchy metadata when serializing; do not duplicate parser trees at every hierarchy level. |
| `hcstest` commit `096317243d3aa16b02c92a5191ddc674854b7346`, `verilog-parser/verilator-parser/OneBitHierNetlist.h`, `OneBitNetlist.h`, `VerilogNetlistToStdCellNetlist.cpp` | AST visitor distinguishes module definitions, instances and per-bit port assignments. Flat conversion indexes instance/port/bit connections and keeps multiple output contributors. | Preserve bit direction, instance identity and every one-hot return contributor through flattening. Model ICL registers behaviorally as requested, without importing gate-level internal circuitry. |

The two upstream files were downloaded from their master branches on the review
date. SHA-256: Icarus `netlist.h`
`756c83584b55101ec7f6c1c3c21b1205780029044eff9e5904a50c48e1e43f84`;
Verilator `V3Inline.cpp`
`baf19cb89ceb77a636935bf145959813f99519c12b4892b3d1f34605e24c1dce`.
The local hcstest checkout was read only. This source review confirms the fit of
the existing representation; it does not establish support for every model or
cross-tool equivalence.

## Honza255/icl_parser

The source review used the cached checkout at commit
`333f8bc7a54964138ac14a34fde9e942c496436d` from
<https://github.com/Honza255/icl_parser>. This is a source review, not a new run
of its retargeting or HDL simulation suites. A separate [two-model
comparison](#independent-replay-of-the-pinned-scan-and-tap-models) used
Icarus with that same revision.
CodeGraph returned this project's index rather than the external checkout;
targeted source inspection supplied the evidence below.

### Independent replay of the pinned scan and TAP models

Use `tests/test_icls/benchmarks_conv` in the pinned checkout. Compare
the top-level port declarations in `ICL/test_icl_syntax_5.icl` and
`HDL/Verilog/test_icl_syntax_5.sv`. All eight names matched. The ICL
interface lists SI, SO and SEL. The generator stopped at interface event
scheduling on this original input. In a private copy add CE, SE, UE, TCK
and RST as Port entries in `scan_client`, keeping all existing connections.
Use this PDL with `--top_module test_icl_syntax_5 --model_readback --debug`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule test_icl_syntax_5
iReset
iScan scan_client 16 -si 0x964b -so 0
iApply
iScan scan_client 16 -si 0x3ce1 -so 0x964b
iApply
iNote [iGetReadData scan_client]
```

The last note was `0b1001011001001011`. Both versions gave identical
PDL and flat ICL on replay. For an independent check compile the original
SystemVerilog with Icarus 14.0 using `-g2012`. Apply the following stimulus
with a separate driver. Sample after nonblocking assignments have settled.

1. Assert RST without a clock and check that both update stages clear.
   Release it. Capture once with CE and SEL high.
2. Shift each word LSB first on rising edges. After three and eight active
   shifts, hold SE and CE low for 0, 1, 17 or 257 clocks while toggling SI.
   Both shift banks held through every pause. Compare SO and the first
   register's output with bits 0 and 8 of a 16-bit right-shifting reference
   before each active edge. Check both internal shift vectors after it.
3. Try UE with SEL low, then with SEL high. The update values held until
   the selected falling edge. Repeat capture and shift for the second word.
   The returns were 0000 then 964b for all four pause counts. The RTL
   update vectors were 96/d2 then 3c/87 in hexadecimal. The second
   register uses the opposite index order in ICL.

The pause stimulus tests the independent register model. Generated PDL
does not request those pauses. This comparison covers two active
registers. Shadow registers, power-up detection, forwarded TRST and TMS,
and independent DataRegister reset still need matching RTL or traces.

For `test_icl_syntax_7`, all five top-level names matched. The ICL
`tap_client` lists `tms_i` and the FSM input refers to it. After pulsing
active-low TRST, driving TMS 001100100 on consecutive rising clocks
produced RTL states 1, 1, 2, 9, 10, 11, 12, 13, 13. TRST returned
Pause-IR to reset without a clock. This checks the RTL pin and the ICL
declaration. The generator rejected a standalone raw IR request on this
unbound interface.

### Retargeting implementation

The repository implements partial retargeting, beyond syntax parsing:

| Source | Observed behavior | Application here |
| --- | --- | --- |
| `src/ijtag.py`: `iWrite`, `iRead`, `iApply`, `getiApplyVectors` | Queues register requirements and exposes calculated scan-vector records. | Compare state transitions and prerequisite selection on supported small networks. |
| `src/icl_register_model.py`: `iApply` | Builds initial/target requirements, invokes the solver, and constructs `stepScanData` records with IR/DR selection. | Keep runtime operations separate from netlist state and emitted output. |
| `src/icl_retargeting.py`: `LVec` | Separate value and defined bit-vectors preserve unknown state. | Retain explicit unknown-state handling; never initialize hardware from ResetValue alone. |
| `set_max_steps`, `retarget` | Tries bounded transition counts in increasing order, then minimizes bit-change cost within the first satisfiable horizon. | Use small bounded models as comparison inputs; retain our scan-load/parallel-operation then scan-cycle cost objective. |
| `tests/test_icl_syntax_7.py`, `tests/config.py` | Drives generated vectors into an HDL DUT using Cocotb and checks observed values. | Add independent execution checks when our scheduler and emitter exist. |

The inspected path produces scan-vector data; no flattened PDL text writer was
found in that path. It does not establish our ordered multi-file iProc semantics,
local-reset rewrite, canonical flat-ICL replay or generated-PDL idempotency.

The README calls the project a prototype and lists unsupported features including
local reset/capture/update, broadcast and data-register retargeting. Current
source also contains data-register constraints, so that list alone cannot prove
the actual coverage. Verify individual capabilities using tests before treating
them as an oracle. Do not copy its use of a side-effecting solver call inside
`assert` in `IclRegisterModel.iApply`: Python optimization can remove that call.
Also distinguish solver `unknown`/budget exhaustion from proven unreachable
targets; the inspected bounded solver path does not make that distinction.

For the optional independent syntax check, use the pinned checkout above
and a Python environment containing `antlr4-python3-runtime==4.7.2`.
Run from the repository root and verify the reference-dependent cases ran
without skips.

```sh
ICL_REF_DIR=/path/to/pinned/icl_parser /path/to/venv/bin/python tests/tests/test_antlr_diff.py
```

This compares syntax acceptance. Use the vendor and native pin or state
tests for retargeting. [Adapter test](../../../tests/tests/test_antlr_diff.py)

## Addressed models: inspected sources and vendor experiment

IEEE 1687-2014 provides these relevant rules:

- §6.4.6.7(f), printed p.89: concatenate an addressed instance's DataOutPorts in
  declaration order, each left-to-right.
- §6.4.6.24(a), p.108: form logicalAddress in the same declaration/bit order.
- §6.4.7(s–v), p.112: implicit address, read-enable, write-enable and data-input
  associations for addressed instances.
- §6.4.15(a–e), p.130: group source widths may be smaller than the output;
  Port, Instance and DataRegister contributions have distinct enabling rules.

The locally available Tessent manuals are v2023.4, under
`/home/banana/win11/Desktop/tessent_2023_doc/htmldocs/`:

- `tshell_ref/topics/Command_Onehotdatagroup_idd27fdbfc.html`: explicitly gives
  X when no source or multiple sources are selected; documents an external
  enabling condition for top-level input ports. Keep that vendor rule identified.
- `tshell_ref/topics/Command_Instance_id9dd6ea02.html`: documents addressed
  instance defaults and the sum of hierarchical AddressValue contributions.
- `tshell_ref/topics/Command_Addressport_id590ae963.html`: logical address order.
- `tshell_ref/topics/General_Icl75_idcb702e19.html`: enabled contributor checks.
- `tshell_ref/topics/General_Icl65_ided9fd38f.html`: source/sink compatibility.
- `tshell_ijtag_user/topics/Concept_HowModelAddressableRegistersInIcl_id0bc6e9b6.html`:
  explicit mux/register modeling of indirect addressing and iApplyEndState.
- `tshell_ijtag_user/topics/Concept_IclPdlLimitations_id25d0043e.html`: lists
  vendor limitations; these do not remove our IEEE support requirements.

The inspected IEEE rules and Tessent topics do not
explicitly state alignment and padding for a selected source narrower than its
OneHotDataGroup. Searches of the IJTAG, Shell Reference, Shell User and ATPG
manuals did not locate an explicit rule. Numeric-literal padding does not by
itself resolve signal padding. At the user's direction, Tessent Shell **2026.2**
was exercised on 2026-10-25, separately from the v2023.4 manual review.

An enabled eight-bit DataOutPort contributing to a 16-bit OneHotDataGroup is
right-aligned in declaration/significance order; the leading eight group bits
are unknown. `iWrite observed 0bXXXXXXXX10010110` succeeds for both `[15:0]`
and `[0:15]` declarations. `0x0096`, `0xff96` and
`0b10010110XXXXXXXX` fail with `fixed to 'unknown'` on the leading bits.
The equal-width eight-bit control succeeds with `0x0096`.

This resolves the tested **Port contribution** case, not every DataRegister or
addressed Instance contribution. It is not a test of numeric padding for an
ordinary 16-bit ScanRegister. The test inputs, command flow, results and remaining
comparison dependencies are recorded in [Tessent oracle verification](../../tests/tessent-oracle.md).

### Primary and scan-driven DataRegister controls

The mixed-I/O vendor probe uses two self-constructed cases with the same
write/write-and-read sequence. Stage `primary_data.icl` and
`scan_data.icl` next to the Tcl script and copy the `AccessProbe`
BSDL as `model.bsdl`. The Tcl adds the explicit client interface and
matching AccessLink. Run each case in a fresh output directory with
`ICL_TOOLSETS_CASE` set to `primary_data` or `scan_data`. The remote
wrapper stages both cases in its designated probe directory. For a fresh
comparison, preserve previous output directories before running the wrapper.

For each case compare the generated `mixed_model.icl`, exported
`result.pdl`, and Verilog in that case's output directory. Both cases
request an initial write of 5, then write 9 while comparing the prior
value 5. Compare active write and capture edges and replay against the
same ICL and BSDL. Keep the primary and scan-driven sources as separate
controls. [Mixed-I/O fixtures](../../../tests/cases/ours/pattern_generation/mixed_io/) · [AccessProbe BSDL](../../../tests/cases/ours/pattern_generation/access_link/simple.bsdl) · [Tcl driver](../../../tests/src/pattern/probe_mixed_io.tcl) · [Remote wrapper](../../../tests/src/pattern/run_mixed_io_probe.sh)

## AccessLink and external BSDL dependency

IEEE 1687-2014 §6.4.17, printed pp.133–135, distinguishes standard IEEE 1149.1
AccessLinks from opaque generic controllers. Standard links live at the top
level, refer to an external BSDLEntity and its INSTRUCTION_OPCODE entries, and
select ordered, single-chain child ScanInterfaces. ActiveSignals are named
outputs in the link's namespace and are active only for instructions listing
them. [Combining different index expressions on one active signal](../../tests/src/ieee1687-review.md#combining-active-signal-indices)
uses the outer bounds and the first selection's direction. The tools
warn because §6.4.17 does not specify this combination.
The standard leaves generic-controller semantics open. Inferring a
hardware model requires additional information from the provider.

Annex E.29/E.30, pp.249–252, demonstrates implicit scan-interface attachment,
serial concatenation and qualified `Tap1.toSWIR` connections. E.30 contains
obsolete spellings (`STD_1149_1`, `BSDL_Entity`) and typographical mistakes;
new fixtures must use the normative §6.4.17 grammar and complete missing
instrument definitions rather than copying those mistakes.

Tessent Shell Reference Manual **v2023.4**,
`tshell_ref/topics/Command_Accesslink_id84260660.html`, explicitly requires
`read_icl ... -bsdl_file ...` and a matching BSDL entity. It states support for
the 1149.1-2001 BSDL form, separately from the IEEE grammar accepting 2013.
Elaboration replaces the AccessLink with a generated TAP instance under the same
instance name and adds its external TAP ports. The generated instruction and
scan-path models depend on BSDL attributes; ICL alone does not supply their
widths or opcodes. The documented reset value of that generated model is not an
instruction to reset hardware automatically.

The language fixtures under `standard/access_link/` and `tessent/access_link/`
lack companion BSDL and contain placeholder instrument ports. The configured
pattern-generation fixtures pair full networks with their BSDL. The CLI
accepts `--bsdl ENTITY FILE`, builds the supported TAP model through
`ElaborateTapNetwork`, and includes that model in `--debug` flat output.
The BSDL registry rejects duplicate entities and retains the original model.
Unbound links still need their actual BSDL for instruction replay.
[Configured standard TAP validation](#configured-standard-tap-corpus-replay)

The local **IEEE Std 1149.1-2001 (R2008)** PDF is
`~/win11/Zotero/storage/RLZEUHNS/IEEE Standard Test Access Port and Boundary-Scan Architecture.pdf`.
Annex B.8.13.3(a), printed157/PDF165, specifies the nine mandatory register
associations and requires validation when they are explicitly repeated in BSDL.
Section8.14.1(b–c), printed58/PDF66, selects DEVICE_ID for USERCODE with its own
capture data. Section8.1.1(d), printed36/PDF44, requires otherwise unused binary
codes to act as BYPASS. These rules now inform the native datapath; see
[model coverage and remaining limitations](pattern-model-coverage.md).

### Compare standard AccessLink binding in Tessent

Use Tessent Shell 2026.2 and the local
`tests/cases/ours/pattern_generation/multiple_taps` fixtures. In a fresh
directory, copy `single_explicit.icl`, `single_explicit.pdl`, and
`models.bsdl`. The BSDL file contains two entities. Extract the complete
ProbeA entity with `sed -n '1,/^end ProbeA;/p' models.bsdl > ProbeA.bsdl`.
Run the following with `tessent -shell -dofile compare.tcl -logfile compare.log`.

```tcl
set_context patterns -ijtag
read_icl single_explicit.icl -force -bsdl_file ProbeA.bsdl
set_current_design MultiTapTop
set_system_mode analysis
open_pattern_set verify -no_initial_ireset
dofile single_explicit.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets verify
exit -force
```

Run two controls in separate Shell sessions. First omit `-bsdl_file
ProbeA.bsdl`. Then restore that argument and remove only the `Instance a
Of TapCell` declaration from the ICL copy. Tessent stopped at `read_icl`
in both controls, reporting the missing ProbeA entity and invalid
`ScanInterface` specifications, respectively. The intact fixture with
ProbeA produced three applies and a cared `a.value` compare of `0101`.
Tessent selected opcode `0100`, and native generation selected `0011`.
Both opcode declarations select `a.client`. Both native builds reproduced
byte-identical PDL and flat ICL on the four source/flat/generated replay
forms. [Native commands](pattern-generation.md#bind-a-standard-accesslink-before-flat-export)

For the IEEE example, copy `tests/cases/standard/access_link/ieee_examples.icl`
and remove its separate generic link. Run the first three setup commands
with the ICL copy, omit the BSDL argument, and select `Top`. Tessent
reported the missing `chip2542` entity at `read_icl`. The example names
the entity and instruction, and a physical replay requires their actual
model. [IEEE 1687-2014 §6.4.17](https://studylib.net/doc/27293768/1687-2014-)

### Native TAP controller timing

IEEE Std 1149.1-2001 (R2008), local Zotero `RLZEUHNS`: Figure 6-1 and
§6.1.2 (printed 18–23 / PDF 26–31) define the state machine and five-TMS reset.
§6.2.1/Table 6-2 (printed 24–27 / PDF 32–35) specify falling-edge TDO controls;
§6.3.1 (printed 31 / PDF 39) specifies asynchronous active-low TRST;
§7.2.1/Table 7-1 (printed 34–35 / PDF 42–43) separates rising capture/shift,
falling instruction update/reset, and asynchronous instruction reset. These
govern `TapController` and the edge execution in `TapExecution`.

The instruction-register continuation consumes those IR actions in
`TapInstructionRegister`. Table 7-1's separate shift/parallel stages and
§7.2.1(c–f) govern capture, shift, update and reset timing; undefined shift-stage
values are not treated as retained hardware knowledge. BSDL opcode alternatives
remain alternatives on reset rather than selecting an arbitrary encoding.
Optional TRST is handled from the parsed `TAP_SCAN_RESET` role. Reset replay
uses the wiring or modeled Test-Logic-Reset sequence for the bound controller.
DR capture, shift, and update use the selected route's modeled state.
[TAP execution and comparison](#tessent-hierarchical-tap-and-board-replay)

### AccessLink connection precedence probes

IEEE 1687-2014 §6.4.17(f), printed p. 135, fixes interface ordering from TDI
toward TDO. The Tessent Shell Reference Manual v2023.4, *AccessLink*, describes
the synthesized TAP instance and top-level ports. Before implementing connection
precedence, eight self-constructed variants of the maintained AccessLink fixture
were elaborated in isolated **Tessent Shell 2026.2** processes under the authorized
`lianghuaxiao` account. No original EDA project files were edited.

| Probe | Observed 2026.2 result |
| --- | --- |
| Baseline | Elaborates and emits expanded ICL |
| Existing correctly typed TAP ports, TDO without Source | Reuses those ports and supplies TDO's TAP source |
| Existing TDO Source | Rejected during `read_icl`; TAP_SCAN_OUT must not have a Source statement |
| TDI declared as DataInPort | Rejected during `read_icl`; wrong port function |
| Explicit child ScanInPort InputPort binding | Rejected during elaboration, ICL98 |
| Explicit feedback binding on first member of a two-interface chain | Rejected during elaboration, ICL98 |
| Explicit child select/capture/shift/update bindings | Preserved in expanded ICL |
| Two listed child interfaces | First child feeds the second, and the second returns to the TAP |

The four accepted cases returned zero, printed the exact completion marker, and
produced fresh expanded ICL. The four rejected cases returned one and produced
no expanded ICL; the cause was checked in each console log. These are measured
elaboration rules, not evidence that a network with explicit disabled controls
can generate patterns. They informed the native serial assembly below; they are
not a native/vendor pattern-equivalence result.

Reproduce the inputs with
`python3 tests/src/pattern/probe_pattern_access_link_connections.py <fresh-directory>`.
The eight complete ICL/BSDL/Tcl pairs are staged from source-controlled,
self-constructed fixtures without storing duplicate module files in Git. The
stager rejects existing destinations; its safety checks run in `make check`.
Execute each `run.tcl` in its own fresh remote process/directory, never locally.
The commands use `patterns -ijtag / setup`; their legality was checked in the
v2023.4 *set_context*, *read_icl*, *set_current_design*, and *write_icl* topics.
Generated evidence is ignored under
`build/access-link-connections-evidence-20261026/`; the isolated remote directory
is `/data/workspaces/lianghuaxiao/test/tessent_ijtag/icl-toolsets-connections.h7xp5L`.

The native AccessLink binder now applies the observed conflict rules before
model construction: existing BSDL-named TAP ports must have the matching ICL
port kind, an existing TAP output cannot specify `Source`, and a selected
child scan input cannot already have an instance `InputPort` binding. Explicit
control bindings remain accepted. These checks borrow the shared AST and
preserve its source. These checks run before assembling the serial route
and binding controller events.
Absent optional BSDL TAP roles do not reserve unrelated ICL identifiers.

`ElaborateTapNetwork` now implements the probed serial topology for IJTAG client
interfaces: reuse/synthesize scalar BSDL TAP pins, connect TDI to the behavioral
datapath, select each child SI's predecessor by instruction opcode, return the
last child SO to that instruction's datapath route, and connect the TAP output
to TDO. The two-interface regression checks core→peer→TAP directly against the
retained probe's order; shared instruction routes deduplicate identical codes.
Explicit control bindings remain intact. The initial probe qualified
connectivity. Later vendor runs check physical IR and DR replay on supported
controller and board fixtures.
[Vendor replay results](#tessent-hierarchical-tap-and-board-replay)

## Scheduling solver and PDL operand interpretation

The continuation uses Z3 4.13.3 for a native constraint backend, following the
useful known/value bit-vector representation in Honza255's `icl_retargeting.py`.
The input remains this repository's shared elaborated netlist and compiled logic;
there is no second ICL parser. Unknown hardware terminals remain unknown, not
free solver choices. A bounded proof failure must remain distinguishable from
an unsatisfiable configuration.

`pattern_symbolic` currently has concrete-versus-symbolic checks over all 81
pairs of two-bit three-valued inputs, plus control justification and unknown-state
checks. These validate combinational constraints, not a completed scheduler.
`pattern_values` reuses the PDL frontend's numeric syntax and Z3's arbitrary-size
integer conversion. IEEE 1687-2014 7.8(b,c), printed p.156, explicitly specifies
zero/X left extension and truncation only of extra leading zero/X bits; these
rules must not be confused with ICL numeric tokens or with signal-width padding.

For development, install Z3 headers/library or run `make z3-deps`. The explicit
bootstrap downloads the official `z3-4.13.3` source archive, checks SHA-256
`f59c9cf600ea57fb64ffeffbffd0f2d2b896854f339e846f48f069d23bc14ba0`, then builds a
static archive under ignored `build/deps/`. It needs CMake, a C++ compiler,
Python, curl and tar. Override `Z3_PREFIX` or `Z3_CFLAGS`/`Z3_LIBS` for an installed
library; static checks also require `Z3_STATIC_LIB`. Formatter/LSP builds do not
link this backend. `make check` includes its native/static tests. The upstream
sources, generated headers and compiled libraries are never Git inputs.
See [Z3 license](../../licenses/Z3.txt) for redistribution of solver-linked binaries.

### Reservations on bypassed scan registers

IEEE 1687-2014 §6.4.8(j), (q) and (r) cover capture, reset and update.
§6.4.11 covers ScanMux routing, §6.4.17 covers AccessLink instructions
and §6.5.2(i) covers alias grouping. §§7.9.10–14 describe reads, writes,
raw scans, interface overrides and apply timing. §§7.9.19–20 cover
ownership. IEEE 1149.1-2001 §6.1.2 describes the TAP states.
The [AccessProbe BSDL](../../../tests/cases/ours/pattern_generation/access_link/simple.bsdl)
sets the four-bit IR capture to `0001` and selects IJTAG_ON with `0011`.
The [candidate lengths](architecture.md#extended-scans-for-hidden-registers)
are scheduler choices. The [regressions](../../tests/src/pattern/model-verification.md#reserved-scan-scheduling)
check masked holds, actual serial inputs and observations at the gate.

With Icarus Verilog 14.0 (devel, 78c0c2f-dirty), the
[edge driver](../../../tests/src/pattern/hidden_scan_oracle.sv) reused the
`ScanRegister` module from the [pinned source](#honza255icl_parser).
The whole, partial, multiple, self-capture and three-shift overlap
streams passed. In the overlap case, shifting `100` into the captured
chain `111110xx` left the gate at `00`, target at `1111` and tail at
`11`. This tests
register behavior on the reduced wiring. The driver supplies the shift
counts and controls, so this comparison does not test another scheduler
or a complete TAP. See the [reproduction commands](../../tests/src/pattern/model-verification.md#reserved-scan-scheduling).

Tessent Shell 2026.2 rejected the vector input association on the
standalone client during ICL elaboration. With a scalar input and one
lane, it exported a single gate apply both with and without a reservation.
The export omitted `iTake`, so it cannot establish whether the hidden
target retained its value.

Synopsys `slmip_shell` Y-2026.03-SP1 rejected `read_icl`. The inspected
`testmax_shell` release exposed no IJTAG commands. Direct comparisons
with vendor scheduling remain unavailable.

### TCK idle-cycle scheduling

IEEE 1687-2014 §7.9.17, printed pp. 175–176, specifies `iRunLoop`: TCK is
the default counting clock, subsequent commands wait for at least the requested
count, and unapplied reads/writes are errors. System-clock use requires prior
`iClock` handling and transitive frequency adjustment; absolute-time use requires
period information. The generator replays counted TCK waits, qualified
system-clock waits, and invariant elapsed waits. Fixed-point acceleration
reduces replay work while keeping the emitted count. Clock-driven elapsed
changes still require a model of the active clock events.
[Supported clock paths](pattern-generation.md#absolute-time-waits-without-clock-driven-state)

### Enumerated read/write operands

IEEE 1687-2014 §7.9.10(c–d), printed p. 166, and §7.9.11(c–d), printed
p. 167, bind an enumerated operand to the `RefEnum` attached to the named
register, port or alias. The §7.9.10 explanation treats it like a plain number;
§7.8 supplies width conversion. Read X bits clear comparisons, while write X
bits retain previous controlling values. The generator reuses the elaborated
enum table and its instance parameters, retaining those distinct masks.
This does not extend numeric-only `iState` (§7.9.22) or `iRunLoop` syntax.

### State assumptions for top-level pins

IEEE 1687-2014 §7.9.22, printed pp. 180–182, allows `iState` to describe
registers and top-level DataInPort/SelectPort state. Internal ports are not
state points. Rules (c), (e), (f) and (i) retain unknown placeholders, use the
latest specified value, update the default/LastWrittenValue logic snapshot and
forbid resulting device operations. The current generator supports these pin
assumptions alongside ScanRegister assumptions, including aliases and slices.
Controller-owned instruction state still requires explicit TAP reset.
[Modeled execution and readback](pattern-model-coverage.md)

### Alias access groups

IEEE 1687-2014 §6.5.2(i), printed pp. 136–137, requires every element of
an `AccessTogether` alias to be accessible in one scan-chain or parallel-port
operation, updating together. Its explanation describes a single scan
load/unload operation and requires an error when simultaneous access cannot
be achieved. This differs from §7.9.14(c) `iApply -together`, which groups all
queued writes and does not group reads.

The scheduler enforces this for qualified scan, DataRegister and primary-port
targets when resolving a PDL alias. A partial
reference retains the full alias group and nested marked aliases expand that
group transitively. This is the implementation's conservative application of
“all elements”. Read
comparisons may wait past incidental prerequisite captures, and overlapping
read groups share a legal comparison frame. The solver and concrete replay
both check completion. Each unique referenced read/write group is expanded once per
apply. Constraints scale with the scan horizon and expanded group membership.
Only grouped read targets add observation-frame decisions.

The simultaneous-access check runs when PDL uses an alias group.

### Sparse writes to a wide scan network

Use the [partial alias write](pattern-generation.md#dependency-guided-scheduling)
on `wide.icl`. For N branches, repeat the gate, target and mux declarations
up to index N−1. Each new gate takes its input from the preceding mux.
Connect `so` to the last mux. The [regression](../../../tests/src/pattern/test_dependency_scheduling.py)
checks the complete writes on both scans, then repeats the operation on
flat ICL and replays generated PDL. With all branches initially closed,
opening both targets costs N shifts. The simultaneous update requires
N + 16 shifts. No other target needs to be on the active path.

```sh
/usr/bin/time -f '%e %M' build/icl-pattern-generation \
  --icl source.icl --pdl alias.pdl --output native.pdl
```

Two runs per build on x86-64 Linux with GCC 16.2.1 `-O2` and Z3 4.13.3
produced identical dynamic and static PDL at each size. The regression
suite was running on the same host.

| Branches | Scan registers | Shifts in two scans | Wall time (s) | Peak RSS (KiB) |
| ---: | ---: | ---: | ---: | ---: |
| 64 | 128 | 144 | 0.11–0.12 | 80,496–83,412 |
| 128 | 256 | 272 | 0.30–0.31 | 84,956–87,916 |
| 256 | 512 | 528 | 1.34–1.50 | 108,536–111,460 |

At 512 branches the two source runs, static flat run and dynamic
generated-PDL replay produced identical 19,364-byte output. The source
runs took 8.42–8.43 s and peaked at 176,464 KiB. Solver and scheduling
limits still apply. The regression also checks a smaller nested network
by enumerating the reachable gate states and minimum shift counts.

#### Sparse writes with a reservation and a wait

On 2026-12-13 the [merged sparse case](../../../tests/src/pattern/test_dependency_scheduling.py)
held the last gate closed through two calls. The first writes the high half
of `pair`. The second waits two root cycles and writes the low half. Repeat
`test_sparse_merge_preserves_closed_gate_and_wait_boundary` with the same
N-branch extension above and substitute N−1 for 63 in the reservation,
assumption and release. Run the timed generator command above with the new
PDL and `--debug`. Compare source, canonical flat and generated-PDL results.

These x86-64 Linux measurements used WSL2, GCC 16.2.1 `-O2` and Z3 4.13.3
while the regression suite ran on the same host. The times are for one
source run per binary. Peak RSS is the maximum across the two source runs,
flat ICL and generated-PDL replay.

| Branches | Shifted bits by apply | Dynamic (s) | Static (s) | Peak RSS (KiB) |
| ---: | --- | ---: | ---: | ---: |
| 64 | 64, 80, 80 | 0.16 | 0.17 | 80,260 |
| 256 | 256, 272, 272 | 2.16 | 2.18 | 108,972 |
| 384 | 384, 400, 400 | 5.98 | 6.08 | 122,708 |
| 512 | 512, 528, 528 | 12.25 | 11.97 | 173,500 |

All four outputs agreed byte for byte at each size. The three scan groups
preserved all gates except the two requested openings. The first payload
was `0xa500` and the last was `0xa55a`. This client has no TAP controller.
The 64- and 256-branch outputs also matched `a47ad75`. Before the scheduler
kept known selector fills on an already open path, the 384- and 512-branch
cases reached the solver limit on the second call.

At 640 branches, five of six attempts produced identical PDL with 640,
656 and 656 shifts. Two dynamic source runs took 49.02 and 51.98 s, the
static source took 51.78 s and generated-PDL replay took 19.62 s. Peak
RSS reached 1,305,504 KiB. Flat ICL replay reached the solver limit on
the first call after 59.33 s and preserved the existing output. Repeating
the same command succeeded in 50.24 s. The limit leaves reachability
unproved, so use 512 branches as the largest repeatable case measured here.

The raw-call benchmark also checks every input, return and apply group.
With the following arguments, all 40 runs matched the serial reference
and stayed within the benchmark limits. At 512 calls the merged source
runs produced 1,024 capture/shift/update groups and 4,096 shifted bits in
5.01–5.06 s with peak RSS of 87,116 KiB. The same workload took 1.16–1.23 s
as a serial program on this build.

```sh
python3 tests/src/pattern/benchmark_raw_merge_calls.py \
  --parent "$parent_binary" --binary build/icl-pattern-generation \
  --output "$report_dir" --sizes 64 512 --wide-widths 1024 2048 --repeats 2
```

#### Vendor control for the wide network

Tessent Shell 2026.2 reported `ICL1-1` at `AccessTogether` during
`read_icl`. Removing that property alone left the original network
without a complete scan interface. Use this explicit control to compare
the scan operations independently of the alias directive.

1. Copy `ActiveRawLeaf` from [the child fixture](../../../tests/cases/ours/pattern_generation/active_child_raw/model.icl).
   Give `WideDependencies` the same root control ports and `client`
   interface as the fixture's `Top`, omitting the root `DefaultLoadValue`.
2. Add `CaptureSource gate0;` to gate 0 and repeat for each gate using
   its own name. Replace each target register with an instance of
   `ActiveRawLeaf`. For branch 0 use the following connections and repeat
   with the corresponding index. Use the unmarked alias
   `Alias pair[15:0] = target0.value, target1.value;`.

```text
Instance target0 Of ActiveRawLeaf {
  InputPort si = gate0; InputPort sel = gate0;
  InputPort ce = ce; InputPort se = se; InputPort ue = ue;
  InputPort tck = tck; InputPort reset = reset;
}
ScanMux path0 SelectedBy gate0 { 1'b0: gate0; 1'b1: target0.so; }
```

Keep the individual select connections. Giving all 256 target registers
the same root controls without gating their events reaches the native
scan-event resource limit on this example.

Save the model as `model.icl` and the following as `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule WideDependencies
iReset
iWrite target0.value 0xa5
iWrite target1.value 0
iApply -together
```

```tcl
set_context patterns -ijtag
read_icl model.icl -force
set_current_design WideDependencies
set_system_mode analysis
open_pattern_set sparse_access -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets sparse_access
write_patterns tessent.stil -stil -pattern_sets sparse_access
```

Repeat in a fresh directory with native PDL as `source.pdl`. For the
reverse direction prepend `iPDLLevel 1` to each vendor PDL file and append
`iCall sparse_access`. Run on the original and debug-flat ICL with both
builds. Keep the vendor's additional `iRead` operations in that replay.
Compare the ordered loads and captures with the STIL groups by pin name.
On this timeplate `se` and `sel` change at 99 ns, so use their previous
vector values at the 25 ns TCK edge. Sample `so` at 24 ns, take `si`
from the current vector and reverse the shifted bits for register order.

At 256 branches the two Tessent exports agreed on all 528 input and
compare bits in 539 tester cycles. Both matched the native loads and
the captures from wrapped PDL. The native partial alias write with
`AccessTogether` restored on the gated model produced the same loads as
the explicit pair. At four branches the direct Tessent schedule left both
selectors open. Native scheduling closed both at the final update, which
Tessent preserved when re-exporting native PDL. Both schedules shifted
4 then 20 bits and wrote the same target values. Compare the final
selectors separately when a subsequent operation depends on them.

### Alias end-state obligations

IEEE 1687-2014 §6.5.2(h6) and its explanation, printed p. 137, limit a
PDL override of `iApplyEndState` to the next apply interval. An override in the
final interval requires an additional operation restoring the specified state.
This is a persistent ICL directive, not a property enabled only when PDL uses
the alias name. Treating it as `DefaultLoadValue`, or accepting it while emitting
only the requested final write, is insufficient.

The scheduler resolves the directive along ungated direct access paths. It
checks binary values, conflicting directives, compatible constants and matching
register reset values. It schedules restoration for qualified targets and
checks reservations during replay. Use the [DataRegister example](pattern-generation.md#dataregister-end-state-example)
to exercise an override, a comparison of the held value and a comparison after
restoration. The [end-state qualification](../../tests/tessent-goldens.md#end-state-qualification)
records the ordered apply comparison procedure and the Tessent result.


### Combinational port writes

IEEE 1687-2014 §7.6(c–i), printed p. 153, assigns data ports controlling state
separate from expected/hardware state, initializes controlling bits from non-X
default/reset values or zero, and includes primary-input stimulation in iApply.
§7.9.11(d), printed p. 167, retains controlling state on X writes. Therefore an
X write to a disabled output is not a no-op: its previous controlling value
must be established. The scheduler stores that history separately, including
when another command changes the upstream input.

The measured Tessent Shell 2026.2 `WidthProbe_xx96` and
`AscendingWidthProbe_xx96` cases accept explicit X on fixed leading padding
of narrow OneHotDataGroup Port contributors, while 0/1 there is rejected as
fixed unknown. This is a narrowly implemented vendor behavior, not a general
IEEE rule allowing X to discard controlling requirements. The proof follows
Source bit mappings to a OneHotDataGroup and requires every contributor to
pad that bit. Dynamic enable uncertainty is never classified as padding.
Native and symbolic models retain the padding as X. The existing three-state
truth-table tests independently check unique, absent, multiple and uncertain
enables against §6.4.15 and Tessent's OneHotDataGroup reference topic.

## Remaining retargeter work and independent references

The comparisons below use Tessent Shell 2026.2 pattern-generation runs.
Use the [remaining requirements](remaining-work.md) to choose additional cases. The installed
2023.4 *Tessent IJTAG User’s Manual*, “ICL and PDL Limitations”, also lists
callback DataRegisters, ICL black boxes in `iScan`, `iScan -stable`, and
`iApply -together` as limitations for retargeted patterns. These limits
describe that release and mode. Probe the exact input on 2026.2 before
extending a vendor result to another topology or command variant.

| Work | Evidence and comparison |
|---|---|
| Multi-TAP paths and opaque raw scans | Tessent and native replay agree on qualified cascaded and intermediate returns and on separate raw applies for different named TAPs. IEEE 1687-2014 §6.4.14 requires one active source on an active `OneHotScanGroup` and leaves its value undefined when multiple sources are enabled. Check dynamic returns with known, unknown, and conflicting enables and verify the shift and update of shared storage independently. [TAP results](#tessent-hierarchical-tap-and-board-replay) · [IEEE §6.4.14, p. 128](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=2) |
| Scan events and elapsed time | Tessent 2026.2 exported consecutive 100 ns and 200 ns pattern sets. An attempt to put multiple TCK pulses in one timeplate failed `W39-1`. Downgrading that diagnostic exported vectors that failed pin replay. IEEE 1687-2014 §7.9.17 makes `iRunLoop -time` a minimum elapsed interval with clocks running. Clock-dependent cases need known timing or a supplied waveform, with before-edge observations and after-edge state checked against an independent reference. [Vendor comparison](#consecutive-and-concurrent-tck-rates) · [IEEE §7.9.17, pp. 175–176](https://studylib.net/doc/27293768/1687-2014-1-) |
| DataRegister callbacks and readback | Tessent 2026.2 rejected the archived callback fixture and the tested self-fed and mutually fed DataRegisters. IEEE 1687-2014 §6.4.9 describes callback registers in terms of PDL procedures and modeled endpoints. Test procedure arguments, ordering, unknown results, and endpoint state directly. Real sample histories require a device transport. Siemens documents `iGetReadData` in interactive SiliconInsight, a distinct mode from manufacturing pattern export. [Vendor comparison](#tessent-hierarchical-tap-and-board-replay) · [IEEE 1687-2014](https://standards.ieee.org/ieee/1687/3931/) · [SiliconInsight 2022.4, interactive IJTAG](https://iccircle.com/static/upload/img20241019140114.pdf#page=153) |
| Resource ownership and scheduling | Apply the directional comparison to ownership cases Tessent accepts. Compare held values and operation order across boundaries. For optimization, the Baranowski, Kochte, and Wunderlich model provides a bounded oracle for small networks with structural and sequential dependencies and unknown values. Measure the existing scheduler separately on representative larger networks. [Ownership comparison](#pattern-lifecycle-in-stil) · [Reconfigurable Scan Networks](https://www.iti.uni-stuttgart.de/fileadmin/rami/files/publications/2015/TODAES_BaranKW2015.pdf) |
| Model and vendor round trips | IEEE 1687-2014 §6.4.17 names `chip2542` and `ijtag_en` without supplying the BSDL opcodes. It leaves generic controller behavior to the implementation. The compatible expanded legacy board provides a separate executable case. Physical STIL qualification also needs the tester pin map and DUT timing. [IEEE §6.4.17, pp. 133–135](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=8) · [IEEE 1450.3 tester resource constraints](https://standards.ieee.org/ieee/1450.3/2161/) |

### Opaque child with a modeled selector output

IEEE 1687-2014 §6.4.8 specifies held update behavior when scan registers
drive data outputs or mux selects. On the hierarchical selector model,
Tessent 2026.2 IJTAG exported the visible-register root sequence.
It accepted the opaque bypass scan and rejected the first nine-bit scan
through the unsourced child. With either model it rejected `child.local`
as an internal interface in this context and warned that it ignored
`-stable`. Use the [root comparison](#opaque-one-hot-comparison) below
to separate physical scan lengths and loads from native child readback.
[IEEE 1687, p. 116](https://studylib.net/doc/27293768/1687-2014-1-) · [Tessent opaque-root comparison](pattern-generation.md#opaque-root-scans)

Use the `RouteSelectorCell` variant in the maintained regression. Its
`ctrl.selected` output forwards the held `ctrl.open` bit to the child's
select and to the bypass mux. Reset, request an eight-bit scan of
`child.local` with SI `0xA6`, all SO bits masked and `-stable`, then apply.
Run with `--model_readback --debug`. Compare the physical scan line and
read history with the companion model that supplies an explicit eight-bit
child register with unknown capture.

Both models open `ctrl.open` to `1` and shift `0b101001101` through the
root client. The child's actual result is `0bxxxxxxxx`, its miscompare
mask is `0b00000000`, and a subsequent read of `ctrl.open` observes `1`.
Repeat the opaque case on hierarchical and debug-flat ICL, then replay the
generated PDL on both. The private shift interval stays absent from the
exported files.

Repeat `iReset` and the eight-bit request 64 or 256 times for a scale check.
At 256 requests, the hierarchical dynamic and flat static runs wrote the
same 71,001-byte PDL in 1.17–1.41 s with 120,496–121,012 KiB peak RSS.
[Reproducible test and companion model](../../../tests/src/pattern/test_dynamic_opaque_routes.py)

### Opaque one-hot comparison

Use [the opaque leaf instructions](pattern-generation.md#select-an-opaque-leaf-through-a-one-hot-return)
with `one_hot.icl` and with the shared leaf definition in
[`nested_one_hot.icl`](../../../tests/cases/ours/pattern_generation/gated_sib_raw/nested_one_hot.icl).
Keep the original top name `Top`. For a visible comparison, restore
`Source value[0];` in the leaf's scan output and add
`ScanRegister value[7:0] { ScanInSource si; CaptureSource 8'bx; ResetValue 8'bx; }`.
Keep the same load and enable. For the `RouteSelectorCell` case use its
own opaque and visible models with the test top `Chains` renamed to `Top`.

Save the following as `source.pdl` for both the selector and direct one-hot cases.

```tcl
iPDLLevel 1
iProcsForModule Top
iReset
iScan client 1 -si 1 -so 0; iApply
iScan client 9 -si 0b101001101 -so 0bxxxxxxxx1; iApply
iScan client 9 -si 0 -so 0bxxxxxxxx1; iApply
```

For the nested model replace the three scans after `iReset` with these four.

```tcl
iScan client 3 -si 2 -so 1; iApply
iScan client 11 -si 0b10100110100 -so 0bxxxxxxxx010; iApply
iScan client 11 -si 0b01011011010 -so 0bxxxxxxxx100; iApply
iScan client 11 -si 1 -so 0bxxxxxxxx010; iApply
```

Run the [Tessent Shell procedure](#raw-scans-through-a-one-hot-return)
in separate directories with each ICL saved as `model.icl`. Substitute
`model.icl` for `one_hot.icl` and `opaque_route` for `raw_1hot`, including
the final `iCall` in the replay wrapper. Tessent 2026.2 exported all
three visible controls. Each opaque model reached analysis and passed the
bypass scan. Its first active interval failed at `iApply` with a scan path
configuration error.

For each pair run the native generator on the authored sequence and on
the wrapped visible export with each ICL. Use `--debug` for the original
input, then repeat with `debug/Top.icl` and replay native output on both.
Both builds produced identical PDL within each pair, 185 bytes for the
selector and direct cases and 258 bytes for the nested case. The SO masks
leave all child captures unchecked. The [native tests](../../../tests/src/pattern/test_dynamic_opaque_routes.py)
check unknown data, care masks, stable fill and unique selection under
IEEE 1687-2014 §6.4.14 separately.

For a scale check, keep the PDL header and repeat the nested sequence
from `iReset` onward 256 times.

```sh
/usr/bin/time -f '%e %M' build/icl-pattern-generation \
  --icl model.icl --pdl scale.pdl --output out.pdl
```

Repeat with the static build and `debug/Top.icl`. On x86-64 Linux
with GCC 16.2.1 `-O2`, two runs per configuration produced identical
57,888-byte PDL for 1,024 scans. The visible models took 1.16–1.31 s
and 93,604–94,260 KiB peak RSS. The opaque models took 1.21–1.46 s
and 93,480–94,448 KiB.

### Counted waits on opaque roots

Use `model.icl` and `visible_model.icl` from the
[opaque root fixture](../../../tests/cases/ours/pattern_generation/opaque_root_scan/README.md)
in separate directories. In each directory name the file `model.icl`
and rename the module to `Top`. Use the following `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Top
iReset
iScan client 8 -si 150 -so 0bx
iApply
iRunLoop 3 -tck
iScan client 8 -si 105 -so 0bx
iApply
```

For named chains, use `MODEL` from the
[parallel root tests](../../../tests/src/pattern/test_opaque_parallel_scan.py).
Make the visible control by replacing `ScanOutPort so[5:4];` with these
declarations.

```icl
ScanRegister a[3:0] { ScanInSource si[3]; ResetValue 4'b0; }
ScanRegister b[6:0] { ScanInSource si[2]; ResetValue 7'b0; }
ScanOutPort so[5:4] { Source a[0], b[0]; }
```

Replace the first scalar scan with these two requests. Replace the second
with the same pair using `-si 6` and `-si 62`. Keep one apply per pair.

```tcl
iScan client -chain first 4 -si 9 -so 0bx
iScan client -chain second 7 -si 65 -so 0bx
```

Follow the [Tessent Shell and replay procedure](#raw-scans-through-a-one-hot-return)
with `model.icl` and pattern set `root_idle`. Tessent 2026.2 exported both
visible controls with a single three-cycle wait between applies. Both opaque
models failed at the first apply with unconfigured scan paths.

Run each source, wrapped visible export and generated PDL on the original
and debug-flat ICL with each build. The scalar outputs matched at 159 bytes
and the named outputs at 283 bytes. The comparisons mask all return bits.
For the default TCK rule in IEEE 1687-2014 §7.9.17 and observations across
waits, run the [scalar](../../../tests/src/pattern/test_opaque_root_scan.py),
parallel and [serial merge](../../../tests/src/pattern/test_opaque_root_serial_merges.py)
tests against each binary.

To check scale, replace the single wait with 4,096 copies, first with
count 3 and then with 18446744073709551615. Time the opaque programs with

```sh
/usr/bin/time -f '%e %M' build/icl-pattern-generation \
  --icl model.icl --top_module Top --pdl scale.pdl --output out.pdl
```

Repeat with `debug/Top.icl` and the static build. On x86-64 Linux with
GCC 16.2.1 `-O2`, two runs of each configuration took 0.05–0.08 s each
and 55,608–57,036 KiB peak RSS. Outputs matched within each model and count.

### Idle TCK on an opaque child route

Use the direct [opaque one-hot comparison](#opaque-one-hot-comparison)
and its visible control. Insert `iRunLoop 3 -tck` between the two nine-bit
scans. Use `opaque_wait` as the pattern set name in the Shell procedure
and in the wrapper's `iCall`. Tessent 2026.2 exported the visible
sequence with the three-cycle wait in place. The opaque input failed
at the first nine-bit apply, before the wait.

Run the authored PDL, wrapped visible export and generated PDL against
both original and flat models. The dynamic and static builds produced
the same 201 bytes for all combinations. Check the 1, 9 and 9 bit widths,
the `101001101` load, and the final `xxxxxxxx1` comparison. For the
default TCK and additive cycle rules in IEEE 1687-2014 §7.9.17, run
[the counted wait tests](../../../tests/src/pattern/test_opaque_child_raw.py).
The [one-hot tests](../../../tests/src/pattern/test_dynamic_opaque_routes.py)
also check that an unknown selection fails and a cared unknown stays unknown.

For a direct vendor comparison with the opaque child bypassed, use
`bypass_wait` as the pattern set and procedure name. Replace everything
after `iReset` with the following sequence.

```tcl
iScan client 1 -si 0 -so 0
iApply
iRunLoop 3 -tck
iScan client 1 -si 1 -so 0
iApply
```

Tessent 2026.2 exported identical procedures for the visible and opaque
inputs. The second scan observes the held zero before opening the route.
Both builds reproduced the same 131-byte PDL on the original and flat
models from the authored sequence, wrapped export and generated PDL.

For a scale check, replace the single wait with 256 copies, first with
count 3 and then with 18446744073709551615, in the `opaque_wait` program.
Use the timing command above
with `--top_module Top`. On x86-64 Linux with GCC 16.2.1 `-O2`, two runs
per build, count and original or flat model took 0.06–0.07 s each with
83,328–83,932 KiB peak RSS. All outputs kept 256 waits and matched
byte for byte within each count.

### Raw scans through a one-hot return

Use `one_hot.icl` from the [gated SIB fixture](../../../tests/cases/ours/pattern_generation/gated_sib_raw).
The closed route uses the bypass port. Opening the SIB connects the child
and makes the exact root width nine. A concrete raw route requires exactly
one known enabled source. [IEEE 1687-2014 §6.4.14](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=2)

Save this root-only sequence as `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Top
iReset
iScan client 1 -si 1 -so 0; iApply
iScan client 9 -si 0b101001101 -so 1; iApply
iScan client 9 -si 0b101001100 -so 0b101001101; iApply
iScan client 1 -si 1 -so 0; iApply
iScan client 9 -si 0b101001101 -so 0b101001101; iApply
```

In Tessent Shell 2026.2, run the root sequence against the same ICL.

```tcl
set_context patterns -ijtag
read_icl one_hot.icl -force
set_current_design Top
set_system_mode analysis
open_pattern_set raw_1hot -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets raw_1hot
```

Generate native PDL from `source.pdl` with `--icl one_hot.icl
--top_module Top --debug`. Add `iPDLLevel 1` before the vendor procedure
and `iCall raw_1hot` after it. Both native builds on the original and flat
ICL reproduced the same five scans, including the cared `101001101`
capture on closing and after reopening.

For the second and fifth root scans, substitute `iScan child.local 8
-si 0xa6 -so 0 -stable` and `iScan child.local 8 -si 0xa6 -so 0xa6
-stable` respectively. Tessent reports that `child.local` is internal in
this pattern context and warns that it ignores `-stable`. The native
test verifies both local captures, preserves the earlier root history
through each child scan, and lowers each child scan to the same root
load with a masked SIB comparison.
[Child readback and replay tests](../../../tests/src/pattern/test_dynamic_child_prefix.py)

For scale, repeat the five root scans with `iReset` between groups, 256
times. Both builds and both ICL forms produced 62,752 identical PDL bytes
for 1,280 scans in 1.26–1.44 s with 94,516–94,932 KiB peak RSS on x86-64
Linux with GCC 16.2.1 `-O2`. The equivalent `ScanMux` model took 1.19 s
and produced the same PDL.

To check a deeper route, run the shared-enable benchmark with each build.
It compares the same eight scans and modeled observations through 256, 512,
and 1,024 groups with equally long shared Enable alias chains.

```sh
python3 tests/src/pattern/benchmark_one_hot_raw.py --binary build/icl-pattern-generation
python3 tests/src/pattern/benchmark_one_hot_raw.py --binary build/icl-pattern-generation-static
```

At 512 groups, caching the resolved Enables reduced the dynamic runtime
from 4.61 s to 0.35 s. At 1,024 groups, both builds matched the mux
control byte for byte in 0.58–0.71 s with 152,144–152,276 KiB peak RSS.
The earlier forwarding walk had exceeded the existing time limit at that size.

### Three-way one-hot return

Use `three_way.icl` from the [gated SIB fixture](../../../tests/cases/ours/pattern_generation/gated_sib_raw).
The bypass route shifts the three-bit `mode` register. Each child route
adds its eight-bit storage. Save the following program as `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Top
iReset
iScan client 3 -si 2 -so 1; iApply
iScan client 11 -si 0b10100110100 -so 2; iApply
iScan client 11 -si 0b01011011010 -so 4; iApply
iScan client 11 -si 0b10100110001 -so 0b10100110010; iApply
iScan client 3 -si 4 -so 1; iApply
iScan client 11 -si 0b01011011100 -so 0b01011011100; iApply
```

Use the preceding Tessent procedure with `read_icl three_way.icl -force`
and pattern set `raw_3way`. Tessent 2026.2 exported six scans. The
fourth compares child A's retained `0xA6` and the last compares child B's
retained `0x5B`. Wrap the exported procedure with `iPDLLevel 1` and
`iCall raw_3way` for native replay. Use `--debug` and repeat with
`debug/Top.icl` to check the flattened form. Both builds produced the
same 359-byte PDL from the authored and vendor programs on both models.

The native child regression scans both local interfaces, changes the
selected child, and checks that each local history keeps its own value.
Zero-hot, multi-hot, and an unknown Enable after a known active contributor
all reject a concrete raw route. A change between the equal-width child routes
rejects `-stable`.
[Root replay](../../../tests/src/pattern/test_modeled_root_scan.py) ·
[Child history](../../../tests/src/pattern/test_dynamic_child_prefix.py)

Run the fanout comparison from the repository root.

```sh
python3 tests/src/pattern/benchmark_one_hot_fanout.py \
  build/icl-pattern-generation build/icl-pattern-generation-static
```

The benchmark changes the selected output during eight scans of each
group. Every Enable uses a bit of the same held register. At 1,024
contributors, the grouped and direct models produced the same 25,053
PDL bytes, including all eight modeled readbacks. Grouped source, flat,
and generated replay took 0.17–0.35 s with 95,420–139,760 KiB peak RSS
across both builds under GCC 16.2.1 `-O2`. The direct source control took
0.10–0.11 s. Other checks ran concurrently.

### Inverted one-hot return

Create an inverted variant of the three-way model.

```sh
sed 's/Port a\.so;/Port ~a.so;/' \
  tests/cases/ours/pattern_generation/gated_sib_raw/three_way.icl > inverted.icl
```

In the six-scan program above, replace the second and fourth scans with
the following commands, keeping their positions and the other applies.

```tcl
iScan client 11 -si 0b10100110011 -so 0b11111111010; iApply
iScan client 11 -si 0b10100110110 -so 0b01011001010; iApply
```

On the second scan, physical load suffix `011` sets `mode` to `100`
through the inverted return. On the fourth scan, the captured word
`01011001010` contains the complemented eight-bit value from A followed by
the original three-bit selector. Run the same Tessent Tcl with
`read_icl inverted.icl -force` and pattern set `raw_inverted`.
Tessent 2026.2 exported all six scans with those exact loads and comparisons.
Wrap the export with `iPDLLevel 1` and `iCall raw_inverted` to replay it on
the native original and flattened models. Both builds reproduced the same
359-byte native PDL from the authored and Tessent-exported programs.
[IEEE 1687-2014 §6.4.14](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=2)

The native child test writes `0xA6` and captures it through `a.local`.
The physical root comparison is `01011001xxx`, which includes A's inverted
return and a masked selector. The local slice and getter both preserve A's
original polarity. [Modeled child readback](../../../tests/src/pattern/test_dynamic_child_prefix.py)

For the fanout benchmark inputs, invert the odd-numbered contributor
ports and complement each root load when the previously selected port is
odd. Expected readback words stay the same because the mode register
drives the root output directly. At 1,024 contributors, both builds
replayed the eight captures on original and flat ICL and regenerated the
same 25,053-byte PDL. The inverted variant took 0.17–0.31 s and reached
139,780 KiB peak RSS under GCC 16.2.1 `-O2`. The control with direct
polarity took 0.16–0.33 s.

### Nested one-hot returns

Run the [three-way root program](#three-way-one-hot-return) against
`nested_one_hot.icl` in the [gated SIB fixtures](../../../tests/cases/ours/pattern_generation/gated_sib_raw).
The wrapper forwards both child returns to a subgroup, and the parent
selects between that subgroup and bypass. At reset, both subgroup leaves
are disabled, so the first root scan uses the three-bit bypass route.
Later scans select each eight-bit child in an 11-bit root scan.

For the direct form, start with `three_way.icl` and replace its
`OneHotScanGroup route` declaration with these two declarations.

```icl
OneHotScanGroup leaves { Port a.so; Port b.so; }
OneHotScanGroup route { Port leaves; Port bypass.so; }
```

Run the same Tessent procedure with pattern set `raw_nested` for each
form. Tessent Shell 2026.2 exported all six root scans for both forms.
Wrap each export in `iPDLLevel 1` and `iCall raw_nested`. Both native
builds generated 359 identical bytes from the authored and exported PDL
on original and flattened ICL. Native replay also verifies the two
children's local `0xA6` and `0x5B` captures after changing the selected
branch. A subgroup with an unknown Enable or multiple active outputs
rejects the scan when the parent depends on that subgroup for selection.
An explicit disabled wrapper keeps its subgroup off the selected route.
[IEEE 1687-2014 §6.4.14](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=2) ·
[Root scan tests](../../../tests/src/pattern/test_modeled_root_scan.py) ·
[Modeled child histories](../../../tests/src/pattern/test_dynamic_child_prefix.py)

Run the fanout benchmark with `--nested` to create a chain of groups.
Each new group adds an alternative controlled by a separate bit of the
same held selector register.

```sh
python3 tests/src/pattern/benchmark_one_hot_fanout.py --nested \
  build/icl-pattern-generation build/icl-pattern-generation-static
```

With 1,024 contributors in 1,023 nested groups, both builds matched the
direct control's 25,053 bytes and all eight modeled captures. Nested
source, flat and generated replay took 1.50–3.19 s and peaked at
192,896 KiB on x86-64 Linux with GCC 16.2.1 `-O2`. The direct source
control took 0.10–0.11 s. Other checks ran concurrently.

#### IEEE cascaded one-hot model

The printed example references `R1[0]` in `M3` and leaves `R1` undeclared.
The [repository fixture](../../../tests/cases/standard/one_hot_scan_group/cascaded.icl)
supplies the one-bit vector `R1[0:0]`. Run the native model inventory
on the fixture to check that `M1`, `M2`, and `M3` all round-trip to
canonical flat ICL. To check the scalar/vector diagnostic, change the declaration
to `ScanRegister R1` in a copy and keep `Source R1[0]`.
[IEEE 1687-2014 §6.4.14](https://studylib.net/doc/27293768/1687-2014-1-)

```sh
make build/pattern_netlist_inventory
build/pattern_netlist_inventory tests/cases/standard/one_hot_scan_group/cascaded.icl
```

In Tessent Shell 2026.2, run this load sequence with each declaration.

```tcl
set_context patterns -ijtag
read_icl cascaded.icl -force
set_current_design M1
set_system_mode analysis
```

Both files stop at `read_icl` because the abbreviated `M1` has no
`ScanInPort`. To isolate the register check, keep only module `M3` and
select it as the current design. Tessent rejects the scalar declaration
during `read_icl` because `R1[0]` uses it as a vector. The one-bit vector
loads and reaches the ICL71 check for the missing client `ScanInterface`.
To complete that control, add `SelectPort SEL` and
`ScanInterface Access { Port SI; Port SO; Port SEL; }` to `M3`. This
isolated vector form enters analysis. The scalar form still fails to load.
Use the complete [nested return fixtures](#nested-one-hot-returns)
for Tessent pattern export and native scan replay.

#### Shared midpoint comparison

The [executable cascade](../../../tests/cases/ours/pattern_generation/gated_sib_raw/midpoint.icl)
adds reset, capture and selection to a two-level one-hot return. A's
enabled output feeds both the midpoint and B's serial input. The
[seven root scans](../../../tests/cases/ours/pattern_generation/gated_sib_raw/midpoint.pdl)
use lengths `5, 8, 12, 12, 8, 5, 12`. Generate `out/midpoint.pdl` and
`out/debug/Top.icl` with the [user guide commands](pattern-generation.md#shared-midpoint-and-final-returns).

Use the [one-hot export procedure](#raw-scans-through-a-one-hot-return)
with `midpoint.icl`, the pattern set name `midpoint` and the authored
`midpoint.pdl` as `source.pdl`. In a separate directory, repeat with
`out/midpoint.pdl` as `source.pdl`. Compare the two `tessent.pdl` files.
To isolate the shared Enable, repeat both runs after removing only
`Enable sel;` from `MidLeaf.so`, keeping the midpoint and final return
Enables intact.

For reverse replay, copy the first export to `out/tessent.pdl` and run
the following commands from the repository root.

```sh
{
  printf 'iPDLLevel 1\n'
  cat out/tessent.pdl
  printf '\niCall midpoint\n'
} > out/invoke.pdl
build/icl-pattern-generation --icl out/debug/Top.icl --top_module Top \
  --pdl out/invoke.pdl --output out/reverse.pdl
cmp out/midpoint.pdl out/reverse.pdl
```

Tessent Shell 2026.2 produced four byte-identical exports. All seven
lengths, loads and cared comparisons matched. Both native builds reproduced
the same 418-byte PDL from the original, generated and exported programs
on source and flat ICL. The export preserves the requested comparisons.
The [modeled readback test](../../../tests/src/pattern/test_dynamic_child_prefix.py)
checks the actual captured words and retained updates independently.

To test child access, use the scan sequence from
`test_one_hot_midpoint_child_history_survives_route_changes` with
`iPDLLevel 1` and `iProcsForModule Top` before `iReset`. Both variants
reach analysis. In this pattern context Tessent 2026.2 ignores `-stable`
and rejects `a.local` as an internal ScanInterface. Native replay checks
the three-bit A capture on both routes. The second local scan of A compares
`101` against `000`. After returning to the midpoint, the latest local A
and B observations are `111` and `0000`, the last explicit root capture is
`010101001100`, and the first status clear reports two mismatched bits.

### Qualified root module selection

Load both ICL files from the [IEEE namespace example](../../../tests/cases/standard/module).
They define `ex1` in the root and `ex1ns` namespaces. IEEE 1687-2014
§§6.4.3–6.4.5 describe namespaces and give the two-file example.
Save `iPDLLevel 1` and `iNote {namespace example}` as two lines in
`namespace.pdl`, then select the root module explicitly.
[IEEE 1687-2014 §§6.4.3–6.4.5](https://studylib.net/doc/27293768/1687-2014-1-)

```sh
build/icl-pattern-generation \
  --icl tests/cases/standard/module/namespace_file1.icl \
        tests/cases/standard/module/namespace_file2.icl \
  --top_module ::ex1 --pdl namespace.pdl --debug --output out/ex1.pdl
```

Use `ex1ns::ex1` to select the named definition. Both native builds
replay the respective generated PDL from their flat models. Unqualified
`ex1` reports ambiguity and preserves existing output.

Tessent Shell 2026.2 reports a portless module and an empty module when
loading the two printed examples. To isolate namespace support, start
`patterns -ijtag`, run `read_icl -force` on this control, and select `ex1`.

```icl
Module ex1 { DataInPort d; DataOutPort q { Source d; } }
```

The control enters analysis. Run `open_pattern_set namespace_control -no_initial_ireset`,
`iPDLLevel 1`, `iWrite d 1; iApply`, and `iRead q 1; iApply`. Close the
set and run `write_patterns direct.pdl -pdl -pattern_sets namespace_control`.
For native replay, prepend `iPDLLevel 1` to the export and append
`iCall namespace_control`, `iNote [iGetReadData q -bin]`, and
`iNote [iGetStatus]`. Run the generator with `--model_readback`.
In the ICL control, append `NameSpace ex1ns;` and a second
`Module ex1 { DataInPort d; DataOutPort q { Source ~d; } }`. Tessent then
reports that ICL namespaces are unsupported during `read_icl`.
Native `::ex1` replays the export on the two-module model with zero
miscompares. Changing the PDL procedure binding and the top to
`ex1ns::ex1` gives one miscompare.

As a scale check, add 4,096 empty modules after the second `ex1`.
Repeat the write, compare, and readback notes with `--model_readback`
in both top selections.
The root selection reads `1` with zero miscompares, and the named
selection reads `0` with one miscompare. The native runs took 0.07–0.09 s
with about 115,400 KiB peak RSS on x86-64 Linux with GCC 16.2.1 `-O2`.
The prior named selection took 0.06 s and emitted identical PDL.

### IEEE instance and client interface example

The [instance fixture](../../../tests/cases/standard/instance/ieee_examples.icl)
completes the three abbreviated child interfaces in IEEE 1687-2014
§6.4.7. Listing each scan input, scan output and select port resolves the
native elaboration error. The loopbacks supply modeled connectivity for
the example. The native inventory round-trips `MyMod2` and `Top`, and
`Top` preserves `Inst4`'s broadcast permissions for `A`, `B`, and `C`.
[IEEE 1687-2014 §§6.4.7 and 6.4.16](https://studylib.net/doc/27293768/1687-2014-1-)

Tessent Shell 2026.2 stops at the namespace declaration in the full
fixture. To isolate the scan interfaces, keep `MyMod2` and `Top`, remove
`Inst1`, `Inst2`, `Inst3` and the clock generator's top inputs, and replace
the vector input ports of `Top` with three scalar client interfaces.
Use this lane for `A`, repeat it for `B` and `C`, and bind `Inst4`'s scan
and select inputs to the corresponding scalar ports.

```icl
ScanInPort SIa; SelectPort Sela;
ScanOutPort SOa { Source Inst4.SOa; }
ScanInterface A { Port SIa; Port SOa; Port Sela; }
```

Load the result with `set_context patterns -ijtag`, `read_icl` with
`-force`, `set_current_design Top`, and `set_system_mode analysis`.
Tessent reports ICL101 if the child interfaces list only their scan
inputs. With all three child ports listed but no sources on the child
scan outputs, it reports ICL104 for missing black-box `DefaultLoad`.
The wired control enters analysis with either one comma-separated
`AllowBroadcastOnScanInterface A,B,C` statement or three separate
statements. These checks cover loading and model elaboration.

### IEEE callback register comparison

The example in IEEE 1687-2014 §6.4.9 omits the range on `R1` while
using an eight-bit source. Section 6.3.10.2 defines a scalar identifier
as one bit. The native inventory rejects that mismatch. The maintained
fixture declares `R1[7:0]` and supplies the omitted connectivity as a
loopback. Run the [callback endpoint example](pattern-generation.md#read-a-modeled-callback-endpoint)
on the source model and on `debug/M3.icl`; either model also replays the
generated PDL. [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

In Tessent Shell 2026.2, start `patterns -ijtag` and run
`read_icl callback.icl -force`. With either `R1` or `R1[7:0]`, the load
reports that callback DataRegisters are unsupported. For the direct
endpoint control, copy the fixture to `direct.icl` and remove the two
`DataRegister` declarations. Keep the same inputs, output and instance.

```tcl
set_context patterns -ijtag
read_icl direct.icl -force
set_current_design M3
set_system_mode analysis
open_pattern_set direct_reads -no_initial_ireset
iPDLLevel 1
iWrite data 0xA5; iApply
iRead observed 0xA5; iApply
iWrite data 0x3C; iApply
iWrite {data[0]} 1; iApply
iRead observed 0x3D; iApply
close_pattern_set
write_patterns direct.pdl -pdl -pattern_sets direct_reads
```

Add `iPDLLevel 1` before the Tessent export and `iCall direct_reads`
after it. Inside the exported procedure, add `iNote [iGetReadData observed -hex]`
and `iNote [iGetStatus]` after each read apply. Both native builds replay
the export on the direct model and the callback fixture, in source and
flat form. They observe `0xa5` and `0x3d`, with zero miscompares. This
comparison checks the endpoint operations generated by the callbacks.
[Native regression](../../../tests/src/pattern/test_modeled_data_readback.py)

### Fixed data mux write callback comparison

Tessent 2026.2 rejected the archived callback-register fixture. The
Tessent IJTAG manual lists callback DataRegisters as unsupported by its
retargeter. IEEE 1687-2014 §6.4.9 defines the selectable data source and
callback procedures that provide the reference behavior here.
[Vendor run](#tessent-hierarchical-tap-and-board-replay) · [Tessent IJTAG limitations](https://studylib.net/doc/26226952/tshell-ijtag-user) · [IEEE 1687-2014](https://standards.ieee.org/ieee/1687/3931/)

Use the `Chains` example in the [user guide](pattern-generation.md#route-a-write-callback-through-a-fixed-data-mux).
Add `DataOutPort endpoint[3:0] { Source p; }`, and run it with
`--model_readback`. After the destination write, apply
`iRead endpoint 0bxxxx` and print `iGetReadData endpoint -bin` and
`iGetStatus` with separate `iNote` commands. Compare it with the same
program that queues `iWrite value 9` before `iWrite dest 9` in the same
apply. Each run invokes `store` once with `0b1001`, then reads that word
from the endpoint with status zero. Repeat on debug-flat ICL and on the
generated PDL. A qualified case produces the same expanded pattern.
[Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

For the scale check, widen the endpoint and callback register to 4, 128,
and 256 bits. Use an eight-bit literal selector set to 255, 255 zero-data
rows for codes 0 through 254, and the callback source in row 255. Repeat
the binary input word `1001` across the requested width. At 256 bits, the
4,473-byte model took 0.80–0.81 s with 170,904–173,776 KiB peak RSS for
automatic discovery in the dynamic and static builds. The automatic
pattern was byte-identical to the equivalent direct data route. Explicit
callback execution in a separate apply produced the same ordered
assignments and observed word.

### Wired data mux selector comparison

Use the `Leaf` and `child` variant of the user-guide example and add
`DataOutPort endpoint[3:0] { Source p; }` to `Chains`. Run the native
generator with `--model_readback`. It invokes `store` once with `0b1001`
for `iWrite child.dest 9; iApply`.
After that apply, run `iRead endpoint 0bxxxx; iApply` and print
`iGetReadData endpoint -bin` and `iGetStatus` using `iNote`. Both native
builds observe `0b1001` with zero miscompares. The expanded PDL matches
the control that explicitly queues `iWrite value 9` in the same apply.
[User-guide model](pattern-generation.md#route-a-write-callback-through-a-fixed-data-mux)

Tessent 2026.2 rejects the `WriteCallBack` declaration at `read_icl`.
For the ordinary comparison, delete the `value` declaration and change
`InputPort data = value;` to `InputPort data = p;`. In a second copy,
also change the mux selector to the equivalent literal `2'b11`.
Save the two copies as separate `model.icl` inputs. Use this `source.pdl`
for each.

```tcl
iPDLLevel 1
iProcsForModule Chains
iWrite child.dest 9
iApply
iRead endpoint 9
iApply
```

In a fresh Tessent Shell session for each input, run the following.

```tcl
set_context patterns -ijtag
read_icl model.icl -force
set_current_design Chains
set_system_mode analysis
open_pattern_set verify -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns result.pdl -pdl -pattern_sets verify
```

The two Tessent exports match byte for byte. Each drives `en=1` and
`p=0b1001`, then compares all four endpoint bits. To replay the exported
procedure in the native generator, add `iPDLLevel 1` before its declarations
and `iCall verify` after the procedure. After the call, use `iNote` with
the endpoint and status getters above. Both builds observe `0b1001` with
zero miscompares on source and flat ordinary ICL.

For a scale check, forward the mode, data and enable inputs through nested
copies of a wrapper with one child instance. Test 1, 16, and 64 nested
instances with 4, 32, and 128 data bits, respectively. Write a repeated
`1001` word through the selected row and compare against a control with
the same hierarchy and a literal selector. At 64 levels and 128 bits,
three runs of each native variant took 0.06–0.07 s at up to 79,128 KiB
peak RSS on x86-64 Linux with GCC 16.2.1 at `-O2`, measured with
`/usr/bin/time -f '%e %M'`. Wired and literal generated PDL match.
[Regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

### Forwarded child selector test

IEEE 1687-2014 §6.4.6.7 describes how a `DataOutPort` connects its source
and requires an active enable when one is declared. Section 6.4.12 defines
the selector and row codes of a data mux. The regression wires `2'b10` to
`mode[0:1]`, forwards it through two ungated outputs, and concatenates the
inverted bit 1 with bit 0. The reference selector is therefore `2'b11`.
[IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-) · [User-guide model](pattern-generation.md#forward-a-fixed-selector-through-child-data-outputs)

Apply `iWrite dest 9` with `--model_readback`. The output route and the
`SelectedBy 2'b11` control both invoke `store` once with `0b1001`, then
observe `0b1001` with zero miscompares after `iRead endpoint 9; iApply`.
The generated PDL matches across source and flat ICL and replays unchanged.
During `--only_release_local_reset` rewriting the `store` definition is preserved.
The negative controls disable an output and drive the selector from a
runtime input. Neither route invokes the callback for that write, and the
failed native requests preserve the previous outputs.
[Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

For scale, forward the two-bit input through 1, 16, and 64 child outputs
with 4, 32, and 128 callback data bits, respectively. Write a repeated
`1001` word and compare the generated PDL with the preceding build using
the literal selector on the same hierarchy. At 64 levels and 128 data bits,
both controls produce identical PDL. Three runs per build took 0.29–0.34 s
at up to 138,832 KiB for the forwarded selector. The literal control took
0.27–0.31 s at up to 141,052 KiB. Measurements used `/usr/bin/time -f '%e %M'`
with GCC 16.2.1 at `-O2` on x86-64 Linux.

### Partially decoded data mux selector comparison

Use the top-level `DataMux` example with selector `1'b1,choose` and
rows `0x` and `1x`. Add `DataOutPort endpoint[3:0] { Source p; }`
to the source. In the native generator with `--model_readback`, apply
`iWrite dest 9`, then apply `iRead endpoint 9` and print the actual
endpoint and compare status with `iGetReadData endpoint -bin` and
`iGetStatus`. Run with `choose` unset, set to zero, and set to one.
Each run invokes the callback once and observes `0b1001` with zero
miscompares. The regression also changes `choose` during the callback.
[User-guide model](pattern-generation.md#route-a-write-callback-through-a-partially-decoded-mux)

The Tessent 2026.2 callback run stops at `read_icl`. For its ordinary
control, remove the `value` declaration and substitute `p` in row
`1x`. For the literal control, also substitute `2'b10` for
`1'b1,choose`. Reuse the wired comparison's `source.pdl` and Tessent
setup and export commands. Change `iWrite child.dest 9` in `source.pdl`
to `iWrite dest 9`. Both exports drive `en` and `p`, leave `choose`
free and compare all four endpoint bits at `0b1001`. Their PDL is
byte-identical. For native replay, add `iPDLLevel 1` before the exported procedure and
`iCall verify` after it. Both native builds observe the same endpoint
word and zero miscompares on the source and flat ordinary models.
[Tessent setup and export](#wired-data-mux-selector-comparison)

For the scale control, select with a leading literal one and seven
variable bits. Give codes 0 through 127 constant-zero rows and give
`1xxxxxxx` a 128-bit callback source. Write the repeated binary word
`1001` through `dest`. With GCC 16.2.1 on x86-64 Linux, three runs
per build took 0.09–0.10 s at up to 82,340 KiB RSS by
`/usr/bin/time -f '%e %M'`. The generated PDL matched the preceding
build on the same model with literal selector `8'b10000000`.
[Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

### Fixed logic selector comparison

Use [the fixed logic selector example](pattern-generation.md#decode-a-fixed-callback-selector-with-logicsignal)
with the documented `Chains` callback and an endpoint that exposes `p`.
IEEE 1687-2014 §6.4.10 defines the Boolean selector, §6.4.12 defines the
data mux, and §6.4.9 defines the callback data argument. Tessent rejects
the callback declaration in the [existing callback comparison](#fixed-data-mux-write-callback-comparison).

Run `iWrite dest 9; iApply` with `--model_readback`, then apply `iRead endpoint 9`
and check `iGetReadData endpoint -bin` and `iGetStatus`. The callback runs
once with `0b1001`, and the endpoint returns that value with status zero.
Replace `decode.mode` with literal `1'b1` as a control. The regression also
checks a direct identity, both input values through inversion on an ascending
bus, and a wildcard comparison with one tied cared bit and live uncared bits.
It compares source, flat ICL and generated PDL. Live inputs, gated outputs
and unresolved multi-input expressions serve as negative controls.
[IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-) · [Regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

Use the two-input `StrapDecode` variation from the guide to compare a tied AND
against the same literal selector. An independent truth table gives one for
`2'b11` and zero when either cared input is zero. The regression compares those
mux row outcomes, also exercising a constant expression, an OR, a comparison
with two cared bits, and nested decisions that share a dependency. It preserves
the callback arguments and modeled endpoint observations through source, flat,
and generated replay.

For a partially known selector, compare a tied zero AND and a tied one OR
against literal zero and one, respectively, with the other operand supplied
by a top-level input. Also compare an equality whose tied cared bit
mismatches, while another cared bit remains live, against a literal zero.
Have the callback drive the live input before it returns. Check the same
invocation, endpoint value and status and compare expanded PDL across source,
flat and generated replay. A tied one AND or an equality with a matching tied
bit and an unresolved cared bit retains its dependency and serves as a
negative control.

For a scale check, take the automatic workload from the
[downstream callback benchmark](../../../tests/src/pattern/benchmark_downstream_write_callbacks.py).
Feed each destination through a two-row mux of the destination's width.
Use a zero row and a callback row, with either a literal one selector or the
same shared tied-input inversion from the example. Time each of the four-apply
programs three times.

```sh
/usr/bin/time -f '%e %M' build/icl-pattern-generation --icl source.icl \
  --pdl source.pdl --top_module Chains --output result.pdl --debug
```

The matched outputs were byte-identical on x86-64 Linux/WSL2 with GCC 16.2.1
at `-O2`. Measure wall time around the subprocess with Python's
`time.monotonic()` and use GNU time for peak RSS. Report the median wall time
and the maximum peak RSS of three runs.

| Destinations × bits | Logic ICL bytes | Input PDL bytes | Literal wall time / RSS | Logic wall time / RSS |
| --- | ---: | ---: | ---: | ---: |
| 16 × 4 | 3,379 | 1,152 | 0.115 s / 75,684 KiB | 0.116 s / 75,848 KiB |
| 128 × 4 | 26,031 | 7,092 | 2.021 s / 82,184 KiB | 2.335 s / 82,284 KiB |
| 1 × 256 | 669 | 404 | 0.053 s / 75,368 KiB | 0.052 s / 75,232 KiB |

On the same host, the base executable at `a2b1261` ran the 128-destination
literal control in 1.964 s at 82,144 KiB RSS.

#### Shared multi-input logic

Start with `fixture(destinations, "automatic")` from the downstream callback
benchmark above. Add a shared child decoder with a two-bit input and a
top-level `DataInPort choose`. For the tied model, tie both decoder inputs
high and form the first gate with AND. Form the second gate by ORing the
first gate with the second input. Each subsequent gate ANDs the two preceding
gates. Connect the final gate to an ungated child data output. Route each
destination's write data through a two-row mux that selects either zero or
the original callback source. To exercise a deeper cone, start with
`fixture(1, "automatic", width=256)` and use 256 gates.

For a partially known selector, connect the second input to `choose` and
change the first gate to OR. Keep the first input tied high. For the literal
control, keep that decoder and all of its wiring and use `SelectedBy 1'b1`
on every destination mux. For a live selector, keep the first gate as AND,
connect the second input to `choose`, and route both mux rows to the
original callback source.

Run each workload with the timing command above and use `physical_counts`
from the benchmark to verify callback arguments, order and physical frames.
Compare emitted PDL byte for byte across both builds and all controls at each
destination count. The 24-gate workloads below matched across all runs.
Measurements use GCC 16.2.1 at `-O2` on x86-64 Linux/WSL2. Wall times
are medians of three runs per build and RSS is the highest peak across
those runs.

| Destinations × bits | Selector | ICL bytes | Input PDL bytes | `1bd93fa` wall time / RSS | `a9040e4` wall time / RSS |
| --- | --- | ---: | ---: | ---: | ---: |
| 16 × 4 | Literal | 4,282 | 1,152 | 0.112 s / 78,320 KiB | 0.126 s / 78,772 KiB |
| 16 × 4 | Partially known | 4,394 | 1,152 | 0.223 s / 78,240 KiB | 0.164 s / 78,620 KiB |
| 16 × 4 | Live logic | 4,320 | 1,152 | 0.443 s / 78,560 KiB | 0.458 s / 78,968 KiB |
| 16 × 4 | Tied logic | 4,387 | 1,152 | 0.157 s / 78,300 KiB | 0.164 s / 78,640 KiB |
| 128 × 4 | Literal | 26,374 | 7,092 | 1.877 s / 85,100 KiB | 1.873 s / 85,572 KiB |
| 128 × 4 | Partially known | 27,270 | 7,092 | 9.108 s / 85,144 KiB | 4.732 s / 85,544 KiB |
| 128 × 4 | Tied logic | 27,263 | 7,092 | 4.399 s / 84,908 KiB | 4.368 s / 85,548 KiB |

### Multiple codes in a data mux row

Run the user-guide `Chains` example with the two-bit `choose` input and
the row `3'b10x | 3'b1x0 | 3'b111`. Add
`DataOutPort endpoint[3:0] { Source p; }` in `Chains`. Apply `iWrite dest 9`
with `--model_readback`, then apply `iRead endpoint 9` and print the
endpoint and compare status. The native callback runs once and the
endpoint reads `0b1001` with zero miscompares. Source, flat ICL, and
generated PDL agree. The regression also drives `choose` during the
callback and exercises a missing code and a competing row.
[User-guide model](pattern-generation.md#route-a-write-callback-through-a-partially-decoded-mux) · [Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

Tessent 2026.2 rejects the callback declaration at `read_icl`. For
its ordinary control, remove the `value` declaration and use `p`
as the data source on the multiple-code row. Make a second ordinary
control with that row's codes replaced by `3'b1xx`. Reuse the
partially decoded comparison's `source.pdl` and Shell export flow.
Tessent drives `choose[1]=0` in the multiple-code export and leaves
`choose` free in the wildcard export. Both exports drive `en=1`
and `p=0b1001` and compare the four endpoint bits at `0b1001`.
Replay the two procedures by the same native method on source and
flat ICL. Both builds observe `0b1001` with zero miscompares.
[Setup and replay](#partially-decoded-data-mux-selector-comparison)

For a scale comparison, use seven variable bits below the fixed
leading one. Put codes 128 through 255 on one row selecting a 128-bit
callback source, and put the code `8'b0xxxxxxx` on a zero-data row.
Compare the generated PDL with the preceding build on the equivalent
`8'b1xxxxxxx` row. The output bytes match. With GCC 16.2.1 on
x86-64 Linux, three runs of the multiple-code model per build took
0.09–0.11 s at up to 81,740 KiB RSS by `/usr/bin/time -f '%e %M'`.

### Data mux rows with identical sources

IEEE 1687-2014 §6.4.12(c) gives earlier rows priority and allows wildcard
bits in opcodes. When the matching rows drive the same ordered source
bits, the result is independent of which row matches first. A selector
value with no matching opcode leaves the mux output undefined.
[IEEE 1687-2014, pp. 125–126](https://studylib.net/doc/27293768/1687-2014-1-)

Use the `Chains` example with rows `10x`, `1x0`, and `111` driving `value`
and row `0xx` driving zero. Add `DataOutPort endpoint[3:0] { Source p; }`.
With `--model_readback`, `iWrite dest 9; iApply` invokes `store` once with
`0b1001`. The subsequent `iRead endpoint 9; iApply` observes `0b1001` with
zero miscompares. The regression changes `choose` during the callback and
checks a missing row, inverted bits and reversed bit order. Source, flat ICL,
and generated PDL agree. With `--only_release_local_reset`, the rewritten program preserves
the `store` definition and generates the same output.
[User-guide model](pattern-generation.md#route-through-several-rows-with-the-same-source) · [Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

Tessent 2026.2 rejects `WriteCallBack` during `read_icl`. For the ordinary
control, remove the `value` register and use `p` on its three rows. Make
a second control with the three rows replaced by `3'b1xx: p;`. Reuse the
partially decoded selector setup, export and native replay steps. Tessent assigns
`choose=0b11` with the separate rows and leaves it free with the wildcard
row. Both exports drive `en=1` and `p=0b1001` and compare all four endpoint
bits at `0b1001`. Both native builds replay both exports on source and flat
ICL with endpoint `0b1001` and zero miscompares.
[Setup and replay](#partially-decoded-data-mux-selector-comparison)

For a scale comparison, set `SelectedBy` to `1'b1, choose` with 2, 4, or
7 bits in `choose` and 4, 32, or 128 data bits, respectively. Give each
reachable value a row driving `value` and include one unreachable
zero-data row. For the wildcard control, replace the reachable rows with
one row matching the leading one and any value of `choose`. Write the
repeated binary word `1001` through `dest` and read the endpoint. Use this
PDL for the four-bit model and widen both binary literals for the other
models.

```tcl
iPDLLevel 1
iProcsForModule Chains
set ::calls 0
iProc store {data reg} {
 incr ::calls; iNote "$reg=$data"; iWrite en 0; iWrite p $data
}
iReset
iWrite dest 0b1001
iApply
if {$::calls != 1} {error callback_count}
iRead endpoint 0b1001
iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
```

Run each tool in a separate directory with the same input files.

```sh
/usr/bin/time -f '%e %M' /path/to/icl-pattern-generation \
  --icl source.icl --pdl source.pdl --top_module Chains \
  --output result.pdl --model_readback --debug
```

Compare the resulting PDL byte for byte and check the callback argument,
endpoint value, and miscompare count. Repeat with `debug/Chains.icl` as
the ICL input and `result.pdl` as the PDL input, using a separate output
file. For the instruction count, run the same tool command under
`valgrind --tool=callgrind --separate-callers=2`.

The dynamic builds used GCC 16.2.1 at `-O2` on x86-64 Linux/WSL2. Wall times
are medians of three alternating runs per build, and RSS is the maximum
peak measured with `/usr/bin/time`. The PDL and endpoint checks matched
at every size. At 16 rows and 32 bits, Callgrind counted 438,474,832
instructions with `1a5b721` and 200,001,890 with the elaboration proof.

| Reachable values × data bits | Decode | ICL bytes | Input PDL bytes | `1a5b721` wall time / RSS | Elaboration proof wall time / RSS |
| --- | --- | ---: | ---: | ---: | ---: |
| 4 × 4 | Wildcard | 340 | 309 | 0.068 s / 126,448 KiB | 0.067 s / 126,192 KiB |
| 4 × 4 | Explicit | 391 | 309 | 0.071 s / 126,708 KiB | 0.067 s / 125,944 KiB |
| 16 × 32 | Wildcard | 350 | 365 | 0.076 s / 127,332 KiB | 0.076 s / 126,968 KiB |
| 16 × 32 | Explicit | 635 | 365 | 0.102 s / 128,820 KiB | 0.079 s / 127,076 KiB |
| 128 × 128 | Wildcard | 362 | 557 | 0.140 s / 132,916 KiB | 0.136 s / 132,220 KiB |
| 128 × 128 | Explicit | 3,156 | 557 | 1.037 s / 171,164 KiB | 0.144 s / 133,360 KiB |

#### Complete binary rows

Use the 24-gate live control from [Shared multi-input logic](#shared-multi-input-logic),
with both binary rows routing the original callback source. For the matching
literal control, keep the decoder and both rows and change only `SelectedBy`
to `1'b1`. Use the partially known OR decoder with a zero row and a callback
row as the different-source control. Compare PDL bytes and use
`physical_counts` to verify callback counts, arguments and physical frames.

The dynamic builds used GCC 16.2.1 at `-O2` on x86-64 Linux/WSL2.
Wall times are medians of three runs per build, and RSS is the maximum
peak. All PDL and physical-frame comparisons matched. At 16 destinations,
Callgrind counted 1,716,192,401 instructions in the base live run and
746,968,177 with unused selector evaluation skipped.

| Destinations × bits | Control | ICL bytes | Input PDL bytes | `4bfcb04` wall time / RSS | Selector skipped wall time / RSS |
| --- | --- | ---: | ---: | ---: | ---: |
| 16 × 4 | Literal selector | 4,208 | 1,152 | 0.120 s / 78,712 KiB | 0.106 s / 76,776 KiB |
| 16 × 4 | Live selector | 4,320 | 1,152 | 0.205 s / 78,712 KiB | 0.122 s / 76,776 KiB |
| 16 × 4 | Different sources | 4,394 | 1,152 | 0.171 s / 78,768 KiB | 0.176 s / 76,776 KiB |
| 128 × 4 | Literal selector | 25,880 | 7,092 | 1.883 s / 85,528 KiB | 1.815 s / 83,580 KiB |
| 128 × 4 | Live selector | 26,776 | 7,092 | 7.090 s / 85,496 KiB | 2.311 s / 83,624 KiB |
| 128 × 4 | Different sources | 27,270 | 7,092 | 5.231 s / 85,624 KiB | 5.135 s / 83,628 KiB |

### Data mux slices with shared callback bits

Use the shared-bit `Chains` example and add
`DataOutPort endpoint[3:0] { Source p; }`. Apply `iWrite p 1` first, then
apply `iWrite dest[3:2] 2` with `--model_readback`. The callback is invoked
once with `0b10xx`. Apply `iRead endpoint 0b10xx` and use the actual-value
and status getters. Both builds observe `0b1001` with zero miscompares.
Source, flat ICL, and generated PDL replay agree. `--only_release_local_reset` retains
the `store` definition and produces equivalent replay. IEEE 1687-2014
§6.4.12 defines the ordered wildcard decode, and §7.9.11 describes
write slices and retaining the controlling state for X bits.
[User-guide model](pattern-generation.md#route-a-slice-through-shared-callback-bits) · [Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py) · [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

Tessent 2026.2 rejects `WriteCallBack` at `read_icl`. For the ordinary
controls, remove `value` and replace `value[3:2]` with `p[3:2]` on the
three rows. Use the earlier Tessent setup, export, and replay commands.
In `source.pdl`, apply `iWrite dest[3:2] 2`, then apply
`iRead endpoint 0b10xx`. Repeat with `iWrite dest 0b10xx` and compare the
exports. They match byte for byte. Tessent drives `choose=0b11`, writes
the upper two bits of `p`, and compares the upper two bits of `endpoint`.
It exports uncared reads of the lower bits. In a third control, replace
the three rows with `3'b1xx: p[3:2], 2'b00;`. Tessent leaves `choose` free
and preserves the endpoint compare mask. Native replay of each Tessent
export observes `0b1000` with zero miscompares on source and flat ICL.
[Tessent setup and replay](#partially-decoded-data-mux-selector-comparison)

For a scale comparison, select with a fixed high one and 2, 4, 5, or 6
variable bits. Use 4, 32, 64, or 128 data bits, respectively. Give each
reachable binary code its own row. Drive the upper half of every row from
the same callback slice and alternate an all-zero and all-one lower half.
Use the upper half as `dest`'s ICL `WriteDataSource`, write a repeated
`10` word, and read the endpoint with `--model_readback`. The generated
PDL matches the preceding build with a single wildcard row. At 64 reachable
rows and 128 data bits, three runs per build took 1.69–1.80 s at up to
218,640 KiB. The wildcard control took 0.19–0.24 s at up to 130,388 KiB.
Measurements used `/usr/bin/time -f '%e %M'` on x86-64 Linux with GCC
16.2.1 at `-O2`. A 128-row probe reached the native primary-input solver
limit. [Model and operation](pattern-generation.md#route-a-slice-through-shared-callback-bits)

### Masked downstream writes with a callback

Run the preceding `Chains` slice example twice. Use `iWrite dest[3:2] 2`
for the control and `iWrite dest 0b10xx` for the masked run. Initialize
`p` to `1` and apply before either write. Run `iRead endpoint 0b10xx` after
the callback apply and print the actual endpoint and compare status. Both
native runs invoke `store` once with `0b10xx` and observe `0b1001` with
zero miscompares. The generated PDL matches. Replaying the masked program
with `--only_release_local_reset` preserves the `store` definition and produces the
same pattern on source and flat ICL.
[User-guide operation](pattern-generation.md#mask-a-write-to-shared-callback-bits) · [Maintained regression](../../../tests/src/pattern/test_downstream_write_callbacks.py)

Repeat the preceding Tessent comparison with the same ordinary model and
the two write forms. Tessent 2026.2 rejects `WriteCallBack` during `read_icl`.
Its ordinary exports match byte for byte. They write `en`, select `choose=0b11`,
drive the upper bits of `p` and compare only the upper bits of `endpoint`.
Replay both exports on source and flat ICL with the native `verify` call
and endpoint getters. Each observes `0b1000` with zero miscompares.
[Tessent setup and replay](#data-mux-slices-with-shared-callback-bits)

For a scale comparison, use the preceding section's mixed-source table
with 5 variable selector bits, 128 data bits and a full-width destination.
Compare the masked upper-half write against the preceding build's explicit
upper-half slice using the same model and initial `iWrite p 1`. Read the
endpoint with only the upper half cared. At 32 reachable rows, three runs
per build generated identical PDL. The mask took 0.77–1.09 s and up to
135,956 KiB. The slice took 0.88–1.13 s and up to 140,464 KiB. Use
`/usr/bin/time -f '%e %M'` with the generator's `--model_readback` and
`--debug` options. The measurements used GCC 16.2.1 at `-O2` on x86-64
Linux. One 64-row probe reached the existing solver limit in the initial
primary-input write.

### Shared tester TDI comparison

IEEE 1149.1-2001 §4.7 permits board-level TAP interconnections. Figure
4-2 illustrates shared TDI with coordinated TMS. The qualified
fixture here uses separate TCK, TMS and TDO. Tessent 2026.2 IJTAG
exported both the shared-input board and the separate-input control.
[IEEE 1149.1, pp. 13–14](https://ftp.libre-soc.org/JTAG_IEEE-Std-1149.1-2001.pdf#page=22) · [Tessent board comparisons](#tessent-hierarchical-tap-and-board-replay)

The Tessent Scan and ATPG manual describes separate scan groups for
independently loaded chains that share a scan-input pin. That comparison
concerns ATPG scan groups. Use the IJTAG procedure below for this board.
[Tessent Scan and ATPG User’s Manual, v2014.2, pp. 74–75](https://picture.iczhiku.com/resource/eetop/WhIDETqzGQSEJbVV.pdf#page=74)

The [logical board tests](../../../tests/src/pattern/test_raw_board_tap.py)
exercise instruction setup and parked clocks on the shared input.
Separate writes can load 9 and 6. For a joint write on the noninverted
fixture, check the [six shift slots](pattern-generation.md#share-one-tdi-across-independent-taps).
CKA takes slots 1, 2, 4 and 5. CKB takes 2, 3, 5 and 6. Both clocks
pulse at capture and update. The Tessent procedure
below uses named raw scans and provides no comparison of automatic
logical scheduling.

The [local scheduling tests](../../../tests/src/pattern/test_multiple_tap_scheduling.py)
also compare ordinary writes of 9 with an explicit common update.
With four-bit instructions and data, two of three owners use 31 STIL
vectors instead of 40. Three of four use 41 instead of 59. In both
cases TCK1 pulses once for reset release. Recheck the complete output
with flattened ICL and regenerated PDL. These counts include setup
and reset on the local models.

For unequal registers, compare the last shifts at each input and
the first samples at each output. On the four-bit and two-bit
fixture, enumerate all 16 four-shift sequences. Only `1011` loads
13 and 3. None loads 13 and 1. Check the same sequence with the
short register first and a third TAP parked. With two four-bit
registers, invert just the second input and verify that `1001`
loads 9 and 6. Repeat with only the output inverted and check that
the coincident input conflict remains. With separate clocks check the
actual pulsed subsequence for each load, including 13 and 1.

For the six-bit lane, enumerate the 64 possible input streams. With
four data bits next to TDO and two prefix bits next to TDI, only
`100101` loads data 9 and prefix 2. Repeat with an idle third TAP.
Changing one active prefix to 1 requires a different input stream.
Check TDI `1001010` with pulse masks `1111110` and `1111011`.
The two registers at the TDI ends receive `01` and `10` in time order.

For the two-controller selector cases, compare each local stream
with the TDI bits on its own rising edges. A 1 in a clock mask means
a pulse. Count slots from the first shift after capture.

| Joint write | Shared TDI | TCK0 mask | TCK1 mask |
| --- | --- | --- | --- |
| Gate `01`, data 5, peer 5 | `101010` | `111111` | `111000` |
| Selector `101`, data 5, peer 6 | `1010101` | `1111111` | `0110100` |
| Hold 11, close gate, peer 0 | `110100` | `111111` | `001011` |
| Hold 11, close gate, seven-bit peer 20 | `01010100` | `01011111` | `10111111` |

In the last row TCK0 receives `110100` and TCK1 receives `0010100`.
Seed the held register by writing 11 while closing the gate to
`10`, then change the gate to `00` with the peer write. Verify that
the reservation spans the joint apply in regenerated PDL.

Repeat the peer-zero case with only bits `[3:1]` reserved before the
write of 11. The same six slots preserve `1011`. Check that the
generated `iTake` and `iRelease` both name `c0.value[3:1]`.

For an independent ordering check, pair adjacent TAPs so each reads
its partner. Start with zero storage and alternate pairs loading 9
and 6. First load instruction 3 on every TAP. Next update all pairs
loading 9, then all pairs loading 6. Both members of every pair must
capture zero. Compare the ordinary apply with this explicit order.
The [local cycle tests](../../../tests/src/pattern/test_multiple_tap_scheduling.py)
check three frames and 30 vectors including reset through 32 TAPs.
Repeat with `iApply -together`. One common instruction scan and one
six-slot data scan use 23 vectors. Check four shift pulses per owner.

Copy `board_distinct/board.icl` from the
[hierarchical TAP fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Remove `ScanInPort DINB;` and change the two remaining `DINB` references
to `DINA`. Load both `complete.icl` files and their matching BSDL
files. In the `TapCell` definition loaded last, add `CaptureSource value;`
to the four-bit `value` register. Use the same capture definition on the
separate-input control.

```tcl
iPDLLevel 1
iReset
iScan -ir IFB 4 -si 3 -so 1; iApply
iScan IFB 4 -si 10 -so 0; iApply
iScan -ir IFA 4 -si 15 -so 1; iApply
iScan IFA 1 -si 1 -so 0; iApply
iScan IFB 4 -si 10 -so 10; iApply
```

Save this PDL as `source.pdl`. Follow the [serial TAP export procedure](#serial-tap-cascade-stil-comparison)
with the edited `board.icl` in place of `board_midpoint/board.icl` in
both commands. Keep the order of the two chip files. Use the native
timing override below. Wrap the exported `test` procedure with
`iPDLLevel 1` and `iCall test`, then repeat the native generation with
both builds and both hierarchical and flat ICL. To test the other
direction, use the native PDL as `source.pdl` in a fresh Tessent run.

Generate with `--physical_pdl --debug --stil pattern.stil` and
`--stil_timing 100 25 75 20 --stil_clock_timing CKB 200 50 150 40`.
Replay with the debug-flat ICL and the generated PDL. In the separate-input
control, read TDI from `DINA` when `DOUTA` is compared and from `DINB`
when `DOUTB` is compared. In the shared topology use `DINA` for both.
Compare the ordered TDI, return pin and cared bit with the selected TCK
and timeplate. The final four-bit compare checks that TAP B retains
`0b1010` throughout the intervening TAP A scans.

The native runs reproduced their PDL and STIL byte for byte. Re-export
in Tessent preserved its signal groups, timing, vectors and procedure.
Decode `_pi_` and `_po_` in pin order, carrying omitted groups forward.
Tessent used 44 vectors with both clocks pulsed at 100 ns and a 24 ns
strobe. Native STIL used 46 vectors and clocked only the targeted TAP
during each scan. With separate TMS pins, replay of both schedules
preserved B's instruction and passed all 17 comparisons for either TDI
wiring.

Use the 1149.1 TAP transition table to check the native vectors. At each
strobe, read the selected shift register's least significant bit before
its TCK rising edge. Both TAPs finished idle and TAP B retained `0xA`.
Changing a cared bit or pulsing the peer clock failed the replay. The
shared-input PDL and STIL matched byte for byte in source, flat and
generated replay. For a scale check, repeat the sequence from `iReset`
onward 128 or 512 times. At 512 repetitions, 2,560 scans produced 1,449,930 STIL
bytes in 5.12–5.46 s with 100,404–100,412 KiB peak RSS. Measure with
`/usr/bin/time -f '%e %M'` on the source and debug-flat runs.

For a negative control, connect the reset of TAP B's instrument through
a mux selected by TAP A's instruction. The scheduler must reject the
cross-controller reset and retain any prior PDL and STIL files.
[Maintained board test](../../../tests/src/pattern/test_raw_board_tap.py)

For a native logical comparison, use the
[multiple-TAP fixture](../../../tests/src/pattern/test_multiple_tap_scheduling.py).
Give the two owners instruction choices 3 or 4 and 5 or 4.
Both should load 4 with TDI `0010` in shift order. Replace the second
pair with 5 or 6. Expect `1100` on the first clock and `1010` on the
second, followed by one common DR update. For the three-owner example
check every clock pulse after reset release. Only TCK0 and TCK2 should
pulse during the final `1001`. These cases use native replay and have
no independent vendor comparison.

### Shared tester TMS comparison

IEEE 1149.1-2001 §4.3.1 defines TMS sampling on the rising edge of each TAP's
TCK. The Tessent Shell manual documents common TMS and TCK on a serial chain.
For this board with separate clocks and returns, verify the held instruction
of each TAP in addition to comparing the exported scan commands.
[IEEE 1149.1, p. 11](https://ftp.libre-soc.org/JTAG_IEEE-Std-1149.1-2001.pdf#page=19) · [Tessent Shell User's Manual, v2021.3, p. 511](https://www.lirmm.fr/~virazel/COURS/M2%20-%20HAE926E/Labs/tshell_user.pdf#page=511)

Use the five-scan PDL and 100 ns/200 ns timing from the shared-TDI comparison.
In `board_distinct/board.icl`, remove `TMSPort MSB;` and use `MSA` in the
instance connection for TAP B's TMS and in interface `IFB`. Keep the original
TDI wiring for one run and join the TDI pins for another. In the reference
with separate mode pins, take TMS from `MSA` during CKA pulses and from `MSB`
during CKB pulses. In the common-mode board, use `MSA` for both. Check both
mode and data against the selected clock edge, then sample the cared return
before the shift. Repeat with debug-flat ICL and the generated PDL.

Use the [shared TDI procedure](#shared-tester-tdi-comparison) in both
directions. On both shared-TMS layouts Tessent 2026.2 preserved the five
PDL scans, and its STIL agreed on the targeted TDI, TMS and expected
TDO bits at all 17 cared cycles. **The final read addresses the wrong
register in the vendor STIL.** Its 44 vectors pulse both clocks. Follow
both TAP state machines on every rising edge, including the pulses during
TAP A's instruction scan. At zero-based vector 28, B also enters Update-IR.
With separate TDI pins B loads `0000` (EXTEST). With shared TDI it loads
`1111` (BYPASS). Both select a one-bit path in `ProbeB.bsdl`. Neither
preserves the `0011` instruction required by the final four-bit read.
Re-exporting the native PDL in Tessent produced the same clocking.

Native pin replay on both common-TMS layouts matched all 46 vectors
and all 17 cared TDO samples. Both controllers finished idle with `0xA`
still in TAP B. Source, flat and generated replay produced identical PDL and
STIL for each wiring. With both pins shared, 2,560 scans produced 1,426,358
STIL bytes in 4.40–5.13 s with 100,488–100,840 KiB peak RSS across the dynamic
source and static flat runs.
[Maintained board test](../../../tests/src/pattern/test_raw_board_tap.py)

### Serial TAP cascade STIL comparison

Use `singleA/complete.icl`, `singleB/complete.icl` and
`board_midpoint/board.icl` from the
[hierarchical TAP fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Save the following as `source.pdl`. `DOUTA` exposes the midpoint and
`DOUTB` exposes the complete cascade.

```tcl
iPDLLevel 1
iReset
iScan -ir IFB 8 -si 0xf2 -so 0x11; iApply
iScan IFA 1 -si 1 -so 0; iApply
iScan IFB 33 -si 0 -so 0x10000003; iApply
iScan -ir IFB 8 -si 0x2f -so 0x11; iApply
iScan IFA 32 -si 0 -so 0x10000003; iApply
iScan IFB 33 -si 0 -so 0x20000006; iApply
```

From the fixture directory, run the following Tessent Shell commands with
`source.pdl` in that directory.

```tcl
set_context patterns -ijtag
read_icl singleA/complete.icl -force
read_icl singleB/complete.icl -force
read_icl board_midpoint/board.icl -force
set_current_design Board
set_system_mode analysis
open_pattern_set test -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets test
write_patterns tessent.stil -stil -pattern_sets test
```

```sh
icl-pattern-generation --icl singleA/complete.icl singleB/complete.icl \
  board_midpoint/board.icl --top_module Board \
  --bsdl ProbeA ProbeA.bsdl --bsdl ProbeB ProbeB.bsdl \
  --pdl source.pdl --physical_pdl --output native.pdl \
  --stil native.stil --stil_timing 100 25 75 20 --debug
```

Decode the STIL signal groups by pin name and compare the ordered triples
of driven `DINA`, selected return and expected bit on cared cycles. Use
the waveform tables to check the `CKA` and `CKB` pulse and compare offsets.
Add `iPDLLevel 1` before the exported Tessent procedure and `iCall test`
after it. Run that program on the original ICL and the debug `Board.icl`
with both generator builds. The four runs must reproduce native PDL and
STIL from `source.pdl` byte for byte.

Tessent Shell 2026.2 and native export agreed on all 115 cared cycles on
2026-12-09. Native clocks only `CKA` on the `DOUTA` scans and clocks
both TAPs on the `DOUTB` scans. Tessent clocks both in this fixture. The
files use 149 and 148 vectors respectively. Both use a 100 ns period
and 25 ns and 75 ns TCK edges. The native and Tessent strobes are 20 ns
and 24 ns respectively. Removing the two `IFA` applies also reproduced
all 82 cared cycles from the earlier Tessent export.

For a scale check, keep the `iPDLLevel` header and repeat everything
from `iReset` onward 128 or 1,024 times. Run the native command with
`/usr/bin/time -f '%e %M'`, then repeat with the static build and flat
ICL. The 768-scan program produced 1,145,021 STIL bytes in 1.90–2.06 s
with 93,740–94,388 KiB peak RSS. The 6,144-scan program produced
9,155,261 STIL bytes in 16.05–30.20 s with 126,848–136,560 KiB peak RSS
while the regression ran on the same Linux host. The four runs at each size
produced byte-identical PDL and STIL.

### Serial TAP cascade with skewed clocks

Use the [midpoint fixture and six scans](#serial-tap-cascade-stil-comparison).
Add `--stil_clock_timing CKB 100 35 80 20` to the native command to give
CKA 25/75 ns edges and CKB 35/80 ns edges. Keep the reset timeplate and
the 20 ns TDO strobe. This samples each downstream TDI before the upstream
TDO can change at its falling edge. [IEEE 1149.1-2001, §§4.4–4.5](https://ftp.libre-soc.org/JTAG_IEEE-Std-1149.1-2001.pdf#page=20)

Save the following test procedure file as `skew.proc` beside `source.pdl`.

```text
set time scale 1 ns;
timeplate skew =
  force_pi 0;
  measure_po 20;
  pulse_clock 25 50;
  pulse "CKA" 25 50;
  pulse "CKB" 35 45;
  period 100;
end;
```

Use the same Tessent ICL setup through `set_system_mode analysis`. Load
the timeplate and export the timed pattern.

```tcl
read_procfile skew.proc
open_pattern_set skew -no_initial_ireset -timeplate skew
dofile source.pdl
close_pattern_set
write_patterns skew.stil -stil -pattern_sets skew
write_patterns skew.pdl -pdl -pattern_sets skew
```

Tessent Shell 2026.2 applied both clock waveforms. The native and Tessent
files declared the same 115 cared TDI, TDO pin and expected-bit triples.
On the separate-TMS fixture, chronological pin replay caught a Tessent
control discrepancy. Tessent held MSA low through the first `IFB` IR
entry, so A was still idle when B shifted its first bit. This also occurs
with the Tessent default timing. The Tessent-exported PDL replayed in both
native builds against both hierarchical and flattened ICL, producing the
same native PDL and STIL as the source program.

As a control, remove `TMSPort MSB;` from `board_midpoint/board.icl` and
connect both the B instance's TMS input and the IFB interface's TMS to
MSA. Repeat both exports. Decode the waveform tables, follow each TAP's
TMS-selected state and sample the upstream TDO at each downstream TCK
rise. Replay checks all 115 cared samples and the final instructions
(A IDCODE, B BYPASS) for both files with shared TMS. Tessent pulses both
TCKs throughout. Native parks CKB on the midpoint scans and uses the
default timing on reset. The files occupy 148 and 149 tester cycles,
respectively. Native represents those cycles as 647 STIL vectors.
[Tessent per-pin timeplates](https://www.lirmm.fr/~virazel/COURS/M2%20-%20HAE926E/Labs/tshell_user.pdf#page=550) · [Tessent `read_procfile`](https://www.lirmm.fr/~virazel/COURS/M2%20-%20HAE926E/Labs/tshell_ref.pdf#page=1453)

For a scale check, repeat the six-scan program from `iReset` onward 128
times as above. On the same Linux host, `/usr/bin/time -f '%e %M'`
reported 2.09–2.19 s and 93,508–93,768 KiB with aligned timing, and
3.30–4.40 s and 97,572–102,124 KiB with skew. The 768-scan STIL grew from
1,145,021 to 6,175,625 bytes because each skewed cycle carries explicit
levels. Both builds on both ICL forms produced identical skewed STIL.
The aligned and skewed runs produced byte-identical PDL.

### Single-TAP wait comparison on 2026-12-09

Tessent Shell 2026.2 exported reset-only, `iRunLoop 3 -tck`, and
`iRunLoop -time 250ns` patterns from `SliceTop` with a 100 ns timeplate.
Both waits occupy three tester cycles after reset. In the counted loop the
TCK waveform rises at 25 ns and falls at 75 ns on each cycle. In the
elapsed-time loop the default TCK waveform holds low for all three cycles.
The exported PDL retains the original wait form in each case.

The baseline native builds accepted both vendor PDL procedures and retained
their wait commands. The updated dynamic and static builds replayed the counted
procedure from source and flat ICL. Decoding the native and Tessent waveforms
relative to the start of the wait gave rising/falling pairs of 25/75, 125/175,
and 225/275 ns. Both tools held TMS low and TRST inactive throughout the wait.
The regression separately checks five cared TDO strobes on raw scans around
a wait and ensures that invalid waits preserve prior output files.

For the 890-byte ICL and 48–67 bytes of PDL on x86-64 Linux with GCC 16.2.1
`-O2`, three `/usr/bin/time -f '%e %M'` runs per build and count took
0.02–0.03 s, with a peak of 49,276 KiB RSS. The three-cycle, million-cycle,
and maximum unsigned 64-bit waits produced 709, 715, and 929 STIL bytes.
The large-count regression counts pulses through nested loops without
materializing the individual vectors.

The elapsed-time exporter also replays the archived Tessent PDL on both
native builds. Decoding the post-reset wait gives 300 ns and three matching
TCK, TMS, and TRST pin states. The raw-scan test additionally checks the
cared TDO sequence after an elapsed wait and replays generated PDL on flat
ICL. A per-TCK period override leaves the elapsed-time tester period
unchanged. [Comparison procedure](../../tests/src/pattern/model-verification.md#compare-with-tessent-or-an-independent-model)

On the same x86-64 build, three runs per variant with a 100 ns tester period
and elapsed waits of 250 ns, 100 ms, and 1,844,674,407,370,955,161,500 ns each
took 0.02–0.03 s and peaked at 50,604 KiB RSS. The inputs were 890 bytes of
ICL and 53–72 bytes of PDL. The three STIL outputs were 709, 715, and 929
bytes. The largest wait covers the full unsigned 64-bit cycle range.

The run and exported PDL and STIL are under
`test_icl_toolsets/test_elapsed_time/run_2026_12_09_slice_top/` on the EDA
host. The earlier `AccessLink_single_bit` probe stopped at ICL parsing
with `ICL1-1` on the indexed `ActiveSignals` declaration.

### Standalone client elapsed waits

IEEE 1687-2014 §7.9.17 sets a minimum elapsed duration. At a 100 ns TCK
period, compare `iRunLoop -time 250ns` with `iRunLoop 3 -tck`. Run each
program in its own directory with `model.icl` and `source.pdl`.

- For the direct client, copy `network.icl` and `idle_access.pdl` from
  [client_controls](../../../tests/cases/ours/pattern_generation/client_controls).
  Remove the five-cycle wait and replace `iRunLoop 3` with the wait under test.
- For a changing register, use `ClientScanControls.idle_network()` from
  [the client tests](../../../tests/src/pattern/test_client_scan_controls.py).
  Change `ResetValue 4'b0` to `ResetValue 4'b1000`. Use the following
  elapsed program and its three-cycle counterpart.

```tcl
iPDLLevel 1
iProcsForModule ClientTop
iReset
iRunLoop -time 250ns
iRead observed 4
iApply
```

In Tessent Shell 2026.2 run the following commands.

```tcl
set_context patterns -ijtag
read_icl model.icl -force
set_current_design ClientTop
add_clocks 0 ck -pulse_always
set_ijtag_retargeting_options -tck_period 100ns
set_system_mode analysis
open_pattern_set client_period -no_initial_ireset
dofile source.pdl
close_pattern_set
write_patterns tessent.pdl -pdl -pattern_sets client_period
write_patterns tessent.stil -stil -pattern_sets client_period
```

For each model the two STIL files match after excluding the header date.
Check the three-cycle loop and the clock waveform rising at 25 ns and
falling at 75 ns of each period. Tessent retains the authored wait form
in PDL. Its `LHLL` comparison specifies the expected value 4. Check the
modeled result independently. With capture and update enabled, the child
rotates left from 8 to 1, 2 and 4 over the three cycles.

Prepend `iPDLLevel 1` and append `iCall client_period` to each exported
PDL file. Run the [native command](pattern-generation.md#elapsed-waits-on-a-standalone-scan-client)
with the corresponding model and `--debug`, omitting `--model_readback`
for byte comparisons. Use `--active_tck_period 100` for the elapsed
inputs only. Both builds reproduced identical PDL per model on original
and flat ICL for both sources, both wrapped exports and generated replay.
The direct program produced 199 bytes and the rotating one produced 90.

For a scale check, replace the rotating program's wait with 256 copies
of `iRunLoop -time 100000000250ns`, read `observed 8` instead of 4 and
append `iNote [iGetReadData observed -dec]` and `iNote [iGetStatus]`.
Time the command with `/usr/bin/time -f '%e %M'` and `--model_readback`
without `--debug`. Compare against 256 waits of 1,000,000,003 cycles.
Two runs per build and original or flat model on x86-64 Linux with
GCC 16.2.1 `-O2` took 0.08–0.10 s for elapsed input and 0.08–0.09 s
for counted input, with 111,988–113,756 KiB peak RSS across the runs.
All outputs matched at 6,544 bytes with notes 8 and 0.

### Active TCK during an elapsed wait

In Tessent Shell 2026.2, load the same SliceTop ICL and BSDL in
`patterns -ijtag` setup and run `add_clocks 0 TCK -pulse_always` before
entering analysis. Set `set_ijtag_retargeting_options -tck_period 100ns`.
Open a pattern set with its default reset, write and apply `core.target=5`,
run `iRunLoop -time 250ns`, and close with
`close_pattern_set -network_end_state initial`.

The wait exports as a three-vector loop. Each vector drives the TCK pulse
symbol, whose waveform rises at 25 ns and falls at 75 ns. The loop holds TMS
low and TRST inactive. The clock setting also affects vectors outside the wait.

To compare only the wait, set up the same clock and export reset-only,
`iReset; iRunLoop -time 250ns`, and `iReset; iRunLoop 3 -tck` in
separate pattern sets, each opened with `-no_initial_ireset`. Export
both PDL and STIL. Tessent 2026.2 emitted identical clock waveforms and
vectors for the elapsed and counted cases after their common reset.

Save the elapsed case as a native input PDL file with an `iPDLLevel 1`
header, then run this command from the repository root.

```sh
fixture=tests/cases/ours/pattern_generation
icl-pattern-generation --icl "$fixture/resources/slices.icl" \
  --bsdl AccessProbe "$fixture/access_link/simple.bsdl" \
  --pdl elapsed.pdl --physical_pdl --active_tck_period 100 \
  --output native.pdl --stil native.stil --stil_timing 100 25 75 20 --debug
```

Decode each tool's wait after reset by the TCK signal group and waveform
table. Both outputs use three 100 ns cycles, with rising edges at 25, 125,
and 225 ns and falling edges at 75, 175, and 275 ns relative to the wait.
Wrap the Tessent exported procedure with `iPDLLevel 1` and a call to the
pattern-set procedure. With the active period, both native builds
reproduce the same PDL and STIL from the vendor export on original and
debug-flat ICL. The generated native PDL also replays byte for byte with
the same timeplate using ordinary `iRunLoop 3 -tck`.

At 100 ns per TCK cycle, waits of 100 ms and
1,844,674,407,370,955,161,500 ns cover one million pulses and the maximum
unsigned 64-bit count. The two native builds took 0.02–0.04 s with
48,632–49,060 KiB peak RSS on the SliceTop fixture and wrote 715 and 929
STIL bytes respectively.

### Elapsed waits on two independent TCKs

Tessent Shell v2022.4 documents multiple pulse-always clocks in one
`add_clocks` command. Run the [independent group procedure](#elapsed-waits-on-an-independent-tck-group)
on `board_distinct/board.icl` in place of `independent.icl` and use
`add_clocks 0 CKA CKB -pulse_always`. Keep the 100 ns period.
For independent controls, use the [single-TAP wait](#active-tck-during-an-elapsed-wait)
to check elapsed time and the equal-rate board export to check simultaneous pulses.
[Tessent Shell Reference Manual, v2022.4](https://iccircle.com/static/upload/img20241019140041.pdf#page=142) · [Equal-rate board evidence](#consecutive-and-concurrent-tck-rates)

Load `board_distinct/board.icl`, the two `complete.icl` files and their
matching BSDL models from the [hierarchical TAP fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Generate reset-only, reset followed by `iRunLoop -time 250ns`, and reset
followed by `iRunLoop 3 -tck` with `--physical_pdl --debug --stil pattern.stil`
and `--stil_timing 100 25 75 20`. Add `--active_tck_period 100` for the
elapsed input. Compare the STIL after removing the reset-only vectors.
Each clock rises at 25, 125 and 225 ns and falls at 75, 175 and 275 ns
relative to the wait. TMS stays low and TRST stays inactive. Native STIL
holds TDI low and masks TDO. Tessent omits these unused pins.

Tessent 2026.2 and native STIL each add a three-cycle loop to the two
reset vectors for both waits. Compare the wait separately because Tessent
pulses both clocks during asserted reset and native STIL keeps them low.
Wrap the exported procedures as in the independent group procedure.
Both native builds reproduced the same counted PDL and STIL on hierarchical
and flat ICL. Running the native counted PDL in a fresh Tessent pattern
set reproduced the vendor timing and vectors.

The rotation test seeds 4-bit registers at 8 and 2. After the wait the
saved read results and comparison count still report 8, 2 and 2. The next
read sees 4 and 1, and the cumulative count becomes 4. A reserved register
fails on its first changing edge during a four-pulse wait, even though the
fourth pulse would restore its original value.
[Rotation and reservation test](../../../tests/src/pattern/test_multiple_tap_scheduling.py) · [Paired STIL and lifecycle tests](../../../tests/src/pattern/test_raw_board_tap.py)

The dynamic source and static flat runs produced the same 40,781-byte STIL
file for 512 repeated waits in 0.07–0.08 s with 50,492–50,596 KiB peak RSS.
A single wait of 100,000,000,300 ns produced 1,000,000,003 pulses per TCK in
a 932-byte STIL file. The board runs took 0.03–0.04 s and matched
byte for byte. The rotating fixture observed 4 and 1 after the same long wait.

### Elapsed waits on an independent TCK group

Use the [hierarchical TAP fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Build an independent board from `board_cascade/board.icl`. Declare separate
root `DINB` and `DINC` inputs. Wire B's TDIB to DINB and C's TDIA to DINC.
In interfaces IFB and IFC replace DINA with DINB and DINC respectively.
Keep the existing separate TCK, TMS, TRST and TDO connections. Save this
board as `independent.icl`.

Load the ICL with Tessent Shell 2026.2 and set up three pulse-always clocks.
Export reset-only, elapsed and counted patterns in separate sets.

```tcl
set_context patterns -ijtag
read_icl singleA/complete.icl -force
read_icl singleB/complete.icl -force
read_icl independent.icl -force
set_current_design Board
add_clocks 0 CKA CKB CKC -pulse_always
set_ijtag_retargeting_options -tck_period 100ns
set_system_mode analysis
foreach case {control elapsed counted} {
  open_pattern_set $case -no_initial_ireset
  iPDLLevel 1
  iReset
  if {$case eq "elapsed"} { iRunLoop -time 250ns }
  if {$case eq "counted"} { iRunLoop 3 -tck }
  close_pattern_set
  write_patterns $case.stil -stil -pattern_sets $case
  write_patterns $case.pdl -pdl -pattern_sets $case
}
```

Save `iPDLLevel 1`, `iProcsForModule Board`, `iReset` and
`iRunLoop -time 250ns` as `source.pdl`. Run the native exporter with the
same board and matching BSDL.

```sh
icl-pattern-generation --icl singleA/complete.icl singleB/complete.icl \
  independent.icl --top_module Board \
  --bsdl ProbeA ProbeA.bsdl --bsdl ProbeB ProbeB.bsdl \
  --pdl source.pdl --physical_pdl --active_tck_period 100 \
  --output native.pdl --stil native.stil --stil_timing 100 25 75 20 --debug
```

Compare the wait after each tool's reset-only vectors. Both tools use one
`Loop 3` and raise CKA, CKB, and CKC together at 25, 125, and 225 ns,
falling at 75, 175, and 275 ns. TMS stays low and TRST stays inactive.
Native masks the TDO outputs. Tessent omits unused TDI and TDO pins in
these wait-only exports. Prepend `iPDLLevel 1` to each vendor PDL file and
append `iCall elapsed` or `iCall counted` respectively. Both native
builds matched the source PDL and STIL byte for byte on hierarchical and
flattened ICL. Replay the counted case without `--active_tck_period`.

The modeled rotation test seeds registers with 8, 2 and 1. The wait
preserves the previous read results and three miscompares. A new read
sees 4, 1 and 8, and the cumulative comparison count becomes six.
[Three-clock STIL test](../../../tests/src/pattern/test_raw_board_tap.py) · [Rotation test](../../../tests/src/pattern/test_multiple_tap_scheduling.py)

A 16-TAP group with a 100,000,000,300 ns wait produced 1,000,000,003
pulses per clock in a 4,094-byte STIL file. The dynamic hierarchical and
static flattened forms matched byte for byte. Both took 0.05 s, with
51,944–54,380 KiB peak RSS on x86-64 Linux with GCC 16.2.1 `-O2`.

To compare different edge offsets at the same period, add
`--stil_clock_timing CKB 100 35 80 20` and
`--stil_clock_timing CKC 100 45 90 22` to the native command. In Tessent,
after entering analysis, read the following `offsets.proc` with
`read_procfile offsets.proc` and add `-timeplate offsets` to
`open_pattern_set` in the same export loop.

```text
set time scale 1 ns;
timeplate offsets =
  force_pi 0;
  measure_po 20;
  pulse_clock 25 50;
  pulse "CKA" 25 50;
  pulse "CKB" 35 45;
  pulse "CKC" 45 45;
  period 100;
end;
```

Both native and Tessent wait patterns use three cycles at 100 ns with
CKA edges at 25/75 ns, CKB at 35/80 ns and CKC at 45/90 ns in each cycle.
Both vendor PDL variants reproduced native PDL and STIL bytes in the
dynamic and static builds on the original and flattened ICL. Native uses
the default timeplate for reset and selects the per-clock table for the
wait. A 16-TAP wait with one offset clock produced the same
1,000,000,003 pulses per clock as the aligned case in 6,572 STIL bytes.
The native runs took 0.04–0.05 s and used 51,824–55,796 KiB peak RSS.
[Tessent per-pin timing syntax](https://www.lirmm.fr/~virazel/COURS/M2%20-%20HAE926E/Labs/tshell_user.pdf#page=550)

### Clock-low elapsed waits on independent TCKs

Use the two devices in `singleA/complete.icl` and `singleB/complete.icl`
with `board_distinct/board.icl` from the
[hierarchical TAP fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Tessent Shell 2026.2 exports both clocks held low when they are
configured with `add_clocks 0 CKA CKB` and the tester period is 100 ns.
Its reference manual describes rounding a clock-off wait up to a whole
tester cycle. [Tessent Shell Reference Manual, v2021.3](https://www.lirmm.fr/~virazel/COURS/M2%20-%20HAE926E/Labs/tshell_ref.pdf#page=1285)

```tcl
set_context patterns -ijtag
read_icl {singleA/complete.icl singleB/complete.icl board_distinct/board.icl} -force
set_current_design Board
add_clocks 0 CKA CKB
set_ijtag_retargeting_options -tck_period 100ns
set_system_mode analysis
foreach case {reset elapsed} {
  open_pattern_set $case -no_initial_ireset -tck_ratio 1
  iPDLLevel 1
  iReset
  if {$case eq "elapsed"} { iRunLoop -time 250ns }
  close_pattern_set
  write_patterns $case.pdl -pdl -pattern_sets $case
  write_patterns $case.stil -stil -pattern_sets $case
}
```

Compare the wait after the reset-only vectors. Tessent's `Loop 3`
holds CKA and CKB low and TRST inactive throughout three 100 ns cycles.
Native exports those same values in the wait and masks TDO. Use the
source `iPDLLevel 1; iProcsForModule Board; iReset; iRunLoop -time 250ns`
or prepend `iPDLLevel 1` to Tessent's PDL export and append `iCall elapsed`.
Supply `--top_module Board --bsdl ProbeA ProbeA.bsdl --bsdl ProbeB ProbeB.bsdl`,
`--stil wait.stil --stil_timing 100 25 75 20`, and `--debug`. With
`--stil_clock_timing CKB 200 50 150 40`, the native wait still uses the
100 ns tester period and drives both clocks low. Both builds match PDL
and STIL bytes across authored and vendor inputs and source and flat
models for each native timing configuration. The Tessent default-timeplate
experiment with `add_clocks 0 CKA -freq_multiplier 2`, `add_clocks 0 CKB`,
and `-tck_period 200ns` fails to export STIL with P24.

The independent-clock regression retains both actual register histories
(`9` and `85`) and their six miscompares across the wait. The physical
replay also retains the two raw histories and their miscompare mask
after a counted idle cycle retires the scan update shadow. A state-changing
second TAP or a coupled clock domain prevents publication.

A 16-TAP board with one 200 ns scan timeplate and a 100 ns default tester
period holds each clock low for 1,000,000,003 tester cycles. Source and flat
ICL produced the same 5,340-byte STIL in 0.04–0.05 s and 52,040–54,504 KiB peak RSS
on x86-64 Linux with GCC 16.2.1 `-O2`.
[Modeled history regression](../../../tests/src/pattern/test_independent_tap_phases.py) · [STIL regression](../../../tests/src/pattern/test_raw_board_tap.py)

### Relative system-clock wait comparison

Save this model as `model.icl` in an isolated comparison directory.

```icl
Module Divider {
  ClockPort in;
  ToClockPort out { Source in; FreqMultiplier 3; FreqDivider 10; }
}
Module Top {
  ClockPort root;
  Instance child Of Divider { InputPort in = root; }
}
```

Save the clock check and waits as `source.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Top
iClock child.out
iRunLoop 2 -sck child.out
iRunLoop 3 -sck child.out
```

Generate the native output and run Tessent with the probe script beside
the inputs.

```sh
icl-pattern-generation --icl model.icl --top_module Top --pdl source.pdl --output ours.pdl
tessent -shell -dofile probe_system_clocks.tcl
```

The script sets the root period to 100 ns and exports the authored and normalized pattern
sets as `source-result.pdl` and `normalized-result.pdl` in `patterns -ijtag`
analysis. Compare the ordered `iClock` and `iRunLoop` operations in both
exports and the native output. The Tessent 2026.2 comparison
agreed on `iClock root` followed by waits of seven and ten root cycles.
[Probe script](../../../tests/src/pattern/probe_system_clocks.tcl) · [Relative wait behavior](pattern-generation.md#relative-system-clock-waits)

### Clock-only elapsed wait

Run `iRunLoop -time 1.25us` in a Tessent `patterns -ijtag` analysis
pattern set with free-running clocks and no clock-driven storage. Export
the set as PDL and check that the elapsed literal is `1.25us`. Tessent
2026.2 preserved it. Replay the export on the native original and flattened
models and compare the ordered operations. The Tessent Shell Reference Manual
v2023.4 documents tester quantization and TCK waveform policy in
`Command_Irunloop_id1c6d2724.html`.
[Native clock-only tests](../../../tests/src/pattern/test_system_clocks.py)

### Unequal-period elapsed wait

In the reference schedule for an aligned 200 ns wait, the 100 ns TCK rises
at 25 and 125 ns and falls at 75 and 175 ns. The 200 ns TCK rises at 50 ns
and falls at 150 ns. IEEE 1687-2014 §7.9.17 defines the requested duration
as a minimum and describes free-running clocks during the wait.
[IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

Start Tessent 2026.2 in the
[hierarchical TAP fixture directory](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap).
Use `read_icl -force` because both device fixtures define `TapCell`.
Set the design and declare the clocks before entering analysis.

```tcl
set_context patterns -ijtag
read_icl {singleA/complete.icl singleB/complete.icl board_distinct/board.icl} -force
set_current_design Board
add_clocks 0 CKA -freq_multiplier 2 -pulse_always
add_clocks 0 CKB -pulse_always
set_ijtag_retargeting_options -tck_period 200ns
```

The custom timeplate uses these two waveforms in one 200 ns frame.

```text
set time scale 1 ns;
timeplate unequal =
  force_pi 0;
  measure_po 20;
  pulse_clock 25 50;
  pulse "CKA" 25 50, 125 50;
  pulse "CKB" 50 100;
  period 200;
end;
```

After entering analysis, `read_procfile unequal.proc` reports W39-1
and W39-2 for that timeplate. With the default timeplate, open the set
with `open_pattern_set elapsed -no_initial_ireset -tck_ratio 1`.
Run `iReset` and `iRunLoop -time 200ns`, then close the set and export
PDL and STIL. Tessent writes the elapsed command to PDL. The STIL export
fails with P24 because the generated timing supplies only one pulse for the
two-pulse clock. For the equal-rate control, omit `-freq_multiplier`, set
`-tck_period 100ns`, and use `period 100` with `25 50` as the pulse on both
clocks in the custom timeplate. The equal-rate control exports a STIL `Loop 2`.
For the partial minimum, change the wait to `iRunLoop -time 250ns`. Tessent
2026.2 exports a three-cycle loop at 100 ns with the default equal-rate
timeplate. With the unequal rates above, it retains the elapsed PDL but
reports P24 during default-timeplate STIL export. The custom unequal
timeplate reports W39 before export.

On each native build, run the modeled regression and raw board STIL
regression from the repository root.

```sh
set -e
for bin in build/icl-pattern-generation build/icl-pattern-generation-static; do
  python3 tests/src/pattern/test_multiple_tap_scheduling.py "$bin" -k active_elapsed_wait
  python3 tests/src/pattern/test_raw_board_tap.py "$bin" -k elapsed_wait
done
```

The raw board test subtracts the reset-only STIL prefix and checks the
200 ns wait against the six edges above. A 250 ns minimum rounds to 400 ns
and repeats that edge sequence once, with the second frame offset by 200 ns.
The modeled test seeds rotating scan registers with `iState` and reads 8
and 2. The prior observations stay at 8 and 2. A fresh read returns 2 and
4 after 200 ns or 8 and 8 after the rounded wait. The tests also cover a
fraction just above 200 ns and a 250 ns request on 100 ns and 140 ns clocks,
which rounds to 700 ns. Original and flattened ICL and generated PDL
produce the same results with the same profile. Overflow, a reservation
violation, and pulse budget exhaustion preserve previously published output.

To cross-check the STIL schedule with Icarus, use `stil_timing_events` in the
raw board test to decode the wait edges. Feed the timestamp differences as
nanosecond delays into a testbench with two initially low clock pins. Start
two 4-bit registers at 8 and 2. Capture `{value[2:0], value[3]}` on each
register's rising root edge and transfer that captured value on the falling
edge. For the 250 ns request, the independent simulation finished at
400 ns with both clocks low, four and two pulses, and register values 8 and 8.

The 16-TAP check uses fifteen 100 ns clocks and one 200 ns clock. A 26,399 ns
minimum rounds to 26,400 ns and produces 4,092 pulses. On an AMD Ryzen 7 H 260
under Linux, the 6,563-byte model took a median of 0.07 s over three runs
and peaked at 52,548 KiB RSS. The previous build's aligned 26,400 ns control
also took a median of 0.07 s and peaked at 52,824 KiB RSS. A 26,401 ns minimum
rounds to 26,600 ns, exceeds the budget at 4,123 pulses, and keeps the
previous PDL. [Modeled rotations and pulse budget](../../../tests/src/pattern/test_multiple_tap_scheduling.py) · [STIL and pattern sets](../../../tests/src/pattern/test_raw_board_tap.py)

### Capture-coupled elapsed waits

Use the board setup from the unequal-period comparison. Give the two
`TapCell` definitions distinct names. Expose the first TAP's instrument
register through `DataOutPort sample[3:0]` at the cell and chip boundaries.
Forward the second chip's `DataInPort peer[3:0]` into its cell and use it
as the scan register's `CaptureSource`. In the board, bind the receiver's
`peer` to `cA.sample`. The raw STIL regression builds these ICL inputs.
[Fixture setup](../../../tests/src/pattern/test_raw_board_tap.py)

Tessent 2026.2 accepts this ICL. Run the equal control with both root
clocks declared `-pulse_always` and a 100 ns TCK period, then open the
pattern set in `patterns -ijtag` analysis. Run `iReset` and
`iRunLoop -time 200ns`. The PDL retains the command and STIL exports
`Loop 2`. Repeat with the tested 2:1 clock declaration and 200 ns
period. The default timeplate reports P24 at STIL export. The custom
unequal timeplate reports W39 at `read_procfile`. The same report occurs
if the custom `CKB` pulse starts at 25 ns and lasts 125 ns, or starts at
75 ns and lasts 75 ns. These align the receiver's rising edge with the
producer's first rising or falling edge respectively.

Run the native stateful and STIL regressions from the repository root.

```sh
set -e
for bin in build/icl-pattern-generation build/icl-pattern-generation-static; do
  python3 tests/src/pattern/test_multiple_tap_scheduling.py "$bin" -k timed_elapsed_wait_captures_peer_data
  python3 tests/src/pattern/test_multiple_tap_scheduling.py "$bin" -k bounds_coupled_edge_order
  python3 tests/src/pattern/test_raw_board_tap.py "$bin" -k capture_coupled_edge_order
done
```

Seed the modeled producer and receiver with 8 and 2. The producer rises
at 25 and 125 ns and updates at 75 and 175 ns. A receiver rise at 50 ns
captures 8. Moving that rise to 90 ns captures 1. The receiver updates
at 150 ns in both cases. Original and flattened native edge replay and
an Icarus model agree on producer value 2 and receiver values 8 and 1 at
200 ns. Icarus also produces these values when driven from the exported
STIL. To repeat that check, subtract the reset-only duration and drive the
extracted edges into two registers with rising-edge capture and falling-edge
update. Drive the producer's capture data from its rotated update value and
the receiver's capture data from the producer's current update value.
[Modeled fixture](../../../tests/src/pattern/test_multiple_tap_scheduling.py)

Repeat the capture check at a 25 ns receiver offset with a strobe before
25 ns. Both rising edges coincide and the receiver captures 8 in every
edge order. Icarus driven from the exported STIL returns producer value
2 and receiver value 8. At receiver offsets of 74 ns and 76 ns, Icarus
returns receiver values 8 and 1, respectively. A receiver rise at 75 ns
coincident with the producer's changing falling edge therefore fails
the order check and preserves both output files. The clocked board
control also checks a coincident falling and rising edge while the
producer's value stays constant. That wait exports successfully.

A five-TAP group with capture links from one producer replayed a
799 ns minimum as 800 ns. The pulses and extra edge trials used 3,656
budget units. The 2,993-byte model took a median of 0.06 s over three
runs and peaked at 49,488 KiB RSS on an AMD Ryzen 7 H 260 under Linux.
A minimum of 801 ns needs 4,570 units and preserves the preceding PDL
after rejection.

#### Equal periods with offset capture edges

Use the same capture-coupled board. Set both clocks to `-pulse_always`
and the TCK period to 100 ns before entering analysis. Read this custom
timeplate and select `skewed` when opening the pattern set.

```text
set time scale 1 ns;
timeplate skewed =
  force_pi 0;
  measure_po 20;
  pulse_clock 25 50;
  pulse "CKA" 25 50;
  pulse "CKB" 35 35;
  period 100;
end;
```

Export `iReset` followed by `iRunLoop -time 200ns`. Repeat with the
receiver pulse at `85 10`. Tessent 2026.2 preserved the requested
offsets in both comparisons and exported `Loop 2`. The native equivalent
uses `--stil_clock_timing CKB 100 35 70 20` for the first export or
`--stil_clock_timing CKB 100 85 95 20` for the second, with the same
100 ns default timing and active period. Compare only the wait portion
after reset. All eight edges match for each profile. Icarus driven by
the native STIL finishes with producer value 2, and receiver value 1 or
2 for the early or late profile, respectively.

A 16-TAP 7,088-byte model with one capture link replayed 4,096 pulses at
the late profile in a median 0.08 s over three runs and peaked at
52,656 KiB RSS on an AMD Ryzen 7 H 260 under Linux. The independent
6,563-byte comparison took 0.07 s with peak RSS of 52,136 KiB.

A 16-TAP group with one capture link and 4,092 pulses replayed the
7,088-byte model in a median 0.07 s over three runs on an AMD Ryzen 7 H 260
under Linux. Maximum RSS was 52,460 KiB. The independent 6,563-byte control
used the same clock profiles and took a median 0.07 s with maximum RSS
52,716 KiB.

### Derived TCK with a root reset

From the repository root, run the same modeled regression with each build
and run the independent Icarus edge model.

```sh
python3 tests/src/pattern/test_modeled_scan_readback.py build/icl-pattern-generation \
  ModeledScanReadback.test_register_clock_runs_with_an_independent_released_root_reset
python3 tests/src/pattern/test_modeled_scan_readback.py build/icl-pattern-generation-static \
  ModeledScanReadback.test_register_clock_runs_with_an_independent_released_root_reset
proof_dir=$(mktemp -d /tmp/icl-root-reset-proof.XXXXXX)
iverilog -g2012 -s top -o "$proof_dir/replay" tests/src/pattern/derived_tck_reset_replay.v
vvp "$proof_dir/replay"
```

For each polarity, the expected side and child values are `0101 0011`
after reset, `0111 0011` after the derived rising edge, and `0111 1010`
after the derived falling edge. The independent model has one parallel
capture at each leading edge and one update at each trailing edge.
`iReset` sets the independent register to 5, after which the test
assigns 7 while the reset is released. TCK waits preserve that 7 and
change the child only at the falling edge. Source, flat, and generated
replay must agree on each observation.
[Icarus fixture](../../../tests/src/pattern/derived_tck_reset_replay.v)

Tessent Shell 2026.2 rejects the underlying `fwd.q[3]` to child TCK
connection during ICL elaboration. To reproduce that boundary, export
`ModeledScanReadback.register_clock_with_root_reset(1)` from the Python
test and remove the unused `ClockForward` module, `ClockMux gate`, and
`forwarded` instance. In an IJTAG session, run `read_icl` and
`set_current_design Chains`. Compare the native readbacks with the RTL
model for this register-driven TCK extension. IEEE 1687 describes the
behavioral test clock and equivalent forwarding through ToTCKPort.
[Earlier Tessent and RTL results](#held-capture-data-on-a-derived-scan-clock) · [IEEE 1687-2014, §§6.4.6.17–18](https://studylib.net/doc/27293768/1687-2014-1-)

For a scale check, repeat the two TCK waits and their four readbacks 256
times after setup. On x86-64 Linux with GCC 16.2.1 `-O2`, the 512 waits
produced 1,026 observations and 58,638 PDL bytes in 4.08–4.28 s across
both builds and both ICL forms, with 120,508 KiB peak RSS. An equivalent
reset-free control took 5.04 s on the parent and 4.34 s on the candidate.
Every output matched the reset-free control byte for byte. Other checks
ran concurrently.

### Ordinary preparation and modeled raw queues

Ordinary `iWrite` and `iRead` operations prepare the scan route before
the raw load in the same `iApply`. The active route determines the raw
scan length at execution. IEEE 1687-2014 §§7.3.3–7.3.4 and §7.9.12
describe the queued state and execution rules. The Tessent Shell Reference
Manual v2023.4 describes the ordering under `iScan`
(`tshell_ref/topics/Command_Iscan_idb66e0799.html`).
[IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

Compare `mixed_root_raw_preparation`, `native_ordinary_scans` and
`root_raw_queue_order` in both directions using the Tessent 2026.2
prepare, run, record and offline check commands. The manifest supplies
the actual ICL, PDL and top name for each case. Both directions passed
ordered comparisons for these fixtures. For `native_ordinary_scans`, retain
the explicit gate read in each later apply. The first forward trial with
that expectation omitted failed on the extra gate compare in the export.
[Round-trip commands](../../tests/tessent-goldens.md#commands) ·
[Case manifest](../../../tests/cases/ours/tessent_golden/cases.json)

`mixed_child_raw_preparation` passed the forward comparison using the
native physical output. Tessent rejected the reverse input because
`child.local` was an internal interface in the tested context, even
with the procedure scoped to the child module.
[Child fixture](../../../tests/cases/ours/pattern_generation/mixed_child_raw_preparation/README.md)

Reproduce the root queue-order scale comparison from the repository root.
The runner supplies ordinary-first reference PDL and raw-first input PDL.
It checks byte equality across source, flat and generated replay and
records elapsed time and peak RSS in `results.json`. Use a second binary
as `--reference` to compare builds.

```sh
python3 tests/src/pattern/benchmark_root_raw_queue_order.py \
  --binary build/icl-pattern-generation --reference build/icl-pattern-generation \
  --output build/raw-queue-order-comparison
```

### Ordinary instruction preparation and raw data scan in one apply

Load the [RawDrTop model and BSDL](../../../tests/cases/ours/pattern_generation/raw_tap_dr/README.md)
and select `RawDrTop` in Tessent `patterns -ijtag` setup. Enter analysis,
open a pattern set with its default reset, and run this sequence.

```tcl
iWrite tap.INSTRUCTION 3
iRead tap.INSTRUCTION 1
iScan jtag 8 -si 0x96 -so 0
iApply
iRead core.r 0x96
iApply
```

Repeat in a second set with `iApply` before `iScan`. Tessent 2026.2
exported identical operations for both sets. It applies the instruction
first, scans eight bits with TDI load `0x96` and cared TDO `0x00`, and
then compares `core.r` against `0x96`. The vendor STIL vectors are identical
across the two exports. Native physical PDL and STIL also produce identical
results for the two input forms. The native export uses 38 vectors and the
Tessent export uses 36, with the same 20 cared TDI and TDO pairs in order.
An independent pin replay starts in Test-Logic-Reset and reads the pin order
from each STIL signal group. Apply TRST before the TCK pulse, compare TDO
before the rising edge, and commit the instruction or data latch on the
falling edge in Update-IR or Update-DR. Both traces loaded instruction 3
and retained register value `0x96`. Flipping the first cared compare caused
the independent replay to fail.

To replay the vendor export, put `iPDLLevel 1` before the exported procedure
and append `iReset` and `iCall mixed` on separate lines. Supply the same ICL
and BSDL to the native generator with `--physical_pdl`, or supply the debug
flat ICL. Both dynamic and static builds preserve the 20 compared bits.

## Configured standard TAP corpus replay

Run the default-model audit independently of the configured TAP check.

```sh
make model-corpus-check
make build/icl-pattern-generation build/icl-pattern-generation-static
for generator in build/icl-pattern-generation build/icl-pattern-generation-static; do
  python3 tests/src/pattern/test_tap_pdl_replay.py "$generator"
done
```

The default audit starts from parser-accepted corpus inputs and elaborates each
effective module with its default parameters. Its output distinguishes
canonical round trips, elaboration errors, and serialization boundaries. A
hierarchical standard AccessLink reaches the serialization boundary if its TAP
model has not been bound. Read the totals in
`build/model_source_audit.json` for the revision under test. The recorded full
audit covers 1,351 files and 1,797 effective modules, with 1,095 canonical
round trips, 11 unbound standard TAP cases and 691 elaboration failures.
[Developer audit procedure](../../tests/src/pattern/model-verification.md#audit-the-default-model-corpus)

The configured test runs nine maintained BSDL-backed PDL programs, including the
primary and serial variants of one mixed-I/O fixture. For each program it
checks a payload read or write and compares generated PDL and canonical flat
ICL bytes across source, flat, generated, and flat/generated combinations.
Flat input carries the bound model without another BSDL load. The negative
controls omit the BSDL, omit the referenced child instance, or use the
multi-TAP input without explicit reset connectivity. Each control checks the
specific diagnostic and preservation of existing artifacts.
[Configured fixture list and assertions](../../../tests/src/pattern/test_tap_pdl_replay.py)

If the default audit reports a missing module, rebuild the documented ordered
input set before treating it as an elaboration defect. Use the import manifests
for vendor files. For the modular SLM sets, the configured audit reconstructs
the ordered gate and RTL design/TAI source groups offline and checks the full
and TAI topologies separately. Keep the configured result separate from the
standalone counts. [EDA input manifest](../../../tests/cases/eda_sources.json) · [Configured corpus assertions](../../../tests/tests/src/pattern/test_audit_model_corpus.py)

The §6.4.17 example uses `chip2542` and `ijtag_en` without supplying the BSDL.
Both tools diagnose the missing entity on the example. Scan replay also needs
a concrete TDO implementation. Use the BSDL-backed comparison above for
positive controls and preserve the unmodified example for syntax and binding
diagnostics. [IEEE AccessLink test](../../../tests/cases/standard/access_link/ieee_examples.icl) · [Standard binding comparison](#compare-standard-accesslink-binding-in-tessent)

### BSDL register and opcode variants

Use the fixture and variants generated by `test_raw_tap_builtin_dr.py`.
Run it with each generator. For Tessent 2026.2, substitute each complete
variant for the BSDL argument in the standard AccessLink Tcl procedure and
use `BuiltinDrTop` as the current design. Run one setup/analysis/export per
variant. Preserve the BSDL attribute order, including private instruction
metadata before `REGISTER_ACCESS`. Compare IR capture and cared DR bits
with the ordered native reference operations and replay accepted vendor PDL
on both source and flat input.

```sh
python3 tests/src/pattern/test_raw_tap_builtin_dr.py build/icl-pattern-generation
python3 tests/src/pattern/test_raw_tap_builtin_dr.py build/icl-pattern-generation-static
```

| Tessent Shell 2026.2 accepted | Tessent Shell 2026.2 stopped at BSDL input |
| --- | --- |
| Baseline, per-instruction CAPTURES, unused private instruction, IDCODE capture alternatives, implicit BYPASS, and compatible shared opcode masks. | Repeated instruction descriptions trigger its one-name rule. Comma-separated IR and USERCODE capture alternatives trigger its comma diagnostic. |

The native model shares a custom register's width across later associations
and preserves only guaranteed bits across capture alternatives. IEEE
1149.1-2001 (R2008) Annex B.8.13.3(c) permits omission of an already known
width, while the BNF shows brackets. Compare alternative capture lists,
compatible and conflicting shared masks, and no-IDCODE reset. A declared
private instruction without a supplied route and an unassigned binary
opcode have different models. [BSDL source fixture](../../../tests/cases/ours/pattern_generation/raw_tap_builtin_dr/model.bsdl) · [Variants and negative controls](../../../tests/src/pattern/test_raw_tap_builtin_dr.py) · [IEEE 1149.1](https://ftp.libre-soc.org/JTAG_IEEE-Std-1149.1-2001.pdf)

## Tessent hierarchical TAP and board replay

The hierarchical fixture includes the BSDL source devices, their expanded
Tessent ICL, several board wirings, and reference PDL. Generate a source
reference in Tessent Shell 2026.2 with `FIXTURE` pointing to the absolute
fixture path and `CASE` set to `singleA`, `singleB`, `boardA`,
`board_shared`, `board_distinct`, or `board_midpoint`. The tracked Tcl
loads the corresponding sources or expanded devices and writes a new
`result.pdl`. Set `REPLAY` to the absolute path of native PDL for vendor
re-export. Use the Tessent source export as input for the native reverse
comparison. For the midpoint return case use
`CASE=board_midpoint` and `REPLAY="$FIXTURE/board_midpoint/source.pdl"`.
That source writes 5 to A and 10 to B.
Use a fresh output directory for each run.
[Tcl driver](../../../tests/src/pattern/probe_tessent_hierarchical_tap.tcl) · [Fixtures and command inputs](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/README.md)

- **Legacy two-chip board.** Tessent can elaborate the devices one at a time
  with their matching BSDL and then assemble the board from those exports.
  The original dual-AccessLink input stops at `set_current_design` in the tested
  release. Loading both BSDL descriptions before selecting either device
  can leave the first TAP definition unresolved. Use expanded devices for
  shared- and distinct-TCK controls. Compare the writes and readbacks with
  native `--physical_pdl` on both source and flat models. Equivalent access
  opcodes and apply counts can differ in independently planned schedules.
- **Cascade and intermediate returns.** In the midpoint fixture A.TDO feeds
  both DOUTA and B.TDI. A scan to B can shift combined IR `0001_0100` and
  combined DR `0_1010` through A.BOUNDARY and B's instrument. In the
  three-device fixture, using the middle return leaves the last controller
  idle. Run a separate compare with IDCODE and BYPASS swapped between devices
  to check the one-bit boundary of the 33-bit packet. For a grouped-raw
  negative control, put one four-bit IR scan on IFA and a second on IFB
  before one apply. Test plain and `-together` forms.
  [Raw board replay](../../../tests/src/pattern/test_raw_board_tap.py) · [STIL cascade procedure](#serial-tap-cascade-stil-comparison)
- **Complete inserted controller.** Run the maintained `chip_top` SRI
  procedure at chip design level. Check the HOSTIJTAG_1 selection, the
  change from one SIB to a nine-bit DR route, and the three reference frames.
  Native logical replay and Tessent re-export use the original comparison
  masks. In strict physical replay, flip one cared TDO bit to confirm
  failure. [SRI program](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/fullchip/sri.pdl) · [Full-chip and board regression](../../../tests/src/pattern/test_multiple_tap_scheduling.py)
- **Instrument reset release.** Compare the unreleased `ResetAccessTop`
  input with the source-preserving local-reset output. The output inserts
  `core.root=1` and `core.branch.release=1`, with an apply for each. Tessent
  2026.2 rejects the unreleased input and exports the two released payloads
  `a.value=10` and `b.value=3`. Keep TAP Test-Logic-Reset separate from the
  reset lines controlled by the two instrument TDRs.
  [Native local-reset regression](../../../tests/src/pattern/test_icl_pattern_generation_main.py)

### Full-chip raw BYPASS replay

Use the complete `chip_top` ICL from the `chip_top_rtl2.dft_inserted_design`
source in the [EDA corpus](../../../tests/cases/EDA_CORPUS.md). Stage it as
`full-chip.icl` and run the following in Tessent Shell 2026.2.

```tcl
set_context patterns -ijtag
read_icl full-chip.icl -force
set_current_design chip_top
set_design_level chip
set_system_mode analysis
open_pattern_set test -no_initial_ireset
iReset
iScan -ir tap 4 -si 15 -so 1
iApply
iScan tap 1 -si 1 -so 0
iApply
close_pattern_set
write_patterns fullchip-vendor.pdl -pdl -pattern_sets test
```

To replay the exported procedure locally, prepend `iPDLLevel 1` and append
`iCall test`. Use `--physical_pdl` on the complete ICL and its debug flat model.
The two cared captures are IR `0001` and the one-bit BYPASS DR `0`. The first
update loads the BYPASS instruction `1111`. The vendor Tcl and source and export
PDL are in the retained `build/tessent-inserted-tap-20261203/fullchip*` artifacts.

### Independent pin replay

Run the timed TAP check with Icarus Verilog and the matching Tessent
`chip_top_rtl1_tessent_tap_main.v` controller. Its test harness compares
native source and flat ICL with the RTL and has a deliberately changed
TDO comparison. The input includes two clocks at 100 ns and 200 ns with a
25 ns start offset and a local asynchronous reset while the peer clock is
high. The checked STIL fixture uses a 25 ns vector period. Check ordering
at both edges, reset convergence, and each TDO strobe after decoding the STIL.

```sh
make pattern-timed-tap-check TESSENT_TAP_RTL=/path/to/chip_top_rtl1_tessent_tap_main.v
```

For a grouped update, compare the actual commit times, even if all TDO
checks pass. Include unequal IR/DR packet lengths and deliberately displace
one controller by a cycle. In the ordered unequal-rate control, verify that
each apply pulses only its own root TCK. In the simultaneous control, align
the updates and include a negative peer capture dependency. For reset,
use the mixed wired/tied-high TRST model and check the five TMS-high
clocks, the subsequent idle clock, immediate asynchronous TRST, and the
falling-edge load of the instruction reset state. A Semi-ATE STIL decoder
or an independent pin decoder can feed the RTL harness. [Timed TAP harness](../../../tests/src/pattern/test_timed_tap_replay.py) · [STIL fixture](../../../tests/src/pattern/timed_tap_two_rate.stil)

### Capture source and cared comparisons

Copy the `raw_tap_ir` fixture for each control, bind `RawIrProbe`, and open
a pattern set in Tessent 2026.2 with `RawIrTop` as the design. Follow the
standard AccessLink Tcl procedure with the matching files. In the PDL,
the first read captures before the update to `A5` and the second
reads after it. Repeat with only the changes below. Export PDL, compare the cared
masks, and replay it strictly with native `--physical_pdl` on source and
flat ICL. The reset value describes the parallel state. IEEE 1687-2014
§6.4.8(j) describes the capture source needed to predict the read.

| `core.r` capture source | Requested bytes | Tessent 2026.2 exported comparison | Native modeled bytes |
| --- | --- | --- | --- |
| Omitted | 00, A5 | 00, A5 | XX, XX |
| Omitted | 3C, 5A | 3C, 5A | XX, XX |
| `CaptureSource r;` | 00, A5 | 00, A5 | 00, A5 |
| `CaptureSource 8'h3c;` | 3C, 3C | 3C, 3C | 3C, 3C |

Each `XX` denotes an unknown byte. Strict replay fails a cared comparison
on the omitted-source cases and passes the explicit feedback and constant
cases. The initial IR capture is independent of that instrument source.
[ICL, BSDL and PDL inputs](../../../tests/cases/ours/pattern_generation/raw_tap_ir/) · [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

### Consecutive and concurrent TCK rates

Use the expanded two-chip board to compare a common 100 ns timeplate and
a same-period offset control. The common edges are at 20 ns and 60 ns.
For the offset control, change CKB to 40 ns and 80 ns. Decode both output
clocks and confirm the logical PDL still targets the same registers.
Then export two consecutive pattern sets at 100 ns and 200 ns, carrying
state with `-no_initial_ireset`. Tessent 2026.2 emits both timeplates.

For a concurrent unequal-rate negative control, request two pulses for one
clock in a tester period. Tessent reports `W39-1`. Downgrading the
diagnostic allowed export in the recorded case. Its independent pin replay
failed five of 16 TDO comparisons, while the equal-period control passed
all 16. Compare edge counts and final register state whenever the vendor
accepts an alternate timeplate. Use a separate independent event model for
concurrent unequal-rate replay. [Independent pin replay](#independent-pin-replay) · [Unequal-period elapsed comparison](#unequal-period-elapsed-wait)

## Pattern lifecycle in STIL

Use `SliceTop` with `AccessProbe` from the normal BSDL fixture. With
Tessent Shell 2026.2 in `patterns -ijtag` analysis, open a first set and
apply these operations. Close the first set before opening the second.

```tcl
iTake core.gate -persistent
iWrite core.gate 0
iApply
```

In the second set, `iWrite core.target 5; iApply` needs gate bit 0. With
`-no_initial_ireset` the take carries and blocks the write. Run the same
input in a separate session with `iRelease core.gate` before the write,
then with default reset on the second set. Both permit the payload. Run the
native files with `--pattern_set` and the matching reset options. Compare
the stored gate after cleanup in addition to the payload. In the release
and reset controls, native restore can close the gate to `00` and the
vendor PDL can leave it at `01`.

To compare `initial` restoration, first write and apply `core.gate=1`,
then carry into a second set that writes and applies `core.target=5` and
executes `iRunLoop -time 250ns`. Close the second set in Tessent with
`-network_end_state initial`. In native output use the same option on that
set and a 100 ns STIL timeplate. Both leave the gate open and emit a
three-cycle wait. The total cycle count can differ when the tools choose
different valid instructions.

For setup/end ownership, take the gate during the setup procedure and
attempt the dependent write in the end procedure. Compare an ordinary
procedure-scoped take, a persistent take, and a persistent take with
release during the end call. A port-only RTL stand-in checks ownership and
procedure expansion only. For TAP instruction ownership, hold BYPASS
across the set boundary and check that the conflicting IR mask excludes
both access opcodes. With the SliceTop access codes `0011` and `0100`, a
one on bit 2 permits `0100`, and a one on bit 3 blocks both.
[SliceTop fixture](../../../tests/cases/ours/pattern_generation/resources/slices.icl) · [Native lifecycle, STIL and rollback tests](../../../tests/src/pattern/test_pattern_sets.py)

### Repeated closed TAP routes

Generate 32 and 128 named sets on the same SliceTop model. In each set,
write `core.target=5`, apply, and wait 250 ns, with an initial reset on
open and initial-route restoration on close. Compare source and flat
model outputs and keep an open-route control that carries state. Count
loops and verify the restored instruction. Use an intervening different
payload and a reservation to check invalidation. The pinned regression
checks individual payloads, expected STIL loops and artifact retention.
[Runnable workload and timing command](../../tests/src/pattern/model-verification.md#compare-with-tessent-or-an-independent-model) · [Native regression](../../../tests/src/pattern/test_pattern_sets.py)

The recorded GCC 16.2.1 `-O2` x86-64 Linux run used an 890-byte ICL and
49-byte PDL. The 128-set closed-route dynamic runs took 4.80–5.03 s
with up to 117,940 KiB RSS. The equivalent pre-reuse run took 110.90 s
and 115,568 KiB. The PDL and STIL matched byte for byte. The open-route
control was 2.12 s before reuse and 2.27 s after reuse. These measurements
apply to that fixture. Tessent 2026.2 completed four matching closed-route
sets, choosing `0100` where native chose the equivalent `0011`. The
vendor PDL passed all eight cared IR comparisons in strict native replay.

### Held capture data on a derived scan clock

Run `test_derived_clock_samples_a_held_scan_register`,
`test_registered_clock_rejects_changing_capture_or_held_update` and
`test_cascaded_registered_clocks_preserve_capture_until_falling_edge` in
`test_modeled_scan_readback.py` with each generator. Check the sampled value
before update as well as the value committed at the trailing edge. An
independent Icarus edge model for the held-source case agrees on
`0011`, `0110`, `1100`, and `10x0`. Tessent 2026.2 rejects the direct
connection from a register bit to child TCK. Its diagnostic allows a parent
TCK port, an instance ToTCKPort or a constant. A derived-clock native
extension needs separate verification from IEEE behavioral forwarding.
[Model regression](../../../tests/src/pattern/test_modeled_scan_readback.py) · [Runnable Icarus control with root reset](#derived-tck-with-a-root-reset) · [IEEE 1687-2014 §§6.4.6.17–18](https://studylib.net/doc/27293768/1687-2014-1-)

### Child-block file loading

Create one ICL file declaring `Module Retained {}`, then the line
`//tessent_pragma child_block_beginning`, then `Module Child {}`. In
isolated Tessent Shell 2026.2 sessions compare ordinary `read_icl` with
`read_icl -skip_child_blocks`. Check that the first run loads both
`Retained` and `Child` and the second loads `Retained` only. Repeat the
second run with invalid syntax in the skipped block. In native CLI runs,
apply `--skip_child_block` or `--skip_child_blocks` to the selected ICL
entry and test ordered overrides.
[File-loading regression](../../../tests/src/pattern/test_icl_pattern_generation_main.py)
