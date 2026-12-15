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
| Language and elaboration | Ordered inputs, namespaces (including explicit root qualification), parameter specialization, ascending and descending ranges, aliases, enums, expressions, and disjoint vector-port declarations that retain each segment's type, attributes, and connections. | Flat export restores typed terminal and source-scope checks. Supported hardware references cross hierarchy through a child's output ports. PDL can name deeper aliases. |
| Muxes and addressing | Width inference for omitted-width DataMuxes, typed address/control contributors, inferred address lengths, OneHotDataGroup, and primary, serial, or mixed DataRegister access. The runtime preserves unknown values and checks whether active rows determine the requested bits. | Addressed accesses still need a provable contributor, compatible control domain, and complete event path. |
| Scan storage and controls | Separate shift and update storage, capture from the declared source, reset and phase transitions, inferred/explicit ScanInterfaces, indexed lanes, and SIB preparation. Qualified standalone groups use common phase and clock pins, disjoint storage, and provable selection. Fixed interface-free fanout can share a serial input or shifted storage. | General overlapping or dynamic shared routes and independently gated controls need event and ownership proofs. Missing capture sources yield unknown observations. |
| TAPs | Bound 1149.1 AccessLinks, supported Tessent-exported TAP hierarchies, explicit IR transactions, modeled built-in and instrument DRs, ordered board access, and cascaded or intermediate returns. Qualified isolated TAPs support common-edge and independent clock profiles, and qualified grouped IR/DR operations use separate TMS pins when their phases differ. | BSDL and child connectivity are required for unbound standard AccessLinks. Multiple TAPs require explicit reset provenance. Generic AccessLink source round-trips, with controller behavior left to the implementation. |
| Logical raw scans | Scalar root and child scans, exact-width named chains, bounded raw merges, static aliases and inversion, held binary SIB/mux selection, and qualified nested one-hot returns. [Fixed-width opaque leaves](pattern-generation.md#select-an-opaque-leaf-through-a-one-hot-return) support parent preparation and serial calls that change the selected root length. | Routing and length must be proved at apply time. Opaque capture remains unknown. Explicit input and stable or default fill still determine what shifts into a supported opaque interval. Overlapping routes, variable leaf widths and general parallel opaque routes remain open. |
| Concrete replay and STIL | Exact IR/DR scans and qualified register applies on bound or recognized TAP models. A single physical apply can prepare the instruction and perform one exact raw DR scan on the same TAP. STIL captures pin timing, cared TDO strobes, clocked reset, pattern-set cleanup, and supported multi-TAP cascades and board profiles. | Use separate physical applies for raw scans on different named TAPs. Timed cascades must preserve controller state at every active edge. Deployment requires the target tester pin map, DUT timing, and tester capabilities. |
| Clock and reset events | Counted TCK waits, root-relative system-clock waits, supported typed/differential/forwarded clocks, clock source and period overrides, modeled oscillator periods, and qualified derived TCK paths. Absolute waits support clock-invariant models, [a single standalone client TCK](pattern-generation.md#elapsed-waits-on-a-standalone-scan-client) and explicitly timed TAP cases, including isolated unequal-period domains and capture-only links whose allowed edge orders agree. | Reconvergent or order-dependent events, general clock-dependent histories, and external waveform effects remain open. |
| DataRegister callbacks | Typed callback declarations and arguments, explicit procedure execution, mixed ordinary/callback queue entries and aliases, and ordered merge fallback. Inferred write prerequisites can traverse qualified transparent data paths and DataMux routes with fully determined selected bits, including some partial selectors and masked loads. Nested logic can fix selectors through tied operands, controlling AND or OR inputs, and known comparison mismatches. | Callback declarations do not supply actual device data. General symbolic, serial and cyclic dependencies and physical callback replay remain open. |
| Resource ownership and lifecycle | Bit-scoped takes over registers, ports and instance members, scoped release, persistent reservations, end-state cleanup, named pattern sets, and registered setup/end calls. Reset, merged scheduling, and timed replay check active reservations. | Restoration uses available initial or reset knowledge and the owned resources. Wider clock/scan assignment, frequency and shared-resource combinations still need qualification. |
| Scheduling | Dependency-guided reset and select planning, shared frames and address prerequisites, partial writes, bounded explicit simultaneous groups, and supported `iMerge` batching or serial fallback. Concrete replay validates route, updates, end-state and emitted operations. | Bounds or solver limits can prevent completion. Global minimality is outside the current guarantees. |
| Local-reset rewriting | Source-preserving releases of reachable ScanRegister/DataRegister reset controls through ordered files and caller sites. Repeated and evaluated invocations retain argument and procedure behavior. Rewritten input is replayed before publication. | An unreachable release, locked resource, internal reassertion, or unprovable caller/cleanup boundary can reject the request. |

Use the [remaining acceptance requirements](remaining-work.md) to plan additional
coverage and the [reference manual](pattern-retargeting-references.md) to reproduce
IEEE, Tessent, and independent-model comparisons.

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

## Resource limits and failure behavior

| Resource | Implementation bound |
| --- | --- |
| Integer arithmetic | Signed 64-bit intermediates, with an error on overflow. |
| Bit patterns and model object widths | Up to 1,048,576 bits, including wide decimal values. |
| Netlist size and hierarchy | Up to 1,000,000 objects and 1,000,000 scopes, with depth limited to 128. |
| Logic compilation | Depth limited to 128 and 4,194,304 total compiled operand bits per elaborated design. |
| Scan scheduling | Up to 4,096 scan registers and 65,536 graph entries before the structural guard. Additional route, event, and solver budgets apply. |
| Primary and mixed-I/O scheduling | Up to 256 root input pins and 4,096 input bits in applicable solver paths. The state or function budget can be exhausted earlier. |
| Script execution | Tcl uses a safe interpreter with a five-second evaluation deadline per input file and a recursion limit of 128. `after`, `vwait`, `update`, and `interp` are removed. Use `iRunLoop` for modeled timing. The interpreter does not provide process-level memory isolation. |

An exhausted budget leaves reachability unresolved. Generation stages output
and guards against input/output aliases. Failed validation and replay preserve
previous output files covered by the transaction. Use the maintained
[developer checks](../development.md) for normal and static regression, corpus
audits, and representative performance measurements.
