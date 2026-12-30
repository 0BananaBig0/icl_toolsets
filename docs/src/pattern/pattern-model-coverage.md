# Pattern generator model coverage

`icl-pattern-generation` elaborates hierarchical ICL and executes PDL against
an experimental hardware model. It uses the ICL parser's AST and declaration
index and the separate PDL parser's document tree. Formatting and language
server analysis do not execute Tcl. ICL syntax acceptance, default elaboration,
canonical flat replay, modeled observations, and pin-level replay are distinct
checks. [Generator user guide](pattern-generation.md) · [Project requirements](../../requirements.md)

## Current evidence and remaining work

| Area | Supported model and execution | Boundary |
| --- | --- | --- |
| [PDL bit indices](pattern-generation.md#pdl-bit-indices) | Mixed decimal, hexadecimal and binary endpoints select the same bits in clock checks, overrides, reservations, register operations, callbacks and readback. [Paired programs](../../../tests/src/pattern/test_pattern_values.py) check the emitted operations and replay. | Unknown digits, overflow and undeclared bits fail. Index support alone establishes no physical timing or ownership behavior. |
| Versioned PDL | [Strict source checks](pattern-generation.md#ieee-generator-checks) cover reset placement, literal list operands, static procedure effects and explicit widths in level-0 libraries. | One declaration can govern several files. Entirely unversioned fragments keep runtime checks. Strict output uses a versioned level-0 procedure. Static acceptance of an unused procedure cannot establish its hardware behavior. |
| Language and elaboration | Ordered inputs, namespaces (including explicit root qualification), parameter specialization, ascending and descending ranges, aliases, enums, expressions, and disjoint vector-port declarations that retain each segment's type, attributes, and connections. | Flat export restores typed terminal and source-scope checks. Supported hardware references cross hierarchy through a child's output ports. PDL can name deeper aliases. |
| Muxes and addressing | Width inference for omitted-width DataMuxes, typed address/control contributors, inferred address lengths, OneHotDataGroup, and primary, serial, or mixed DataRegister access. The runtime preserves unknown values and checks whether active rows determine the requested bits. | Addressed accesses still need a provable contributor, compatible control domain, and complete event path. |
| Scan storage and controls | Separate shift and update storage, capture from the declared source, reset and phase transitions, inferred/explicit ScanInterfaces, indexed lanes, and SIB preparation. Qualified standalone groups use common phase and clock pins, disjoint storage, and provable selection. Fixed interface-free fanout can share a serial input or shifted storage, including a [fixed mux return](../../../tests/src/pattern/test_fixed_scan_fanout.py). | General overlapping or dynamic shared routes and independently gated controls need event and ownership proofs. Missing capture sources yield unknown observations. |
| [Hidden scan storage](pattern-generation.md#hidden-serial-storage-events) | Partial and multiple holds, split assignments, raw refresh, mixed operations and end states. [Client and TAP checks](../../tests/src/pattern/model-verification.md#reserved-scan-scheduling) cover unequal lanes, sparse and dense capture overlap, wide writes and generated replay. | The search bounds capture projections and alternative depths. Raw and physical counts stay exact. [Shared TDI](pattern-generation.md#share-one-tdi-across-independent-taps) supports nested and paired selectors, several registers per fixed path, unequal or inverted lanes, independent shift clocks between common capture and update (including two direct paths after selector setup and one hidden register per path with known reserved bits and optional fill for unknown, unreserved data), compatible batches of dependent reads, grouped aliases and delayed restoration on idle peers. |
| TAPs | Bound 1149.1 AccessLinks, supported Tessent-exported TAP hierarchies, explicit IR transactions, modeled built-in and instrument DRs, ordered board access, and cascaded or intermediate returns. Qualified isolated TAPs support common-edge and independent clock profiles, and qualified grouped IR/DR operations use separate TMS pins when their phases differ. [Short parallel schedules](../../tests/tessent-ijtag-access.md#contended-multi-tap-runs) can use a cost proof before joint optimization. | BSDL and child connectivity are required for unbound standard AccessLinks. Multiple TAPs require explicit reset provenance. Generic AccessLink source round-trips, with controller behavior left to the implementation. |
| Logical raw scans | Scalar root and child scans, exact-width named chains with [literal or fully covered identical mux returns](../../../tests/src/pattern/test_modeled_parallel_raw.py), bounded raw merges, static aliases and inversion, held binary SIB/mux selection, and qualified nested one-hot returns. [Fixed-width opaque leaves](pattern-generation.md#select-an-opaque-leaf-through-a-one-hot-return) support parent preparation and serial calls that change the selected root length. | Routing and length must be proved at apply time. Opaque capture remains unknown. Explicit input and stable or default fill still determine what shifts into a supported opaque interval. Overlapping routes, variable leaf widths and general parallel opaque routes remain open. |
| Concrete replay and STIL | Exact IR/DR scans and qualified register applies on bound or recognized TAP models. A single physical apply can prepare the instruction and perform one exact raw DR scan on the same TAP. STIL captures pin timing, cared TDO strobes, clocked reset, pattern-set cleanup, and supported multi-TAP cascades and board profiles. | Use separate physical applies for raw scans on different named TAPs. Timed cascades must preserve controller state at every active edge. Deployment requires the target tester pin map, DUT timing, and tester capabilities. |
| Clock and reset events | Counted TCK waits, root-relative system-clock waits, supported typed/differential/forwarded clocks, clock source and period overrides, modeled oscillator periods, and qualified derived TCK paths. Absolute waits support clock-invariant models, [a single standalone client TCK](pattern-generation.md#elapsed-waits-on-a-standalone-scan-client) and explicitly timed TAP cases, including isolated unequal-period domains and capture-only links whose allowed edge orders agree. [Selected updates](../../../tests/src/pattern/test_multiple_tap_scheduling.py) retain DataRegister fills and check transient reservations. | Reconvergent or order-dependent events, general clock-dependent histories, and external waveform effects remain open. |
| DataRegister callbacks | Typed callback declarations and arguments, explicit procedure execution, mixed ordinary/callback queue entries and aliases, and ordered merge fallback. [Expanded logical callbacks](../../../tests/src/pattern/test_callback_endpoint_readback.py) can wait on a bound client or TAP while abstract storage stays masked. Inferred write prerequisites can traverse qualified transparent data paths and DataMux routes with fully determined selected bits, including some partial selectors and masked loads. Nested logic can fix selectors through tied operands, controlling AND or OR inputs, and known comparison mismatches. | Callback declarations do not supply actual device data. General symbolic, serial and cyclic dependencies and physical callback replay remain open. |
| Resource ownership and lifecycle | Bit-scoped takes over registers, ports and instance members, scoped release, persistent reservations, end-state cleanup, named pattern sets, and registered setup/end calls. Reset, merged scheduling, and timed replay check active reservations. | Restoration uses available initial or reset knowledge and the owned resources. Wider clock/scan assignment, frequency and shared-resource combinations still need qualification. |
| Scheduling | Dependency-guided reset and select planning, shared frames and address prerequisites, partial writes, bounded explicit simultaneous groups, and supported `iMerge` batching or serial fallback. Concrete replay validates route, updates, end-state and emitted operations. The [704-branch merge](../../tests/tessent-ijtag-access.md#reserved-sparse-merge) checks a closed reservation, a two-cycle wait, three scans and both replays. | Bounds or solver limits can prevent completion. Global minimality is outside the current guarantees. |
| Local-reset rewriting | Source-preserving releases through writable primary pin slices, ScanRegister and DataRegister controls. [Caller tests](../../../tests/src/pattern/test_icl_pattern_generation_main.py) check both polarities, pin before register, repeated access, pending comparisons, partial same-target releases under reservation and report locations. Rewritten input is replayed before publication. | An unreachable release, locked resource, internal reassertion, or unprovable caller/cleanup boundary can reject the request. |
| Pending operations | [Ordered calls](../../../tests/src/pattern/pattern_runtime_test.cc) retain prefix, clock and original command across a procedure replacement. Joined and split input produce the same pattern. Invalid deferred read and write operands identify the old call and the later apply. | Later calls use the replacement. Each definition must still parse. |

The [finite event checks](remaining-work.md#scan-topology-and-controller-events)
cover fixed shared storage, unequal disjoint raw lanes and transient
feedback through two reset sinks. The [indexed clock check](remaining-work.md#indexed-clock-and-resource-operations)
tracks wait counts before and after release through a forwarded port.
These checks use modeled observations. The [feedback regression](../../tests/tessent-ijtag-access.md#wait-and-replay-controls)
also checks two distinct edge orders and refuses an ambiguous simultaneous
update without replacing the previous pattern.

The [Tessent 2026.2 results](../../tests/tessent-goldens.md#modeled-ijtag-controls)
cover primary reads through 4,096 bits, selected writes, named scan chains,
a bound TAP and a counted client wait. A [second set of controls](../../tests/tessent-goldens.md#binding-and-timing-controls)
covers separate scan selects, capture policy, an isolated BSDL entity
and a timed client. Separate physical replay preserves four ordered
applies on a two-chip board and on [two bound TAPs](../../tests/tessent-ijtag-access.md#bound-tap-replay).
The [unresolved comparisons](../../tests/tessent-ijtag-access.md#live-tessent-comparisons-on-2026-12-20)
include callbacks, unnamed shared returns and several AccessLinks in one
top. No device behavior follows from these PDL results.

Use the [remaining acceptance requirements](remaining-work.md) to plan additional
coverage and the [reference manual](pattern-retargeting-references.md) to reproduce
IEEE checks, Tessent comparisons and local model tests.

## Logical and physical readback

The default generator produces patterns and retains its basic status contract.
Use `--model_readback` for actual values predicted by supported models. In
logical PDL, an ordinary read records the requested target and its requested
bit positions even if scheduling observes another signal on the chosen route.
Unrequested history is preserved and never-observed bits remain X. Exact raw
and physical replay keep their own comparison masks and instruction capture
checks.

The modeled paths include qualified primary I/O, DataRegisters, ScanRegisters,
bound TAP registers, raw interfaces and named chains, and selected callback
endpoint observations. The last observation and its mask can survive supported
clock waits and subsequent accesses to other targets. Status counts cared
miscompares and has a known zero before any cared comparisons. Reset, clears,
and overlapping reads must obey the PDL scope and operation boundaries. Live
history requires a device transport that provides synchronized physical samples.
[Ordinary read regression](../../../tests/src/pattern/test_ordinary_read_scope.py) · [Modeled TAP and raw readback regression](../../../tests/src/pattern/test_modeled_raw_readback.py)

## BSDL and TAP behavior

The BSDL metadata reader accepts case-insensitive instruction/register names,
repeated opcode descriptions, implied standard register associations, shared
register widths, and supported IR/IDCODE/USERCODE capture alternatives. ICL
identifiers remain case-sensitive. A capture alternative contributes only the
bits guaranteed across its declared values. For compatible aliases of an
opcode, the model combines cared constraints and rejects contradictory values.
It leaves unresolved reset opcode bits unknown.

The modeled BYPASS DR captures zero. Unassigned binary opcodes use BYPASS. A
declared private instruction with an unspecified route remains unknown and
requires a supplied AccessLink route for raw access. The metadata model covers
the supported TAP datapaths and reset behavior. Boundary cells and arbitrary
VHDL/BSDL constructs require additional models. [IEEE 1149.1 TAP timing](pattern-retargeting-references.md#native-tap-controller-timing) · [BSDL variant comparison](pattern-retargeting-references.md#bsdl-register-and-opcode-variants)

## IEEE source interpretation

The IEEE 1687-2014 clauses most relevant to elaboration and generation are
§§6.3.8 and 6.3.10–12 for values, ranges, concatenations and arithmetic,
§§6.4.7–17 and 6.5.2–4 for instances, hardware functions, aliases and
specialization, §§6.7–8 for implicit connections and active controls, and
§§7–8 for PDL. The project records where a printed example or vendor behavior
needs separate treatment.

- Arithmetic follows the right-recursive productions. Logic expression
  precedence follows the grammar and operands of equal precedence associate
  left to right per the prose of §6.4.10. Tests use explicit grouping where
  the printed logic examples are ambiguous.
- The parser preserves [repeated properties](../../tests/src/ieee1687-review.md#repeated-icl-properties).
  Elaboration rejects multiple `Source` items on one `ToTMSPort` and multiple
  `DefaultLoadValue` items on one interface or chain, even for identical values.
  Each chain can have its own default. Repetitions in unused modules do
  not prevent generation.
- The [Tessent conditional](../../tests/src/ieee1687-review.md#conditional-expressions)
  uses one bit for the selector and each alternative. Both alternatives are
  evaluated. An unknown selector gives X even when the alternatives agree.
  This conservative choice prevents a write from relying on an unknown
  enable. Generation rejects significant truncation in either alternative.
  Flat ICL preserves the grouping for replay.
- IEEE 1687-2014 §6.3.12(m) prohibits inversion of unsized elements. The
  model diagnoses these elements before applying the target width, including
  when two inversions cancel. §6.3.11 includes a conflicting known-width
  example that is accepted by Tessent 2026.2.
  [Source literal comparison](pattern-retargeting-references.md#sized-and-unsized-source-inversion)
- A direct ScanOutPort sourced from a ScanRegister uses the register's
  rightmost declared index, for either range direction. The maintained tests
  compare both endpoint directions and the alternative of a scan mux.
  [WarpTAP endpoint comparison](pattern-retargeting-references.md#warptap-scan-output-endpoints)
- Inferred reset uses the unique parent ResetPort, then the unique child
  ToResetPort, then implicit Global Reset. Explicit connections take
  precedence, inferred wires account for polarity, and ambiguity is an
  error. Registers without ResetValue have no implied reset association.
  TRST can use asynchronous Global Reset. TMS requires its actual source.
  [Source-terminal comparisons](pattern-retargeting-references.md#source-terminals-and-oscillator-comparisons)
- Standard TAP examples with unprovided external BSDL establish syntax and
  binding prerequisites. The configured corpus verifies executable cases
  with supplied metadata. [Configured corpus replay](pattern-retargeting-references.md#configured-standard-tap-corpus-replay)

### Generator checks against IEEE 1687-2014

The checks below cover specific inputs. The baseline was `197c17fa`.
For successful logical examples, compare the generated PDL with both the
original program on the flat model and the generated program on the original
model. Re-exporting the flat model must preserve its bytes. Retain the BSDL,
top module, file order and options on replay.

| Clause | Evidence and limits |
| --- | --- |
| 6.4.9(o) | [Dependent selection](../../../tests/src/pattern/test_pattern_netlist.py) rejects a target disabled by two invariant bits in either declaration order on source and flat ICL. A controllable first bit permits a two-apply write. A separate 24-case enumeration checks equal and complementary copies within a single vector. [Proof limits](pattern-generation.md#strict-icl-bindings) leave unproved bits free. |
| 7.9.11(c), 7.9.10(c) | In [write options](../../../tests/src/pattern/test_write_value_options.py), two instances bind the same enum label to 10 and 01. The label unique to the second table is rejected against the first. The same target distinction applies to expected reads. |
| 6.4.9(w–x), 7.9.4(a), 7.9.7(a) | [Callback execution](../../../tests/src/pattern/test_callback_execution.py) distinguishes root module `Chains` with procedure namespace `api` from module `Chains::api`. An explicit root selects the former even when the latter is a nearer ancestor. A sibling cannot supply the callback. |
| 6.4.12(c) | At selector 10, rows `1x → 0` and `10 → 1` give 0 in this order and 1 in reverse. A later unreachable alternative cannot introduce an unknown value or a callback conflict. [Concrete reads](../../../tests/src/pattern/test_modeled_data_readback.py), [symbolic consensus](../../../tests/src/pattern/pattern_symbolic_test.cc) and [callback routing](../../../tests/src/pattern/test_downstream_write_callbacks.py) check these effects. Flat ICL retains all original rows. |
| 6.4.6.8(d) | [Nested shift checks](../../../tests/src/pattern/test_model_source_audit.py) trace literal drives through scalar `ShiftEnPort` and `DataInPort` bindings. High at the output stops elaboration. Inverting zero gives the same diagnostic. Inverting one allows generation. |
| 6.4.6.4(b), 6.4.6.5(b), 6.4.6.9(d), 6.4.6.10(d) | Swapping the selector codes of the enable and zero legs reversed the required primary drive for direct and forwarded controls. With modeled readback, capture gave 1010 against expected 0101 and a separate output observed 1001 after update. See [client control models](../../../tests/src/pattern/test_client_scan_controls.py). |
| 6.4.6.13(e–f), 6.4.6.14(h–i) | A forced-active alternate leg required the normal reset source for a successful write. At TRST assertion a connected active-low path cleared 90 to 0. A disconnected path retained 90. See [open routing checks](remaining-work.md#scan-topology-and-controller-events). |
| 7.9.9(d), 7.9.12(h), 7.9.17(c–d) | On the [raw IR fixture](../../../tests/cases/ours/pattern_generation/raw_tap_ir), synchronous reset kept TRST high for five TMS-high clocks. Four Shift-IR edges loaded 0011 least significant bit first. The last edge exited Shift-IR. A non-TAP client was rejected. At 100 ns per TCK, waits of 350 ns and 450 ns produced four and five pulses in the single-clock STIL pattern. |
| 7.9.14(c) | With [two TAPs](../../../tests/src/pattern/test_multiple_tap_scheduling.py) from `network()`, reset followed by `iWrite tap0.INSTRUCTION 3`, `iWrite c1.value 85` and `iApply -together` prepared the links at pulse 11 and updated both requests at pulse 24. Count pulses from the first rising edge after TRST, using `--stil_timing 100 20 70 10`. The [same-TAP control](../../../tests/src/pattern/test_independent_tap_phases.py) rejects simultaneous IR and DR and succeeds on separate updates. |
| 7.9.22(g–h), 8.4.1(a–c), 8.4.2(f–g), 8.4.3(b) | Injected read and mismatch histories returned the assigned values without a scan. In a separate modeled scan, 1010 against 0011 returned 0b1010, 0xa or 10 and mismatch mask 0b1001 or 0x9. Clearing returned 2, the next query returned 0 and a later mismatch restored 2. |
| 8.4.4(a) | [Runtime test](../../../tests/src/pattern/pattern_runtime_test.cc) `TestSetFailQuit` checks the operations retained before termination, with and without a Tcl catch. The old runtime reached the next command. The CLI now reports the supplied message and exits with status 2. |
| 6.4.11(c), 6.4.13(c) | With selector 1 held by `iTake`, a wildcard scan row before an exact bypass row permits capture of 1010 against 0011. Reversing the rows leaves the target inaccessible under the reservation. See [reserved selector](../../../tests/src/pattern/test_resource_reservations.py). Reversing the corresponding clock rows switched the four-cycle wait from root a to b. TAP checks use the original rows to detect duplicate or masked instructions. |
| 6.4.6.6(c), 6.4.6.7(f), 6.4.6.24(a), 6.4.7(s–v) | Reversing two data port declarations moved 1001 to 0110. Swapping two address ports changed the bus write from 00110011 to 10100011. A nested register at offset 1 retained reset value 1001 on a write at address 0. Reading the wrong address yielded xxxx. See [address resolution](../../../tests/src/pattern/pattern_address_test.cc) and [flat contributor order](../../../tests/src/pattern/pattern_flatten_test.cc). |
| 6.4.17(f–g), 7.9.12(d) | With two self-capturing eight-bit clients on the [raw TAP](../../../tests/cases/ours/pattern_generation/raw_tap_ir), a 16-bit shift of 965a placed 96 nearest TDI and 5a nearest TDO. Reversing the interface list changed the first instrument's readback from 96 to 5a. Switching from IJTAG_ON to IJTAG_OFF removed the eight-bit route. |
| 6.4.8(m–o), 6.4.9(f–h), 7.9.11(d) | A low-bit write of 1 produced 1011 from default 1010 and 0111 after a previous write of 0110. Reset restored the initial fill on the resettable controls. Writing xx01 after 0110 preserved the high bits and gave 0101. |
| 7.3.2(a), 7.9.10(f), 8.4.1(i–n) | In [the child setup test](../../../tests/src/pattern/test_modeled_scan_readback.py), b was 0 at the first capture, then 1 to enable the child. Only the first b sample counted. Hexadecimal readback returned `0xX` for a wholly unread nibble and `0xx` after reading one bit. Decimal returned `X` for a partly unread word. |
| 7.9.18, 7.9.19, 7.9.20 | In [reservation tests](../../../tests/src/pattern/test_resource_reservations.py), taking a gate still permitted setup before an applied write. Holding the gate at 00 then blocked the access. Release permitted setup at 01. A child inherited its parent's lock. An ordinary two-call merge preserved 00 then 10 before the dependent setup at 11. |

#### Ordered source checks and implicit resets

[Regression pairs](pattern-retargeting-references.md#ordered-definitions-reset-vectors-and-runtime-declarations)
compare earlier and later declarations, ICL token boundaries, reset
connections and Tcl-resolved PDL levels. The strict profile validates
the winning module's property set. Lexical and grammar failures still
stop loading. Equal-width reset vectors preserve declaration order and
polarity. Register reset inference still requires an unambiguous bit.

#### Flat replay and TAP control routes

The [strict replay test](../../../tests/src/pattern/test_pattern_netlist.py)
changes only the top from authored to generated ICL. In both runs the
generator must diagnose the same invalid companion file. The 49
[fixture pairs](../../../tests/cases/ieee1687/validation.json) in
`test_strict_companions_on_flat_replay` each have a distinct clause.
They cover numeric widths, signal classes, port and register connections,
muxes, one-hot groups, scan interfaces, aliases and enums. All exposed
one validation omission. These cases establish source checking during
replay. They do not exercise the unused library modules on a device.

The [split-library tests](../../../tests/src/pattern/test_pattern_design.py)
exercise 103 additional Clause 6 checks that previously lost evidence at
file boundaries. Each pair has a clause ID or a key in the shared fixture
table. For example, an instance connecting two copies of one external
signal to a three-bit input cannot satisfy the width constraint for any
integer source width. The four-bit control can. Other pairs cover parameter
overrides, conflicting port roles, namespace scope, address offsets, alias
use, chain membership and recursive instantiation. The tests check both top
representations, all three replay comparisons and preservation of existing
artifacts on rejection. Two replacement tests reverse library order,
check the original file, line and column, and replay a top whose obsolete
definition shares a file with an active sibling. These results measure
strict admission. For logical address and data buses the tests establish
aggregate width. The separate address tests above check bit order.
External modules can still have unresolved details.

The [fixed route test](../../../tests/src/pattern/test_raw_board_tap.py)
checks §§6.4.6.15(d), 6.4.6.16(e), 6.4.6.21(c–d) and 6.4.6.22(i–j).
Direct and forwarded muxes reproduce the direct-pin STIL trace. TRST
goes low without a TCK pulse and stays high for all 20 following clocks.
The test checks the TMS sequence and the four bits of each shift.
Selecting a tied value or relying on a writable selector's default fails.

#### Additional generator checks since 1fb33e52

The [generator profile tests](../../../tests/src/pattern/test_pattern_netlist.py)
use the same inputs with and without `--strict-ieee`. Accepted controls
exercise both replay paths. Rejections preserve existing PDL and debug ICL.
These cases establish software behavior for the indicated wiring.

| Clauses | Test and discriminator |
| --- | --- |
| 6.3.10.4.1(c), 6.3.10.4.2(c) | [Index evaluation](../../../tests/src/pattern/test_wide_decimal_constants.py) cancels equal operands through 2²⁵⁶ before testing the scalar index or range endpoints. Final indexes still fit signed 64 bits. |
| 7.9.10(a), 8.4.1(f), 8.4.2(b) | [Mirrored inputs](../../../tests/src/pattern/test_modeled_data_readback.py) give a retained sample of 1 against expected 0 and a mismatch of 1 after alias resolution. The reversed inverted example checks order and polarity. |
| 7.8, 7.9.22, 8.4.1–3 | [Mirrored history and mixed reads](pattern-retargeting-references.md#mirrored-input-history-and-mixed-reads) check data and comparison history, per-bit replacement and status. An input alias including native storage produces the same operations and observations as its output counterpart. |
| 6.4.5(b,j,l), 6.4.7(d,e), 6.4.6.12(c), 6.4.16(m) | Compare an empty module, missing shift, missing capture, an open child input, omitted broadcast select, unconnected forwarded select and duplicate client selectors with connected controls. |
| 6.4.6.11(c), 6.4.6.13(f), 6.4.6.14(i), 6.4.6.18(b) | Check inactive client selection, scalar and forwarded reset muxes during asynchronous TAP reset, and inverted TCK forwarding. |
| 6.4.8(p), 6.4.9(k,n,o,t), 6.5.2(e,f), 6.5.4(c,d) | Exercise alias-selected unknown reset bits, mixed pin and register data, computed addressable data, coupled enables, extra bus consumers, non-data and child aliases, opaque loads and index parameters. |
| 7.9.11(a), 7.9.12(g,i), 7.9.14(b) | Compare a select driver with an unrelated pin, vary the length after reset and after a stable load, and isolate two callback registers. |
| 7.9.13(a–f,j,p) | [Client controls](../../../tests/src/pattern/test_client_scan_controls.py) change capture independently of update, check disabled access, shared pin conflicts, persistent options and both lanes of a named client. |
| 6.4.7(r,x), 6.7(b), 7.9.11(f), 7.9.13(g–i,k–o) | The same tests compare explicit and implicit controls, different common inputs, follower length, write width, permissions, shadow writes, repeated loads and disable. Two independent lanes return 100110. |
| 7.9.21(b) | [STIL notes](../../../tests/src/pattern/test_raw_tap_ir_scan.py) keep the IR apply and wait boundaries. Removing the comments restores the original vector stream byte for byte. |

#### Cost of callback lookup and mux priority

These local Linux measurements used GCC 16.2.1 at `-O2`, Tcl 9.0.2 and
Z3 4.13.3. Run the dynamic generator with `--top_module Chains --icl model.icl
--pdl source.pdl --output out.pdl` under `/usr/bin/time -f "%e %M"`. Each
pair lists the baseline followed by the changed generator. Times are medians
of three runs and memory is peak RSS across the three runs. Concurrent build
activity and clock resolution limit the precision of these short samples.

| Workload | ICL + PDL bytes | Wall seconds | Peak KiB |
| --- | ---: | ---: | ---: |
| 1 leaf callback | 246 | 0.03 / 0.04 | 66,316 / 66,360 |
| 128 leaf callbacks | 5,872 | 0.04 / 0.04 | 67,568 / 67,640 |
| 1 DataMux | 237 | 0.06 / 0.07 | 108,300 / 108,324 |
| 1,024 DataMuxes | 57,441 | 0.08 / 0.09 | 112,996 / 113,236 |
| 1 ScanMux | 544 | 0.10 / 0.10 | 125,828 / 125,876 |
| 1,024 ScanMuxes | 59,794 | 0.12 / 0.12 | 130,580 / 130,536 |

Each leaf had one register with a root-qualified write callback. Writing
one to each register in a single apply produced one note per leaf and
byte-identical PDL. Each mux used the two rows above and shared the same
two-bit input. With `--model_readback`, driving 2 and reading the first
mux output changed the observed bit from unknown to zero at both sizes.
The ScanMux control used the reserved selector example with disjoint rows
for 0 and 1. Only the first mux drove the output. Both versions emitted
identical PDL and captured 1010 against 0011 with `--model_readback`.

## Resource limits and failure behavior

| Resource | Implementation bound |
| --- | --- |
| Integer arithmetic | Signed 64-bit intermediates, with an error on overflow. |
| Bit patterns and model object widths | Up to 1,048,576 bits, including wide decimal values. |
| General netlist size and hierarchy | Up to 1,000,000 objects and 1,000,000 scopes, with depth limited to 128. |
| Logic compilation | Depth limited to 128 and 4,194,304 total compiled operand bits per elaborated design. |
| DataMux and ScanMux priority | Group codes by positions fixed in every row. Distinct codes with identical wildcard positions need no pairwise comparison. Additional comparisons within a group and wildcard partitioning share a 4,194,304-bit work budget per elaboration. Exhaustion stops generation. Coverage uses the equivalent authored codes while the normalized rows remain intact. [Wide disjoint and overlapping controls](../../../tests/src/pattern/test_model_source_audit.py) include a 4,096-bit selector, 363 exact codes beside a disjoint wildcard and a 65-row table with one overlap. |
| General scan scheduling | Up to 4,096 scan registers and 65,536 graph entries before the structural guard. Additional route, event, and solver budgets apply. |
| [Repeated scan segments](pattern-generation.md#repeated-scan-segments) | A checked template replaces the expanded graph for supported trees. Literal data commands are limited to 4,096 bytes and a frame to 262,144 expanded read and write bits. The generator still buffers the input and scheduled output. |
| [Mixed TAP phases](../../tests/tessent-ijtag-access.md#mixed-tap-scheduling) | A single logical scan can use whole-register loads after proving capture, shift and update match selection on all lanes. [Regression cases](../../../tests/src/pattern/test_independent_tap_phases.py) check peer IR captures, reserved values, route ties, destructive setup and 256-bit modeled readback. Concrete replay still shifts each bit. |
| Primary and mixed-I/O scheduling | Up to 256 root input pins and 4,096 input bits in applicable solver paths. [A fixed 4,096-bit mirror](../../../tests/src/pattern/test_ordinary_read_scope.py) returns one requested bit with no additional drives. State or function limits can apply earlier. |
| Script execution | Tcl uses a safe interpreter with a five-second evaluation deadline per input file and a recursion limit of 128. `after`, `vwait`, `update`, and `interp` are removed. Use `iRunLoop` for modeled timing. The interpreter does not provide process-level memory isolation. |

The [scheduler](architecture.md#reservation-and-capture-conflicts) can
prove that a required bit conflicts with a hold or that selection resets
a pending capture. A solver timeout or an exhausted transaction bound
leaves reachability unresolved. Generation stages output
and guards against input/output aliases. Failed validation and replay preserve
previous output files covered by the transaction. Use the maintained
[developer checks](../development.md) for normal and static regression, corpus
audits, and representative performance measurements.
