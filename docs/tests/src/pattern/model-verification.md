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
runs six scheduler test functions. It exits silently on success. The
Python checks exercise the generator through public PDL.

```sh
set -eo pipefail
make -s build/pattern_scheduler_test build/icl-pattern-generation
build/pattern_scheduler_test --reserved-search
python3 tests/src/pattern/test_hidden_client_events.py build/icl-pattern-generation
python3 tests/src/pattern/test_hidden_scan_events.py build/icl-pattern-generation
python3 tests/src/pattern/test_multiple_tap_scheduling.py build/icl-pattern-generation MultipleTaps.test_selection_resets_pending_capture MultipleTaps.test_hidden_hold_with_peer MultipleTaps.test_shared_tdi_hidden_hold MultipleTaps.test_shared_hidden_clocks MultipleTaps.test_shared_selector_clocks MultipleTaps.test_reserved_peer_keeps_replay_length MultipleTaps.test_hidden_hold_with_composite_peer
python3 tests/src/pattern/test_multiple_tap_scheduling.py build/icl-pattern-generation MultipleTaps.test_shared_tdi_setup_from_reset MultipleTaps.test_shared_tdi_partial_setup MultipleTaps.test_shared_tdi_parks_unrequested_owner
python3 tests/src/pattern/test_independent_tap_phases.py build/icl-pattern-generation IndependentTapPhases.test_hidden_hold_during_peer_ir
python3 tests/src/pattern/test_shared_scan_inputs.py build/icl-pattern-generation SharedScanInputs.test_reserved_inverted_input
python3 tests/src/pattern/test_raw_board_tap.py build/icl-pattern-generation RawBoardTap.test_shared_tdi_grouped_logical_scans RawBoardTap.test_shared_tdi_isolated_logical_writes
python3 tests/src/pattern/test_raw_board_tap.py build/icl-pattern-generation RawBoardTap.test_shared_tdi_setup_preserves_read_origin RawBoardTap.test_shared_tdi_logical_compare_is_not_a_precondition
python3 tests/src/pattern/test_dynamic_opaque_routes.py build/icl-pattern-generation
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
| TAP, 1,024 bits, fixed capture | 2 | 1,024 | 1,022 ones then `00` | `00`, 1,024 ones |

`TestHiddenReservations` enumerates the possible captures for each
chosen stream. With only the low two target bits held at `11`, six clocks
are sufficient. With target `1011` and tail `10` held, require eight
clocks of `01110100`. For a self-capturing gate at `10`, require five
clocks of `10100` and compare `01xxx` in time order. A wrong expectation
must change the comparison status while the observed gate remains `10`.

For capture `111110xx`, require gate `00`, target `1111` and tail `11`.
The Python check enumerates all two- and three-bit inputs for all four
unknown assignments. Only `100` works across all assignments. Check
ascending indices, inverted input to the tail and partial masks separately.
The opaque-child case first seeds the stable payload `0xa6` and closes
the child. Reopening it must shift only `11011`. The next parent read
must use the retained payload in `1101101100101`. Check the original
child comparison history before making another named child scan.

For a 1,024-bit target, check the four instruction shifts, two gate
shifts and 1,026 data shifts for a write of 5 from reset. Compare the
compact Shift-DR replay against individual edges with `SameState`.
The wide hold checks the exact STIL input and reconstructed storage.
Inverting or disabling the wide link forces the per-edge work limit.
Require the old output to survive that rejection. Repeat the wide write
from reset with four 256-bit registers to exercise plan reuse.
The mixed tests check a primary write,
end-state restoration, a conflicting reservation and client capture and
update overrides.

For a local timing comparison, use the wide hold fixture above with
width 256, a two-bit gate capturing `11`, target capture `256'b1010`
and an all-ones target assumption. Run the dynamic generator in three
fresh processes with GNU time. With GCC 16.2.1 at `-O2` on a Ryzen 7
H 260, median elapsed time fell from 2.31 s at `58a5e625` to 0.04 s.
Median peak RSS fell from 307 to 75 MiB. In a second comparison under
concurrent load the original hit a solver limit once in three attempts.
The updated generator finished all three within 0.05 s. Use the bit
streams and replay checks as the portable acceptance criteria.

On shared TDI, check automatic and partial instruction setup, parked
peer clocks and the third unrequested TAP. Allow independent writes of
9 and 6. Under `iApply -together`, verify four shifts on each clock
in six slots with one capture and one update. Check the physical
drives and replayed reads. Reject mismatched active clock timing.
With a captured 6 and expected 5, logical generation must retain the
comparison. Modeled readback reports a difference mask of `0011`.
STIL export must identify the TDO mismatch and retain the old files.

