# Remaining pattern generation requirements

The [model coverage matrix](pattern-model-coverage.md) describes the supported
subset of the experimental retargeter. The requirements below define additional
acceptance tests. Keep existing success cases and diagnostic regressions when
extending a behavior. Use [IEEE 1687-2014 and Tessent](../../requirements.md#l3-reference-authority)
in that order for external evidence. Device qualification is outside
these software checks.

## Indexed clock and resource operations

The [index comparisons](pattern-retargeting-references.md#pdl-target-indices)
check the selected clock root and emitted wait count. They establish
no delivered pin cycles. The reservation cases exercise
indexed scan gates. In [SystemClocks.test_merged_calls_preserve_taken_clock_frequency](../../../tests/src/pattern/test_system_clocks.py),
the scalar clock holds its divider through two waits before release.
The indexed variant forwards `child.out(1)` to `root(4)`. The waits
are 9, 12, 10, 15 and 20 on source, flat and generated replay. Changing
the frequency after release succeeds. Pattern-set cleanup with several
clock owners remains a separate case.

## Ordered PDL inputs

The [strict source checks](pattern-generation.md#ieee-generator-checks)
now retain the declared level and binding across headerless continuations.
[Pending redefinition](../../../tests/src/pattern/test_icl_pattern_generation_main.py)
checks that queued operations use the earlier caller's target and clock.
The replacement changes subsequent calls. Joined and split input agree
on replay. Deferred operand failures retain the original procedure,
call and apply locations. Keep these controls when extending Tcl handling.

The [pin release cases](../../../tests/src/pattern/test_icl_pattern_generation_main.py)
cover both release values, reassertion, explicit release, a protected
neighboring bit and a pending comparison. A two-bit reset mux also
checks a call that supplies a taken or held bit before the access.
Test more complex reset
expressions against the actual caller text. Main generation can supply a
missing prerequisite and conceal an incomplete rewrite.

## Multi-file ICL validation

The [strict library tests](../../../tests/src/pattern/test_pattern_design.py)
cover constraints that can be decided from the supplied definitions. For a
missing external module, two uses can contradict one another even when
neither use alone is invalid. A consistent set of uses still needs validation
against the actual module when it becomes available. A restored flat top
provides the selected graph. It cannot recover every original source
declaration for libraries that instantiate the unflattened top.

For [implicit vector resets](pattern-retargeting-references.md#ordered-definitions-reset-vectors-and-runtime-declarations),
compare the modeled TRST pin with each downstream reset during assertion
and release. Keep vector-only TCK forwarding separate
until there is evidence for the intended bit association.

## Scan topology and controller events

The following finite checks delimit the event evidence.

- [Shared midpoint](../../../tests/src/pattern/test_fixed_scan_fanout.py)
  shifts all 16 four-bit streams through a two-bit register feeding
  one-bit and two-bit branches. Both sample the same old output. A fixed
  mux on the shared return preserves captures of 13 and 5 and counts
  five mismatches.
- [Named shared returns](../../tests/tessent-ijtag-access.md#binding-and-timing-controls)
  with independent selects replay the fixed route and a switched
  two-register path. The latter needs a separate selector load.
  General overlapping raw shifts still need per-edge ownership checks.
- [Parallel raw](../../../tests/src/pattern/test_modeled_parallel_raw.py)
  checks all 64 words on disjoint four-bit and two-bit chains. Each
  capture returns the preceding load and status counts each mismatch once.
  Literal selectors and complete identical rows retain inversion.
  A shared raw return still rejects before publication.
- [Feedback](../../../tests/src/pattern/test_modeled_data_readback.py)
  checks 12 released initial states of a three-bit shift with two sinks.
  A transient unmasked XOR pulse clears both sinks even when the final
  selector is zero. Masking the pulse preserves both.

The following requirements extend beyond these fixtures.

- Assume IEEE 1149.1 TAPs for [controller-driven generation](../../requirements.md#pattern-generator).
  The [typed controller and child FSM](pattern-generation.md#operating-a-tap-from-icl-alone)
  work with or without Tessent identification attributes. Preserve
  [IDCODE reset and BYPASS replay](pattern-generation.md#reading-idcode-after-reset)
  when extending TAP routing. Custom controller synthesis and arbitrary
  state-machine inference are outside scope. Preserve the BSDL requirement
  for standard AccessLinks. Follow the
  [project reference order](../../requirements.md#language-conformance-and-references)
  for decisions IEEE 1687-2014 leaves open.
- Extend [strict generator checks](pattern-generation.md#ieee-generator-checks)
  to full handoff validation against a matching simulation model. Compare
  implicit and explicit controls, independent select paths and host outputs
  tied low. The software checks detect specific missing pins and duplicate
  selectors. General unique selectability needs a reachability proof.
- Extend the asynchronous reset checks for direct and forwarded reset
  muxes to nested computed selectors and multi-controller boards. Establish
  which controllable pins can be prepared before TRST assertion, and
  preserve legitimate local reset behavior during normal operations.
- Extend [fixed TMS and TRST routes](pattern-generation.md#tessent-generated-tap-controllers)
  to switched and multi-stage mux paths. Prove each selector at every
  required TAP transition, including asynchronous reset. Compare against
  independently measured controller signals for physical claims.
- Extend input readback beyond direct, ungated output mirrors to switched
  paths, read callbacks and aliases requiring simultaneous access.
  [The 4,096-bit mirror](../../../tests/src/pattern/test_ordinary_read_scope.py)
  checks a single observed bit and no added drives on a fixed path. Retain
  the existing [independent register and input checks](pattern-retargeting-references.md#mirrored-input-history-and-mixed-reads)
  when qualifying new routes. Verify that two independently enabled paths cannot
  produce conflicting histories for one logical input. Preserve the
  scan-interface select exclusions in §§7.9.10(a) and 7.9.11(a).
- Extend [interface overrides](pattern-generation.md#override-a-standalone-scan-interface)
  to driver preparation through storage, mux-selected serial inputs,
  multi-register lanes, independently active broadcast groups and raw
  shifts. Check ownership and control timing across merged calls. The
  fixed-client cases in §7.9.13 cover dedicated scalar primary drivers.
- Extend ordinary and raw access beyond a single selected return to
  independently controlled, overlapping scan paths. Check simultaneous
  requests, shared update ownership and the effects of different shift
  counts on shared storage. Preserve the unique active-source requirement
  of IEEE 1687-2014 §6.4.14 at each active one-hot group.
  [Shared midpoint comparison](pattern-retargeting-references.md#shared-midpoint-comparison) · [Board STIL comparison](pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)
- Extend beyond [fixed-width leaves on scalar one-hot routes](pattern-generation.md#select-an-opaque-leaf-through-a-one-hot-return),
  disjoint named chains and ordered TAP applies. Cover parallel opaque
  intervals, leaves whose own width changes, shared or independently gated
  routes and interleaved raw merges whose length, return and
  reservations vary by phase. Check exact shifted lengths, preserved known
  fills and unknown captures through source, flat and generated replay.
  Compare the visible modeled control separately from the opaque interval.
  [Opaque selector comparison](pattern-retargeting-references.md#opaque-child-with-a-modeled-selector-output) · [IEEE terminology and vendor limits](pattern-retargeting-references.md#remaining-retargeter-work-and-independent-references)
- Generalize independently gated and serial-derived capture, shift, update
  and reset events. Cover changing feedback-derived reset, shared ownership,
  and reconvergent controls with a model that checks pre-edge sampling,
  post-edge updates and transient reset history. Keep asynchronous TRST,
  synchronous TAP reset and the instrument reset distinct. Use IEEE 1687-2014
  §§6.4.6–8 and compare the modeled TAP events with Tessent.
  [Native TAP timing references](pattern-retargeting-references.md#native-tap-controller-timing) · [Independent derived-clock test](pattern-retargeting-references.md#derived-tck-with-a-root-reset)

## Clocks, elapsed time and physical output

[Two active TAPs](../../../tests/src/pattern/test_multiple_tap_scheduling.py)
with rotating scan values and enabled data storage now replay a 250 ns
minimum. At 100 ns on both roots, three cycles leave the saved bits at
0 and 1. At 100 and 200 ns, four and two cycles leave both at zero.
A transient change to a reserved bit rejects in either case. These are
modeled events. STIL export still requires scan-only storage. With the
same model, `--stil out.stil` and per-root timing, the exporter rejects
the DataRegisters before scheduling either the elapsed or counted wait.

The [timing controls](../../tests/tessent-ijtag-access.md#wait-and-replay-controls)
separate duration from edge order. At a known 100 ns period, three
cycles cover 250 ns. With two roots, the order of falling edges can
still change the result. Keep the 70, 75 and 80 ns feedback cases when
extending the scheduler. Require a unique observable history before
accepting coincident updates.

- Extend `iRunLoop -time` beyond [one root client TCK with gated or inverted children](pattern-generation.md#elapsed-waits-on-a-standalone-scan-client)
  to frequency-changing paths, independent clocks and external waveforms.
  Check mixed storage with feedback and asynchronous resets.
  IEEE 1687-2014 §7.9.17 sets a minimum elapsed
  interval with clocks running. Establish which clocks advance, their phase
  and actual sampling edges, including coincident edges that currently depend
  on ordering. Check elapsed duration, edge count, sampled values, final
  TAP/scan state, and earlier readback history. If Tessent cannot encode
  the timing, record the comparison as unresolved.
  [Unequal-period comparison](pattern-retargeting-references.md#unequal-period-elapsed-wait) · [Capture-coupled timing test](pattern-retargeting-references.md#capture-coupled-elapsed-waits)
- Qualify more clock/reset source relationships and assignment forms, including
  ambiguous implicit selection, clock inversion and differential phase
  relationships, and source/frequency restoration through owned and forwarded
  clock paths. Use IEEE 1687 clock port and override rules and exercise both
  explicit and default source/period changes. Preserve negative tests for
  unfixed timing and unsupported source kinds. [Clock and source clause map](pattern-retargeting-references.md#source-terminals-and-oscillator-comparisons)
- Check the timeplate and modeled pin map at every apply and cleanup
  boundary. A decoded vector stream establishes modeled timing on that
  fixture. Actual tester timing requires separate qualification.
  [Independent pin replay](pattern-retargeting-references.md#tessent-hierarchical-tap-and-board-replay)

## DataRegister and readback

- The [§6.4.9(o) check](pattern-generation.md#strict-icl-bindings)
  covers correlated enables, address decoding and dependent reset
  invariants. The [two-register case](../../../tests/src/pattern/test_pattern_netlist.py)
  distinguishes a stuck chain from a reachable two-apply write in both
  declaration orders. [Feedback pairs](../../tests/tessent-ijtag-access.md#selection-after-reset)
  also agree with exhaustive enumeration. The 24 vector cases check
  shared or independent input bits, inversions and reset differences.
  Relationships across independently enabled registers and general
  multi-scan reachability remain open. Preserve explicitly
  coupled compatibility models.
- Check isolation through implicit downstream callback loads, aliases
  and merged calls. The strict profile separates direct accesses to
  distinct registers in a callback apply. Compatibility mode retains
  [mixed caller groups](pattern-generation.md#mixed-ordinary-and-callback-caller-groups).

- Extend bounded feedback settlement and callback execution to general
  symbolic/serial prerequisites and cyclic or conflicting callback queues
  where the event model can establish the result. Derive procedure behavior
  from IEEE 1687-2014 §6.4.9. Check typed arguments, single invocation at the
  correct boundary, partial/unknown loads, reset cancellation and actual
  modeled endpoint observations. Include vendor-matching direct controls
  when the release rejects the callback itself.
  [IEEE callback fixture](pattern-retargeting-references.md#ieee-callback-register-comparison) · [Masked callback comparison](pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)
- Extend modeled history to independently timed routes beyond counted TCK
  and single-period waits on [opaque roots and named chains](pattern-generation.md#wait-between-opaque-root-scans)
  and [fixed opaque children](pattern-generation.md#wait-between-scans-of-fixed-opaque-children).
  [Callback waits](pattern-generation.md#read-a-modeled-callback-endpoint)
  now cover explicit writes through nested calls and logical TAP endpoint
  reads. Extend this evidence to automatic serial prerequisites without
  exposing abstract register values. Cover the remaining raw interface,
  named-chain and shared-path cases. Check requested logical versus incidental
  routed bits, overlapping partial requests, never-read unknown data,
  comparison masks and once-only status clearing across waits, resets,
  callbacks and generated PDL replay. Use explicit capture sources to
  distinguish model values from PDL expectations under IEEE 1687-2014 §6.4.8.
  [Capture-source comparison](pattern-retargeting-references.md#capture-source-and-cared-comparisons) · [Logical read scope regression](../../../tests/src/pattern/test_ordinary_read_scope.py)
- Supply a device transport before qualifying live observations. Check the
  mapping of synchronized samples to the requested bits, the uncertainty
  of absent samples, and errors from the target across ordered frames.
  [Interactive and pattern-export comparison scope](pattern-retargeting-references.md#remaining-retargeter-work-and-independent-references)

## Ownership and scheduling scale

The [extended scan](architecture.md#extended-scans-for-hidden-registers)
checks capture overlap across multiple holds and tries bounded full-depth
alternatives. Shortest streams across switched routes and independently
gated lanes remain open. Wide write replay can skip intermediate state
evaluation on a fixed noninverted chain. Extending this to changing
controls or reads requires preserving every observable edge.

[Shared TDI](pattern-generation.md#share-one-tdi-across-independent-taps)
supports successive visible selectors, literal mux codes and paired
control changes. Wider combinations of logic inputs can still require
a more general search. Different active rising edges cannot share
the current grouped replay.

Fixed paths support several registers per owner, compatible batches
of dependent pairs and delayed restoration on idle owners. With
separate controls a required group can shift on different slots
between common capture and update. When the greedy drive exceeds the
event limit, fixed write groups can retry with a shortest shared
drive for the first two distinct streams. Other lanes must fit that
drive. A different pair, another tie choice or a longer drive could
work when this retry fails. The table and all masks must fit the remaining
work budget. With two already-open paths, direct writes can use
partial data if controlling fill resolves every bit. An explicit
selector change can take effect at the common update. Unresolved
loads and reservations still need the general search on these paths.
Reads and retries after a solver miss
can exceed the limit even when a shorter drive fits.
For two TAPs the final write can also use independent clocks after
selector setup. Each direct, noninverted path can include one partially
or fully reserved register beyond the visible chain. The retry can
fill unknown, unreserved data bits during a complete overwrite.
Unknown selector bits, multiple hidden extensions on one lane,
changing paths during a scan and shared clocks remain unsupported.

The dependency search accepts up to 32 required registers and tries up to
32 orders within the shared time and work limits. A batch that needs
a smaller subset of otherwise compatible lanes, or a changing route
between dependent reads, can remain unresolved. Any extension must
preserve capture values, reservations and explicit apply boundaries.

The [multi-TAP workload](../../tests/tessent-ijtag-access.md#combined-selectors-and-sparse-groups)
compares 2, 4, 16 and 32 lanes under contention. Extend the comparison
to longer schedules with multiple independent cost tradeoffs. Preserve
the joint optimizer when the preliminary proof cannot settle every cost.

The [repeated mixed groups](../../tests/tessent-ijtag-access.md#repeated-mixed-groups-and-dependent-taps)
through 32 lanes use four separate one-frame solves. Two nested
selects on two TAPs require three frames for each access. The
[ungated two-selector case](../../tests/tessent-ijtag-access.md#one-apply-lookahead-for-hidden-storage)
now keeps the route open for an immediate read. The
[extended two-TAP cases](../../tests/tessent-ijtag-access.md#extended-two-tap-lookahead)
cover targets through 128 bits on either wiring, 64-bit storage feeding
one- and four-bit downstream stages, and four selectors on a four-bit
target. The [combined case](../../tests/tessent-ijtag-access.md#combined-selectors-and-sparse-groups)
adds three selectors and a one-bit downstream stage on a 64-bit target.
The [greedy scheduler](../../tests/tessent-ijtag-access.md#greedy-selector-scheduling)
also completes four selectors with a 128-bit target on separate TMS,
four with 64 bits and a four-bit follower on shared TMS, and six with a
four-bit target. [Wide selector frames](../../tests/tessent-ijtag-access.md#wide-selector-frames)
extend greedy scheduling through 256 bits. The checks include a 129-bit
register feeding four downstream bits and a 128-bit register behind
six selectors. Measure longer downstream chains, depths above six,
targets above 256 bits and routes that require a different opening order.
One [stationary counted TCK wait](../../tests/tessent-ijtag-access.md#counted-tck-waits-between-a-write-and-read)
can span multiple cycles between applies. Investigate multiple waits,
clocked state changes and reservations. Joint search remains available
through 128 bits when a greedy step or the read preview fails. Wider
targets fall back to ordinary scheduling.

Shared serial inputs impose
one physical bitstream across the lanes. With capture suppressed, a
comparison can consume bits left by an earlier shift. Cross-TAP capture
and reset feedback can depend on earlier updates, and even an off-path
register can be affected by a raw update. Keep those cases in qualification.

- Expand clock and scan assignment, frequency and TAP/resource ownership
  across pattern-set, setup/end and merge boundaries. Assert the captured or
  held bit values and final route as well as access success. Keep controls
  for persistent carry, scoped procedure return, release and reset.
  [Pattern-set lifecycle comparison](pattern-retargeting-references.md#pattern-lifecycle-in-stil)
- [Five disjoint cliques](../../tests/tessent-ijtag-access.md#three-write-groups-2026-12-24)
  now need three writes each. [Repeated ownership changes](../../tests/tessent-ijtag-access.md#repeated-ownership-changes)
  cover 40 nested stages and 1,024 branches. Four independent conflicts
  spanning three groups each now reach the sixteen-write bound. Investigate
  larger unions, overlapping choices and remaining sensitivity to load.
  A group with a shared
  selector needs a proof with every outside drive free before its bound
  can contribute to the aggregate. Keep the optimizer for inconclusive
  proofs. A five-write control shifted 80 fewer bits across two grouped
  updates with a different selector choice. A shift-length objective
  would change the canonical PDL.
  Retain concrete replay, small exhaustive oracles and distinct
  exhaustion diagnostics. Compare wall time, peak memory, shifted bits
  and controller transitions on equivalent inputs.
  [Repeated route workload](pattern-retargeting-references.md#repeated-closed-tap-routes) · [Independent scheduling references](pattern-retargeting-references.md#scheduling-solver-and-pdl-operand-interpretation)

## Corpus and directional qualification

- Preserve the [ordered Tessent source check](../../tests/src/pattern/model-verification.md#reassemble-the-current-tessent-sources)
  when extending the [five verified full-chip requests](../../tests/tessent-ijtag-access.md).
  All five keep the shift-only `BIST_HOLD` branch bypassed. For requests
  that open it, check each selected path, shared reset, clock and off-path
  event against the actual host and receiver. Physical PIC replay needs
  a TAP wrapper with the IR decode and serial and control bindings.
- Preserve the [MBIST argument diagnostics](../../tests/tessent-oracle.md#procedure-arguments-in-mbist-files)
  when testing Tessent-specific PDL. Fourteen of the 90 vendor PDL files
  also contain `iTopProc` and `iForcePort`. Three contain `iComparePort`.
  Preserving Tcl text in an editor does not establish retargeting support.
- Extend default elaboration and specialization coverage using IEEE-derived
  inputs and real ordered companion file sets. Record each unresolved case
  at the stage that fails. Recheck source connectivity and terminal kinds,
  then verify canonical flat ICL and nonempty PDL when the supplied model is
  executable. Keep standalone/default counts separate from configured models.
  [Configured corpus procedure](pattern-retargeting-references.md#configured-standard-tap-corpus-replay)
- Bind unresolved standard AccessLinks with their real BSDL and instances.
  The IEEE 1687-2014 §6.4.17 test names `chip2542` and `ijtag_en` without the
  companion BSDL or a concrete TDO source. Keep its missing-model regression.
  Use the executable BSDL-backed control to check instruction capture,
  interface selection and physical return. [Standard AccessLink comparison](pattern-retargeting-references.md#compare-standard-accesslink-binding-in-tessent)
- Keep the [bound pair](../../tests/tessent-ijtag-access.md#bound-tap-replay)
  as a physical replay control. Tessent can expand the individual links
  and serialize the recombined design. Direct joint BSDL import and
  simultaneous access still lack a matching export. The explicit entity
  list closes the local preparation gap.
- Extend vendor evidence direction by direction. Check ordered applies,
  cared captures, side effects, reset and timing when the same source is
  retargeted or re-exported. An independently selected valid route can have a
  different instruction encoding or schedule. Preserve vendor diagnostics
  when Tessent cannot elaborate or export the fixture. Keep local model
  checks separate from [certified directions](../../tests/tessent-goldens.md#modeled-ijtag-controls).

The project-wide authored-code coverage gate requires 100% lines and 90% raw
branches. On 2026-12-13 the instrumented GCC run measured 96.41% lines
(28,145 of 29,193) and 63.02% raw branches (47,395 of 75,205). Of the
27,810 branches missed, gcov marked 18,436 as `(throw)`. These exception
paths count toward the gate. Both thresholds remain unmet.
[Coverage requirement](../../requirements.md#tests-provenance-and-coverage)

On 2026-12-20 a partial GCC run before the fixed primary read change
reached 35,376 of 36,543 lines (96.8%) and 60,700 of 93,925 branches
(64.6%). Six instrumented generator scripts hit time or solver limits.
The [qualification notes](../../tests/tessent-ijtag-access.md#modeled-ijtag-qualification)
separate those results from the fresh focused reruns. Reproduce the
project gate with `make coverage BISON=/usr/bin/bison` in an isolated
build. Keep the raw branch denominator and both thresholds.
