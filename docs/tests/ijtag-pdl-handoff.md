# IJTAG pattern generator handoff

Updated 2026-12-20 in `/home/banana/cpp_workspace/icl-format`. The four
[original findings](#closed-regressions) are closed. Start with the
[remaining software work](#remaining-software-work).

At review, `master` was at `18f27e78`. The reset report and compatibility
cleanup are merged in `1338a99d` and `6bb40567`. The repository-wide policy
in [requirements](../requirements.md#repository-compatibility-policy) and
this handoff were working-tree edits. Run `git status -sb`, `git diff` and
`git diff --cached` first. Use the current checkout and preserve local edits.

## Scope and invariants

- Follow [G1–G6](../requirements.md#pattern-generator) and
  [L3](../requirements.md#l3-reference-authority). Reference priority is
  IEEE 1687-2014, Tessent, Synopsys, then open-source tools. Preserve strict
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

**Reproduced in both builds.** Use the `pin.icl` model and seven PDL lines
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

The main pattern restores `enable=1` before the second child write.
`main.rpt` identifies `child.rst`, `pin.pdl:6` and its apply on line 7.
`released.pdl` is byte-identical to the input. This is the documented
[register-only boundary](../src/pattern/pattern-generation.md#local-reset-output)
of the caller rewrite. Regenerating the main pattern can hide the omission.

Compare the rewrite with [G3](../requirements.md#local-reset-tdr-release)
for a writable modeled pin. Test the caller text directly. Where a release
is required and safe, place it after reassertion and before the dependent
access. Check both polarities, a repeat without reassertion, an explicit
user release, a held reservation, pending reads and an unsafe same-call
boundary. Keep the report tied to the effective user command. Do not
synthesize controls outside the model or edit procedure bodies.

### 2. Pending operations across procedure replacement

Extend [TestSequentialDefinitions](../../tests/src/pattern/pattern_runtime_test.cc)
and [Generator.test_reset_and_ordered_redefinition](../../tests/src/pattern/test_icl_pattern_generation_main.py).
Both existing examples apply before replacement. Leave a read or write
pending across the file boundary, replace the definition, then apply.
Check the original target, caller prefix, clock and origin, subsequent
calls to the new definition, warning locations, error handling and replay.
Compare joined and ordered split inputs.

### 3. Ownership, reachability and reset events

- Start with [clock reservations](../../tests/src/pattern/test_system_clocks.py).
  The nested scalar merge already preserves the held frequency. Check
  indexed or forwarded clocks across ownership changes and release.
- Extend [selection proofs](tessent-ijtag-access.md#selection-cost) to
  dependent multi-step states. Pair unreachable cases with reachable
  controls. Keep bounded search exhaustion distinct from impossibility.
- Check [overlapping routes and controller events](../src/pattern/remaining-work.md#scan-topology-and-controller-events).
  For ordinary and raw scans verify shared storage, shift counts, single
  update ownership and return selection. For feedback-driven resets check
  pre-edge samples, post-edge state and transient assertions. Use a small
  independent state model where feasible.

### 4. Remaining acceptance coverage

Work through the remaining software rows in the backlog, including
multi-file binding, time and clock modeling, callback/readback history,
opaque routes, configured corpus replay and scheduling scale. Recheck the
[640-branch solver variability](../src/pattern/remaining-work.md#ownership-and-scheduling-scale)
under controlled load. Record evidence and unresolved coverage gaps.
Separate missing companion inputs, live vendor evidence, tester timing
and physical measurements from executable software work. Keep the
[device queue](tessent-ijtag-access.md#device-evidence-follow-up) open
where evidence is unavailable.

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
if missing or stale. This focused check passed on 2026-12-20 with 10 tests
per build and 134 K04 checks. It covers the original regressions, reset
reporting and the scalar clock merge. The extended pin example above
was checked separately.

```sh
set -eo pipefail
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  echo "$gen"
  python3 -B tests/src/pattern/test_icl_pattern_generation_main.py "$gen" \
    VersionedPdl.test_dynamic_initial_version Generator.test_release_only_option_and_replay \
    Generator.test_reset_reassertion_report Generator.test_reset_reassertion_ignores_holds \
    Generator.test_reset_report_primary_pin
  python3 -B tests/src/pattern/test_pattern_netlist.py "$gen" \
    GeneratorProfile.test_set_fail GeneratorProfile.test_selection_after_reset \
    GeneratorProfile.test_reset_inside_call GeneratorProfile.test_last_reset_inside_call
  python3 -B tests/src/pattern/test_system_clocks.py "$gen" \
    SystemClocks.test_merged_calls_preserve_taken_clock_frequency
done
python3 -B tests/src/test_ieee1687.py --build build --group K04
```

The [last full generator run](tessent-ijtag-access.md#compatibility-cleanup)
passed 2,022 tests in 103 scripts per build, 11,240 IEEE checks, seven offline
goldens and 81 directional round trips. These are historical results.
No live vendor tools ran during this handoff.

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