The [shared instruction and subset cases](../../../../tests/src/pattern/test_multiple_tap_scheduling.py)
check a common opcode of 4, separate opcodes of 3 and 5, and a held
low IR bit. The selector cases use 4, 2 and 6 shifts. For peer values
0 and 2, check final streams `101000` and `101010`. For peer
5, check six shifts on TCK0 and three on TCK1. Hold the low selector
bit at zero to force rollback, then release it and compare the retry
with a fresh scheduler. In the subset case, TCK1 pulses once
for reset release and stays low during both instruction scans and
the joint data update. Also check an end-state override of 9 followed
by restoration to 8 and a held-bit conflict.

Run `MultipleTaps.test_shared_open_selector_writes` with the two-bit gate
already at `01`. Opposite halves at width 256 need 510 greedy shift slots.
At width 500 the 998-slot greedy drive exceeds the event budget. Check
the 751-slot replacement with 502 local shifts on TCK0 and 500 on TCK1,
both with and without an explicit write retaining the gate. A matching
suffix takes 502 coincident shifts. Include 19 setup vectors and five
frame transitions in the totals.

Run `MultipleTaps.test_shared_resolved_selector_writes` on the same
500-bit model. Check 751 slots for a low-half write, X upper bits
and two disjoint slices. A compatible low-half write takes 502 slots.
Disagreement in the required fill takes 750 slots. Closing the gate
at the joint update takes 752 slots. Check both payloads and the final
gate word in regenerated PDL and the local shifts in STIL.

Run `MultipleTaps.test_shared_selector_fill` with nonzero prior fill.
Compare reversed slices, X positions and overlapping writes against
their explicit whole-word equivalents. For the 16-bit low-byte case,
an omitted gate permits 18 coincident shifts. Writing the gate back
to `01` needs 19 slots.

