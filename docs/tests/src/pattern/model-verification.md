# Verify a pattern model

Use the [generator manual](../../../src/pattern/pattern-generation.md) to identify the supported model. Build the required binaries from the repository root. Use the default audit for corpus inputs. For a design that needs companion files, check the configured hierarchy and replay. Record the actual inputs, tool version and direction of each comparison.

- [Default corpus and configured designs](#audit-the-default-model-corpus)
- [Tessent or an independent model](#compare-with-tessent-or-an-independent-model)
- [Clock and lifecycle checks](#clock-and-lifecycle-checks)
- [Routing and callback checks](#routing-and-callback-checks)
- [Reserved scan scheduling](#reserved-scan-scheduling)
- [Event ordering and independent checks](#event-ordering-and-independent-checks)

## Audit the default model corpus

Run `make model-corpus-check` from the repository root. The audit builds a
parser inventory, elaborates each accepted module with its default inputs,
serializes it to flat ICL, reloads it, and checks for canonical output.
Inspect `build/model_source_audit.json` for the per-module stage and
diagnostic. The audit writes `ok: false` when it starts and records success
only after both inventory steps pass. If another requested target fails
before the audit starts, Make may leave the previous report on disk.
A default elaboration failure occurs before flat serialization.

You can combine the audit with other build or test targets in one parallel
Make invocation. Make compiles the parser and model objects shared by the
audit and generator once.

```sh
make -j4 corpuscheck syntaxcheck build/icl-pattern-generation-static
```

### Reassemble the current Tessent sources

After `make model-corpus-check`, run
`python3 tests/src/pattern/test_tessent_icl_sources.py` from the repository root.
The [ordered regression](../../../../tests/src/pattern/test_tessent_icl_sources.py)
uses the module identities and order from the [EDA manifest](../../../../tests/cases/eda_sources.json).
It extracts individual definitions even when a fixture contains several
modules. It checks the root namespace assumption and checks each resulting
module list, including duplicate names, against the model inventory.

On 2026-12-20, 559 of the 561 module occurrences in the 120 current Tessent
sources serialized and reloaded canonically in their original source groups.
Each of the two `RESET_TDR.icl` examples needs its sibling `TDR_FOR_RESET.icl`.
With those bindings, all 561 passed. The test also checks each companion
when loaded with its parent. This checks elaboration and flat ICL.
See [PDL comparisons](../../tessent-oracle.md#whole-register-enum-comparisons)
for the separate scheduling results.

### Routes, callbacks and module selection

The cascaded one-hot example shows how to isolate a fixture declaration
error by comparing the exact source with a single change to the supplied
register and rerunning the inventory.
[Cascaded one-hot model comparison](../../../src/pattern/pattern-retargeting-references.md#ieee-cascaded-one-hot-model)

For [shared serial returns](../../../src/pattern/pattern-generation.md#shared-midpoint-and-final-returns),
`RawTemplate` follows each enabled contributor upstream through scalar
forwarding ports and aliases. Stop at storage or another group. Record each
enabled output once, reusing the cached terminal for shared wiring.
Only the outer Enable participates in contributor selection. `RawRoute`
checks all traversed Enables against the held state and records the actual
outputs for child access. A disabled intermediate output invalidates a
selected path but can remain disabled during bypass.

Run [the midpoint history test](../../../../tests/src/pattern/test_dynamic_child_prefix.py)
to compare seven physical returns with the final ordinary register reads,
then switch back to the midpoint with an ordinary grouped write. The masked
comparison counts one mismatch and clears status once. The
[root scan tests](../../../../tests/src/pattern/test_modeled_root_scan.py)
check disabled and unknown intermediate outputs, invalid selections and
`-stable` across a length change. Both suites run with each generator build.

When qualifying a callback declaration, run the model audit and the
`test_ieee_callback_example_replays_connected_endpoint` method in
`tests/src/pattern/test_modeled_data_readback.py` with each generator
binary. It checks procedure dispatch and actual endpoint notes through
source, flat and generated replay. The final comparison expects `0x3c`
and records the actual `0x3d` with one miscompare.
[Callback comparison](../../../src/pattern/pattern-retargeting-references.md#ieee-callback-register-comparison)

The instance example checks canonical replay of three wired client
interfaces and their broadcast declarations. Use the isolated vendor
variants to distinguish port membership, black-box load requirements
and namespace support.
[Instance and interface comparison](../../../src/pattern/pattern-retargeting-references.md#ieee-instance-and-client-interface-example)

The generator and TAP network elaborator keep the lookup explicitly
qualified after each top selection. The canonical name still determines
artifact names and PDL module binding. The CLI regression loads the two
IEEE namespace files together and checks `::ex1`, `ex1ns::ex1`, and
ambiguous `ex1`, including generated replay and output retention.
[Namespace comparison](../../../src/pattern/pattern-retargeting-references.md#qualified-root-module-selection)

### Standard TAP models

A standard TAP link that still references a child instance stops at
`serialize` in the default audit. Keep that result separate from configured
replay. The generator calls `ElaborateTapNetwork` with the source hierarchy
and BSDL before `SerializeIcl` writes the bound model. The replay test runs
source and generated PDL against both the source hierarchy and the bound
flat model. Its failure cases assert that missing BSDL, missing child
instances and missing reset wiring preserve previous PDL and flat ICL.

```sh
make pattern-flatten-check pattern-flatten-static-check
make model-corpus-check
python3 tests/src/pattern/test_tap_pdl_replay.py build/icl-pattern-generation
python3 tests/src/pattern/test_tap_pdl_replay.py build/icl-pattern-generation-static
```

For BSDL defaults and built-in data registers, run the [raw TAP tests](../../../../tests/src/pattern/test_raw_tap_builtin_dr.py) with both generator binaries using the [BSDL comparison commands](../../../src/pattern/pattern-retargeting-references.md#bsdl-register-and-opcode-variants).

[Modeled BSDL forms and Tessent results](../../../src/pattern/pattern-model-coverage.md#bsdl-and-tap-behavior)

The WarpTAP comparison isolates a rejected scan source and tests it in
both register range directions.
[Current corpus results](../../../src/pattern/pattern-retargeting-references.md#configured-standard-tap-corpus-replay) · [Configured TAP regression](../../../../tests/src/pattern/test_tap_pdl_replay.py) · [WarpTAP scan endpoint comparison](../../../src/pattern/pattern-retargeting-references.md#warptap-scan-output-endpoints)

## Compare with Tessent or an independent model

Use the same ordered ICL inputs, top, BSDL and PDL for both tools. Use the
[directional Tessent procedure](../../tessent-goldens.md#commands) to prepare
and run a vendor bundle or replay a vendor export. Record command acceptance,
ordered applies and cared comparisons for each direction. The fixtures and
logs should identify the Tessent release and the command context and mode.

For features unavailable in Tessent, use the applicable IEEE clauses to define
the expected behavior. Exercise them with independently known controls and
record the clause, inputs and results in the test or its comparison notes.

### Clock and lifecycle checks

- **Counted and elapsed TAP waits.** Use the [SliceTop ICL](../../../../tests/cases/ours/pattern_generation/resources/slices.icl)
  and [AccessProbe BSDL](../../../../tests/cases/ours/pattern_generation/access_link/simple.bsdl).
  The Tcl below uses these files under the names `slices.icl` and `simple.bsdl`.
  Run the native tool with the same files and a PDL program containing
  `iProcsForModule SliceTop`, `iReset`, and `iRunLoop 3 -tck` on separate lines.
  Compare the wait window after reset using waveform definitions and expanded
  loop counts. Check both TCK edges, held TMS and TRST, and any cared TDO after
  the wait. Repeat with `iRunLoop -time 250ns` and a distinct pattern set
  name. At the same 100 ns tester period, check for three cycles with TCK
  held low. [Single-TAP run and results](../../../src/pattern/pattern-retargeting-references.md#single-tap-wait-comparison-on-2026-12-09)

  ```tcl
  # Tessent patterns -ijtag, setup
  set_context patterns -ijtag
  read_icl slices.icl -force -bsdl_file simple.bsdl
  set_current_design SliceTop
  set_system_mode analysis
  # Tessent patterns -ijtag, analysis
  set_ijtag_retargeting_options -tck_period 100ns
  open_pattern_set counted -no_initial_ireset
  iReset
  iRunLoop 3 -tck
  close_pattern_set
  write_patterns tessent.pdl -pdl -pattern_sets counted
  write_patterns tessent.stil -stil -pattern_sets counted
  ```

  ```sh
  icl-pattern-generation --icl slices.icl --bsdl AccessProbe simple.bsdl \
    --pdl counted.pdl --output native.pdl --stil native.stil \
    --stil_timing 100 25 75 20
  ```
- **Modeled raw-scan waits.** Use the `raw_scan_tck_idle` source with its
  companion ICL and positive wait counts for the vendor run. Compare Tessent
  exports from source and normalized PDL, then replay locally on source and
  flat ICL. Verify the next capture and the remembered scan fill after idle.
  Keep the native zero-count no-op as a separate negative vendor control.
  [Fixture](../../../../tests/cases/ours/pattern_generation/raw_scan_tck_idle/README.md) · [Modeled idle cycles](../../../src/pattern/pattern-generation.md#tck-idle-cycles-in-modeled-raw-programs)
- **Elapsed waits with active TCK.** Compare a reset-only SliceTop pattern,
  a 250 ns elapsed wait and a three-cycle counted wait at 100 ns. In
  Tessent, declare TCK with `-pulse_always`. In native generation, set
  `--active_tck_period 100`. Check the pulse count and edge offsets after
  reset, replay the exported PDL on the original and flat ICL, and run the
  modeled rotation test to verify state changes and history.
  [Tessent and native procedure](../../../src/pattern/pattern-retargeting-references.md#active-tck-during-an-elapsed-wait)
- **Elapsed waits on independent TCKs.** Compare the reset-only and elapsed STIL
  files for the independent board. Decode each clock's edges within the
  common timeplate, check each rotating register, and replay the counted PDL on
  source and flat ICL.
  [Three-TAP Tessent comparison](../../../src/pattern/pattern-retargeting-references.md#elapsed-waits-on-an-independent-tck-group)
- **Pattern-set ownership in STIL.** Use the archived SliceTop inputs and
  `run.tcl` under `build/pattern-set-ownership-20261203/{carry,released,default}/`.
  Pass each workload with `--pattern_set first --no_initial_ireset --pdl first.pdl
  --pattern_set second --pdl second.pdl`. Add `--no_initial_ireset` before the
  second PDL file for the carry and released cases. For STIL, use a 100 ns
  default timeplate. Compare the held-gate rejection, target load, and reset
  boundary. Inspect the final gate value in each export. To check initial
  restoration, write and apply `core.gate=1` in the first set, then carry
  into a second set that writes and applies `core.target=5` and runs
  `iRunLoop -time 250ns`. In Tessent patterns -ijtag / analysis, close
  the second set with `close_pattern_set -network_end_state initial` and
  export both sets in order. In native PDL, add `--network_end_state initial`
  to the second set.
  [Comparison results](../../../src/pattern/pattern-retargeting-references.md#pattern-lifecycle-in-stil)
- **Repeated closed TAP routes.** Use the same SliceTop ICL and AccessProbe
  BSDL. From the repository root, run the 32-set workload below with each
  generator build. Increase `count` to 128 for the larger case. Compare the
  two outputs byte for byte. Repeat with the debug ICL in place of the source
  ICL and BSDL. To compare with Tessent, run each `open_pattern_set repeat_N`
  with its default reset, execute the same three PDL commands, and use
  `close_pattern_set -network_end_state initial`. Compare the target writes,
  gate values, wait durations and restored instruction. The fixture maps two
  instructions to the same scan interface.
  [Measured workload](../../../src/pattern/pattern-retargeting-references.md#repeated-closed-tap-routes)

  Scheduler checkpoints share immutable plan entries. Match scheduler state
  separately from TAP execution state because the two track reset and control
  events separately. Reuse replays the serial scans before publishing the
  stored fill and checks that the final TAP state and recorded vectors match.

  ```bash
  count=32
  work=$(mktemp -d)
  printf '%s\n' 'iWrite core.target 5' 'iApply' 'iRunLoop -time 250ns' > "$work/access.pdl"
  options=()
  for ((i=0; i<count; i++))
  do
      options+=(--pattern_set "repeat_$i" --network_end_state initial --pdl "$work/access.pdl")
  done
  model=tests/cases/ours/pattern_generation
  /usr/bin/time -f 'seconds=%e peak_rss_kib=%M' \
      build/icl-pattern-generation --icl "$model/resources/slices.icl" \
      --bsdl AccessProbe "$model/access_link/simple.bsdl" "${options[@]}" \
      --output "$work/out.pdl" --stil "$work/out.stil" \
      --stil_timing 100 25 75 20 --debug
  ```

### Routing and callback checks

- **Mixed instruction preparation and raw data.** Run
  `python3 tests/src/pattern/test_raw_tap_dr_scan.py build/icl-pattern-generation`
  and repeat with the static executable. The shared queue guard checks that
  all ordinary operands resolve to the bound instruction register and that
  the last writes cover it with known bits. Generation and modeled readback
  apply the instruction before resolving the data route. STIL also checks
  that preparation produced one instruction scan. Compare the grouped and
  split forms and replay the Tessent export with `--physical_pdl`.
  [Comparison inputs and procedure](../../../src/pattern/pattern-retargeting-references.md#ordinary-instruction-preparation-and-raw-data-scan-in-one-apply)
- **Serial TAP cascades.** Run `test_raw_board_tap.py` with both generator
  builds. Compare source, flat and generated outputs and decode cared bits
  by TDO pin name. Check which clocks pulse on midpoint and final-return
  scans. Decode one common-period scan with unequal offsets and check each
  clock edge and return strobe. For negative controls, change a cared bit,
  make one downstream rise coincide with its predecessor's fall, or give
  two active clocks different periods. The previous outputs must survive.
  [Tessent procedure and results](../../../src/pattern/pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)
- **Fixed mux callback routes.** Run
  `test_downstream_write_callbacks.py` with each generator build. Compare
  automatic and explicit callback requests on literal and wired selectors.
  Check the invocation count, argument bits, and modeled endpoint on
  source, flat ICL, and generated replay. Change a wildcarded input
  during the callback. Check coverage across overlapping codes in one row
  and across rows with the same source. Remove a code or change the polarity
  or order of a compatible row's bits, and use a callback that raises an
  error if invoked. Check that the previous outputs survive.
  For rows that share only part of the source, verify a PDL write slice and
  a sliced ICL `WriteDataSource`. Check the callback argument and observe the
  endpoint with its unrequested bits initialized.
  Compare a full-word mask with the write slice. After queuing the masked
  write and before applying it, call `iGetReadData` on a previously completed
  endpoint read. Then verify the new value and the native fill of an independent
  port. Include a callback that applies a read before resetting the caller's
  pending write.
  For a selector forwarded through child `DataOutPort` connections, compare
  against its equivalent literal selector. Check inversion and range direction.
  Use an output with a disabled enable and a runtime input as negative controls.
  [IEEE selector test](../../../src/pattern/pattern-retargeting-references.md#forwarded-child-selector-test)
  [Literal comparison](../../../src/pattern/pattern-retargeting-references.md#fixed-data-mux-write-callback-comparison) · [Wired comparison](../../../src/pattern/pattern-retargeting-references.md#wired-data-mux-selector-comparison) · [Partially decoded comparison](../../../src/pattern/pattern-retargeting-references.md#partially-decoded-data-mux-selector-comparison) · [Multiple-code comparison](../../../src/pattern/pattern-retargeting-references.md#multiple-codes-in-a-data-mux-row) · [Identical-source row comparison](../../../src/pattern/pattern-retargeting-references.md#data-mux-rows-with-identical-sources) · [Slice comparison](../../../src/pattern/pattern-retargeting-references.md#data-mux-slices-with-shared-callback-bits) · [Mask comparison](../../../src/pattern/pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)
- **Shared tester TDI.** Use the same raw program on the separate-input
  and shared-input boards and compare cared bits by selected interface.
  Check the pulse clocks and timeplates and then repeat on flat ICL.
  Run the peer-reset and active-low Test-Logic-Reset controls in both builds.
  [Comparison procedure](../../../src/pattern/pattern-retargeting-references.md#shared-tester-tdi-comparison)
- **Shared tester TMS.** Repeat the independent-board comparison with the
  TMS pins joined, first with separate TDI and then with common TDI. Check
  each controller's mode at its own rising edge and all selected TDO strobes.
  [Comparison procedure](../../../src/pattern/pattern-retargeting-references.md#shared-tester-tms-comparison)
- **Child-block skipping and alias boundaries.** In Tessent setup, apply
  `read_icl -skip_child_blocks` to the selected ICL loads in their original
  order. Compare the retained module definitions and confirm that a separately
  loaded child binds to the retained parent. For aliases, compare a legal child
  output alias, an alias of a child register used by PDL, and a hardware consumer
  of that wrapper. Record the rejection stage for each tool. The Tessent Shell
  Reference Manual v2023.4 gives the option in `Command_ReadIcl_idb38248e2.html`
  and the pragma in `Command_ReadDesign_id931fa10b.html`.
  [Native child-block test](../../../../tests/src/pattern/test_icl_pattern_generation_main.py) · [Child-block usage](../../../../README.md#generate-pdl-patterns) · [Alias comparison](../../../src/pattern/pattern-generation.md#alias-instance-boundaries)
- **Decimal constant width.** Run `make pattern-expression-check` and
  compare the adjacent inputs with Python's arbitrary-precision integers.
  `python3 -c 'print((10**315652).bit_length(), (10**315653).bit_length())'`
  reports 1,048,574 and 1,048,577 bits. The native test checks the first
  value and rejects the second at the 1,048,576-bit cap.
  [Native expression test](../../../../tests/src/pattern/pattern_expression_test.cc)

### Reserved scan scheduling

Run these checks from the repository root. The
[`--reserved-search` selector](../../../../tests/src/pattern/pattern_scheduler_test.cc)
runs five scheduler test functions. It exits silently on success. The
Python checks exercise the generator through public PDL.

```sh
set -eo pipefail
make -s build/pattern_scheduler_test build/icl-pattern-generation
build/pattern_scheduler_test --reserved-search
python3 tests/src/pattern/test_hidden_client_events.py build/icl-pattern-generation
python3 tests/src/pattern/test_hidden_scan_events.py build/icl-pattern-generation
python3 tests/src/pattern/test_multiple_tap_scheduling.py build/icl-pattern-generation MultipleTaps.test_selection_resets_pending_capture MultipleTaps.test_hidden_hold_with_peer MultipleTaps.test_shared_tdi_hidden_hold MultipleTaps.test_reserved_peer_keeps_replay_length MultipleTaps.test_hidden_hold_with_composite_peer
python3 tests/src/pattern/test_independent_tap_phases.py build/icl-pattern-generation IndependentTapPhases.test_hidden_hold_during_peer_ir
python3 tests/src/pattern/test_shared_scan_inputs.py build/icl-pattern-generation SharedScanInputs.test_reserved_inverted_input
python3 tests/src/pattern/test_raw_board_tap.py build/icl-pattern-generation RawBoardTap.test_shared_tdi_grouped_logical_scans
```

`TestRawTapIrScans` checks that automatic setup cannot change
`tap.INSTRUCTION[0]` from the held IDCODE bit `0` to the IJTAG_ON bit
`1`. Check that all endpoints survive rejection. The controls cover
same-value updates, masks, a released bit and an authorized write.

`TestMixedPreparationRollback` checks a grouped instruction and data
read. Selecting the data register asserts its reset before capture.
Rejection must preserve observation history `0110`, data `1011` and
instruction `0010`. An independent instruction retry succeeds. The
[multi-TAP generator check](../../../../tests/src/pattern/test_multiple_tap_scheduling.py)
compares that reset connection with direct TRST and checks that failed
generation leaves the previous output intact.

`TestHiddenClientEvents` and `TestHiddenScanState` compare an independent
shift model with concrete edge replay. Each row requires one scan for the
gate write after setup. Serial inputs are listed earliest bit first.
Shift counts exclude TAP navigation.

| Route and target capture | Visible shifts | Shifts with hold | Serial input | Final gate and held target |
| --- | ---: | ---: | --- | --- |
| Standalone client | 2 | 6 | `000001` | `10`, `0000` |
| Two client lanes | 4 | 6 | `000001` and `000000` | `10`, `0000` with the peer also at `0000` |
| TAP, four bits, omitted capture | 2 | 6 | `111100` | `00`, `1111` |
| TAP, four bits, fixed capture | 2 | 3 | `100` | `00`, `1111` |
| TAP, 32 bits, omitted capture | 2 | 34 | 32 ones then `00` | `00`, 32 ones |
| TAP, 32 bits, fixed capture | 2 | 32 | 30 ones then `00` | `00`, 32 ones |

`TestHiddenReservations` enumerates the possible captures for each
chosen stream. With only the low two target bits held at `11`, six clocks
are sufficient. With target `1011` and tail `10` held, require eight
clocks of `01110100`. For a self-capturing gate at `10`, require five
clocks of `10100` and compare `01xxx` in time order. A wrong expectation
must change the comparison status while the observed gate remains `10`.

The [client](../../../../tests/src/pattern/test_hidden_client_events.py)
and [TAP](../../../../tests/src/pattern/test_hidden_scan_events.py) tests
compare source, flattened ICL and generated PDL. The TAP cases also run
modeled readback. For the [nonuniform target example](../../../src/pattern/pattern-generation.md#hidden-serial-storage-events),
require byte-identical PDL and STIL with 41 vectors in each run. Losing
the reservation on replay drops the four shifts that restore `1011`.
With self-capture and a simultaneous gate read, the corresponding
40-vector case checks the exact five input and comparison bits.
The eight-bit peer case compares all STIL vectors after the peer
switches to an instruction scan. A second case uses a three-bit register
and a four-bit register on the peer to exercise the full selected length.

The [optional edge driver](../../../../tests/src/pattern/hidden_scan_oracle.sv)
uses the unmodified `ScanRegister` from
[Honza255/icl_parser at 333f8bc7](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/tests/test_icls/benchmarks_conv/HDL/Verilog/test_icl_syntax_5.sv).
Set `REFERENCE` to that file and `TMPDIR` to a private directory.
The driver connects a gate, a target and a tail. The final scan bypasses
the target and tail on SO while both still shift and update. The driver
checks protected storage after both clock edges.

```sh
iverilog -g2012 -s hidden_scan_oracle -o "$TMPDIR/oracle" "$REFERENCE" tests/src/pattern/hidden_scan_oracle.sv
vvp "$TMPDIR/oracle"
```

Expect the gate to finish at `00` in all four cases. The target finishes
at `1011`, `0011`, `1011` and `1011` respectively. Only case 2 protects
the tail, which must remain `10`.

### Event ordering and independent checks

- **Independent timing checks.** Decode STIL vector repeats and apply the
  resulting pin events to the controller RTL and the source and flat ICL
  models. Check state at both clock edges and change a cared comparison to
  confirm the replay detects it. [Timed RTL procedure](../../../src/pattern/pattern-generation.md#timed-rtl-reference-for-independent-taps) · [STIL compiler and fixture](../../../src/pattern/pattern-generation.md#stil-vectors-for-independent-tck-rates)
- **Independent stationary waits.** After the scheduler verifies scan
  ownership and TCK isolation, it checks one rising and one falling phase
  on a trial copy. Both phases must retain modeled state and held values
  apart from the clock levels. Run the independent TAP history and raw
  board STIL tests to verify source, flat, and generated replay. The
  changing-peer and coupled-clock cases check output preservation.
  [Clock-low wait comparison](../../../src/pattern/pattern-retargeting-references.md#clock-low-elapsed-waits-on-independent-tcks)
- **Timed active waits.** Resolve the CLI timeplates
  to root TCK node IDs after elaboration. Generation, named phases and
  modeled readback pass this profile through `SystemClocks::WaitActiveTck`.
  The decimal duration parser rounds the minimum up to whole nanoseconds.
  `RoundTimedTckWait` uses GCD reductions to compute the common cycle
  boundary and checks the shared period and duration for overflow. `TimedIdle`
  checks the rounded aggregate pulse budget before creating events, then
  advances a trial TAP execution by timestamp. Falling edges precede
  rising edges at shared timestamps. The scheduler checks reserved values
  across every transition. STIL emits the resulting fixed clock levels
  over each interval. Commit the trial and emit the original elapsed
  command after a successful wait. Independent TAPs with one effective
  period retain counted replay. Capture coupling selects timed replay
  when the caller provides per-pin profiles, including at a common period.
  [Reproduction, model checks and vendor comparison](../../../src/pattern/pattern-retargeting-references.md#unequal-period-elapsed-wait)
- **Capture-coupled waits.** For timestamped waits, check that the root
  clock domains separate after removing scan-register `CaptureSource`
  edges from the dependency graph. Restore those edges to identify groups
  of coupled clocks. For coincident edges within a group, replay each
  ordering from the state before that timestamp and compare with grouped
  replay. Include reset and control events from that timestamp in the
  comparison and check reservations after each transition. The wait
  budget counts pulses and extra trial edge evaluations. Check the cost
  before enumerating the orders. Counted waits in physical PDL or STIL
  modes, clock-low waits, and retimed concurrent STIL scans retain strict
  clock isolation checks.
  [Edge-order checks and vendor comparison](../../../src/pattern/pattern-retargeting-references.md#capture-coupled-elapsed-waits)
- **Simultaneous IR and DR applies.** Mixed `-together` groups select the
  phase for each TAP. The IR path starts with TMS `1100` and the DR path
  uses `0100` to align capture and the final update edge. Track the IR
  TAPs in `ScanStep` and check actual capture, ownership, and held state
  during concrete replay. TAPs sharing TMS need the same phase choices.
  [Operation and vendor comparison](../../../src/pattern/pattern-generation.md#independent-ir-and-dr-phases-across-taps)
- **Derived scan clocks.** Export the held source from
  `ModeledScanReadback.held_register_clock_source("1'b0")` in the standalone
  replay test. The Tessent patterns -ijtag setup check reads the ICL and
  selects `Chains`. Remove the unused `ClockForward` module, `ClockMux gate`,
  and `forwarded` instance to isolate the derived connection diagnostic.
  For an independent edge check, drive the parent update value through
  `8, 0, 8, 0, 8, 0`. Hold `6` at the first rising child edge, change
  it to `12` before the first falling edge, and then to `10x0` before the
  third rising edge. The child starting at `3` observes `0011` before the
  first falling edge, then `0110`, `1100`, and `10x0` after the falls.
  [Held capture comparison](../../../src/pattern/pattern-retargeting-references.md#held-capture-data-on-a-derived-scan-clock) · [Independent root reset comparison](../../../src/pattern/pattern-retargeting-references.md#derived-tck-with-a-root-reset)
