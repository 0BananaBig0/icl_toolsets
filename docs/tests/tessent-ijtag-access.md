# Full-chip IJTAG access queue

All five compatibility requests passed direct generation and reverse replay
in both builds on 2026-12-20. The [corpus manifest](../../tests/cases/eda_sources.json)
identifies each original ICL. The [Tessent procedure](tessent-oracle.md#full-chip-lbist-requests)
identifies the archived 2026.2 requests and exports.

| Case | Original ICL SHA-256 | Direct | Reverse | Physical |
| --- | --- | --- | --- | --- |
| `test_2_cpu_top` | `7f61d3821c033dbc1b0166419e7e7e46dc8c20b782e74cd7babacd213796c1d9` | Generated | 5 applies match | 5 applies match |
| `test_4_cpu_top` | `511cad61810124b8e13b598cba638d1142e91cc128a1b2f77133c5d2e3728c44` | Generated | 5 applies match | 5 applies match |
| `test_73_piccpu` | `3533e9ea760238fee45e864cbbbd77d2e0014161b73e2529db225e4fec1ca826` | Generated | 4 applies match | No TAP |
| `test_74_piccpu` | `a7433089cf943a5eed57e58b0d40db00082c1b694c7f42c736aedce8067e51fe` | Generated | 4 applies match | No TAP |
| `test_76_piccpu` | `7f233e40b5b2f42af531ef0c3ee7487392717a4d977eb39f7b3b9c7d790b9d66` | Generated | 4 applies match | No TAP |

Each request resets the network, opens the SRI, endpoint and control SIBs
in sequence, then loads `001` into the selected `bist_setup`. The vendor
requests compare its preceding capture with `000`. PIC shifts 2, 8, 15
and 25 bits. Its top is a scan client. At the first apply (export line 10)
`--physical_pdl` requires an exact TAP capture, shift and update sequence.
A physical test would need the enclosing TAP, opcode and port bindings.
No instrument behavior or hardware response was verified.

## Remaining software investigations

Follow the [handoff priorities](ijtag-pdl-handoff.md#remaining-software-work).
The investigations started at `0851f698` and `1a52cf14`. See the handoff for
reproduction steps and the distinction between software and device evidence.

| Area | Status and next check |
| --- | --- |
| Pin-controlled reset | The [extended pin case](ijtag-pdl-handoff.md#1-pin-controlled-local-reset-in-the-caller-rewrite) now inserts the missing release. Check both polarities, pending reads, partial releases, protected slices, pin-to-register order and unsafe calls with the six `Generator.test_pin_release_*` cases. |
| Ordered definitions | Fixed deferred operand diagnostics in `c7b2a9c2`. [Joined and split calls](ijtag-pdl-handoff.md#2-pending-operations-across-procedure-replacement) retain their bindings, original error context and later apply location. |
| Ownership and selection | The [indexed clock](../src/pattern/remaining-work.md#indexed-clock-and-resource-operations) retained its divider until release. Strict binding handles dependent invariants in `d7963940` and feedback pairs in `5f6e7568`. General sequential reachability remains open. |
| Sparse scheduling | [Reserved](#reserved-sparse-merge), [competing](#competing-sparse-merges) and [overlapping](#overlapping-sparse-merges) merges include [sixteen disjoint pairs](#sparse-merges-through-sixteen-writes) and [eight triangles with ownership controls](#eight-triangles-and-ownership-reconfiguration) at 1,024 branches. |
| Fixed scan muxes | At `1a52cf14` even a constant selector blocked shared storage and parallel raw chains. Both `test_fixed_mux` cases now replay fixed returns. A complete table with identical sources also qualifies. The [named switched example](#binding-and-timing-controls) now has reverse evidence. Overlapping raw scans and missing codes still reject. |
| Multi-TAP scheduling | [Common-phase proofs](#common-phase-proofs) cover 16 and 32 lanes under contention. [Mixed TAP scheduling](#mixed-tap-scheduling) covers implicit IR setup and wide simultaneous writes. Choices without a proof of optimality retain joint optimization. |
| Active data updates | `MultipleTaps.test_elapsed_data_register` replays 250 ns with two 100 ns roots or 100 and 200 ns roots. The baseline rejected both. Timed replay checks intermediate holds and shares the counted-cycle fill rules. Coincident edges must agree on state and event history. |
| Callback waits | A nested write callback can wait on a bound client or a logical TAP and read actual endpoints. The baseline excluded these histories. `test_write_callback_tck` checks a canceled write, the surviving wait and masked storage. `test_callback_endpoint_after_tap_wait` observes both the endpoint and a rotating TAP register. |
| Wide primary read | `OrdinaryReadScope.test_fixed_primary_read_at_pin_budget` reads one bit of a 4,096-bit mirror. Both original builds exhausted the primary-input solver under load. Fixed read routes now try a frame without drives first. The output keeps the other 4,095 bits unknown and contains no `iWrite`. |
| Bound TAPs | [Physical replay](#bound-tap-replay) rejected serial register operations on BSDL-bound peers. The generator now accepts a single isolated owner. Tessent still rejects the combined BSDL input. |
| Broader coverage | [Finite event checks](../src/pattern/remaining-work.md#scan-topology-and-controller-events) cover fixed fanout, disjoint raw lanes and a feedback pulse. Switched overlaps and arbitrary event ordering still need proof. Track device evidence separately. |

To reproduce the wide read, run
`python3 -B tests/src/pattern/test_ordinary_read_scope.py "$gen" OrdinaryReadScope.test_fixed_primary_read_at_pin_budget`.
The first 4,096-bit request under concurrent load failed in both builds
with `primary-input solver resource limit reached`. With `eee56ad0` the
same source took 0.25 s / 110,608 KiB dynamic and 0.24 s / 111,268 KiB
static. These measurements cover one generator invocation. The regression
also checks read history after replay.

## Binding and timing controls

On 2026-12-20 Tessent Shell 2026.2 ran 49 additional pattern jobs.
It exported 35 procedures and reported 14 errors without a crash.
The total includes two repeated jobs prepared for certification.
[The offline suite](tessent-goldens.md#binding-and-timing-controls)
retains 12 matching directions. Three comparisons still differed in the
qualification batch. Two re-exports added reads and one kept an elapsed
wait. The checks compare the supplied and returned PDL in each direction.
For the AccessLink and callback rules see IEEE 1687-2014 §§6.4.17 and
6.4.9(w–z) (callback namespace and arguments, printed p. 121, PDF p. 135).
The Tessent 2023.4 reference topics are `read_icl`,
`set_ijtag_retargeting_options` and the IJTAG manual's ICL/PDL limitations.
The observations below use the 2026.2 executable.

- **Shared scan paths.** IEEE 1687-2014 §6.4.16 specifies scan interfaces
  for handoff. Naming the returns without assigning usable controls
  failed. A common select for both failed with ICL137. With separate
  selects the fixed return replayed in two applies. The switched return
  used three, first setting `a[0]` to select the path through `b`.
  Tessent's default re-export added constant captures. With
  `-compare_constant_capture_values off` both re-exports matched and
  retained the explicit reads. The named disjoint controls agreed too.
- **Elapsed time.** Under §7.9.17(d) the requested interval is a minimum.
  At 100 ns per TCK the local client emits three cycles for 250 ns.
  Tessent accepted this counted output. It retained elapsed time when
  given the original PDL, including with `-pulse_tck_in_time_loops` set
  to either `on` or `off`. Keep the two forms distinct in reverse replay.
- **Callback endpoints.** The read-only and write-only callback probes
  both failed at `read_icl`. Replacing the callback with inactive write
  storage allowed import but changed the apply groups. `DoubleReset`
  checks the concrete endpoint sequence. Both resets occur in the source.
  This control gives no evidence for callback expansion inside Tessent.

### Bound TAP replay

At `ae16087c` the local harness passed only one entity from a shared
BSDL file. The explicit two-link probes failed before Tessent with
`no BSDL model loaded for entity ProbeB`. Supplying both names fixed
preparation. The implicit-reset variant still fails because the reset
connection is missing. Reproduce with
`python3 -B tests/tests/test_tessent_roundtrip.py RoundTrips.test_multiple_tap_manifests_bind_all_entities`.

In Tessent, `TapSecond` requested only `Probe1` from a file starting
with `Probe0`. Tessent reported that the entity names differed.
`TapSecondSplit` passed using the second entity alone. `TapList` treated
a list as one filename and `TapRepeat` rejected the second option.
The separate `SecondEntity` control used the original `ProbeB` definition
alone and passed both directions.

For a two-controller control we asked Tessent to expand each link
separately with `write_icl`. We combined the two exported controllers
under `MultiTapTop`, retained one common cell definition and TCK, and
gave each lane a named interface and its own TMS and TRST. This model
omits BSDL provenance attributes. Tessent could not place both writes
in the last scan load on `ExpandedPair` or `ExpandedForward`. With plain
`iApply`, `ExpandedPlain` exported two instruction scans interleaved with
two data scans. Direct multi-link import and the simultaneous request
remain unresolved.

Reopen the vendor import and simultaneous-access cases when a documented
command or a reproducible export accepts the same inputs. Keep per-entity
bindings and `-together` intact. Revisit callback interoperability when a
tool release accepts the declarations. Preserve logical endpoint replay in
the meantime. Compare elapsed and counted waits separately unless the
model establishes equivalent histories. A missing clock, storage element
or sampling rule needs new model evidence. None of these observations
justifies a proprietary substitute or a weaker IEEE check.

The [unchanged export](../../tests/cases/ours/pattern_generation/multiple_taps/expanded_pair.pdl)
failed on its first apply in both local builds before `e97e02a7`.
The scheduler restricted owner lookup to exported or inserted controllers.
With `--physical_pdl` the original unexpanded BSDL model now matches all
four groups in `pdl_pattern_trace --apply-groups MultiTapTop`. Logical
scheduling can add peer operations. This cross-model control is separate
from the 114 offline comparisons.

```sh
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  python3 -B tests/src/pattern/test_multiple_tap_scheduling.py "$gen" \
    MultipleTaps.test_physical_replay_of_serial_bound_taps \
    MultipleTaps.test_physical_peer_retains_reserved_value
done
```

Under the [EDA run root](#reproduction-records), inspect
`run_20261220_bindings/logs/tessent`. The first five batches
(`bindings`, `controls`, `isolated`, `expanded`, `paired`) have logs and
`test_<case>/` directories there. The `qualified`, `selected` and
`ordered` jobs use `<batch>/<direction>/test_<case>/`. The first two
extra capture controls used the comparison harness (`selected`). We
reran them with the direction and source hashes recorded before
execution (`ordered`). Each batch has an archive in `out/tessent`.

### Binding regression measurements

At `e97e02a7` both builds passed the native scheduler, runtime, flatten
and symbolic checks. All five [compatibility requests](#full-chip-compatibility)
preserved both output files on strict rejection and reproduced the
generated PDL on flat-model and generated-input replay.

With nine pattern workers, `IndependentTapPhases` exhausted the solver
on the four-TAP implicit setup and the two-TAP 256-bit mixed scan in
both builds. The complete script passed separately at the original limits
(20 tests per build). The 256-bit request and three replays took 15.51 s
dynamic and 14.08 s static. To reproduce, run
`python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen"`.
Keep this resource limit separate from proof of an impossible route.

Six workers pinned to one CPU completed all [three TAP sizes](#contended-multi-tap-runs)
on each build. Each measurement includes source, generated, flat source
and flat generated replay. Times in seconds are the range across workers.

| TAPs | Dynamic | Static | Output bytes |
| ---: | ---: | ---: | ---: |
| 4 | 1.73–1.88 | 1.62–1.78 | 419 |
| 16 | 4.64–4.77 | 4.45–4.57 | 1,493 |
| 32 | 7.61–7.69 | 7.31–7.45 | 1,945 |

The [reserved sparse merge](#reserved-sparse-merge) at 640 and 1,024
branches took 4.26 and 10.07 seconds dynamically and 4.13 and 10.30
seconds statically. Each includes source and two replays. Peak RSS for
the two sizes together was 156,528 KiB dynamic and 156,976 KiB static.
These measurements describe the tested workloads only.

### Mixed TAP scheduling

On 2026-12-21 the installed baseline at `313e5458` exhausted the scan
solver on both mixed updates. In the nine-worker run the dynamic generator
failed on the source PDL at 2:55 (four TAPs) and 2:360 (256 bits).
The static generator failed the four-TAP setup but completed the wide
case. Nine copies of the two focused tests on CPUs 0–3 reproduced both
limits in every worker on both builds. One four-TAP failure occurred on
flat ICL with source PDL. The other 35 occurred on the original inputs.

Temporary timers separated frame creation, candidate search, cost proof,
optimization and replay. In both final updates the horizon was one,
`independent_instructions` was true, `mixed` was false and the grouped
read order was empty. The first candidate check returned unknown before
cost proof. The optimizer then reached its two-second limit.

* **Four TAPs.** Instruction selection took 75 µs in one trace. The
  common IR scan succeeded. With four processes on CPU 4 the mixed frame
  took 0.10 s to construct, 0.52 s to check and 2.01 s to optimize.
  After abandoning the trial, the joint solver ruled out one scan and
  timed out at two. The successful schedule keeps the heuristic setup
  opcode 4 on tap1. The final group writes 3 to tap0 and 9 to c1
  while retaining the instruction captures on tap2 and tap3.
* **Two TAPs, 256 bits.** The data route was open. In a failing trace,
  frame construction took 1.20 s, the candidate check 0.77 s and
  optimization 2.20 s. The successful model returned 32 copies of
  `10100011` and status 128. Times include scheduling delays.

For a one-frame greedy setup or mixed update the scheduler now checks
all lanes against the actual phase choices. If the selected registers
alone capture, shift and update, each disjoint input can deliver its
whole load in the final shifts of that lane. This avoids building a
symbolic shift for every register at every tick. A shared input, reset
feedback, an unproved inactive reset or an inconclusive control check
keeps the per-tick model. The existing work limits, objective order and
concrete replay still apply. A separate lexicographic probe found a
better four-TAP assignment than the first candidate. Keep the joint
optimizer when the existing cost proof declines.

To reproduce, use the [build recipes](#verification-commands) and run
each generator separately. Each worker checks source, generated PDL,
flat source and flat generated PDL. Omit `taskset` and `xargs` for one
isolated invocation.

```sh
set -eo pipefail
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  export gen
  seq 1 9 | taskset -c 0-3 xargs -P9 -n1 sh -c '
    /usr/bin/time -f "%e %M" python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen" \
      IndependentTapPhases.test_implicit_data_owner_setup_for_mixed_group \
      IndependentTapPhases.test_independent_phase_scale' sh
done
```

WSL2 x86-64, CPUs 0–15, GCC 16.2.1, Tcl 9.0.2, Z3 4.13.3 and
Python 3.14.11. Other regression and build jobs ran concurrently.
The table counts workers completing both tests. Wall seconds cover the
entire worker, including failed subcases. The one-minute load average
was sampled at launch. Background work varied between runs.

| Build | Load | Passed | Solver limits | Median / worst s | Peak KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baseline dynamic | 18.96 | 0/9 | 18 | 82.35 / 83.95 | 328,192 |
| Updated dynamic | 16.88 | 9/9 | 0 | 19.84 / 20.73 | 119,748 |
| Baseline static | 29.25 | 0/9 | 18 | 83.37 / 84.83 | 328,360 |
| Updated static | 21.26 | 9/9 | 0 | 19.34 / 19.91 | 119,872 |

Every successful output matched the corresponding isolated baseline.
The four-TAP request used 6,986 input bytes including the module header,
two applies and 4 + 4 shift clocks. Its 461-byte PDL had SHA-256
`729d7528d6639f213980ccc308ba569eba0c90f7908ce7bb5ee23627baa3c94e`.
The wide request used 4,205 bytes including the header, three applies
and 5 + 256 + 256 shift clocks. Its 1,640-byte PDL had SHA-256
`ee3004e4369cf11220ba34af8a9952964178a8867a925bf8b0baa7a2adbcf869`.
The pressure runs matched all seven scale hashes in every worker.
Three further four-replay runs of each updated fixture on CPU 7 used
the same arguments as the tests. The median / worst times were
0.47 / 0.48 s dynamic and 0.53 / 0.54 s static for four TAPs, and
0.78 / 0.81 s dynamic and 0.79 / 0.80 s static for 256 bits.
Peak RSS was 78,144 and 77,952 KiB for four TAPs and 111,896 and
112,084 KiB for 256 bits respectively. Extra baseline runs on CPU 7
also hit solver limits, including the wide generated PDL at 11:1.
Use the worker table for the comparison under contention.

| Executable SHA-256 | Dynamic | Static |
| --- | --- | --- |
| Baseline | `1f0bb650e00045f63ca4ac4c55fc921c54e24ce6096bab49d7f48bfac02b6936` | `f13535d90d52f4dec7906270b86c52b8eb0575a0dfab437e6913b690557743d8` |
| Updated | `7700282fd252f7bb4310ab855ea11663f44fb82a6d19759529f6baff6fbf2556` | `d29edfc7dc0820425c360dc0e85921e2ae33e5056556afa6b3ab9acfce4564ae` |

The [timing controls](../../tests/src/pattern/test_multiple_tap_scheduling.py)
returned (1, 0) at 70 ns and (0, 1) at 80 ns. Both builds rejected
the coincident 75 ns case and preserved prior output. Both also passed
the 4,096-bit primary mirror and reserved merges at 640, 704 and 1,024
branches. The 1,024-branch source and two replays took 33.14 s and
156,608 KiB dynamic, 27.03 s and 156,840 KiB static.

At `420e516d`, running the 103 generator scripts from the Makefile in
order with `xargs -P9` passed 2,047 tests per build without skips or
reruns. Both native schedulers, 11,240 IEEE checks per build, seven
offline goldens and 114 offline directions per build passed. The
[coverage shortfall](../src/pattern/remaining-work.md#corpus-and-directional-qualification)
remains open. No live vendor or hardware run was made.

The earlier dynamic baseline run used 2,045 tests. The static baseline
run also included the two new tests. Besides the mixed scans, concurrent
baseline jobs hit limits in `test_larger_primary_callbacks_preserve_actual_replay`,
`test_ordinary_control_scale` and `test_primary_goal_and_end_state_are_not_dropped`.
Those cases passed on the updated builds. The measurements do not
establish a change to their time limits or independent solver paths.

With the [six-worker command](#contended-multi-tap-runs) on CPU 0
during the regression and native suites (load 20.15), all six dynamic
workers hit the scan solver limit at 16 and 32 TAPs. Running the same
command alone (load 1.76 dynamic, 3.27 static) passed 4, 16 and 32 TAPs
in every worker on both builds. Heavy background load remains a risk on
that common-phase workload. See the [later proof changes](#common-phase-proofs)
for the follow-up measurements.

## Live Tessent comparisons on 2026-12-20

Tessent Shell 2026.2 ran 57 jobs for the six follow-up areas. It exported
37 procedures, returned 10 ordinary errors and crashed 10 times. These
counts exclude 13 local preparation failures. A successful export still
needs an ordered comparison. The [offline results](tessent-goldens.md#modeled-ijtag-controls)
add 21 passing directions across 13 inputs. The board exports below
have a separate physical replay check.

| Area | Observation and remaining question |
| --- | --- |
| Selection | After reset, writing `target=1` requires the two copies of `data` to differ. Both tools refused the equal-reset controls `CopySame` and `ResetLocked`. Tessent also failed the original unequal-reset requests at `iApply` within its search limit of 64. It accepted both generated schedules and the explicit `iState pair 0b01` control. The tool diagnostic alone cannot prove unreachability. |
| Scan routing | `SharedFixed` and `SharedSwitched` stopped at `set_current_design Chains`. Tessent requested explicit scan interfaces for the unnamed returns. The named disjoint controls below test capture comparisons. They leave shared storage unqualified in Tessent. |
| TAP scheduling | `Tap1` exposed a lost `-together` on Tessent re-export. `TapPlain` retained the two applies. The multi-link jobs stopped before PDL. On a separate two-chip board both tools refused the simultaneous request `BoardLoad`. With plain apply, `BoardFree` produced two local grouped applies and four Tessent applies. |
| Elapsed waits | `TimedTap` and `CountTap` stopped during multi-link elaboration. The independent board and client controls below compare the actual exported wait commands. |
| Callback | Tessent rejected `WaitCallback` at `read_icl` with “Call back DataRegister is not yet supported”. `WaitClient` tests only its explicit endpoint wait, write and read. The local callback regression separately checks cancellation and masking. |
| Primary reads | Four- and 4,096-bit mirrors passed both directions with an assumed input and unknown comparison, and with a cared comparison alone. No extra input drive was needed. |

### Wait and replay controls

IEEE 1687-2014 §7.9.17 specifies a [minimum elapsed interval](../src/pattern/pattern-retargeting-references.md#consecutive-and-concurrent-tck-rates).
On `BoardWait` and `WaitElapsed`, Tessent retained `-time 250ns` both
by default and with `add_clocks 0 CKA CKB -pulse_always` (client clock
`ck` for the standalone case) and `set_ijtag_retargeting_options -tck_period 100ns`.
It retained `3 -tck` on the counted board control. The local board replay
preserves the literal wait by default. The stateful client needs a period
to compute updates. With `--active_tck_period 100`, 250 ns requires three
whole cycles. Tessent accepted the counted forward output. The elapsed
and counted commands remain different in the reverse trace.

The [board regression](../../tests/src/pattern/test_raw_board_tap.py)
binds both BSDL entities and replays the three original exports using
`--physical_pdl`. It checks B instruction, B data, A instruction and A
data in order, including both instruction captures. Ordinary logical
retargeting can add peer loads and comparisons on these four applies.
Neither serializing a requested simultaneous transfer nor discarding
those comparisons qualifies a direction.

Run `MultipleTaps.test_coincident_data_feedback_preserves_output` in
[`test_multiple_tap_scheduling.py`](../../tests/src/pattern/test_multiple_tap_scheduling.py)
with each generator. With one falling edge at 75 ns, moving the other
to 70 or 80 ns gives sticky flags (1, 0) or (0, 1). At 75 ns a grouped
update gives (0, 0). The generator diagnoses the ambiguity and preserves
the previous output. The two clock periods alone cannot choose an order.

### Reproduction records

On the EDA host the run root is
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_modeled_limits`.
Inspect `run_20261220_initial`, `run_20261220_controls` and
`run_20261220_replay`. Each retains `out/tessent/bundles.tar` and
`logs/tessent/<batch>/test_<case>/` with inputs, `run.tcl`,
`console.log` and any `result.pdl`. Use the recorded console and
exit code for crashes. The original summaries predate the
[crash classification fix](tessent-oracle.md#harness-checks).

The initial `reverse` and `multiple` batches passed source and locally
generated PDL respectively for `Tap2`, `Tap16`, `Tap32`, `TimedTap`
and `CountTap`. Local generation required a separate `--bsdl ProbeN model.bsdl`
per entity. Tessent read the combined file with `-bsdl_file` and stopped
at `set_current_design MultiTapTop` with “Could not find file”, then
`SIGSEGV caught.` and exit 139. Use the archived failures for diagnosis.
The board controls load two exported chip models and cannot resolve the
original multi-link comparison.

## Strict generator follow-up

The [2026-12-20 handoff](ijtag-pdl-handoff.md) includes the inputs and
acceptance checks. All four findings reproduced on `8f604cb9` with the
dynamic generator. The four focused regressions passed. Independent
review also found a qualified command with an invalid option, a lost
procedure definition location and an ambiguous reset location. All
three additional regressions passed after correction. All four items
are closed within the ICL/PDL scope, including the intentional refusal
to edit procedure bodies.

| Finding | Current behavior and regression |
| --- | --- |
| [Dynamic initial declaration](ijtag-pdl-handoff.md#1-dynamic-initial-declaration) | Strict mode rejects executed dynamic initial versions, including split inputs and Tcl `catch`. Later level switches and unversioned fragments still work. [VersionedPdl.test_dynamic_initial_version](../../tests/src/pattern/test_icl_pattern_generation_main.py) |
| [Nonfatal message](ijtag-pdl-handoff.md#2-nonfatal-failure-message) | The original execution reports each message once on stdout and in the optional log. Miscompare status is unchanged. `-quit` aborts with the caller location. [GeneratorProfile.test_set_fail](../../tests/src/pattern/test_pattern_netlist.py) |
| [Selection after reset](ijtag-pdl-handoff.md#3-selection-after-reset) | Strict binding rejects the invariant on source and flat ICL. An independent data input lets the first apply clear `ctrl` and the second load `target=1`. An unknown reset gate leaves the bit unconstrained. [GeneratorProfile.test_selection_after_reset](../../tests/src/pattern/test_pattern_netlist.py) |
| [Reset inside a call](ijtag-pdl-handoff.md#4-reset-and-access-inside-one-call) | Main generation applies `release=1` before `a.value=7`. The combined request fails safely with the reset, target and caller. Separate calls allow insertion between them. [GeneratorProfile.test_reset_inside_call](../../tests/src/pattern/test_pattern_netlist.py) |

The three original [baseline commands](#verification-commands)
passed 23 VersionedPdl tests, 59 GeneratorProfile tests and 134 K04 checks.
Successful controls matched byte for byte on flat-model and generated-PDL
replay. The negative probes preserved seeded pattern and debug files,
including the requested reset rewrite for the combined call.

As a second control for finding 4, an earlier call reset the network and
applied `release=1`. The subsequent call's own `iReset` undid that release.
Removing only that second reset allowed the rewrite. A procedure that
performs its own release after reset also succeeded without edits.

### Reset and selection during access

The [main pattern](../requirements.md#local-reset-tdr-release) schedules
the controls needed for the requested SIB or TDR. For a `ResetPort` with
`ActivePolarity 0`, the released level is 1. For an active-high reset it
is 0. A selected client needs its `SelectPort` high during the transfer.
The generator follows the ICL connections to find the necessary writes.
The names `ijtag_reset` and `ijtag_sel` alone imply no writable controls.
The SIB can [close on the target update](../../tests/src/pattern/pattern_scheduler_test.cc).
If ICL ties the target's active-low reset or select to 0, opening a SIB
cannot enable the transfer. The [reset-only output](../src/pattern/pattern-generation.md#local-reset-output)
omits writes that only open the scan path.

For a compatibility probe on `test_73_piccpu`, use the
[full-chip commands](#full-chip-compatibility) with this write in place of
the setup request.

```tcl
iWrite piccpu_rtl2_tessent_sib_lbist_inst.sib 1
```

The requested SIB receives `ijtag_sel` from
`piccpu_rtl1_tessent_sib_sri_inst.ijtag_to_sel`. The first apply opened
that upstream SIB. The second programmed the requested SIB. The unrelated
STI SIB stayed closed. The active-low reset comes from the top-level
interface, so this request needed no local reset write.

#### Local reset reassertion

On `cd2897a2`, the [nested fixture](../../tests/cases/ours/pattern_generation/local_reset/README.md)
needed one automatic release per control across 64 consecutive
`iCall configure 5` calls. In a separate run, applying `iWrite root 0`
between calls asserted reset again. Both `root` and `branch.release`
then needed another release. An explicit `iReset` had the same effect.
Reading `root`, writing 1 again, or overwriting a queued 0 with 1
before the apply did not require another release.

The [reassertion report](../src/pattern/pattern-generation.md#local-reset-reassertion-report)
now identifies the affected instances and modules, changed control bits,
effective commands, PDL files, lines and nested procedure calls. It works
with or without `--only_release_local_reset`. The [CLI regressions](../../tests/src/pattern/test_icl_pattern_generation_main.py)
cover opposite polarities, separate bits in one register, cascaded resets,
caller context, explicit resets, automatic pattern boundaries and output
collisions. Generated standalone PDL omits repeated automatic loads only
when replay reproduces the full schedule and the same omissions.
The certified TAP export keeps the original loads.

On 2026-12-20, the 64-call case above reduced the main pattern from
11,218 to 5,868 bytes against `c8fb61c`. The `root` and `branch.release`
write counts fell from 129 and 128 to one each. The 375-byte caller
rewrite stayed identical. Regenerating from the shorter main pattern
reproduced it byte for byte. Three alternating runs of each dynamic
binary during regression gave median wall times of 2.30 and 2.87 seconds
and maximum resident sizes of 61,908 and 62,392 KiB respectively.
The extra replay trades generation time for fewer redundant loads.

Independent review reproduced three additional failures. A failed call
could replace a previous report with the error log. A merged request could
attribute the apply to an unrelated caller. Wildcard selector bits and
inactive mux inputs could appear as effective writes. Both builds now
preserve the existing report, identify the original apply and exclude
those inputs in the focused regressions.

After the local reset fixes, each build passed **2,021 tests in 103 generator
scripts** without skips. The 1,024-bit read case exceeded the time limit
under concurrent load. The full 18-test script passed separately in
each build with unchanged limits. Both builds also reproduced the five
archived patterns on flat and generated PDL replay. The seven offline
goldens and 81 directional round trips passed.

In the extended `test_reset_report_primary_pin` example, the caller rewrite
inserts `iWrite enable 0b1` and `iApply` before the next child access.
The report still identifies the user write on line 6 and apply on line 7.
The opposite polarity needs a zero. A procedure that asserts the pin and
accesses the child before returning has no safe caller insertion site.

During qualification a call released `enable[0]` for child a before
accessing a and b. The initial fix inserted a whole-port write. Adding
a later apply for c also exposed a redundant write to bit 0. The caller
preview now collects blocked targets at each apply and checks the proposed
writes from the entry state. In `Generator.test_pin_release_partial_call`
the caller writes only bit 1 for b or bits 2:1 for c and b together.

Independent review found that blocked target IDs alone missed a partial
release of one target. In `Generator.test_pin_release_partial_control`
the gate passes the inactive global reset only for `enable=11`. The
procedure drives bit 0 before accessing the child. Both builds at
`a8586032` duplicated bit 0 in the caller or rejected the call with
`iTake enable[0]` or a held zero. The fix applies the procedure's
earlier bit values when checking each blocked reset. The caller writes
only bit 1 in all three cases and with a controlling `iState`. Strict
replay checks the complete call before publication.

A separate enumeration checked both declarations `[1:0]` and `[0:1]`,
both reset polarities, all four release codes, either explicitly driven
bit and three reservations. Start with both bits opposite the release
code. Leave the procedure's bit free, take it without writing, or take
and write its initial value. The procedure applies that bit's release
value and then writes the child. Each build passed all 96 combinations
with only the other bit in the caller preamble and a single reset.

In the scalar `Generator.PIN` model, issue `iReset` and then repeat
`iWrite enable 0` and `iApply` twice. On `a8586032` a held pin counted
as a completed write during a scan without a requested register. For
zero, the second apply failed with `TAP scan has no expressible PDL access`.
For one, the second apply wrote `child.r` instead. The
[repeated pin test](../../tests/src/pattern/test_icl_pattern_generation_main.py)
checks the two explicit drives, unchanged caller file, absent reassertion
report and both replay directions.

### Compatibility cleanup

[Reference authority](../requirements.md#l3-reference-authority) is limited
to IEEE 1687-2014 first and Tessent second.
The CLI accepts only `--only_release_local_reset` for the caller rewrite.
The independent `--local_reset_structure` option still produces JSON.

- User notes containing retired readback labels remain ordinary text.
  Only tagged callback markers restore unavailable read history.
- Flat replay requires the clock kinds and TAP keys emitted by the current
  writer. Mixed-case BSDL source remains valid. Missing broadcast evidence
  still prevents unsafe assumptions about external scan events.
- Raw scans use `ApplyRawScans` for both single and parallel results.
- The [Tessent runner and comparison command](tessent-oracle.md) require
  the current `test_` directory marker. Both reject unmarked empty bundles
  before writing a report. All four certificate schemas occur in checked-in
  reference results. They remain part of current verification.

After cleanup, the dynamic and static builds each passed **2,022 tests
in 103 generator scripts** without skips. Four scripts hit solver or
time limits under load and passed in isolation with unchanged limits.
Both builds reproduced all five archived patterns and their replays.
The 11,240 IEEE checks, seven offline goldens, 81 directional round trips
and source distribution test passed. No live vendor tools ran.

### Selection after reset

In [GeneratorProfile.test_correlated_selection](../../tests/src/pattern/test_pattern_netlist.py),
the two bits load together. With reset `00` and one shared input, the only
reachable values are `00` and `11`. A target enabled by their XOR passed
strict binding at `1a52cf14` and then failed to schedule. Strict binding now
checks equal and complementary copies within a vector. An independent
enumeration covers all four reset words, three source pairs and both XOR
polarities. Four of the 24 combinations cannot select the target.

The strict result agreed with a separate enumeration of 48 two-register
models. For each of `en`, `~en`, `en & data`, `en | data`, `en ^ data`
and `data & ~en`, choose either input as the control register's write
data, reset it to 0 or 1 and use either polarity of its output as the
target enable. Enumerate all four input combinations. The reachable
control values are its reset value and the values loaded on enabled
writes. These models need both values to select each register alone.

In `GeneratorProfile.test_dependent_selection`, both `a` and `b` reset
to 1. Register `a` only loads its enable when that enable is 1. Register
`b` can only load `a`. Enumerating the enable and data inputs from reset
leaves only (1,1), so `~b & sel` can never select the target. Before
`d7963940`, strict binding accepted the model with a note and a requested
write reached the scan limit. Source and flat now reject during binding
in either declaration order. Giving `a` independent data reaches all four
states and the requested write completes in two applies.

With `a` loading `b` instead, neither bit alone proves the invariant.
The group proof in `5f6e7568` rejects the equal-one case in either
order. Both builds agreed with independent enumeration of 32 models.
Choose both reset bits, each copy's inversion and the polarity of the
`b` term in the target enable independently. From each reachable pair
enumerate all four write-enable assignments using the previous pair.
Repeat until the set stops growing. With `sel` free, the target can be
selected alone exactly when a reachable `b` has the required polarity.

With reset values (1,0) and unassigned enables, writing the target
previously reached the primary-input solver limit in both builds.
Setting `en` and `wr` to zero with `iState` allowed one apply.
The [feedback bound](../src/pattern/pattern-generation.md#mixed-parallel-and-serial-frames) now limits
this pair to nine three-valued states. Both forms use one apply, in
either declaration order. The 380-byte ICL and 121-byte PDL without
assumptions took 0.06 s in each build (60,780 and 61,160 KiB) against a
2.12 s resource rejection at `0851f698`. Solver timeouts are unchanged.
See `GeneratorProfile.test_dependent_selection` for the complete model.

### Follow-up qualification

On 2026-12-20 at `a9f26208`, the dynamic and static generators each
passed 2,034 tests in 103 scripts without skips. Both builds passed
11,240 IEEE checks, seven offline Tessent goldens and 81 offline
directional comparisons. The static run
used the dynamic trace helper specified [below](#static-verification).
The [five compatibility requests](#full-chip-compatibility) retained their
strict ranged-enum rejection. No new vendor output was collected.

The [ordered library tests](../../tests/src/pattern/test_pattern_design.py)
cover split definitions, replaced modules and client control bindings.
The source audit matched its expected counts for 1,359 parser-accepted
files and 1,808 effective modules. Of those modules, 1,102 were canonical,
11 unsupported and 695 failed original elaboration. These are separate
from the nine [configured TAP programs](../../tests/src/pattern/test_tap_pdl_replay.py)
that passed direct, flat, generated and combined replay.

During concurrent regression at `e49ed6ca`, the dynamic 16-root equivalent-clock case
and the 16- and 32-TAP scale cases reported a scan solver resource limit.
With other workers finished, all 39 tests passed under the same limits. Both final builds passed the isolated suite again.
To reproduce the isolated check, run
`python3 -B tests/src/pattern/test_multiple_tap_scheduling.py "$gen"`.
The [sparse merge change](#reserved-sparse-merge) does not generalize the
multi-TAP solver. Treat resource exhaustion as an inconclusive result.

### Modeled IJTAG qualification

The 2026-12-20 run used the [dynamic](#verification-commands) and
[static](#static-verification) recipes, with the scripts distributed
across workers. Recheck any script that overlaps linking. For timeouts,
rerun the complete script with the same executable and limits. The
[focused command](ijtag-pdl-handoff.md#verification-and-handoff) exercises
the new cases with the earlier reset, binding and reporting controls.

At `eee56ad0` both builds passed all 2,041 tests in 103 scripts without
skips. The two native IR scripts that hit solver limits under load
passed separately. Both builds passed 11,240 IEEE checks, seven offline
Tessent goldens, 81 directional round trips and the five archived CPU/PIC
requests including both replays. The strict ranged-enum failures were
unchanged. No new vendor or hardware results were collected.

The native scheduler, TAP, runtime, flatten and symbolic checks passed
in both builds. Dynamic readback, opaque access, the runtime dependency
budget, the four verification model tests, formatting and naming passed.

The [project gate](../src/pattern/remaining-work.md#corpus-and-directional-qualification)
remains open. A separate GCC build used the commands from `make -n coverage`
with six workers for the generator scripts. Before `eee56ad0`, 97 of
103 scripts passed in that run. The failing cases were the sparse merge,
independent phase scale, native IR primary goal, sparse read, simultaneous
client scale and wide primary words. The instrumented address test took
10.41 s directly after a timeout and passed its 10 s wrapper in 8.67 s
under lighter load. Optimized dynamic and static address tests passed.
The strict report from the partial run missed both thresholds.

With fresh profiles at `eee56ad0`, ten focused tests passed, including
the sparse read and the 4,096-bit mirror. The five other failing cases
passed individually with the original limits. To repeat them, run the
matching scripts with `build/cov/icl-pattern-generation` and these
unittest selectors.

| Script under `tests/src/pattern` | Selector |
| --- | --- |
| `test_dependency_scheduling.py` | `DependencyScheduling.test_sparse_merge_preserves_closed_gate_and_wait_boundary` |
| `test_independent_tap_phases.py` | `IndependentTapPhases.test_independent_phase_scale` |
| `test_native_tap_ir.py` | `NativeTapIr.test_primary_goal_and_end_state_are_not_dropped` |
| `test_ordinary_read_scope.py` | `OrdinaryReadScope.test_sparse_scale` |
| `test_simultaneous_client_interfaces.py` | `SimultaneousClients.test_ordinary_control_scale` |
| `test_word_model_decoding.py` | `WordModelDecoding.test_primary_words_keep_width_and_leading_zeros` |

### Verification commands

The original handoff's dynamic generator passed **2,012 tests across 103 pattern
scripts** with no skips, 11,240 IEEE checks including the 134 K04
checks, the runtime, flatten, symbolic and scheduler tests, seven
offline Tessent goldens and 81 directional round trips. An earlier
parallel 32-TAP run hit a solver limit. Its complete script passed
separately at the original limit. The final run also isolated the
wide-read script. Two callback scripts interrupted during relinking
passed on the rebuilt binary.

From the repository root, use the local Z3 4.13.3 shared library.
The pattern scripts run separately from the rest of `check-dynamic`.

```sh
export Z3_LIBS="-L$PWD/build/deps/z3-4.13.3/lib -Wl,-rpath,$PWD/build/deps/z3-4.13.3/lib -lz3"
export PYTHONDONTWRITEBYTECODE=1
make -j4 build/icl-pattern-generation
gen="$PWD/build/icl-pattern-generation"
python3 -B tests/src/pattern/test_icl_pattern_generation_main.py "$gen" VersionedPdl
python3 -B tests/src/pattern/test_pattern_netlist.py "$gen" GeneratorProfile
python3 -B tests/src/test_ieee1687.py --build build --group K04
python3 -B tests/src/test_ieee1687.py --build build
make -k -j3 -o pattern-generation-check check-dynamic
ICL_REF_DIR="$PWD/build/reference/honza" PYTHONPATH="$PWD/build/reference/python" python3 -B tests/tests/test_antlr_diff.py
make -j2 pattern-runtime-check pattern-flatten-check tessent-oracle-check tessent-golden-check
set -o pipefail
make -n pattern-generation-check | awk '/^python3 tests\/src\/pattern\// {print $2}' |
  grep -vE 'test_(multiple_tap_scheduling|ordinary_read_scope)\.py' |
  xargs -P7 -n1 sh -c 'python3 -B "$1" build/icl-pattern-generation' sh
python3 -B tests/src/pattern/test_multiple_tap_scheduling.py build/icl-pattern-generation
python3 -B tests/src/pattern/test_ordinary_read_scope.py build/icl-pattern-generation
```

### Static verification

On `a22a8f3a` the rebuilt static generator passed **2,012 tests across
103 scripts** with no skips. The parallel run covered 1,955 tests.
The separate multiple-TAP and wide-read runs passed 39 and 18 tests
respectively at the original limits. The runtime, flatten, scheduler
and symbolic checks passed. All 11,240 IEEE checks, seven offline
goldens and 81 directional round trips passed.

The follow-up used a private build of the
[pinned Z3 4.13.3 source](../../Makefile) and
[Tcl 9.0.2](../src/pdl/pdl-tools.md#builds). Set `w` to the temporary directory
containing the two build directories. The links let the IEEE and offline
Tessent runners find the static binaries by their usual names. The
`pdl_pattern_trace` helper is the ordinary build.

```sh
export TCL_STATIC_LIB="$w/tcl-static/libtcl9.0.a" Z3_STATIC_LIB="$w/z3-build/libz3.a"
unset Z3_LIBS
export PYTHONDONTWRITEBYTECODE=1
make -j3 -W build/pdl/pdl_document.o -W build/pattern/pattern_design.o \
  icl-static pdl-static pattern-state-static-check pattern-address-static-check \
  pattern-access-link-static-check pattern-bsdl-static-check pattern-tap-static-check
make -j4 build/icl-pattern-generation-static
file build/icl-pattern-generation-static
make -j4 -o pattern-generation-static-check check-static pattern-runtime-static-check pattern-flatten-static-check
mkdir -p "$w/bin"
for f in icl-format icl-lsp pdl-format pdl-lsp icl-pattern-generation; do
  ln -s "$PWD/build/$f-static" "$w/bin/$f"
done
ln -s "$PWD/build/pdl_pattern_trace" "$w/bin/pdl_pattern_trace"
python3 -B tests/src/test_ieee1687.py --build "$w/bin"
export GOLDEN_BUILD="$w/bin"
python3 -B tests/tests/test_tessent_golden.py
python3 -B tests/tessent_golden.py check --build "$w/bin"
python3 -B tests/tests/test_tessent_roundtrip.py
python3 -B tests/tessent_roundtrip.py check --build "$w/bin"
```

Run the last three pattern commands from [the dynamic run](#verification-commands)
with `pattern-generation-static-check` and `build/icl-pattern-generation-static`.
Use `set -o pipefail` for the parallel command.

### Selection cost

Three GNU time runs on x86-64 Linux used the reset-and-note request from
[finding 3](ijtag-pdl-handoff.md#3-selection-after-reset) with two
`Chains` models. Register `regN` resets to 1, loads the scalar input
`data` and is enabled by `en[N]`. The direct model has 512 registers.
The dependent model has 128 and uses the inverted preceding register
as the enable of each odd register. Each invocation ran
`/usr/bin/time -f '%e %M' "$gen" --strict-ieee --icl "$model" --pdl "$probe" --output "$out"`.

| Model | Baseline seconds / peak KiB | Updated seconds / peak KiB |
| --- | --- | --- |
| Direct | 0.03 / 51,996–52,076 | 0.04 / 52,028–52,072 |
| Dependent | 0.06 / 56,484–56,600 | 0.10–0.12 / 56,344–56,640 |

The dependent model incurs additional solver work. These short samples
include process startup and variable system load. The check proves
individual invariants within [fixed limits](../src/pattern/pattern-generation.md#strict-icl-bindings).
General sequential reachability remains open.

### Follow-up measurements

On WSL2 x86-64 with GCC 16.2.1, Tcl 9.0.2 and Z3 4.13.3, three
alternating dynamic runs used the command above with `taskset -c 0`.
Other regression workers used CPUs 2–15. The table gives median wall
seconds and maximum RSS in KiB. The baseline is `0851f698`.

| Case | Input bytes | Baseline | Updated |
| --- | ---: | ---: | ---: |
| 512 direct enables | 43,388 ICL | 0.05 / 52,380 | 0.05 / 52,480 |
| 128 dependent enables | 10,748 ICL | 0.14 / 56,940 | 0.16 / 56,952 |
| Partial pin release | 645 ICL + 162 PDL | 0.14 / 60,796 | 0.23 / 94,628 |

For the last row use the three-child branch of
`Generator.test_pin_release_partial_call` with `--only_release_local_reset`
in the default dialect. The caller supplies bits 2:1 while the procedure
drives bit 0. The additional previews cost time and memory. The main
PDL matched the baseline. The caller file gained the required write and
apply. Short runs include startup and host load.

### Reserved sparse merge

Extend the [64-branch fixture](../../tests/src/pattern/test_dependency_scheduling.py)
as in `DependencyScheduling.check_sparse_merge`. The last gate is reserved
closed. Two merged calls write opposite bytes of `pair`, separated by
`iRunLoop 2 -tck`. The regression runs 64 and 704. To run 640 alone,
set `gen` to the dynamic or static executable and run from the repository root.

```sh
PYTHONPATH=tests/src/pattern python3 -B - "$gen" <<'PYTHON'
from test_dependency_scheduling import DependencyScheduling
case = DependencyScheduling()
case.setUp()
try:
    case.check_sparse_merge(640)
finally:
    case.doCleanups()
PYTHON
```

At `0851f698` two light-load 704-branch flat replays took 54.46 s /
1,418,988 KiB and 24.81 s / 211,232 KiB with identical bytes. Under load,
`c815e330` rejected the 640-branch source at line 3, column 41 with
`scan solver resource limit; reachability not proved` after 110.60 s /
887,996 KiB. The two-second prerequisite optimization expired. Constructing
the fallback two-scan problem took over 50 seconds on the first attempt.
The failed run published no pattern.

The following runs used `/usr/bin/time -f '%e %M'` with `--debug`,
CPU 0 for the generator and parallel regression workers on CPUs 2–15.
The measured sources use two leading spaces on added register and mux
lines. PDL is 264 bytes. Entries give elapsed seconds and peak KiB.
The flat and generated replays use the dynamic generator.

| Branches / ICL bytes | Dynamic source | Static source | Flat | Generated | Flat repeat |
| --- | ---: | ---: | ---: | ---: | ---: |
| 640 / 136,854 | 3.65 / 109,860 | 3.54 / 115,920 | 3.88 / 111,040 | 3.81 / 90,028 | 4.14 / 111,144 |
| 704 / 150,614 | 5.02 / 112,188 | 4.61 / 118,224 | 4.78 / 112,988 | 4.70 / 92,984 | 4.97 / 113,032 |

All patterns and flat models matched the earlier successful outputs
byte for byte. Only gates 0 and 1 opened. For N branches, the three
scans shifted N, N+16 and N+16 bits. The grouped loads were `a500` and
`a55a`. There is no TAP in the fixture. The [proof and fallback](../src/pattern/pattern-generation.md#dependency-guided-scheduling)
retain the configured optimization limits. More complex alternatives can
still exhaust them.

Changing the argument in the Python command above to 1024 and timing
the whole command gave 29.98 s / 156,684 KiB dynamic and 28.45 s /
162,620 KiB static. Each run used 216,726 ICL bytes and 267 PDL bytes
and included both replays. Both checked all gate writes and the wait.
At `eee56ad0` the same 1,024-branch check on CPU 1 during regression
took 32.34 s / 156,616 KiB dynamic and 32.09 s / 156,972 KiB static.

### Competing sparse merges

The [reserved merge regression](../../tests/src/pattern/test_dependency_scheduling.py)
also lets gate2 open target0 in the tie case, and both target0 and
target1 in the shared case. Gate2 still opens its own eight-bit target.
Run the following for each generator to include the flat and generated
replays, the reserved gate2 control and an earlier shared selector.
The independent oracle enumerates the relevant free gate states.

```sh
taskset -c 3 python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" \
  DependencyScheduling.test_competing_sparse_merge
```

For source-only timings use the inputs from `check_sparse_merge` with
routes `((0, 2), (1,))` or `((0, 2), (1, 2))` and the last gate held.
Run from the input directory with an absolute generator path.

```sh
/usr/bin/time -f '%e %M' taskset -c 3 "$gen" --icl source.icl --pdl source.pdl \
  --output result.pdl --debug
```

Measurements used WSL2 on a Ryzen 7 H 260, GCC 16.2.1, Tcl 9.0.2 and
Z3 4.13.3. Entries give median elapsed seconds and maximum RSS in KiB
over three runs. The 1,024-branch baseline at `4b5d2db5` ran once per
case and build. All four stopped at the first merged write with
`scan solver resource limit; reachability not proved` and preserved the
previous output. The PDL inputs were 264 bytes at 256 and 267 at 1,024.

| Branches / route | ICL bytes | Baseline dynamic | Updated dynamic | Baseline static | Updated static |
| --- | ---: | ---: | ---: | ---: | ---: |
| 256 tie | 53,760 | 0.53 / 96,228 | 0.38 / 85,524 | 0.48 / 96,924 | 0.31 / 86,336 |
| 256 shared | 53,802 | 0.55 / 95,892 | 0.33 / 85,712 | 0.51 / 96,932 | 0.34 / 86,300 |
| 1,024 tie | 216,768 | limit 20.06 / 1,172,508 | 3.54 / 155,044 | limit 19.03 / 1,229,212 | 3.07 / 155,728 |
| 1,024 shared | 216,810 | limit 19.33 / 1,186,104 | 3.44 / 155,272 | limit 19.72 / 1,200,536 | 3.28 / 155,988 |

Both builds agreed byte for byte, including the successful baseline
at 256. The tie opens gates 1 and 2. The shared case opens only gate2.
Both keep those values across the two grouped writes and the two-TCK
wait. The three scans shift N, N+24 and N+24 bits. Opening gates 0 and 1
would save 16 shifted bits overall but loses the existing unsigned tie
or requires an extra selector change. There is no TAP in this fixture.
The [bounded proof](../src/pattern/pattern-generation.md#dependency-guided-scheduling)
now tries [larger counts](#overlapping-sparse-merges) when the lower
bound cannot be attained.

An additional dynamic run at 64 branches used all 49 ordered pairs of
nonempty subsets of gates 0–2 as the two routes. All matched the oracle
and both replays. In a separate tie control, gate0 was 33 bits wide.
The first route used bit 32 or gate2, inverting bit 32 when it reset
high. Both reset polarities kept gate0 at its fill and opened gate2.
The two builds matched the baseline byte for byte in each case.

### Overlapping sparse merges

A triangle has three targets, each reachable through a different pair
of the same three gates. Opening any two gates reaches all three targets.
The disjoint sets establish a lower bound of one write per triangle.
The [scheduler](../src/pattern/pattern-generation.md#dependency-guided-scheduling)
now checks larger counts, then proves the smallest unsigned tie at the
first feasible count. Reproduce the regression with each generator.

```sh
taskset -c 1 python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" -k sparse
```

Use the [source timing command](#competing-sparse-merges) on CPU 1 with
`check_sparse_merge(1024, routes)`. A cycle of length K uses pairs
`(i, (i + 1) % K)` in order. For independent triangles, repeat the
three-cycle with gate indices offset by three per triangle. The four
pairs use `(i, i + 4)` for i from 0 through 3. `gate1023` stays closed.
All requests were 268 bytes.

Measurements used the same WSL2 toolchain as above during regression on
other CPUs. Entries give median elapsed seconds and maximum RSS in KiB
for three source runs per build. Each baseline at `a5c1fe13` ran once.
All four baseline attempts returned exit 2 at the first merged write
with `scan solver resource limit; reachability not proved` and left
prior output intact. Dashes mark unmeasured baselines.

| Routes | ICL bytes | Baseline dynamic | Updated dynamic | Baseline static | Updated static |
| --- | ---: | ---: | ---: | ---: | ---: |
| Two triangles | 217,014 | limit 43.22 / 612,000 | 9.32 / 154,544 | limit 44.73 / 607,120 | 9.49 / 154,456 |
| Seven-cycle | 217,065 | limit 43.88 / 614,540 | 9.52 / 154,564 | limit 32.76 / 1,047,732 | 8.02 / 154,560 |
| Three triangles | 217,167 | — | 8.34 / 154,960 | — | 7.78 / 154,776 |
| Four pairs | 216,912 | — | 8.22 / 154,296 | — | 7.73 / 154,104 |

Both builds matched exhaustive gate selection. The chosen gates in
table order were 1/2/4/5, 1/3/5/6, 1/2/4/5/7/8 and 4/5/6/7. Each case
shifted 1,024 bits to open the gates and kept them unchanged across
two grouped writes separated by two TCKs. Each grouped write shifted
1,072, 1,080, 1,096 and 1,088 bits respectively. The last case includes
four additional visible targets loaded with zero. Flat ICL and generated
PDL replays matched the source output byte for byte. There is no TAP in
these fixtures.

Five more 1,024-branch layouts matched exhaustive selection in both
builds. These included cycles of three and five gates, all pairs on
four and five gates, and the four routes `(0, 1, 2)`, `(0, 3)`, `(1, 3)`
and `(2, 3)`.

At 64 and 256 branches, twelve layouts matched the previous generators
and the exhaustive oracle in both builds. Another 64-branch sweep
covered all 20 choices of three distinct pairs on four gates and a
four-triangle case requiring four extra writes. Both builds and both
replays matched the previous dynamic output. A 33-bit selector with
either reset polarity also matched the previous builds at 12, 13 and
17 changed bits across two registers. At `2c4854f5` the four-triangle
case exceeded the search budget and used the original optimizer.

### Sparse merges through eight writes

The [scheduling regression](../../tests/src/pattern/test_dependency_scheduling.py)
checks the full scan loads against exhaustive gate selection, including
the high byte, held gate, extra visible targets, two-TCK wait, grouped
updates and both replays. Run these two cases on each build.

```sh
python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" \
  DependencyScheduling.test_sparse_prerequisites_through_eight_writes \
  DependencyScheduling.test_sparse_greedy_eight_adjacent_pairs
```

Use the [source timing command](#competing-sparse-merges) with the
1,024-branch inputs above. Each request holds `gate1023` closed. Five
pairs use `(i, i + 5)` for i from 0 to 4. The cycle and triangles use
the [previous construction](#overlapping-sparse-merges). Eight adjacent
pairs use `(2*i, 2*i + 1)` for i from 0 to 7.

The count extension alone passed the first three cases. On eight
adjacent pairs it still failed at the high write after 19.38 s and
1,148,260 KiB in a separate dynamic run. The greedy search chooses
the odd gates for this case. The full tie proof checks that preference
with every drive available under the eight-write limit.

Measurements used the same WSL2 toolchain as above during concurrent
regression, with dynamic generation on CPU 0 and static on CPU 1.
All PDL inputs were 268 bytes. Each baseline at `2c4854f5` ran once
and returned exit 2 at the first merged write with
`scan solver resource limit; reachability not proved`, preserving
prior output. Updated entries give median wall seconds and peak RSS
in KiB across three runs. Each case produced identical PDL across
all six source runs and both replay paths on each build.

| Routes | ICL bytes | Baseline dynamic | Updated dynamic | Baseline static | Updated static |
| --- | ---: | ---: | ---: | ---: | ---: |
| Five pairs | 216,963 | limit 56.42 / 358,044 | 9.60 / 404,500 | limit 51.55 / 467,364 | 10.54 / 154,924 |
| Eleven-cycle | 217,273 | limit 42.78 / 507,816 | 10.64 / 155,144 | limit 40.61 / 682,376 | 9.69 / 155,304 |
| Four triangles | 217,328 | limit 48.07 / 543,196 | 10.42 / 155,276 | limit 46.25 / 656,884 | 10.09 / 155,308 |
| Eight adjacent pairs | 217,122 | limit 37.66 / 882,032 | 9.46 / 155,008 | limit 42.56 / 706,984 | 7.54 / 155,168 |

The dynamic five-pair runs took 40.96, 9.60 and 9.50 s. After the
generator suites finished, three more runs per build had medians of
3.85 s dynamic and 3.56 s static, with peak RSS below 155,000 KiB.
The four-pair and three-triangle controls preserved the earlier output.
The static three-triangle median rose from 8.50 to 9.08 s under load.
Repeating the comparison after the suites gave 4.80 and 4.78 s.
The proof still depends on available wall time.

The setup scan shifts 1,024 bits. The two following scans keep all
selectors unchanged. Each shifts 1,104 bits for five pairs, 1,112 for
the cycle, 1,120 for four triangles and 1,120 for adjacent pairs. No TAP
is present. Choosing gates 0–4 in place of 5–9 for five pairs would
save 80 shifted bits overall and change the existing canonical result.

At 64 and 256 branches, eight layouts matched exhaustive selection and
both saved builds byte for byte. On 64 branches, 33-bit controls with
both reset polarities also matched at 12, 13 and 17 changed bits.
Two successive four-triangle merges at 64 and 1,024 branches shared
one reservation with a five-TCK wait between merges. Both builds and
both replays kept the eight gate values across all four grouped writes
and preserved the waits of two, five and two TCKs.

### Sparse merges through sixteen writes

Run the [dependency tests](../../tests/src/pattern/test_dependency_scheduling.py)
on both builds. They check full scan loads against a finite reference.
Disjoint routes require one available gate per route, so the reference
enumerates a product of choices. For overlapping routes it enumerates
all subsets of the relevant free gates.

```sh
set -e
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" -k sparse
done
```

Use the [source timing command](#competing-sparse-merges) with the
1,024-branch inputs in `test_sparse_prerequisites_through_sixteen_writes`.
For these timings give each singleton an explicit `LogicSignal enable`
like the other routes. The first three PDL inputs were 268 bytes, the
others 270. Measurements used the same WSL2 toolchain with dynamic
generation on CPU 0 and static on CPU 1. Concurrent build and test
load varied. Compare completion and output before comparing times.

Each baseline at `1b719b03` ran once and exited 2 at the high write
with `scan solver resource limit; reachability not proved`, preserving
prior output. Entries give elapsed seconds and peak RSS in KiB.
Updated times are medians of three runs, with the maximum RSS across
those runs. The slowest updated source run took 12.46 seconds.

| Routes | ICL bytes | Baseline dynamic | Updated dynamic | Baseline static | Updated static |
| --- | ---: | ---: | ---: | ---: | ---: |
| Nine singletons | 217,095 | limit 19.81 / 1,218,832 | 11.71 / 154,752 | limit 52.13 / 535,628 | 10.45 / 155,464 |
| Nine pairs | 217,175 | limit 20.89 / 1,165,044 | 10.63 / 155,484 | limit 49.63 / 831,688 | 10.41 / 156,240 |
| Eight triples | 217,204 | limit 21.53 / 1,133,948 | 11.06 / 153,732 | limit 37.82 / 1,102,600 | 10.89 / 154,152 |
| Seventeen-cycle | 217,604 | limit 21.00 / 1,152,080 | 11.66 / 155,416 | limit 19.70 / 1,251,664 | 10.52 / 155,372 |
| Five triangles | 217,494 | limit 43.97 / 680,724 | 9.27 / 155,356 | limit 18.82 / 1,268,516 | 9.99 / 155,348 |

All six source runs per layout and both replays on each build produced
identical PDL. After a 1,024-bit setup, the two grouped scans shifted
1,096, 1,112, 1,152, 1,160 and 1,144 bits each in table order. The
two-TCK wait and reservation of `gate1023` remained intact. These
fixtures have no TAP. The triples chose gates 30–37. Their minimum
already fit the old eight-write budget.

At 64 and 256 branches, nine layouts matched the previous builds byte
for byte, including sixteen pairs and seventeen mandatory writes.
Both reset polarities of a 33-bit control matched at 12, 13 and 17
changed bits across two registers. At 1,024 branches, sixteen pairs
`(i, i + 16)` passed both builds and both replays. Eight triangles
still exhausted both generators and preserved prior output. Each
triangle needs two writes, but one disjoint conflict per triangle
proves only half the required count.

The eight-adjacent-pair and four-triangle controls retained their
earlier PDL. Interleaving three static runs per version gave median
times of 8.21 and 8.17 seconds for adjacent pairs and 7.83 and 7.93
seconds for four triangles, baseline first.

The ownership test repeats the eight adjacent pairs. It releases the
last gate, closes and takes `gate1`, then repeats the merge after five
TCKs. The second merge must open `gate0`, preserve both data bytes
and keep the waits of two, five and two TCKs. At 64 branches both
builds and both replays passed. To stress the same case, change the
branch count and held gate in `test_sparse_merge_after_ownership_change`
to 1,024 and 1,023.

At 1,024 branches a static source run exited 2 after 76.42 seconds
under contention and retained prior output. A separate static flat
replay hit the scan solver limit at the second high write with
`gate1` held after 91.91 seconds. The dynamic flat replay reached
61.05 seconds. With less contention the baseline and updated static
builds both passed the source and two replays, matching the seven
dynamic scans byte for byte. The updated static source took 15.50
seconds and its replays took 14.13 and 11.92 seconds. Completion of
this larger repeated workload remains sensitive to host load.

### Scheduling qualification on 2026-12-24

The comparison starts at `b53e53d1`. Rebuild with the
[static recipe](#static-verification) and the same pinned Z3 4.13.3
source and flags in a separate CMake tree with
`-DZ3_BUILD_LIBZ3_SHARED=ON`. Use the shared install prefix in
`Z3_LIBS` for the dynamic build. The final archive from `make z3-deps`
gave the same static executable as the intermediate archive of the
same release's PIC objects. The static linker warns that glibc account
and service lookups may require matching runtime libraries.

| Generator | Executable SHA-256 |
| --- | --- |
| Saved dynamic | `cd65c00185ab03826cbcdd8318847541a87ac62d5cc4138d3a07525675830e5a` |
| Saved static | `53308fbf45fb3727f41f34a32c65df3c5355042151cb1ecf085ce2ffd12a1387` |
| Revised dynamic | `c57f00e2a6be0ec74a9c31eae6edd6066f0741c3506ede30555557125d6d5055` |
| Revised static | `9b1633357a47a962efaa9e248f8e029ec0699e96512eda2a9e6fdb1bce2dfcff` |

Both revised builds reproduced these 1,024-branch PDL hashes on source,
flat and generated replay. Flat ICL serialized identically. The objective
still minimizes prerequisite writes and then unsigned load XOR fill by
name. Selecting for shorter scans would change the
[equal-cost control](#eight-triangles-and-ownership-reconfiguration).

| Control | PDL SHA-256 |
| --- | --- |
| Eight triangles | `865a8e773bd72d2501f25efdd955480dcdb2de47291cc0a65768b851fc0b3e0b` |
| One ownership change | `8c111278146bb4614d2a7bc600efa4c2cf2f5a9726e8a2a4661ca96fe494cf81` |

A separate two-register comparison exercised the 32-bit threshold.
For total widths 31, 32, 33 and 65, the final register had 13 bits.
The first register used both index directions. All eight combinations
of input, inter-register and output inversion matched the saved
dynamic generator in both builds. The 64 cases checked writes followed
by modeled self-capture, both read values, zero status and identical PDL.

The [split verification commands](#verification-commands) used three
Make jobs and seven Python workers. Each build passed 2,061 generator
tests across all 103 scripts with zero skips and no failed scripts.
The 98 parallel scripts passed 1,893 tests. Each separate script exited
zero in both builds.

| Separate script | Tests per build |
| --- | ---: |
| `test_dependency_scheduling.py` | 28 |
| `test_independent_tap_phases.py` | 24 |
| `test_multiple_tap_scheduling.py` | 44 |
| `test_client_scan_controls.py` | 53 |
| `test_ordinary_read_scope.py` | 19 |

`make formatcheck namingcheck`, the remaining dynamic and static checks,
and the static runtime and flatten checks passed. The editor tests
passed on Vim and Neovim. The corpus reached 342/342 grammar and
120/120 scanner rules. Handwritten line and branch coverage was not
remeasured. Its [strict gate](../requirements.md#t1-handwritten-logic)
remains open.

Both builds passed 11,240 IEEE checks including 134 K04, seven offline
Tessent goldens and 114 directional comparisons. The ANTLR comparison
used Honza revision `333f8bc7a54964138ac14a34fde9e942c496436d` and
runtime 4.7.2. Its six tests passed. The additional raw
`python3 tests/antlr_diff.py --binary build/icl-format` comparison
exited 1. Of 2,576 files, 2,102 agreed, 310 were accepted only locally
and 164 only by the reference. The latter set exactly matches the
[adjudicated rejections](../../tests/cases/upstream/differential-adjudication.json).

`make model-corpus-check` and `test_tessent_icl_sources.py` passed.
The audit of 1,368 files found 1,818 effective modules, with 1,111
canonical results, 12 unsupported and 695 original elaboration failures.
All 33 modules in `tessent_merged_icl.icl` and 34 in its `_1` companion
reached canonical reserialization. Scheduling used the five
[full-chip requests](#full-chip-compatibility) separately. Both builds
matched the [direct and reverse hashes](#reproduction-and-results).
The archived exports produced five matching ordered applies on each
CPU and four on each PIC. CPU physical replay matched too. PIC lacks
the required TAP and rejected physical replay at the first apply.
Strict rejection preserved both existing artifacts. These checks used
archived outputs locally. No live vendor or hardware run took place.

### Three-write groups (2026-12-24)

Run `python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" -k
three_write_groups` with each [build](#verification-commands). At 64
branches, enumeration gives 3 writes for all six pairs of four gates,
6 for two disjoint cliques, 5 when they share gate3 and 6 when gate3
is held low. Two closed gates leave their pair uncovered. Five disjoint
cliques therefore need 15 writes. Keep the earliest name in each clique
low, including gate10 before gate8. Both grouped updates and the two-TCK
barrier survive. At 1,024 branches the scans shift 1,024 / 1,264 / 1,264
bits. Explicitly loading those 15 gates gives the same PDL as automatic
selection and both replays, SHA-256
`e7a83a07160d799d2ae6212a42248384f5db7a8606f54cac74e3f488c152bfaa`.

The baseline at `b53e53d1` found ten disjoint pairs. A diagnostic greedy
cover with 15 choices exhausted 16 conflicts even at 64 branches.
In a paired 1,024-branch trace the baseline found count 15 feasible
but left the proof without a certified tie after 431 and 437 ms.
Both fallback runs reported a resource limit. In three other paired
rounds on CPU 12, one of six dynamic sources completed. Five returned
the solver diagnostic with the previous output intact.

The new heuristic asks which two disjoint groups cannot both use their
current minima. An independent query caps just their union at the sum
of the two minima. Only UNSAT raises that sum by one and replaces both
groups. No preference or other group limit survives into that query.
Each successful join reduces the number of groups. This bounds the
search without enumerating partitions. The trace reached five
three-write groups and proved the unsigned tie. Joining before trying
the existing expansions failed both eight-triangle controls under load,
so the two-write path retains priority. The approach uses the
[greedy candidate and incremental cardinality ideas](#eight-triangles-and-ownership-reconfiguration)
as search aids. The original assertions, cost order and concrete replay
decide acceptance.

The following comparison isolates the join before changes to replay.
It used the [same host and per-process commands](#eight-triangles-and-ownership-reconfiguration),
GCC 16.2.1 at `-O2`, Z3 4.13.3 and Tcl 9.0.2. Source ICL and PDL were
218,309 and 270 bytes. Three unpinned alternating rounds per build ran
alongside other checks (one-minute load 9.3–13.5). All 36 processes
passed. Cells give median / worst wall seconds and maximum KiB RSS.
The varying load precludes attributing small timing differences to the join.

| Build | Source | Flat with source | Source with generated PDL |
| --- | --- | --- | --- |
| Dynamic baseline | 9.53 / 9.77, 156020 | 9.95 / 10.88, 157652 | 9.54 / 9.94, 125008 |
| Dynamic join | 8.38 / 9.24, 155644 | 8.97 / 10.05, 157216 | 7.33 / 9.17, 124932 |
| Static baseline | 9.67 / 9.74, 155240 | 9.83 / 10.50, 156736 | 9.69 / 9.93, 123264 |
| Static join | 8.39 / 9.29, 154896 | 8.76 / 9.53, 156416 | 7.37 / 8.88, 123324 |

With two static tests pinned to CPU 6, both baseline sources hit solver
limits. One of the first two join runs timed out at the 60 s flat
subprocess limit. Both retries passed in 42.93 and 42.83 s for the full
test. Both unpinned builds passed all 11 sparse tests, including the
17-write fallback. Forcing `rlimit=1` on the tight proof in a private
build gave two unknowns and optimizer success on the self-captured
triangle below. The modeled note was `0b10100101` and all six PDLs
(normal and forced, source plus two replays) matched byte for byte.

A final dynamic comparison included the replay change below. Three
alternating pairs on CPU 12 at lighter load (2.7–3.7) passed all 36
processes with the same clique hash. These samples measure the combined
changes. They do not resolve the earlier failures at higher load.

| Pair | Source | Flat with source | Source with generated PDL |
| --- | --- | --- | --- |
| Saved | 8.79 / 9.02, 156028 | 8.70 / 9.18, 157596 | 8.23 / 8.48, 125360 |
| Revised | 2.21 / 2.22, 155560 | 2.14 / 2.26, 157196 | 1.88 / 2.00, 125252 |

### Repeated ownership changes

Run the [dependency tests](../../tests/src/pattern/test_dependency_scheduling.py)
with `-k ownership` and `-k deep` separately. Each selection passed four
tests on the saved and revised generators in both builds. The full revised
script passed all 28 tests per build. The 64-branch oracle also ran
separately with `check_sparse_ownership_change(1024, repeat=True)` on
both revised builds. After each close and hold, the first pair switches
from gate1 to gate0 and back to gate1. The eleven frames shift 1,024 bits
initially, 1,112 bits on each reopening and 1,120 bits otherwise. Six
grouped updates retain 0xa5 and 0x5a across waits of 2, 5, 2, 7 and 2 TCKs.
The 217,122-byte model and 532-byte PDL give SHA-256
`002bb17ce59ebc79cddc52d1dd3d7ab48d1fc157270a4b3c2fe7fc5b283420c6`.
Neither standalone workload has TAP transitions.

A 20.06 s dynamic source trace (191,452 KiB) spent 15.81 s replaying
over twelve million register visits. Frame construction took 2.17 s,
optimization 1.03 s, prerequisite construction 0.21 s and prerequisite
proofs 0.27 s. Reusing a previous selector choice would miss the main
cost and could conflict with a new reservation. The revised replay
decodes a complete serial shift on a stable path once per frame. This
replaces one register walk per bit with one trace and a temporary map
of the active loads. No model or route survives a change in ownership.
The [replay guards](../src/pattern/pattern-generation.md#dependency-guided-scheduling)
retain per-clock checks where intermediate state can matter.

Three alternating rounds used the [same host and commands](#eight-triangles-and-ownership-reconfiguration)
as the clique tests. Each cell gives median / worst seconds and peak
KiB. The dynamic pair ran two processes together on CPU 10 with
`taskset -c 10` in separate directories (six samples per phase).
The static series ran one process at a time without affinity. A second
dynamic series ran alongside the seven-worker suite. These last two
series have three samples per phase. Other builds and checks overlapped
the measurements. One-minute load ranged from 8.3 to 15.6.

| Series | Source | Flat with source | Source with generated PDL |
| --- | --- | --- | --- |
| Pair, saved | 76.72 / 83.87, 198968 | 69.05 / 85.16, 200700 | 57.52 / 61.49, 143104 |
| Pair, revised | 13.02 / 13.70, 198612 | 13.57 / 14.82, 200544 | 14.21 / 14.80, 142060 |
| Static, saved | 21.13 / 38.96, 197404 | 19.49 / 41.77, 199468 | 21.31 / 40.64, 140648 |
| Static, revised | 4.11 / 5.83, 189664 | 4.07 / 5.87, 198964 | 4.19 / 5.71, 140428 |
| Alongside, saved | 31.47 / 40.82, 198224 | 39.38 / 41.33, 200880 | 36.53 / 39.82, 141640 |
| Alongside, revised | 5.91 / 6.06, 198984 | 5.91 / 6.49, 199440 | 5.71 / 7.12, 142036 |

All 72 diagnostic processes finished with matching output. Four saved
sources, four flat runs and two generated replays in the pair exceeded
60 s. The diagnostics let them finish. The harness still stops each
process at 60 s. No revised diagnostic exceeded that bound.

The 40-stage case (5,398 ICL and 310 PDL bytes) checks each visible
register against the route **before** the update. Closing gate20 and
gate10 preserves the hidden byte and the two protected bits. The
reopening scans shift 23 and 13 bits respectively. Both builds matched
all 47 frames and both replays, SHA-256
`d96f5d67eba06bbe5f99307bb88d4096e908c76b1580e7afe7a9ff8343a008e8`.
One unpinned source / flat / generated sample took 0.71 / 0.70 / 5.14 s
before and 0.74 / 0.74 / 4.91 s after on dynamic, 0.59 / 0.58 / 4.00 s
and 0.59 / 0.56 / 3.99 s on static. Peak RSS ranged from 79,248 to
86,432 KiB across the four triples. A pending read before release
reported the solver limit with the read and both reservations, exited
2 and preserved the prior file. Reachability remains unproved.

### Eight triangles and ownership reconfiguration

The 1,024-branch fixture uses 217,989 ICL bytes and 270 PDL bytes for
eight independent triangles. The first high write is to `pair[191:184]`.
The saved dynamic and static generators from the `b1821e93` checkout
both reported a scan solver resource limit and preserved the previous
artifact. A diagnostic with the sixteen canonical gate values written
explicitly reached the same targets and produced identical output.

The baseline trace found eight disjoint two-member conflicts. It ruled
out counts 9 through 14, timed out at 15, and then exhausted the full
optimizer. A greedy hitting-set candidate started from no drives,
recomputed coverage after each conflict, and exhausted the existing
sixteen-conflict cap without finding a feasible candidate. Its dynamic
run took 35.34 s and 720,512 KiB peak RSS, including fallback. A greedy
cover can suggest a feasible count. The exact count and unsigned load
tie still require proofs against the scheduler's assertions.
[Davies and Bacchus, Postponing Optimization to Speed Up MAXSAT](https://www.cs.toronto.edu/~jdavies/daviesCP13.pdf)

The successful trace used 29 checks. It discovered eight cores and
ruled out the first tight count. Each of eight proposed expansions
then passed a clean two-write lower-bound proof. The second tight
count was feasible and its unsigned tie proved. The same proof solver
keeps the immutable state across queries. Candidate discovery and
clean group checks run in memory against the same input.
The 64-branch shared-gate control has six routes and needs just three
writes. The test checks that result against exhaustive selection.
[Alviano et al., bounded cardinality constraints](https://www.ijcai.org/Proceedings/15/Papers/379.pdf),
[Martins et al., incremental cardinality constraints](https://arxiv.org/abs/1408.4628)

Measurements used GCC 16.2.1, Z3 4.13.3, Tcl 9.0.2 and a Ryzen 7 H 260
host with 16 logical CPUs. GNU time sampled each process with `%e %M`.
Each source run used `--icl source.icl --pdl source.pdl --output
result.pdl --debug` in a private directory. The two replays used
`debug/WideDependencies.icl` with source PDL and source ICL with
generated PDL. The triangle samples ran unpinned alongside other
verification work. Wall times are completion measurements at that
load.

| Executable | SHA-256 |
| --- | --- |
| Saved dynamic | `47b2aef7bf9fd3c57b2c1688ba4718c60d6e5572c3ac33dc0b95833f40b44c48` |
| Saved static | `961a718c5d25e0bb61ca8f826aff7b07b802e1be8253d251185051c239b6b505` |
| Dynamic | `12cc7260f254c5f4fbacab72f6d59066ea6bc01f6843155f6e3e5bb3fadc7db0` |
| Static | `62ef24c7d7bfcb25f3f401320d4d0de5c293143629ac445d01dca9689cd9d86d` |

| Eight triangles | Phase | Passed / run | Median / worst s | Peak KiB |
| --- | --- | ---: | ---: | ---: |
| Saved dynamic | Source | 0 / 1 | 30.00 / 30.00 | 727,292 |
| Saved static | Source | 0 / 1 | 33.22 / 33.22 | 935,992 |
| Dynamic | Source | 3 / 3 | 14.57 / 15.52 | 154,200 |
| Dynamic | Flat replay | 3 / 3 | 15.48 / 15.97 | 155,660 |
| Dynamic | Generated-PDL replay | 3 / 3 | 13.76 / 15.85 | 122,836 |
| Static | Source | 3 / 3 | 15.13 / 17.25 | 154,296 |
| Static | Flat replay | 3 / 3 | 14.36 / 16.66 | 155,800 |
| Static | Generated-PDL replay | 3 / 3 | 14.29 / 14.59 | 123,624 |

The oracle checks one setup scan and two grouped updates. The three
scans shift 1,024, 1,216 and 1,216 bits. The grouped updates contain
the high byte 0xa5, intermediate zero bytes, and low bytes 0x00 and
0x5a respectively. The held selector stays closed and the two-TCK
barrier separates the updates. All source and replay outputs had
SHA-256 `865a8e773bd72d2501f25efdd955480dcdb2de47291cc0a65768b851fc0b3e0b`.

Five pairs `(i, i+5)` give a separate control with equal write
counts. Canonical PDL opens gates 5–9, yielding 1,024, 1,104 and 1,104
shifted bits. Explicitly opening gates 0–4 yields 1,024, 1,064 and
1,064 bits. Both routes reach the requested bytes. Choosing the
shorter route would change canonical output. The canonical replay
hash was `76259b0f29eb5fdf48a55a95a09778aa6710ca9e3b678c286c10a2b78b298cdf`.

The ownership fixture uses 217,122 ICL bytes and 400 PDL bytes.
With two baseline processes pinned to CPU 12, the trace reached the
second high write with `gate1` held and exhausted the first 100 ms
assumption check. The full optimizer returned unknown at 2,000 ms.
The same proof passed in unpinned source and flat replay. With
fixed assertions prepared before the query, the first assumption
check reuses their internalization within the 400 ms proof budget.
Alternate fresh QF_BV and simple solvers, a local rewrite, an AIG
rewrite, and substituting the held value all showed residual
exhaustion in the paired runs.

Three paired repetitions launched two processes on CPU 12 for
dynamic and CPU 10 for static. Both CPUs were in the permitted
0–15 range. The baseline and candidate alternated on each CPU.
Other verification work overlapped these samples, with one-minute
load averages around 18–24 at the start of the first two repetitions.
All twelve pinned baseline sources exhausted at the first high write,
retaining the previous PDL. The candidate completed all 36 source and
replay invocations. The longest source run exceeded the unit test's
60 s subprocess timeout, so these diagnostic samples used GNU time
directly.

| Pinned ownership | Phase | Passed / run | Median / worst s | Peak KiB |
| --- | --- | ---: | ---: | ---: |
| Saved dynamic | Source | 0 / 6 | 113.56 / 118.11 | 248,260 |
| Saved static | Source | 0 / 6 | 92.82 / 93.66 | 332,808 |
| Dynamic | Source | 6 / 6 | 57.20 / 101.47 | 199,020 |
| Dynamic | Flat replay | 6 / 6 | 56.75 / 58.92 | 190,644 |
| Dynamic | Generated-PDL replay | 6 / 6 | 56.43 / 76.05 | 129,688 |
| Static | Source | 6 / 6 | 53.36 / 55.28 | 189,504 |
| Static | Flat replay | 6 / 6 | 53.86 / 55.87 | 191,168 |
| Static | Generated-PDL replay | 6 / 6 | 54.30 / 55.45 | 130,644 |

Three unpinned samples per build and version also used the source
and replay commands above, with one sample at a time per build.
Other verification work contributed to host load. The saved dynamic
build exhausted at the second high write in one source run and one
flat replay. The candidate completed every invocation. Each cell
gives passes / attempts, median / worst seconds, and peak KiB.

| Unpinned ownership | Source | Flat replay | Generated-PDL replay |
| --- | --- | --- | --- |
| Saved dynamic | 2 / 3, 13.70 / 72.76, 579,684 | 1 / 2, 39.80 / 66.42, 441,096 | 2 / 2, 17.71 / 23.04, 129,352 |
| Saved static | 3 / 3, 12.14 / 23.50, 189,508 | 3 / 3, 23.89 / 57.09, 526,644 | 3 / 3, 22.97 / 23.76, 130,780 |
| Dynamic | 3 / 3, 20.94 / 26.21, 189,060 | 3 / 3, 15.25 / 26.49, 190,588 | 3 / 3, 11.54 / 25.23, 129,680 |
| Static | 3 / 3, 20.00 / 23.94, 189,492 | 3 / 3, 20.09 / 25.41, 191,160 | 3 / 3, 15.79 / 24.67, 130,656 |

Another three samples per build ran alongside the seven-worker
pattern suite. The second and third samples ran the two versions
side by side with the same suite worker limit. One-minute starting
load averages ranged from 6 to 16 for those repeated samples. The
saved dynamic source and the saved static flat replay each exhausted
at the second high write in the first sample. Each cell gives
passes / attempts, median / worst seconds, and peak KiB.

| Ownership alongside suite | Source | Flat replay | Generated-PDL replay |
| --- | --- | --- | --- |
| Saved dynamic | 2 / 3, 25.65 / 95.90, 416,944 | 2 / 2, 64.08 / 64.20, 406,796 | 2 / 2, 23.73 / 24.53, 129,480 |
| Saved static | 3 / 3, 17.68 / 25.81, 189,652 | 2 / 3, 19.68 / 84.72, 410,224 | 3 / 3, 17.77 / 26.08, 130,760 |
| Dynamic | 3 / 3, 26.95 / 29.88, 189,028 | 3 / 3, 26.28 / 28.14, 190,636 | 3 / 3, 25.89 / 27.22, 129,484 |
| Static | 3 / 3, 18.58 / 29.07, 189,500 | 3 / 3, 19.90 / 26.28, 191,164 | 3 / 3, 17.82 / 24.84, 130,508 |

Seven frames shift 1,024, 1,120, 1,120, 1,120, 1,112, 1,120 and
1,120 bits. The fourth frame closes gate1 and the fifth opens gate0.
The waits are 2, 5 and 2 TCKs at their original boundaries. The four
grouped updates preserve both target bytes across the ownership
change. The canonical output and matching replays have SHA-256
`8c111278146bb4614d2a7bc600efa4c2cf2f5a9726e8a2a4661ca96fe494cf81`.

A disposable diagnostic set Z3's resource limit to one at entry to
`TightPrerequisites` for a feasible 64-branch triangle. Both tight
queries returned unknown and the original optimizer succeeded.
With a self-capture on target0 and a modeled read after the grouped
writes, the diagnostic reported 0xa5. Its source and both replays
were byte-identical to the uninjected build. The diagnostic omitted
the wait because modeled readback on this fixture rejects `iRunLoop`
histories. The separate blocked-ownership test leaves a read
pending with both route selectors held closed and verifies the
previous output byte for byte. On the four-control unsigned tie
fixture, the trace reached 32 prefix probes and then tried greedy
selection. Both builds produced the canonical unsigned loads for
32 and 33 changed bits, in both reset polarities and both replays.

A two-TAP control ran four applies with independent serial inputs,
including two mixed IR/DR `-together` updates and a final comparison
that sampled 0b1010. The same requests on a shared TDI and common
TCK failed at the shared-input clock qualification. With separate
clocks the shared input was restricted to one raw scan per apply.
Both rejections preserved the prior output. Cross-TAP capture and reset feedback,
capture suppression retaining shift state, and protected off-path
updates remain regression controls for any longer-horizon work.
See `test_cross_tap_control_and_capture_data_share_one_state`,
`TestMultipleTapResetSnapshot`,
`test_reserved_capture_suppression_retains_shift` and the native
off-path reservation check.

Both generators passed **2,056 tests across 103 scripts** with zero
skips, including all ten sparse cases under the original subprocess
timeouts. The seven-worker runs hit limits in three dynamic scripts
(`test_native_tap_ir.py`, `test_automatic_primary_readback.py`,
`test_modeled_data_readback.py`) and two static scripts
(`test_native_tap_ir.py`, `test_pattern_sets.py`). All five passed
their isolated reruns. The native dynamic and static verification
recipes, format and naming checks, the ANTLR comparison, and the
Vim and Neovim corpus checks passed. Each build passed 11,240 IEEE
checks including 134 K04 checks, seven offline Tessent goldens and
114 directional comparisons. The static comparisons used the
ordinary pattern-trace helper from the documented recipe.

### Repeated mixed groups and dependent TAPs

[IndependentTapPhases](../../tests/src/pattern/test_independent_tap_phases.py)
checks repeated groups on 2, 4, 16 and 32 four-bit lanes. Odd TAPs load
instruction 3 while their peers capture 0001 and retain 0010. Each group
writes instruction 3 on even lanes and data 5 then 10 on odd lanes. The
last apply reads 1010 with status zero and retains zero on even lanes.
Each lane shifts four bits per apply. A trace in `Solve` showed **four
one-frame solves** with cycle costs 10 / 10 / 10 / 9. For N lanes the
change costs are N/2, N, N/2 and 0. Sharing TDI on two lanes failed
the separate TCK and TDO requirement. With separate clocks it failed
the single raw scan requirement. Both preserved the preceding pattern.

The two-lane chain qualifies each child's select with its parent gate.
Both TAPs first load instruction 3 (10 cycles, two changes). Each target
access rules out horizons one and two before opening gate0, opening
gate1, then shifting the target and closing both gates. The longer lane
shifts 1 / 2 / 6 bits. The joint optimizer chose 24 cycles and four
changes for the write, then 24 cycles and three changes for the read.
Generated PDL has seven applies including setup.

A private diagnostic tried data instructions and the earliest possible
gate openings with a closed peer, then closed both gates on the final
scan. The 500 ms feasibility probe used temporary assumptions. On the
chain it found the same costs in 6–10 ms. The unhinted optimizer still
had to settle the objectives and ties. Removing child select gating
in a flat two-selector control with off-path updates gave an unknown
probe and a solver limit at horizon three, both with and without the
probe (3.36 / 2.71 s, 181132 / 176932 KiB, prior file intact). This
does not establish infeasibility. The later
[lookahead trial](#one-apply-lookahead-for-hidden-storage) covers the
ungated control when the next operation reads the same register.

The following are single unpinned samples on the
[same host](#eight-triangles-and-ownership-reconfiguration) at load
12.2–15.6. Bytes include ICL, BSDL and PDL. Each cell gives source /
flat / generated seconds, then maximum KiB. All 45 processes succeeded.
Use `--model_readback --debug` and the helper's `--bsdl` bindings on
source ICL. The flat model contains the bindings. Both test builds also
replayed generated PDL on flat ICL and checked flat reserialization.

| Lanes | Bytes | Saved dynamic | Revised dynamic | Revised static |
| --- | --- | --- | --- | --- |
| 2 | 4003 | 0.14 / 0.16 / 0.07, 114488 | 0.17 / 0.15 / 0.09, 114648 | 0.18 / 0.17 / 0.11, 119984 |
| 4 | 7391 | 0.23 / 0.22 / 0.12, 115632 | 0.23 / 0.24 / 0.13, 115796 | 0.25 / 0.28 / 0.14, 120968 |
| 16 | 27923 | 0.62 / 0.58 / 0.28, 122544 | 0.64 / 0.67 / 0.30, 122840 | 0.76 / 0.76 / 0.38, 128104 |
| 32 | 55571 | 1.03 / 1.11 / 0.52, 135676 | 1.07 / 1.02 / 0.56, 135704 | 1.48 / 1.51 / 0.74, 140836 |
| 2, chain | 5074 | 0.97 / 1.00 / 0.20, 115632 | 0.95 / 0.92 / 0.19, 115516 | 0.93 / 0.89 / 0.19, 120820 |

| Lanes | Generated PDL SHA-256 across builds and replays |
| --- | --- |
| 2 | `d8b34100c80514f33b58a446e90270c88e47936cadc237e425edff3307f38bfd` |
| 4 | `8f68694baf2cddd5ce1ebb34dddc00252d7c7e3fbc217697c213474e71ef37ac` |
| 16 | `bc15117e8769753800ecad3b229743b986b17f7a2a675f5064011f9c28afaac3` |
| 32 | `0dd9eb29bf11e49d54e05909f7ed21e711424524c43c42cb453dfb05a4efecdb` |
| 2, chain | `8b9e9e7358e0c590832919982f8265742b3d8d9733ec771516553de8596143aa` |

### One-apply lookahead for hidden storage

Run `python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen" -k ungated_selector_read`
and repeat with the static generator. Both TAPs start in instruction 3.
The request writes 10 to `c1.value` and reads it on the next apply.
The two preceding selectors capture unknown and shorten the return path
without disabling hidden shifts. With only one clock, opening the first
selector shifts its unknown capture into the second. Extra clocks from
the peer supply known padding. Closing both selectors on the write and
explicitly reopening them read back zero in the diagnostic control.

The original trial adapted the candidate and proof checks in `MinimumTapLoads`
to the padding requirement observed in that trace. With separate TMS,
it reloads the peer's current instruction during the first gate update.
With shared TMS it first selects
IDCODE on the peer. In that version the solver retained each shift and
named intermediate shift values and known masks every eight clocks.
The event work bound kept lengths and costs within 32 bits. Bit-blasting these bounded
constraints allows a fresh 500 ms query to exclude a lexicographically
better qualifying write after removing all phase and load hints.
Shorter write horizons are checked without the read restriction.
Forcing the cost proof to return unknown with `rlimit=1` in a private
build reproduced both original diagnostics and preserved prior output.

| TMS | Write frame TCKs | Write changes | Read TCKs | Total after setup |
| --- | --- | ---: | ---: | ---: |
| Separate | 10 + 7 + 11 | 6 | 11 | 39 |
| Shared | 10 + 37 + 37 + 37 | 7 | 37 | 158 |

These are modeled counts excluding the common 10-TCK setup. The
scheduler ranks qualifying writes at the shortest write horizon.
Switching the peer from IDCODE to BYPASS in an explicit extra apply
took 86 TCKs including readback. That schedule saves clocks but uses
one more write frame. There is no claim of minimum time across applies.

Three alternating rounds compared `ecbaa093` with the lookahead change
on the [same host and toolchain](#eight-triangles-and-ownership-reconfiguration).
The source files contained 1,204 ICL, 2,733 BSDL and 232 PDL bytes.
Run the fixture's source command with `--model_readback --debug` and
both BSDL bindings. Measure each process with `/usr/bin/time -f '%e %M'`.
Four processes ran concurrently on logical CPUs 4, 6, 10 and 12
respectively, alongside regression jobs at one-minute load 3.30–4.05.
Cells show median / worst wall seconds and peak KiB RSS.
The saved generator exited 2 in all
12 source runs with the solver limit and preserved the previous file.
Those times measure failure latency. All revised runs completed.

| Build and TMS | Saved source | Revised source | Flat with source | Source with generated PDL |
| --- | --- | --- | --- | --- |
| Dynamic, separate | 4.40 / 4.56, 412676 | 1.13 / 1.22, 200828 | 1.15 / 1.24, 200988 | 0.25 / 0.27, 83956 |
| Dynamic, shared | 5.00 / 5.30, 395024 | 1.95 / 2.13, 241612 | 1.91 / 2.01, 241712 | 0.30 / 0.33, 83672 |
| Static, separate | 4.41 / 4.55, 410792 | 1.12 / 1.23, 199084 | 1.13 / 1.21, 199464 | 0.25 / 0.27, 82388 |
| Static, shared | 5.05 / 5.22, 393504 | 1.92 / 2.14, 240104 | 1.95 / 1.99, 240796 | 0.30 / 0.34, 82792 |

Both builds returned `1010`. Comparing against 10 gives zero failures,
and comparing against 5 gives four. The tests also run generated PDL
on flat ICL. For the matching comparison, generated PDL SHA-256 is
`2c1515f845b0d0cc281609f8edc9ee686c4afca12cdff9f0addb9ad40c4baef0`
with separate TMS and
`68ce2f47efb8f0eb50bc789e1ac6f2dc962de7c0af4c8fe36236728831e1d8ed`
with shared TMS. A wait, a reserved peer selector, a bare `iTake` on
the target or a missing read leaves this fixture at the ordinary
scheduling limit. Shared TDI on the common clock remains rejected.
These checks use modeled readback.

Separate-TMS probes changed both register widths to 1, 8, 16 and 32
bits, setting the high bit and the bit two places below it when present.
Both builds returned the expected data and zero failures. Generated
PDL and flat ICL matched byte for byte across builds and replays.

At 64 bits (1,207 ICL, 2,733 BSDL and 268 PDL bytes), the unbounded
width trial added 1.62 s dynamic and 1.82 s static to failed source
runs alongside other tests. At `71ca426e` the scheduler skipped the trial above
32 bits. A debugger breakpoint on `HiddenTarget` confirmed that the
64-bit input bypassed it. After the other tests finished, sequential
runs on CPU 4 at one-minute load 2.31–2.54 took 3.16 / 3.23 s dynamic
and 3.18 / 3.26 s static (saved / revised), peaking at 421,708 KiB.
All four runs retained the same solver-limit diagnostic and prior
output. That check left reachability unresolved. The generator suites passed
2,062 tests in 103 scripts per build with no skips.

### Wide terminal shift histories

The [two-TAP fixture](../../../tests/src/pattern/test_independent_tap_phases.py)
sets the top nibble of each wide write to 0xa and the remaining
bits to zero. Run the same `-k ungated_selector_read` command above.
The greedy peer instruction choices come from `AdjacentLoads`.
Removing the width guard alone yielded a candidate but the independent
proof timed out. Changing the snapshot interval also failed to settle
both 64-bit cases reliably.

The alternative follows the shift recurrence in `ScanEvents`. When no
serial input consumes the intermediate contents of a multi-bit register,
record its incoming bits newest first. For width w and n enabled clocks,
append the original captured value to that stream and select bits
[w+n−1:n]. Apply the same rule to the known mask. This retains the
unshifted part of a short scan. A disabled shift or zero clocks leaves
the original value in place. One-bit selectors still shift individually.

For the 64-bit fixture the positive path lengths are 1, 2, 4, 32 and
66. The longer active lane determines the clock count. Predicates for
shifting or padding can change only at a path length or a difference
of lengths. The trial shares these comparisons and names the input
lengths and enables with equalities. It keeps each input bit distinct.
This reduced proof timeouts seen under load in the first history trial.
With at most 16 lengths, each terminal register needs one sample per
clock and at most 16 selections per frame. Signed counters use 10 bits
here and 11 for the 128-bit case, covering four frames of clocks,
overhead and load changes. Unsigned load comparisons keep their full
width. The 500 ms proof, 2,000 ms optimizer and 15 s attempt limits
are unchanged.

Three rounds alternated saved (`71ca426e`) and revised generators
on native Linux, Ryzen 7 H 260, GCC 16.2.1 at `-O2`, Z3 4.13.3 and
Tcl 9.0.2. One worker per case used logical CPUs 4, 6 and 10 in the
order below, alongside regression work at one-minute load 2.15–3.29.
The 64-bit inputs contained 1,207 ICL and 268 PDL bytes, the 128-bit
inputs 1,210 and 306. Both bindings used the same 2,733-byte BSDL.
Time each source invocation from a separate directory with absolute
paths to the generator and fixture.

```sh
/usr/bin/time -f '%e %M %x' taskset -c "$cpu" "$gen" \
  --icl "$case_dir/source.icl" --pdl "$case_dir/source.pdl" \
  --bsdl Probe0 "$case_dir/models.bsdl" --bsdl Probe1 "$case_dir/models.bsdl" \
  --model_readback --debug --output result.pdl
```

Cells give median / worst wall seconds and maximum RSS in KiB.
All 18 saved runs exited 2 at the solver limit and preserved prior
output. All 18 revised runs succeeded. The 128-bit solution took more
time and memory than the saved failure.

| Width, TMS | Build | Saved failure | Revised success |
| --- | --- | --- | --- |
| 64, separate | Dynamic | 3.25 / 3.56, 421508 | 2.08 / 2.11, 203972 |
| 64, separate | Static | 3.31 / 3.54, 419672 | 2.12 / 2.14, 221388 |
| 64, shared | Dynamic | 3.47 / 3.62, 420852 | 2.95 / 3.03, 221344 |
| 64, shared | Static | 3.59 / 3.71, 418980 | 2.97 / 3.00, 221016 |
| 128, separate | Dynamic | 5.85 / 5.90, 343560 | 6.24 / 6.59, 396792 |
| 128, separate | Static | 5.95 / 6.14, 341972 | 6.23 / 6.30, 395960 |

Both builds matched the experimental generated PDL and each other's
flat ICL. The SHA-256 values below refer to the matching comparison.

| Width, TMS | Generated PDL SHA-256 |
| --- | --- |
| 64, separate | `6efb32eed90c00418a564d50dda8793a925fcebf797db9066e81ae6d90ccce3d` |
| 64, shared | `bbf97b2351e43e080be36ac9e96ec9d8bd3eabb0a4ce1ba5c011d20616005823` |
| 128, separate | `e4d84dd6571df506cfc03a14f419d5129e54968d45e943a4ea261288aabb1517` |

With separate TMS the write uses three frames and retains the peer IR
comparison in the mixed frame. Shared TMS needs four common frames.
The next apply reads in one frame. Both 64-bit cases report zero or
64 mismatches against the value or its complement with identical
observations. The test compares source and generated PDL on original
and flat ICL and checks flat serialization again.

A disposable Z3 check compared the history expressions with single-bit
steps at widths 2, 4, 32, 33, 64 and 128. For every clock count from
zero through width plus three, both enabled and disabled, they agreed
for symbolic initial values, serial inputs and known masks.

In a private diagnostic build, setting `rlimit=1` on the independent
cost proof restored the saved solver-limit diagnostic and preserved
prior output in all three cases. At `077cd2cd`, a downstream shift stage,
a 512-bit peer, excess path lengths and a shared-TMS width above 64
also used ordinary scheduling. These results cover modeled readback
on the two-selector fixture. More stages or other routes can still
exhaust the solver budget.

### Extended two-TAP lookahead

Run the [selector tests](../../../tests/src/pattern/test_independent_tap_phases.py)
with `-k selector` on each build. These measurements extend the earlier
terminal-only trial above. The inputs use two parallel TAPs, independent
serial pins, four-bit instructions and a common clock. The same source
command and toolchain apply. The proposed changes come from the local
`AdjacentLoads` padding heuristic and the serial recurrence in
`ScanEvents`. No external model or device supplied the expected schedule.

For a register feeding another stage, take the stream slice described
above after each tick. Each consumer sees the producer's preceding
state, even on a hidden mux branch. One-bit stages use the incoming
sample directly. Only the exact clock count commits state. Explicit
equalities for register, fill and shift state at frame boundaries keep
later frames from re-expanding the full history. Both searches include
the equalities. This adds two equalities per stored value per frame
and needs no extra file I/O.

With separate TMS, the proposal repeats the peer instruction through
all but the last two frames. Shared TMS uses one common IR scan.
The proof drops all proposal constraints. It can partition better
solutions by the first differing peer mode among the first three
frames, plus the matching prefix. A shorter common-phase proof splits
only on the first choice. Each partition must be unsatisfiable. This
can cost up to four 500 ms queries for one candidate. Shorter horizons
still require an unrestricted write check. The signed counter bound,
fallback and scope are described in the
[algorithm](../src/pattern/pattern-generation.md#a-hidden-register-followed-by-an-immediate-read).

The cases below use a 2,733-byte BSDL and the following ICL / PDL
sizes in bytes. Each group ran on the indicated logical CPU.

- CPU 4 ran shared-TMS targets of 65 and 96 bits (1,207 / 268 and
  1,207 / 286) and 128 bits (1,210 / 306).
- CPU 6 ran 64-bit targets with a one-bit tail on separate (`t64`)
  and shared TMS (`t64s`), both 1,249 / 268, and a four-bit tail
  on separate TMS (`t64b`, 1,257 / 268).
- CPU 10 ran four selectors with separate TMS (`d4`, 1,444 / 232),
  three with shared TMS (`s3`, 1,324 / 232) and a one-bit tail
  reset to 1 (`t-var1`, 1,286 / 268).
- CPU 12 ran four selectors with shared TMS (`s4`, 1,444 / 232),
  three with separate TMS (`d3`, 1,324 / 232) and a four-bit tail
  reset to 9 (`t-var4`, 1,297 / 268).

The three- and four-selector inputs write four bits. The two nonzero
tail cases write `0xd2a570c3b6148f29` on separate TMS. Each saved
and revised build ran each input three times. Two workers alternated
saved (`077cd2cd`) and revised executables, reversing order in the
middle round. The columns give median / worst wall seconds and maximum
RSS in KiB. Costs exclude the setup and read applies. The one-minute
host load ranged from 3.88 to 7.11 on saved runs and 3.73 to 7.21 on
revised runs.

| Input | Frames / clocks / changes | Saved dynamic | Revised dynamic | Saved static | Revised static |
| --- | --- | --- | --- | --- | --- |
| s65 | 4 / 156 / 7 | 3.59 / 3.71, 333520 | 2.67 / 2.85, 250784 | 3.60 / 3.71, 331624 | 2.55 / 2.90, 253584 |
| s96 | 4 / 187 / 7 | 4.94 / 5.24, 330820 | 3.89 / 4.06, 279776 | 5.00 / 5.00, 328952 | 3.87 / 3.96, 282688 |
| s128 | 4 / 219 / 7 | 7.06 / 7.60, 343684 | 5.36 / 5.37, 354760 | 6.72 / 7.51, 341980 | 5.13 / 5.81, 361848 |
| t64 | 3 / 90 / 6 | 3.80 / 3.88, 324804 | 2.47 / 2.61, 229772 | 3.84 / 3.89, 323100 | 2.43 / 2.67, 234696 |
| t64s | 4 / 156 / 7 | 3.92 / 4.08, 324752 | 2.95 / 3.16, 252884 | 3.92 / 4.00, 323080 | 2.84 / 3.07, 255784 |
| t64b | 3 / 96 / 6 | 4.20 / 4.25, 340628 | 2.83 / 3.13, 267556 | 4.25 / 4.44, 336168 | 2.79 / 3.00, 266128 |
| d3 | 4 / 40 / 10 | 3.03 / 3.18, 242792 | 1.34 / 1.57, 190000 | 3.07 / 3.20, 240320 | 1.39 / 1.51, 193276 |
| s3 | 5 / 158 / 11 | 5.84 / 6.09, 396492 | 2.08 / 2.17, 184568 | 5.93 / 6.08, 393928 | 1.99 / 2.20, 202896 |
| d4 | 5 / 52 / 15 | 3.37 / 3.43, 247148 | 3.53 / 3.63, 196116 | 3.30 / 3.37, 244728 | 3.45 / 3.61, 199052 |
| s4 | 6 / 195 / 16 | 5.71 / 6.30, 404072 | 3.75 / 3.88, 201856 | 6.10 / 6.27, 400332 | 3.59 / 3.79, 204800 |
| t-var1 | 3 / 90 / 6 | 5.05 / 5.67, 573884 | 3.04 / 3.27, 266312 | 5.33 / 5.54, 572176 | 3.11 / 3.18, 263260 |
| t-var4 | 3 / 96 / 6 | 5.27 / 5.77, 326880 | 3.28 / 3.61, 259432 | 5.37 / 5.86, 325584 | 3.33 / 3.63, 264544 |

All 72 saved runs hit the resource limit and retained prior output.
All 72 revised runs matched the archived generated PDL and flat ICL
byte for byte. These figures compare successful scheduling with failure
latency. The four-selector separate-TMS write took longer than the saved
failure, and the 128-bit trial used more memory. Earlier variants
completed 66, 60 and 66 of 72 runs under varying load before frame
boundaries were named. A solver timeout still leaves reachability
unresolved.

Both builds also passed all 96 checks across the twelve cases with
flat ICL, generated PDL, both together and complemented expectations.
Inverting the expected bits preserved the modeled observation and
reported exactly the target width in mismatches. In a diagnostic
build, forcing an inconclusive proof on `d4`, `s4`, `t64` and `s128`,
or abandoning `d3` before preview, preserved prior output and the
saved diagnostic. These results cover the combinations listed here.
They do not establish a global optimum across applies.

### Combined selectors and sparse groups

On 2026-12-25 the two-TAP trial completed a 64-bit write and read
through three selectors and a one-bit downstream stage. The sparse
planner completed four independent three-group conflicts at 1,024
branches. Neither change increases a query timeout or a work ceiling.
These measurements cover modeled execution on a Ryzen 7 H 260 with
16 logical CPUs, Z3 4.13.3 and Tcl 9.0.2. The baseline is `e2b59ca7`.

Run the following cases on each generator built with the
[verification commands](#verification-commands).

```sh
python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen" -k selector
python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen" -k repeated_mixed
python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" -k three_group_conflict
```

The timing samples use the source invocation only, with `--debug`,
`--icl network.icl --bsdl Probe0 models.bsdl --bsdl Probe1 models.bsdl
--pdl source.pdl --output result.pdl --model_readback` for the selectors
and `--icl source.icl --pdl source.pdl --output result.pdl` for the
sparse case. GNU time recorded wall seconds and peak KiB. Three paired
rounds reversed the order in the middle round. The table gives successes
out of three, median / worst wall time across all attempts and maximum
RSS. The baseline timings include failed attempts and cannot establish
a speedup.

| Case | Build | Baseline | Revised |
| --- | --- | --- | --- |
| 64 separate TMS | Dynamic | 0, 5.00 / 5.05, 351940 | 3, 4.13 / 4.17, 269948 |
| 64 separate TMS | Static | 0, 5.11 / 5.14, 547376 | 3, 4.17 / 4.25, 267252 |
| 64 shared TMS | Dynamic | 3, 4.61 / 4.68, 281484 | 3, 4.88 / 5.05, 276524 |
| 64 shared TMS | Static | 3, 4.43 / 4.64, 279600 | 3, 4.85 / 4.90, 274156 |
| 96 separate TMS | Dynamic | 3, 4.59 / 4.63, 296224 | 3, 4.42 / 4.56, 297836 |
| 96 separate TMS | Static | 3, 4.52 / 4.63, 294164 | 3, 4.36 / 4.45, 295708 |
| Sparse | Dynamic | 0, 25.35 / 30.58, 1183652 | 3, 1.59 / 1.61, 156232 |
| Sparse | Static | 0, 25.09 / 29.32, 1164444 | 3, 1.58 / 1.65, 161676 |

| Revision | Dynamic SHA-256 | Static SHA-256 |
| --- | --- | --- |
| Baseline | `dffdcb3550159e422aa6105568deaa528c3f3b8b8e328faafb8ec8576055ac2c` | `e9bae02cb2a502ebd4803e09f251ead24196b4304f6355972410f9b861acf800` |
| Final selector comparison, `3e7806d0` | `102c0d355609c63a16d6ffa8b76ddd54d1c9be8797ba8713eb69b4b57dad4c15` | `c0e0a7f006eb56076063a399633bf25f20d1ba5e52e5c9d9a9dfa5a35ccd5bcd` |
| Wait and mixed groups, `0bb1973f` | `ea91ae6c98be39078e213fa9b884778b300d32dc69c77b66219530796b1cf21b` | `74e5efa3b3ab45384bf9f40c9737ba4404f5d6cb0b9c13c3b09e869fe3574891` |
| Sparse comparison, `496e226f` | `aa1517bfb547371a4aa98d93aa598df4745a6cb86426cf74277b618ca5400ce9` | `96fd0918588b31c905d33e3fabf4ab91600c7f0066ece973d64c4e88f6ee373b` |

#### Peer padding and one idle cycle

The 64-bit selector inputs were 1,368 ICL, 2,733 BSDL and 268 PDL bytes.
Logical CPUs 8 and 10 ran separate and shared TMS respectively.
CPU 12 ran the 96-bit terminal case. One-minute loads ranged from
3.44 to 3.81. The shared case took an extra 0.27 s and 0.42 s at
the median for dynamic and static respectively. All successful
outputs for each case matched byte for byte. An earlier baseline
sample on shared TMS completed only once in six attempts.

The original two-instruction prefix was feasible on separate TMS.
One instruction saved two clocks.
Zero instructions failed the candidate check. The downstream stage
adds the shift needed to open the third gate. Shared TMS retains one
common IR scan. The write alone costs four frames, 79 shifts, 21
overhead clocks and ten changes on separate TMS. Shared TMS costs
five frames, 168 shifts, 26 overhead clocks and eleven changes.

The local `AdjacentLoads` heuristic reuses the frame construction.
At four frames with separate TMS the final version takes two candidate
checks and four unhinted proof branches. The preceding horizons require three
unrestricted write checks and one unsuccessful candidate check.
The corresponding five-frame shared trial uses four unrestricted
checks, three candidate checks and four proof branches. These counts
exclude eligibility, replay and the one-frame preview. A proof branch
can still exhaust 500 ms. Forcing an inconclusive proof or discarding
the trial before preview retained the ordinary diagnostic and prior
output on the four-bit two-selector control.

The same four-bit control with `iRunLoop 1 -tck` previously exhausted
the write solver. An explicit gate sequence retained `1010` across
the wait. The regression checks one emitted wait, the implicit peer
comparison, four mismatches for `0101` and a second read. A two-cycle
wait, an intervening take, a held peer, suppressed capture and reset
feedback retained the original failure location and prior bytes in
the probes. Shared TDI still rejects the common clock. A forced
rotating peer failed during instruction setup, before the wait.
The separate `MultipleTaps.test_elapsed_data_register` control observes
state changes during a 250 ns wait on distinct clocks. It does not
exercise the new single-TCK stationarity check.

For the repeated mixed requests the four applies still used separate
one-frame solves. Each shifts four bits, with six overhead clocks in
each of the first three frames and five in the last. The small joint
opcode oracle enumerates the two four-bit instruction choices.
On CPU 10 three rounds per build ran each input alone and with three
processes sharing that CPU. All generated bytes matched the isolated
control. The maxima below combine both builds.

| TAPs | ICL + BSDL + PDL bytes | Alone / contended seconds | Peak KiB |
| ---: | ---: | ---: | ---: |
| 2 | 4,003 | 0.11 / 0.34 | 117480 |
| 4 | 7,391 | 0.14 / 0.46 | 118256 |
| 16 | 27,923 | 0.38 / 1.31 | 123300 |
| 32 | 55,571 | 0.78 / 2.75 | 131476 |

#### Three group limits in one conflict

Three disjoint pairs each require one open selector. Eight additional
routes contain every choice of one selector per pair. Closing one
selector in each pair would leave their triple inaccessible. Thus
one pair must open both members. The six-selector oracle checks the
four-write minimum with either an outside selector or gate5 held low.
Four disjoint copies use sixteen writes. The tests compose the four
name-ordered choices without enumerating all 24 drives.

The 1,024-branch input used 219,347 ICL and 270 PDL bytes on CPUs 6
and 8 at one-minute loads of 4.29–6.89. Z3 returned four successive
three-limit conflicts. Each six-member union failed the standalone
three-write cap with all outside drives free. The lower bound rose
from twelve to sixteen. Joining alone still exhausted the short tie
search. Reusing the existing prefix search before the final tie check
resolved the case. Each join uses one core and one additional proof,
with at most eight members and no subset enumeration or extra file I/O.
The method extends the [cardinality and greedy proposals](#eight-triangles-and-ownership-reconfiguration)
under the existing proof deadline. Discarding a proposed join on the
64-branch control reproduced the original output.

The three standalone scans shift 1,024, 1,376 and 1,376 bits, with
two idle clocks between the target updates. All six revised runs gave
PDL SHA-256 `0d35170dbc020e9b3b2cc2900484c8727a7146db78c51aa36db73252a9e43d87`.

#### Width and depth limits

The final dynamic probes used CPUs 2, 4, 6 and 8 at one-minute loads
of 1.78–2.40. Each row uses the same BSDL as above. The two-stage case
inserts a second one-bit register after the first on both TAPs.
An explicit sequence that opens the gates first reached both
four-selector wide targets on each wiring. The automatic trial
exhausted its budget there.

| Width | Selectors | Downstream bits | ICL / PDL bytes | Separate / shared TMS |
| ---: | ---: | --- | ---: | --- |
| 64 | 2 | 1 + 1 | 1290 / 268 | Pass / pass |
| 96 | 3 | 0 | 1326 / 286 | Pass / pass |
| 128 | 4 | 0 | 1448 / 306 | Limit / limit |
| 64 | 4 | 4 | 1496 / 268 | Limit / limit |
| 4 | 5 | 0 | 1564 / 232 | Limit / limit |
| 4 | 6 | 0 | 1684 / 232 | Limit / limit |
| 129 | 2 | 0 | 1208 / 306 | Limit / limit |
| 256 | 2 | 0 | 1208 / 382 | Limit / limit |

At 128 bits the five-frame proof on separate TMS and the unrestricted
shorter-horizon query on shared TMS were inconclusive. The five-selector
separate case also exhausted a shorter-horizon query. The remaining
five- and six-selector cases ran out of frames without a qualifying
proposal. Bypassing the width
guard privately reached both 256-bit targets but used up to 1,095,732
KiB. The 129-bit separate proof still ran out of time. The production
guards remain unchanged.

For widths 1, 4, 33, 64 and 128, symbolic data and known masks agreed
with single-bit stepping through a four-bit follower. The check covered
250 stop counts from zero through width plus three with both enable
values. For the boundary probes, two gates and six overhead clocks
added eight to the peer width. Widths 333 and 334 gave per-frame
bounds of 341 and 342. The trial permitted six and four frames
respectively, and both writes took three frames. At width 503
(bound 511) the write proof completed and the read preview hit
a solver limit. At width 504 (bound 512) the trial was ineligible.

In the separate 96-bit case the baseline completed six paired runs
on CPU 12. The intermediate version `496e226f` completed only one
at loads of 8.70–9.12. Restoring the original proof split alone still
failed twice. The final proposal uses a fresh solver with each frame's
control and instruction hints together. It preserves the existing
proof split for terminal storage. For a downstream stage it partitions
the proof on three peer modes starting at four data frames. In a
64-bit separate-TMS trace the longest branch with two modes took
496 ms. With three it took 313 ms. The extra branch costs another
query and still permits a timeout under contention.

#### Regression checks

Format, naming, dynamic and static checks passed, including static
runtime and flattening. Each build passed 11,240 IEEE checks, seven
offline goldens and 114 directional round trips. Both 1,024-branch
[control hashes](#scheduling-qualification-on-2026-12-24) matched
through all four replay directions.

The generator suites ran separately from Make. An early parallel run
hit the 64-bit separate-TMS limit in both builds. Two static scripts
also lost execute access during relinking. The complete rerun used the
finished binaries for all 103 commands per build, 2,080 tests each
with no skips. Under contention, the shared four-selector case hit a
solver limit on both builds. The dynamic run also hit limits on two
64-bit subcases and the separate 96-bit case. A focused static
96-bit run overlapped another worker on the same CPU and failed
during flat replay. With the other workers stopped, the three affected
dynamic tests on CPU 12 and both static deep-selector tests on CPU 14
passed at the original limits. This accounts for the failed methods
but does not guarantee completion under load.

Both merged Tessent ICL files reached canonical model construction
(33 and 34 modules). The model corpus check covered 1,368 files and
1,818 effective modules with 1,111 canonical, 12 unsupported and 695
original elaboration failures. Both builds repeated the five
[full-chip requests](#full-chip-compatibility), including reverse
replay, strict rejection, CPU physical checks and the expected PIC
rejection without a TAP. The checks used archived exports and local
models. No hardware or live vendor tool was involved.

The pinned Honza adapter tests passed. The optional differential
comparison returned exit 1 on the known differences across 2,576
files. Both parsers agreed on 2,102 files. Only the local parser
accepted 310 and only the reference accepted 164. The latter set
matched the adjudicated rejections exactly. All 342 grammar and 120
scanner rules ran. Handwritten line and branch coverage remains open.

### Greedy selector scheduling

On 2026-12-25, the [greedy scheduler](../src/pattern/pattern-generation.md#a-hidden-register-followed-by-an-immediate-read)
completed all 18 attempts on three networks where the joint search at
`bc1052ed` reached a solver limit every time. The failures preserved the
previous output. The 64-bit control completed on both revisions and
produced identical PDL. Only this control supports a timing comparison
between completed runs. Its median fell by 57% on the dynamic build
and 53% on the static build. The 128-bit case used more peak memory
than the failed baseline attempts.

Use the [selector commands](#combined-selectors-and-sparse-groups)
with the matching reads from `test_greedy_selector_read` and
`test_combined_selector_read`. The three paired rounds per build timed
source generation only, with the new executable first in round two.
GNU time measured wall seconds and peak RSS in KiB on a Ryzen 7 H 260
with Z3 4.13.3 and Tcl 9.0.2. Jobs on CPUs 8 and 10 overlapped other
regressions. One-minute load averages at launch ranged from 3.82 to
16.14. Each cell gives completions, median / worst elapsed seconds
and peak KiB across the three attempts.

| Target / selectors / downstream bits | Build | Baseline | Greedy |
| --- | --- | --- | --- |
| 128 / 4 / 0 | Dynamic | 0/3, 13.91 / 14.18, 354668 | 3/3, 10.41 / 10.91, 381108 |
| 128 / 4 / 0 | Static | 0/3, 14.41 / 15.35, 344548 | 3/3, 10.29 / 10.31, 386808 |
| 64 / 4 / 4 | Dynamic | 0/3, 8.19 / 8.25, 346340 | 3/3, 2.69 / 3.36, 212032 |
| 64 / 4 / 4 | Static | 0/3, 8.67 / 8.70, 238528 | 3/3, 2.83 / 3.56, 216924 |
| 4 / 6 / 0 | Dynamic | 0/3, 8.62 / 9.23, 238624 | 3/3, 1.77 / 1.83, 155528 |
| 4 / 6 / 0 | Static | 0/3, 8.76 / 9.25, 235664 | 3/3, 1.66 / 1.79, 160364 |
| 64 / 3 / 1 | Dynamic | 3/3, 8.31 / 8.35, 273152 | 3/3, 3.61 / 3.87, 252212 |
| 64 / 3 / 1 | Static | 3/3, 7.75 / 8.35, 268600 | 3/3, 3.64 / 3.69, 257816 |

The BSDL input was 2,733 bytes in each case. The write counts exclude
initial setup and the following read. Each IR or mixed scan adds six
clocks to the shift count. Each data scan adds five. With four-bit
instructions, the six-selector case needs IDCODE parking even on
separate TMS. The 128-bit case uses three mixed scans. These are
measured schedules without a proof of minimum cost.

| Target / selectors / downstream bits | TMS | CPU | ICL / PDL bytes | Write frames | Shifts + overhead | TCK |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 128 / 4 / 0 | Separate | 8 | 1448 / 306 | 5 | 148 + 28 | 176 |
| 64 / 4 / 4 | Shared | 10 | 1496 / 268 | 6 | 204 + 31 | 235 |
| 4 / 6 / 0 | Separate | 10 | 1684 / 232 | 8 | 228 + 41 | 269 |
| 64 / 3 / 1 | Separate | 8 | 1368 / 268 | 4 | 79 + 21 | 100 |

| Generator SHA-256 | Dynamic | Static |
| --- | --- | --- |
| `bc1052ed` | `102c0d355609c63a16d6ffa8b76ddd54d1c9be8797ba8713eb69b4b57dad4c15` | `c0e0a7f006eb56076063a399633bf25f20d1ba5e52e5c9d9a9dfa5a35ccd5bcd` |
| `304e597a` | `b2f8391f2cd84f9449ea5fb5ce026547d0a728224764b0a3003f77d2a83bf17d` | `0364c055e0af598d7838b0075be2217a05f48cc2495056b2b41667dfa6ba3fec` |

Both builds checked matching and complemented reads, the actual value,
mismatch count and required IR comparisons. Original and flattened ICL
gave byte-identical PDL in all four replay directions. A one-bit payload
visible only after the first gate opens forced a late rejection. The
result matched the baseline and preserved the payload. These checks
use synthetic models and modeled readback.

Each build passed 11,240 IEEE checks, seven offline goldens and 114
directional round trips. The 103 generator commands per build ran
separately from Make. All 2,082 tests per build passed with no skips
after one script rerun. Under contention, two dynamic 1,024-branch
cases failed. The eleven-route cycle reached the solver limit and
the three-group conflict exceeded 60 seconds on flattened input.
All 29 dynamic dependency tests passed on CPU 14 at the original
limits. Completion under contention remains uncertain.

### Counted TCK waits between a write and read

On 2026-12-25 the [hidden register scheduler](../src/pattern/pattern-generation.md#a-hidden-register-followed-by-an-immediate-read)
completed all 36 measured attempts on six workloads. The baseline at
`d883b4f8` reached a solver limit on all 36.
A private experiment that used only the joint search for waits longer
than one TCK completed 18 of 36. The six-selector and both wide cases
exhausted the search in that experiment. The production scheduler tries
greedy frames first. These results do not establish minimum clock cost.

#### Workloads

Use `IndependentTapPhases.selector_network` in
[the TAP tests](../../tests/src/pattern/test_independent_tap_phases.py).
Use the listed width, depth and downstream width with the default reset.
For shared TMS replace `TMS1` with `TMS0` in the BSDL. Each input uses
2,733 BSDL bytes. Both TAPs share TCK and have separate serial inputs.

| Case | Bits | Selectors | Downstream bits | TMS | TCK count | ICL / PDL bytes | Mismatches |
| --- | ---: | ---: | ---: | --- | ---: | ---: | ---: |
| two | 4 | 2 | 0 | Separate | 2 | 1204 / 302 | 0 |
| shared | 4 | 2 | 0 | Shared | 17 | 1204 / 302 | 4 |
| huge | 4 | 2 | 0 | Separate | 18446744073709551615 | 1204 / 320 | 4 |
| deep | 4 | 6 | 0 | Separate | 4097 | 1684 / 304 | 4 |
| wide | 64 | 4 | 4 | Shared | 11 | 1496 / 356 | 64 |
| maxwidth | 128 | 4 | 0 | Separate | 23 | 1448 / 414 | 0 |

Follow `test_selector_wait_preserves_capture` with decimal operands and
`iRunLoop N -tck`. Write 10 shifted left by the target width minus four
to `c1.value`. Compare the first read with the full-width complement
for nonzero mismatch counts and with the written value otherwise. The
second read always expects the written value. Leave the status uncleared.

#### Paired runs

Run both builds from the [verification commands](#verification-commands)
using a fresh fixture directory for each invocation. Set `gen` to the
absolute executable path and `cpu` to 8 for dynamic or 10 for static.

```sh
taskset -c "$cpu" /usr/bin/time -f '%e %M' timeout -k 2 40 "$gen" \
  --icl network.icl --bsdl Probe0 models.bsdl --bsdl Probe1 models.bsdl \
  --pdl source.pdl --output result.pdl --model_readback --debug
```

Three rounds per case reversed the order in the middle round. The
workers overlapped regressions on a Ryzen 7 H 260 with GCC 16.2.1,
Z3 4.13.3 and Tcl 9.0.2. One-minute load at launch ranged from 14.44 to 15.68.
Each cell gives completions, median / worst elapsed seconds and maximum
RSS in KiB. Failed times measure exhaustion and cannot show a speedup.
The 128-bit successes used more time and memory than the failed
baseline attempts. All invocations stayed within the 40-second limit.

| Case | Build | Baseline | Revised |
| --- | --- | --- | --- |
| two | dynamic | 0/3, 5.36 / 5.36, 412340 | 3/3, 0.86 / 0.87, 156068 |
| two | static | 0/3, 5.24 / 5.34, 410780 | 3/3, 0.84 / 0.84, 154032 |
| shared | dynamic | 0/3, 2.60 / 5.91, 394876 | 3/3, 0.93 / 0.96, 154344 |
| shared | static | 0/3, 2.62 / 2.63, 176628 | 3/3, 0.90 / 0.97, 152456 |
| huge | dynamic | 0/3, 5.59 / 5.59, 413060 | 3/3, 0.91 / 0.91, 156112 |
| huge | static | 0/3, 5.40 / 5.56, 411176 | 3/3, 0.82 / 0.83, 154068 |
| deep | dynamic | 0/3, 6.63 / 6.69, 369856 | 3/3, 1.87 / 2.00, 155492 |
| deep | static | 0/3, 6.42 / 6.59, 235604 | 3/3, 1.84 / 1.94, 153468 |
| wide | dynamic | 0/3, 5.44 / 5.46, 345932 | 3/3, 4.51 / 4.62, 212044 |
| wide | static | 0/3, 5.36 / 5.50, 339300 | 3/3, 4.47 / 4.49, 209964 |
| maxwidth | dynamic | 0/3, 12.49 / 13.13, 343900 | 3/3, 14.57 / 14.95, 382428 |
| maxwidth | static | 0/3, 12.39 / 12.61, 341788 | 3/3, 14.58 / 14.64, 380628 |

| Generator SHA-256 | Dynamic | Static |
| --- | --- | --- |
| `d883b4f8` | `4bc807b81523bad9fc929ab8b4a0b1bd4cdc043bf99d4a3b492b034db5f7dae9` | `c5fe165255c3a25637ea83682941a62e90c4ae14e555ac4a74b4a48e7d7fe5f4` |
| `85be7cc4` | `7e2cceac6dadfe0a95bae1a9dc712aa6e260111f65a78aca1c384dc4999ae2a1` | `3c7d4e1d591a8547312071c803bbb6becc6d92ceadef7cd5de528530b5cee8ba` |

#### Wait and capture checks

For both builds the checks covered selector loads, instruction captures,
exactly one wait, the actual value and the status after both reads.
The revised generators reproduced identical PDL from original and
flattened ICL with source and generated PDL. Flat ICL reserialization
matched. The baseline also replayed each explicit schedule with both
ICL forms. These are modeled observations without live hardware or
vendor validation.

The 15 controls per build covered the original one-cycle case, both
positions of `-tck`, a bare count, binary and hexadecimal operands,
zero, overflow, unknown bits, two waits, an intervening take, elapsed
and system-clock waits, shared TDI and held or unassigned resources.
Rejected cases preserved the first diagnostic and previous output.
An earlier write can fail before an invalid count is reached. A private
build also forced rejection after idle replay on two, deep and wide.
Both builds retained the original failure and prior file. A separate
diagnostic changed a selector on just the rising or falling idle edge
of the two-cycle case. Each edge independently caused rejection on
both builds, preserving the original diagnostic and previous output.

Each build passed 2,085 generator tests in 103 scripts without skips
or retries, including 33 independent TAP tests. Both also passed
11,240 IEEE checks, seven offline certified cases and 114 directional
round trips.

### Wide selector frames

On 2026-12-26, `bf093528` completed 48 of 48 requests. The baseline
at `df0909ad` completed 18 and reached its solver limit on 30. For the
128-bit target behind four selectors, dynamic median time fell from
16.87 to 3.05 seconds and peak RSS from 381,160 to 164,248 KiB.
Every completed baseline run produced the same PDL as the revised
scheduler. Times for failed attempts measure solver exhaustion.

The [greedy scheduler](../src/pattern/pattern-generation.md#a-hidden-register-followed-by-an-immediate-read)
uses bounded shift histories for the read preview, visible access and
explicit replay. Terminal registers need wide values at possible stop
lengths. A register feeding another shift stage still supplies its
previous bit and known mask on each tick. A separate 100 ms proof can
shorten the symbolic loop for early selector scans. Both optimizations
add work before solving. Longer paths with many live producers can
still exhaust the budget. The sequence has no global cost guarantee.

Use the [counted-wait inputs and command](#counted-tck-waits-between-a-write-and-read)
with the parameters below. Each pair of BSDL models occupies 2,733 bytes.
Only `wide` and `tail` share TMS. Both include four downstream bits.
The other six use separate TMS and no downstream bits. The first
expectation is the written value for `maxwidth` and `w192` and its
complement for the other cases. The matching second read retains the
first mismatch count.

| Case | Bits | Gates | TCK wait | ICL / PDL bytes | CPU | Frames / shifts / TCK excluding wait |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| wide | 64 | 4 | 11 | 1496 / 356 | 6 | 9 / 352 / 399 |
| maxwidth | 128 | 4 | 23 | 1448 / 414 | 8 | 8 / 416 / 460 |
| d6 | 128 | 6 | 17 | 1688 / 414 | 10 | 11 / 602 / 659 |
| w129 | 129 | 4 | 23 | 1448 / 414 | 4 | 8 / 419 / 463 |
| tail | 129 | 4 | 11 | 1498 / 414 | 10 | 9 / 547 / 594 |
| w192 | 192 | 4 | 23 | 1448 / 471 | 4 | 8 / 608 / 652 |
| w2 | 256 | 2 | 18446744073709551615 | 1208 / 546 | 6 | 6 / 784 / 816 |
| w256 | 256 | 4 | 23 | 1448 / 528 | 8 | 8 / 800 / 844 |

Run three rounds per build on a Ryzen 7 H 260 with GCC 16.2.1 at
`-O2`, Z3 4.13.3 and Tcl 9.0.2. Use the same CPU for each pair.
Dynamic runs started with the baseline in rounds one and three and
with the revised build in round two. Static runs reversed that order.
One-minute load ranged from 1.90 to 23.16 during concurrent regression.
Each cell gives completions, median / worst wall seconds and peak KiB.

| Case | Baseline dynamic | Baseline static | Revised dynamic | Revised static |
| --- | --- | --- | --- | --- |
| wide | 3/3, 6.34 / 6.37, 212,112 | 3/3, 6.56 / 6.87, 210,076 | 3/3, 2.17 / 2.18, 158,524 | 3/3, 1.92 / 1.99, 162,528 |
| maxwidth | 3/3, 16.87 / 17.27, 381,160 | 3/3, 15.56 / 15.76, 380,124 | 3/3, 3.05 / 3.26, 164,248 | 3/3, 2.44 / 2.58, 167,732 |
| d6 | 3/3, 11.65 / 13.00, 337,856 | 3/3, 12.21 / 13.00, 335,580 | 3/3, 3.58 / 3.66, 161,288 | 3/3, 3.49 / 4.38, 164,836 |
| w129 | 0/3, 12.85 / 14.23, 341,844 | 0/3, 13.61 / 14.44, 340,060 | 3/3, 2.56 / 3.18, 164,576 | 3/3, 2.48 / 2.78, 168,188 |
| tail | 0/3, 20.62 / 24.50, 596,588 | 0/3, 21.30 / 21.46, 594,688 | 3/3, 3.29 / 4.01, 161,648 | 3/3, 3.83 / 3.87, 165,296 |
| w192 | 0/3, 32.06 / 37.70, 347,216 | 0/3, 30.58 / 32.25, 346,028 | 3/3, 3.93 / 5.22, 187,596 | 3/3, 3.59 / 4.08, 191,264 |
| w2 | 0/3, 13.41 / 15.18, 572,332 | 0/3, 14.41 / 14.54, 570,220 | 3/3, 4.31 / 5.06, 188,700 | 3/3, 4.22 / 4.46, 192,220 |
| w256 | 0/3, 13.30 / 14.97, 572,128 | 0/3, 15.40 / 15.63, 570,120 | 3/3, 5.81 / 7.67, 200,556 | 3/3, 5.08 / 7.91, 203,928 |

The baseline binaries match the hashes for `85be7cc4` in the
[counted-wait comparison](#counted-tck-waits-between-a-write-and-read).
The following hashes identify the revised generators.

| Build | SHA-256 |
| --- | --- |
| Dynamic | `d657516d0232f0ff9e9fe44568f0fa3bfb1cf809fbd29e8d9e73be2192e292b5` |
| Static | `6c6686b159b6af47cc256530861e0feb60817e309f9822a34d408323dea76778` |

Both builds reproduced the saved schedules on original and flat ICL
with source and generated PDL. Flat ICL serialized identically. In the
earlier trial, the baseline could replay 12 of the 16 explicit schedules.
Both 256-bit cases exhausted its budget on each build. The independent
fixture model checked the eight saved schedules one bit at a time,
including hidden shifts, lane padding and actual capture data.
In `w256`, both lanes first load instruction 3. The peer reloads
that instruction on three mixed scans, then stays on its one-bit
data path for the fourth selector, the write and both reads.
The model counts 13 register value changes across the eight updates,
including hidden storage, treating an unknown value as a distinct state.

Run `python3 -B tests/src/pattern/test_independent_tap_phases.py "$gen" -k wide_selector_frames`
to check shared TMS with a 129-bit producer and a dense 256-bit
write with three peer instruction comparisons and a 23-clock wait.
Separate probes checked both TAP owners, an intervening take, a held
peer, two waits, ordinary payload storage and shared TDI. In both private
builds, writing the first selector of `w129` high issued one clock query.
Taking the peer selector without assigning it suppressed the query.
Inserting a one-bit payload before the first selector and writing just
the payload high also issued no query.

Forcing an inconclusive short-loop query reproduced `w129` and
`w256`. Rejecting `w129` after its read preview preserved the baseline
diagnostic and existing output on both builds.

Each build passed 2,087 generator tests in 103 scripts without skips,
11,240 IEEE checks, seven offline goldens and 114 directional round
trips. Two dynamic scripts hit time limits under concurrent load.
`test_simultaneous_client_interfaces.py` and
`test_automatic_primary_readback.py` both passed when run separately
with unchanged limits.

Both [1,024-branch controls](#scheduling-qualification-on-2026-12-24)
retained their hashes across all replay directions. All five
[full-chip requests](#full-chip-compatibility) matched in direct and
reverse replay. CPU physical replay matched and PIC rejected physical
access without an enclosing TAP. Strict mode rejected the ranged
`RefEnum` inputs and preserved both artifacts. These results use
local generators and archived exports. Live vendor and hardware
behavior remain unverified.

### Sparse selector cover and repair

On 2026-12-25 the [bounded cover search](../src/pattern/pattern-generation.md#greedy-selection-and-repair-on-one-scan-path)
completed all 18 paired attempts above the old 16-write bound. The
baseline at `11d2c823` reached a solver limit on those 18 attempts.
The 33-cycle needs 17 gate changes, the 63-cycle needs 32 and five
independent [three-group conflicts](#three-group-limits-in-one-conflict)
need 20. The counts refer to changed gates in one prerequisite scan.
The two target updates remain separate with two idle clocks between them.

#### Reproduction

Use both generators from the [verification commands](#verification-commands).
Run the [dependency suite](../../tests/src/pattern/test_dependency_scheduling.py)
with the original 60-second subprocess limit.

```sh
python3 -B tests/src/pattern/test_dependency_scheduling.py "$gen" -v
taskset -c "$cpu" /usr/bin/time -f '%e %M' timeout -k 2 60 "$gen" \
  --icl source.icl --pdl source.pdl --output result.pdl --debug
```

For the second command, use a fresh directory with the two source files
written by `run_sparse_merge`. The cycles use successive pairs with the
last gate paired with gate0. The four- and five-copy cases repeat the
six-gate conflict on disjoint gates. The 64-branch counterexample uses
the four pairs in `test_sparse_cover_repair_and_fallback`. All other
timed inputs have 1,024 branches. Each holds its last gate at zero.

| Input | CPU | ICL / PDL bytes | Changes |
| --- | ---: | ---: | ---: |
| 33-cycle | 8 | 218484 / 270 | 17 |
| 63-cycle | 8 | 220134 / 270 | 32 |
| Five conflicts | 10 | 220024 / 270 | 20 |
| 11-cycle | 8 | 217273 / 268 | 6 |
| Four conflicts | 10 | 219347 / 270 | 16 |
| Counterexample | 10 | 13488 / 262 | 2 |

The host was a Ryzen 7 H 260 with GCC 16.2.1, Z3 4.13.3 and Tcl 9.0.2.
The two workers overlapped regression jobs. One-minute load at launch
ranged from 13.14 to 17.19. The second of three paired rounds
reversed the execution order. Each cell gives completions, median / worst elapsed
seconds and maximum RSS in KiB over three attempts. Timings
include debug output. Failed runs preserved the prior output. They
measure exhaustion and cannot establish a speedup.

| Input | Build | Baseline | Revised |
| --- | --- | --- | --- |
| 33-cycle | Dynamic | 0/3, 36.69 / 37.49, 837436 | 3/3, 1.40 / 1.48, 151712 |
| 33-cycle | Static | 0/3, 38.70 / 40.95, 768692 | 3/3, 1.34 / 1.37, 157008 |
| 63-cycle | Dynamic | 0/3, 36.92 / 39.26, 879984 | 3/3, 1.32 / 1.35, 151740 |
| 63-cycle | Static | 0/3, 34.71 / 34.83, 932988 | 3/3, 1.13 / 1.14, 157028 |
| Five conflicts | Dynamic | 0/3, 37.68 / 38.63, 744176 | 3/3, 1.44 / 1.46, 151712 |
| Five conflicts | Static | 0/3, 37.92 / 43.03, 731280 | 3/3, 1.28 / 1.36, 157088 |
| 11-cycle | Dynamic | 3/3, 1.69 / 1.75, 156740 | 3/3, 1.40 / 1.42, 151452 |
| 11-cycle | Static | 3/3, 1.61 / 1.63, 155936 | 3/3, 1.34 / 1.34, 156752 |
| Four conflicts | Dynamic | 3/3, 1.83 / 1.85, 156120 | 3/3, 1.41 / 1.42, 151796 |
| Four conflicts | Static | 3/3, 1.72 / 1.74, 155320 | 3/3, 1.34 / 1.35, 156944 |
| Counterexample | Dynamic | 3/3, 0.12 / 0.13, 79452 | 3/3, 0.11 / 0.11, 78728 |
| Counterexample | Static | 3/3, 0.11 / 0.12, 78324 | 3/3, 0.10 / 0.10, 83924 |

For the 11-cycle and four conflicts, median elapsed time fell by
17–23% on these runs. The counterexample demonstrates why the repair
step matters. Greedy takes gate2 first and ends up changing three gates.
Opening just gate0 and gate1 satisfies all four targets.

A separate test ran two copies each of the 11-cycle and four conflicts
on one logical CPU per build. CPU 8 ran the dynamic baseline first.
CPU 10 ran the revised static generator first. Three baseline 11-cycles
completed in 44.08–44.90 s. Four baseline jobs timed out at 60 seconds
and one reached a solver limit at 59.07 s. All eight revised processes
matched the expected PDL in 3.80–3.83 s (dynamic) and 4.54–4.62 s
(static). Peak RSS reached 151,772 KiB and 157,004 KiB respectively.
One-minute load at launch ranged from 10.42 to 13.05. This was one
batch per configuration. All eight runs of the same baseline timed
out in an earlier batch. These samples show variation under contention
and do not establish a latency bound.

| Generator SHA-256 | Dynamic | Static |
| --- | --- | --- |
| `11d2c823` | `b2f8391f2cd84f9449ea5fb5ce026547d0a728224764b0a3003f77d2a83bf17d` | `0364c055e0af598d7838b0075be2217a05f48cc2495056b2b41667dfa6ba3fec` |
| `995738eb` | `4bc807b81523bad9fc929ab8b4a0b1bd4cdc043bf99d4a3b492b034db5f7dae9` | `c5fe165255c3a25637ea83682941a62e90c4ae14e555ac4a74b4a48e7d7fe5f4` |

#### Correctness checks

Both builds passed 32 dependency tests. All 14 saved networks and
48 small synthetic networks reproduced the expected PDL byte for byte
through original and flattened ICL with source and generated PDL.
Flattened ICL reserialization also matched. The small cases used an
exhaustive oracle over at most 11 gates. On odd cycles the independent
oracle rotated the one adjacent pair of open gates in an alternating
minimum cover and excluded any solution using the reserved gate.

The 64-cycle exercised the highest bits of both masks. A 65-row input
and a mux requiring both inputs of an AND matched the general scheduler.
Holding one required AND input low preserved the prior output and
reported a solver limit. A private diagnostic build discarded a
successful two-frame proposal just before publication. Both builds
then produced the expected output on the counterexample, 11-cycle and
four-conflict cases using the general planner.

A one-bit contributor can make the upper bit of a two-bit one-hot group
unknown. In the review regression, changing gate0 alone disables that
contributor and exposes both targets. The first implementation also
changed gate1. Both corrected builds use only gate0 and reproduce the
result in all four replay directions.

The real merged inputs in `tests/cases/pass/tessent/` used
`wrapped_pmm_ip` in `tessent_merged_icl.icl` (141,671 bytes) and
`gps_baseband` in `tessent_merged_icl_1.icl` (137,377 bytes). After
reset the first wrote 21 to `PM_MODE_TDR` and the second wrote 1 to
`gps_baseband_rtl1_tessent_edt_c1_ext_tdr_inst.tdr`. The baseline's two
and four applies respectively matched through all four replay directions.
These controls check fallback on local models. No hardware or live
vendor tool was involved.

Each corrected build passed all 2,085 generator tests across 103 scripts
without skips or retries. The independent TAP and argument reset scripts
ran on dedicated logical CPUs. In the first run before review, both
reset scripts hit a 30-second timeout under contention and passed in
isolation at the same limit. Each corrected build also passed 11,240
IEEE checks, seven offline certified cases and 114 directional round trips.

### Contended multi-TAP runs

With six processes sharing one CPU, all six baseline runs per build at
`1a52cf14` failed at both 16 and 32 TAPs with a scan solver resource
limit. The same requests succeeded in isolation. Reproduce from the
repository root on a host with CPU 0 available.

```sh
set -eo pipefail
for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
  export gen
  seq 1 6 | xargs -P6 -I{} sh -c 'taskset -c 0 python3 -B tests/src/pattern/test_multiple_tap_scheduling.py "$gen" MultipleTaps.test_multiple_tap_scale'
done
```

For four replays at 16 and 32 TAPs the dynamic baseline took 2.61 and
4.71 seconds. The first successful contended revision took 0.94 and
1.44 seconds in isolation, with peak RSS of 83,300 KiB across the two
scale tests (baseline 83,460 KiB). All six contended runs passed.
The 4-, 16- and 32-lane PDL matched the baseline byte for byte at
419, 1,493 and 1,945 bytes, each with two applies. The 16-lane test
requires routing before the load. The 32-lane request supplies the
instruction values itself. These measurements depend on host load.

At `eee56ad0` all six processes passed in each build with no other
test jobs active. The 32-TAP four-replay runs took 7.60–7.90 s dynamic
and 7.27–7.40 s static under that contention. Both builds matched the
baseline PDL at every width. While parallel generator, instrumented and
native suites were also running, the same six-worker test still reached
the resource limit at 16 and 32 TAPs. A solver limit cannot establish
unreachability. Record host load and run the command alone for comparison.

### Common-phase proofs

On 2026-12-21 at `9c948e38`, the 16-TAP source request found a greedy
setup but could exhaust the 500 ms cost proof. At 32 TAPs the source
already supplied every instruction. The 250 ms event check could
expire on either the original or generated PDL. Both paths could then
exhaust the two-second joint optimizer.

The cost proof now starts a fresh query with the original constraints
and no opcode hints. It must rule out every improvement in cycles,
changes and unsigned loads. With this change alone, twelve workers
running just the 16-TAP case passed on both builds after compilation.
At 32 TAPs only two dynamic and five static workers passed. During
dependency compilation the dynamic build had passed nine of twelve
at 16 TAPs and none at 32.

For a common phase with mandatory parallel TAP roots, the event proof
now sets every root selection to true and checks all register events
without the other constraints. This admits more states. If no mismatch
exists there, none exists in the original problem. Otherwise the full
check can use the rest of the same 250 ms budget. An inconclusive result
keeps per-tick shifts. Optional roots and client-dependent selection
retain the full check.

Use the [same two builds](#verification-commands) and run each worker
on CPU 0. Each checks 4, 16 and 32 TAPs. The updated twelve-worker rows
combine three rounds per build. The baseline used one round per build.

```sh
set -eo pipefail
failed=0
for n in 6 12 12 12; do
  for gen in build/icl-pattern-generation build/icl-pattern-generation-static; do
    export gen
    seq 1 "$n" | xargs -P "$n" -n1 sh -c '
      /usr/bin/time -f "worker=$1 wall=%e rss=%M exit=%x" taskset -c 0 \
        python3 -B tests/src/pattern/test_multiple_tap_scheduling.py "$gen" \
        MultipleTaps.test_multiple_tap_scale' sh || failed=1
  done
done
test "$failed" = 0
```

| Build | Workers per round | Passed | Solver limits | Median / worst wall s | Peak KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baseline dynamic | 6 | 6/6 | 0 | 13.59 / 13.65 | 83,276 |
| Updated dynamic | 6 | 6/6 | 0 | 12.72 / 12.75 | 81,956 |
| Baseline static | 6 | 6/6 | 0 | 13.63 / 13.71 | 83,108 |
| Updated static | 6 | 6/6 | 0 | 11.78 / 11.84 | 87,924 |
| Baseline dynamic | 12 | 0/12 | 21 | 19.93 / 21.72 | 192,060 |
| Updated dynamic | 12 | 36/36 | 0 | 25.97 / 26.49 | 81,956 |
| Baseline static | 12 | 5/12 | 10 | 22.66 / 26.82 | 191,708 |
| Updated static | 12 | 36/36 | 0 | 24.86 / 27.00 | 87,868 |

Failed subcases can stop before all four replays and one worker can
hit two limits. Compare completion rates at twelve workers. The
successful outputs matched the baseline byte for byte at 419, 1,493
and 1,945 bytes. The [scale regression](../../tests/src/pattern/test_multiple_tap_scheduling.py)
checks the complete PDL including inferred captures, opcode 3, name
order and both applies. The two-TAP clock gate control also checks that
a blocked, unknown or inverted gate preserves prior output.

During concurrent regression and native checks a further six workers
per build passed on CPU 0. The longest worker took 22.18 s dynamic
and 20.92 s static. The earlier [mixed-phase workload](#mixed-tap-scheduling)
also passed all nine workers per build on CPUs 0–3. These results cover
the measured load. Other jobs can still consume the solver's wall time.

### Full-chip compatibility

For the five ICL sources above, both generators reproduced the
direct compatibility hashes with the following request and commands.
Use [materialize_origin](../../tests/tessent_oracle.py) with each manifest
path and `build/icl_corpus_inventory` to write `$work/in.icl` in a fresh
directory. Set `top` to `cpu_top` or `piccpu` as appropriate. The strict
run rejected each original ranged `RefEnum` with exit 2 and preserved both
files. Repeat with `gen=build/icl-pattern-generation-static` in a fresh
directory. Both builds reproduced the pattern and flat ICL byte for byte
on flat-model and generated-PDL replay. These probes exercised only
ICL/PDL access. No live Tessent run was performed.

```sh
cat > "$work/source.pdl" <<EOF
iPDLLevel 1 -version STD_1687_2014
iProcsForModule $top
iProc oracle {} {
iReset
iWrite ${top}_rtl2_tessent_lbist_inst.bist_setup LongSetup
iApply
}
iCall oracle
EOF
gen=build/icl-pattern-generation
"$gen" --icl "$work/in.icl" --top_module "$top" --pdl "$work/source.pdl" --output "$work/out.pdl" --debug
sha256sum "$work/out.pdl" "$work/debug/$top.icl"
"$gen" --icl "$work/in.icl" --top_module "$top" --pdl "$work/source.pdl" --output "$work/out.pdl" --debug --strict-ieee
sha256sum "$work/out.pdl" "$work/debug/$top.icl"
```

### Earlier strict generator checks

| Case | Status | Regression |
| --- | --- | --- |
| Versioned level-0 output, §7.5.4 and §7.9.9(b) | Fixed. The designated procedure replays once. | [VersionedPdl.test_execution_and_replay](../../tests/src/pattern/test_icl_pattern_generation_main.py) |
| Mixed ordered inputs, §7.9.3(b) | Fixed. A continuation inherits the level and cannot disable reset checks. | [VersionedPdl.test_mixed_stream](../../tests/src/pattern/test_icl_pattern_generation_main.py) |
| Independent DataRegister selection, §6.4.9(o) | Fixed for [bound write controls](../src/pattern/pattern-generation.md#strict-icl-bindings). | [GeneratorProfile.test_independent_selections](../../tests/src/pattern/test_pattern_netlist.py) |
| Reconvergent reset and gated scan access | Verified. The two reset writes precede the leaf access. Only the main pattern opens the scan path. | [GeneratorProfile.test_strict_nested_release_and_route](../../tests/src/pattern/test_pattern_netlist.py) |

On 2026-12-20 the dynamic generator agreed with all 120 truth tables
formed by choosing two or three write enables from `a`, `b`, `~a`, `~b`,
`a & b`, `a | b`, `a ^ b`, `a & ~b` and `~a & b`. For each combination,
the check tried all four input assignments and required a way to activate
each register alone. This checks selection at one modeled state.

## Device evidence follow-up

The [nine-rule workflow](ijtag-verification.md#reference-evidence-and-limits)
now has positive, negative and incomplete reference cases. Device
qualification remains open for all nine rules. Preserve the successful
access results above. The new checks do not require instrument algorithms.

On 2026-12-20 the dynamic generator reproduced all five direct hashes
below. Reverse replay matched all five archived exports. CPU physical
PDL replay matched both exports and rejected a corrupted comparison
without changing earlier outputs. PIC physical replay required a TAP.
Strict generation still rejected the original ranged RefEnum
before replacing any output. The optional model helper produced these
compatibility inventories without authorizing any loads.

| Cases | Scopes per case | Scan registers | ScanMux rows | Elapsed seconds | Peak KiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| CPU 2 and 4 | 101 | 295 | 206 | 0.03 | 17,336–17,460 |
| PIC 73, 74 and 76 | 36 | 104 | 69 | 0.01 | 11,588–11,744 |

These are counts of modeled objects. For each selected revision, obtain
the hierarchical port inventory, reviewed access roles, TAP ownership
and allowed loads. Then compare observed register updates, reset levels,
selected branches and serial returns. PIC still needs its enclosing TAP
to establish controller-level behavior.

On x86-64 Linux, GNU time measured `build/ijtag_model` with the original
ICL, explicit top, compatibility profile, empty BSDL and load lists and
zero budget. For the [reference run](ijtag-verification.md#run-the-reference-design),
three invocations of the Python command with `--bench` and a fresh output
directory took 0.28–0.29 seconds and 38,512–38,724 KiB peak with Python
3.14.11 and Icarus 14.0. Yosys 0.71+ produced the inventory beforehand.
No baseline speed comparison was made.

## Baseline at `7fcc6b0e`

Both CPU runs hit the scheduler limit at source line 5 and at vendor apply 2 (line 14). Physical replay rejected the IR at apply 1 (line 8) for excess event work. All PIC modes stopped before the first apply at the shift-only host (reassembled line 480, original line 489).

Each cell gives elapsed seconds and peak KiB for one dynamic run using GNU time, with debug output enabled. The failed runs produced no usable patterns.

| Case | Direct | Reverse | Physical |
| --- | --- | --- | --- |
| test_2_cpu_top | 17.77 / 883764 | 18.85 / 900548 | 0.07 / 76996 |
| test_4_cpu_top | 17.70 / 883816 | 19.18 / 900648 | 0.07 / 77088 |
| test_73_piccpu | 0.02 / 35436 | 0.03 / 52700 | 0.03 / 52556 |
| test_74_piccpu | 0.02 / 35432 | 0.03 / 52552 | 0.03 / 52708 |
| test_76_piccpu | 0.02 / 35488 | 0.03 / 52644 | 0.03 / 52528 |

## Host and client controls at `54c84cb8`

The host sends `toBist[0]`, accepts `fromBist[0]` and connects the
source-less `ToShiftEnPort BIST_HOLD` to the receiving `ShiftEnPort`.
The return mux selects that input only for `100`. In all five requests
the upstream STI SIB resets to zero and stays closed. The receiver
therefore gets no capture, shift or update. The shift enable is inactive
even on the rising TCK edges that shift the selected branch. Shared
clock and reset connections remain effective, including the active-low
reset forwarded to the host.

IEEE 1687-2014 §§6.4.6.8, 6.4.6.11, 6.4.16 and 6.7(a) distinguish
shift enable from select. For a directly wired non-broadcast pair with
no separate select, the active serial path qualifies the implicit shift.
Nested implicit selects follow the selected segment. Explicit drivers
still govern their own controls. Sections 6.4.6.17–18 and 6.8 govern
clock forwarding and polarity. The standalone client accepts an unlisted
nested scalar TCK only when it traces to the same root clock without
inversion.

[ClientScanControls](../../tests/src/pattern/test_client_scan_controls.py)
covers the PIC route in `test_nested_sib_client`. The reduced
`test_host_shift_control_isolation` compares a bypassed branch with
the same network without that branch, opens and closes it, checks
reset and readback, and rejects inverted, missing and unknown connections
while preserving previous output.

## Inserted TAP at `516ef921`

The CPU's scan-only request now uses the existing exact inserted TAP
replay. It recomputes the selected path after each update and validates
prerequisites on a trial state. A gate-level trace had 2,690 work units
per cycle. Using the maximum width plus one would charge 2,334,920
units even for the IR. Each selected scan instead charges its width
plus six navigation cycles against the unchanged 1,048,576 limit.

Both CPU exports have the following scan order. Each scan starts and
ends in Run-Test/Idle. The entry TMS bits are `1100` for IR and `100`
for DR. TMS rises on the last shift and `10` completes the update and
return to idle. TDI and expected TDO are in time order. An `x` marks
an uncared comparison.

| Scan | Prior IR | Bits | Work bound | TDI | Expected TDO | Update |
| --- | --- | ---: | ---: | --- | --- | --- |
| IR | 1111 | 4 | 26,900 | `0000` | `1000` | Select IJTAG |
| DR | 0000 | 2 | 21,520 | `10` | `00` | Open SRI |
| DR | 0000 | 6 | 32,280 | `100010` | `100000` | Open endpoint |
| DR | 0000 | 13 | 51,110 | `1000100100000` | `1000100000000` | Open control SIB |
| DR | 0000 | 22 | 75,320 | `1000100101000000000000` | `10001000x0000000000000` | Write `001`, retain route |

The four DR scans update 2, 6, 13 and 19 registers respectively.
The sibling register SIB stays closed and `bist_en` stays zero.
Consequently `capture_phase_size` receives no capture, shift or update.
Untouched registers retain first-load or previous-load fill independently
of unknown modeled contents, subject to reset (IEEE 1687-2014 §6.4.8 m–o).

[MultipleTaps](../../tests/src/pattern/test_multiple_tap_scheduling.py)
covers first-load fill and closing the SIB on the target update in
`test_inserted_nested_sib_first_load`. The pre-update comparison survives.
In `test_inserted_short_ir_with_long_inactive_branch` a four-bit IR
succeeds with 1,100 bypassed bits. Selecting the excessive scan or
corrupting the IR comparison still fails. The reduced run stopped at
the first scan before the fix (0.10 s, 67,240 KiB). The complete test
including both negatives took 0.21 s and 84,564 KiB after the fix.

## Reproduction and results

Use `materialize_origin` in [tessent_oracle.py](../../tests/tessent_oracle.py)
with the manifest path for each hash. Run the request and reverse replay
separately with `--debug`. Repeat reverse replay with `--physical_pdl`.
For each successful mode, repeating the request on the flat model and
replaying generated PDL on the source reproduced both output files
byte for byte. The two builds also agreed. Compare reverse results with
`grouped` in [tessent_roundtrip.py](../../tests/tessent_roundtrip.py),
using entry `oracle` for the export and the empty entry for local output.
The original request omits the vendor's explicit DR comparisons.

Changing the vendor target read to `001` failed CPU physical replay at
serial bit 9 and preserved the prior PDL and flat ICL. Strict generation
rejected all five ranged `RefEnum` inputs in both builds. This check
used the original spelling throughout.

| Artifact | SHA-256 |
| --- | --- |
| CPU export | `b768cdf6bacb6f86535bddeb942f355de34ef397333b0a988b44a4f709370ee6` |
| CPU direct | `dce2f393dbd37c7b6aee9b6608e6d9ee5a24abeacb507308df454cc0c52c87f2` |
| CPU reverse and physical | `e9427662a5f22ce674ff9e3fbddd9d659bcff9d023ab7af4a43e12ddde69aea2` |
| PIC export | `26b0a1c8aae290c3407b09a3d5e9bd8778bdc860dc35c2c01bff4b4fdff4163c` |
| PIC direct | `b13706fa68f62a7d67d5959aa6ad2ee3114e260266a7887e9255d55814d8925d` |
| PIC reverse | `94e7c27023e33ed80984b37ead67ce6fcc1c943b807e487601a5a78cafa1f485` |
| Dynamic generator | `86b23968ba32c6a878964dc0523d143c19c0d7506419c40800bdd278b790693a` |
| Static generator | `3fb90a6c0c26708a7586654cab9c332e8ef2260e1da0093c0d21473175136e7b` |

One dynamic run with the same units as the baseline follows. The CPU
requests now complete in 47 shifted bits each. The three PIC requests
each shift 50 bits. PIC physical timings cover the diagnostic only.
These samples include concurrent test load.

| Case | Direct | Reverse | Physical |
| --- | --- | --- | --- |
| test_2_cpu_top | 0.95 / 135876 | 0.56 / 95728 | 0.54 / 95576 |
| test_4_cpu_top | 0.86 / 135880 | 0.50 / 95784 | 0.54 / 95648 |
| test_73_piccpu | 1.87 / 85492 | 1.72 / 82108 | 0.07 / 69944 |
| test_74_piccpu | 1.59 / 85632 | 1.76 / 82100 | 0.06 / 69804 |
| test_76_piccpu | 1.80 / 85500 | 1.73 / 82260 | 0.07 / 69936 |

## Regression checks

Before the handoff, both builds passed 1,995 generator tests across
103 scripts with no skips, including
`ArgumentResetSources.test_physical_route_trace_and_work_limit_causes`.
With eight scripts in parallel, `test_multiple_tap_scheduling.py` hit
solver limits on both builds and `test_ordinary_read_scope.py` exceeded
the ten-second limit at 1,024 bits (13.54 s dynamic, 10.69 s static).
Each complete script passed when rerun separately at the original limits.
The slowest corresponding sparse reads were 6.09 s and 4.77 s.

Both builds passed the TAP, scheduler, flatten and symbolic checks.
The model corpus, ordered Tessent sources, seven offline Tessent goldens
and 81 directional round trips passed. The five exports here were the
remaining exceptions among 43 exports from 71 historical probes. The
other 38 archived comparisons were outside this rerun.