Sweep peer values 0 through 7 with the two-bit gate, the three-bit
selector and the bypassed register held at 11. Check the
[clock masks](../../../src/pattern/pattern-retargeting-references.md#shared-tester-tdi-comparison)
and repeat with the seven-bit peer at 20 and 22. Compare source and
flattened ICL with regenerated PDL. For timed cases, seed the held
register with a real write and count that write exactly once.
Reject `iState` in STIL mode and preserve both output files.

Run `MultipleTaps.test_shared_partial_hidden_clocks` for single-bit,
contiguous and split reservations. Check the exact slices on both
sides of the apply, the local TDI subsequences and masked TDO samples.
The native test checks a held mask of `101x` against a stored `1011`.
With storage `101x` and peer `000`, the retry must load `1010`.
A mismatched reservation must fail without changing state.
Run `MultipleTaps.test_shared_hidden_peer_fill` to check logical replay
with unknown, unreserved bits. For `xxx1` and peer `111`, the native
test checks the six-slot drive `111000`, clock masks `111111` and
`111000`, and final hidden word `0111`.

Move the rising edge from 25 to 35 ns on parked TCK1, then on active
TCK2. Only the latter must block the subset. With implicit instruction
setup, keep the low bit of TAP 1's IR at zero and compare STIL after
regeneration. The instruction must remain 4. With a gate capture of
`01` and hidden capture of `0100`, two setup shifts would load `0101`
before the peer update. Reject that selector trial.

For two, three and five nested two-bit selectors, check setup lengths
2, 4 and so on up to twice the depth. The final scan takes 8, 10 or
14 shifts. Compare a lone write of 5 with the same write paired with
2. Reject an unknown intermediate selection. With two gates
and a five-bit peer, verify local streams `10101010` and `00001`. For a three-TAP group, restore TAP 1 to 8 before TAPs
0 and 2 jointly load 9. A peer that captures the original 9 before
restoration must report `1111` against 6. Check that a failed trial
publishes no read samples.

Give both TAPs a low-bit default of zero and jointly load 9. Next
write 9 to one TAP with `-together`, or read its stored 9. Check
both owner orders. A separate cleanup apply can restore both owners
to 8 too soon. Regenerated PDL must repeat the original STIL. Repeat
the dependent read with a two-bit register ahead of the read target
and check that its shift data stays in the physical scan.

For a direct subset with unequal widths, compare the
[physical input sequences](../../../src/pattern/pattern-retargeting-references.md#shared-tester-tdi-comparison)
in both lane orders. Check that short reads use the first samples,
mask trailing clocks and preserve the requested slice. Vary input
and output inversion independently.

Run `MultipleTaps.test_shared_shift_budget` with the third TAP parked.
Check the existing 17-slot scan at width 8 and the 572-slot retry at
width 380. At width 450, expand each bit of `001011` and `110110` into
75 copies in shift order and append two zero prefix bits to each stream.
Check 602 slots, 452 pulses per active lane and one common update.
Disjoint all-one and all-zero payloads at that width must still hit
the work limit and preserve the last PDL and STIL files.

Run `MultipleTaps.test_shared_group_shift_budget` with all three TAPs
active. Repeat either stream on the third TAP, repeat the first on the
second TAP, then use `001101` for a distinct third stream. Expand each
bit 75 times and append the two prefix bits as above. Require 602 shift
slots, 452 pulses per lane and 619 total vectors. With an all-one third
payload, 450 ones and 227 zeros cannot fit the 653 available shifts.
Check the work limit and verify both previous files remain unchanged.

For a chain where c1 captures c0 and c0 captures c2, verify the
access order c1, c0, c2 and all original observations. The 17-owner
fixture uses one common instruction frame and 17 data frames for
165 STIL vectors including reset. For mutual captures, check one
common data scan with matching 9s and a separate read with unchanged
fill for independent writes of 9 and 6. Check independent shift
pulses for the required group and an `AccessTogether` alias. Mask
unclocked samples and raise TMS on each lane's last local shift.
Retry after a late failure and compare with a fresh scheduler. For two readers
of a peer with a pending default, require two observations of 9,
two zero difference masks and restoration to 8. Compare source,
flattened ICL and regenerated PDL waveforms byte for byte.
Repeat with four owners. While TAP 3 awaits restoration, read TAP 1
before the alias on TAPs 0 and 2 writes 9. Test both unchanged fill
and an independent write of 6 on TAP 1. Neither may join the alias
update on replay.

After restoration, repeat the two reads and check that both see 8.
Repeat from reset with both expecting zero. On an `AccessTogether`
alias, read both zeros together before independent writes of 9 and 6.
For a joint alias write of two 9s with a third writer, check 30 vectors
when that writer loads 6 and 21 when it also loads 9.

For the [six-bit lane and mutual pairs](../../../src/pattern/pattern-retargeting-references.md#shared-tester-tdi-comparison),
check the physical TDI sequence and the prefix slice at its offset
after the four data samples. Include output inversion, a late
comparison failure, and a retry with the third TAP parked. Keep
inferred transit fill out of the logical writes. Replay a two-owner
alias with zero and nonzero prefix fill. Repeat the alias write with
an explicit prefix and a third independent writer, both with and
without a fourth parked TAP.

In the five-owner order test, c0 enables cross-capture between c1
and c2. Seed c3 and c4 with 6. Each alias must read `00000110`
with a zero difference mask before loading `0x99` and `0x11`.
The enabling write must occur last in either request order. With
c0 already enabled in a previous apply, keep its clock parked in
the final frame. Check TDI `10010` and alternating masks `11110`
and `11101` on the four active clocks. Repeat with a conflicting
hold and verify the failed attempt publishes no observations.
Extend the fixture to eight owners and read a third alias on TAPs
5 and 6 before writing 9 and 6 separately. A retry must preserve
the unchanged-fill read and both writes before the five-slot frame.

Write a two-owner alias with `0x96` alongside four independent writes
of 7. The shared order search must finish within its retry limit.
On three owners, first load 9 on the idle peer with a default of
zero on bit 0. Write the alias with and without `-together`. Read back
9, 6 and 8 with zero differences in both cases.

For a 16-bit selector, check that the setup loads `0xA5A5` in one
frame. For two visible gates feeding an AND, check that each loads
`01` on the same scan. Repeat with either gate already set to `01`.
With a three-bit gate opened by `101`, a
peer load of 6 can close it with final stream `1010011`. A hold
on the low zero must prevent opening. A hold on the middle zero
must allow it. Reusing an active instruction of 3 or 4 takes one
IR write and 40 vectors including reset. With a peer writing 6
independently check 58 vectors. With a compatible joint peer
writing 5 check at most 50.

For zero capture with a dense hold of 1, require 1538, 2050 and
4098 shifts at target widths 1536, 2048 and 4096. Repeat without
reserving the upper 16 bits. A captured 1 at index 3071 of the
4096-bit target reduces the stream to 3071 zeros. The native test
also places an unknown next to a mask boundary to disqualify the
otherwise matching shift.

For sparse capture at widths 256, 1024 and 2048, hold the low target
bit at 1. A single captured 1 at index `3 * width / 4 - 1` reaches that
position after 191, 767 and 1535 zero shifts respectively. The native
test checks the entire stream and requires a full load when capture
is unknown. The [opaque route tests](../../../../tests/src/pattern/test_dynamic_opaque_routes.py)
also exercise 1024- and 2048-bit children. Expect one parent shift
or `11011` with hidden `1011` held, then check stable child fill and
named history after reopening. Enabling a bypassed child's CSU must
block the short proof and leave the previous output intact.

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

Expect the gate to finish at `00` in all five cases. The target finishes
at `1011`, `0011`, `1011`, `1011` and `1111` respectively. Cases 2 and 4
protect the tail, which must remain `10` and `11` respectively.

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
