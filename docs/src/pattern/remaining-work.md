# Remaining pattern generation requirements

The [model coverage matrix](pattern-model-coverage.md) describes the supported
subset of the experimental retargeter. The requirements below define additional
acceptance tests. Keep existing success cases and diagnostic regressions when
extending a behavior.

## Scan topology and controller events

- Extend ordinary and raw access to the remaining overlapping and independently
  controlled scan paths, including intermediate taps and shared serial
  storage. Exercise held and changing selectors, unequal lengths, and known,
  unknown, all-disabled and conflicting one-hot enables. IEEE 1687-2014
  §6.4.14 defines the unique active-source requirement and undefined overlap.
  Start with the maintained IEEE cascade, then add an executable test that
  observes the final update of each shared register and distinguishes midpoint
  and final return. [IEEE cascaded one-hot test](pattern-retargeting-references.md#ieee-cascaded-one-hot-model) · [Board STIL comparison](pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)
- Extend beyond the qualified scalar opaque intervals, disjoint named chains,
  and ordered TAP applies. Cover parallel or dynamic-width opaque intervals,
  shared/gated routes and interleaved raw merges whose length, return and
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

- Extend `iRunLoop -time` to the remaining stateful, phase-dependent and
  external-waveform cases. IEEE 1687-2014 §7.9.17 sets a minimum elapsed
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

- Preserve generated PDL apply boundaries when a parallel comparison precedes
  restoration of a scan-driven DataRegister. The held-value logical write
  requires a controller update under IEEE 1687-2014 §7.9.14(a). Check source,
  flat and generated replay for one restoration and the original observation.
  [End-state regression](../../../tests/src/pattern/test_apply_end_state.py)
- Extend bounded feedback settlement and callback execution to general
  symbolic/serial prerequisites and cyclic or conflicting callback queues
  where the event model can establish the result. Derive procedure behavior
  from IEEE 1687-2014 §6.4.9. Check typed arguments, single invocation at the
  correct boundary, partial/unknown loads, reset cancellation and actual
  modeled endpoint observations. Include vendor-matching direct controls
  when the release rejects the callback itself.
  [IEEE callback fixture](pattern-retargeting-references.md#ieee-callback-register-comparison) · [Masked callback comparison](pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)
- Extend modeled history for the remaining timed, callback, raw interface,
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
- Improve scheduling and merging on representative larger networks subject
  to resource and timing barriers. Keep concrete replay of apply groups and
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
branches. The instrumented GCC run measured 96.21% lines (27,805 of 28,901)
and 62.79% raw branches (46,815 of 74,563).
[Coverage requirement](../../requirements.md#tests-provenance-and-coverage)
