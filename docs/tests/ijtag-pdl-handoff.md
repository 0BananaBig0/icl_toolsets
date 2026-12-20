# IJTAG pattern generator follow-up

Reviewed on 2026-12-20 in `/home/banana/cpp_workspace/icl-format` on
`master`, HEAD `bb13cdf1`, **including uncommitted changes**. Start from
this working tree. Check `git status -sb` and `git diff` before editing.
Checking out the commit alone loses the generator and requirements changes
under review. The commands below use the current reset option spelling.

| Priority | Finding | Classification |
| --- | --- | --- |
| 1 | [A dynamic initial declaration bypasses strict reset validation](#1-dynamic-initial-declaration) | Confirmed strict-mode defect |
| 2 | [A nonfatal failure message stops generation](#2-nonfatal-failure-message) | Unsupported level-1 behavior |
| 3 | [A register enable depends on an impossible stored value](#3-selection-after-reset) | Incomplete reachability check |
| 4 | [One call resets and accesses a target](#4-reset-and-access-inside-one-call) | Caller-only rewrite limitation. Preserve safe rejection |

## Background and scope

The user wants a tool that reads ordered ICL and PDL, retargets the
requested accesses and emits replayable level-0 PDL. The main pattern must
release local-reset TDRs in dependency order and establish the scan route
before the target operation. Infer reset polarity and dependencies from ICL.
Preserve pending reads, user ordering, unrelated state and reservations.
The optional `--only_release_local_reset` output preserves the user's procedure text
and inserts prerequisite reset writes at caller sites. It omits writes
whose only purpose is opening the scan path.

The [requirements](../requirements.md#pattern-generator) G1–G5 and
[L7](../requirements.md#l7-pdl-validation) govern this work. Preserve
default compatibility and strict IEEE 1687-2014 behavior. Stay within
ICL/PDL and modeled IJTAG access through instrument interfaces. Exclude
HDL inputs, hardware qualification and LBIST, MBIST, EDT, OCC or other
instrument algorithms.

The [five archived Tessent cases](tessent-ijtag-access.md) already match
their compatibility hashes. The original ranged enum comparisons remain
strict errors. Prior work added a versioned `generated_pattern` procedure,
standalone replay, ordered stream checks and a symbolic check for independent
DataRegister selection. Keep those results and the existing nested reset
regression. This review checked specific follow-ups against the dynamic
binary. It did not rerun live Tessent or certify the full standard.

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

**Observed** — Exit 0, with `iReset` inside the generated procedure.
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

[VersionedInput and the runtime](../../src/pattern/pattern_runtime.cc)
classify the source by the literal command name and word count. The
two-word expansion falls through to fragment handling. At execution,
the version can be present while `strict_source_` remains false.
Trace `ValidateVersionedStream`, `Runtime::Execute`, the executed
`iPDLLevel` handler and the reset guard.

**Acceptance** — Reject a dynamically established first version in strict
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

**Observed** — Exit 2 with `transaction scheduling is not implemented for
iSetFail`. Adding `-quit` after `"alert"` aborts with `iSetFail: alert`
and the caller location, as intended.

IEEE 1687-2014 §8.4.4, p. 188 / PDF p. 202, describes a message to the
controlling program separate from miscompare status. Rule (a) mandates
aborting on `-quit`. The [runtime](../../src/pattern/pattern_runtime.cc)
already handles that branch. The nonfatal form reaches the unsupported
operation path in [Generate](../../src/pattern/icl_pattern_generation_main.cc).

**Acceptance** — Define the CLI reporting channel for the nonfatal message.
An existing diagnostic stream is one option. Report the message once,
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

**Observed** — The reset and note pass strict binding. Replace the procedure
with the following and keep the same header and call.

```tcl
iProc start {} { iReset; iWrite target 1; iApply }
```

The write fails with `cannot justify primary-input write requirements within
the scan budget`. Changing only the first register to `WriteDataSource data;`
makes the write succeed in two applies.

The original `ctrl` resets to 1. With `en=0` it holds. With `en=1` it
loads 1. Thus `~ctrl` never enables the target after reset. In the positive
control, `data=0` with `en=1` can load 0 first.

IEEE 1687-2014 §6.4.9(o), p. 120 / PDF p. 134, requires independent
selection. [CheckIndependentSelections](../../src/pattern/pattern_symbolic.cc)
treats stored bits as independent variables at one instant. The assignment
`ctrl=0, en=0` satisfies that check. The scheduler rejects the actual
write. No incorrect write was emitted. The standard does not specify a
particular proof algorithm or diagnostic stage.

**Acceptance** — Detect provably impossible control states such as this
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

**Observed** — Main generation succeeds. It applies `release=1` before
loading `a.value=7` and retains the release. Add
`--only_release_local_reset "$work/released.pdl"` to the same command and it exits 2
with `local-reset requirements cannot be released together before this
write/call`. The following equivalent sequence succeeds with both outputs.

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
is no safe insertion point. This is a diagnostic and regression task.
No IEEE rule requires a source-preserving rewrite to succeed here.

**Acceptance** — Preserve the successful main-only result. For the
combined request, keep rejection and identify the reset, the affected
target and the caller when this cause is known. Preserve prior files.
Do not edit procedure bodies, drop the reset or silently publish partial
output. Check the split-call control and the nested gated case in
[GeneratorProfile](../../tests/src/pattern/test_pattern_netlist.py).
See the [scheduler](../../src/pattern/pattern_scheduler.cc) and
[rewrite verification](../../src/pattern/icl_pattern_generation_main.cc).

## Verification and handoff

Add failing regressions before implementation. Start with the existing
classes and the IEEE level-switch group.

```sh
python3 -B tests/src/pattern/test_icl_pattern_generation_main.py "$gen" VersionedPdl
python3 -B tests/src/pattern/test_pattern_netlist.py "$gen" GeneratorProfile
python3 -B tests/src/test_ieee1687.py --build build --group K04
```

**Baseline before fixes** — All 23 VersionedPdl tests, 59 GeneratorProfile
tests and 134 K04 checks passed. The author also ran the examples from
this file against the same binary and reproduced the four observations.
The existing suites therefore need new cases to distinguish these outcomes.

For successful controls, replay generated PDL against the original model
and original PDL against the flat model. Compare bytes and independently
check reset order and target state. For failures, seed existing output
files and check that their bytes survive. Run the affected runtime tests,
pattern regressions, full IEEE checks and offline Tessent checks before
closing items in the [investigation queue](tessent-ijtag-access.md).
Record exact commands and any unrun suites.

Other software coverage targets remain in the
[backlog](../src/pattern/remaining-work.md), including pending operations
across procedure replacements, overlapping scan routes and feedback-driven
reset events. Those entries were not independently reproduced in this review.
