# IJTAG pattern generator handoff

Updated 2026-12-21. The four [original regressions](#closed-regressions)
and the follow-up defects from `0851f698` have regression tests.
The follow-up covers caller pin releases, deferred operand diagnostics,
dependent reset invariants, feedback settling and wide sparse merges.
The next pass began at `1a52cf14`. See the
[remaining acceptance coverage](#4-remaining-acceptance-coverage).
Check `git status -sb`, `git diff` and `git diff --cached` before continuing.
Preserve local edits.

## Scope and invariants

- Follow [G1–G6](../requirements.md#pattern-generator) and
  [L3](../requirements.md#l3-reference-authority). Use only IEEE 1687-2014
  and then Tessent for external evidence. Preserve strict
  IEEE checks and the default external dialects. Do not keep interfaces,
  aliases or readers solely for older repository versions.
- Only model signals represented by ICL and PDL. Honor existing BSDL
  bindings for standard AccessLinks. Exclude HDL, device qualification
  and instrument algorithms. A signal name alone never proves how to
  release a reset or select a target.
- Main PDL must release local resets in dependency order and establish
  selection for the transfer. Follow modeled polarity. Use the required
  control writes and applies without inserting another `iReset` for a
  local release. Reuse a release until an effective operation reasserts
  the reset. Preserve explicit operations, pending reads, reservations,
  unrelated state and the ordered scan stream.
- `--only_release_local_reset PATH` preserves procedure bodies and inserts
  prerequisites at safe caller boundaries. Omit route-only setup from this
  output. Keep `--local_reset_structure` as the independent JSON option.
  The [reassertion report](../src/pattern/pattern-generation.md#local-reset-reassertion-report)
  must identify the reset, instance, module, effective bit change, file,
  line, procedure, command and apply site, with or without the rewrite.
  A read, held load or superseded write alone cannot justify a second
  release. Keep previous outputs intact on failure.

## Remaining software work

The following order prioritizes the user's local reset workflow. Track
each result in the [investigation queue](tessent-ijtag-access.md#remaining-software-investigations).
The [coverage matrix](../src/pattern/pattern-model-coverage.md) records
current support. The [backlog](../src/pattern/remaining-work.md) gives
the detailed acceptance criteria. Treat untested combinations as questions
until a small example demonstrates the behavior.

### 1. Pin-controlled local reset in the caller rewrite

**Fixed in `259a13fc`, `d2ab3b50` and `a9f26208`.** Reproduced in both baseline builds. Use the `pin.icl` model and seven PDL lines
in [Generator.test_reset_report_primary_pin](../../tests/src/pattern/test_icl_pattern_generation_main.py).
Append these two lines to `pin.pdl` after the apply of `iWrite enable 0`.

```tcl
iWrite child.r 1
iApply
```

From the fixture directory, with `gen` set to the absolute binary path, run

```sh
"$gen" --icl pin.icl --pdl pin.pdl --output main.pdl \
  --only_release_local_reset released.pdl
```

On the baseline the main pattern restored `enable=1` before the second
child write. The caller file remained byte-identical to the input.
Now `released.pdl` contains `iWrite enable 0b1` and `iApply` after line 7,
before the dependent access. No extra `iReset` appears. The report
identifies `child.rst`, the effective write on line 6 and apply on line 7.

The six [pin release regressions](../../tests/src/pattern/test_icl_pattern_generation_main.py)
check the caller text directly. A pending read stays with its original
apply. Only the required pin slice changes. An explicit release inside a
call can serve the later access. When the call releases only one of
several controls, the caller supplies the missing slices. This also holds
when a single reset needs two pin bits and the procedure supplies one
through an apply or `iState`. Reassertion followed by access inside the same
call can leave no safe insertion site. Rejection preserves the
pattern, report, caller file and flat ICL.

`Generator.test_repeated_pin_write` repeats an explicit pin write in two
separate applies. The second zero previously failed with an unexpressible
scan. The second one produced an unrelated write to `child.r`. Both
commands must remain pin writes. A held value alone creates no report.

### 2. Pending operations across procedure replacement

**Fixed in `c7b2a9c2`.** [TestSequentialDefinitions](../../tests/src/pattern/pattern_runtime_test.cc)
and [Generator.test_pending_redefinition](../../tests/src/pattern/test_icl_pattern_generation_main.py)
leave a read and write pending across a definition change. The old
call still operates on `a.r` and the next on `b.r`. Waits of three and two
use `root(1)` and `root(0)` respectively. Split and joined replay agree.
With a read pending, a four-bit write of 31 previously reported only
the later apply. A bad read or write now identifies the line 3 operand,
the call on line 7 and the apply on line 4 of the continuation or line
11 of the combined source.

### 3. Ownership, reachability and reset events

- [Clock reservations](../../tests/src/pattern/test_system_clocks.py)
  passed the indexed, forwarded merge case before and after the changes.
  The root retains the held frequency until release.
- **Fixed in `d7963940` and `5f6e7568`.** The [dependent selection example](tessent-ijtag-access.md#selection-after-reset)
  now fails strict binding before scheduling. A controllable source
  reaches the target in two applies. The proof shares only established
  facts and keeps the existing time and work limits.
- [Finite event checks](../src/pattern/remaining-work.md#scan-topology-and-controller-events)
  compare fixed fanout, unequal raw lanes and feedback pulse histories
  against short independent calculations. Arbitrary overlap with switched
  returns and independent updates remains unqualified.

### 4. Remaining acceptance coverage

The [backlog](../src/pattern/remaining-work.md) separates the supported
examples from open cases. The [reserved merge](tessent-ijtag-access.md#reserved-sparse-merge)
reproduced a solver timeout under load at 640 branches. The fix in
`e49ed6ca` passed through 1,024 with the same wait and target values.
The [feedback case](tessent-ijtag-access.md#selection-after-reset) that
needed explicit enable assumptions now schedules in one apply.

The follow-up reproduced these limits on `1a52cf14`. Each named test
below includes replay or a negative control. Keep the original
[selection enumeration](tessent-ijtag-access.md#selection-after-reset)
and [contention procedure](tessent-ijtag-access.md#contended-multi-tap-runs)
when extending the checks.

| Area | Reproduction and current result | Remaining boundary |
| --- | --- | --- |
| Selection | `44d13b4e` rejects a target requiring two equal copies to differ. Four of 24 two-bit cases are unreachable. | More general sequential relationships need separate proofs. |
| Scan | `c3085704` handles a fixed mux before shared storage or named-chain readback. | A repeated interface port is invalid. Switched overlapping paths still need per-edge ownership. |
| Scheduling | `e6f3ce9c` resolves the contended 16- and 32-TAP fixtures. The [mixed IR/DR checks](tessent-ijtag-access.md#mixed-tap-scheduling) cover a four-TAP setup and a 256-bit update. | Keep per-tick modeling for unproved controls and joint optimization for unresolved cost tradeoffs. |
| Time | `0cc22f88` checks elapsed waits with enabled data registers, transient holds and unequal periods. | Order-dependent coincident events still reject. Frequency ratios alone cannot establish phase. |
| Callbacks | `e431f358` handles waited logical client and TAP callbacks, including a nested call and reset cancellation. | Keep rejection for cycles, physical callbacks and unresolved prerequisites. |
| Primary reads | `eee56ad0` reads the top bit of a 4,096-bit mirror without driving pins. The other 4,095 bits stay unknown in read history. | Variable routes and required pin changes still need a solver. |

Check wider competing routes and state correlations across independently
enabled registers. Keep negative controls for shared raw returns,
unsupported clock ordering and cyclic callbacks. Use the supplied ordered
libraries and configured models for corpus checks.
The [live comparisons](tessent-ijtag-access.md#live-tessent-comparisons-on-2026-12-20)
record the six areas above. The original multi-link jobs crashed during
Tessent elaboration. Callback and unnamed shared-return models failed
before PDL execution. Keep those cases separate from successful controls.
Tester timing and device observations are outside software acceptance.

The [binding follow-up](tessent-ijtag-access.md#binding-and-timing-controls)
started at `ae16087c`. The comparison harness now binds every listed
entity and verifies timing and capture settings (`40912957`). Physical
replay now resolves a unique BSDL-bound owner on a board (`e97e02a7`).
Use the [serial export](tessent-ijtag-access.md#bound-tap-replay) for
the four-apply check. The successful serial control leaves direct
multi-entity import and simultaneous writes open. Keep explicit selects
on the two shared paths and use a supplied period for stateful waits.
No clock period or conflicting event order can be inferred from the wait
duration alone.

## Closed regressions

The four examples below retain their original numbering for links from
the [queue](tessent-ijtag-access.md#strict-generator-follow-up). They
describe the pre-fix failures on `8f604cb9`. Use the current expectations
to detect regressions. Keep the five archived compatibility requests and
their strict ranged-enum diagnostics intact.

## Reproduction setup

Run from the repository root. Use the [build guide](../src/pattern/pattern-generation.md#build-and-run)
if the binary is missing or stale. Use a fresh temporary directory per
experiment to avoid mistaking old output for a successful run.

```sh
gen="$PWD/build/icl-pattern-generation"
work=$(mktemp -d /tmp/ijtag-review.XXXXXXXX)
```

Save this model as `$work/model.icl` for findings 1, 2 and 4. For finding 3
use the replacement model in that section. Save each PDL example as
`$work/input.pdl` with a final newline.

```icl
Module Leaf {
  ScanInPort si; ResetPort rst;
  SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
  ScanRegister value[3:0] {ScanInSource si; CaptureSource value; ResetValue 4'b0;}
  ScanOutPort so {Source value[0];}
  ScanInterface client {Port si; Port sel; Port ce; Port se; Port ue; Port ck; Port so;}
}
Module Chains {
  ScanInPort si; ResetPort rst;
  SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
  ScanRegister release {ScanInSource si; CaptureSource release; ResetValue 1'b0;}
  DataMux local_rst SelectedBy release {1'b0: 1'b1; 1'b1: rst;}
  Instance a Of Leaf {
    InputPort si=release; InputPort rst=local_rst; InputPort sel=sel;
    InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;
  }
  ScanOutPort so {Source a.so;}
  ScanInterface client {Port si; Port sel; Port ce; Port se; Port ue; Port ck; Port so;}
}
```

```sh
"$gen" --strict-ieee --icl "$work/model.icl" --pdl "$work/input.pdl" \
  --output "$work/main.pdl"
```

The model starts with `release=0` after reset. This forces `a.rst=1`.
Writing `release=1` and applying it lets `a.rst` follow the deasserted
parent reset. Only then can the next apply load `a.value`.

## 1. Dynamic initial declaration

```tcl
set args {1 -version STD_1687_2014}
iPDLLevel {*}$args
iProcsForModule Chains
iReset
```

**Before the fix** — Exit 0, with `iReset` inside the generated procedure.
Splitting the input after `set args` and supplying the files in order also
succeeds. Replacing the first two lines with the literal
`iPDLLevel 1 -version STD_1687_2014` gives exit 2 and
`iReset requires an iProc`. The output wrapper hides the invalid source
placement. A computed command name (`set op iPDLLevel` followed by
`$op 1 -version STD_1687_2014`) also reproduces the bypass.

IEEE 1687-2014 §7.9.3(b), printed p. 159 / PDF p. 173, governs the first
PDL command and subsequent level changes. §7.9.9(b), p. 164 / PDF p. 178,
requires reset within a procedure associated with the target. L7 also
requires the initial declaration to be literal.

**Current result** — Strict mode rejects the executed dynamic initial
version, including split files and computed names. See
[VersionedPdl.test_dynamic_initial_version](../../tests/src/pattern/test_icl_pattern_generation_main.py).

**Regression checks** — Reject a dynamically established first version in strict
mode, including with the reset removed. Test both file layouts, computed
command names and a declaration inside an executed Tcl conditional.
Report the originating file and leave existing outputs untouched. Preserve
unversioned fragment behavior, inactive Tcl branches, and legal Tcl
switches after a literal level-1 declaration. Keep K04 and the existing
joined/split tests passing.

## 2. Nonfatal failure message

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iProc start {} { iReset; iSetFail "alert"; iWrite a.value 7; iApply }
iCall start
```

**Before the fix** — Exit 2 with `transaction scheduling is not implemented for
iSetFail`. Adding `-quit` after `"alert"` aborts with `iSetFail: alert`
and the caller location, as intended.

IEEE 1687-2014 §8.4.4, p. 188 / PDF p. 202, describes a message to the
controlling program separate from miscompare status. Rule (a) mandates
aborting on `-quit`. See [GeneratorProfile.test_set_fail](../../tests/src/pattern/test_pattern_netlist.py).

**Current result** — Nonfatal messages appear once on stdout and once in
the optional log. The original operation continues.

**Regression checks** — Report the message once,
preserve the comparison count and continue with reset release and the
requested write. Keep the level-1 command out of level-0 PDL. Check retries,
reset-only verification and modeled readback for duplicate reporting.
Keep the abort, caller context and publication safeguards for `-quit`.

## 3. Selection after reset

Use this ICL instead of the scan model.

```icl
Module Chains {
 DataInPort en; DataInPort data;
 DataRegister ctrl {WriteDataSource en; WriteEnSource en; ResetValue 1'b1;}
 DataRegister target {WriteDataSource data; WriteEnSource ~ctrl; ResetValue 1'b0;}
 DataOutPort q {Source target;}
}
```

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iProc start {} { iReset; iNote -comment "probe" }
iCall start
```

**Before the fix** — The reset and note pass strict binding. Replace the procedure
with the following and keep the same header and call.

```tcl
iProc start {} { iReset; iWrite target 1; iApply }
```

Before the fix, the write failed with `cannot justify primary-input write
requirements within the scan budget`. Changing only the first register
to `WriteDataSource data;` makes the write succeed in two applies.

The original `ctrl` resets to 1. With `en=0` it holds. With `en=1` it
loads 1. Thus `~ctrl` never enables the target after reset. In the positive
control, `data=0` with `en=1` can load 0 first.

IEEE 1687-2014 §6.4.9(o), p. 120 / PDF p. 134, requires independent
selection. The original single-state check in
[CheckIndependentSelections](../../src/pattern/pattern_symbolic.cc)
could accept `ctrl=0, en=0`.

**Current result** — Strict binding rejects the invariant on both source
and flat ICL. The reachable control still works in two applies. See
[GeneratorProfile.test_selection_after_reset](../../tests/src/pattern/test_pattern_netlist.py).

**Regression checks** — Detect provably impossible control states such as this
invariant. Distinguish a proof of impossibility from a bounded search that
ran out of work. Keep the reachable control, existing independent decoders
and compatibility behavior. Bound solver cost and retain the direct-input
fast path. Check the same behavior on the flat model.

## 4. Reset and access inside one call

Restore the scan model.

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iProc start {} { iReset; iWrite a.value 7; iApply }
iCall start
```

**Current behavior** — Main generation succeeds. It applies `release=1` before
loading `a.value=7` and retains the release. Add
`--only_release_local_reset "$work/released.pdl"` to the same command and it exits 2
with a diagnostic naming the reset, target and caller. The following
equivalent sequence succeeds with both outputs.

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iProc init {} { iReset }
iProc configure {} { iWrite a.value 7; iApply }
iCall init
iCall configure
```

The rewrite inserts `iWrite release 0b1` and `iApply` between the calls.
Before the single call, the internal reset would undo those writes.
After it, the requested access has already happened. Under the
[caller-only contract](../requirements.md#local-reset-tdr-release) there
is no safe insertion point.

**Regression checks** — Preserve the successful main-only result. For the
combined request, keep rejection and identify the reset, the affected
target and the caller when this cause is known. Preserve prior files.
Do not edit procedure bodies, drop the reset or silently publish partial
output. Check the split-call control and the nested gated case in
[GeneratorProfile](../../tests/src/pattern/test_pattern_netlist.py).
See the [scheduler](../../src/pattern/pattern_scheduler.cc) and
[rewrite verification](../../src/pattern/icl_pattern_generation_main.cc).

## Verification and handoff

From the repository root, [build both generators](../src/pattern/pattern-generation.md#build-and-run)
if missing or stale. The focused check covers the original regressions,
the follow-up fixes, timing, callbacks and the primary pin budget.

```sh
set -eo pipefail
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  echo "$gen"
  python3 -B tests/src/pattern/test_icl_pattern_generation_main.py "$gen" \
    VersionedPdl.test_dynamic_initial_version Generator.test_release_only_option_and_replay \
    Generator.test_reset_reassertion_report Generator.test_reset_reassertion_ignores_holds \
    Generator.test_reset_report_primary_pin Generator.test_pin_release_rewrite Generator.test_repeated_pin_write \
    Generator.test_pin_release_before_register Generator.test_pin_release_before_pending_read \
    Generator.test_pin_release_partial_call Generator.test_pin_release_partial_control \
    Generator.test_pin_release_inside_call_and_reservation Generator.test_pending_redefinition
  python3 -B tests/src/pattern/test_pattern_netlist.py "$gen" \
    GeneratorProfile.test_set_fail GeneratorProfile.test_selection_after_reset \
    GeneratorProfile.test_dependent_selection GeneratorProfile.test_correlated_selection \
    GeneratorProfile.test_reset_inside_call GeneratorProfile.test_last_reset_inside_call
  python3 -B tests/src/pattern/test_system_clocks.py "$gen" \
    SystemClocks.test_merged_calls_preserve_taken_clock_frequency
  python3 -B tests/src/pattern/test_fixed_scan_fanout.py "$gen" FixedScanFanout.test_fixed_mux
  python3 -B tests/src/pattern/test_modeled_parallel_raw.py "$gen" ModeledParallelRaw.test_fixed_mux
  python3 -B tests/src/pattern/test_multiple_tap_scheduling.py "$gen" \
    MultipleTaps.test_multiple_tap_scale MultipleTaps.test_elapsed_data_register \
    MultipleTaps.test_physical_replay_of_serial_bound_taps \
    MultipleTaps.test_physical_peer_retains_reserved_value \
    MultipleTaps.test_callback_endpoint_after_tap_wait \
    MultipleTaps.test_coincident_data_feedback_preserves_output
  python3 -B tests/src/pattern/test_raw_board_tap.py "$gen" \
    RawBoardTap.test_tessent_distinct_clock_exports
  python3 -B tests/src/pattern/test_callback_endpoint_readback.py "$gen" \
    CallbackEndpointReadback.test_write_callback_tck
  python3 -B tests/src/pattern/test_ordinary_read_scope.py "$gen" \
    OrdinaryReadScope.test_fixed_primary_read_at_pin_budget
done
python3 -B tests/src/test_ieee1687.py --build build --group K04
```

The [2026-12-20 qualification](tessent-ijtag-access.md#modeled-ijtag-qualification)
passed 2,041 tests in 103 scripts per build, 11,240 IEEE checks, seven
offline goldens and the original 81 directional round trips.
At `e97e02a7` both builds passed 2,045 generator tests across 103 scripts
without skips, 11,240 IEEE checks, seven legacy
goldens and [114 directional checks](tessent-goldens.md#binding-and-timing-controls).
See the [new timing measurements](tessent-ijtag-access.md#binding-regression-measurements).
The focused command now covers 31 tests per build and 134 K04 checks. See the
[contention results](tessent-ijtag-access.md#contended-multi-tap-runs)
before assessing scalability. The project coverage gate remains open.
The follow-up used Tessent Shell 2026.2. No hardware ran.

For each change, reproduce the gap first and keep a passing control. Check
the actual output, then replay generated PDL against the original model
and source PDL against flat ICL. Compare bytes and independently check
control order, readback and final state. On failure, verify seeded output,
debug, rewrite and report files survive. Run affected native checks,
both generator suites, full IEEE and offline Tessent checks using the
[dynamic](tessent-ijtag-access.md#verification-commands) and
[static](tessent-ijtag-access.md#static-verification) instructions.
Rerun resource-sensitive failures in isolation at the original limits.
Record commands, results, open questions and unavailable checks in the
queue. Refresh this handoff when priorities or evidence change.
