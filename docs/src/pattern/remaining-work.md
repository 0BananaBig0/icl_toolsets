# Remaining pattern generation requirements

The [model coverage matrix](pattern-model-coverage.md) describes the supported
subset of the experimental retargeter. The requirements below define additional
acceptance tests. Keep existing success cases and diagnostic regressions when
extending a behavior.

## Scan topology and controller events

- Separate declared handoff intent from internal models that rely on
  inferred controls (§§6.4.5, 6.7 and 7.1). A top client omitting shift
  enable still scheduled. An unconnected child data input produced X.
  Check unnecessary or missing controls against a matching implementation
  before tightening compatibility. Include missing broadcast select bindings
  and host outputs tied low.

- Check the selected reset source at TRST assertion (§§6.4.6.13(f) and
  6.4.6.14(i)). A mux fixed to the inactive data leg can leave a register
  at its prior value even though generation succeeds. Distinguish invalid
  wiring from controllable selectors and preserve local reset behavior.
- Exported TAP bindings require a direct pin of the same kind. For
  §§6.4.6.15(d), 6.4.6.16(e), 6.4.6.21(c–d) and 6.4.6.22(i–j), establish
  the TMS and TRST paths through direct and forwarded muxes before
  accepting those bindings. Include a disconnected control and check the
  selected route during normal operation and asynchronous reset.
- IEEE 1687-2014 §§7.9.10(a), 8.4.1(f) and 8.4.2(b) allow some input
  and select ports outside scan-interface select fan-in. The generator
  rejects these reads and history queries even when a DataOutPort mirrors
  the input. Establish a real observation route, map samples back to the
  requested bits and check alias ordering before enabling that case.
- For §7.9.11(a), the generator rejects writes to a SelectPort but accepts
  a primary data input driving a child interface select. Reconcile the
  [existing primary select cases](../../../tests/src/pattern/test_client_scan_controls.py)
  with the IEEE restriction. Preserve SIB register writes and distinguish
  a mux selector that drives no interface select.
- The runtime prefixes `iOverrideScanInterface` references and generation
  rejects the command. Implement §7.9.13 capture and update overrides only
  with a data-driven enable, check each instance's broadcast permission
  and preserve the effective settings across calls, merges and replay.
  Check shared scan input, the longest target chain, writes to shadow
  registers, all chains of a named interface and explicit disable before
  changing the configuration. The current scheduler stops before it can
  distinguish these cases.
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
  §§6.4.6–8 and IEEE 1149.1 controller timing as the event reference.
  [Native TAP timing references](pattern-retargeting-references.md#native-tap-controller-timing) · [Independent derived-clock test](pattern-retargeting-references.md#derived-tck-with-a-root-reset)

## Clocks, elapsed time and physical output

- Extend `iRunLoop -time` beyond [one root client TCK with gated or inverted children](pattern-generation.md#elapsed-waits-on-a-standalone-scan-client)
  to frequency-changing paths, independent clocks and external waveforms.
  Check mixed storage with feedback and asynchronous resets.
  IEEE 1687-2014 §7.9.17 sets a minimum elapsed
  interval with clocks running. Establish which clocks advance, their phase
  and actual sampling edges, including coincident edges that currently depend
  on ordering. Check elapsed duration, edge count, sampled values, final
  TAP/scan state, and earlier readback history. Use a waveform/RTL reference
  where a vendor timeplate cannot encode the timing.
  [Unequal-period comparison](pattern-retargeting-references.md#unequal-period-elapsed-wait) · [Capture-coupled timing test](pattern-retargeting-references.md#capture-coupled-elapsed-waits)
- Qualify more clock/reset source relationships and assignment forms, including
  ambiguous implicit selection, clock inversion and differential phase
  relationships, and source/frequency restoration through owned and forwarded
  clock paths. Use IEEE 1687 clock port and override rules and exercise both
  explicit and default source/period changes. Preserve negative tests for
  unfixed timing and unsupported source kinds. [Clock and source clause map](pattern-retargeting-references.md#source-terminals-and-oscillator-comparisons)
- Qualify STIL timing on the intended tester with its real pin map, setup/hold
  and strobe constraints, and DUT or trusted RTL playback. Check the timeplate
  and active pin map at every apply/cleanup boundary. A decoded vector stream
  is evidence for the modeled timing on that fixture.
  [Independent pin replay](pattern-retargeting-references.md#tessent-hierarchical-tap-and-board-replay)

## DataRegister and readback

- Two registers sharing data and write enable both changed to 9 when
  only one was requested. Separate enables left the other register at 0.
  Establish how to enforce independent control under §6.4.9(o) while
  preserving explicitly coupled models. Include mixed pin and register
  write sources, logic on the low data bit and address bus fanout in the
  checks for §§6.4.9(k, n, t).
- Reconcile the restriction on combining callback accesses in §7.9.14(b)
  with [mixed caller groups](pattern-generation.md#mixed-ordinary-and-callback-caller-groups).
  A single apply writing two callback registers expanded both callbacks.
  Keep the extension visible when defining strict generator behavior.

- Define how to deliver an `iSetFail` message without `-quit` to the caller.
  The runtime continues in this case and the scheduler rejects the message.
  Keep it separate from the comparison count.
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
  Extend [standalone read-callback waits](pattern-generation.md#read-a-modeled-callback-endpoint)
  to write callbacks and TAPs. Cover the remaining raw interface,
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

- Expand clock and scan assignment, frequency and TAP/resource ownership
  across pattern-set, setup/end and merge boundaries. Assert the captured or
  held bit values and final route as well as access success. Keep controls
  for persistent carry, scoped procedure return, release and reset.
  [Pattern-set lifecycle comparison](pattern-retargeting-references.md#pattern-lifecycle-in-stil)
- Extend the [sparse write measurements](pattern-retargeting-references.md#sparse-writes-to-a-wide-scan-network)
  beyond the [reserved two-call merge](pattern-retargeting-references.md#sparse-writes-with-a-reservation-and-a-wait).
  Source, flat and generated replay agreed through 512 branches. At 640
  branches one flat replay hit the solver limit and the retry succeeded.
  Resolve that variability and check larger schedules with resource and
  timing barriers. Keep concrete replay of apply groups and
  intermediate ownership. Compare measured wall time, peak memory, shifted
  bits, and controller transitions on equivalent inputs, plus a finite-state
  oracle on small graphs. Include both reachable and limit-exhausting cases
  and retain the distinct exhaustion diagnostic. [Repeated route workload](pattern-retargeting-references.md#repeated-closed-tap-routes) · [Independent scheduling references](pattern-retargeting-references.md#scheduling-solver-and-pdl-operand-interpretation)

## Corpus and directional qualification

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
- Extend vendor evidence direction by direction. Check ordered applies,
  cared captures, side effects, reset and timing when the same source is
  retargeted or re-exported. An independently selected valid route can have a
  different instruction encoding or schedule. Preserve vendor diagnostics
  when a reference cannot elaborate or export the fixture, then use an
  independent model where available. [Certification procedures](../../tests/tessent-goldens.md#commands)

The project-wide authored-code coverage gate requires 100% lines and 90% raw
branches. On 2026-12-13 the instrumented GCC run measured 96.41% lines
(28,145 of 29,193) and 63.02% raw branches (47,395 of 75,205). Of the
27,810 branches missed, gcov marked 18,436 as `(throw)`. These exception
paths count toward the gate. Both thresholds remain unmet.
[Coverage requirement](../../requirements.md#tests-provenance-and-coverage)
