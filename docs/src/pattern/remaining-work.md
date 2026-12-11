# Remaining work: items 2–15

User instruction: finish items 2–15 from the2026-11-20 inventory. Item 1,
strict 100% authored-line / 90% raw-branch coverage closure, is excluded from
this work. Its last measured96.68%/62.97% failure is retained; no acceptance
threshold has changed. The [completion design](../../superpowers/specs/2026-11-20-completion-program-design.md)
preserves the original requirements.

This is the current completion tracker. Earlier plans and dated evidence remain
historical records; their unchecked boxes are not automatically a current task
list. Completing one supported case does not complete a broad item below.

The [December 3 results](#december-3-vendor-comparison-and-native-replay) update the
[December 2 inventory](#december-2-implementation-and-qualification).
The [December 9 single-TAP comparison](pattern-retargeting-references.md#single-tap-wait-comparison-on-2026-12-09)
qualifies counted TCK waits and clock-low elapsed waits in STIL.
`--active_tck_period` now also qualifies clock-driven waits on one bound
TAP with an explicit period. The modeled readback test advances a rotating
register while keeping the last read and status, and the STIL export
matches the three post-reset Tessent TCK pulses at 100 ns. Independent TAP
groups advance together under one declared period. Their counted PDL replays
directly and the STIL uses one effective timeplate for all active clocks.
Native and Tessent 2026.2 agree on the elapsed and counted pulses of the
three-TAP board. The modeled rotation test checks each member's stored value
and carried observations independently.
The same independent group can use separate TCK offsets within one period.
Native and Tessent agree on all three edge pairs. Native also rounds an
elapsed minimum up to a shared cycle boundary on independent TAPs with
unequal periods. With 100 ns and 200 ns periods, 200 ns emits two and one
pulses, and 250 ns emits four and two pulses over 400 ns. Modeled histories,
physical PDL replay and STIL tests cover original, flat and generated
inputs. Timed waits also replay capture-only links between distinct root
clock domains with equal or unequal periods and explicit per-pin timing.
Native and Tessent 2026.2 agree on all eight wait edges at each of the two
tested 100 ns offset profiles. Coincident edges are supported when
all checked edge orders produce the same modeled state. Order-dependent
captures and further coupled-clock cases remain open under item 5.
[Capture-coupled comparison](pattern-retargeting-references.md#capture-coupled-elapsed-waits)
Tessent 2026.2 exports the equal-rate control and reports W39 or P24 on
the two tested unequal-rate timeplate setups.
[Unequal-period comparison](pattern-retargeting-references.md#unequal-period-elapsed-wait)
[Single-TAP comparison](pattern-retargeting-references.md#active-tck-during-an-elapsed-wait) · [Independent group comparison](pattern-retargeting-references.md#elapsed-waits-on-an-independent-tck-group)

Physical PDL now retains the same invariant TAP elapsed wait with or
without STIL. Modeled physical readback preserves the preceding actual
data, cared comparison mask and status through the wait, then captures
the register again on the next instructed scan. This advances items 5
and 6. [Physical replay test](../../../tests/src/pattern/test_modeled_raw_readback.py)

That clock-low path also accepts isolated TAPs on separate root TCKs,
including 100 ns and 200 ns scan timeplates. The independent-clock
modeled regression retains each TAP's prior observation. Native and
Tessent 2026.2 hold both clocks low for three 100 ns tester cycles in
the equal-timeplate control. The quiet unequal-rate Tessent setup reports
P24.
[Clock-low wait comparison](pattern-retargeting-references.md#clock-low-elapsed-waits-on-independent-tcks)

Serial TAP cascades now export STIL for register applies and exact-width
raw IR and DR scans. The two-device midpoint and three-device final-return
tests cover shared tester inputs, exposed TDO selection, clock alignment,
flat-model round trips and output retention on failure. The fresh Tessent
export agrees on all 115 cared cycles of the midpoint fixture. This advances
items 2 and 8. [Comparison procedure](pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)

Named raw cascade scans also export common-period TCKs with different edge
offsets. The two-device test checks either rise order and all 115 cared bits.
Three-device tests check the final return and a midpoint that parks a peer
with a different period. Each timed cycle must preserve the full simultaneous
TAP state. Fresh Tessent 2026.2 STIL honors the two waveforms. Independent
pin replay agrees on all 115 comparisons when both devices share TMS.
The separate-TMS Tessent waveform leaves the upstream TAP idle during
the downstream IR entry. This advances items 2 and 8 for plain raw applies.
[Skew comparison](pattern-retargeting-references.md#serial-tap-cascade-with-skewed-clocks)

Modeled raw scans now support scalar `OneHotScanGroup` returns with two or
more distinct outputs controlled by explicit held Enables. Tessent 2026.2
agrees on the five root scans through the two-way route and the six
through the three-way route. Native tests verify the two children's separate
histories after switching branches. Tessent reports that the child local
interface is internal in this context. This advances items 2 and 8.
[Two-way comparison](pattern-retargeting-references.md#raw-scans-through-a-one-hot-return) ·
[Three-way comparison](pattern-retargeting-references.md#three-way-one-hot-return)

An explicitly inverted contributor also qualifies on the same scalar route.
Tessent 2026.2 accepts the six root scans with the corresponding physical
load and return bits. Native child replay preserves local capture polarity.
[Inverted return comparison](pattern-retargeting-references.md#inverted-one-hot-return)

Nested scalar one-hot routes now accept direct subgroup contributions and
subgroups behind forwarded scan ports. Tessent 2026.2 agrees on six root
scans for each form, including the reset route with an inactive zero-hot
subgroup. Native child replay preserves both local read histories after
switching the selected branch. [Nested return comparison](pattern-retargeting-references.md#nested-one-hot-returns)

Ordered, exact raw scans run on independent BSDL-exported and inserted TAPs
that share one tester TDI. STIL also supports a common TMS with separate
clocks, including when TDI is shared. Unique scan storage and direct reset
provenance preserve the peer during each apply. Modeled readback and STIL
preserve the selected return and its clock. Shared clock and overlapping-return
cases remain open under items 2 and 8.
[TDI comparison](pattern-retargeting-references.md#shared-tester-tdi-comparison) · [TMS comparison](pattern-retargeting-references.md#shared-tester-tms-comparison)

Scalar opaque-child scans now qualify a held selector forwarded through a
modeled instance's `DataOutPort`. The parent opens the bypass with public
scan storage, and modeled readback keeps the child's returned bits unknown.
This advances item 8.
[Visible-reference comparison](pattern-retargeting-references.md#opaque-child-with-a-modeled-selector-output)

Automatic downstream write callbacks now follow fixed data muxes with
known literal selectors and one matching row. Source and flat replay
match the direct callback route, including selected-bit inversion and
modeled endpoint reads. The selector can also reach a binary literal
through child input connections, aliases, and ungated child data outputs.
The wired case invokes one callback, observes the actual endpoint word, and
matches explicit callback generation across source, flat and generated PDL.
A partially decoded
selector also qualifies when compatible rows share the source bits for the
inferred route and their codes cover every setting of the variable bits.
Explicit PDL and ICL slices can use the shared bits when the other bits vary
by row. A full-word mask also qualifies for a single inferred callback that
queues writes for its implicit apply. The dependent write supplies the fill
for the masked ordinary bits. This advances items 4 and 6. Conflicting fills
in earlier callback frames, selection among distinct sources for a bit, and
general cyclic callback scheduling remain open. [Literal comparison](pattern-retargeting-references.md#fixed-data-mux-write-callback-comparison) · [Wired comparison](pattern-retargeting-references.md#wired-data-mux-selector-comparison) · [IEEE child selector test](pattern-retargeting-references.md#forwarded-child-selector-test) · [Partially decoded comparison](pattern-retargeting-references.md#partially-decoded-data-mux-selector-comparison) · [Multiple-code comparison](pattern-retargeting-references.md#multiple-codes-in-a-data-mux-row) · [Identical-source row comparison](pattern-retargeting-references.md#data-mux-rows-with-identical-sources) · [Slice comparison](pattern-retargeting-references.md#data-mux-slices-with-shared-callback-bits) · [Mask comparison](pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)

The current default-model audit for items 11 and 12 covers 1,350
parser-accepted files and 1,793 effective modules. It verifies 1,091
canonical round trips and records 11 unbound standard TAP serialization
limits and 691 default elaboration failures. The IEEE cascaded one-hot
fixture now uses a one-bit vector for `R1[0]`, so all three modules
round-trip. Tessent flags the old scalar declaration in the isolated
leaf and requires additional interface ports for the abbreviated model.
[Cascaded model comparison](pattern-retargeting-references.md#ieee-cascaded-one-hot-model)

The IEEE callback example now uses the eight-bit range on `R1` and
supplies a connected endpoint for read and write callback replay. Tessent
2026.2 rejects both width variants at ICL load. Its direct
control exports the same cared endpoint values. Native source and flat
replay observe `0xa5` and `0x3d`, with zero miscompares.
[Callback comparison](pattern-retargeting-references.md#ieee-callback-register-comparison)

The IEEE instance example's three connected client interfaces now allow
`MyMod2` and `Top` to round-trip. Tessent 2026.2 rejects the namespace in
the full sample and elaborates the namespace-free wired control with
either spelling of the broadcast declarations.
[Instance and interface comparison](pattern-retargeting-references.md#ieee-instance-and-client-interface-example)

When the two IEEE namespace files are loaded together, explicit `::ex1`
now retains the selected root module through generation and flat replay.
`ex1ns::ex1` selects the other module, and unqualified `ex1` remains
ambiguous. The default audit still checks each file in isolation.
[Namespace comparison](pattern-retargeting-references.md#qualified-root-module-selection)

The bare eight-bit IEEE DataMux now passes native elaboration and
canonical replay. Tessent 2026.2 requires its explicit range. The nested
fixture's wrapper needs the enabled returns connected by `Top`, so its
standalone default fails elaboration. Ten of the unbound cases are
pattern-generation fixtures. The remaining case is the IEEE example that
names the missing `chip2542` BSDL. Use the [developer audit procedure](../development.md#audit-the-default-model-corpus)
and the [configured TAP replay results](#configured-standard-tap-corpus-replay)
when qualifying a model with explicit inputs.

Eight default elaborations fail because they reach a WarpTAP `ScanOutPort`
whose source uses the left endpoint of a `ScanRegister` range.
Tessent 2026.2 confirms the same constraint on the original fixtures and
isolated controls. The WarpTAP wrapper-chain top also fails in both
elaborators, with different diagnostics.
[Inputs, outcomes, and reproduction](pattern-retargeting-references.md#warptap-scan-output-endpoints)

| Item | Required result | Status / acceptance |
|---|---|---|
| 2 | Independently phased TAPs, shared serial storage, intermediate taps, overlapping returns and independent lanes | Task192 adds fixed interface-free fanout with shared full registers, unequal lanes and wire observations, preserving one physical stream and actual per-register histories. [Evidence](#task192-fixed-scan-fanout). Task191 adds equal disjoint shared-input lanes and hierarchical input forwarding. [Evidence](#task191-shared-serial-inputs). Task188 qualifies mixed IR/DR simultaneous groups across distinct-TMS TAPs on equivalent clocks, with original/flat/generated and actual model replay. Task189 adds qualified local standalone-client groups with shared phase/TCK pins and disjoint lanes. [Evidence](#task189-simultaneous-client-interfaces). General independent state/clock phases, sharing outside the qualified fixed case, intermediate taps and remaining overlapping returns/topologies are pending. [Evidence](#task188-independent-tap-irdr-phases). |
| 3 | General independently gated and serial-derived scan/reset events | Task198 adds qualified feedback-generated independent scan-reset pulses; [scope](#task198-feedback-generated-reset-pulses). Broader events remain pending. Retain edge ordering, hidden storage and transient resets across source/flat/generated replay; no guard-only enabling. |
| 4 | Cyclic/self-referential DataRegister updates and callbacks | Task185 adds bounded primary automatic-callback actual observations; broader cycles/events remain pending. [Qualified increment](#task185-automatic-primary-callback-observations). Task167 supports actual native logical merge histories with source-consistent serialized generation; see its qualified increment below. Task164 supports callback-containing iMerge calls using serial fallback and preserves ordinary batching; all64 gates pass (15native/15SAN,74x1208 each generator,12quality,4041inputs/38products),405 matrix/example and4 allocation processes. Review0C/3I/1M: all Important findings fixed; one new Minor deferred(total16). All28 merged-result checks pass on identical4041inputs/20products;117stashes preserved. Task163 passes63 final qualification gates:15 native and15 leak-enabled sanitizer suites,73 suites/1189 methods in each generator variant,15 C++ quality checks, source packaging and4039 input/38 product hashes. The72 regular downstream processes peak at4.2884s/373760KiB; six512/1024-bit runs peak at1.1308s/121236KiB. All324 new/preserved matrix and guide processes plus4 dynamic allocation probes pass. Independent review found0Critical/5Important/1Minor; one test-first pass fixes all five Important findings. The benchmark checks postcondition counts, widths and allowed names; exact ordered register/value pairs remain a deferred Minor. Functional regressions check identities and payloads. All26 merged-result checks pass on identical4039 inputs and20 copied qualified executables, with117 stashes preserved. Broader inventory and excluded coverage item1 remain open. Task162 supports mixed ordinary/callback alias bits with exact native ordinary accesses and preserved callback arguments/source spans; all61 final gates pass (15native/15SAN,72x1169 each generator,9quality,4036inputs/38products),243 matrix and4 dynamic allocation processes. Review0C/2I/1M is fully resolved; merged and pushed;24 integration checks pass on identical source/product hashes. Task161 supports separately queued ordinary requests with explicit callbacks, preserving known caller goals through native frames/state and actual ordinary histories; all59 final gates pass (15native/15SAN,71x1153 each generator,30quality,4033input/38product hashes); merged and pushed;22 integration checks pass on identical source/product hashes. General symbolic/control/serial automatic callbacks remain open. Pending broader callbacks. Task153 adds explicit callback-only procedure execution, masks/aliases, ancestor namespaces, cancellation/error recovery and source/flat/generated/local-reset replay; all43 post-fix qualification gates pass, including63 suites/1048 tests per generator and14 native/14 sanitizer suites. Task159 supports actual ordinary endpoint observations in explicit write procedures with unknown abstract callback storage. General automatic dependencies, modeled merged/invoked-read histories and physical output remain open. Task145's historical declaration checkpoint added typed callbacks and canonical flat preservation. Its seven focused methods,13 native/13 sanitizer suites,54x900 per generator variant,21 quality gates and packaging pass. Independent review reports0Critical/0Important/0Minor; all18 reviewer-designed probes meet expectations. Task144 adds bounded simultaneous feedback from real preceding storage, known/unknown convergence, controlling history, capture ordering and intermediate ownership/rollback. One independent review found0Critical/3Important/0Minor; one verified fix pass resolves all three findings and preserves autonomous goal intent. All13 native/13 native sanitizer suites,53x893 per generator variant,14 focused replay methods,39 quality gates and source packaging pass. Changing feedback-derived external reset events remain item3. |
| 5 | Stateful absolute time and remaining clock semantics | Task197 accepts independent ordinary clock components in period-bearing programs; merged and pushed after qualification and review repairs. [Evidence](#task197-independent-clock-programs). Task196 adds declared-Period oscillator restoration; merged and pushed after full qualification and the evidence-checker repair. [Evidence](#task196-declared-oscillator-restoration). Task195 qualifies representable partial source/ratio overrides in period-bearing programs; [evidence](#task195-mixed-clock-defaults). Task194 qualifies exact separate period operands on native replay and bounded Tessent2026.2 pairs; [evidence](#task194-clock-period-serialization). Merged and pushed to master. Task193 adds explicit period overrides with retained logical clock programs; [qualification](#task193-explicit-clock-period-overrides) passes after one review repair pass; merged and pushed to master. [Clock-independent DataRegister waits](#absolute-waits-on-clock-independent-dataregisters), [absolute waits with an unused TCK input](#invariant-absolute-waits-with-an-unused-tck-input), and [physical single-TAP TCK waits](#physical-pdl-tck-idle-on-a-bound-tap) and [physical system-clock waits on phase-preserving routes](#phase-preserving-forwarded-clocks-in-physical-pdl) are also qualified. Broader stateful time remains pending. Relative waits, clock overrides and restricted clock-only absolute waits already work; Task141 fixes associated-flat override target/source mapping. Cover stateful events, oscillator restoration/frequency, phases and remaining names/source mappings without inventing periods. |
| 6 | Runtime observations/status and interface/chain history | Task190 preserves explicit ordinary logical read scope and routed target identity; broader history work remains pending. [Evidence](#task190-ordinary-logical-read-scope). Task185 adds bounded primary automatic-callback histories with actual unknown data and once-only status clearing; broader transport remains pending. [Qualified increment](#task185-automatic-primary-callback-observations). Task184 preserves explicit-only modeled named-chain generated histories and old cared masks; see its qualified increment below. Task183 supports standalone opaque-root serial merges and explicit-only named-chain prefix histories; see its qualified increment below. Task172 adds independent fixed opaque children on one static scalar route; see its qualified increment below. Task167 supports actual native logical merge histories with source-consistent serialized generation; see its qualified increment below. Task162 preserves ordinary histories and cancellation through mixed alias projections, with invoked ReadCallBack history guards retained; all61 final gates pass (15native/15SAN,72x1169 each generator,9quality,4036inputs/38products),243 matrix and4 dynamic allocation processes. Review0C/2I/1M is fully resolved; merged and pushed;24 integration checks pass on identical source/product hashes. Task161 preserves actual ordinary histories in mixed callback caller groups, including canceled reads and completed inner frames; all59 final gates pass (15native/15SAN,71x1153 each generator,30quality,4033input/38product hashes); merged and pushed;22 integration checks pass on identical source/product hashes. Task160 adds actual explicit-only scalar opaque-child/root histories while keeping opaque return bits unknown; all58 post-fix gates pass (15native/15SAN,70x1136 each generator,21quality,4031input/38product hashes); merged and pushed;20 integration checks pass on identical source/product hashes. Task155 adds fixed disjoint modeled root named-chain replay and actual explicit-only chain histories with common controls;16 CLI methods, native per-clock references and93 scale/control processes pass, all47 qualification gates pass after four test-first Important fixes, with two historical Minor findings; merged into master. Pending broader histories/transport. Task152 adds actual native scalar root/child and bound single-TAP raw interface histories plus named opaque parallel-chain unknown histories, with variable widths and separate register/raw planes.  Task148 adds opt-in modeled combinational PIO observations at actual scheduled frames, sparse/inverted history, exact per-bit failure counts and clear semantics. A direct independent review found2Important/1Minor issues, all resolved in one verified fix pass;35 qualification gates,14 native/14 native sanitizer suites,57x930 tests per variant,30 quality gates, packaging and108 scale processes pass. Task149 extends modeled observations to DataRegisters through PIO, with actual read-before-write frames, source-ordered manual planes and legacy-note migration. Its full behavioral qualification passes36 gates/58x946 per variant/14 native+14 native sanitizer suites/15 quality gates/packaging; a help/assertion-only fix for two Minor review findings passes13 focused checks/312 methods, preserving28 native and4004 input hashes. Final4006 inputs/31 products and108 behavioral scale processes are verified. Task150 adds actual standalone/client serial-return observations for ScanRegisters and captured DataRegisters, including chain inversion and unequal disjoint lanes. One fresh direct review found2Important observer-path gaps; one verified fix pass resolves both. Final qualification passes37 gates,14 native/14 sanitizer suites,59x962 methods per generator,18 quality checks, packaging and144 scale processes;4007 inputs/31 products are verified. Task151 adds actual bound-TAP IR/DR observations, captured data and common-phase multiple TAPs, with matched Runtime/output scheduling and exact physical-PDL mode. Its fresh direct review reports0Critical/1Important/2Minor; one verified fix pass resolves subscriber state/fill/cache consistency. Final38 gates,14 native/14 sanitizer suites,60x978 methods per generator,18 quality checks, packaging and144 scale processes pass;4008 inputs/31 products verified. Minor compiled-help/prose findings are deferred. Qualified increments above cover bounded raw/interface/chain histories. [Invariant absolute waits](#modeled-histories-across-invariant-absolute-waits), [standalone TCK waits](#modeled-histories-across-standalone-tck-waits), [bound TAP TCK waits](#modeled-histories-across-bound-tap-tck-waits), [invariant system-clock waits with overrides](#modeled-histories-across-invariant-clock-overrides), [combined clock histories](#modeled-scan-histories-with-both-clock-types), and [named-chain clock waits](#modeled-named-chain-system-clock-waits) preserve modeled readback. Broader raw/interface/chain topologies and clock-driven histories remain open; real device access needs a supplied transport. Task141 preserves never-read/sparse unknown history and provably zero initial/no-compare status.|
| 7 | Remaining resource ownership and lifecycle | [Pattern sets and registered procedures in STIL](#pattern-lifecycle-in-stil) qualify timed cleanup, including a separate physical apply per TAP. Task141 fixes compatible modeled-child port ownership with protected intermediate serial states, scope tests and a bounded invariance fast path. [Wide held-data replay](#wide-logical-writes-with-held-primary-data) preserves existing ownership at the primary input ceiling. Add remaining clock/scan assignment/frequency, pattern-set lifecycle and TAP ownership. |
| 8 | Remaining raw-scan configurations | [One apply with instruction preparation and raw TAP data](#one-apply-with-instruction-preparation-and-raw-tap-data) qualifies physical PDL, STIL and modeled readback for one bound TAP. Task183 supports standalone opaque-root serial merges and explicit-only named-chain prefix histories; see its qualified increment below. Task172 adds independent fixed opaque children on one static scalar route; see its qualified increment below. Task167 supports actual native logical merge histories with source-consistent serialized generation; see its qualified increment below. Task166 supports complete serialized raw calls in valid iMerge bodies on existing modeled scalar/child/named-chain/single-TAP routes; see its qualified increment below. Task160 supports one declared-width scalar opaque leaf on a static complete root route with modeled parent preservation and unknown actual opaque returns; all58 post-fix gates pass (15native/15SAN,70x1136 each generator,21quality,4031input/38product hashes); merged and pushed;20 integration checks pass on identical source/product hashes. Broader dynamic/gated/parallel opaque children remain open. Task155 adds fixed disjoint modeled root named-chain replay and actual explicit-only chain histories with common controls;16 CLI methods, native per-clock references and93 scale/control processes pass, all47 qualification gates pass after four test-first Important fixes, with two historical Minor findings; merged into master. Pending broader topology. Task152 adds strict root opaque parallel chains with per-chain default/stable completion and actual modeled raw observations; broader hierarchical/dynamic/shared parallel and multiple-TAP raw, opaque children and broader raw merge configurations remain open.  Add remaining opaque-child, parallel/multi-TAP and raw-merge configurations and qualify remaining vendor-export forms.|
| 9 | Additional repairable caller-only reset transformations | Completed in Task143 for the inventory's state-dependent/identical-argument caller cases. Recorded invocations cover empty/caught calls and once-only arguments with unchanged procedure bytes. Five review findings are fixed; full post-fix qualification passes. Impossible queues/ownership/internal reassertions and uncertifiable file-return/cleanup boundaries reject atomically. |
| 10 | Broader merge/scheduling optimization and scale qualification | [Repeated closed TAP routes](#repeated-closed-tap-routes) now meet the 128-set budget. Task201 qualifies larger automatic-primary inputs through bounded objective packing, including 32 eight-bit lanes and a 1024-bit lane under unchanged limits. [Evidence](#task201-primary-callback-solver-scaling). [Periodic standalone TCK replay](#periodic-standalone-tck-replay) and [periodic bound-TAP replay](#periodic-bound-tap-tck-replay) also skip proved repetitions within the existing limits. [Long rotation qualification](#long-tck-rotations-within-the-edge-budget) extends detection to repeats of the first completed cycle. [Fixed-route primary reads](#fixed-route-reads-after-wide-primary-writes) avoid unnecessary pin-drive searches after wide writes. [Exact single-frame write costs](#exact-single-frame-dataregister-write-costs) reduce the work needed for fully specified logical writes. [Required primary pin values](#required-primary-pin-values-for-direct-logical-writes) qualify direct writes at the existing input ceiling. [Held primary data](#wide-logical-writes-with-held-primary-data) also qualifies exact loads that an input already holds. [Reordered primary loads](#wide-logical-writes-through-reordered-primary-inputs) qualify a full permutation of the same input pin. Task185 measures135bounded callback/observation processes; larger independent-callback planner limits remain pending. Task168 closes the measured 1,024-bit PIO memory case; all current matched measurements meet unchanged bounds. Task169 closes the measured 256-target callback latency case in its final matrix, with deterministic model-evaluation work reduction. Broader optimization remains pending. Task165 reduces shared model-decoding cost; its complete72-process measurements and retained budget misses are recorded below. General referenced/resettable and larger workloads remain pending. Task154 conservatively indexes irrelevant callback storage in primary solves; matched1024-target/four-group source median improves26.2120s to2.6123s with identical output,60 scale/replay processes,20 alternating controls,9 compatibility methods and native state/copy checks. All46 qualification gates pass (14 native/14 sanitizer suites,64x1058 per generator, six quality checks and packaging); the single Important benchmark finding is fixed in a test-first pass and one Minor is deferred. Referenced/resettable storage and larger workloads remain separate acceptance work. Task146 fixes the trailing iWrite -ignore_when_value_already_present payload loss for auto/off/on at the shared Runtime boundary; original trace arguments and existing explicit-load policy remain. Six focused methods, all13 native/all13 native sanitizer suites,55x906 tests per generator variant, six quality gates and source packaging pass; four fresh vendor cases and16 native replay forms agree on changed-value PIO payloads. Cover resource/timing barriers and representative larger networks, preserving valid schedules and reporting measured costs rather than global optimality. Task142 retains explicit512-function generic-primary and parent4096-bit solver-limit reproductions; no limit was raised. Task147 counts actual enabled primary events and retains explicit data-goal intent absent from emitted controller writes, in primary and mixed paths. One related Important replay family is resolved in a verified fix pass; seven focused methods,13 native/13 native sanitizer suites,56x913 tests per variant, six quality gates and packaging pass;108 scale processes retain matched controls. This uses existing native event semantics and does not certify physical timing or wider source acceptance. |
| 11 | Remaining model/default/source/reference audit | Task232 preserves opaque generic AccessLink source through canonical export and qualifies 22 more defaults: the Task232 audit was 1,054 canonical / 22 unsupported standard TAP serializations / 687 elaboration failures. [Evidence](#task232-generic-accesslink-source-round-trip). Task171 adds eight required canonical wide-decimal defaults; its audit checkpoint was 1032 canonical/44 explicit unsupported/687 elaboration failures. See its qualified increment below. Task156 adds reproducible default-model/source audit:1016 actual canonical roundtrips,56 explicit unsupported serializations and691 original default elaboration failures across1334 accepted files/1763 effective modules; twelve valid empty-control serializations and fourteen missing-enum diagnostics repaired. Six post-fix normal/configured-SAN batch measurements pass10s/512MiB; all52 qualification gates pass after five Important review fixes, one historical Minor finding; merged into master. [Implicit vector TMS forwarding](#implicit-vector-tms-forwarding) qualifies a single local vector declaration. Broader corpus and specialization checks remain open. Task140 verifies the eight BSDL/default groups with19 replay methods and eight review fixes. Task142's typed vector-port implementation passes17 focused methods per variant, native caller checks and nine vendor models. Two Important review findings were fixed and full post-fix qualification passes; no Critical/Minor or unresolved blocker remains. All11 former duplicate-port corpus failures reach the existing interface-event boundary (item3), not end-to-end generation success.|
| 12 | Broader vendor and model round-trip qualification | Task232 preserves opaque generic AccessLink source through canonical export and qualifies 22 more defaults: the Task232 audit was 1,054 canonical / 22 unsupported standard TAP serializations / 687 elaboration failures. [Evidence](#task232-generic-accesslink-source-round-trip). Task197 adds three configured mux/alias/inverted-source reference/generated pairs; [evidence](#task197-independent-clock-programs). Task196 adds three configured declared-period restoration reference/generated pairs; [evidence](#task196-declared-oscillator-restoration). Task194 adds five configured period reference/generated vendor pairs with identical exports and relative-operation traces; [evidence](#task194-clock-period-serialization). Broader qualification remains pending. Task171 adds eight required canonical wide-decimal defaults; its audit checkpoint was 1032 canonical/44 explicit unsupported/687 elaboration failures. See its qualified increment below. Task156 adds reproducible default-model/source audit:1016 actual canonical roundtrips,56 explicit unsupported serializations and691 original default elaboration failures across1334 accepted files/1763 effective modules; twelve valid empty-control serializations and fourteen missing-enum diagnostics repaired. Six post-fix normal/configured-SAN batch measurements pass10s/512MiB; all52 qualification gates pass after five Important review fixes, one historical Minor finding; merged into master. Pending wider qualification. Task140 adds six bounded BSDL cases with48 nonempty original/flat/generated replays and12 matching directional apply-group comparisons; Task142 adds nine bounded port cases with72 nonempty replays and18 exact directional canonical comparisons; these are not new maintained golden certificates. Task143 adds a fresh post-fix invocation/reference vendor pair with equal full exports and eight matching physical replay forms. Extend the remaining model/corpus evidence. Physical import covers scan-only applies on single TAPs and qualified Tessent boards. Broader physical/vendor equivalence remains open.|
| 13 | Concrete physical replay diagnostics | Completed in Task139 after independent review and one verified fix pass. Serial bit/expected/observed, named closed routes, unknown loads and original reservation causes are covered; ordinary fallback and failed-output protection are preserved. |
| 14 | Execute five optional reference-ANTLR cases | Completed in Task138. All six existing adapter methods executed without skips using the pinned reference and matching runtime; commands below. |
| 15 | Reconcile current documentation/checklists | Completed in Task138. Current guide/model/README summaries distinguish completed support and remaining work; historical plans link here. |

## TAP controller qualification after the December 3 inventory

* **Full-chip instrument access.** On the 218,331-byte `chip_top` ICL, the
  inserted controller selects HOSTIJTAG_1 and opens the SRI. That changes the
  selected DR path from one SIB to nine. Native source and flat ICL replay
  the three Tessent frames with every cared capture. Flipping a compared TDO
  bit makes strict replay fail. Three native logical runs took 0.14–0.15 s
  and 91,620–92,044 KiB peak RSS. This path previously exhausted the solver
  time limit. Tessent also accepted the native result and re-exported all
  three reference frames with the same loads and comparisons. The checked-in [vendor procedure](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/fullchip/sri.pdl)
  and [regression](../../../tests/src/pattern/test_multiple_tap_scheduling.py)
  use the repository’s chip modules.
* **Board transfers.** On the expanded two-chip boards, native and Tessent
  reject writes requested together on separate TAP interfaces. The native
  three-chip regression exercises a 12-bit instruction scan and a 34-bit
  data scan. Access to the middle return leaves the last controller idle.
  Both tools also accept a serial chain with shared TCK, TMS and TRST and
  only the final return exposed. Physical replay checks the vendor BYPASS
  compares. Tessent accepts ordinary writes across forked returns and rejects
  the same writes grouped with `iApply -together`.
  [Board fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/board_cascade/board.icl)
* **Procedure ownership.** Named sets apply pending accesses on close and
  either reset or carry hardware state and reservations on open. Registered
  setup and end calls distinguish ordinary and persistent takes. Regression
  checks cover restoration to reset and carried initial gate values, held
  instruction rejection, release, and a merge split over files in one set.
  On the same carried-open gate, Tessent and native both leave gate `01`
  after `initial` and gate `00` with IR `0010` after `reset`; both deliver
  target `0101`. A merge left open at a set boundary reports its source location.
  [CLI and examples](pattern-generation.md#named-pattern-sets-and-scan-setupend-procedures)
* **Local reset.** The full-chip SRI uses TAP test-logic reset. The separate
  `ResetAccessTop` TAP fixture has two cascaded reset TDRs. Its regression
  compares the entire source-preserving PDL against the original plus
  `core.root=1` and `core.branch.release=1`, each followed by an apply.
  Tessent 2026.2 rejects the unreleased input and accepts the generated
  reset-release input. Its export delivers `a.value=10` and `b.value=3`
  from the original procedure.
  [Native regression](../../../tests/src/pattern/test_icl_pattern_generation_main.py)

### Follow-up on the three TAP reference cases

| Case | Verified result | Remaining limit |
|---|---|---|
| Legacy dual AccessLink | Tessent 2026.2 can elaborate each original device with its matching BSDL, then elaborate the board in the same setup session. The board preserves common TCK, independent TAP controls, the writes of 5 and 10, and both register compares. The vendor PDL and STIL vectors match the prior per-device export flow. Both native builds replay the PDL on source and flat ICL. | The original module with two AccessLinks still crashes in `set_current_design`. Loading both BSDL inputs before selecting a device leaves the first device's TAP definition unresolved. The implicit-reset devices still report `ICL124-1`. |
| TCK rates | Tessent 2026.2 accepted consecutive 100 ns and 200 ns pattern sets. The second set carried TAP state with `-no_initial_ireset`. The combined STIL preserved both waveform tables and both instrument accesses and reads. | Each timeplate applies its period to both TCK pins. Unequal pulse counts trigger `W39-1` by default. Exporting with W39 set to Warning produced incorrect scan behavior in pin replay. |
| IEEE 1687 example | The repository and installed-source searches checked 157 BSDL candidates. The public example names `chip2542` and `ijtag_en`. No companion BSDL appeared in the IEEE download index or the public search. | Executable comparison still needs the `chip2542` BSDL. The example's TDO source also needs a concrete implementation for scan replay. [IEEE 1687 §6.4.17](https://www.elecenghub.com/NewSamples/IEEE/191443269/IEEE-1687-2014-2.pdf#page=8), [IEEE downloads](https://standards.ieee.org/downloads/) |

The follow-up input models, Tcl drivers, PDL, STIL, and diagnostics are in
`build/tessent-tap-followup-20261203/`. The preceding qualification receipts
are in `build/tessent-tap-closure-20261203/`.

The latest receipts are in `build/tessent-tap-qualification-20261203/`.
The W39 warning and baseline runs exported identical PDL. Independent STIL
decoding found 56 CKA and 112 CKB rising edges across 56 vectors in the warning
run, compared with 56 rising edges per clock in the baseline. Pin replay used
an explicit held-value capture source on both test registers. The 100 ns
baseline passed all 16 TDO compares and left B at `1010`. At 100 ns/50 ns,
B failed five compares and finished at `0000`. Source and flat ICL agreed.

A single native job now accepts interleaved raw IR and BYPASS scans on the
two independent Tessent-inserted TAPs. Each scan has its own `iApply`.
Tessent 2026.2 accepted both source and native PDL and exported identical
PDL and STIL vectors. Both native builds replayed the Tessent export to the
same physical PDL. Tessent rejected scans for different interfaces in one
`iApply`. The December 3 native check rejected shared TDI before the qualified
shared-input support above. The current checks reject an incomplete active
DR route and a wrong TDO comparison. The vendor input removed empty namespace
directives from the archived controller extracts. See the [board regression](../../../tests/src/pattern/test_raw_board_tap.py)
and the vendor receipts in `build/tessent-dual-inserted-tap-20261203/`.

A timed Icarus Verilog comparison used two copies of the Tessent 2026.2
inserted TAP controller with independent 100 ns and 200 ns TCK periods and a
25 ns start offset. Both source and flat native ICL agreed with the RTL on
all 186 pin events and 19 checked TDO bits. The probe applied an asynchronous
reset to one TAP while its peer's TCK was high. Both models rejected a
deliberately changed TDO comparison. The check obtains both TAPs' frames
from one generator invocation and schedules the pin events in the timed
board harness. [Run the optional RTL check](pattern-generation.md#timed-rtl-reference-for-independent-taps)

The unequal-rate trace also passes through an independent STIL compiler and
back into RTL simulation. A common 25 ns vector period preserves 100 ns CKA
and 200 ns CKB across 216 vectors. All 19 TDO strobes pass after decoding
the file. Physical ATE validation still requires a target tester and DUT
timing data. [STIL fixture and verification](pattern-generation.md#stil-vectors-for-independent-tck-rates)

The 56-vector equal-rate Tessent 2026.2 export for the legacy board also
has a verified concurrent-rate version. Independent retiming preserved the
original pin sequences and compares at 100 ns and 200 ns, with a 25 ns start
offset. The 449-vector STIL file passed all 16 TDO compares and left
the two instruments at 5 and 10 in source and flat pin replay. Inverting
one TDO expectation caused one failure in each model. The pin replay uses
the explicit held-value capture definition from the W39 control. The
Tessent input, postprocessing program and traces are in
`build/tessent-instrument-two-rate-20261204/`.

The native `--physical_pdl` mode now replays the legacy board's register
operations when each apply targets one Tessent BSDL-exported controller.
The board test covers both shared and distinct TCK, a reservation on the
peer TAP, and source, flat and generated replay. Tessent 2026.2 exported
identical PDL and the same 55 STIL vectors from the source and native
programs. The passing comparison uses explicit held-value capture for the
test registers. Without a capture source, strict replay reports the
observed `x`. The inputs and results are in
`build/tessent-legacy-physical-replay-20261204/`.

Exact register replay also works on a scan-only board with two Tessent
DFT-inserted TAPs and a four-bit TDR on each `HOSTIJTAG_1` route. The test
writes 5 and 10, compares both held values, and rejects a peer TDR driven by
the wrong TAP clock. For each clock wiring, Tessent 2026.2 produced the same
56 STIL vectors from raw scans, register PDL and the native physical output.
The native builds replayed the vendor PDL on hierarchical and flat ICL.
The fixture and receipts are in `build/tessent-inserted-physical-replay-20261204/`.

A separate pin-level prototype verifies simultaneous updates across two
inserted TAPs with a shared TCK. It aligns the packet ends, including mixed
IR/DR packets and unequal shift lengths, and passes 37 TDO compares on the
vendor controller RTL and both ICL forms. A one-cycle displacement preserves
all compares and fails the same-edge check. `--stil` now emits these pin
events directly from concrete register-PDL replay on independent TAP paths
that share TCK. The generated 31-vector STIL decodes with the Semi-ATE
compiler and matches all 62 snapshots and 24 cared comparisons across
the inserted Tessent controller RTL and the source and flat ICL models.
Both TDRs commit at 1975 ns; the mixed DR/IR group commits at 2975 ns.
All three replays reject a corrupted TDO compare at 620 ns.

For ordered physical register applies, `--stil_clock_timing` selects the
timeplate for each active root TCK while its peer stays low. The inserted
Tessent board used 100 ns and 200 ns timeplates in one 58-vector STIL file.
Decoding and replay matched 176 pin-event snapshots and 24 TDO strobes on
the generated RTL and both ICL forms. Each TAP had 29 rising edges including
the reset pulse, and the instruments finished at 5 and 10. Physical PDL
requires one TAP per apply.

In ordinary register PDL, explicit `iApply -together` can now use unequal
rates on isolated TAP domains. The 100 ns and 200 ns inserted-TAP fixture
compiled to 138 STIL vectors. The RTL and both ICL forms matched 140 snapshots
and 24 TDO strobes. The two TDRs updated together at 3750 ns, and the mixed
DR/IR group committed together at 5750 ns. Adding an ordinary read of TDR A
while TAP B is in BYPASS produced 178 STIL vectors. Both ICL forms matched
the RTL on 180 snapshots and 28 TDO comparisons. The scheduler models
the inserted BYPASS bit as capture and shift storage through Update-DR.
A peer capture dependency blocks concurrent export. Target tester qualification
still needs the actual timing and pin map. [TAP STIL export](pattern-generation.md#exporting-tap-vectors-as-stil)

The STIL exporter also records clocked TAP reset. On the mixed wired/tied-high
TRST fixture, `iReset` and `iReset -sync` emit the five TMS-high clocks and
an idle clock. The generated 52-vector STIL passes all 32 TDO comparisons
and matches all 93 snapshots at both edges after cold-reset convergence
across the Tessent RTL and both ICL forms. On warm TMS reset, the TAP enters
Test-Logic-Reset at 2925 ns and latches its reset instruction at 2975 ns,
on falling TCK. Asserted external TRST still resets the instruction
immediately. The post-reset read observes A=5 on wired TRST and B=0 on
Test-Logic-Reset. Flipping a TDO comparison at 4920 ns fails all three
replays. The generated PDL and STIL match the pre-fix output byte for byte.

The same exporter now accepts one physical raw IR or DR scan per apply.
On the two Tessent-inserted TAP boards, the six-scan program produces
58 vectors and matches the archive's 36 active Capture, Shift and Update
transitions, including all 24 cared TDO bits. The 56-vector Tessent archive
combines some Update-to-Select transitions. Both patterns replay to TDR
values 5 and 10 in the generated Tessent RTL. Replay also passes with
100 ns and 200 ns timeplates on separate TCK pins. A deliberate TAP B
comparison error fails at 8040 ns. Source and flat ICL produce the same
STIL for both raw and equivalent register PDL.

## Pattern lifecycle in STIL

Named sets and registered scan setup/end calls now export through a single
timed TAP replay. Closing a set applies the queue before preparing cleanup.
Carried sets preserve the previous controller state and reservations, and the
reset and initial modes restore their respective routing values. Physical
cleanup schedules separate applies on independent TAPs and records the
corresponding root TCK timeplates. This qualifies the scan-only lifecycle
part of item 7.

On the archived SliceTop workload, both native builds and Tessent 2026.2
reject the persistent gate reservation when it carries into the second set.
With either a release or a reset, both tools open the gate and deliver the
target payload of 5. Native replay emits one reset in the release case and
two in the default-reset case. Native replay restores the gate to `00` after
the data update. The Tessent PDL export keeps it at `01`, so the terminal
routing states differ. The regression checks exact STIL and PDL round trips
for the native lifecycle with source and flat ICL.
[Reproduction procedure](../development.md#compare-with-tessent-or-an-independent-model)

A fresh Tessent 2026.2 run opened the gate in the first set, then carried it
into a second set closed with `-network_end_state initial`. Both tools
left the gate open, wrote the target value 5, and encoded a three-cycle
loop for `iRunLoop -time 250ns` at 100 ns. Tessent reported 32 tester cycles.
Native STIL used 33 cycles including reset and the loop. The exports use
different valid access opcodes, so the pin traces are not byte-equivalent.

Scale checks used the 890-byte SliceTop ICL and one reused 49-byte PDL file
with a target write, apply, and 250 ns wait. Across three runs per build
on x86-64 Linux with GCC 16.2.1 `-O2`, 32 sets that each restored the closed
gate took 22.32–26.74 s and at most 107,552 KiB RSS with STIL. The parent
produced PDL alone in 24.77–32.74 s with at most 111,200 KiB RSS. A
128-set closed-gate STIL probe exceeded the 90 s benchmark timeout. With
the route opened in the first set, 128 carried sets took 2.24–2.47 s and at
most 96,376 KiB RSS, producing 74,260 STIL bytes and 128 held-clock loops.
The workloads differ in whether each set has to retarget through a closed
route. The later [closed-route measurements](#repeated-closed-tap-routes)
cover the same workload after schedule reuse.

## Repeated closed TAP routes

This qualifies the repeated closed-route workload under item 10. The native
scheduler retains up to four verified multi-scan plans for small single-TAP
models. Reuse requires a single ordinary write, the same TAP and network
state, scan fill and control masks, and no active reservation. The generator
replays each electrical scan and checks the final controller state and STIL
vectors. A regression changes the payload, then checks cache eligibility again
after an intervening write has changed which register bits control a data port.

Measurements used the 890-byte SliceTop ICL and the same 49-byte PDL file for
each set on x86-64 Linux with GCC 16.2.1 `-O2`. The 32-set dynamic runs took
29.34–34.98 s on parent `1c210b1` and 1.96–2.40 s with reuse. The 128-set
dynamic run took 110.90 s on the parent and 4.80–5.03 s with reuse. The static
build took 3.76 s and flat ICL took 5.23 s. The 128-set parent reached
115,568 KiB peak RSS and the candidate reached 117,940 KiB. PDL and STIL
matched the parent byte for byte. As a control, 128 sets carried through an
open route took 2.12 s on the parent and 2.27 s with reuse, with identical
output. Optimization for larger networks and other scheduling topologies
remains open.

Tessent 2026.2 completed four matching sets. Both tools opened the gate,
wrote `core.target=5` while closing the gate, retained the 250 ns wait and
restored IDCODE. Tessent selected scan opcode `0100` and native selected
`0011`. Both opcodes bind the same scan interface in the fixture. The
Tessent PDL replayed through native `--physical_pdl` on source and flat
ICL with both builds. Each run matched all eight cared instruction comparisons.
[Reproduction procedure](../development.md#compare-with-tessent-or-an-independent-model)

## One apply with instruction preparation and raw TAP data

This qualifies the single-TAP case under item 8. Physical PDL and STIL
accept a complete instruction write with an optional instruction compare
and one exact-width raw data scan in a single `iApply`. The two resulting
scans run in order, and generated PDL emits both apply boundaries. Physical
modeled readback exposes the IR observation and the raw return independently.
Each plane's miscompare mask contributes to the same status count. Source,
flat, and generated replay agree. In strict replay, invalid widths and
cared compare failures preserve both previously published outputs.

Fresh Tessent 2026.2 exports of the grouped and split forms contain identical
operations and vectors. The 36-vector Tessent and 38-vector native exports
agree on all 20 cared TDI and TDO pairs. Both native builds replay the Tessent
PDL on source and flat ICL. Broader raw configurations remain open.
[Comparison procedure](pattern-retargeting-references.md#ordinary-instruction-preparation-and-raw-data-scan-in-one-apply)

The scale probe alternated load values 150 and 165 with a reset before each
group. On x86-64 Linux with GCC 16.2.1 `-O2`, the 985-byte model and
116,773-byte PDL produced 1,024 successive IR and raw DR pairs and their
instrument reads in 2.50–2.68 s with at most 101,100 KiB peak RSS across
both builds and both model forms. In the same run, the split parent case
took 2.62 s and 101,968 KiB. The 128-group cases took 0.36–0.38 s.
Checks were running concurrently. Every PDL and STIL artifact matched its
parent split control byte for byte.

## Held capture data on a derived scan clock

This qualifies a counted standalone wait under item 3. A generated child
clock can sample the parallel update value of a reset-free ScanRegister
with one interface and a tied-low update enable. The rising edge samples
the held data. A later change to the source leaves the captured value
available for the falling edge. Original, flat, and generated replay
preserve `0011`, `0110`, `1100`, and `10x0`. An enabled or unknown update
source and clock/data reconvergence still fail the existing timing guard.

Tessent Shell 2026.2 rejects the isolated connection from `fwd.q[3]` to
the child TCK port during ICL elaboration. The diagnostic lists a parent TCK
port, an instance ToTCKPort, or a constant as permitted sources. IEEE 1687-2014
§§6.4.6.17–18 describe a common behavioral test clock and equivalent
forwarding. The added behavior is a native event model. An independent
Icarus Verilog edge simulation produced the same four observations.
[Comparison procedure](../development.md#compare-with-tessent-or-an-independent-model) · [IEEE 1687-2014](https://studylib.net/doc/27293768/1687-2014-1-)

The 1,865-byte fixture and 263-byte Tcl program produced 1,024 checked
observations in 6.35–7.56 s across three runs with each GCC 16.2.1 `-O2`
build on x86-64 Linux. Peak RSS was 127,064 KiB. The 128-observation
cases took 0.92–1.01 s. The parent rejected the new clock route before
producing observations.

## Derived scan clocks with a released root reset

Counted standalone waits now qualify derived TCK routes in scan-only models
with independent scalar root reset wiring. Both polarities replay across
source, flat, and generated inputs. An independent RTL model agrees on the
reset value, the stored child value before the falling edge, and the child
update. A coupled reset and reserved child destination still fail before
publishing output. This advances item 3.
[Comparison and reproduction](pattern-retargeting-references.md#derived-tck-with-a-root-reset)

## December 3 vendor comparison and native replay

| Items | Verified result | Remaining boundary |
|---|---|---|
| 2, 8 | Physical replay accepts one effective binary IR or DR scan on a reset-initialized, bound root TAP per apply. Three archived Tessent programs replay with every cared comparison. In the fourth, Tessent preserves the two source PDL comparisons on an instrument register with an unspecified capture source. The native modeled value is unknown on both reads. | See the updated TAP qualification above for cascaded and intermediate board returns. Parallel opaque children remain open. On the qualified two-chip boards, native and Tessent both require separate applies for raw scans on different named TAPs. |
| 3, 5 | A counted standalone TCK wait replays cascaded register-driven clocks. The leading edge samples held primary data and the trailing edge commits that sample even if the pin has since changed. | Clock/data reconvergence, multiple transitions on the same generated clock per external phase, and absolute waits that depend on an external waveform. |
| 4, 6 | Physical modeled IR/DR reads retain their actual values and miscompare history. Tessent 2026.2 rejects the archived self-fed and mutually fed DataRegister examples during elaboration, and rejects the read-callback fixture at ICL input. | General callback and timed histories remain open. Live readback requires a transport and target capable of returning aligned TDO or pin samples. |
| 7 | The same first and second PDL files used in the Tessent pattern-set experiment also reproduce the held, released and reset results in one native session. For the default-reset case, an explicit `iReset` is placed between input files. | Named pattern-set boundaries and setup/end procedures are covered by the updated TAP qualification above. |
| 10 | The original `ScanAddressBoundary` write now emits the archived 18-bit controller word `0b100101100100000101` in one apply. Before the write, the 18 capture bits are unknown. Afterward, the addressed read returns `0x96`. An explicit undriven reset or a disconnected client input still prevents the write. | General scheduling and merging of large mixed networks remain open. |
| 11, 12 | The dual-TAP fixture with explicit reset wiring replays on both builds. The implicit fixture declares two child reset pins without associating them with drivers. Archived Tessent 2026.2 runs crash during `set_current_design` on both dual variants. A single-TAP control passes. | The vendor crash prevents comparison on those exact inputs. Both expanded dual-chip boards have a working vendor reference. The scoped installation and usage-example search described below found no `chip2542` BSDL entity. IEEE 1687 §6.4.17 gives the example name but omits the required BSDL and generic controller definition. |

Tessent 2026.2 can also elaborate a two-chip board when each chip is first
exported with its BSDL-generated TAP hierarchy using `write_icl -hierarchical`.
Sequential writes on boards with shared and distinct TCK pins produced identical
four-apply PDL. Both boards rejected the two data writes in one `iApply -together`.
These first jobs used default clock timing. The separate timeplate experiment below measures a phase offset. Both native builds
now replay the archived Tessent PDL on the expanded chips, the one-chip board, and both two-chip boards. Each two-chip program
checks capture of both instruction registers and writes both instrument
registers. Replay gives the same generated PDL on the original hierarchy and
its debug flat ICL. A separate native pin-level regression advances only CKA,
checks CKB's held shift bit, and distinguishes the local TAP reset output
from the instrument's explicit TRST. See the [tracked Tessent fixtures](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/)
and the [usage guide](pattern-generation.md#tessent-generated-tap-controllers).

All twelve fresh Tessent Shell 2026.2 runs completed. The five source programs
reproduced the archived exports, and Tessent accepted all five native programs.
On the two-chip boards, the original uses opcode `0100` and the native
generator chooses `0011`. Both select the same instrument and deliver the
same writes. Tessent re-exports the native board program in seven applies,
compared with four for the original. The two raw-scan jobs produced
byte-identical PDL across shared and distinct TCK wiring. The [probe driver](../../../tests/src/pattern/probe_tessent_hierarchical_tap.tcl)
uses the tracked inputs to reproduce these runs.

Four additional Tessent runs queued a four-bit IR scan on `IFA` and another
on `IFB` before one apply. Tessent rejected all four combinations of shared
or separate TCK and plain `iApply` or `iApply -together`. Its diagnostic
requires separate applies for different scan interfaces. Native ordinary
and physical replay also rejected all four. The vendor logs are in
`build/tessent-inserted-tap-20261203/grouped-raw/`.

The inserted `chip_top_rtl1_tessent_tap_main` controller was also checked
against its Tessent 2026.2 Verilog. All 509 sampled pin snapshots matched
across all 16 states. The comparison covered both TCK edges, asynchronous
TRST, the declared state code, capture/shift/update enables, TDO enable,
IR selection and test-logic reset. The two clock-buffer types used zero-delay
buffer models in this functional simulation.

Tessent also replayed two procedures on the complete `chip_top` ICL at
`set_design_level chip`. The raw procedure compares IR capture to `0001`,
loads `1111` and compares the one-bit BYPASS capture to zero. Native physical
replay on the complete design and its debug flat ICL preserves both compares.
The instrument
procedure loads `HOSTIJTAG_1` (`0000`), opens the SRI SIB and reads it back.
Native logical replay completes the explicit IR transaction and the extracted
TAP/FSM/SIB path. At this earlier checkpoint, logical planning on the complete chip reached
the solver time limit. The full-chip regression above now completes. The vendor procedures and logs are in
`build/tessent-inserted-tap-20261203/fullchip*`.

In `patterns -scan`, Tessent applies a persistent take from the setup iProc
again at the end iProc. Holding the two-bit gate at zero during setup blocked
the end procedure's target write. An ordinary, procedure-scoped take allowed
the write, as did explicitly releasing the persistent gate in the end iProc.
Tessent expanded both successful setup/end pairs. Native sequential iCalls
matched all three ownership outcomes. With the setup network end state set
to `keep` and the end network end state set to `reset_all`, the persistent
case loaded the gate with `01` during the end transaction and then `00`.
The ordinary case loaded only `00`. The final exported scan closes the
gate in both cases. The scan probe uses a port-only RTL
stand-in and reports a setup TDO mismatch, so it verifies ownership and
procedure expansion only. In the separate named-set probe, an ordinary
top-level take persisted into the next set opened with `-no_initial_ireset`.
An ordinary take inside a called iProc ended on return. The inputs and logs
are in `build/pattern-set-ownership-20261203/setup-end/`.

A four-stage registered-clock cascade with an inverted sibling matched 384
independently calculated readbacks over 96 cycles. Both builds also rejected a
reserved update at the deepest receiver and preserved the prior output.
The source and generated-on-flat replay pair took 4.3–4.5 seconds on x86-64
Linux. At each external phase the scheduler checks connected clocks once per
active layer and allows at most one transition per generated pin.

Tessent 2026.2 also verified the per-file child-block boundary. An ordinary
`read_icl` loaded both `Retained` and `Child`. Reading the same definitions
with `-skip_child_blocks` returned only `Retained`. A third selected input with
invalid syntax after the pragma also returned only `Retained`. The scripts and logs
are in `build/skip-child-read-20261203/`. The native CLI accepts
`--skip_child_block`, `--skip_child_blocks` and `--skip` on paths in the
ordered `--icl` list.

The dynamic and static generators each passed 1,686 tests in 98 suites.
The 32-TAP scheduling case and the 1,024-bit ordinary-read benchmark first
exceeded their limits under parallel load. Both complete suites then passed
on each build when run serially with the original limits. The remaining
`make check` targets passed, including all six tests with the pinned reference
ANTLR parser. Results and binary hashes are in `build/remaining-work-20261203/`.

### Capture source, multi-TAP timing and pattern-set comparisons

The fourth archived pattern reads `RawIrTop.core.r[7:0]`. This eight-bit
instrument register declares `ResetValue 8'b0` and omits `CaptureSource`.
Its source PDL requests two comparisons, `00` and `A5`. The IR capture
comparison succeeds. The unknown appears in the following data scan. IEEE
1687-2014 §6.4.8, rule (j) and its explanation on printed p. 116, describe
the capture source needed to predict a scan-register read.
[Fixture ICL](../../../tests/cases/ours/pattern_generation/raw_tap_ir/model.icl)
and [source PDL](../../../tests/cases/ours/pattern_generation/raw_tap_ir/source.pdl).

| Capture description for `core.r` | PDL expected bytes | Tessent 2026.2 exported comparisons | Native modeled observations |
|---|---|---|---|
| Omitted, original fixture | 00, A5 | 00, A5 | XX, XX |
| Omitted, only the requested comparisons changed | 3C, 5A | 3C, 5A | XX, XX |
| `CaptureSource r;` | 00, A5 | 00, A5 | 00, A5 |
| `CaptureSource 8'h3c;` | 3C, 3C | 3C, 3C | 3C, 3C |

Here `XX` means eight unknown bits. The first comparison follows reset and
the second follows an update with `A5`. Tessent accepted all four exports.
On both native builds, modeling the omitted capture gives eight unknowns on
both reads. Strict physical replay of the Tessent-exported procedures rejects
the first cared bit for that model and passes with the explicit feedback
and constant sources. The export reselects the instrument before the second
data read. The capture
regression exercises hierarchy, flat ICL and generated PDL. The four vendor
dofiles, inputs, logs and exports are in `build/tessent-capture-source-20261203/`.

**Multi-TAP routing and timing.** On the expanded two-chip board, Tessent
produced identical logical PDL for three timeplates with a 100 ns tester
cycle. With equal pulses, both TCKs rose at 20 ns and fell at 60 ns. With
offset pulses, CKA retained those edges and CKB rose at 40 ns and fell at
80 ns. Both pins pulsed in the exported STIL vectors. Tessent rejected
`add_clocks` on a TCK port and a timeplate with two pulses on the same TCK.
Those two experiments leave independent TCK rates unqualified.

Tessent also accepted a board where A.TDO drives both DOUTA and B.TDI.
DINA→DOUTA accesses A alone. DINA→DOUTB shifts through A and then B. To
write B, the STIL loads the combined IR word `0001_0100` and the combined
data word `0_1010`, through A's one-bit BOUNDARY and B's four-bit instrument.
Native replay now binds the midpoint on both the chip hierarchy and flat ICL.
A downstream read samples the upstream TDO before the receiving edge. The
pin-level regression covers aligned and staggered TCK edges, including the
latched TDO while A.TCK is high. With IDCODE selected on one device and
BYPASS on the other, swapping the instructions moves the one-bit BYPASS
capture to the other end of the 33-bit word. An explicit self-capture
control reads A back as 5 after writing B to 10. The [midpoint fixture](../../../tests/cases/ours/pattern_generation/tessent_hierarchical_tap/board_midpoint/)
contains the source and Tessent export. Tessent 2026.2 accepted native
output for the two ordinary writes, replay of its four-frame procedure and
the asymmetric raw scans. Re-export reproduced the reference PDL bytes.
The STIL port order, loads, unloads, timing and physical vector statements
matched for those programs. Waveforms and reverse-run receipts are in
`build/tessent-board-timing-20261203/midpoint-native-comparison/`.

**TAP ownership.** Tessent 2026.2 and native PDL gave the same access
outcome in seven tests that reserved the TAP instruction itself. A persistent
take with BYPASS loaded blocked an instrument write across a no-reset
pattern-set boundary and across setup/end calls. Explicit release, ordinary
procedure exit, or a reset allowed the access in the corresponding controls.
The port-only RTL emitted a TDO mismatch during setup, so the setup/end
result establishes procedure expansion and ownership. Tessent identified
the held IR bits. Native now reports the reserved IR, its held bit mask and
the unreachable register when those bits exclude every instruction route to
a single requested instrument register. An inconclusive route check leaves
the ordinary scheduling search available.
For the tested BSDL the access opcodes are `0011` and `0100`. Holding bit 2
at one permits `0100`, while holding bit 3 at one excludes both opcodes.

Tessent Shell opens and closes named pattern sets and registers setup/end
procedures. The original native comparison ran ordered PDL files in one session. Pending
accesses can carry across two native input files, and an explicit `iReset`
reproduces the default reset between Tessent sets. The seven inputs and logs
are in `build/pattern-set-ownership-20261203/tap-instruction/`.

**Legacy references.** The original two-AccessLink input still lacks a vendor
comparison. The Tessent logs place the crash during `set_current_design`,
before PDL execution. A standalone ProbeB run passed when supplied with its
own BSDL entity. With both entities concatenated, Tessent had loaded ProbeA.
On the two expanded boards, Tessent completed the equivalent ordinary
request to write 5 to A and 10 to B and then read them. Both native builds
replayed the vendor procedure from the hierarchy and from flat ICL. Tessent
also accepted the native-generated PDL. The vendor used six applies with
opcode `0100`; native used three with the equivalent `0011` access opcode.
Tessent rejected the separate experiment that required the writes together.

IEEE 1687-2014 §6.4.17, printed pp. 133–135, gives two illustrative
AccessLink examples. The standard-TAP example names `chip2542` and
`ijtag_en` without supplying the BSDL opcode definition. The generic example
leaves the controller behavior to its implementation. The 2026.2 install
and usage-example search found no matching BSDL entity. Both native builds
report the missing BSDL when given the standard example alone. The exact
legacy inputs, search scope and nine vendor run receipts are in
`build/tessent-legacy-comparison-20261203/`.

## December 2 implementation and qualification

| Items | Behavior verified | Remaining work |
|---|---|---|
| 2, 8 | Fixed shared return lanes accept an explicitly constant active enable. Hierarchical registers on fixed, disjoint named raw chains preserve ordering, inversion and actual readback. | Dynamic overlapping returns, independent TAP phases, multi-TAP raw scans and parallel opaque children. Direct intermediate register-bit scan sources are constrained by IEEE 1687-2014 §6.3.12(c). |
| 3, 5 | Counted standalone waits sample opposite child-clock edges from the same prior state. A held register bit can clock a child with stable controls and capture data. Absolute waits on initialized TAPs sharing one TCK in Run-Test/Idle check that both phases preserve all controllers and scan storage. | Clock feedback with reconvergent paths, cascades, changing capture data, and time-dependent behavior requiring an external waveform. |
| 4, 6 | A write through single-input Boolean logic or a vector comparison with one cared bit can determine a callback operand. Primary callback readback supports independent relative clocks and invariant absolute waits. Modeled endpoint observations retain their known or unknown values through replay. | General symbolic/serial callback prerequisites, physical callback output, broader timed/interface histories and live transport. |
| 7 | Nested merged calls with a taken clock maintain their individual frequencies through serialization. The regression checks the exact root wait counts before release and after an override. | Cross-pattern-set ownership, setup/end lifetimes and wider TAP/scan ownership. |
| 10 | A one-frame logical register write can infer a complete input word from agreeing repeated or inverted bit references and matching constants. Unmapped bits and inconsistent requirements return to the ordinary solver. | General scheduling, merging and larger mixed topologies under the existing resource limits. |
| 11, 12 | The 1,334-file default-model audit now records 1,065 canonical models, 11 unbound hierarchical links and 687 original elaboration failures. Eleven standalone standard-link models preserve their public names through export. Nine hierarchical fixtures replay with companion BSDL and PDL. A tenth dual-TAP model reloads from flat ICL with its bindings. | The dual-TAP PDL requires explicit reset connectivity. The remaining IEEE example needs the companion chip2542 BSDL and generic controller behavior. Broader model and vendor qualification remains open. |

Of the 687 standalone elaboration failures, 316 reported a missing module.
With documented companion inputs, 82 of those 316 models round-tripped.
They include 62 imported EDA modules, 3 benchmark modules, 15 local pattern
fixtures, and both namespace examples in IEEE 1687-2014 §6.4.4. Five local
models used companion BSDL. These figures describe configured models and are separate from the
standalone totals above. Source order comes from `tests/cases/eda_sources.json`,
the pattern oracle manifest, benchmark fixture headers, and the standard’s
File 1 and File 2 example. The EDA, benchmark and local fixture results
are in `build/remaining-work-20261202/{results,bench,groups}.json`.

Eight of the 62 EDA results use four modular SLM configurations. The gate
Tessent log records the 38-file `read_icl` invocation. The gate and RTL
drivers use Tcl `lsort` on the ICL directory for each configuration.
The gate design, gate TAI, RTL design and RTL TAI respectively contain 38,
18, 33 and 13 modules. All 102 round-tripped from the original inputs and
from their repository definitions. The maintained
[configured-model regression](../../../tests/tests/src/pattern/test_audit_model_corpus.py)
reconstructs the groups offline and checks the full and TAI topologies at
730 and 398 nodes.

Each of the 11 unbound standard links selects a child instance.
IEEE 1687-2014 §6.4.17 requires the instance for binding. The flat exporter
now directs callers to bind the matching BSDL on source ICL. Ten fixtures
have companion BSDL. Nine verify source, flat and generated pattern replay.
The tenth exports with both TAP models and needs explicit reset connectivity
for PDL generation. The `chip2542` example needs its BSDL and a definition
of the generic controller for physical replay. Tessent 2026.2 confirms the
BSDL and instance requirements on the single-TAP control.
[Comparison procedure](pattern-retargeting-references.md#compare-standard-accesslink-binding-in-tessent)

The two imported chip programs now replay with their archived input order.
The nested host in `tessent_multi_from_so` supplies the serial branch and
selection wiring. Each of the two SIBs in `tessent_iwrite` has one eligible
receiver with an undriven select. IEEE 1687-2014 §6.4.6.11 assigns selection according to
the active serial path in that case. The dynamic and static generators
each emitted 17 applies for the multi-return program and 8 for iWrite, with identical bytes on original, flat, and generated replay.
The archived Tessent exports also replayed, with 15 and 5 applies. The
iWrite sensor contributes six unknown read bits because it has no modeled
data source.

The offline reverse checks now certify those two archived exports and
`ScanAddressBoundary` against their original input hashes. The original
`ScanAddressBoundary` PDL completes without an initial reset. It writes
`0x96` through the same 18-bit controller load in one apply. A fresh
Tessent 2026.2 run on the native-generated PDL also matches the archived
original-input trace in the maintained forward check.
[Directional checks](../../tests/tessent-goldens.md#commands)

`AddressOverflow` retains the documented
[computed address width rule](../../tests/tessent-oracle.md#address-domain-probes-2026-10-25).

An absolute wait on one shared TCK checks one rising and one falling edge
across all controllers. Three fresh runs at each duration (1 ns and
1,000,000,000,000 ns) took 0.02 s with two TAPs and 0.03 s with sixteen TAPs
on x86-64 Linux; peak RSS was 51,580 KiB. Each TAP had an eight-bit data
register and a four-bit instruction register. A regression where only the
second TAP changes its shift storage rejects the wait and preserves the
previous output.

The wide-load regression uses a 4,095-bit register fed by a 4,092-bit input,
a repeated inverted bit and a constant. On x86-64 Linux with GCC 16.2.1
at `-O2`, three generator runs with `--model_readback` and GNU time
`-f '%e %M'` completed in 0.13–0.14 seconds at up to 117,680 KiB RSS.
The parent reached its solver limit in 2.08 seconds on each run. The
128-bit input control produced byte-identical PDL. The wide test verifies
the driven word, observed low bits and two miscompares on source, flat, and
generated replay in `tests/src/pattern/test_modeled_data_readback.py`.

Tessent Shell 2026.2 ran the clock-ownership source and generated PDL with
a 100 ns root clock. For three serial procedure calls, both exports were
byte-identical and contained root waits of 6, 8, 10, 15, and 20 cycles.
For the nested merge, Tessent exported two absolute waits of 600 ns and
2,000 ns from the source. The generated PDL retained the five serial waits.
Serialization is permitted by IEEE 1687-2014 §7.9.18(h). The two nested
exports differ in duration and do not establish timing equivalence.
The four inputs, exports and vendor logs are in
`build/clock-ownership-20261202/{sequential,merged}/{source,generated}/`.

On December 3, Tessent Shell 2026.2 ran the same two named pattern sets
three times using the `SliceTop` model. In the first set a procedure took
`core.gate -persistent`, wrote zero, and applied it. With
`open_pattern_set second -no_initial_ireset`, the tool rejected the write
of 5 to `core.target`: reaching it requires setting `core.gate[0]` to one.
The log reported both gate bits held at zero. Releasing the gate in the
second set allowed the write. Opening the second set with its default reset
also allowed it. Both successful exports contain the gate-opening apply
and the target write. The commands, exports, and logs are in
`build/pattern-set-ownership-20261203/{carry,released,default}/`.
The native generator currently treats all `--pdl` files as one session.

The updated dynamic and static generators each passed 1,679 tests across
98 suites. The remaining `make check` targets passed. The 44 chip-program
checks include the two archived Tessent exports. The preceding 1,671-test run also executed all six reference
ANTLR tests with the pinned parser and runtime.

The shared formatter CLI also rejects explicit stdin together with a filename
before processing either input or overwriting a requested output.

## Reference verification

Reference: Honza255/icl_parser at 333f8bc7a54964138ac14a34fde9e942c496436d;
runtime antlr4-python3-runtime 4.7.2. Both are isolated under owned /tmp paths.
The reference is an independent syntax oracle, not normative authority.

    ICL_REF_DIR=/tmp/icl-reference-completion-20261120 /tmp/icl-reference-runtime-20261120/bin/python tests/tests/test_antlr_diff.py

Result: six tests ran, zero skips, exit 0, including all five formerly skipped
reference cases. Temporary paths are reproduction details, not installed
application dependencies or a guarantee that an external checkout remains
available. Task 138 evidence is retained under build/completion-records-20261120/.

## Existing qualified baseline

Task 137 at400d2ba is complete: 28 reset cases per binary variant, normal and
leak-enabled sanitizer suites, Rocky 51 suites/820 cases per variant, source
archive and dynamic/static installation checks. Four archived vendor exports
replay natively with --physical_pdl and preserve 13 explicit loads/seven applies.
All 13 reset-specific implementation plans are complete. This does not close
the broader items above or strict coverage item 1.

See [model acceptance](pattern-model-coverage.md#current-evidence-and-remaining-work)
and [current verification](pattern-generation.md#current-verification).

## Task152 qualified increment

Actual scalar root/child and bound single-TAP raw return histories, plus strict
root opaque named-chain execution/unknown histories, pass40 qualification
gates,62x1008 tests per generator,14 native/14 sanitizer suites,30 quality
checks, packaging,4011 input/31 executable hashes and57 scale processes.
Both Important review findings are fixed in one test-first pass; two current
Minor findings and the prior Task151 numeric-prose Minor remain deferred.
Broader item6/8 topologies, callbacks, timed histories and device transport
remain pending. Physical PDL retains its raw iScan rejection; use normal raw
PDL for these histories. Coverage item1 remains excluded.


## Task153 qualified increment

Explicit callback-only DataRegister procedure execution and reset-source replay
pass43 qualification gates:14 native/14 sanitizer suites,63x1048 tests per
generator,24 quality checks, source packaging and4014 input/31 product hashes.
One fresh independent review found0 Critical,7 Important and1 Minor findings.
A single test-first pass fixes all7 Important findings; the benchmark's original
fixture-dimension labels remain deferred and are explained beside the results.
Fifty-one matched scale/replay processes and six wide-alias memory checks pass.
At1024 targets/four Apply groups, median source runtime is25.9599s; larger routine
workloads need measured scheduler work under item10. Automatic downstream/mixed/
merged callbacks, callback histories and physical output remain item4 work.
Coverage item1 remains excluded.

Task153 is merged into master; seven integration checks,4014 input hashes,
16 copied qualified executables and117 preserved stashes are verified.


## Task154 qualified increment

Conservative primary solver state indexing improves the measured1024-target/
four-group callback workload from26.2120s to2.6123s with identical patterns,
106920KiB peak RSS and60 corrected fresh-directory scale/replay processes.
All46 qualification gates pass, including14 native/14 sanitizer native suites,
64x1058 tests per generator,13 sanitizer CLI modules, six quality checks,
packaging and4016 input/31 product hashes. The single Important benchmark
repeatability finding is fixed in one RED→GREEN pass; one ownership-test
diagnostic Minor remains deferred. The broader item10, remaining callback
functionality and other pending inventory items are still open.

Task154 is merged into master; seven integration checks,4016 input hashes,
16 copied qualified executables and117 preserved stashes are verified.

## Task155 qualified increment

Fixed modeled root parallel raw groups now retain both chain requests,
execute one native CSU, return actual captured words and complete omitted
fields with their current fill. Source/flat/generated exact replay, native
rollback/ownership/copy tests and93 scale/control processes pass. All47 post-fix qualification gates and179 performance/control processes pass;
review's four Important issues are fixed and two Minors deferred. Items6/8 remain
pending for the broader topologies, raw merge and transport work.

Task155 is merged into master; seven integration checks,4018 input hashes,
16 copied qualified executables and117 preserved stashes are verified.

## Task156 qualified increment

The default-model corpus audit is reproducible and wired into corpuscheck.
All1016 required canonical identities pass, including twelve previously
invalid empty ToSelectPort serializations. Fourteen missing-enum inputs now
report names/source context. Declared unsupported and original elaboration
errors stay visible, without invented dependencies or defaults. All52 qualification gates and92 measured processes pass after five test-first
Important fixes; one Minor remains deferred. Broader11/12 acceptance remains open.

Task156 is merged into master; nine integration checks,4024 input hashes,
19 copied qualified native products and117 preserved stashes are verified.

## Task157 legacy launch declaration increment

The existing ScanOutPort LaunchEdge Falling compatibility form now survives
canonical flattening with its original source, Enable, attributes and scope.
This preserves declarations through the current model; it adds no physical
launch timing semantics. The maintained default audit moves one identity to
canonical acceptance (1017 total); four other legacy SIB models reach their
existing PortGroup boundary (55 explicit unsupported total). The 691 original
elaboration errors remain visible. Broader 11/12 remains pending.
All 53 qualification checks and six corpus measurements pass after one
Important test-first review fix; two Minors are deferred. Master integration
is pending.

Task157 is merged into master; eleven integration checks, 4025 input hashes,
19 copied qualified native products and 117 preserved stashes are verified.

## Task158 legacy PortGroup increment

Native membership now resolves declared local ports across commented/inline
lists, keyword names, ranges, repeated instances and segmented functions.
Valid annotations survive canonical flattening without adding data-flow or
PDL target behavior. Current corpus:1024canonical/44unsupportedAccessLinks/
695original elaboration errors. Seven actual models advance to canonical
acceptance; five undefined-member fixtures are explicitly invalid models.
All54 qualification checks pass after three test-first Important fixes, with
14native/14SAN,68x1094 methods per generator, nineCLI methods and21C++quality.
Fresh108scale/6corpus/3guide-example processes pass with exact hashes and the
measured10s/512MiB bounds. Independent review has noCritical/Minor finding.
Master integration is complete; the verified result follows.
Broader11/12 remains open; coverage1 remains excluded.

Task158 is merged into master; thirteen integration checks, 4026 input hashes,
19 copied qualified native products and 117 preserved stashes are verified.

## Task159 write-callback endpoint observation increment

The qualified increment enables --model_readback for actual ordinary endpoint
observations during explicit write callbacks. Abstract callback storage and
requested/generated postconditions never become actual observations, including
mixed/inverted alias assumptions and reset defaults. Invoked read callbacks,
physical callbacks, automatic/mixed/together/merged dispatch and broader timing
remain open. This increment does not close whole items4 or6, or excluded item1.
All55 post-fix qualification gates pass (14 native/14 sanitizer,69x1117 each
generator,18 C++ quality,4028 input/36 product hashes). All five Important review
findings are fixed in one test-first pass; no Minor findings.90 actual-observation,
60 existing-callback, six alias and six corpus measurements pass their bounds.
Integration evidence is recorded after the merge.

Task159 is merged into master;17 integration checks pass on4028 identical input
hashes/19 copied qualified native products, with117 stashes preserved. Receipt:
build/callback-endpoint-readback-20261123/merged/receipt.json.


Task162 is merged into master;24 integration checks pass on4036 identical input
hashes and20 copied qualified native products, with117 stashes preserved.
Receipt:build/mixed-callback-aliases-20261123/merged/receipt.json. Broader original
items remain open as listed above; coverage item1 stays excluded.


## Task163 qualified increment

Task163 passes63 final qualification gates:15 native and15 leak-enabled sanitizer suites,73 suites/1189 methods in each generator variant,15 C++ quality checks, source packaging and4039 input/38 product hashes. The72 regular downstream processes peak at4.2884s/373760KiB; six512/1024-bit runs peak at1.1308s/121236KiB. All324 new/preserved matrix and guide processes plus4 dynamic allocation probes pass. Independent review found0Critical/5Important/1Minor; one test-first pass fixes all five Important findings. The benchmark checks postcondition counts, widths and allowed names; exact ordered register/value pairs remain a deferred Minor. Functional regressions check identities and payloads. All26 merged-result checks pass on identical4039 inputs and20 copied qualified executables, with117 stashes preserved. Broader inventory and excluded coverage item1 remain open.


## Task164 qualified increment

Task164 passes 64 final qualification gates: 15 normal and 15 leak-enabled
sanitizer native suites, 74 suites and 1,208 methods in each generator
variant, 12 C++ quality checks, source packaging, and exact hashes for 4,041
inputs and 38 executables. The 72 regular merged-callback runs peak at
4.5367s/394712KiB; six 512/1024-bit runs peak at 1.1075s/121104KiB. All 405
new and preserved matrix/example processes and four dynamic allocation probes
pass.

Independent review found zero Critical, three Important and one Minor finding.
One test-first pass fixes pending-queue transfer between calls, inherited
callback-context barriers, and filtered prerequisite anchors. The benchmark
checks ordered register/value postconditions and endpoint frames separately;
checking their relative Apply-group placement remains a deferred Minor.
Functional regressions check actual frame boundaries. The total deferred Minor
count is 16. All 28 merged-result checks pass on identical 4,041 inputs and 20 copied
qualified executables, with 117 stashes preserved. Broader inventory and
excluded coverage item1 stay open.


## Task165 qualified increment

Task165 passes 68 final gates: 15 normal and 15 leak-enabled sanitizer native
suites, 75 suites/1,211 methods in each generator variant, three C++ quality
checks, corpus audit, source packaging and exact hashes for 4,044 inputs/38
executables. All 72 matched benchmark/replay outputs agree, and four dynamic
allocation probes pass. At 256 connected targets/four value groups, three-run
source medians are 15.9208s for parent 92e6295 and 10.0586s for Task165, a 36.8%
runtime reduction with complete byte-identical outputs. Across current normal
and sanitizer cases, peak time is 11.2675s and peak RSS is 335856KiB. Final current bound misses: 4, against
unchanged 10s/512MiB regular or 10s/256MiB wide limits. Coverage includes
64/128/256 normal targets, 16 sanitizer targets, 512/1024-bit words and
source/flat/generated replay. Generated callback
notes are literal; only source/flat forms execute the callbacks.

Original independent review found 0 Critical, 0 Important and 2 Minor findings.
An actual timing miss made early-exit reporting an Important acceptance
gap; one test-first fix completes the matrix and still returns failure for
missed bounds. Its standalone test passes on normal/static/sanitizer builds.
Timed-out benchmark child cleanup remains deferred. Total deferred Minors:
17, including 16 inherited. Maintained width/mask/serial checks pass on
normal/static/leak-enabled sanitizer products. Reviewer-reported 416 direct
decoder combinations also passed, but that temporary harness was removed;
it is not an archived reproducible qualification artifact. Earlier retained
runs missed the bounds at 256 normal targets (10.8165s) and 64 sanitizer
targets (586672KiB). Runtime varies; larger workloads and the 64-target sanitizer
case are not generally certified. All 13 merged-result checks pass on identical
4,044 inputs and 20 copied qualified executables, with 117 stashes preserved. Broader inventory10 and the other
pending items remain open; item1 remains excluded.

## Task166 qualified increment

Task166 passes 70 qualification gates. Full normal/static generator runs each
cover 76 suites/1,223 methods; affected leak-enabled sanitizer CLI, corpus,
three C++ quality checks, source packaging and four allocation probes pass.
The 15 normal/15 sanitizer native suite results are retained from Task165,
with exact proof for 4,041 shared inputs, unchanged native build rules,
30 executable hashes and original passing raw logs. These are reused
executions. Final hashes cover 4,046 inputs and 38 executables.

All 84 matched raw-merge/serial/source/flat/generated measurements and four
guide-example processes pass. Cases cover 16/64/256 calls, 512/1024-bit words
and 16-call sanitizer runs. Measured maxima are 2.5990s and
403624KiB, within the existing regular 10s/512MiB and wide 10s/256MiB
bounds. Every input/compare word and Apply boundary matches its parent serial
control. No parallel raw speedup or larger topology/latency guarantee is claimed.

Independent review found 0 Critical, 1 Important and 2 Minor findings.
One test-first pass replaces an obsolete empty-merge rejection with exact
serial replay, retaining three unsupported-topology negatives. Deferred
Minors concern separate source/flat reset artifacts and high-bit data in
committed wide benchmarks; independent alternating-byte probes match both
wide widths. Total deferred Minors: 19, including 17 inherited.
One guide run hit LeakSanitizer's sandbox ptrace restriction; the same check
passes outside the sandbox with leak detection enabled. Both logs are retained.
All 13 merged-result checks pass on identical
4,046 inputs and 20 copied qualified executables, with 117 stashes preserved. Broader inventory8 and
other pending items remain open; item1 stays excluded.

## Task167 qualified increment

Task167 passes 74 qualification gates: 15 fresh normal and 15 leak-enabled sanitizer native suites, 77 suites/1,243 methods in each generator variant, affected sanitizer CLI, corpus, 12 changed-range C++ quality checks, source packaging and four allocation probes. Exact hashes cover 4,049 inputs and 38 executables.

All 378 matched measurements have correct observations/replay, and four guide processes pass. The matrix includes 16/64/128-call PIO/raw histories, parent/current serial and current observed/unobserved merges, three source/flat/generated repeats, 512/1024-bit high-bit words and 16-call sanitizer observations. Maxima are 2.6263s and 438028KiB, with 342 cases within the existing regular 10s/512MiB and wide 10s/256MiB bounds. All 36 1,024-bit PIO parent/current serial and observed/unobserved source/flat/generated cases exceed the 256MiB wide memory bound (301332–337624KiB); no time bound is missed. The benchmark retains all misses and exits nonzero. 1,024-bit PIO memory closure remains open under inventory 10, alongside Task165’s 256-call latency misses. Source/flat queries and generated literal notes are reported separately; actual captures, full observation lists, exact serial controls and Apply counts are checked. No parallel observed-merge speedup or larger-scale guarantee is claimed.

A native-only RED probe demonstrates that removing the old guard would expose source value 0 versus generated value 9. Provider-aware serial normalization fixes that trajectory; no-provider/cached/manual/never-read/zero-status/pre-merge controls retain existing batching. Distinct source and flat reset artifacts are checked. Physical/opaque/invoked-read/automatic/timed history limits remain. Broader inventory 4/6/8 and the other pending items stay open; item 1 remains excluded.

Independent review found 0 Critical, 3 Important and 3 Minor findings. One test-first pass fixes both standalone benchmark false-green paths and adds a real callback reset-release/order regression. Missing flat models now fail without skipping generated replay; unobserved frames must match the parent serial output after only observation notes are removed. The reset test fails on a temporary executable missing only the second render latch argument and passes on the qualified executable. The new three-method reporting suite passes on normal/static/sanitizer variants, and both full77-suite/1,243-method generator variants plus affected sanitizer history and packaging checks are refreshed. All 4,046 shared inputs and 38 executables are identical across this Python-only fix pass; the 30 native passes are fresh executions from this task, before the test/reporting fixes.

Three new Minors remain deferred: wide raw cases capture reset0 rather than a high-bit word (independent two-scan512/1024-bit probes pass); failed-row query/note counters derive from fixture expectations; and an older raw-merge guide paragraph still lists the previous modeled-history guard. Total deferred Minors:22, including19 inherited. The 36 wide-PIO memory misses remain performance acceptance work under inventory10; no resource bound is raised.

All 15 merged-result checks pass on identical 4,049 inputs and 20 copied qualified executables. The merge is pushed to master, the owned task branch is deleted, and all 117 stashes remain. Broader inventory items and the retained performance acceptance failures remain open.

## Task168 qualified increment

Task168 passes 76 fresh post-review qualification gates: 15 normal and 15
leak-enabled sanitizer native suites, 78 suites/1,253 methods in each full
generator variant, affected sanitizer CLI, corpus, three C++ quality checks,
source packaging and four allocation probes. All ten focused methods pass
normal/static; sanitizer passes nine functional methods and explicitly skips
the large memory gate. Final hashes cover 4,050 inputs and 38 executables.
The earlier Python-only evidence reuse and pre-review matrix remain archived;
the final full qualification uses the narrowed implementation.

All 378 final matched processes preserve actual observations and exact
serial/source/flat/generated replay; four guide processes pass. All current
cases meet the existing 10s/512MiB regular and 10s/256MiB wide bounds. The 27
current 1,024-bit PIO serial/observed/unobserved cases use
76148–111072KiB and at most 0.1155s,
versus 301396–336164KiB for nine parent controls.
All 369 cases other than those parent misses meet their bounds. The benchmark
retains nine parent memory failures and exits 1. Overall maxima, including
sanitizer cases, are 2.2729s/438160KiB.
This closes the measured wide-PIO case under inventory 10. The earlier
72-process callback follow-up still has three 256-target time misses; that
latency target and broader optimization remain open.

Independent review found zero Critical, two Important and one Minor finding.
Removing a constant objective preserves preference ordering but can change
Z3's choice among equally optimal models. One parent-backed test detects a
different implicit read-enable history that makes a Tcl condition fail;
another detects different physical read targets/comparison masks. Both fail
on the reviewed implementation and pass on the parent and final build. One
test-first fix retains the entire original objective list unless every primary
candidate has a full binary goal and every requested read bit has exactly one
candidate route, as well as requiring a one-frame horizon. These guards reuse
the existing route/pin walks. Symbolic words, constraints, drive count, data
deviations, reset behavior and later-frame preferences remain intact.

The first literal-word substitution failed memory and was reverted. The
partial Massif trace remains diagnostic evidence. An earlier temporary
horizon-guard mutation changed intermediate pin 11 to 9 and failed the
maintained control; the final stricter implementation also passes that control.
The reset-less fixture rejection was a fixture error, not an unsupported
schedule. Partial-X fill, inversion, ascending slices, unforced enables,
reservations, end-state restoration and failed-output preservation pass.

The new deferred Minor is the wide test's ASAN_OPTIONS-based skip: exporting
that variable on an ordinary executable can also skip the gate. Raw final
normal/static logs confirm the memory gate ran. Total deferred Minors: 23,
including 22 inherited. Wide-ASAN memory closure and broader topologies are
not certified by these measurements.

All 14 merged-result checks pass on identical 4,050 qualified inputs and 20
copied executables. The merge is pushed to master, the owned task branch is
deleted, and all 117 stashes remain. Broader inventory work stays open.

## Task169 qualified increment

Task169 passes 80 final qualification gates: 15 fresh normal and 15 leak-enabled
sanitizer native suites, 78 suites/1,253 methods per full generator variant,
affected CLI/corpus, three C++ quality checks, source packaging, reporting and
four allocation probes. Exact final hashes cover 4,052 inputs/38 executables.

A real linker-wrapped Z3 API counter is RED on parent with 997,408 model
evaluations and GREEN at 471,064, below its 600,000-call
work bound. Both runs verify all 1,028 physical frames and 1,024 callback
postconditions. Existing word/mask/serial and pin-choice controls pass on
normal/static and leak-enabled sanitizer builds. The large sanitizer pin-memory
gate remains explicitly unrun; smaller functional cases pass.

The local cache stores complete decoded word/mask pairs only for one successful
primary model. It changes three decode call sites and retains every concrete
state/fill check, objective and constraint. Retained frame expressions keep
the AST-ID keys alive; cache entries never cross a model. Memory is proportional
to unique decoded pairs and their word lengths, with logarithmic map lookup.
No public interface or new dependency is added.

All 450 final matched processes pass their hardware and applicable observation
comparisons: 72 word-decoding cases and 378 merge-history cases. The 90
unobserved merge controls compare against the parent after removing only its
observation notes; other cases retain complete pattern comparisons. All current
cases meet unchanged 10s/512MiB regular and 10s/256MiB wide bounds. The word
matrix covers 64/128/256 connected targets/four groups, 512/1024-bit words,
16-target sanitizer cases and three source/flat/generated repeats. Matched
256-target source medians are 9.3949s parent and
7.9338s current (15.6%
reduction in these runs). Current and sanitizer word cases peak at 7.9704s/304852KiB;
merge cases peak at 0.7677s/438260KiB. Both aggregate RSS peaks are from sanitizer
rows. Wall-time and RSS maxima need not describe the same process; use matched
normal parent/current rows for performance comparisons.
Four guide-example processes pass. The parent already contains Task168's
wide-PIO memory fix; all 378 merge measurements meet their bounds.

Timing varies: the earlier 72-process follow-up retained three 256-target
misses, while this task's fresh 12-process native baseline passed near
9.3–9.4s before the cache. Both records are retained. The native decoder probe
measures 524,292 repeated pairs among 793,612 calls; a partial Callgrind run
hits the existing solver timeout under instrumentation and is diagnostic,
not a native performance result. The deterministic real-call work reduction
does not depend on that timing variation. This closes the measured 256-target
case in the final matrix; broader inventory10 work and larger workloads remain
open. Item1 remains excluded; 23 inherited deferred Minors stay deferred.

Independent review found zero Critical, two Important and one Minor finding.
One test-first pass replaces assertion-based process/counter checks with
explicit errors (including zero/missing counts) and pins the complete work-case
output to the qualified parent SHA-256. Optimized-Python failures, moved
postconditions and an added empty Apply all fail before the fix and pass the
new rejection tests afterward. The three-method reporting suite, real linked
API counter and source package are refreshed. The 79 broader gates ran before
these Python-only fixes; exact proof preserves 4,050 shared inputs and all 38
executables, including both full generator variants and 30 fresh native passes.

The new deferred Minor concerns the description of unobserved merge controls
and labels for aggregate sanitizer RSS peaks. Detailed matrix rows retain the
actual owners and comparisons. Total deferred Minors: 24, including23 inherited.

All 17 Task169 merged-result checks pass on identical 4,052 qualified inputs
and 20 copied executables. The merge is pushed to master, the owned task branch
is deleted, and all 117 stashes remain. Broader inventory work remains open.

## Task170 qualified increment

Task170 supports actual native endpoint histories inside/after invoked read
callbacks. Expected arguments remain comparison data: requesting0 while q is9
observes9 and two mismatches. Logical callback register history remains
unavailable after completion, including generated-prefix reuse; untouched
manual read/miscompare bits remain intact. Source, flat and generated
continuations agree on endpoint writes.

Final independent review found0 Critical,3 Important and1 Minor finding.
One test-first pass fixes stale pending markers across helper frames and
coalesced requests, loss of logical-history invalidation in generated prefixes,
and sanitizer benchmark comparisons against their own potentially incorrect
source. The new tests reproduce six frame variants, two seeded/unseeded prefix
variants, five invalid annotation payloads and four sanitizer corruption cases
before the fixes;15 focused methods and four reporting methods pass afterward.
The review's documentation inconsistency is deferred, bringing the total to25
Minors including24 inherited. Older usage paragraphs still state the previous
read-callback restriction; the current endpoint-history section describes the
supported behavior.

Exact expansion metadata records consumed request indexes per callback node.
Frame-indexed sets remove the corresponding pending requests across queue/apply
frame changes without relaxing native unexpanded-access guards. Work and
storage scale with actual node/request memberships; requests are not copied
wholesale into every callback. Completion emits standard PDL iNote metadata
with payload "modeled callback read history unavailable <mask> <register>".
Runtime validates the canonical read-callback register, binary full-width mask,
and restores only those read/miscompare bits as unavailable. Retain these
modeled notes when reusing generated prefixes. They neither execute hardware
nor repeat callbacks. External tools see ordinary notes.

All83 final qualification gates pass afresh on the post-review implementation:
79 suites/1,268 methods per normal/static generator,15 normal and15 leak-enabled
sanitizer native suites, affected CLI/corpus,15 C++ quality checks, packaging,
allocation and reporting probes. Exact hashes cover4,054 inputs/38 executables.
The earlier composed83-gate evidence and828 measurements remain archived as
pre-review evidence; final results are full reruns. The deterministic real
work counter remains471,064 below600,000. The existing wide
sanitizer pin-memory check remains explicitly unrun; its nine functional
controls pass.

All828 final matched processes satisfy unchanged bounds:378 callback cases,
378 merge controls and72 word controls. Callback PIO rows compare direct
parent accesses with expanded current/SAN read callbacks, including equivalent
empty Apply records, logical declarations and unavailable-history notes.
Raw rows remain direct scan-only controls; ordinary serial read-callback
endpoints are covered separately. Two-scan wide raw controls verify the second
high-bit capture. Observed rows compare complete parent bytes; unobserved rows
compare parent bytes with observation notes removed. Every sanitizer replay
form uses the matching parent output; custom sizes that omit16 generate the
missing parent controls. Four guide processes agree on actual9/6,
status4/clear0 and four Apply records.

The final callback matrix peaks at0.7681s/
438308KiB; merge controls peak at
0.7685s/438164KiB; current word
controls peak at8.0754s/
302700KiB. These aggregates include sanitizer
rows. Regular bounds remain10s/512MiB and wide bounds10s/256MiB.

Automatic prerequisite, physical/timed, unexpanded callback and raw-root
callback-storage guards remain. Broader topology, clock/event, history,
transport and scale inventory stays open; item1 remains excluded. The reviewer
checked retained evidence and focused reproductions, without rerunning the
large suites or matrices; the implementer ran all final post-fix checks.

Two final style corrections brace single-statement if bodies without changing
other tokens. All20 normal/static executables remain byte-identical, preserving
their full regression evidence. Seven sanitizer executables differ after
rebuilding; all15 sanitizer native suites and affected sanitizer CLI checks run
again, along with focused normal/static/SAN tests, all15 quality checks and
source packaging. Exact proof retains4,052 unchanged inputs and31 unchanged
raw executables; final hashes cover all4,054 inputs/38 executables.

All 23 Task170 merged-result checks pass on identical 4,054 qualified inputs
and 20 copied executables. The merge is pushed to master, the owned task branch
is deleted, and all 117 stashes remain. Broader inventory work remains open.

## Task171 qualified increment

Task171 decodes bounded decimal ICL bit patterns independently of checked
integer arithmetic. Plain/based decimal values retain sizing, padding,
concatenation/inversion and significant-bit rejection, through the existing
1,048,576-bit limit. Integer expressions, indices and Constant::AsInteger
retain checked signed64-bit limits. No new dependency, public option or
arithmetic widening is introduced.

All eight hex CLI control methods pass immutable parent21a6aea. Decimal
positives fail through its64-bit literal limit; the compiled native regression
also fails for that reason before the fix. All eight repaired corpus models
independently reproduce the old error with an immutable parent inventory.
They now round-trip canonically and are added to the required registry.
The unchanged2,562 source files produce1,032 canonical models,44 explicit
AccessLink serialization limits and687 original elaboration failures across
1,763 effective modules/1,334 accepted files. The eight repaired records are
the only changes in success/stage classification. Four oversized width
cases remain explicit resource/integer failures.

All88 qualification gates pass:80 suites/1,276 methods per full normal/static
generator,15 normal and15 leak-enabled sanitizer native suites, affected
CLI/corpus, six C++ quality checks, source packaging and existing work/
allocation/reporting probes. Exact hashes cover4,058 inputs/38 executables.
The real work counter remains471,064 below600,000.
The existing wide sanitizer pin-memory case remains explicitly unrun; its
nine smaller functional controls pass.

All846 measured processes pass unchanged bounds:12 native parsing/constant
decoding processes plus378 callback,378 merge,72 word controls and six matched
sanitizer headroom processes. Each native
process checks all ten exact all-ones values at64/65/96/127/128/256/1024/4096/
16384/65536 bits, for120 checked values. Three repeats cover parent-hex/
current-hex/current-decimal/SAN-decimal modes. A current test-only harness linked
against the immutable parent expression object provides the parent hex control;
parent decimal remains unsupported, with no performance claim. An old
executable that ignores benchmark flags and exits0 is rejected in all nine
candidate rows. Process status, exact completion, fixture/binary hashes and
time/RSS are checked.

An initial sanitizer mixed-group scale gate misses its combined10s/512MiB
bound; its failed17-method suite is retained. A standalone reproduction passes
at521872KiB, and matched medians show the first candidate about3.5MiB above
parent. Allocation counts are4 in both. A uint64/from_chars shortcut reduces
allocations to2 but raises sanitizer RSS further (median523704KiB versus
518376KiB parent), so it is discarded. Final Literal preserves the original
scalar path for tokens up to18 characters, whose decimal values fit signed64;
longer tokens use bounded limbs. Scalar allocation counts are4 in both.
A pilot restores median RSS to518344KiB current versus518192KiB parent.

The six final headroom runs match complete outputs, meet the original bounds,
and have median RSS518272KiB current versus
518276KiB parent. The extra relative comparison
allows1MiB for observed RSS variance; every original10s/512MiB bound remains
strict. Full qualification reruns on the final source; earlier candidates are
historical diagnostic evidence.

Native current decimal median is0.016867s
with peak4904KiB; current hex median is
0.005561s/5048KiB
and parent hex median is0.005531s/
4912KiB. Sanitizer decimal median is
0.038125s/
14904KiB. These include fixture IO and
native parsing, rather than isolated conversion-kernel timings. All meet
10s/512MiB. The32-bit limb decoder processes nine digits per multiply/add.
Work is quadratic for very large decimals and storage is linear in significant
bits; routine near-limit inputs need separate measurement and may justify a
different algorithm.

All existing replay controls match actual parent outputs: complete bytes for
observed rows, parent bytes with observation notes removed for unobserved rows.
Raw callback-matrix rows remain direct scan-only controls. Aggregate callback,
merge and current word peaks include sanitizer rows:
0.7679s/438480KiB,
0.8175s/437968KiB and
7.9508s/302876KiB.
Regular bounds stay10s/512MiB and wide bounds10s/256MiB.
Four guide processes match exact128-bit data/miscompare masks and status3/clear0.

Inventory11/12 advances; AccessLink serialization, broader source/model
acceptance and original topology/clock/history/transport/scale work remain open.
Item1 remains excluded and25 inherited Minors remain deferred. Review and
integration are recorded after they finish.

Final independent review found zero Critical, two Important and two Minor
findings. One test-first fix rejects nested literal syntax in decimal data
at the native token API and requires the sanitizer mode in the benchmark.
Two real-harness reporting methods are maintained under expression-check.
All 88 qualification gates and 846 matrix measurements rerun on repaired
source. Two nonblocking test gaps remain deferred: an independent assertion
on a parameter-sized decimal payload, and a maintained limb-growth negative.
There are 27 deferred Minors including the 25 inherited findings.

All 27 Task171 merged-result checks pass on identical 4,058 qualified inputs
and 20 copied executables. The merge is pushed to master, the owned task branch
is deleted, and all 117 stashes remain. Broader inventory work remains open.

## Task172 qualified increment

Multiple fixed declared-width opaque leaves now share one complete static
scalar route with independent default/stable payloads and length knowledge.
Each actual instance/client owns its private interval and queue. Capture
stays unknown; public targets, frames and source/flat exports contain no private
register. Root and local histories retain their explicit-request scope.

Native and CLI tests first fail at the immutable parent800a41f's disconnected
route; the same fixture already passes with one child. The shared expansion
checks route membership, control bindings, side channels and aggregate width
before allocating private storage. Raw projections use ordered root offsets
and copy only child payloads. Scheduling failures roll back all queues;
subscriber errors retain already committed native state and every child queue.

One root -stable flag cannot describe a stable child alongside an unknown
child. Generated iNote -comment with quoted text preserves only the matching
committed child's controlling knowledge. Comment/status tags both replay,
matching repeats are idempotent until the next hardware commit/reset, and
unmatched or malformed note text stays informational under IEEE1687-2014
section7.9.21 (printed180). Such text cannot invent length knowledge: a later
scan still rejects if an active child's length is unknown. No note adds a
hardware operation or actual observation. Legacy user notes remain informational.

The independent final review finds0Critical/3Important/0newMinor. One test-first
fix pass repairs standard tagged/quoted note handling, informational-note
compatibility, duplicate-note replay and whole-root payload copies. All17CLI
methods pass, including source/flat/generated/local-reset replay, repeated
instances, mixed widths, sparse masks, inversion, independent defaults/length,
unknown histories/status, copy/rollback/subscriber semantics, reservations,
privacy, modeled siblings and namespace/split-file/generated-prefix cases.

All86 post-review gates pass:81 suites/1,293 methods per full
normal/static generator,15normal/15leak-enabled SAN native suites, affected SAN
CLI/corpus,21C++quality checks, source packaging and work/allocation/reporting
checks. Final hashes cover4,062inputs/38executables. Earlier composed evidence
is archived; the C++ executions rerun after the three semantic review fixes.
A final braces-only quality correction produces38 byte-identical executables
after rebuilding, with4,061 shared inputs unchanged and only the rendering
source's braces changed. Their completed behavioral results remain valid;
all21quality checks and the archive-native check rerun and pass.

All183 timing/RSS measurements pass:12 immutable-parent one-child source
controls and three source/flat/generated repeats per current/SAN configuration.
Current cases cover1/2/8children at8/64/256/1024bits and32children at8/64/256bits;
SAN covers2/8children at8bits and2children at256/1024bits. Complete input/compare
words, actual data/status notes,8rawscans/9CSUs, widths, hashes and original
bounds are checked. Current one-child forms match complete parent output.
The parent multiple-child RED stays unsupported; no speedup claim is made.
Peak across matrix owners is0.3672s/443820KiB.
Limits stay10s/512MiB for opaque cases; one-child wide controls retain256MiB.
Four guide processes agree on two unknown8-bit returns, parent5/19 and
status0/clear0.

Two additional native allocation probes keep the same8,200-bit root and8,192
opaque bits with8x1024 or32x256children. Before the fix, full-root-sized
allocations grow72→120; after the fix they are56 and
56, with increase0 against
the test's maximum4. Both probes check identical complete root output.
This measures whole-process allocation work, not an isolated decoder or a
historical wall-time improvement.

Qualification also repairs an inherited distribution defect: Task171's
tests/data decimal fixture was omitted. The extracted archive's new native
pattern-expression-check first fails for that missing fixture, then passes
after the dist copy rule includes tests/data. Full distribution/install/
uninstall/native-consumer verification passes.

Retained earlier evidence includes six successful functional SANsource/flat
2x1024 rows at442796–443812KiB that fail an incorrectly assigned extra256MiB
bound. The established opaque recorder requires10s/512MiB; a measured300MiB
boundary regression fixes classification for multiple-child cases and retains
the one-child wide-control bound. All183 runs rerun after that correction and
again on final reviewed C++ source. Prior package-only/recorder reuse proofs
remain historical; no old C++ execution substitutes for final qualification.

All2,562 corpus source identities and classifications remain unchanged:
1,032canonical models,44AccessLink serialization limits,687default elaboration
failures. Inventory6/8 advances without closing broader dynamic/gated/parallel,
multi-TAP/timed/physical/merge/history/transport work. Item1 remains excluded;
27 inherited Minors remain deferred. Integration is recorded after completion.

All 17 Task172 merged-result checks pass on identical 4,062 qualified inputs
and 20 copied executables. The merge is pushed to master, the owned task branch
is deleted, and all 117 stashes remain. Broader inventory work remains open.



## Task173 standard callback history notes

Empty iNote commands and malformed callback-history text now remain
informational. Runtime selects a note's text only for a one-argument legacy
note or a two-argument standard comment/status note. Unknown tags and extra
arguments cannot invalidate seeded history. Invalid masks, widths, targets
and non-callback names are ignored under IEEE1687-2014 section7.9.21,
printed180; no note text raises the former history-annotation error.

New callback-history metadata uses quoted iNote -comment text. Both standard
tags and existing legacy generated prefixes restore exactly the requested
unavailable bits. Matching repeats are idempotent. Ordinary endpoint actual
data, miscompares/status and unaffected callback bits remain intact. Notes
cannot provide actual callback data. Existing local-reset and merge replay
continue through the same Runtime and renderer.

The actual parent reproducer aborts an empty note with a vector range error.
Test-first regressions also expose malformed-note aborts, extra-argument
history invalidation, standard tagged prefixes inventing seeded read data,
and untagged generated metadata. All20 focused methods now pass in normal,
static and leak-enabled sanitizer builds. Their literal partial-read example
has actual q=9, one compared low-bit mismatch, unaffected upper read bits01
and miscompare bits10, with requested lower callback histories unavailable.

The final independent review finds0Critical/1Important/0Minor. Its merge-order
finding is fixed test-first: IEEE7.9.18(b), printed177, requires direct merge
notes before call bodies. When history-note ordering may affect a merge,
Runtime saves resolved calls and evaluated arguments until merge-end, then
runs bodies in encounter order. Complete literal merges with no valid history
metadata retain immediate calls; ordinary/malformed literal notes preserve
that behavior. The same validator serves restoration and this analysis.
In-call getters and history seeds now agree with generated prefixes for legacy and
both standard tags, split sources and modeled/unobserved modes. Existing
once-only arguments and callback partial-commit/error recovery tests pass.
The generator's existing notes-first ordering and scheduling are preserved.
One fix wave is used, with no rereview; all52gates rerun after that change.

All52 qualification gates pass on4,062input/38product hashes:81suites/
1,298methods in each full normal/static generator regression,15normal and
15SAN native suites, affected SAN callback/history/opaque checks, three C++
quality checks, corpus checks, four reporting methods per variant and the
complete source distribution/install/uninstall/archive-native check.

The maintained callback benchmark passes378 timing/RSS processes:16/64/128
calls at4bits and two calls at512/1024bits for PIO/raw routes, with three
source/flat/generated repeats of parent serial, current serial/merged/
unobserved modes. SAN checks16calls/4bits in both route kinds and all forms.
Direct parent controls carry the same standard comment text. Every full
output, actual observation list and two-applies-per-call count is checked
under the existing10s and512MiB/256MiB bounds. Peak across all owners is
0.8170s/438724KiB. No speedup is claimed.

All2,562 corpus identities and classifications remain1,032canonical,
44unsupported AccessLink cases and687default elaboration failures. Broader
inventory2–8/10–12 stays open, item1 stays excluded, and inherited27Minors
remain deferred. No review blocker remains; integration is recorded below.

All10 Task173 merged-result checks pass against identical4,062qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.


## Task174 opaque child histories across generated prefixes

Explicit fixed opaque-child scans now retain their local read and miscompare
histories when the generated root-scan prefix is continued. Generated quoted
comments identify the root, requested child and exact comparison mask. The
native scheduler validates that identity against its committed raw-CSU
snapshot. A provider supplies unknown actual bits, unknown miscompares for
cared bits and zero miscompares for don't-care bits. Comments supply no actual
data, add no hardware transaction and never recount global failures.

Runtime retains pending intent separately from actual history. Malformed,
unmatched, unanchored and reset-invalidated notes cannot overwrite prior
observations. A completed raw CSU can support a supplied matching interval
identity; ordinary frames cannot. Automatically emitted comments name only
explicitly requested children, so root scans alone create no child histories.
Both standard tags and matching duplicates preserve hardware/status behavior.
Histories persist through later root scans and resets. No provider still means
actual hardware observations are unavailable.

Real parent failures precede implementation: four missing-history/annotation
failures, then two ordinary-frame anchoring failures and a third completed-CSU
scope failure. All25 focused methods pass in normal/static/SAN, including
one/two children, sparse masks, old-history preservation, namespaced split
inputs and local resets. Native tests cover copy/reset, rejected-scan rollback
and subscriber exceptions after commit. The existing20 callback-history
methods and five multiple-child reporting methods also pass.

All65 qualification gates pass on4,062input/38product hashes:81suites/
1,306methods in each normal/static generator regression,30native suites,
21C++quality checks, affected SAN CLI, corpus and source packaging checks.
All2,562 corpus identities retain1,032canonical,44unsupported AccessLink and
687default elaboration-failure classifications.

All696 timing/RSS processes pass unchanged bounds:378callback,216multiple-child
and102single-child rows. The multiple-child grid covers1/2/8/32children at
8/64/256bits and1/2/8children at1,024bits. All57generated-form processes rerun
live getters for every named child and root/status observations, preserving
whole-output equality, exact raw words and CSU counts. Parent native-source
controls carry matching informational comments; this is no claim of old-parent
prefix support or speedup. Peak across all owners is0.8678s/
446284KiB. Two projection-allocation probes retain counts
[56, 56] at an8,200bit physical root; four guide processes agree.

The pre-existing logical-root scope discrepancy remains the next separate
item6 increment: child-only source has no root-interface history, while its
lowered physical-root prefix exposes one. Both the immutable parent and this
candidate reproduce it (root-scope-followup.json). This task restores child
histories; it does not close root-history parity or broader inventory2–8/10–12.
Coverage1 remains excluded and27inherited Minors remain deferred. Final review
and integration are recorded below.

Task174 independent review:0Critical/1Important/2Minor. The Important finding
requires documenting an inherited status-clear limitation before integration:
when a prefix successfully evaluates iGetStatus -clear, generated PDL retains
the returned value but omits the clear. A five-failure root comparison followed
by a clear and a don't-care child scan therefore leaves appended status0 in
source execution but5 after generated-prefix replay. Clearing for the first
time in the appended suffix correctly returns5 then0 on both forms. Parent
and candidate reproduce the prefix discrepancy; it remains a separate item6
behavioral fix. Evidence is retained in the Task174 independent-review/
nonzero-clear-prefix directory. This documentation requirement is resolved;
no product code changed after the65-gate qualification and no rereview ran.

The root-scope follow-up also covers preservation of an earlier root history:
a child-only scan retains old logical-root miscompares in source execution,
while physical-root replay replaces them with zeros. Parent and candidate
both reproduce it (independent-review/older-root). Neither root-history case
is closed by Task174.

Two Minor findings remain deferred: a stale note after an ordinary frame can
change the unobserved getter's rejecting diagnostic, and oversized rejected
annotations make transient parser copies proportional to their input. Actual
modeled data validation and the accepted1Mbit limit hold. Together with the
inherited27, there are29deferred Minors. Real-device transport, broader modes
and scales beyond the recorded matrices remain unqualified.

All10 Task174 merged-result checks pass against identical4,062qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.


## Task175 logical root histories after child lowering

Child-only scalar raw scans no longer create a logical root-interface history
through generated-prefix replay. Earlier root read data and miscompare masks
also remain unchanged, matching source execution. This covers modeled and
fixed opaque children. Explicit root scans retain their ordinary histories.

Native lowering marks the physical-only root operation. A quoted pre-scan
comment contains the exact canonical command, including input, comparison and
stable option. Runtime binds adjacent matching comment/status notes to the
root scan; malformed, mismatched or stale notes remain informational. Replay
regenerates one canonical comment even for matching duplicates. The provider
still samples and counts every physical comparison, omitting only publication
of the physical root's logical history. No data snapshot, extra CSU or failure
recount is introduced. Existing opaque-child identity comments still restore
their explicitly requested unknown histories.

Immutable-parent regressions reproduce three opaque and two modeled failures
for absent and earlier root histories. All32opaque focused methods and19modeled
raw methods pass, covering suffix status/clear, reset persistence, exact typed
metadata, stale notes and provider-unavailable behavior. Six reporter methods
retain strict hardware counts and matching hand-derived parent comments.

All65qualification gates pass on4,062input/38product hashes:81suites/
1,314methods per full normal/static generator,30native suites,24C++quality
checks, affected SAN CLI, corpus and source packaging. All696matched timing/
RSS processes pass unchanged bounds, including57multiple-child generated
processes with live getters. Peak across owners is1.1189s/
444584KiB. The two8,200bit-root allocation probes retain counts
[56, 56]; four guide processes agree. No speedup is claimed.
All65gates rerun fresh after the independent review fixes; both81-suite
generator variants execute in full with no suite reuse. Earlier passing runs,
assertion failures and parent-fixture correction evidence remain separate.
Corpus identities/classifications remain1,032canonical,44unsupported
AccessLink and687default elaboration failures across2,562identities.

The inherited loss of an evaluated in-prefix iGetStatus -clear remains the
next separate inventory6 fix. This increment closes logical root-history
absence/preservation on these routes, not general callback/local/transport
history parity or broader topology/timing acceptance. Original2–8/10–12remain
open,1excluded and29Minors deferred. Final review/integration follow below.

The independent review finds0Critical/3Important/0Minor. All three Important
findings are fixed in one test-first pass. Truncated or noncanonical scope
annotations cannot hide source histories. Unconsumed reserved comment/status
notes receive one informational prefix in output, preserving their original
tag and visible text while preventing normalization, ownership elision or
queue replacement from activating them on replay. Repeated generation stays
byte-stable. Native returned scope now comes from the winning root request,
matching the committed subscriber. CLI tests reproduce nine failures before
the fixes and pass all32methods afterward; the native overwrite test changes
from one failure to zero. All65gates pass fresh after the code changes, with
both81x1,314generator variants,30native suites,24quality checks and696measured
processes. No rereview runs; the29inherited Minors remain deferred.

All10 Task175 merged-result checks pass against identical4,062qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.


## Task176 evaluated status clears across generated prefixes

Successful iGetStatus -clear calls now retain their position in generated
prefixes. The original query still returns its pre-clear count; appended
queries see zero and later comparisons accumulate from that boundary. Read
data and miscompare histories stay intact. This closes the inherited five-
failure clear discrepancy recorded by Task174 and retained under Task175.

Runtime records an ordered internal clear event with invocation/callback
context. Generated level0 PDL represents it as a quoted standard comment with
the observed canonical decimal count. Replay validates that count against
available actual status before accepting the clear. Unknown, unavailable,
mismatched or malformed annotations stay informational and render inert, so
they cannot invent a clear or become active after regeneration. Provably zero
clears work without a provider. No hardware operation, extra CSU or failure
recount is added. Called merge streams retain clear barriers; direct level1
merge operations keep their existing rejection. The small shared parser is
inline in its header, preserving Runtime's independence from the model backend.

Three genuine immutable-parent CLI failures precede implementation: PIO,
scalar raw and opaque-child prefixes retain old counts and add later failures
to them. The native provider initially rejects the missing event. All13focused
methods now pass in normal/static/SAN, covering old histories, repeated zero
clears, actual callbacks, merged calls, queued/canceled reads, reset persistence,
both tags, malformed counts, unavailable providers, namespaces, local resets
and bound TAP IR observations. Seven reporter methods cover recorded/live
clear replacement, including nonzero counts, and exact native parent controls.

All68qualification gates pass on4,063input/38product hashes:82suites/
1,327methods per full normal/static generator,30native suites,27C++quality
checks, affected SAN CLI, corpus and complete source packaging. All696matched
timing/RSS processes pass unchanged bounds, including57multiple-child generated
processes with live getters. Their recorded clear comments are replaced by
live clear queries once, preserving full outputs, actual counts, raw words
and CSU counts. Parent fixtures inject only the new clear comments, because
the immediate parent already emits root-scope and child-identity annotations.
Peak across owners is0.8193s/445152KiB. The two
8,200bit-root allocation probes retain counts[56, 56]; four
guide processes agree. No speedup is claimed. All2,562corpus identities retain
1,032canonical,44unsupported AccessLink and687default elaboration failures.

These annotations restore this tool's continuation state; other PDL consumers
see standard informational comments. Real-device transport, modeled child-
local history restoration and broader topology/timing work remain open in
original2–8/10–12. Coverage1stays excluded and29Minors remain deferred. Final review and integration are recorded below.

One independent final review found two Important issues. Both are fixed in
one test-first pass: rejected clear annotations no longer mark a merge as
observed or consume its history deltas; zero clears at the outer merge edges,
including adjacent clear-only calls, preserve same-side batching and captures.
Interior clears retain their ordering barriers. The13-method focused suite
passes in all three builds, with27changed-C++quality checks and all68fresh
gates. No qualification gate or generator suite is reused from an earlier run.
Status preview shares the existing lazy model and retains unpublished deltas
until an ordinary observation. Custom provider integrations without the optional
preview callback accept only already provable zero annotations; ordinary getter
behavior is unchanged. The29inherited Minor findings remain deferred.

All10 Task176 merged-result checks pass against identical4,063qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.


## Task177 static modeled-child raw histories across prefixes

Generated prefixes now preserve explicitly requested child-local read data and
miscompares on static fully modeled scalar routes. A qualified eight-bit child
returns165,mask165,status4 in source and in original/flat/generated continuations.
Disjoint instances retain their own local output parity. Root omission metadata
still preserves absent or older root history; child projections add no CSU and
do not count the root comparison twice.

Post-CSU standard comments carry root/child identity and expected-mask intent,
never an observed return value. The scheduler reuses cached raw-route intervals
and inversion parity. A neutral preview validates adjacent metadata against a
successful canonical root scan; the provider projects actual returned bits and
retains unpublished deltas until ordinary getters. Rejected notes stay inert
without changing merge observation, old histories or hardware scheduling.
Only one most-recent actual root word is retained, with no per-child snapshot
or repeated full-root normalization. Custom providers need the optional history
validator to restore these child intents; no provider invents observations.

Three initial parent methods produce four genuine missing-child-history
failures. All16focused methods pass in normal/static/SAN, including overwritten
requests, partial care, unknown bits/status, reset/cancel, old root/child history,
typed duplicates, absent provider, merge calls and namespaced local-reset source.
Four new reporter methods reject fake zero-exit generators, missing sanitizer
and corrupted observation lists. The existing seven opaque reporter methods
retain exact controls after removing clear-note injection already native in
Task176. Parent fixtures inject only the new modeled-child identity comments.

All73qualification gates pass on4,066input/38product hashes:83suites/1,343methods
in each generator,30native normal/SAN suites,30changed-C++quality checks,
affected sanitizer CLI, unchanged corpus and source packaging. All912matched
measurement processes pass existing bounds:the prior696plus216modeled-child
runs. The new matrix includes1/2/8/32children at8/64/256bits and1/2/8children
at1024bits;57generated processes issue live child data/miscompare getters.
All raw words, comparisons, counts and complete outputs match native parent
controls. Existing57opaque generated processes remain qualified too.

Static scalar modeled child restoration is complete for these measured cases.
Dynamic/gated/parallel/TAP/timed routes and real transport remain in original
items2–8/10–12. Other PDL consumers see informational comments. Coverage1stays
excluded, and29inherited Minors remain deferred. Final review and integration are recorded below.

Measured peak across912processes:1.0183s/444704KiB; no speedup claim.


One fresh independent final review found0Critical,3Important and1Minor.
All three Important findings are fixed in one test-first pass:the local-reset
verification Runtime receives its own normal/status/history callbacks; scalar
metadata cannot bind a noncanonical -chain default source spelling; an off-route
child annotation follows the existing route diagnostic and remains informational.
The16focused methods pass in all three builds, and all73final gates are fresh:
83x1,343methods per generator,30native/30quality checks and912measurements.
No gate or generator suite is reused from a prior attempt, and no second review
is substituted for the verified fixes.

One new Minor remains deferred:typed C++ function pointers to the earlier
three-argument MakeModeledReadback overload require adaptation because its new
declaration has four parameters. Ordinary three-argument calls still compile.
The29inherited Minors retain their prior dispositions; total30deferred Minors.
Broader topology, timing and real-device work remains in the original inventory.

All13 Task177 merged-result checks pass against identical4,066qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Task178 dynamic modeled-child raw histories across prefixes

This increment restores already supported dynamic scalar child histories across
generated prefixes. The old route supplies width, offset and inversion even
after a child closes or changes its selection. In the nested example, the
child keeps data/mask0b101001011 and status6 after its current width falls from
nine bits to one. Dynamic intent comments carry expected masks and identities,
with no observed values, extra CSU or repeated comparison accounting.

One immutable pre-CSU route is committed after successful execution and shared
across scheduler copies. Child projection caches remain local. Existing
canonical root provenance, neutral preview and actual-root observations supply
the histories. Static and dynamic note families stay distinct; malformed,
off-route and noncanonical notes retain their informational behavior.

Initial parent failures and current focused results are retained under
build/dynamic-child-prefix-20261125. Final qualification and review follow below.
The30 inherited deferred Minors retain their existing dispositions. Original
items2–8/10–12 remain broader than this increment; coverage1 remains excluded.

All78qualification gates pass on4,069input/38product hashes. Each normal/static
generator passes84suites/1,357methods. All30native normal/SAN suites,
21changed-C++quality checks,14dynamic-focused methods per build, existing
16static-child/13status-clear/32opaque/20callback-focused methods, affected
sanitizer CLI, unchanged corpus and source packaging pass. All gates are fresh.

All1,128matched measurements pass existing10s/512MiB bounds, with single-wide
controls256MiB:378callback,102single-opaque,216multiple-opaque,216static-child
and216dynamic-child processes. The dynamic matrix covers1/2/8/32children at
8/64/256bits and1/2/8children at1024bits, each closing and reopening routes.
It checks actual old words/masks, changed root widths, ordered comparisons,
failure counts and complete parent/current outputs. There are171live generated
history processes across the three child-prefix matrices. Two allocation probes
and four guide processes pass. Measured maximum across all1,128processes is
2.3113s/445204KiB; no speedup or unmeasured-scale claim.

Parent static controls now use their native notes. Only the new dynamic intent
comments are injected in dynamic parent controls; no hardware operation,
observed value or failure count is injected. Independent artifact checks
validate complete matrices, identities, values, shapes and hashes.

Corpus classifications remain1,032canonical/44explicit unsupported/687default
elaboration failures across2,562source identities. This increment restores
supported dynamic scalar histories, not general topology/timing or transport.

One fresh independent final review found0Critical,1Important and1Minor.
One test-first repair fixes the Important native API finding:two identical
successive root scans can execute with different output polarity. Returned
and actual-observed dynamic scan operations now carry a non-owning execution
identity. The scheduler rejects stale results, while copies retain their own
committed route. No old full-route snapshot is retained by a saved operation.
The native regression fails on the pre-repair executable and passes after the
fix. All78gates are fresh after repair, including84x1,357methods per generator,
30native suites,21C++quality checks and all1,128measurements. No rereview.

One new Minor is deferred:dynamic benchmark --help inherits the static runner
description. It does not change the measured workload or checks. The30inherited
Minors keep their dispositions; total31deferred Minors, including the previously
recorded typed-factory-pointer compatibility limitation. Broader topology,
timing, physical transport and excluded coverage1 retain their existing scope.

All16 Task178 merged-result checks pass against identical4,069qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Task179 dynamic scalar routes with fixed opaque leaves

This increment uses the existing private opaque-storage model on explicitly
opened scalar binary bypass routes. Structural validation walks both mux arms,
checks cycles and complete root-input termination, and follows private data
consumers through mux arms. Execution projects and completes only the private
storage on the actual pre-CSU route. Inactive queue knowledge is preserved;
successful closure uses the old active width, offset and parity.

Opaque read data stays unknown. Cared unknown bits produce unknown mask/status;
uncared mask bits are zero. Root-only scans do not invent child histories.
Existing no-bypass conditional-chain and general opaque-merge restrictions stay
in force. The previously deferred opaque-note diagnostic remains unchanged.

Evidence is under build/dynamic-opaque-routes-20261125. Qualification and review
follow below. Original items2–8/10–12 remain broader than this increment;
coverage1 is excluded and31inherited Minors retain their dispositions.

All83qualification gates pass on4,072input/38product hashes. Both normal/static
generators pass85suites/1,379methods. All30native normal/SAN suites,
15changed-C++quality checks,22dynamic-opaque methods per build, existing
focused history suites, affected sanitizer CLI and source packaging pass.
The corpus retains1,032canonical/44explicit unsupported/687default elaboration
failures across2,562source identities. Final input and product hashes agree.

All1,344matched measurements pass10s/512MiB bounds, with single-wide controls
256MiB:the five prior matrices1,128processes plus216dynamic-opaque processes.
The new workload covers1/2/8/32leaves at8/64/256bits and1/2/8leaves at1024bits,
with three repetitions and sanitizer samples. Every run checks13physical scans,
alternating route widths, complete unknown child words, masks, known root words
and status. There are228live generated-history processes across four child
matrices. Two allocation probes and eight guide processes pass. The measured
maximum across1,344processes is0.8180s/446892KiB.
No speedup or unmeasured-scale claim is made.

The new parent control is a fully modeled unknown-capture twin. Opaque dynamic
source was unsupported in that executable. Physical operations and observations
agree after normalizing only the independently checked child-intent family;
this is not a byte-identical unsupported-parent source claim. No observed data,
hardware operation or failure count is injected. Existing modeled dynamic
controls now use their native notes, with obsolete manual injection removed.

An initial measurement attempt correctly failed all216rows because the shared
validator expected zero child SO expectation words in history annotations.
This workload's child SO expectations contain uncared X; returned miscompare
masks are zero because those unknown child bits are uncared. The runner now
checks the fixture's expected SO word in each annotation; no observed output or
bound was relaxed. The failed rows remain recorded, and final gates were run
fresh after the correction.

Final independent review found0Critical/3Important/1Minor. All three Important
findings are fixed in one test-first repair wave: ordinary parent access leaves
inactive opaque queues untouched; modeled siblings retain actual histories in
mixed networks; eligibility proves a genuine bypass using canonical selectors.
The last proof tracks necessary selector conditions in64-bit batches, rejecting
contradictory choices at shared gates. Its65-selector boundary is tested; more
complex valid correlations may be conservatively rejected. No rereview ran.
The final83fresh gates include22focused methods per build and15C++quality checks.
There are0unresolved Critical/Important findings and32deferred Minors. The new
Minor concerns narrative wording: expected SO care words contain uncared X,
whereas returned miscompare masks are zero. Tests and worked examples distinguish
these correctly; that wording correction and31inherited Minors remain deferred.

All19 Task179 merged-result checks pass against identical4,072qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Task180 automatic parent-only opaque preparation

The next item8 increment allows a closed fixed opaque child to use the native
planner's real modeled parent-opening CSUs, followed by its requested raw CSU.
Projection/completion occurs on the prepared route, with transaction rollback
and actual unknown returns. Preparation crossing opaque storage remains a later
case. Qualification and independent review are in progress; this paragraph does
not close the broader inventory or change excluded coverage1/32deferred Minors.

Task180 qualification passes all88fresh gates on4,075input/38product hashes.
Normal and static generators each pass86suites/1,391methods. All30native suites,
6changed-C++quality checks,12new focused methods per build, existing focused
suites, affected sanitizer CLI and source packaging pass. The corpus retains
1,032canonical/44explicit unsupported/687default elaboration failures across
2,562source identities, with unchanged input identities and result classes.

All1,560measurements pass10s/512MiB bounds, with256MiB single-wide controls.
The new216run matrix covers1/2/8/32leaves at8/64/256bits and1/2/8leaves at1024bits,
three repetitions and sanitizer samples. It verifies four actual parent-only
openings, eight raw scans,13CSUs, all physical words, unknown child returns,
zero miscompare masks and status clears. Every preparation control is checked
independently. All five child matrices include285live generated-history runs.
Two allocation probes and12guide processes pass. The measured maximum across
1,560runs is0.8188s/469692KiB; no unmeasured-scale or
speedup claim is made.

The frozen parent control for automatic opaque preparation is an actual modeled
unknown-capture twin. Opaque automatic preparation fails in that parent. Exact
physical operations and observations agree after normalizing only validated
child-intent families; no returned data, counts or hardware operation is injected.
The new guide confirms two real openings and three raw CSUs while preserving
the last explicitly requested root history. Independent review follows.

Final independent review found0Critical/1Important/1Minor. The Important public
C++ reservation-validation regression is fixed in one test-first wave: validate
reserved IDs against the public netlist before trial planning, while projecting
opaque requests only after preparation. Native tests pin private and out-of-
range IDs, the established runtime_error boundary, unchanged state/caller
outputs and no delivered observation. All88qualification gates pass freshly
after this repair. No rereview ran;0Critical/Important findings remain unresolved.

The new Minor is a test gap: the inverted-route case uses all-X expected SO and
does not independently detect lost polarity. The reviewer verified cared
comparison mapping directly and found the implementation correct. Defer this
test improvement with32inherited Minors, for33total. Active bound-reset execution,
opaque-containing preparation and broader hardware/clock/transport/vendor work
retain their original requirements; this increment does not close those items.

All22 Task180 merged-result checks pass against identical4,075qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Task181 opaque-aware preparation

Automatic opening may traverse active fixed opaque leaves using their existing
reset-default or stable-load queue knowledge before each native CSU. Nonstable
unknown lengths still reject. The native planner retains queues in preparation
trials while ordinary solver trials retain their existing native engine. Actual
private preparation input, unknown observations, histories, reservations and
rollback are tested; manual native parent controls avoid invented equivalence.
Qualification/review are in progress. General merges, independent clocks/TAPs,
parallel/timed/transport and broader model/vendor acceptance remain original
work; excluded coverage1 and33deferred Minors remain unchanged.

Task181 qualification passes all93fresh gates on4,078input/38product hashes.
Normal and static generators each pass87suites/1,403methods. All30native suites,
6changed-C++quality checks,12new focused methods per build, existing focused
suites, affected sanitizer CLI and source packaging pass. The corpus retains
1,032canonical/44explicit unsupported/687default elaboration failures across
2,562source identities, with unchanged inputs and result classes.

All1,728measurements pass10s/512MiB bounds, retaining256MiB single-wide controls.
The new168run crossing matrix covers2/8/32leaves at8/64/256bits and2/8leaves at
1024bits, three repetitions and sanitizer samples. Each run checks13raw scans,
17CSUs including four real openings, every stable flag, complete SI/SO words,
public preparation writes, actual unknown histories, masks and status clears.
The same opaque model and frozen parent's explicit ordinary openings give
byte-identical native output; no operation or observation is injected or
normalized away. Native tests separately inspect actual implicit serial input
for reset-default and prior stable loads, copies, rollback and later completion.

All six child matrices include330live generated-history runs. Two allocation
probes and16guide processes pass. The measured maximum across1,728runs is
0.8180s/469868KiB. No speedup or unmeasured-scale claim
is made. A nonstable prior opaque scan still leaves length unknown and rejects
implicit completion; default declarations do not waive that contract.
Independent review follows; broader original inventory remains open.

The fresh independent review recommends merge with0Critical/0Important/1Minor.
It rechecked all4,078input/38product hashes and93gate exits, and independently
verified all168crossing outputs, actual opening writes, stable flags, complete
SI/SO words, histories, masks, status clears and45live continuations. Separate
asymmetric native probes at13/64/256/1024bits pass private-prefix/final-word,
rollback/copy and later-completion checks. A nested newly active opaque leaf
also matches the frozen manual parent; invalidating that leaf's length rejects
later completion without changing the existing output.

One Minor remains deferred: the committed native payloads are palindromic and
cannot detect reversal within each opaque word. The independent asymmetric
probes found no production error. Retain this test gap with33inherited Minors,
34total. There are0unresolved Critical/Important findings; no blocker repair or
rereview is required. Hardware equivalence, unmeasured performance, arbitrary
opaque merges/black boxes, independent clocks/TAPs, parallel/timed/transport,
wider source/vendor acceptance and excluded coverage1 retain prior boundaries.

All25 Task181 merged-result checks pass against identical4,078qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Serial opaque-child merge calls (Task182)

Native networks with fixed opaque children now accept iMerge call groups. Calls
execute serially through the existing merge traversal and native scan engine.
This includes supported parent-register operations, nested groups, automatic
opening and call-local reservations. Actual opaque captures remain unknown;
expected SO determines care, while status clearing retains its existing order.
An empty merge adds no CSU. No batching or optimality claim is made.

Standalone opaque roots, physical mode and unsupported clock/event operations
retain their existing boundaries. Broader independent TAP, parallel, timed,
transport and arbitrary black-box work remains open, along with excluded item1
and the 34 inherited deferred Minors. Final qualification and review results follow.

Task182 passes all 99 fresh post-repair gates on 4,081 input and 38 product
hashes. Normal and static generators each pass 88 suites and 1,418 methods;
all 30 native suites, twelve changed-C++ quality checks, affected sanitizer CLI,
corpus and source packaging pass. Corpus inputs and result classes remain
1,032 canonical, 44 explicitly unsupported and 687 default elaboration failures
across 2,562 source identities.

All 1,944 measurements meet their 10-second and 512-MiB limits, retaining the
256-MiB single-wide bounds. The new 216-run serial-merge matrix covers 1/2/8/32
leaves at 8/64/256 bits and 1/2/8 leaves at 1,024 bits, with three repetitions,
source/flat/generated forms and sanitizer samples. Every physical word, flag,
intent marker, actual unknown return, mask, old root history and status clear
is checked. The frozen parent's sequential calls and current merge calls use
the same opaque model and produce byte-identical output without normalization.

All seven child matrices include 387 live generated-history runs. Two allocation
probes and 20 guide processes pass. The maximum across all measurements is
1.4792 seconds and 470392 KiB. No batching, speedup or unmeasured-scale claim
is made. The broader original inventory, excluded item1 and 34 inherited
deferred Minors retain their scope.

The independent review found 0 Critical, 1 Important and 0 new Minor issues.
The Important ordering issue is repaired in one test-first pass: direct opaque
stable-state and canonical root-history-omission notes use the existing deferred
merge traversal. The model now restores stable queue knowledge before call
hardware and retains the latest actual root capture after an intervening write.
Malformed or informational notes retain ordinary call-produced argument values;
legacy untagged callback history notes keep their existing ordering guard.

Both metadata tags are covered. The original two ordering cases failed in four
subcases before repair, and informational-note regressions separately failed
before their eligibility checks were narrowed. All fifteen focused CLI methods,
twenty retained callback-history methods and all 99 qualification gates pass on
the final source and products. No second review ran. There are no unresolved
Critical or Important findings and no new deferred Minor; the inherited total
remains 34. Software-model evidence, measured-scale limits and existing per-file
publication behavior retain their prior scope.

All28 Task182 merged-result checks pass against identical4,081qualified inputs
and20copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Standalone opaque-root serial merges (Task183)

Standalone scalar and disjoint named opaque roots now accept serial iMerge
calls through the existing queue and merge traversal. Implicit default or stable
fills still execute as real scans, but do not invent or overwrite explicit
chain histories when generated PDL is replayed. Existing canonical omission
notes carry that scope; no physical scan or comparison is removed.

Only actual opaque captures are reported, so returned data stays unknown.
A chain retains its prior cared mask through implicit fills and reset while
another chain changes its explicit width. Unknown accumulated status also
stays unknown across reset. Physical/event and
unsupported topology boundaries retain their existing checks. The post-repair qualification
and review result are recorded below; the broader inventory and excluded item1
stay open, with36deferred Minors.

Task183 passes all 108 qualification gates on 4,084 input and 42 product hashes.
Normal and static generators each pass 89 suites and 1,435 methods. All thirty
native suites, two additional static native suites, fifteen C++ quality checks,
normal/sanitizer seventeen-method trace suites, affected sanitizer CLI, corpus
and packaging pass. Corpus inputs and classes retain 1,032 canonical, 44 explicit
unsupported and 687 default elaboration failures across 2,562 source identities.

All 2,226 measurements meet their 10-second/512-MiB bounds, retaining 256-MiB
single-wide controls. The new 282-run matrix covers scalar widths 8/64/256/1024
and named 1/2/8/32-chain widths 8/64/256, plus 1/2/8 chains at 1,024 bits,
three repetitions and sanitizer samples. The frozen parent's real sequential
calls and current merges request all lanes explicitly. Every word, frame, flag,
actual unknown return, mask, status clear and output byte agrees without data
normalization. Separate native/functional cases pin implicit history scope and
old cared masks; the measured all-explicit control does not stand in for them.

All eight child/root matrices include 462 live generated-history runs. Two
allocation probes and 24 guide processes pass. The measured maximum is
1.5422 seconds and 470408 KiB. No batching, speedup or
unmeasured-scale claim is made. Independent review found0Critical/1Important/2newMinor; the Important metadata compatibility regression is repaired in one test-first pass. No rereview is requested. The broader original
inventory, excluded item1 and 36 deferred Minors retain their scope.

The Important review finding was named omission recognition activating on
register-backed roots. Cached existing opaque-model eligibility now limits the
new named behavior, preserving scalar handling and legacy informational notes.
Both call-produced argument and explicit-capture reproductions fail first for
comment/status tags, then pass all 17 root methods across original, flattened
and generated continuations. All 108 final gates ran fresh after the repair.

Two new Minors are deferred: one direct-note fixture uses decimal SI and cannot
distinguish the wrong ordering; provider errors retain the failed Apply location
but omit its nested call stack at later getters. The total is 36 deferred
Minors. No second review or coverage1 execution is claimed.

All34 Task183 merged-result checks pass against identical4,084qualified inputs
and23copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Modeled named-chain generated history scope (Task184)

Generated PDL now preserves explicit-only histories for already-supported
disjoint register-backed root chains. Implicit lane scans still shift their
complete native words and execute comparisons. They neither create a history
for a never-requested lane nor replace a prior actual capture or cared mask.
The source and its flattened/generated continuations retain the same results.

Canonical generated notes use the distinct prefix `modeled named raw history
omitted `. Existing named `modeled raw history omitted ` notes on modeled roots
stay informational, preserving call-produced Tcl arguments and explicit raw
histories. Scalar and opaque metadata retain their existing scope. New metadata
is consumed only beside an exactly matching canonical scan on a qualified fixed
root route, including its actual chain width. Route normalization is cached.

Existing reset, queue replacement/cancellation, reservations, topology, mode,
payload and publication validation still apply. Post-repair qualification and the independent
review result are recorded below. The broader inventory, excluded item1 and36Minors stay open.

Task184 passes113fresh qualification gates on4,087input and42product hashes.
Normal/static generators each pass90suites/1,449methods;30native normal/SAN,
two additional static native suites,21C++quality checks, normal/SAN17-method
trace suites, affected SAN CLI, corpus and source packaging pass. Corpus retains
1,032canonical/44explicit unsupported/687default elaboration failures and
2,562source identities from the qualified frozen parent audit.

All2,442measurements meet10s/512MiB and256MiB single-wide controls. The new216-run
matrix covers1/2/8/32named chains at8/64/256bits,1/2/8at1024bits, three repeats
and sanitizer samples. Each of four CSUs explicitly requests one lane and
physically fills the others. Actual capture/mask history, absent lanes, nonzero
comparisons and once-only clears are checked after each CSU, not only at the end.
All57new live generated continuations use real getters and absent-history checks.

Frozen-parent source and candidate source/flat/generated hardware and observation
bytes agree after removing only exact validated new omission annotations.
Every annotation is checked against the actual physical implicit scan; SI/SO,
flags, frame positions and observation values are never normalized. Candidate
forms are byte-identical. Reporter RED→GREEN checks reject empty zero-exit
products, forged scope/masks/clear counts and notes moved between frames.

All nine child/root matrices include519live generated runs. Two allocation
probes and28guide processes pass. Measured maximum 1.5284s and
470272KiB. Extra native metadata normalization is cached and measured;
no batching optimum, speedup or unmeasured-scale claim is made. Review found0Critical/1Important/0newMinor; the Important benchmark comparison
finding is repaired in one test-first pass. No rereview is requested; excluded1,36inherited deferred Minors and broader work stay open.

The benchmark now validates each omission annotation against its immediately
following physical scan line before removing only that original annotation's
bytes. Parent/candidate and candidate replay forms are compared as raw bytes;
final-LF and line-ending differences remain visible. Two reproductions fail
first, then all7reporter methods pass. All113final qualification checks ran
fresh after this repair; production C++ and42built products are unchanged.

The reviewer also verified all216pre-repair measured outputs as raw bytes and
all4,860actual annotations adjacent. No production replay failure was found.
The review leaves36inherited deferred Minors, excluded1 and broader inventory
open. The previously advertised read-only artifact checker now validates its
existing gate receipt by equality rather than rewriting it.

All37 Task184 merged-result checks pass against identical4,087qualified inputs
and23copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Task185 automatic primary callback observations

Original items4/6 gain actual primary observations after automatic write
callbacks in primary-only DataRegister networks. Planning retains callback
intent; actual execution masks callback storage and runs exact native input
frames. DataRegister goal markers never become actual input events or data.
Selected logical reads are checked against actual route guards; preservation
uses actual state. Read-only frames do not generate input events. Failed replay
rolls back before publishing; subscriber failures retain completed state.

The runnable [guide](pattern-generation.md#automatic-primary-callback-observations-task185)
shows known endpoint13, unknown downstream storage and three known endpoint
mismatches cleared exactly once. Original/flat/generated/local-reset tests cover
callback-local old/reset data, sparse/inverted reads, namespaces, once-only
arguments, cancellation/repetition, cyclic retry, serial merges, actual unknown
selectors, reserved storage and sentinel outputs. Two former blanket rejection
fixtures now verify successful bounded support; other unsupported modes retain
their guards. The new maintained benchmark compares actual hardware bytes to
default parent generation, independently validating candidate actual histories.

Broader scan/TAP/clock/physical/timed callback histories, live transport,
excluded1,36inherited deferred Minors and other inventory requirements remain
open. Qualification and review results will be recorded after their gates pass.

Scale scope correction from actual probes: qualify1/2/8lanes at8/32bits,
1/2at64bits and1at256bits. Initial32-lane and two1,024-bit independent
callback controls reach pre-existing solver/time limits; shared-source
alternatives do too. Those retained exploratory failures do not establish
larger support. Larger planner scaling remains item10; no limits are raised.

The new matrix records `ASAN_OPTIONS=detect_leaks=1:quarantine_size_mb=128`.
Normal exploratory measurements peak below157MiB; default sanitizer allocation
retention peaks at593MiB and exceeds512MiB. The128MiBquarantine probe returns
identical bytes at415MiB. This is an explicit sanitizer environment choice,
not a production memory reduction; functional sanitizer suites retain their
default quarantine. No memory guarantee is claimed for unconfigured sanitizers.

Pre-review compatibility correction: collect primary read-route provenance only
when the existing observation callback requests it. The bounded callback
planner explicitly requests provenance and discards planned observation values;
ordinary generation avoids unused route allocations. A native test fails on
unwanted ordinary metadata, then passes. The retained64-callback mixed benchmark
previously reached524744KiB against524288KiB; after the correction its11default
SAN measurements pass at519652KiB maximum, with identical functional results.
The initial attribution to extra planning state was disproved: that explicit
callback fixture has no native WriteDataSource, so the bounded path is inactive.
The final scheduler change invalidates earlier products; all118qualification
gates are now rerun fresh, including both91suite/1464method generator variants.
Earlier attempted same-task reuse is historical evidence, not final reuse.

All118final qualification gates pass fresh after the metadata-allocation fix;
no earlier gate or partial generator result is reused. Normal and static
generators each pass91suites/1464methods. All30native normal/SAN suites,
2static-native suites,21changed-C++quality checks and source packaging pass.
The default-SAN mixed-callback compatibility suite passes17methods.

The artifact validator verifies4090input/42product hashes,2577maintained
timing/RSS rows including555live generated-history runs,32guide processes
and2allocation probes. Allocation counts are56/56with zero root-width growth.
The unchanged source audit retains1032canonical models,44explicit unsupported
models,687default elaboration failures and2562source identities.
Across those2577measured rows, maximum wall time is6.7360s and peak RSS470628KiB.
The new135-run automatic matrix peaks at6.7360s/405740KiB under its documented
sanitizer configuration. Current forms preserve exact hardware bytes against
the immediate parent's default automatic generation; retained named-history
controls use their original frozen pre-feature binary. No physical transport,
unconfigured sanitizer budget or larger planner-scale completion is claimed.
Independent final review is pending; excluded1,36inherited deferred Minors and
broader original inventory requirements remain open.

The one independent final review found0Critical/2Important/1Minor on29abfcc.
Both Important findings are repaired together in one test-first pass. Final
automatic-history validation now processes the remaining provider suffix even
without a getter, rejecting unsupported timed operations and unknown actual
read routes before publishing main/debug/local-reset artifacts. General solver
comparisons retain the selected route, including AccessTogether aliases, for
the same actual-state validation used by ordinary primary reads.

Nine CLI reproductions and a native grouped replay fail first. All19focused
methods and the native replay then pass, covering an already-observed prefix,
ordinary grouped reads with zero callbacks, automatic grouped reads, inverted
aliases and unknown grouped selectors. Full post-repair qualification is in
progress. The API planning-precondition documentation Minor is deferred as37;
the36inherited Minors and broader/excluded work retain their status. No rereview
is requested. The earlier118gate receipt is preserved as pre-repair evidence.

Both Important review findings are resolved in one test-first pass. All118
post-repair qualification gates pass fresh, including91suites/1468methods per
normal/static generator,30native/SAN suites,2static-native suites and21C++
quality checks. The19automatic-primary methods,6reporter methods, unchanged
source audits,32guide processes and source packaging pass. No rereview is used.

The final validator confirms4090qualified inputs,42products and2577maintained
measurement rows, including555live generated-history runs. Maximum measured
wall time is6.9861s and peak RSS470692KiB across those rows. The documented new-matrix
sanitizer configuration and larger-scale exclusions remain unchanged.
Review result:0Critical/2Important/1Minor found;zero unresolved Critical or
Important. The API documentation Minor is deferred;total deferred Minors37.
Original broader items and excluded1 remain open. Merge/integration is next.

All41 Task185 merged-result checks pass against identical4,090qualified inputs
and23copied executables. Master is pushed, the owned task branch is deleted,
and117stashes remain. Broader inventory work remains open.

## Deferred documentation corrections (Task186)

Six inherited documentation findings are addressed: the raw-merge history guard
from Task167, control/RSS labels from Task169, old read-callback usage statements
from Task170, shared benchmark help from Task178, SO/miscompare terminology from
Task179, and the ReplayPrimary planning precondition from Task185. Historical
measurement values and checkpoint review counts retain their original meaning.
The candidate deferred ledger is37minus6=31; final independent review is pending.

Both affected C++ headers preprocess identically before and after these comment
corrections. The shared benchmark AST is identical after excluding its module
docstring. Its three help outputs retain identical options and use an accurate
shared description. Three existing native executable hashes remain unchanged.
Eleven focused checks pass: native primary replay, four CLI suites, three
reporting suites, whitespace and two changed-header formatting checks.
The full behavioral regression is not repeated for these documentation-only
changes. Physical/timed/topology restrictions, resource limits, broader original
requirements and excluded1 remain unchanged.

The one final review found0Critical/2Important/0Minor on5b71a68. Both Important
documentation findings are corrected in one pass: earlier current-use sections
now describe supported read-callback/mixed-alias histories, and raw-merge usage
explicitly retains the physical-output rejection even without a history getter.
The remaining read-callback restriction is explicitly dated to its historical
checkpoint. Physical, timed and logical-storage limits remain stated.

Three targeted existing capability checks pass for merged read callbacks, actual
mixed-alias observations and getter-free physical merge rejection. Together with
the original11checks,14checks pass; C++ tokens, benchmark logic and all three
native executables remain unchanged. No new tests mirror prose, no full
behavioral requalification is claimed, and no rereview is requested.
All six inherited documentation findings are resolved;31other inherited Minors,
broader original requirements and excluded1 remain open. Integration is next.

The documentation batch is merged as16e5aab and pushed. Seven merged checks
pass: three help entry points, native primary replay, read-callback histories,
raw-merge histories and the dynamic-child reporter. Both header token streams,
Python logic and the three native binaries retain their qualified identities.
The owned task branch is deleted;the reused worktree is detached;117stashes
are preserved. Six inherited findings are resolved and31remain deferred.
Broader original requirements and excluded1 remain open.

## Task187 readback factory compatibility and golden repair

The explicit three-argument MakeModeledReadback overload is restored. Its
function-pointer signature is source-compatible again;it forwards to the same
four-argument model owner with no history-output pointer. Removing the fourth
parameter default keeps ordinary three-argument calls unambiguous.

The existing native status-preview test reproduces the compiler failure before
the fix and passes afterward. Typed one/two/three/four-argument pointers and
null outputs return actual data with the expected failure counts. Native
readback, formatting and whitespace pass. Full make check initially exited2
on inherited tessent-golden-check failures, with 198 passing Python suite
executions/3127 methods. All77directional outputs are byte-identical between
the qualified baseline and candidate;both fail the same five old child-history
snapshots because new history notes are missing. Five fresh licensed Tessent
exports and new record/check certificates repair those exact snapshots. The
failed target now passes, including all77directional snapshots;passing unchanged
project checks are retained. A fresh all-green full-command rerun is not claimed.
Compiler/static-linker warnings from unchanged files remain in the check log.
No performance claim, dependency, scheduler behavior or limit is added.
The inherited Task177 API finding is resolved:31minus1=30 deferred Minors.
Broader original inventory and excluded1 remain open;final review/integration
are pending.

The final review found0Critical/1Important/1Minor. Its Important verification
gap is resolved. A fresh full command passed every prerequisite, then reached
the main recipe and failed its source-inventory test:coverage.SOURCES omitted
pattern_readback.cc. The existing seven-test reader suite reproduces that
failure and passes after adding the missing source. Excluded item1 thresholds
remain unchanged. The entire main recipe then passes with completed unchanged
prerequisites retained (15 Python suite executions/139 methods).
CLI/regression/fuzz/LSP/grammar/Vim commands all execute;their retained log records
any optional skips. Five optional ANTLR comparison tests are skipped. The full
rerun exit2 and resumed-main exit0 are reported
separately;a fresh all-green single invocation is not claimed. Five fresh vendor
certificates remain verified. One new Minor is deferred:the preview test could
detect split model ownership by clearing publication status then checking
preview returns zero. No production defect was found in the factory repair.
Current inherited31minus1resolved plus1new=31deferred Minors. No rereview is
requested;integration remains next.

Task187 is merged as b2ba89a and pushed. All six merged checks
pass on identical qualified inputs and four copied executable hashes, including
the readback API regression, coverage inventory and77directional snapshots.
The owned task branch is deleted;the reused worktree is detached;117stashes
are preserved. The Important review gap is resolved;31Minors remain deferred.
Broader original requirements and excluded1 remain open.

## Task188 independent TAP IR/DR phases

Task188 pre-review qualification: full make check passes, including CLI/regression/fuzz/
LSP/grammar/Vim;215Python suite executions report3290tests, with5optional real
ANTLR integrations skipped (ICL_REF_DIR unset). There are37successful check
commands and15C++style checks. All15leak-enabled sanitizer native suites and
focused functional suites pass, including10new-phase and20non-scale existing
multiple-TAP methods. Source packaging and both corpus audits pass.

Three paired7-point measurement rounds retain byte-identical parent/current
common-phase controls. All63points/252CLI replay processes pass. Independent
matrices take12.86-13.73s;their runner/child-process-tree peak is359240KiB. The
slowest measured independent point is2TAPs by256bits, four forms in6.397s.
No speedup over the unsupported parent mixed mode is claimed.

The22-method sanitizer multiple-TAP run fails three16/32TAP scale subcases at
the existing solver limit;fresh parent and candidate builds fail the same three.
Those instrumented scale cases remain unqualified;no limit is raised and no
sanitizer512MiB scale guarantee is claimed. Three Tessent2026.2 probes crash at
elaboration before PDL, including the ordinary control;vendor equivalence is
unqualified. All failures, optional skips and raw evidence remain recorded.

Final help-only wording was followed by fresh normal/static12-method CLI runs,
sanitizer10-method functional replay, help checks and source-package validation.
The final manifest binds4091inputs and44selected executables. The model audit
retains1334files/1763effective modules:1032canonical,44unsupported serialization
forms and687default elaboration failures. No model/default acceptance is added.
The pre-review result is superseded by the post-review qualification below.
31inherited Minors, broader original requirements and excluded1remain open.

### Task188 post-review qualification

Final review found0Critical/2Important/1Minor. One repair pass preserves the
AccessTogether read alias when a reset-held DR emits no write, and prepares an
unselected DR owner's instruction through a real common-phase scan before the
mixed access. Planning snapshots only propose routes;concrete replay verifies
the preparation and original goals before publishing state or observations.
The three/four-TAP cases now require no manual setup. Both contradictory
overview statements were corrected;no new Minor is deferred.

Fresh post-fix full make check passes:215Python suites report3294tests, with the
same5optional ANTLR skips. All33qualification commands pass, including15C++style
checks,15leak-enabled sanitizer native suites,12new-phase functional methods and
20existing non-scale multiple-TAP methods. Both normal/static14-method suites,
source packaging and both corpus audits pass. The final manifests bind4091inputs
and44selected executables.

Three fresh paired7-point scale rounds pass63points/252CLI replays. Parent and
candidate common-phase outputs remain byte-identical. Independent matrices take
13.62-14.06s with362336KiB maximum runner/child-process-tree RSS;the slowest
2TAP-by256bit point takes6.723s for four forms. These replace the pre-review
measurements above;no unsupported-parent speedup is claimed.

The earlier three parent-matched instrumented scale limits remain explicit;
those large sanitizer cases are unqualified. This repair applies to mixed groups
and preserves common-phase scheduling. The three pre-PDL vendor elaboration
crashes still prevent new vendor equivalence. No resource limit is increased.
Integration is pending;31inherited Minors, broader original requirements and
excluded1 remain open.

Task188 is merged as 9dc350b and pushed. All eleven merged checks
pass on identical4091qualified inputs and nine copied executable hashes, covering
native state/readback and both CLI variants plus the corpus audit. The owned
task branch is deleted;the reused worktree is detached;117stashes are preserved.
Both Important review findings and the Minor wording issue are resolved;
31inherited Minors, broader original requirements and excluded1 remain open.

## Task189 simultaneous client interfaces

Task189 supports bounded local simultaneous groups across statically disjoint
standalone clients with shared root phase/TCK pins and uniquely selectable root
SelectPorts. All declared root clients must satisfy the proof. Ordinary requests
and shared-storage switching retain one-client behavior. Generated preparations
retain their simultaneous selected clients. Each combined frame must be
expressible through common writes or a capture alias covering those clients.
Logical read targets,requested bits,cared comparisons and observation frames
survive original/flat/generated continuation;physical capture routes do not
become logical history requests. No physical/vendor-equivalence claim is made.

One final independent review found1Critical/2Important/0Minor findings.
Five maintained reproductions fail first (10failures across both producer modes),
then pass in one repair pass. The Critical routed-comparison false PASS is fixed;
parallel preparation events and other-frame/primary/write-group sparse histories
are fixed. A selection-driven reset-held preparation subcase also passes.
There is no rereview;31inherited Minors remain deferred.

All36fresh post-repair qualification commands pass,including9C++quality checks,
15leak-enabled sanitizer native suites,23new-client functional methods,
12mixed-TAP methods,20existing non-scale multi-TAP methods and seven focused
sanitizer suites. Full make check passes:217Python suites report3344tests with
5optional real ANTLR skips (ICL_REF_DIR unset). Both25-method normal/static
suites,source packaging and model/source audits pass. Final postreview manifests
bind4092inputs/44selected executables;the audit retains1334files/1763modules,
1032canonical/44unsupported serializations/687default elaboration failures.

Three fresh paired7-point rounds pass63points/252CLI replays. Ordinary controls
remain byte-identical to the frozen parent. New simultaneous matrices take5.20-5.91s,
with118492KiB maximum reported runner/children RSS,not a native-only per-point peak.
The slowest four-form point is3.706s. All measured points meet10s/four forms and
512MiB reported RSS. The parent rejects new simultaneous groups;no speedup over
that unsupported parent mode is claimed. Original qualification,prehistory
failures and initial forced-event measurements remain historical evidence.

Fresh Tessent2026.2 accepts the ordinary two-client control,finds no solution for
the same ICL's simultaneous write,and rejects AccessTogether in a separate parse
probe. No new certificate is added. Prior parent-matched16/32TAP sanitizer scale
limits remain unqualified;new scale matrices run normal/static without a
sanitizer memory guarantee. The separate parent ordinary-only sparse-prefix
history defect remains follow-up work. Broader original requirements and
excluded1 remain open. Integration results follow below.

Task189 is merged as 3e5d8c9 and pushed. All eleven merged checks
pass on identical4092qualified inputs and nine copied executable hashes, covering
native state/readback and both CLI variants plus the corpus audit. The owned
task branch is deleted;the reused worktree is detached;117stashes are preserved.
The Critical and both Important review findings are resolved;
31inherited Minors, broader original requirements and excluded1 remain open.

## Task190 ordinary logical read scope

Task190 preserves explicit ordinary logical targets,read bits and cared values
through native,symbolic and primary lowering. A partial X read observes only its
requested bits;known outside history remains intact and never-read bits stay X.
Routed DataRegister reads keep their logical identity and actual selected frame.
Exact raw/physical masks and documented implicit instruction-capture checks keep
their contract. Independent native old-output/controller/final-state assertions
remain;merge tests now expect exact slices and retain ordering/byte replay.

All63post-review qualification commands pass,including9C++quality checks,15leak-enabled
sanitizer native suites,15new functional methods,23client,12mixed-TAP and20older
multi-TAP methods,seven affected sanitizer modules,20merge-observation methods and four changed
DataRegister/scan-data/mixed-I/O consumer modules plus the13-method partial
AccessTogether group contract.
Full make check passes:219Python suites report3383tests with5optional ANTLR skips.
Both16-method normal/static focused suites,14round-trip certification methods,
source packaging and corpus audits pass. Manifests bind4121inputs/44executables.
The model audit remains1032canonical/44unsupported/687default elaboration failures.

Three paired rounds pass57scale points/318CLI processes. Seven full-read client
controls per parent/current round have identical input/output bytes;five sparse
points per round cover primary256/512/1024bits and scan/client256bits. The maximum
sparse producer group is5.725s;the maximum control four-replay group is8.359s.
Reported runner/children peak RSS is150804KiB. Each sparse point checks two
producers/eight continuations;the10s bound applies separately to each producer's
generation/four continuations,with combined wall also reported. No numerical
speedup is claimed. A redundant quadratic read-metadata pass was removed after
one16client control exceeded10s;the failed evidence and frozen binaries remain.

Five refreshed forward certificates compare actual Tessent2026.2 exports of the
previous schema3-certified generated program and the corrected program. Schema4
requires their physical ordered groups to match while binding previous program/
source hashes and retaining both fresh jobs. Current logical traces,exact local
regeneration and idempotency are checked separately. Existing schema3 contracts
are unchanged. All77directional certificates and seven legacy standards pass.
Original-source schedules need not match;queued pending-iState remains rejected
by Tessent. No broader source acceptance or live-hardware equivalence is claimed.

Four full runs failed before final qualification:five read-name goldens,then three
merge spelling assertions,then DataRegister consumer spellings,and an AccessTogether incidental-read
assertion. Their logs remain. Unchanged native/SAN/scale results
were reused only after checking source/executable hashes;changed certificate and
merge contracts and final full check ran freshly. A resume helper's malformed
unittest argument also failed before full execution and was corrected;its log is
retained. None of those failures is counted as a successful qualification.

Existing primary4096/65536solver/scheduler limits,2048solver-boundary behavior and
16/32TAP sanitizer scale limits remain unqualified. The history-only65536bit
cases do not qualify active scheduling. General internal monitors and broader
original2/3/4/5/6/7/8/10/11/12 remain open;excluded1 and31inherited Minors remain.
Three capture-probe consumers retain literal0/9/status checks while querying
requested d history and asserting incidental observer histories remain unknown.
An equally preferred-route case checks logical value000 and unknown q0/q1 histories.
The71remaining-module collection preserves five original failures;fresh focused
normal/SAN checks verify those five repairs,with66unchanged modules passing.
One independent review found0Critical/1Important/0Minor findings. One test-first
repair pass rejects false vendor-input attribution and missing/inconsistent prior
certificate provenance:two maintained methods reproduce10accepted mutations
before the repair,then all14certificate methods pass. Both record and offline
checks bind declared execution to the preserved canonical vendor Tcl script.
All five actual-run recertifications produce byte-identical stored snapshots.
The checker/test changes preserve all C++ and vendor input/output hashes;57
unaffected checks are reused under exact hash proof,with fresh full regression
and packaging. No rereview occurred;31inherited Minors remain. Integration results follow below.

Task190 is merged as 99dc8aa and pushed. All twelve merged checks
pass on identical4121qualified inputs and nine copied executable hashes, covering
native state/readback,both CLI variants,all77directional certificates and corpus
audit. The owned branch is deleted;the reused worktree is detached;117stashes
are preserved. No Critical or Important review finding remains unresolved.
31deferred Minors,broader original requirements and excluded1 remain open.


## Task191 shared serial inputs

Fixed ungated interface-free lanes of equal nonzero length can share one serial
input and its transparent hierarchical forwarding, with disjoint register
storage. Their symbolic load words must produce one physical input stream after
serial inversions. Captures, requested read bits, histories and status remain
separate. Conflicting or omitted-bank writes preserve the previous output;
primary-only frames do not require a scan. Named/client/TAP sharing, storage
overlap, intermediate taps, unequal/empty lanes and switched/gated shared routes
remain pending under the broader items 2/3/6/8.

All 40 final qualification commands pass: the full normal/static check reports
221 Python suite runs and 3,413 tests (five optional ANTLR reference skips), all 15
native sanitizer suites and 12 affected CLI/corpus checks pass, six changed-code
C++ quality checks pass, and source packaging passes. Fifteen new CLI methods
cover four replay forms and prefix histories; a native independent scalar shift
oracle checks the literal common input, separate physical capture streams,
final bank/pin state, copies and ownership rollback. The initial primary-only,
hierarchical-forwarding and legacy-diagnostic failures have verified repairs;
interrupted runs and the sandbox's LeakSanitizer ptrace failure are retained as
historical failures, separately from the final untraced pass.

Three rounds of nine shared-input cases and 18 matched parent/current disjoint
controls cover 45 measured points and 180 CLI processes, plus three Python
runners. The largest shared case is 32 lanes of 256 bits; the slowest four-form
shared replay is 0.3486 s and the runner/children peak is 96,324 KiB. All points meet
10 s/512 MiB; all disjoint control outputs are byte-identical to master. These are
bounded measurements, without an isolated speedup or wider topology claim.
Evidence and hashes for 4,122 source/test inputs and 44 executables are retained
under build/shared-scan-input-20261126/. No fresh vendor or hardware
qualification is claimed. Coverage item 1 remains excluded.

Independent review found zero Critical, one Important and one Minor issue.
One test-first repair scopes shared-bank automatic load permissions to the
current operation's control dependencies. Unrelated muxes and disabled data
consumers no longer authorize omitted-bank writes; actual requested controllers
remain programmable. Four new CLI methods reproduce 14 incorrect publications
on the pre-fix executable across both producer modes, then pass after repair.
Native tests verify failed-write state rollback and compatible explicit writes.
The full post-review qualification above is fresh; no second review was used.
The topology-negative-test precision Minor is deferred (32 total, including
31 inherited findings); no Critical or Important finding remains unresolved.

Additional 4- and 256-bit requested-controller prefix cases pass 20 CLI processes
plus one runner. The slowest producer and four continuations take 0.4146 s;
runner/children peak RSS is 113,624 KiB. These checks retain the 10 s/512 MiB
bounds and prove real controller programming without freeing unrelated bits.

Task191 is merged into master at 31e97ee and pushed. All seven merged-result
checks pass on 4,122 identical source/test inputs and ten copied qualified
executables, including native scheduler state/rollback and both CLI variants.
The owned task branch is deleted, the reused worktree is detached, and all 117
stashes are preserved. The broader inventory and 32 deferred Minors remain open.

## Task192 fixed scan fanout

Fixed ungated interface-free paths may share full-register storage and have
unequal lengths or a wire-only observation alongside storage. Shorter load words
match the longest word's most significant prefix, corrected for inversion.
Concrete replay broadcasts one physical input stream; shared registers clock
once. Actual captured words, partial logical histories, status clearing,
omitted-load preservation and reservation/copy rollback remain intact.

New geometries require invariant inactive resets: constant/global references or
ResetPort forwarding to a root ResetPort. Active/unknown resets and other reset
dependencies reject without replacing output. Existing equal disjoint shared
groups retain their behavior. Intermediate taps, gated/switched sharing and
named/client/TAP sharing remain pending; this increment does not close items
2/3/6/8 or the excluded strict coverage item 1.

All 42 qualification commands pass. The full normal/static check reports 223
Python suite runs and 3,441 tests, with five optional ANTLR reference skips.
All 15 native sanitizer suites and 13 affected CLI/corpus sanitizer checks pass,
along with six changed-code C++ quality checks and source packaging. Fourteen
new CLI methods exercise original/flat/generated replay and prefix histories.
The native independent scalar oracle checks literal input 01011011, eight
simultaneous ticks, final A/B/C values 13/2/10, captured return delays and rollback.

Three rounds of nine fanout cases and 18 matched parent/current disjoint controls
cover 45 measured points, 180 CLI processes and three Python runners. The matrix
covers 2/8/32 observations at 4/64/256 bits; its slowest four-form fanout replay is
0.3252 seconds and runner/children peak RSS is 92,696 KiB. All points meet
10 seconds/512 MiB, and all matched disjoint outputs are byte-identical. No
isolated speedup, larger-network, live-device or new vendor claim is made.

Evidence under build/fixed-scan-fanout-20261126/ binds 4,123 source/test inputs and
44 executables. Historical fixture failures and a measurement/build relink race
are retained separately. The complete 42-command qualification and measurements
are fresh after the review repair. Replacing obsolete topology negatives with
valid boundaries and positive fanout coverage resolves Task191's test-precision
Minor; 31 inherited deferred Minors remain.

Independent review found zero Critical, one Important and two Minor issues.
One test-first repair follows the selected bit through intermediate ResetPort
buses, including ascending/descending nonzero indices. An unrelated dynamic
sibling does not reject an invariant selected bit; selecting the dynamic bit
still rejects. Sixteen passing-case subtests fail on the pre-fix normal/static
executables, then the new regression and complete qualification pass after the
minimal offset fix. No second review was used. The two Minors remain deferred:
scale assertions check only the common bank's literal write, and concrete replay
retains redundant per-observation input work. There are 33 deferred Minors total;
no Critical or Important issue remains unresolved.

Task192 is merged into master at c813110 and pushed. All eight merged-result
checks pass on 4,123 identical source/test inputs and ten copied qualified
executables. The owned task branch is deleted, the reused worktree is detached,
and all 117 stashes are preserved. The broader inventory and 33 deferred Minors
remain open; strict coverage item 1 remains excluded.

## Task193: explicit clock period overrides

Positive `iClockOverride -period` literals retain logical target versions through
source, flat, generated and local-reset replay. Programs without periods retain
previous normalization. Mixed source/ratio overrides in period-bearing programs
require all three fields. Existing modeled-clock-history, physical/raw/opaque,
differential, unsafe-fanout and stateful-time boundaries remain. Actual PIO is
checked independently.

All 36 fresh qualification commands pass after review repairs: 225 Python suite
runs report 3,464 tests, with five optional ANTLR skips. Both generators pass ten
period methods; existing clocks pass 72 methods and shared formatter/LSP tests
pass 61. All 21 leak-enabled ASan/UBSan checks and 18 changed-code C++ checks pass,
as do corpus acceptance and source packaging. Full regression takes 1,649.304
seconds and packaging takes 54.253 seconds. The manifests bind 4,124 runtime/test
inputs and 44 executables.

Three rounds cover 27 period matrix points and 18 matched ordinary controls,
225 CLI processes and three Python runners. The matrix uses 2/8/32 oscillator
bits and 8/128/1024 updates in five forms, checking every retained clock statement
in order. Its maximum is 0.3068 seconds and 61,688 KiB runner/child peak RSS;
all points meet 10 seconds/512 MiB. Ordinary parent/current outputs are byte-identical.
Measurements overlap qualification builds and establish no isolated speedup.

Independent review found zero Critical, three Important and two Minor issues.
One test-first repair pass rejects explicit empty literal/Tcl/backend units and
supports simple level-0 value/unit formals with concrete dispatch validation.
A required encoded vector-source regression passes on the correct implementation,
fails when source canonicalization is removed, then passes after restoration.
The complete suite passes after this repair pass; no second review was used.
No Critical or Important issue remains unresolved. Two Minors remain deferred:
known invalid operands paired with dynamic neighbors can lose declaration-time
editor diagnostics, and the permanent period local-reset fixture does not force
prerequisite insertion (the reviewer verified such insertion independently).
There are 35 deferred Minors total, including 33 inherited findings.

Evidence is under build/clock-period-overrides-20261126/. Original qualification
and measurement records are retained under pre-review-*; the initial invalid
scalar-to-vector measurement fixture is retained separately.
No hardware timing, vendor equivalence or broad-item closure is claimed. Strict
coverage item 1 remains excluded.

Task193 is merged at dcdad4a and pushed to master. All nine merged-result checks
pass on 4,124 identical inputs and ten copied qualified executables. The owned
task branch is deleted, the reused worktree is detached, and all 117 stashes are
preserved. The broader inventory and 35 deferred Minors remain open.

## Task194: clock period serialization

Canonical main PDL emits separate numeric/unit operands. Integer periods retain
their unit; exact decimal/scientific values refine only as needed, for example
1.25us to1250 ns and1.0e-9s to1 ns. Sub-attosecond values and exponents that cannot
be canceled through coefficient zeros and unit refinement retain their exact
native spelling; large cancelable exponents can still emit integer periods.
Current guards and resource limits remain.

Both generators pass the five new serialization methods and ten existing period
methods; legacy clock/readback/reset/frontend/native checks and six changed-code
C++ checks pass. All 39 fresh qualification commands pass: 227 Python suite runs report 3,474
tests, with five optional ANTLR skips; all 22 leak-enabled sanitizer checks and
six changed-code C++ checks pass. Full regression takes 1,668.838 seconds and
source packaging takes 54.962 seconds. The manifests bind 4,125 runtime/test
inputs and 44 executables. Independent review is resolved; integration is recorded below.

Three rounds cover 48 measured points: 27 short-period matrix cases, 18 matched
ordinary parent/current controls and three long-literal cases, using 240 CLI
processes and six Python runners. All points meet 10 seconds/512 MiB. The short
matrix peaks at 0.2973 seconds and 62,188 KiB runner/child RSS. The 100000-zero
cancellation program (100,073 body bytes, 100,105 source-PDL bytes) peaks at
0.1486 seconds and 50,876 KiB. Ordinary outputs are
byte-identical. Refreshed measurements include artifact capture I/O and imply no isolated speedup.

Fresh Tessent Shell 2026.2 verification passes ten sequential jobs:five reference
and generated pairs have identical full exports and literal expected relative
clock-operation traces. Six native input spellings also pass five-form replay
(30 local CLI processes); two identical cases share one vendor pair. All inputs,
products, scripts and exports have hash bindings under
build/clock-period-serialization-20261127/. Exports omit period metadata, so this
is configured-run acceptance/normalization evidence, not standalone export replay,
device behavior or timing signoff. Source-preserving reset-only files retain
native spellings and may need a native generation pass before vendor loading.

Sixteen discovery controls are retained separately:integer/unit equivalents
succeed; attached, decimal/scientific and fractional-attosecond operands in the
measured forms reject. Three direct negative-leg override probes reject the
DifferentialInvOf target, preserving the native guard. These are 2026.2 facts,
not IEEE or v2023.4 prohibitions. The broader inventory, 35 inherited deferred
Minors and excluded strict-coverage item 1 remain open.

Independent review found zero Critical, one Important and two Minor issues.
One evidence-only repair pass captures actual input and five output hashes before
benchmark temporary files are cleaned, retains the bytes, and verifies agreement
across all repeated rounds. The strengthened evidence check fails before the
repair and passes after all 48 measurements are refreshed. Production, tests and
all 44 qualified executables remain byte-identical, so the completed full suite
is retained. No second review was used. The two Minor receipt/guide wording
findings are deferred; there are 37 deferred Minors total and no unresolved
Critical or Important findings. Original measurements remain in pre-review-measure.

Task194 is merged at 9205da4 and pushed to master. All nine merged-result checks
pass on 4,125 identical inputs and ten copied qualified executables. The owned
task branch is deleted, the reused worktree is detached, and all 117 stashes are
preserved. The broader inventory and 37 deferred Minors remain open; strict
coverage item 1 remains excluded.

## Task195: mixed clock defaults

Independent review found zero Critical, two Important and one Minor issue. One
test-first repair pass resolves complete-argument compatibility and adds a
maintained inversion-guard regression. All six complete option permutations
preserve parent argument order and numeric spelling. The inversion test fails
when its guard is deliberately removed and passes on the restored source.
The vendor-wording Minor is deferred, bringing the total to 38.

Valid partial source/ratio overrides in a period-bearing clock program now emit
all three fields using native ICL defaults. Prior period/source definitions do
not supply omitted values. Ordinary programs keep their prior normalization.
Unrepresentable default sources and oscillator-only cases remain guarded; the
change adds no event or elapsed-time engine.

Both generators pass 15 period methods and five serialization methods. Native
clock snapshots and all nine changed-code C++ checks pass. All 39 final
qualification commands pass: 227 Python suite runs report 3,484
tests with five optional ANTLR skips, all 22 leak-enabled sanitizer checks and
nine changed-code C++ checks pass, as do corpus and source packaging. Full
regression takes 1,656.943 seconds and packaging takes 54.306 seconds. The final
manifest binds 4,125 frozen inputs and 44 executables. Six recorded sequential
Tessent Shell
2026.2 jobs pass: three explicit native-default reference/generated pairs have
byte-identical exports and literal expected relative traces. Fifteen fresh native
producer runs cover all five replay forms. Every vendor model, PDL and script
byte matches the pre-review bundle, so the six actual vendor jobs are reused
after current binary, trace and input identities are rechecked. Original partial
source programs are
not vendor-equivalent because their omitted-field rules differ. Exports omit
period metadata; this is configured relative-operation evidence, not device timing.

Three rounds cover 27 mixed matrix points and 18 matched ordinary controls,
225 CLI processes and three Python runners. Each point meets 10 seconds/512 MiB;
the mixed matrix peaks at 0.3572 seconds and 62,300 KiB runner/child RSS. Actual
inputs and all five output files are hash-bound before temporary cleanup, with
identical hashes across rounds. Ordinary parent/current outputs are byte-identical.
Artifact capture I/O is included and measurements overlap qualification; no
isolated speedup is claimed. Evidence: build/mixed-clock-defaults-20261127/.

The broader inventory and 37 inherited deferred Minors remain open. Item1 stays
excluded. Both Important findings are resolved. Task195 is merged and pushed to
master as a31e1e8; all nine merged-result checks pass on identical 4,125 inputs
and ten copied qualified products. The task branch is deleted; 117 stashes and
unrelated worktrees are preserved.

Earlier complete qualifications are retained under pre-help-* and pre-review-*
evidence. A necessary compiled-help correction has a maintained RED→GREEN assertion on
both generators. The repaired final source passes a new complete frozen
qualification; current measurements and vendor producers use the rebuilt binary.

## Task196: declared oscillator restoration

Empty native overrides restore an oscillator's actual declared ICL Period after
source/ratio or explicit-period replacement. Old checked definitions, neighboring
vector bits, procedure/reset replay and default root-relative lowering are
preserved. Missing intrinsic sources, invalid factors, differential targets and
unsupported hardware fanout retain their validation boundaries.

The normal/static generators pass 19 period methods, with 73 ordinary clock
methods and native clock snapshots passing. All 45 workload/control points pass
the unchanged 10 second/512 MiB budgets; the restoration matrix peaks at 0.530 seconds
and 76,272 KiB. One restoration update is a source replacement plus a default
restoration, with one initial period override per point. Input/output artifacts
are captured and bound to the current binaries and maintained tests. Three
explicit-period reference/generated vendor pairs pass six fresh sequential
Tessent 2026.2 jobs with byte-identical exports and literal relative traces.
Fifteen native producer runs cover all five replay forms; current binary, trace,
frozen-input and actual tool-input/export hashes agree.

All 39 final qualification commands pass: 227 Python
suite runs report 3,494 tests with five optional ANTLR skips.
All 22 leak-enabled sanitizer checks and six changed-code C++ checks pass,
along with corpus, editor checks and source packaging. The final identity
manifest binds 4,125 inputs and 44 executables. Full regression takes
1,670.251 seconds; packaging takes 54.778 seconds.
One fresh independent review found 0 Critical / 1 Important / 3 Minor. A single
evidence-only repair pass resolves the Important finding: every control input
and output file is rehashed, all nine parent/current pairs match and all planned
coordinates occur once. Four rejection controls pass and the authentic bundle
still qualifies on unchanged source/product hashes. Three Minors are deferred,
bringing the total to 41. Task196 is merged and pushed to master as e9b66af;
all nine merged-result checks pass on identical 4,125 inputs and ten copied
qualified products. The task branch is deleted; 117 stashes and unrelated
worktrees are preserved.

Parent: master 0eae49b; branch: codex/oscillator-default-restore. The broader
inventory and 38 inherited deferred Minors remain open; item1 stays excluded.
Evidence: build/oscillator-default-restore-20261127/.

## Task197: independent clock programs

Previously rejected partial overrides on independent mux, alias or inverted
clock sources now use the established ordinary root-relative lowering while
other components retain logical period programs. Previously accepted output
bytes stay unchanged. Connections through static routing and future source
overrides keep a component retained, preserving checked versions and guards.
Policy preparation is sparse, per bit and separate from live resource edges.

The normal/static generators pass all 28 period methods. Native snapshots cover
bit identity, old/new root counts, policy copies, future edges and a sparse
65,536-bit oscillator. The compiled help has a maintained parent RED/current
normal-static GREEN assertion.

All 39 qualification commands pass: 227 Python suite runs
report 3,512 tests with five optional ANTLR skips. All 22 leak-enabled
sanitizer checks and 12 changed-C++ quality checks pass, along with corpus,
editor checks and source packaging. The manifest binds 4,125 inputs and
44 executables. Full regression takes 1,808.929 seconds;
packaging takes 66.805 seconds.

All 45 workload/control points pass unchanged 10-second/512-MiB limits, with
0.368-second matrix maximum and 60,456-KiB runner/child RSS. Captured inputs and
five outputs are hash-bound; ordinary parent/current bytes match. Six fresh
Tessent2026.2 jobs pass with three identical explicit-reference/generated exports.
All literal traces match three mode-initialization commands plus eight preplanned
clock operations. Actual tool inputs and jobs are unchanged after adding the
observed setup prefix to the comparison. New driver byte copies are retained.

Independent review repairs qualify; integration is complete. Parent: master8449b13;
branch: codex/clock-program-components. The broader inventory and 41 inherited
deferred Minors remain open; item1 stays excluded.
Evidence: build/clock-program-components-20261127/.

Independent review found zero Critical, three Important and three Minor
issues. One test-first repair pass preserves guarded neighboring partial
defaults, restricts lowering to potentially clock-driven sources while
preserving viable mux choices, and skips invalid non-single-bit operands
without expanding their declarations. Four new CLI methods pass on both
generators, including output sentinels, two 1,048,576-bit/2,048-operation
cases and a 512-operation encoded whole-vector case. Their earlier runs
took about13.8seconds and9.3seconds. All three operand forms pass the
2second bound;18 matched parent/current points peak at0.066seconds
and49,928KiB runner/child RSS.
Native policy-copy assertions also pass. The repaired source passes a
fresh complete qualification; no second review was used. Three Minors
are deferred, bringing the total to44.
Fifteen fresh native vendor producer runs reproduce all five forms.
Every actual vendor model, program and script byte is unchanged, so
the six recorded Tessent jobs remain applicable after current binary,
frozen-input and export/trace identities are rechecked.

Task197 is merged at 3ba4cad and pushed to master. All nine
merged-result checks pass on 4,125 identical inputs and ten copied
qualified executables. The task branch is deleted, the reused
worktree is detached and all 117 stashes are preserved. The broader
inventory and 44 deferred Minors remain open; item1 stays excluded.


## Task198 feedback-generated reset pulses

Task198 extends bounded logical data-feedback settling to uniquely owned,
acyclic ScanRegister reset closures in interface-free models. Concrete and
symbolic propagation retain pulses, simultaneous fanout, cascade snapshots,
unknown joins, controlling fill and transactional replay. Primary-only requests
with independent reset sinks try the primary planner and retain mixed planning
when scan preparation is required. Scan-driven updates keep the mixed planner.
See the [usage and boundaries](pattern-generation.md#feedback-generated-scan-reset-pulses-task198).

Items3/4 remain open for coupled data/reset networks, shared origins, cyclic
scan resets and explicit controller/clock contexts. Existing limits remain;
this increment makes no timed, physical or vendor-equivalence claim. Item1 is
excluded,117 stashes and44 inherited deferred Minors are preserved.

Pre-review qualification passed 35 commands: 227 Python suites reporting 3524 tests,
21 leak-enabled sanitizer checks, 24 changed-C++ quality checks, corpus/editor
checks and source packaging. Exact identities bind 4126 inputs and 44 products.
The 72-point matrix passes all 240 candidate/current replay forms within the
existing limits; six parent controls complete all forms and 18 retain measured
budget misses. Five optional reference tests remain skipped in this full run;
no new vendor or live-device qualification is claimed. This cohort is archived
under `build/feedback-reset-pulses-20261127/pre-review/`.

The independent review found one Critical and four Important issues, with no new
Minors. One test-first repair pass fixes pending-read preservation through reset
waves, unrelated fill retention, representable scan end states, selected-bit
dependencies and public exact replay. Final post-review qualification passes all
35 commands: 227 Python suites reporting 3532 tests, 21 leak-enabled checks,
24 C++ quality checks, the complete matrix, corpus/editor and source packaging.
The final checker binds 4126 inputs and 44 executables; five optional reference
tests are skipped and 44 inherited Minors remain deferred. No second review was
used. Task198 is merged at acb0140 and pushed to master. All nine merged-result
checks pass with 4126 identical inputs and 25 copied qualified executables. The
owned task branch is deleted and its ledger archived; all 117 stashes remain.

A separate pre-existing defect remains: ordinary acyclic reset preparation can
erase a pending scan observation. Parent and current reproductions are retained
in `build/feedback-reset-pulses-20261127/follow-up-discovery.json`; this is the
next task under original items3/6. The broader inventory remains open.


## Task199 pending reset observations

Preparation must preserve each requested logical observation from the start of
its apply, including implicit TAP instruction setup. At capture, the scheduler
compares the requested bits with original storage under current access controls.
This covers direct ScanRegister CaptureSource, primary reads, selected clients,
and data selectors such as DataMux and OneHot groups. Unobserved word bits and
inactive physical observation-route arms may change during safe preparation.
A selected capture precedes its frame's later updates. Expected 0, 1 and X never
supply actual data; impossible preparation fails atomically and preserves prior
outputs, state and callbacks.


The repaired implementation passes 40 qualification gates: 227 Python suites
reporting 3548 tests, 22 leak-enabled native/CLI/corpus checks, 12 C++ quality
checks, grammar/editor checks and source-package build/install verification.
Five optional reference cases are skipped. Exact hashes bind 4126 production
and test inputs and 44 executables. Source packaging is checked again after
recording these results. The initial 37-command cohort remains historical
pre-review evidence, separate from this repaired qualification.

All four Critical and two Important review findings are fixed in one test-first
pass, including the selected-client, direct-capture, partial-bit, inactive-route,
selector and split-TAP-prefix cases. A concrete OneHot repair regression also
passes. No repaired-code re-review was used; the 44 inherited Minors remain
deferred. Task199 is merged at 9eedf42 and pushed to master. All 12
merged-result checks pass on 4126 identical inputs and 25 copied qualified
executables. The owned task branch is retired and all 117 stashes are preserved.

Three-round changed-path measurements pass 12 matched parent/current points
and 36 source/flat/generated processes with up to 128 pending 8-bit registers.
The largest current run is 0.720 seconds/148816 KiB, within 10 seconds/512 MiB.
The separate 72-point feedback matrix passes all 240 candidate/current forms
and all 24 parent controls; its largest current run is 2.024 seconds/187220 KiB.
These are bounded resource measurements, with no speedup claim. Exact commands,
inputs, product hashes and outputs are retained under
`build/pending-reset-observations-20261127/`.

No new vendor, live-device, topology or timing support is claimed, and existing
resource bounds remain unchanged.

A separate pre-existing replay-history defect adds an unrequested all-X scan read
on regeneration of an always-active scan lane. Parent/current reproductions are
retained under `build/pending-reset-observations-20261127/replay-diagnosis/` and
queued immediately after Task199. The broader inventory remains open; item 1
remains excluded.


## Task200 write-only logical history

Write-only preparation can capture serial storage physically without requesting
its logical history. Such incidental captures must leave never-read indices
unknown and preserve earlier read values and miscompare masks. Explicit X reads
still record actual data. The scheduler now uses the existing logical read scope
for write-only applies as well as read-containing applies; physical/raw masks
and documented implicit TAP capture checks retain their existing contracts.

The repaired implementation passes 47 qualification gates: 227 Python suites
reporting 3554 tests, 24 leak-enabled native/CLI/corpus checks, three
C++ quality checks, corpus/editor/grammar checks and source-package build/install.
The leak-enabled write-only CLI check runs both new regressions; full normal/static
ordinary-read suites retain the existing sparse-scale and TAP controls. Five
optional reference cases are skipped. Exact hashes bind 4133 production/test
inputs and 44 executables. Source packaging is checked again after recording
these results. The one review repair pass restores the cared implicit IR check on write-only
mixed TAP groups while retaining read-containing scope. Its four configuration
regressions pass across source/flat/generated replay. One overview-prose Minor
is deferred alongside 44 inherited Minors, for 45 total.

Three-round measurements cover 16/128 eight-bit registers in 12 matched
parent/current points and 48 generation/continuation processes. Current unknown
history/miscompare literals and exact source/flat/generated bytes agree. The
largest current run is 0.224 seconds/62236 KiB, within 10 seconds/512 MiB.
Parent generated continuations reproduce the known history error; no speedup is
claimed over those incorrect results. The separate 72-point feedback matrix
passes all 240 candidate/current forms and all 24 parent controls; its largest
current run is 2.039 seconds/184552 KiB. Exact commands, inputs, hashes and
outputs are retained under `build/write-only-read-scope-20261127/`.

The transitive_releases forward certificate is refreshed with two successful
Tessent2026.2 exports of the corrected generated program and exact prior
schema3-certified reference. Their exports and physical traces are identical;
the existing schema4 policy retains the separate native logical trace and prior
provenance. This certifies that generated-program pair. Broader item6 and the
other completion inventory remain open; item1 stays excluded, 44 inherited
Minors remain deferred, and hardware, topology and timing support are unchanged.

Task200 is merged and pushed to master at `930f8e2`, containing repaired task
`2461a06`. All 16 merged-result checks pass on identical 4133 qualified inputs,
25 copied normal/static executables and 19 sanitizer executables, with all 117
stashes preserved. The final receipt records 48 qualification gates after the
documentation-package refresh. The owned task branch is deleted; its ledger,
16 rulings, helpers and source archive are retained under
`build/write-only-read-scope-20261127/`. The reusable detached worktree and
sibling ledgers are preserved. The one Important finding is fixed; 45 Minors
remain deferred. Continue the queued automatic-primary scale work under item10.


## Task201 primary callback solver scaling

Primary-only automatic callbacks retain their existing actual-data and event
contracts at the larger measured inputs. The scheduler now packs adjacent
unsigned objective bits within the existing 32-bit weight bound, omits
constant chunks and uses one bit for the two ranks of gated fixed differences. Data-deviation, drive-count and pin-deviation priorities retain
their original order. Pin constraints, native replay and resource limits are
unchanged; the serial objective path keeps its existing implementation.

The maintained matrix runs 300 actual generation/replay processes: 39 executed parent
default-generation controls, 117 normal and 117 static modeled forms, and 27
sanitizer forms with the existing 128-MiB quarantine configuration. Normal/static
coverage includes 1/2/8 lanes at 8/32 bits, 1/2 at 64 bits, one at 256 bits,
16/32 at eight bits and one at 512/1024 bits, in three rounds. Fresh actual
histories, miscompare masks/status, once-only callbacks, exact source/flat/generated
bytes and parent hardware are checked. The larger normal/static cases satisfy
10 seconds/512 MiB per process, with 256 MiB for single-wide cases. The 32-lane
normal modeled source median is 3.161 seconds;
the 1024-bit source median is 1.698 seconds and its
largest normal source RSS is 214452 KiB. The protected-parent modeled
32-lane baseline failed all three rounds; no speedup is claimed over those failed
observations. Its successful 1024-bit modeled source baseline exceeded 256 MiB.
Configured sanitizer measurement bounds do not describe the default functional
sanitizer environment, which retains its original leak-enabled configuration.

All 43 core qualification gates pass: 227 Python suites reporting 3558 tests,
25 leak-enabled native/CLI/corpus checks, three changed-C++ quality checks,
corpus/editor/grammar checks and source-package build/install. The new 32-lane
and 1024-bit functional regressions run under default leak-enabled instrumentation
without competing full-project CPU load. Five optional reference cases are
skipped. Exact hashes bind 4133 production/test inputs and 44 executables.
The final documentation-package refresh passed. The independent review and
merged-result checks below complete this task; 45 inherited Minors remain deferred.

Reproduce the maintained matrix from the repository root with built normal,
static and sanitizer generators and a retained parent binary:

```sh
python3 tests/src/pattern/benchmark_automatic_primary_readback.py \
  --binary build/icl-pattern-generation \
  --static build/icl-pattern-generation-static \
  --parent /path/to/parent/icl-pattern-generation \
  --sanitized /path/to/sanitized/icl-pattern-generation \
  --output build/primary-callback-measurements
```

Commands, input/output hashes, actual timing/RSS rows, the failed baseline and
experimental diagnoses are retained under `build/primary-callback-scaling-20261128/`.
Broader item10 workloads and original items4/6 remain open; this changes measured
solver scaling for already eligible models. Coverage item1 stays excluded.

Task201 is merged and pushed to `master` as `221c666`. The sole fresh
independent review found no Critical, Important or new Minor findings. All
44 qualification gates and 12 merged-result checks pass on identical 4133
production/test inputs, 25 copied normal/static products and 19 qualified
sanitizer products. The 300-process matrix and default leak-enabled functional
checks retain their documented environments. All 117 stashes are preserved.
The owned task branch is retired; its source archive, ledger, review, helpers
and receipts remain in `build/primary-callback-scaling-20261128/`. The reusable
detached worktree and sibling ledgers remain available. The 45 inherited Minors
and broader original inventory remain open; coverage item1 stays excluded.


## Task202 deferred guide errata

Seven source-backed documentation findings are resolved; the deferred
count is 45 minus 7 = 38. See [the guide correction record](pattern-generation.md#deferred-guide-errata-task202)
for the affected contracts and 12-check qualification. The independent review and
integration results are recorded below. Historical counts, broader inventory and excluded
coverage item1 retain their status. Evidence: `build/deferred-guide-errata-20261128/`.

Task202 is merged and pushed to `master` as `1dd0eb4`. The sole independent
technical/reader review found 0 Critical, 1 Important and 1 Minor finding.
The incomplete spacing is fixed in one qualified factual RED/GREEN pass;
the plan-checkbox Minor is closed by the planned completion update. No second
review is used. The 12 final gates include 3 fresh repair checks and 9 reused
behavioral checks bound to unchanged inputs/products; all 7 merged-result
checks pass. Seven inherited findings are resolved and 38 remain deferred.
All 117 stashes, 4133 production/test inputs and 44 executable identities are
preserved. The owned task branch is retired; its qualified source archive,
review, ledger and helper copies remain under `build/deferred-guide-errata-20261128/`.
The reusable detached worktree, sibling ledgers, broader inventory and excluded
coverage item1 retain their status.


## Task203 regression oracle maintenance

Three maintained oracles now check shared preview/readback status clearing,
nonpalindromic private opaque payloads through preparation and stable completion,
and every first-group fanout target/value write without imposing write order.
Controlled separate-owner and private-reversal mutants pass the old isolated
native cases and fail the strengthened cases. A deliberately removed downstream
write passes all nine old fanout coordinates and fails all nine strengthened
coordinates. These controls demonstrate test discrimination, not production bugs.

Task191's topology rejection finding was already fixed by Task192 commit
`6f49496`: current cases use valid targets and exact intended diagnostics.
An unrelated-diagnostic control passes the old historical cases and is rejected
by both current cases; actual normal/static shared-input suites also pass.

The 15-check qualification includes four complete native runs (two normal and
two default leak-enabled), four normal/static CLI suite runs reporting
58 tests, six changed-C++ quality checks, controlled-fault validation,
identity/whitespace checks and source-package build/install. Each generator's
existing nine-point fanout grid meets its 10-second bound for four replay forms.
All 4133 tracked source/test paths remain: 4130 inputs and 40 executables,
including every generator, retain their Task202 identities. Only three test
files and the four rebuilt native test executables differ. No production,
hardware eligibility, dependency, resource limit or performance claim changes.

Four inherited findings are resolved, leaving 34 inherited findings. The sole
independent review found no Critical or Important issue and one new Minor: the
scale assertion does not detect removal of an entire first apply group. That
separate event-count gap is deferred, bringing the total to 35. Integration
results follow below. Evidence and exact fault
artifacts are retained under `build/regression-oracles-20261128/`. Broader
inventory and excluded strict-coverage item1 remain unchanged.

Task203 is merged and pushed to `master` as `50c6c54`. All 15 qualification
gates and 8 merged-result checks pass on identical 4133 inputs, six packaged
files and 44 products. All 40 unaffected executables, including the generators,
remain unchanged; the two rebuilt normal native tests were copied to master.
The review confirms all four inherited resolutions, with the one new Minor
queued in `build/regression-oracles-20261128/follow-up-discovery.json`.
All 117 stashes are preserved. The owned branch is retired; its qualified source
archive, fault controls, review, ledger and helper copies remain under
`build/regression-oracles-20261128/`. The reusable detached worktree and sibling
ledgers remain available. Broader inventory and excluded coverage item1 remain open.


## Task204 replay boundary regressions

Four existing-contract regressions now protect replay boundaries: two standalone
fanout apply events, a cared inverted opaque comparison with unknown actual data,
a real local-reset release before a clock-containing procedure, and encoded
associated-flat vector bits with both lowered and retained clock programs.
The reset procedure checks its clock after its data apply and before the first
period override; the existing exact five-form helper covers the focused case.
Clock version/statement sequences, procedure bytes, release position, physical
comparison mask, unknown history and un-clearable unknown status are explicit.

Protected current generators first pass all three new fixture families. The old
fanout oracle accepts nine complete first-event omissions, while the strengthened
one rejects all nine. The other old fixtures do not exercise cared inversion,
actual reset insertion or lowered encoded names. New controls reject one wrong
polarity, removed prerequisite and lost lowered-clock result each. Actual correct
replay remains green. These are test-effectiveness controls, not production bugs.

All 12 qualification checks pass: six complete normal/static CLI suites report
112 tests, and two default leak-enabled CLI runs report 14 methods
(two new clock cases and all twelve small opaque cases). Each generator's nine
fanout coordinates retains the existing 10-second bound for four forms. Fault
artifacts, source-package build/install, whitespace and identity checks pass.
All 44 executables, including every generator, and 4130 of 4133 input files retain
their Task203 identities; only the three Python tests differ. No producer,
hardware eligibility, dependency, limit, vendor or performance claim changes.
The unrelated full regression/native sanitizer/vendor matrices are not rerun.

All four inherited findings are resolved. The sole independent review found
0 Critical, 0 Important and 0 Minor issues and confirmed the four closures,
leaving 31 inherited findings. Integration results follow below. Exact drivers, inputs, outputs,
protected fixture receipts and fault controls are retained under
`build/replay-boundaries-20261128/`. Broader inventory and excluded coverage item1
remain open.

Task204 is merged and pushed to `master` as `6d13b02`. All 12 qualification
gates and 8 merged-result checks pass on identical 4133 inputs, seven required
package members and all 44 products. The merged normal/static runs report
56 tests across six CLI reports. All 117 stashes are preserved. The owned
branch is retired; its qualified source archive, fault controls, review, ledger
and helper copies remain under `build/replay-boundaries-20261128/`. The reusable
detached worktree and sibling ledgers remain available. Broader inventory and
excluded coverage item1 remain open.


## Task205 partial period operand diagnostics

The shared frontend now diagnoses an invalid known period operand even when
its neighbor is dynamic. Formatter and LSP declarations at both PDL levels
reject invalid literal units, zero/negative values and suffixed values paired
with a separate dynamic unit. Valid one/both-dynamic pairs remain accepted;
fully concrete dispatch and clock event semantics are unchanged. Validation
uses the existing period validator with harmless placeholders only for the
unknown neighbor; placeholders are never emitted or executed.

The protected parent produces 28 missing-diagnostic failures in the two new
methods. The corrected frontend passes both methods and all affected checks.
Before packaging, 20 Python reports contain 510 tests; all 15 native and
15 default leak-enabled native suites, three leak-enabled CLI runs, complete
normal/static frontend suites, focused clock/reset modules and three C++
quality checks pass. Source build/install and final identities follow in the
qualification receipt. Exactly two of 4133 input paths change. No new vendor,
device, throughput or unrelated full-repository regression claim is made.

The inherited diagnostic finding is resolved. The sole independent review
found 0 Critical, 0 Important and 2 new Minor issues; 32 findings remain
deferred. The follow-ups are the invalid-unit diagnostic span and a maintained
versioned `didChange` correction test. The reviewer independently verified that
actual `didChange` already clears the error at both levels. Integration results
follow below. Evidence: `build/period-partial-diagnostics-20261128/`.
Broader inventory and excluded coverage item1 remain open.

Task205 is merged and pushed to `master` as `f131b02`. All 60 qualification
gates and six merged-result checks pass on identical 4133 inputs, five required
package members and 48 qualified products. Four merged CLI reports contain
186 tests. All 117 stashes are preserved. The owned branch is retired; its
qualified source archive, review, ledger and helper copies remain under
`build/period-partial-diagnostics-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.


## Task206 period diagnostic spans and edits

A known invalid separate period unit now highlights its own literal token.
Invalid values keep their value range. Acceptance, normalization and runtime
arguments remain unchanged. The maintained LSP matrix now opens once and sends
27 versioned full-sync edits, checking published versions, literal spans and
valid corrections at both PDL levels. Formatter controls remain idempotent.

Protected parent products fail six literal unit-span assertions; the corrected
frontend passes all 56 operand checks. A stale-edit client control passes the
old regression and causes 24 expected assertion failures in the new one, with
no tooling errors. The real server passes. This is test-effectiveness evidence,
not a production server failure. Exact controls and requests are retained.

Before packaging, 11 Python reports contain 193 tests. Complete normal/static
frontends, focused generator diagnostics, two default leak-enabled CLI runs
and three C++ quality checks pass. Source build/install and exact identities
follow in the qualification receipt: 4133 input paths with only two changed,
and 48 rebuilt/qualified products. Task205 full native/event evidence remains
historical; no new full native/event/vendor/performance claim is made.

The two inherited diagnostic findings are resolved. The sole independent review
found 0 Critical, 0 Important and 0 new Minor issues; 30 findings remain
deferred. Integration results follow below. Evidence:
`build/period-diagnostic-edits-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task206 is merged and pushed to `master` as `2fd5e0b`. All 22 qualification
gates and six merged-result checks pass on identical 4133 inputs, five required
package members and 48 qualified products. Four merged CLI reports contain
132 tests. All 117 stashes are preserved. The owned branch is retired; its
qualified source archive, review, ledger and helper copies remain under
`build/period-diagnostic-edits-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.


## Task207 callback benchmark postconditions

The shared benchmark pass now checks exact serialized callback target/value
pairs and their number of completed nonempty physical Apply frames. Empty
logical Applies preserve explicit controls. Returned metrics and physical
frame tuples stay unchanged; the merged wrapper reuses this guarantee and
drops its duplicate output scan. These are logical postconditions, not actual
device observations. No producer or execution semantics change.

Four literal metatest methods include unused and empty-Apply positives plus
payload/name/early/late corruptions. The old checkers accept six of eight
corrupted outcomes; the new checkers reject all eight. The maintained test is
wired into pattern-scheduler-check. Actual current fixtures remain green.

All three existing three-repeat matrices pass: 228 native CLI processes,
plus 24 static source/flat/generated forms and the 256-target model-evaluation
counter. Existing 10s/512MiB regular and 10s/256MiB wide caps hold. All 48
products remain unchanged; parent/current roles use the same qualified engine,
so no speedup or simultaneous maximum-size claim is made. Exact commands,
inputs, outputs, counters and memory/time reports are retained. Source
build/install and final identities follow in the qualification receipt:
4134 inputs, one added metatest and three modified existing files, with 4130
unchanged. Unrelated C++/frontend/native-event/vendor suites are not rerun.

The two inherited benchmark findings are resolved. The sole independent review
found 0 Critical, 0 Important and 0 new Minor issues; 28 findings remain
deferred. Integration results follow below. Evidence:
`build/callback-postconditions-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task207 is merged and pushed to `master` as `8b89604`. All 12 qualification
gates and four merged-result checks pass on identical 4134 inputs, seven required
package members and 48 qualified products. Two merged Python reports contain
16 tests. All 117 stashes are preserved. The owned branch is retired; its
qualified source archive, review, ledger and helper copies remain under
`build/callback-postconditions-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.


## Task208 physical input replay work

Ordinary replay now assembles each physical scan input bit once per tick,
using the existing longest-lane representative after suffix validation and
padding. The redundant second input-stream map is removed. Per-output
sampling, node-vector copies, controls, reset timing and TAP assembly retain
their existing behavior. The maintained scale fixture is shared with a
separate compiled work probe; production has no measurement hooks.

All nine old-code coordinates fail the assignment-work bound with correct
complete PDL. The loop-only change passes before the map removal; the final
source passes again with identical parent PDL. At 32 observations and
256-bit width, executed assignments fall from 32768 to 1024. This is logical
assignment work, not a CPU instruction count or end-to-end speedup claim.
Three equivalent uninstrumented scale repeats on each revision stay within
the existing 10-second four-form bound; all source probes stay below 512MiB.

Before packaging, fresh whole-project qualification reports 228 Python suites
and 3568 tests, including normal/static generators and normal native suites.
All 15 default leak-enabled native suites, nine affected leak-enabled CLI
modules, instrumented corpus, focused normal/static fanout/shared-input/output
checks and three C++ quality checks pass. Source build/install and final
identities follow in the receipt: 4135 inputs, one added benchmark and two
modified existing files, with 4132 unchanged; 48 qualified products.

The inherited replay-work finding is resolved. The sole independent review
found 0 Critical, 0 Important and 0 new Minor issues; 27 findings remain
deferred. Integration results follow below. Evidence:
`build/fanout-replay-inputs-20261128/`. Broader inventory and excluded coverage
item1 remain open.

Task208 is merged and pushed to `master` as `6ad6ad4`. All 44 qualification
gates and eight merged-result checks pass on identical 4135 inputs, six required
package members and 48 qualified products. Six merged Python reports contain
76 tests. One concurrent sanitizer solver timeout is retained;
the unchanged complete module passes in isolation with original flags and
limits. All 117 stashes are preserved. The owned branch is retired; its
qualified source archive, work probes, review, ledger and helper copies remain
under `build/fanout-replay-inputs-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.


## Task209 clock evidence receipts

The Task194 native receipt now identifies its native-only scope and points
to the separate ten-job configured Tessent 2026.2 comparison. Its original
bytes and a before/after correction record are retained; all actual historical
test results stay unchanged. Task196 original measurement/comparison driver
bytes remain unrecovered. Fresh receipts supersede that reproduction gap,
with exact successful driver copies beside both receipts.

All 45 original measurement rows are reproduced across three repeats and
five replay forms: 225 native processes with identical literal inputs and
complete outputs. The retained historical parent serves only ordinary
controls; the current role uses the Task208 qualified producer. Existing
10s/512MiB caps hold; the largest five-form time is 0.483253s and
peak child RSS is 77400KiB. No new optimization or speedup is claimed.

Nine prepared native inputs pass another 45 replay processes. One attached-unit
case is native-only; eight actual vendor pairs cover 16 archived jobs. Their
input manifests, configured Tcl, logs, successful statuses, exports and
versions match; 16 current parser invocations reproduce the literal expected
relative-operation traces. This is fresh native reproduction and archived
Tessent 2026.2 attestation. No fresh vendor job, standalone export replay,
raw omission dialect, hardware timing or device qualification is added.

The initial private driver assumed the native-only control had a vendor job;
that failed attempt and a successful comparison-only recovery are retained.
The corrected combined driver then completed all stages successfully.
All 4135 qualified inputs and 48 products remain identical; Task208 broad
regression evidence remains historical. Source build/install and exact
documentation package checks follow in the qualification receipt.

The two inherited provenance findings are resolved. The sole independent
review found 0 Critical, 0 Important and 2 new Minor issues; 27 findings
remain deferred. Integration results follow below. Evidence:
`build/clock-evidence-receipts-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task209 is merged and pushed to `master` as `6fa8de5`. All four qualification
gates and three merged-result checks pass on identical 4135 inputs, 48 products
and three package members. Fresh evidence covers 270 native replay processes
and 16 parser calls; 16 archived vendor jobs are attested, with zero fresh
vendor jobs. Original missing driver bytes remain unrecovered. All 117 stashes
are preserved. The owned branch is retired; its qualified source archive,
original/corrected receipt, driver copies, review and ledger remain under
`build/clock-evidence-receipts-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.


## Task210 dated erratum and isolated replay guide

The correction sidecars now explicitly record 2026-11-28 in Asia/Shanghai
and identify Task210 as the date-annotation task. The Task209 native receipt
modification date and Git commit date corroborate that correction date. Exact
undated sidecar bytes are preserved; native payload and archived driver bytes
remain unchanged.

The [maintainer guide](../../tests/src/pattern/clock-evidence-reproduction.md) names the retained
workspace prerequisites and seeds two manifests in a new scratch directory.
It verifies the archived source digest, redirects a derived driver copy and
omits metadata writes. Original and derived hashes are distinct and retained;
the active script lives under tests/ and its execution copy accompanies the
scratch receipts. Success, failure logs and preservation checks are explicit.

The author executed the literal published command successfully: 270 native
replay processes and 16 parser calls reproduce all expected outputs, with
the existing 10s/512MiB bounds. All 2617 canonical file hashes remain unchanged.
The raw walkthrough source, log and 1268 result files are retained. This is
an author self-check. A fresh reader then received only the guide and reader
task, executed its command successfully and preserved the same canonical files.
That reader run covers 270 native processes and 16 parser calls before the
assertion preflight fix; the native replay body remains unchanged. The final
guarded command passes a fresh author walkthrough, and optimized Python is
rejected before workspace access. Two preflight methods pass RED-to-GREEN.

All 4135 qualified inputs and 48 products remain identical. Source build/install
and exact four-member package checks follow in the qualification receipt.
The two inherited handoff findings are resolved. The sole independent review
found 0 Critical, 1 Important and 2 Minor issues. The Important assertion-
optimization bypass is fixed in one test-first repair wave. The reader-status
Minor is closed by the planned integration record; 1 new Minor remains,
and 26 findings remain deferred. Integration results follow below. Evidence:
`build/clock-evidence-replay-guide-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task210 is merged and pushed to `master` as `3072118`. All six qualification
gates and three merged-result checks pass on identical 4135 inputs, 48 products
and four package members. The final guarded author command and the earlier
isolated reader native-body walkthrough pass; no reviewer rerun occurred.
The guide, original/derived sources, logs, dated/undated sidecars, test-first
repair and review are retained under `build/clock-evidence-replay-guide-20261128/`.
All 117 stashes are preserved. The owned branch is retired; the reusable detached
worktree and sibling ledgers remain available. Broader inventory and excluded
coverage item1 remain open.


## Task211 clock replay active-script cleanup

The published wrapper now unlinks its exact owned active script in finally
when writing, scratch copying or child waiting raises. Available scratch
files and logs remain, and the original exception propagates. The assertion
preflight and native replay commands remain unchanged.

Two probes execute the real published code with real active/scratch files,
injecting only boundary copy/wait exceptions. Both fail on the parent because
the active file remains; both pass after cleanup. Recorded exception types
and messages match, and available diagnostic files are retained. The existing
two-method optimization preflight regression also passes. Private mirrored
tests are archived before packaging.

The optimized complete command rejects before scratch access; the default
command passes 270 native processes and 16 parser calls with matching outputs
and unchanged 10s/512MiB bounds. All 2617 canonical hashes remain unchanged.
All 4135 qualified inputs and 48 products remain identical; broader native
qualification remains historical. Source build/install and exact four-member
package checks follow in the receipt. The inherited cleanup finding is resolved.
The sole independent review found 0 Critical, 0 Important and 1 new Minor
issues; 26 findings remain deferred. Integration results follow below.
Evidence: `build/clock-replay-cleanup-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task211 is merged and pushed to `master` as `23c65a2`. All seven qualification
gates and three merged-result checks pass on identical 4135 inputs, 48 products
and four package members. The fault probes preserve original exceptions and
available scratch diagnostics; the default 270-process native replay and
16 parser calls pass. All 117 stashes are preserved. The owned branch is
retired; guide, probes, raw replay, source archive, review and ledger remain
under `build/clock-replay-cleanup-20261128/`. The reusable detached worktree and
sibling ledgers remain available. Broader inventory and excluded coverage item1
remain open.

## Task212 clock replay scratch location

The replay guide now prints the allocated scratch path immediately, before
receipt or driver setup. The actual wrapper reproduces the old copy failure's
missing path (one failure in two methods), then passes both copy/wait methods
with the exact location visible, original exceptions preserved and active
scripts removed. Both optimization preflight checks pass. Apart from the moved
print, guide bytes and native work are identical to Task211. Qualification checks
4135 inputs,48 products and2617 canonical files and packages the four changed
documents. Task211's270 native/16 parser replay and source build/install remain
retained evidence for unchanged work; they are not rerun here. The inherited
scratch-location finding is resolved;25 findings remain deferred. Independent
review found0 Critical,0 Important and0 Minor issues. Evidence:
`build/clock-replay-scratch-path-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task212 is merged and pushed as `d53c07d`. Five qualification checks and
three merged-result checks pass. The two real-file lifecycle methods and two
preflight methods are fresh; unchanged Task211 native replay/source-build
results remain retained evidence. All117 stashes are preserved. The owned task
branch is retired; only its ledger/helper are archived, with the detached
worktree and sibling state retained. Evidence:
`build/clock-replay-scratch-path-20261128/`.

## Task213 literal payload and opaque history oracles

The maintained decimal suite now observes an unoverridden160-bit parameter-sized
default with sparse payload2^64+9 and pins its complete padded binary Source.
The direct opaque omission-note fixture uses canonical SI0b0110, so both note
flags distinguish queued execution from an incorrect eager sequence. The old
tests accepted zero-default and eager-order controls; both strengthened oracles
reject them through three actual native assertion failures. Two meta-tests pass.
Fresh full changed-module and hexadecimal-control qualification follows in the
receipt; producer behavior and all48 products stay unchanged. Both inherited
test gaps are resolved after independent review:0 Critical,0 Important and0
Minor issues;23 findings remain deferred.
Evidence: `build/literal-history-oracles-20261128/`. Broader inventory and
excluded coverage item1 remain open.

Task213 is merged and pushed as `1d601ff`. All12 qualification gates,
nine reports/105 method executions and five merged-result checks/26 fresh methods
pass, with no skipped cases. All4135 final input hashes and48 unchanged products
match; the five changed package members are exact. All117 stashes are preserved.
The owned branch is retired; only its five ledger files and two helpers are
archived, retaining the detached worktree and siblings. Raw initial failure,
corruption controls, final logs, review and source archive remain under
`build/literal-history-oracles-20261128/`. Broader inventory/item1 stay open/excluded.

## Task214 deferred readback error call frames

Modeled provider errors now append the failing operation's stored call frames
using the existing diagnostic format and order. The failing origin, underlying
cause and callback-preservation prefix remain intact; empty stacks retain their
old message. Sticky errors preserve exactly one copy of each frame across read,
clear and status queries. Successful execution adds no frame traversal.

The native test first failed on missing nested frames; six real CLI subcases
(direct/merged calls, all three getter types) also failed at that assertion.
Both now pass, with original causes/locations and protected output/debug files.
Full project, isolated sanitizer, C++ quality, source build/install and final
identity/package qualification follow in the receipt. The inherited finding is
resolved. Independent review found0 Critical,0 Important and1 new Minor
issues;23 findings remain deferred. Evidence:
`build/readback-error-call-frames-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task214 is merged and pushed as `0529ca6`. All31 qualification gates pass,
including the full project run(228 Python reports/3572 methods),
15 normal native suites,15 isolated default-leak native suites,9 sanitizer CLI
modules,6 C++ quality checks and source build/install. Eight merged-result
checks pass, including3 native suites and36 normal/static CLI methods. All4135
final input hashes,48 qualified products and6 changed package members match;
117 stashes remain. The owned branch is retired after archiving only its own
ledger/helpers, preserving the reusable detached worktree and siblings. Evidence:
`build/readback-error-call-frames-20261128/`. Broader inventory and excluded
coverage item1 remain open.

## Task215 recorded operation and live getter ancestry

Recorded operation calls now appear in a labelled four-space block; live Tcl
getter unwinding retains its existing two-space while lines. Distinct roles
preserve both independent source locations and every repeated recursive frame.
Empty-stack messages and cached read/clear/status errors remain exact. The
native cases cover empty, distinct and identical frame vectors;19CLI methods
include completed calls and active getters at depths0/2, all three getters and
direct/merged nesting, with ordered role blocks and protected output/debug bytes.

Old producer tests reject missing role formatting; final native and CLI checks
pass. Scoped qualification covers normal/static/SAN callers, affected native
suites, C++ quality, source build/install and final input/product/package hashes.
Task214's228-report/3572-method full run is retained only for unchanged execution
logic, with exact provider source identity outside the formatting fragment; it
is not rerun or described as a fresh full pass. The inherited ambiguity finding
is resolved. Independent review found0 Critical,0 Important and1 new Minor
issues;23 findings remain deferred. Evidence:
`build/readback-diagnostic-ancestry-20261128/`. Broader inventory and excluded
coverage item1 remain open.

Task215 is merged and pushed as `750b0ef`. All39 scoped qualification gates
pass:27CLI reports/486 methods,3 normal+3 default-leak native suites,6 C++
quality checks and source build/install. Eight merged-result checks pass,
including3native suites and38 normal/static CLI methods. All4135 final input
hashes,48 rebuilt products and6package members match. Task214 broad regression
remains retained by source-fragment identity; it is not a new full-project run.
117stashes remain. The owned branch is retired after archiving only its five
ledger files and five helpers; the detached worktree and siblings remain.
Evidence: `build/readback-diagnostic-ancestry-20261128/`. Broader original
inventory and excluded coverage item1 remain open.

## Task216 complete invocation-coordinate oracles

Completed-call and active-getter tests now compare exact ordered invocation
strings: fixture path, call-site line, column and command number, including
recursive duplicates and both roles. Getter and failing-Apply paths/columns
are pinned separately. Real native failures with deliberately wrong invocation
fields passed all18 old subcases; the strengthened tests reject all18, while
two meta-tests pass. The producer is unchanged.

Fresh full changed-module runs on normal/static/default-leak sanitizer binaries
and exact package/input/product checks follow in the receipt. Prior native,
quality, source-build and broader evidence is retained only by unchanged4134
inputs/48products, not rerun or relabelled fresh. The inherited invocation-coordinate finding
is resolved. Independent review found0 Critical,1 Important (fixed) and0 new Minor
issues;22 findings remain deferred. Evidence:
`build/readback-invocation-oracles-20261128/`. Broader original inventory and
excluded coverage item1 remain open.

Task216 review repair preserves exact stack boundaries:4extra meta-tests
reject36 stray-prefix/blank-interruption cases. Final qualification covers
6meta-tests/54 corruptions, with fresh3variant whole-module runs after repair.

Task216 is merged and pushed as `e8c15dc`. All8 scoped qualification gates
pass:3CLI reports/57 methods and6meta-tests rejecting54 deliberately corrupted
invocation diagnostics. Five merged-result checks pass, including38 normal/static
CLI methods. All4135 input hashes,48 unchanged products and4package members
match. Native/quality/source-build215 and broad214 evidence remains retained
by source/product identity; these are not fresh runs.117stashes remain.
The owned branch is retired after archiving only its five ledger files and four
helpers; the detached worktree and siblings remain.
Evidence: `build/readback-invocation-oracles-20261128/`. Broader original
inventory and excluded coverage item1 remain open.

## Task217 current guide facts

Four older documentation findings are corrected locally: readable Task151
walkthrough values, qualified item 6 history scope, retained controlling fill
versus unknown current storage, and the explicitly current corpus audit table.
Fresh source/flat/generated CLI checks confirm walkthrough notes
9 / 0b00001001 / 2 / 6 / 0 in ordinary and physical modes and remembered 0b10 fill
after X-valued loads. The fresh corpus audit reports 1,032 canonical models,
44 unsupported unbound AccessLinks and 687 default elaboration failures.
Dated measurements and runtime behavior remain unchanged.

Four inherited documentation findings are resolved. Independent review found
0 Critical, 0 Important and 1 new Minor issue: spacing in this summary.
That leaves 19 deferred findings at the Task217 checkpoint. The spacing follow-up
is addressed in Task218. Broader original tasks remain open; item 1 stays excluded.

Task217 is merged and pushed as `723c384`. Six scoped qualification gates pass:
2 fact methods covering 9 source/flat/generated CLI processes, the 2,562-file
corpus audit, 4,135 unchanged inputs, 48 unchanged products, four exact package
members and whitespace. Three merged-result checks pass on matching hashes.
Prior native, sanitizer, source-build and broad evidence remains retained by
identity. All 117 stashes remain. This task's five ledger files and three helpers
are archived; its branch is retired and the reusable detached worktree and
siblings are preserved. Evidence: `build/model-guide-facts-20261128/`.

## Task218 inventory output errors

The model inventory helper now flushes stdout once at the end of its batch
before checking stream state. A short report sent to `/dev/full` must return
exit 2 with `cannot write inventory`. The maintained regression first observed
incorrect exit 0 from the parent binary. Successful JSON content and ordering,
existing diagnostics, batch processing and runtime modeling remain unchanged.
Task217's summary spacing is also corrected without changing its values.

Qualification and independent review are recorded in
`build/inventory-output-errors-20261128/`. Two inherited findings are resolved. Independent review found
0 Critical, 0 Important and 0 new Minor issues; 17 findings remain deferred. Broader original tasks remain open;
item 1 stays excluded.

Task218 is merged and pushed as `cfc0637`. All 13 qualification gates pass:
28 helper methods, two full corpus audits, three C++ quality checks, source
package build/install and exact input/product/package verification. Five merged
checks pass, including 14 helper methods and the current corpus audit. All
4,135 inputs, 48 products and five package members match the qualified bytes.
Broader generator/native evidence is retained by identity. All 117 stashes remain.
Five owned ledger files and five helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/inventory-output-errors-20261128/`. Broader original tasks
remain open; item 1 stays excluded.

## Task219 raw replay evidence

Raw-merge local-reset checks now preserve and compare separate source and flat
rewrite files before replaying the source rewrite. A real-native corruption
control demonstrates that a changed flat artifact can no longer replace the
source artifact unnoticed. Wide raw-merge fixtures set distinct upper and middle
payload bits; narrow four-bit fixtures keep their previous values. Wide raw
readback matrices use at least two calls so a later capture observes an actual
preceding high-bit load. PIO call counts and larger raw requests retain their
meaning. No generator or runtime behavior changes.

Three inherited findings are resolved. Independent review found
0 Critical, 1 Important (fixed) and 0 new Minor issues; 14 findings remain deferred. Qualification and independent review are recorded in
`build/raw-replay-evidence-20261128/`. Existing performance limits and the open
1,024-bit PIO memory finding remain; broader original tasks remain open and
item 1 stays excluded.

Task219 is merged and pushed as `782ef08`. All 15 qualification gates pass:
57 affected module methods, 89 bounded benchmark runs, the reset-artifact
mutation control and 18 source/flat/generated native processes verifying actual
512-/1,024-bit captures. Seven merged checks pass, including 38 normal/static
module methods. All 4,135 inputs, 48 unchanged products and seven package members
match qualified bytes. Native/build/broad evidence remains retained by identity.
All 117 stashes remain. Five owned ledger files and five helpers are archived;
the completed branch is retired and the reusable detached worktree and siblings
remain. Evidence: `build/raw-replay-evidence-20261128/`. Broader original tasks
remain open; item 1 stays excluded.

## Task220 callback failure evidence

The merged-callback benchmark starts each measured command in its own process
group and kills that group on completion or timeout, even after the parent exits.
The 30-second Python deadline, 10-second acceptance bound and memory limits stay
in place. A real TERM-resistant child signals readiness before its delayed write;
the test requires the actual deadline diagnostic and rejects early fork failures.
Its shortened deadline applies only to that deliberate sleeper.

Split-file local-reset replay now executes the combined rewrite once, without
adding its second input again. A native counter catches duplicate execution.
Storage-ownership rejection checks now pin the scan-budget cause, reserved
value and blocked write, while preserving the prior output artifact. A private
real-native error-corruption control distinguishes the old false acceptance
from the stronger assertion. Generator/runtime behavior remains unchanged.

Three inherited findings are resolved. Independent review found
0 Critical, 2 Important (fixed) and 0 new Minor issues; 11 findings remain deferred. Qualification and independent review are recorded in
`build/callback-failure-evidence-20261128/`. Broader original tasks remain open;
item 1 stays excluded.

Task220 is merged and pushed as `8959a28`. All 17 qualification gates pass:
nine module reports covering 144 methods, five RED-to-GREEN controls, and exact
source/product/package checks. Nine merged checks pass, including 96 normal/static
module methods. The repaired timeout regression requires a ready TERM-resistant
child, an actual deadline failure and no delayed write; early fork failures
are rejected. All 4,135 inputs, 48 unchanged products and seven package members
match qualified bytes. Native/build/broad evidence remains retained by identity.
All 117 stashes remain. Five owned ledger files and five helpers are archived;
the completed branch is retired and the reusable detached worktree and siblings
remain. Evidence: `build/callback-failure-evidence-20261128/`. Broader original
tasks remain open; item 1 stays excluded.

## Task221 sanitizer budget selection

The primary-pin wide budget test now identifies the actual AddressSanitizer
runtime from its existing version/help response. Setting `ASAN_OPTIONS` while
running normal or static binaries no longer suppresses their 1,024-bit check.
The unqualified sanitizer wide case remains excluded. A maintained regression
executes only the wide method under explicit options and requires a real metric
and no skip. Native products, parent environment and resource limits stay
unchanged. The old decorator falsely skipped that child test.

The inherited false-skip finding is resolved. Independent review found
0 Critical, 1 Important (fixed) and 0 new Minor issues; 10 findings remain deferred.
Qualification distinguishes all normal/static executions from the two
intentional sanitizer skips (wide case and its normal/static meta-check).
Evidence: `build/asan-budget-selection-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

Task221 review repair rejects failed runtime probes before selecting any budget
case and retains their exit status and original stderr. A harmless failing
executable proves the wide command is never attempted after an inconclusive
probe. Final qualification reports 60 methods, with 58 executed and two explicit
sanitizer skips.

Task221 is merged and pushed as `ceb728a`. All eleven qualification gates pass:
five reports contain 60 reported methods, 58 executed methods and two intentional
sanitizer skips. All four normal/static environments run without skips. Three
actual product probes confirm instrumentation. Five merged checks pass, including
24 normal/static methods with ASAN_OPTIONS set and no skips. All 4,135 inputs,
48 unchanged products and four package members match qualified bytes. Prior
native/build/broad evidence remains retained by identity. All 117 stashes remain.
Five owned ledger files and five helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/asan-budget-selection-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

## Task222 benchmark receipt counts

Merged-readback receipts now count literal notes from the actual output,
including zero notes when a flat-model run fails without output. They retain
expected_literal_notes separately and label uninstrumented query counts as
expected_provider_queries. Mixed-caller receipts label constant zero scan work
as expected_csu_count and expected_shifted_bits; measured Apply/PIO counts and
all existing checks remain intact. Native execution counters are not claimed.
The two maintained test modules exercise successful and failed receipts.

The two inherited receipt findings are resolved. Independent review found
0 Critical, 0 Important and 0 new Minor issues; 8 findings remain deferred.
Six full module reports qualify normal, static and default-leak SAN
configurations: 75 methods with zero skips. All resource limits remain fixed.
Evidence: `build/benchmark-receipt-counts-20261128/`. Broader original tasks
remain open; item 1 stays excluded.

Task222 is merged and pushed as `da1be52`. All ten qualification gates pass:
six reports contain 75 methods with zero skips. Seven merged checks pass,
including four normal/static reports and 50 methods. All 4,135 inputs,
48 unchanged products and seven package members match qualified bytes. Prior
native/build/broad evidence remains retained by identity. All 117 stashes remain.
Five owned ledger files and four helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/benchmark-receipt-counts-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

## Task223 parallel lane payloads

The modeled parallel raw benchmark now tags each lane's first-stage data with
its index. Equal-width lanes therefore have distinct known histories. The scalar
control uses their ordered concatenation; opaque unknown captures, implicit
fills and the existing two capture stages are preserved. Maintained literal
[4,4] controls require parallel values 0,0,8,9 and a matched scalar capture 0x89.
An exchanged-getter negative rejects the wrong lane's data and preserves old
output; the old identical-payload fixture falsely accepted it.

The inherited equal-lane payload finding is resolved. Independent review found
0 Critical, 0 Important and 0 new Minor issues; 7 findings remain deferred.
Qualification covers three full modules, 54 methods without skips, full normal/
static matrices and sanitizer smoke: 195 positive rows plus three real historical
parent rejection controls. Replay limits stay at 45s/512MiB. No large sanitizer
matrix or speedup is claimed. Evidence: `build/parallel-lane-payloads-20261128/`.
Broader original tasks remain open; item 1 stays excluded.

Task223 is merged and pushed as `6345e54`. All ten qualification gates pass:
three reports contain 54 methods with zero skips. All 195 positive benchmark rows
and three actual historical parent controls pass. Five merged checks pass,
including two normal/static reports and 36 methods. All 4,135 inputs,
48 unchanged products and five package members match qualified bytes. Prior
native/build/broad evidence remains retained by identity. All 117 stashes remain.
Five owned ledger files and four helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/parallel-lane-payloads-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

## Task224 callback fixture receipt labels

Explicit-callback benchmark receipts now call the original dimensions
fixture_applies and fixture_operand_bits_per_apply. The four-group fixture
values stay intact across callback-free controls and expanded generated replay;
these fields no longer present those dimensions as actual work. All original
execution, endpoint, postcondition and exact replay checks remain intact. The
guide distinguishes current keys from archived Task153 keys and measurements.
A maintained regression checks all21real rows across64/256/1024targets.

The inherited callback fixture-label finding is resolved. Independent review found
0 Critical, 0 Important and 1 new Minor issue; 7 findings remain deferred.
Qualification covers three full modules,123methods/zero skips and63actual
benchmark rows on normal/static/default-leak SAN products. Current/current
controls establish receipt/replay behavior; no historical speedup is claimed.
Evidence: `build/callback-fixture-labels-20261128/`. Broader original tasks remain
open; item1 stays excluded.

The existing callback-execution driver has a 180s per-process timeout and no RSS
acceptance cap. Final peaks are 2.0245s/107256KiB normal,1.9244s/107344KiB static
and8.1866s/551452KiB sanitizer (about538.5MiB). These are measurements for the
unchanged workload, not a512MiB memory qualification or speedup. Other benchmarks'
limits remain unchanged. The maintained whole-driver test uses120s.

Task224 is merged and pushed as `eb84c39`. All seven qualification gates pass:
three reports contain 123 methods with zero skips, including 63 actual benchmark
rows. Five merged checks pass, including two normal/static reports and 82 methods.
All 4,135 inputs, 48 unchanged products and six package members match qualified bytes. Prior
native/build/broad evidence remains retained by identity. All 117 stashes remain.
Five owned ledger files and four helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/callback-fixture-labels-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

## Task225 review-note reconciliation

The Task224 normal and sanitizer wall-time summaries now use nearest rounding:
2.0245s and8.1866s. Raw metric receipts, RSS values and scope limits are unchanged.
The current tracker also reconciles five stale integration statements for
Tasks155/156/158 against their verified integration records and master ancestry.

Two older review notes describe contracts already satisfied by existing code:

- Task157's native test asserts serialized restored text equals its input in
  every round. Each resulting text is therefore already the same fixed point;
  carrying that output onward produces identical bytes. Three rounds still run
  parse/elaboration/property checks. No producer or test-loop repair is claimed.
- Task160's empty physical program emits only iPDLLevel and iProcsForModule
  headers, with no CSU, scan or Apply. This is an operation-free result. Stateful
  ordinary and raw attempts still reject and preserve the old output. Accepting
  the empty file establishes no opaque physical execution capability.

The rounding note is corrected and two existing-contract notes are closed by
review. Independent review found
0 Critical, 0 Important and 0 new Minor issues; 4 findings remain deferred.
Fresh evidence includes normal/SAN flatten suites, three opaque-child module
reports57methods/zero skips and nine direct normal/static/SAN CLI cases. All
4,135 inputs and48products remain unchanged. Evidence:
`build/review-note-reconciliation-20261128/`. Broader original tasks remain open;
item1 stays excluded.

Task225 is merged and pushed as `ce88307`. All ten qualification gates pass:
two native flatten suites, three reports/57methods without skips and nine direct
physical cases. Three merged identity/evidence/whitespace checks pass. All 4,135
inputs, 48 products and four package members match qualified bytes. Prior
native/build/broad evidence remains retained by identity. All 117 stashes remain.
Five owned ledger files and four helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain.
Evidence: `build/review-note-reconciliation-20261128/`. Broader original tasks remain
open; item 1 stays excluded.

## Task226 decimal limb boundary regression

The default native expression suite now checks the actual decimal growth cap.
10^315652 is accepted as an unsized1,048,574bit number with its known low zero
bits;10^315653 reaches the existing1,048,576bit growth guard and rejects. A
private disabled-guard mutant passes the old suite and fails the strengthened
suite specifically on the missing expected rejection. Production source stays
byte-identical; no cap, arithmetic behavior or dependency changes.

The inherited missing limb-growth regression is resolved. Independent review
found 0 Critical, 0 Important and 1 new Minor issue; 4 findings remain deferred.
Full normal and default-leak SAN expression suites pass. The same two Python
benchmark-harness methods run in both configurations (four executions); all
24 existing measured benchmark processes retain their checks. Affected format and strict C++17 checks pass; tidy passes on changed lines.
The full-file tidy check retains seven pre-existing missing-brace warnings,
confirmed identical on the parent revision. Only two expression-
test binaries change among48products;4,134of4,135inputs are unaffected. Near-cap
conversion remains quadratic; no speedup or general latency guarantee is claimed.
Evidence: `build/decimal-limb-boundary-20261128/`. Broader original tasks remain
open; item1 stays excluded.

Task226 is merged and pushed as `1e72101`. All thirteen scoped qualification
gates pass: two native expression suites, two Python harness methods in both
configurations (four executions) and 24 benchmark processes. Five merged checks
pass, including the copied qualified normal expression-test product, one native
suite and two harness methods with
12 benchmark processes. All 4,135 inputs, 48 products and four package members
match qualified bytes; only two test binaries changed and 46 products remain
unchanged. Full-file tidy retains seven proven pre-existing brace warnings;
changed-line tidy, format and strict C++17 pass. All 117 stashes remain. Five
owned ledger files and five helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain. Evidence:
`build/decimal-limb-boundary-20261128/`. Broader original tasks remain open;
item1 stays excluded.

## Task227 wide caller-mask receipts

The mixed-caller benchmark accepts --width, defaults to the original four-bit
fixture and reports actual word/operand geometry. Wider probes include a known
set bit above the old nibble, with exact actual spare-output notes and full word
widths checked through source/flat/generated replay. Custom grids execute a real
sanitizer control at their smallest requested target count. Default sampling
remains64; all24 parent/default fixture tuples remain byte-identical. Width2
rejects before rewriting receipts; width3 and a32bit/four-target grid are covered
by the maintained test. The mixed-alias fixture caller stays compatible.

The inherited width-measurement and harness-wording notes are resolved.
After one verified repair, the review disposition is 0 Critical, 0 Important
and 0 new Minor issues;
2 findings remain deferred.
Six full-module reports execute36distinct methods in three variants,108executions
with zero skips. Ten three-repeat grid reports contain570actual processes across
five widths and two current variants,including90real sanitizer rows. All retain
10s/512MiB acceptance and30s process limits. Larger discovery failures remain
visible; general wider optimization remains original item10. Task226's wording
now distinguishes two harness methods from four variant executions; receipts and
underlying evidence are unchanged. All4,135inputs/4,133unaffected and48unchanged
products are verified. Evidence: `build/wide-caller-receipts-20261129/`.
Broader original tasks remain open; item1 stays excluded.

Task227 review repair: one Important finding showed the driver could accept
truncated leading zeros in otherwise numerically correct64/128bit words. The
recorded grid already had correct actual widths. A new real-native corruption
control reproduces the false acceptance,then full-width p/spare word validation
rejects before receipt publication. The full mixed module now has20methods;
one review repair wave is qualified without a second review.

Task227 is merged and pushed as `9b0e5ae`. All twenty scoped gates pass,
including six module reports with36distinct methods/108executions, ten grids
with570measured processes/90realSAN rows, default24fixture comparisons and
source packaging. Seven merged checks pass,including four full-module reports
with72executions. All4,135inputs,48unchangedproducts and six package members
match qualified bytes;117stashes remain. Larger discovery failures retain their
original limits and payload provenance; general optimization remains item10.
Five owned ledger files and four helpers are archived; the completed branch is
retired and the reusable detached worktree and siblings remain. Evidence:
`build/wide-caller-receipts-20261129/`. Broader original tasks remain open;
item1 stays excluded.

## Task228 opaque annotation parser copies

Opaque child-history parsing now reads token views of the existing annotation,
retains current locale whitespace and copies an accepted mask once. Oversized
masks reject before payload copies; prefix/tags, exactly three fields, binary
alphabet, topology checks and the1,048,576bit limit remain unchanged. Node-name
lookup and file/Tcl allocations retain their existing behavior.

The actual parent normal generator makes six excess payload-sized allocations
for recognized rejected notes at both1,048,577 and4,194,304bits versus equal-size
inert-prefix controls. The repaired generator makes zero excess allocations.
Three fresh normal reports contain12actual processes under10s/512MiB, with
identical canonical output and real root observations in each pair. This is an
allocation result,not a measured global speedup or static/SAN allocation claim.

The inherited oversized-mask parser-copy finding is resolved. Final review
disposition is0Critical/0Important/1newMinor;2findings remain deferred.
The full repository check exits0 with228Python reports/3,593reported methods,
including five optional reference skips; a separate six-method reference run
passes with zero skips. All15native suites run normally in that check;15fresh
default-leak SAN native suites and six full SAN CLI modules/119methods pass.
Six relevant C++ quality checks,source build/install and packaging pass. All4,136inputs/4,133unaffected and48product identities are recorded.
Evidence: `build/opaque-annotation-copy-20261129/`. Broader original tasks stay
open; item1 remains excluded.

Task228 is merged and pushed as `459d0d7`. All33qualification gates pass,
including the full repository check(228Python reports/
3593reported methods,including5optional reference skips),
with all6reference methods passing in a separate restored pinned run;15normal/15default-leak SAN
native suites, six SAN CLI modules/119methods,six relevant quality checks and
source archive build/install. Three allocation reports contain12actual normal
processes and retain zero excess payload allocations at both measured sizes.
Nine merged checks pass,including one native suite,four CLI reports/108methods
and four allocation processes. All4,136inputs,48products and six package members
match qualified bytes;18products changed and117stashes remain.
Five owned ledger files and four helpers are archived;the task branch is retired
and reusable detached worktree/siblings preserved. Evidence:
`build/opaque-annotation-copy-20261129/`. Broader original tasks remain open;
item1 stays excluded.

## Task229 opaque custom-locale regression

A native test temporarily classifies `@` as whitespace and requires the opaque
history parser to return `client` / `child.local` and the literal `0b10xx0011`
mask. Scoped cleanup restores both C++ and C locales before destroying the
backing facet table, on success and assertion failure. Production source is
unchanged. A private producer pinned to the classic locale passes the old
harness but fails the strengthened harness on the new assertion, proving that
the test distinguishes the future regression noted in Task228 review.

The inherited custom-locale coverage finding is resolved. At this checkpoint,
the final review disposition was 0 Critical, 0 Important and 1 new Minor issue;
2 findings remained deferred. Both full opaque suites (normal and default-leak
SAN), three C++ quality checks, packaging, and identities for 4,136 inputs and
48 products pass. Only two opaque-test products change; 46 remain identical.
Task228's broader full/native/CLI/source-build and pinned-reference evidence is
retained through unchanged relevant inputs; none is relabelled fresh here.
Evidence: `build/opaque-locale-regression-20261129/`. Broader original tasks
remain open; coverage item 1 remains excluded.

Task229 is merged and pushed as `d4270fa`. All 11 scoped gates pass, including
both full native opaque suites, three C++ quality checks, source packaging and
control/source/product identities. The private classic-locale producer passes
the old harness and fails exactly the new assertion in the strengthened one;
production bytes remain unchanged. Four merged checks pass, including the
copied qualified normal test product and its full opaque suite. All 4,136
inputs, 48 products and four package members match qualified bytes; only two
test binaries change and 46 products remain identical. All 117 stashes remain.
Five owned ledger files and five helpers are archived; the task branch is
retired and the detached worktree and siblings are preserved. Evidence:
`build/opaque-locale-regression-20261129/`. Broader original tasks remain open;
coverage item 1 stays excluded.

## Task230 tracker count spacing

The Task229 verification counts now have spaces and plural unit labels. The
values match its qualification and merged-check receipts. Its formatting Minor
is resolved; the inherited Task152 TAP capture-sentinel finding remains
deferred. This documentation correction changes no code or product bytes.
Broader original tasks remain open; coverage item 1 stays excluded.

## Task231 capture marker inversion

The shared native bit inversion helper now complements only binary digits.
Unknown `x` and unobserved `?` markers survive inversion, so existing capture
completeness checks can still reject missing observations. All 22 production
call sites use the same inline value utility. Supported routes already supply
complete captures; this closes an internal invariant finding and introduces no
new PDL literal, topology or timing behavior.

The exact old-body relocation passes the full scheduler suite. A direct native
marker assertion fails against that old body and passes after the binary-only
change. The full repository check passes with 228 Python reports,
3593 reported methods and zero skips, including the pinned ANTLR reference.
All 15 native sanitizer suites and five full sanitizer CLI modules (68 methods)
pass with leak detection enabled. Nine C++ quality checks pass. Qualification
includes source archive build/install and exact comparison of six package members.

Two three-repeat raw-history grids retain 114 actual processes, outputs and
metrics within 10 seconds and 512 MiB per process. Parent controls use the
retained real pre-change normal generator; the opaque case retains the existing
parent-row omission. These measurements establish bounded compatibility, with
no global speedup claim. All 4,136 input identities, 4,133 unaffected inputs,
48 products and 117 stashes are checked. Evidence:
`build/capture-marker-inversion-20261129/`.

The inherited capture-sentinel finding is resolved. Final review disposition
is 0 Critical, 0 Important and 0 new Minor findings; 0 findings remain deferred. Broader original items 2–8 and 10–12 remain
open; coverage item 1 remains excluded.

Task231 is merged and pushed as `47335aa`. All 38 qualification gates pass:
the full repository check (228 Python reports, 3593 reported
methods, zero skips), 15 normal and 15 default-leak sanitizer native suites,
five sanitizer CLI suites with 68 methods, nine C++ quality checks and source
archive build/install. All 114 retained benchmark processes meet the unchanged
bounds of 10 seconds and 512 MiB. Nine merged checks pass, including
two native suites and four CLI reports with 70 method executions. At the merge, all 4,136
inputs, 48 products and six package members matched qualified bytes;
18 products changed and 117 stashes remain. Six helpers and five owned
ledger files are archived. The task branch is retired, with the reusable
detached worktree and sibling state preserved. Broader original items remain
open; coverage item 1 stays excluded.

## Task232 generic AccessLink source round-trip

Native flat export preserves generic controller identifiers, header comments and
every opaque payload byte while retaining logical names/scopes across repeated
instances, separate documents, copies and destroyed Designs. An AST/document
index shares source storage and survives restored synthetic scopes. No payload
interpretation, controller behavior, PDL route or metadata version is added.
Native binding still rejects generic controllers, and the default-model flat
exporter still rejects standard TAP links. These are current implementation
limits.

The old producer fails both new native and required-generic audit tests. The
repaired full native suite and 14 audit methods pass. Exactly 22 former generic
boundaries become required canonical identities: 1,054 canonical / 22 remaining
standard boundaries / 687 unchanged elaboration failures across 1,334 accepted
files and 1,763 effective modules. All prior 1,032 canonical records and original
elaboration failures retain their outcomes.

The full repository check passes with 228 Python reports,
3593 reported methods and zero skips, including the pinned ANTLR reference.
A test-only C++17 portability correction then passes strict compilation and
rebuilt normal/static flatten suites; unchanged production/Python results are
retained from that full run. All 15 leak-enabled sanitizer native suites,
14 sanitizer audit methods and
12 relevant C++ quality checks pass. Twelve actual measured native processes
(six whole flatten suites and six full-corpus batches) meet 10 seconds and
512 MiB. The flatten suites check exact 1 MiB, 4 MiB and 128-by-4-KiB payloads
through three chained rounds; static functionality is covered by make check.
The sanitizer corpus measurements use the existing 500 ms allocator-release
profile, retaining default quarantines, redzones, leak checks and UBSAN. The
default 5000 ms corpus run exits 0 with identical output but peaks at 597,344 KiB;
that memory-bound miss is retained separately and is not a qualified 512 MiB run.
No unsupported parent timing comparison or global speedup is claimed. Source
archive build/install and ten exact package members are part of qualification.
All 4,136 inputs / 4,130 unaffected and 48 product identities are recorded, with
117 stashes preserved. Evidence: `build/generic-access-link-export-20261129/`.

The final review recorded 0 Critical, 0 Important and 2 new Minor findings,
both deferred at the merge. No inherited review findings remained.
Broader original items remain open, including standard-link export and wider
source/vendor qualification. Coverage item 1 remains excluded.

Task232 is merged and pushed as `7855e2c`. All 48 qualification gates pass,
including the full repository check (228 Python reports,
3593 reported methods, zero skips), 15 normal and 15 default-leak
sanitizer native suites, 14 sanitizer audit methods, 12 quality checks and
source archive build/install. All 12 measured processes meet 10 seconds and
512 MiB. Seven merged checks pass: one native suite, 28 audit method executions
and the complete model corpus. At the merge, all 4,136 inputs, 48 products and
ten package members matched qualified bytes; 30 products changed.
Six helpers and five owned ledger files are archived, all 117 stashes remain,
and the merged branch is retired with the reusable detached worktree and
sibling state preserved. Generic source preservation qualifies 22 additional
models; it does not close the broader remaining source/vendor work or coverage
item 1, which stays excluded.

The follow-up closes both Task232 review findings. The separate-document
regression checks each payload inside its expected declaration, and the tracker
describes the retained rejection cases as implementation limits.

## Absolute waits on clock-independent DataRegisters

This increment advances item 5. Native generation preserves the exact
`iRunLoop -time` literal and its position when the modeled storage is
callback-free `DataRegister` storage and the network has no modeled test
clock, TAP, scan interface, or AccessLink. Clock fanout into non-clock
logic and held clock levels still fail the existing checks. General elapsed
time with clock-driven state remains open.

The positive CLI case was rejected by the previous generator and now passes
with both dynamic and static tools in five source/flat/generated/reset forms.
A native source/flat check loads and reads actual modeled register values
before and after the wait eligibility check. The test-clock case still rejects
without replacing existing output artifacts, as do read- and write-callback
cases. Injecting a scheduler reset at the wait causes the CLI test to fail
because it can no longer preserve the reserved register value. This increment
covers generation. Each generator variant passes 76
system-clock methods and 71 main CLI methods.

On x86-64 Linux with GCC 16.2.1 at `-O2`, six dynamic/static runs at each
size preserve 1,024 wait lines and match the parent no-wait output after
removing those lines. With 128 driven registers (9,122 ICL bytes), the
`/usr/bin/time` maxima are 0.20 s and 89,972 KiB. With 1,024 registers, three
driven (24,776 ICL bytes), the maxima are 0.12 s and 81,384 KiB. The parent
rejects the wait inputs. Driving all 1,024 registers hits the existing
primary-input solver limit even in the parent no-wait control.

## Modeled histories across invariant absolute waits

This increment advances item 6. Logical `--model_readback` accepts
`iRunLoop -time` only on the same invariant models as native generation.
The safety check runs before exposing new observations and checks held
resources at the wait. The wait preserves observation history and
accumulated miscompares without adding a register or clock event.

The CLI regression compares actual values against different expected values
through nonzero and zero waits, then checks the exact bitwise miscompares,
failure counts, and ordered status clear across source, flat, and generated
PDL replay. The native readback test checks that a wait-only query publishes
no new delta, and rejects unapplied operations and malformed durations.
Test-clock models and cycle waits still reject without replacing existing
output. General clock-driven histories and device transport remain open.

Six dynamic/static runs at each size retain 1,024 exact waits and the same
1,024 actual read values, with a failure count of two. On x86-64 Linux with
GCC 16.2.1 `-O2`, the `/usr/bin/time` maxima are 0.46 s and 126,644 KiB for
128 driven registers (9,122 ICL bytes), and 0.17 s and 118,260 KiB for 1,024
registers with three driven (24,776 ICL bytes). Each PDL input is 55,422 bytes.
The parent rejects both readback workloads at the first wait.

## Configured standard TAP corpus replay

This increment advances items 11 and 12. Nine standard TAP fixtures from the
default corpus have matching maintained BSDL and PDL. The configured check
binds those models on source input and verifies byte-identical generated PDL
and canonical flat ICL across original, flat, generated, and flat/generated
forms. The flat forms use their serialized TAP models without loading BSDL
again. Each case checks a specific payload read or write from its fixture.

The default model audit still reports 1,054 canonical round trips, 22 standard
TAP serialization boundaries, and 687 original elaboration failures. The
configured check qualifies nine of the 22 with explicit models. A tenth
matching case, `multiple_implicit.icl`, retains the missing explicit-reset
connectivity diagnostic. Twelve cases have no matching configured pair in
this check. Broader portable standard-link export and vendor equivalence
remain open.

## Modeled histories across standalone TCK waits

This increment advances items 5 and 6. Logical `--model_readback` replays
`iRunLoop` TCK edges on standalone modeled networks with an explicit scalar
root `ScanInterface`. It uses the generation path's cycle-count parsing,
pending-operation checks, and reserved-resource constraints. An idle
operation updates modeled state while preserving the previous applied read
and miscompare history until another read is applied.

Both generator variants pass the 18-method modeled scan readback suite.
The new regression observes the value rotate from 8 to 1 to 4 across zero,
one, and two cycles. It checks the preserved prior history, exact updated
miscompare mask and count, and canonical replay on source and flat ICL.
Removing only the readback idle edges leaves the observation stuck at 8 and
fails the regression. Unknown and overflowing counts, reserved changes,
system-clock histories, and unapplied operations preserve prior output.
The named-chain raw suite still rejects a timed raw history and preserves
the prior artifact.

Six processes at each tested width replay the maximum unsigned 64-bit
cycle count on a stable client, without iterating that many cycles.
They preserve the exact count in output and report one actual bit and
one miscompare. On x86-64 Linux with GCC 16.2.1 `-O2`, the
`/usr/bin/time` peaks were 0.06 s and 98,976 KiB for a 4-bit unit
(448 ICL bytes), and 0.10 s and 106,464 KiB for 65,536 bits (452 ICL bytes).
This increment covered standalone clients. The next increment covers bound TAPs.

## Modeled histories across bound TAP TCK waits

This increment advances items 5 and 6. Logical `--model_readback` uses the
existing common-phase TAP scheduler for `iRunLoop` TCK waits on bound models.
Positive waits require explicit reset and apply both TCK edges under the
existing reservation checks. Prior read and miscompare history remains
available until another read is applied.

The 18-method modeled TAP suite passes for both generator variants. A
BSDL-backed fixture rotates a register across one and two cycles, compares
the actual values and miscompare count, and preserves canonical source,
flat, and generated PDL replay. Unequal TAP lanes with shared and separate
TMS also preserve both payloads across three idle cycles. Missing reset,
reserved-value changes, and physical-PDL waits preserve prior output.

Six dynamic/static processes at each width preserve the maximum unsigned
64-bit cycle count and observe one mismatched bit on a stable bound TAP.
On x86-64 Linux with GCC 16.2.1 `-O2`, `/usr/bin/time` peaks were 0.13 s and
110,392 KiB for 8 bits (890 ICL bytes), and 0.16 s and 111,196 KiB for
128 bits (892 ICL bytes). The 65,536-bit workload reaches the scan-event
resource limit on the final read, including on the parent with the wait
removed. Named-chain, opaque, callback, and physical-PDL wait histories
remain open.

## Modeled histories across invariant system-clock waits

This increment advances items 5 and 6. Logical `--model_readback` accepts
`iClock` and relative `iRunLoop -sck` on declared routes in the same invariant
models that accept absolute waits. Readback resolves the clock from the
current modeled state and checks the prior clock selection, count, pending
operations, and reserved resources. A wait keeps the previous observations
and miscompare count without publishing a new observation.

Source, flat ICL, and generated PDL replay preserve the read values, masks,
and counts across a divided route and a zero-cycle wait. The native test
rejects a changed mux route after `iState` or applied `iWrite`. Removing
readback route invalidation makes that native test fail. An unchecked clock,
unknown count, and unapplied queue preserve the prior CLI output.

Six processes at each size retarget 17 cycles on a divide-by-three route
to 51 root cycles at every wait and preserve actual read value 9 and two
miscompares. In x86-64 Linux with GCC 16.2.1 `-O2`, `/usr/bin/time` peaks
were 0.07 s and 109,728 KiB for 1,024 waits (22,642 PDL bytes), and 0.16 s
and 129,412 KiB for 8,192 waits (180,338 PDL bytes). Both use 156 ICL bytes.
This increment covered declared routes. The next increment covers overrides.

## Modeled histories across invariant clock overrides

This increment advances items 5 and 6. Logical `--model_readback` applies
`iClockOverride` on the same invariant models that accept system-clock
waits. It uses generation's clock definition and routing engine. A wait
continues to use the source and ratio selected by the last `iClock` until
the clock is checked again. An override leaves observation history intact.

Source, flat ICL, and generated PDL give identical read values and failure
counts after changing the source and ratio, setting a local oscillator
period, and restoring the declared period. The native regression uses the
maximum cycle count to distinguish the original ratio from the overridden
one and rejects an invalid target. Omitting the readback override makes
the native regression fail.

Six processes at each size alternate divide-by-two and divide-by-three
routes and retain all expected root waits and the observed value 9 with
two miscompares. On x86-64 Linux with GCC 16.2.1 `-O2`, the `/usr/bin/time`
peaks were 0.11 s and 114,132 KiB for 1,024 overrides (87,654 PDL bytes), and
0.40 s and 163,856 KiB for 8,192 overrides (700,518 PDL bytes). Both use
177 ICL bytes. Stateful elapsed-time and physical-PDL histories remain open.

## Modeled scan histories with both clock types

This increment advances items 5 and 6. Logical `--model_readback` can
combine independent system-clock waits and TCK idle waits on explicit
scalar standalone clients and reset, bound TAPs with common idle phases.
A qualified SCK wait validates the current route and preserves scan state.
TCK waits still apply idle edges. The separate absolute-time topology check
retains its existing scope.

The standalone and BSDL-backed rotation tests recompute actual values and
miscompare counts on source and flat ICL, and check byte-identical generated
PDL replay. A relative wait leaves the observed value at 8, and TCK waits
advance it to 1 and 4. Inserting a TCK edge into SCK replay makes the
standalone regression fail. A clock routed into a TCK output, a scan model
with an absolute wait, and a mixed named-chain/scalar model preserve prior
output on rejection. The mixed fixture distinguishes the corrected
qualification rule from admission based on an unrelated scalar client.

Six dynamic/static processes for each topology and input size replay 127
or 1,023 pairs of waits and observe value 4 and one miscompare. On x86-64
Linux with GCC 16.2.1 `-O2`, the `/usr/bin/time` maxima at 1,023 pairs
(37,985 PDL bytes) were 0.10 s and 112,792 KiB for standalone (838 ICL bytes),
and 0.12 s and 113,292 KiB for bound TAP (762 ICL bytes).

## Modeled named-chain TCK waits

This increment advances items 5, 6, and 8. Fixed modeled standalone clients
with named chains use the same logical `--model_readback` TCK idle replay as
scalar clients. The scheduler applies each edge under the existing queue and
reservation checks. Previously applied register and raw histories remain
available until another access supplies a new observation.

The 21-method named-chain suite includes a two-lane model where one nested
register rotates from 8 to 1 to 4. Source and flat ICL report the actual
values and masks, and generated PDL replays byte for byte. A separate raw
test checks preserved history of both lanes before the next scan and exact
return values, mask, and count afterward. Absolute-time, relative system
clocks, opaque, callback, and physical-PDL wait histories remain outside
this qualification.

Six processes at each count preserve 127 or 1,023 TCK cycles and report
the rotated value 4 and one miscompare. On x86-64 Linux with GCC 16.2.1
`-O2`, the `/usr/bin/time` peaks are 0.08 s and 108,264 KiB for 127 cycles
(140 PDL bytes), and 0.11 s and 108,196 KiB for 1,023 cycles (141 PDL bytes).
Both use 1,005 ICL bytes.

## Modeled named-chain system-clock waits

This increment advances items 5, 6, and 8. Independent SCK routes are
available in logical modeled readback alongside TCK waits on fixed named
standalone chains. The same clock route, fanout, and count checks apply to
ordinary accesses and applied raw scans. Raw programs accept source, ratio,
and period overrides through the existing generator clock engine.

On source and flat ICL, seven cycles of a divided SCK become 21 root cycles
and preserve actual register value 8. The following TCK wait advances the
register, and generated PDL replays byte for byte. Named and scalar clients
can coexist. Between raw scans, a divider override and SCK wait preserve
each chain's previous observation and exact next return. Unsafe SCK fanout,
unapplied scans, and unsupported wait modes preserve prior output.

Six dynamic/static processes at each size preserve all 127 or 1,023 pairs
of waits and observe the rotated value 4 with one miscompare. On x86-64
Linux with GCC 16.2.1 `-O2`, the `/usr/bin/time` peaks were 0.08 s and
108,644 KiB at 127 pairs (4,961 PDL bytes), and 0.12 s and 113,388 KiB at
1,023 pairs (39,009 PDL bytes). Both use 1,068 ICL bytes.

## Implicit vector TMS forwarding

This increment advances item 11. A source-less `ToTMSPort` can forward one
local vector `TMSPort` of matching width. Bit positions follow declaration
order under IEEE 1687-2014 §6.4.6.16(b) and (c). Existing scalar broadcasts,
explicit sources, and ambiguity checks retain their established behavior.

Dynamic and static state tests drive known and unknown TMS values through
ascending and descending ranges at root and child scope. The observations
match on source and flat ICL, and flat serialization is byte-identical.
Width mismatch and multiple-owner controls reject. The native state,
netlist, flattening, and TAP checks pass, and the model-source and configured
TAP replay suites pass on both generator variants. The default corpus audit
reports 1,054 canonical models, 22 standard TAP serialization boundaries,
and 687 original elaboration failures.

Six dynamic/static runs at each width produce identical flat output from
implicit and explicit sources. On x86-64 Linux with GCC 16.2.1 `-O2`, peak
`/usr/bin/time` results for implicit sources were 0.04 s and 47,860 KiB at
16 bits (69 ICL bytes), and 0.04 s and 49,356 KiB at 65,536 bits (75 ICL bytes).

## Physical PDL TCK idle on a bound TAP

This increment advances items 5 and 6. Physical PDL accepts a literal TCK
wait on one bound TAP route. Positive counts replay actual TAP idle edges
after reset under the existing reservation and execution checks. Scan-load
fill follows the resulting modeled register state, as it does after exact
physical scan operations. Absolute and system-clock waits remain outside
physical replay.

The CLI checks cover plain physical output, modeled observation values and
miscompare counts, canonical flat input, generated-PDL replay, and rejection
of unsupported commands and routes. The native check attempts an idle edge
while holding TCK low. It observes rejection and unchanged register and pin
state before a separate successful wait.

Six dynamic/static runs of each scale case preserve the exact maximum 64-bit
cycle count and observe value 9 with two miscompares. On x86-64 Linux with
GCC 16.2.1 `-O2`, the `/usr/bin/time` peaks were 0.07 s and 102,472 KiB for
one wait (189 PDL bytes), and 0.13 s and 105,424 KiB for 1,024 waits
(35,994 PDL bytes). Both use 836 ICL bytes. The fixed-point path bounds
replay of stable state.

## Periodic standalone TCK replay

This increment advances items 5, 6, and 10. For a standalone TCK wait beyond
the normal edge budget, the scheduler looks for a repeat at exponentially
spaced checkpoints. A repeat requires identical modeled state and scan fill.
The verified edges already met the reservation checks. The scheduler skips
whole repetitions and applies the remaining cycles under the original
edge, work, and time limits.

CLI tests recompute the actual four-state rotation on source and flat ICL
for two maximum-range counts and check byte-identical generated replay.
A native three-state example verifies two different remainders across
successive waits. A held value rejects an edge, and a 4,097-bit rotation
preserves both the pattern and debug artifacts on budget exhaustion.

Six dynamic/static runs per input retain an exact maximum-count wait and
observe a single moved bit and one miscompare. On x86-64 Linux with
GCC 16.2.1 `-O2`, peak `/usr/bin/time` results were 0.06 s and 107,532 KiB
for 4 bits (823 ICL bytes), and 0.13 s and 114,708 KiB for 4,096 bits
(843 ICL bytes). Comparable 15-cycle runs peaked at 0.06 s and 107,660 KiB,
and 0.12 s and 114,836 KiB, respectively.

## Periodic bound TAP TCK replay

This increment advances items 5, 6, and 10. A long wait on a bound model
can use periodic replay when all controllers start in definite Run-Test/Idle.
Low TMS and unchanged reset inputs preserve the controller phase and
active instruction. After each complete cycle, the repeat comparison checks
modeled register state and scan fill before skipping complete periods. The original edge,
work, time, and reservation checks still apply.

The native state test checks an unknown power-up phase, entry into idle
with low TMS after reset, and departure from idle on the next scan
transition. Source and flat ICL observe the exact register phase after two
maximum-range waits, retain prior read history, and produce byte-identical
generated replay.

Six dynamic/static runs per width retain an exact maximum-count wait and
observe the moved bit and one miscompare. On x86-64 Linux with GCC 16.2.1
`-O2`, the `/usr/bin/time` peaks were 0.10 s and 111,600 KiB for 4 bits
(747 ICL bytes), and 0.09 s and 111,652 KiB for 128 bits (759 ICL bytes).
The 15-cycle controls peaked at 0.08 s and 111,524 KiB for 4 bits and
0.12 s and 111,656 KiB for 128 bits.

## Direct system-clock waits in physical PDL

This increment advances items 5 and 6. Physical generation and modeled readback
validate `iClock` on a direct root ClockPort bit on one bound TAP route. After
that declaration, `iRunLoop count -sck clock` uses the existing clock fanout and
reservation checks. The root clock stays at a one-to-one count and the model
keeps its scan state and previous observations. Derived clocks, clock
overrides, absolute time, and multiple TAP routes remain outside this scope.

Source and flat models both observe exact scan values, miscompare masks and
counts before and after interleaved SCK and TCK waits. Generated replay is
byte-identical. Unchecked clock targets, derived clocks, unsafe fanout, and
unsupported physical routes still reject.

Six plain physical runs across both builds per wait count reproduced the exact
prior scan text plus a direct clock declaration and wait. On x86-64 Linux with
GCC 16.2.1 `-O2`, `/usr/bin/time` peaks were 0.04 s and 69,592 KiB for three
cycles and 0.05 s and 69,516 KiB at `UINT64_MAX`. The input model was 1,004 ICL
bytes, the input PDL was 583 and 602 bytes, and the corresponding output was
942 and 961 bytes.

## Long TCK rotations within the edge budget

This increment advances items 5, 6, and 10. The scheduler retains the first
completed idle cycle alongside its advancing checkpoint. Both compare the
complete modeled state and scan fill. The first detects long rotations that
start immediately, and the advancing checkpoint detects periodic behavior
entered after a transient. A 3,072-bit one-hot rotation now proves a repeat
and replays its exact maximum-count remainder in 4,095 modeled cycles under
the existing budget. The 4,097-bit budget-rejection checks still pass.

Original and flat ICL reproduce the same moved bit and one miscompare as a
1,023-cycle control. Generated replay is byte-identical apart from the wait
count when compared with the control.

Six dynamic/static runs per input on x86-64 Linux with GCC 16.2.1 `-O2`
measured a peak of 0.24 s and 113,916 KiB for the successful maximum wait
(828 ICL bytes, 156 input PDL bytes, 3,267 output bytes). The corresponding
baseline rejects at the edge limit. The 1,023-cycle control (140 input PDL
bytes, 3,251 output bytes) peaks at 0.13 s and 113,916 KiB on the candidate
and 0.11 s and 110,116 KiB on the baseline.

## Invariant absolute waits with an unused TCK input

This increment advances items 5 and 6. An unused TCK input can coexist with
callback-free DataRegisters during a logical absolute wait. Scan-driven data
updates require a ScanRegister event, and the shared fanout checks reject
test clocks that feed data, controls, resets, or routed clock outputs in this
model. Existing forwarding, held-clock, TAP, interface, and callback guards
still apply. IEEE 1687-2014 §7.9.17, printed pages 175–176, allows clocks to
free-run during the wait. This implementation preserves the elapsed-time
literal without assuming a period or simulating those clock edges.

Generation preserves duration and order through source, flat, generated, and
local-reset replay. Modeled readback retains actual data, miscompare masks,
and cleared status. Tests also verify atomic rejection when the test clock
is forwarded through either test-clock or system-clock output ports.

Six runs per input across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
produced byte-identical patterns with the unused TCK and without it. Peaks
for the 4-bit, one-wait input (212 ICL bytes, 237 PDL bytes) were 0.08 s and
113,444 KiB. Peaks for 1,024 total storage bits with 128 waits (247 ICL bytes,
3,031 PDL bytes) were 0.08 s and 113,640 KiB. The matching no-TCK controls
peaked at 0.08 s and 109,048 KiB, and at 0.11 s and 109,168 KiB. The second
workload drives four bits and adds 1,020 passive storage bits. A separate
1,024-bit active-write probe reached the existing primary solver limit
before its first wait.

## Phase-preserving forwarded clocks in physical PDL

This increment advances items 5 and 6. A physical `iClock` can check a
forwarded clock rooted in an external ClockPort when the applied route
preserves phase and runs at a one-to-one ratio. The wait checks the current
route against the earlier clock snapshot and emits the same root cycle count.
The scheduler leaves TCK unchanged during these modeled SCK waits.

Source, flat, and generated PDL agree on retained scan data, miscompare masks,
and status. Interleaving an explicit TCK wait preserves its position and count.
A changed inversion or phase origin between the check and wait fails
atomically even when root and frequency are unchanged. Frequency conversion
and oscillator roots remain outside this qualification, including routes whose
intermediate frequency conversions cancel to one-to-one.

Six plain physical runs across both builds for each input reproduce the exact
direct-root pattern at `UINT64_MAX`. On x86-64 Linux with GCC 16.2.1 `-O2`,
`/usr/bin/time` peaks for one forwarding stage were 0.05 s and 68,540 KiB,
and for 256 stages were 0.04 s and 70,352 KiB. Direct-root controls on the same
models peaked at 0.04 s and 68,668 KiB, and 0.04 s and 70,308 KiB. The ICL
inputs were 924 and 18,627 bytes. The forwarded and direct PDLs were 184 and
178 bytes, with identical 282-byte output.

## Fixed-route reads after wide primary writes

This increment advances items 6 and 10. For a read-only primary group with
fixed observation routes and modeled DataRegister writes, the scheduler
tries its existing no-drive frame first. A feasible frame has zero data
deviation and zero drives. Disabled routes and other infeasible no-drive
frames fall back to the normal search. Ownership, comparison, event, and
resource checks still apply.

A logical 1,024-bit write followed by a single-bit read now replays through
source, flat, and generated forms. The regression checks the complete pin
payload, exact PDL comparison, actual value, and mismatch count. The parent
fails during the read. Independent probes also check a disabled sole route
and addressed reads that need separate observation frames.

Six runs per row across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
used `/usr/bin/time`. The PDL inputs contain 137 bytes for a logical
register write and 153 bytes for explicit pin writes. The parent rejects
the three wide workloads at the solver limit and preserves the prior output.

| Workload | Candidate peak time and RSS | ICL bytes | Output bytes |
|---|---|---:|---:|
| 512-bit logical write | 0.53 s and 156,900 KiB | 192 | 712 |
| 1,024-bit logical write | 2.51 s and 280,160 KiB | 195 | 1,224 |
| 1,024-bit explicit pin write | 0.06 s and 113,212 KiB | 195 | 1,224 |
| 2,048-bit explicit pin write | 0.08 s and 114,748 KiB | 195 | 2,248 |

The 512-bit parent control produces identical output and peaks at 1.94 s
and 154,324 KiB. A 2,048-bit logical write still reaches the solver limit
before its read at this checkpoint. See the next qualification below.

## Exact single-frame DataRegister write costs

This increment advances items 4 and 10. With one primary frame, a fully known
final goal fixes the load whenever the DataRegister write is enabled. An
inactive write has zero data-deviation cost. The scheduler supplies the exact
load to the existing cost compression in this case. Hard constraints, cost
priorities, and the solver budgets are unchanged. Unresolved goal bits,
feedback, data-dependent resets, and multi-frame plans keep their symbolic
costs.

The 2,048-bit logical write completes with the exact emitted pin payload,
single-bit comparison, and actual read history on source and flat ICL and
generated PDL. The parent fails before the read. The two successful smaller
workloads produce byte-identical parent and candidate output.

Six runs per row across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
used `/usr/bin/time`. Each input contains 137 PDL bytes.

| Logical write | Parent peak time and RSS | Candidate peak time and RSS | ICL bytes | Output bytes |
|---|---|---|---:|---:|
| 512 bits | 0.50 s and 153,044 KiB | 0.17 s and 125,972 KiB | 192 | 712 |
| 1,024 bits | 2.35 s and 276,332 KiB | 0.55 s and 156,444 KiB | 195 | 1,224 |
| 2,048 bits | 2.07 s and 295,360 KiB, rejected | 2.36 s and 279,052 KiB | 195 | 2,248 |

## Required primary pin values for direct logical writes

This increment advances items 4 and 10. One primary frame writing a changed,
fully known DataRegister goal must load that value when the reset is static
and inactive. For a direct whole-port source in declared order, the write
must drive the primary input if its existing value differs from the required
load. The scheduler supplies the proved pin value to its existing fixed-pin
path. Other pin choices, reservation constraints, and concrete replay remain
in the solver. Reordered sources and multi-frame plans keep the general path.

The regression reaches 4,095 data bits plus one enable bit under the existing
4,096-primary-bit budget. Source and flat models recompute the same actual
read data and mismatch count, and generated replay preserves the exact pin
payload. The reversed-source regression checks the required bit order.
At this checkpoint, a held pin that already supplies the load still uses
the general path. See the following qualification.

Six runs per row across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
used `/usr/bin/time` with 195 ICL bytes and 137 PDL bytes per run. The
successful smaller cases produce byte-identical parent and candidate output.

| Logical write | Parent peak time and RSS | Candidate peak time and RSS | Output bytes |
|---|---|---|---:|
| 1,024 bits | 0.58 s and 152,552 KiB | 0.09 s and 113,368 KiB | 1,224 |
| 2,048 bits | 2.39 s and 275,200 KiB | 0.09 s and 114,868 KiB | 2,248 |
| 3,072 bits | 2.09 s and 383,332 KiB, rejected | 0.10 s and 116,520 KiB | 3,272 |
| 4,095 bits | 2.07 s and 295,832 KiB, rejected | 0.12 s and 118,312 KiB | 4,295 |

## Wide logical writes with held primary data

This increment advances items 7 and 10. A one-frame logical write can reuse
an already-matching primary data pin. When the frame drives the pin, the
direct load proof fixes its payload. When the frame leaves it undriven, the
raw drive bits have zero minimum deviation. The solver retains both event
choices and applies the existing conditional cost compression, reservation
constraints, and concrete replay. The existing primary-input cap is unchanged.

Generated enable-only PDL first tries the one requested pin. The solver
accepts that frame only when it satisfies the existing constraints and no
data-deviation objective takes priority. If the data is unknown or another
drive is required, the ordinary search prepares the additional pins.
An unrelated trigger retains data-deviation priority and emits the same
enable adjustment as the parent in both builds.

At the input ceiling, a 4,095-bit held data pin with a separately driven
enable needs only the enable write. A 4,096-bit held data pin with no other
primary input needs a same-value data drive to trigger the update. Both cases
check the exact drives, comparison, actual value, and status on source, flat,
and generated replay. The parent reaches the solver limit in both cases.

Six runs per row across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
used `/usr/bin/time`. The 128-bit control produces byte-identical output on
the parent and candidate. The parent rejected both larger cases and kept
the previous output.

| Held-data case | Parent peak time and RSS | Candidate peak time and RSS | ICL / PDL / output bytes |
|---|---|---|---:|
| 128 bits with enable | 0.17 s and 110,404 KiB | 0.12 s and 109,316 KiB | 189 / 158 / 324 |
| 4,095 bits with enable | 2.08 s and 156,960 KiB, rejected | 0.14 s and 114,888 KiB | 192 / 158 / 4,291 |
| 4,096 bits, sole data drive | 2.08 s and 289,604 KiB, rejected | 0.13 s and 114,888 KiB | 151 / 141 / 8,367 |

## Wide logical writes through reordered primary inputs

This increment advances item 10. The exact one-frame load proof now maps
a fully specified DataRegister word back to the declared order of its
whole primary input. Every position must occur once. Inverted source bits
are complemented in the inferred pin value. The solver compares that
value to the current pin before deciding whether a drive is required.
The existing scope and resource limits still apply.

The 4,095-bit reversed and inverted-reversed source cases verify the full
pin payload and actual single-bit readback through source, flat ICL, and
generated PDL. Held versions emit only the enable drive. A repeated source
keeps the general solver and preserves the held bit outside its mapping.

Six runs per row across both builds on x86-64 Linux with GCC 16.2.1 `-O2`
used `/usr/bin/time`. The 128-bit control produces byte-identical output on
the parent and candidate. The parent reached the primary-input solver limit
on all 4,095-bit runs and preserved the previous output. The candidate
produced byte-identical output across both builds for each case.

| Reordered data case | Parent peak time and RSS | Candidate peak time and RSS | ICL / PDL / candidate output bytes |
|---|---|---|---:|
| 128 bits, driven | 0.11 s and 111,208 KiB | 0.06 s and 111,020 KiB | 198 / 114 / 306 |
| 4,095 bits, driven | 2.09 s and 369,208 KiB, rejected | 0.45 s and 120,896 KiB | 202 / 114 / 4,273 |
| 4,095 bits, held | 2.45 s and 227,204 KiB, rejected | 0.44 s and 120,900 KiB | 202 / 4,254 / 4,291 |
| 4,095 bits, inverted and held | 2.47 s and 243,492 KiB, rejected | 0.84 s and 122,224 KiB | 203 / 4,254 / 4,291 |
