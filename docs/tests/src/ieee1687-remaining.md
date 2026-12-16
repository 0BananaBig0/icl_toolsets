# IEEE 1687-2014 parser checks that remain incomplete

**Full compliance has not been established.** Of the 492 lettered rules in
Clauses 6–8, 109 have a local check, **158 are partially checked** and **225
need other evidence or a specification decision**. This file lists all 383
rules with unfinished verification and the five recommendations separately.
The [complete assessment](ieee1687-rules.md) also covers the 12 permissions
accepted locally. Its 121 Local entries include those permissions.

[ICL](#icl) · [PDL](#pdl) · [PDL level 1](#pdl-level-1) · [Recommendations](#recommendations)

## How to read the list

Use the [rule ownership handoff](ieee1687-rule-ownership.md) to assign
follow-up work by component. It lists the 66 downstream checks from
S01–S07 separately within each group.
[T11–T13](ieee1687-review.md#continued-lists-wide-indices-and-split-ports) correct six Local and eleven Partial rules. Their remaining dependencies and primary owners are unchanged.

[S01–S07](ieee1687-review.md#additional-parser-checks) add parser evidence for 128 entries here and 22 Local rules. The status still describes the whole rule. A check on a command option does not establish the runtime effect of that option.

The assessment covers the parsers in `--strict-ieee` mode. A row identifies
the part still to prove. For checks already implemented and regression IDs,
look up the same letter in the [assessment](ieee1687-rules.md). A partial
check can catch real errors even though other cases remain unresolved.
The [review](ieee1687-review.md) describes the test inputs and the differences
between strict mode and the default Tessent and Synopsys compatibility profile.

The [nested parameter checks](ieee1687-review.md#nested-icl-parameters)
and [register cases](ieee1687-review.md#register-enums-and-reset-values)
move twelve rules to Local. This assessment assumes a complete local hierarchy
within the supported arithmetic and traversal limits. Warnings about
incomplete parameter or register checks identify inputs that still need
verification, including for rules classified as Local. The register
comparison limit applies to §§6.4.8(s) and 6.4.9(j).

The [addressable data group checks](ieee1687-review.md#addressable-data-groups)
follow known offsets, output selections and inherited data bits in one
document. A warning about incomplete group address checks means the work
limit left some paths unchecked. The new cases for five Model and two
Runtime provisions cover their static inputs. Verifying the resulting
network and observing reads and writes remain separate tasks.

The [repeated external port tests](ieee1687-review.md#repeated-external-ports)
extend 40 partial rules. The [shared width tests](ieee1687-review.md#shared-widths-across-statements)
cover 35 partial and two local rules, with some overlap. They check
contradictions across statements in one module and parameter binding.
[L10 and L11](ieee1687-review.md#paired-widths-and-bit-positions) extend
49 rules using paired sums and direct width evidence. Some larger sums
and bit positions still require additional constraints. Together with
[M26](pdl/pdl-block-review.md#distinct-clock-paths), these changes
extend 50 rules without changing their classifications.

| Status | Count | Why parsing alone leaves work |
|---|---:|---|
| Partial | 158 | The frontend checks a subset. Some cases still need parser work, others depend on the resolved design or calls. |
| Binding | 44 | The required module, port, value, procedure or relationship may only be known after linking inputs. |
| Model | 35 | Check interpretations such as inferred connections, priority and bit order in an elaborated model. |
| Runtime | 127 | Observe execution state, returned values, retargeting decisions or generated cycles. |
| Hardware | 18 | Compare declarations and behavior with the implementation, simulation or formal properties. |
| Open | 1 | Resolve the conditional expression grammar discrepancy in §6.4.10(j). |
| Advisory | 5 | Review recommendations with the IP provider or procedure author. They do not require rejection. |

The unit of review is a lettered provision, including its nested subparts,
from [IEEE Std 1687-2014](https://standards.ieee.org/ieee/1687/3931/).
Page numbers are printed pages. Grammar productions and obligations outside
these clauses are outside this count. A row here does not establish that
the separate pattern generator or a commercial tool lacks the behavior.
Those tools need their own end-to-end evidence.

## Verification

Run `python3 tests/src/test_ieee1687.py --build build` after building both
dynamic frontends. It checks the inventory against the [509-row matrix](../../../tests/cases/ieee1687/rules.csv)
and runs the [fixtures](../../../tests/cases/ieee1687/validation.json) through
the command line and live buffers in both profiles. The inventory check catches
a missing, duplicate or reclassified provision and an empty explanation.
It also requires at least one example for every Local or Partial provision.
It cannot determine the accuracy of an explanation or prove the untested cases.

## ICL

### 6.3.4 ICL grammar syntax convention

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.4(a) | 61 | ICL grammar syntax convention | Partial | Compare each production and optional form with a separate acceptance oracle. Exercising every parser production still cannot reveal a production missing from the parser. |

### 6.3.5 Generic ICL tokens

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.5(a) | 61 | Generic ICL tokens | Partial | Widths depend on the instantiated parameter values. Recheck their domain after all overrides, including ancestors outside this file. |

### 6.3.8 ICL numbers

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.8(b) | 64 | ICL numbers | Partial | A positive width above 2^63−1 still exceeds the local representation. Wider arithmetic alone cannot represent every resulting width. |
| 6.3.8(g) | 64 | ICL numbers | Partial | Check unknown binary bits after assignment to a resolved destination, including values obtained through hierarchy. |
| 6.3.8(h) | 64 | ICL numbers | Partial | Compare partially retained hex digits after final sizing. An unresolved consumer leaves the surviving unknown bits undecided. |
| 6.3.8(i) | 64 | ICL numbers | Partial | Establish the destination width before deciding how many zeros or unknown bits to extend. |
| 6.3.8(j) | 64 | ICL numbers | Partial | [L10-truncate](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Known local consumers include inherited overrides. Check loss of significant bits for unresolved targets and values supplied by an external parent. |
| 6.3.8(l) | 64 | ICL numbers | Partial | [L10-inherit](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve the final target or enum peer width for each unsized value. A missing consumer leaves the width undetermined. |

### 6.3.10 ICL identifiers

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.10.4.1(c) | 66 | ICL single-indexed vector identifier | Partial | T12 widens intermediate magnitudes through 1024 bits. Stored parameters still need a known unsigned 128-bit value for arithmetic. Final indices stop at 2^63−1. |
| 6.3.10.4.2(c) | 67 | ICL range-indexed vector identifier | Partial | T12 checks both endpoints independently. Magnitudes above 1024 bits, stored arithmetic values above 128 bits and endpoints above 2^63−1 exceed the implementation limits. |
| 6.3.10.4.2(e) | 67 | ICL range-indexed vector identifier | Partial | Compare bit order through ascending and descending connections after resolving all endpoints. |
| 6.3.10.5(d) | 68 | ICL hierarchical port identifiers | Partial | Load every missing intermediate module before resolving the next component of a hierarchical path. |
| 6.3.10.5(e) | 68 | ICL hierarchical port identifiers | Partial | Load the target module and check the terminal member against its actual port declarations and overrides. |

### 6.3.11 Inversion and concatenation

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.11(a) | 69 | Inversion and concatenation | Partial | An inverted live signal needs its value at the relevant operation. Compare each selected bit after inversion. |
| 6.3.11(c) | 69 | Inversion and concatenation | Partial | [L10-remainder](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Determine the width of all referenced terms and the target before assigning the remaining width to an unsized term. |

### 6.3.12 Generic ICL identifiers

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.12(a) | 70 | Generic ICL identifiers | Partial | [L10-odd](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve whole vector bounds and implicit scan endpoints. [Shared widths](ieee1687-review.md#shared-widths-across-statements) can disprove some assignments. More general combinations and references through other module scopes still need checking. |
| 6.3.12(b) | 70 | Generic ICL identifiers | Partial | Trace reset aliases through the loaded hierarchy and verify every intervening mux and TRST source. |
| 6.3.12(c) | 70 | Generic ICL identifiers | Partial | Confirm the scan function of external sources and paths that leave the visible module hierarchy. |
| 6.3.12(d) | 70 | Generic ICL identifiers | Partial | Resolve the consumers of each control-carrying data mux when the receiving module or its port function is unknown. |
| 6.3.12(e) | 71 | Generic ICL identifiers | Partial | Trace clock aliases to their drivers and check the differential pair after resolving external instances. |
| 6.3.12(f) | 71 | Generic ICL identifiers | Partial | Resolve every alias and child output on the TCK route before classifying the final driver. |
| 6.3.12(g) | 72 | Generic ICL identifiers | Partial | Trace capture-enable aliases and indirect drivers across the bound interface. |
| 6.3.12(h) | 72 | Generic ICL identifiers | Partial | Follow shift-enable aliases to an actual incoming or forwarded shift control. |
| 6.3.12(i) | 72 | Generic ICL identifiers | Partial | Resolve the update-enable path through aliases and external instances. |
| 6.3.12(j) | 72 | Generic ICL identifiers | Partial | Establish the TMS source behind each alias and bound child port. |
| 6.3.12(k) | 72 | Generic ICL identifiers | Partial | Establish the TRST source behind each alias and bound child port. |
| 6.3.12(l) | 72 | Generic ICL identifiers | Partial | [L10-positive](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Each unresolved port reserves one bit. Its actual width can further reduce the remainder for an unsized number. |

### 6.4.5 Module

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.5(a) | 78 | Module | Partial | Load the complete source set in delivery order to select the effective definition in each namespace. |
| 6.4.5(b) | 78 | Module | Partial | Identify the real top module. An unreferenced module in one file may be instantiated by another file. |
| 6.4.5(i) | 80 | Module | Binding | Supply the intended PDL targets and prove scan reachability through the selected hierarchy. |
| 6.4.5(j) | 80 | Module | Binding | Identify handoff modules and determine whether the associated scan inputs have a shift enable. |
| 6.4.5(k) | 80 | Module | Hardware | Compare the handoff port inventory with the actual design and simulation interface. Omitted hardware ports leave no trace in ICL. |
| 6.4.5(l) | 80 | Module | Binding | Compare the target chosen for retargeting with the handoff declarations from the integration flow. |

### 6.4.6 Port statements

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.6.2(b) | 83 | ScanOutPort | Partial | Verify the register tap behind a forwarded scan output when the driving module or its wiring is unavailable. |
| 6.4.6.2(d) | 83 | ScanOutPort | Partial | [L10-scan](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Match the output and effective scan source widths after resolving all child declarations. |
| 6.4.6.3(a) | 84 | ShiftEnPort | Hardware | Observe storage during a paused shift to prove that the implementation holds its value. |
| 6.4.6.3(b) | 84 | ShiftEnPort | Hardware | Verify arbitrary pause lengths in the design, for example with a hold property independent of cycle count. |
| 6.4.6.4(a) | 84 | CaptureEnPort | Partial | Direct suppression muxes are checked. Determine whether capture can also be suppressed through parent wiring or logic hidden in an external module. |
| 6.4.6.4(b) | 84 | CaptureEnPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Check the selected mux path and propagated enable during actual capture cycles. |
| 6.4.6.5(a) | 86 | UpdateEnPort | Partial | Direct suppression muxes are checked. Trace the update path through external logic to find any additional gating. |
| 6.4.6.5(b) | 86 | UpdateEnPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Check the selected mux path and propagated enable during actual update cycles. |
| 6.4.6.6(c) | 87 | DataInPort | Model | Compare the actual network mapping with the declaration order used for local data capacity checks, including externally bound ports. |
| 6.4.6.6(d) | 87 | DataInPort | Runtime | Reconstruct earlier input values and applicable defaults to verify how unspecified bits were filled. |
| 6.4.6.7(b) | 88 | DataOutPort | Partial | [L10-data](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Complete the data output source list and resolve widths of unsliced external ports before comparing totals. |
| 6.4.6.7(c) | 88 | DataOutPort | Partial | [L10-enable](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve unsliced external enable sources before verifying that it yields one bit. |
| 6.4.6.7(e) | 89 | DataOutPort | Runtime | Observe the output enable during each scheduled read on the active path. |
| 6.4.6.7(f) | 89 | DataOutPort | Model | Assemble addressed output ports in declaration order and compare the bit mapping with the network model. |
| 6.4.6.8(b) | 90 | ToShiftEnPort | Partial | [L10-shift](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Match the shift source width to the output after resolving the full source hierarchy. |
| 6.4.6.8(c) | 90 | ToShiftEnPort | Model | Propagate tied-low shift controls through the interface graph to determine which scan paths the model excludes. |
| 6.4.6.8(d) | 90 | ToShiftEnPort | Partial | S01 and S08 follow scalar logic, literal mux selectors and bounded nested input bindings. Resolve split ports, wider paths and selectors that depend on other signals. |
| 6.4.6.9(b) | 91 | ToCaptureEnPort | Partial | [L10-capture](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Determine widths of unresolved capture-enable sources and their destination slices. |
| 6.4.6.9(c) | 91 | ToCaptureEnPort | Partial | [L11-capture-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Direct suppression muxes are checked. Determine whether capture can also be suppressed through parent wiring or logic hidden in an external module. |
| 6.4.6.9(d) | 91 | ToCaptureEnPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Check the selected mux path and propagated enable during actual capture cycles. |
| 6.4.6.10(b) | 92 | ToUpdateEnPort | Partial | [L10-update](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Determine widths of unresolved update-enable sources and their destination slices. |
| 6.4.6.10(c) | 92 | ToUpdateEnPort | Partial | [L11-update-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Direct suppression muxes are checked. Trace the update path through external logic to find any additional gating. |
| 6.4.6.10(d) | 92 | ToUpdateEnPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Check the selected mux path and propagated enable during actual update cycles. |
| 6.4.6.11(a) | 93 | SelectPort | Partial | Determine which interfaces include each select bit once all port ranges and child bindings are available. |
| 6.4.6.11(b) | 93 | SelectPort | Runtime | Check select values for all interfaces active during each operation. |
| 6.4.6.11(c) | 94 | SelectPort | Runtime | Verify that inactive interfaces remain deselected while the other paths operate. |
| 6.4.6.12(a) | 95 | ToSelectPort | Partial | Trace outgoing select ranges into the receiving interface across module boundaries. |
| 6.4.6.12(b) | 95 | ToSelectPort | Partial | [L10-select](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve child source widths before comparing them with the outgoing selection bus. |
| 6.4.6.12(c) | 95 | ToSelectPort | Partial | Trace broadcast fanout through aliases and unknown interior slices. An incomplete path can hide whether an explicit source is required. |
| 6.4.6.13(a) | 96 | ResetPort | Model | Derive reset polarity from the resolved upstream driver and any intervening inversion. |
| 6.4.6.13(b) | 96 | ResetPort | Model | Verify that the model applies the active-high default where no other reset polarity is specified or inherited. |
| 6.4.6.13(c) | 96 | ResetPort | Hardware | Compare the implemented reset response with the signal delivered from the driving ToTRSTPort. |
| 6.4.6.13(d) | 96 | ResetPort | Partial | Resolve external reset wiring and verify that the mux selects the reset arm under the required conditions. |
| 6.4.6.13(e) | 96 | ResetPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe reset mux selections during normal operation to confirm that the intended reset path is sensitized. |
| 6.4.6.13(f) | 96 | ResetPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe mux choices during TRST assertion and confirm the required reset path is active. |
| 6.4.6.14(b) | 97 | ToResetPort | Partial | [L10-reset](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Compare the final reset source and output widths after external connections and ranges are known. |
| 6.4.6.14(c) | 97 | ToResetPort | Model | Derive the source of each implicit outgoing reset from its module’s bound reset inputs. |
| 6.4.6.14(e) | 97 | ToResetPort | Hardware | Verify that the circuit propagates active reset to the output under the required conditions. |
| 6.4.6.14(f) | 97 | ToResetPort | Model | Verify that the model applies the active-high default where no other reset polarity is specified or inherited. |
| 6.4.6.14(g) | 97 | ToResetPort | Partial | Resolve external reset wiring and verify that the mux selects the reset arm under the required conditions. |
| 6.4.6.14(h) | 98 | ToResetPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe reset mux selections during normal operation to confirm that the intended reset path is sensitized. |
| 6.4.6.14(i) | 98 | ToResetPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe mux choices during TRST assertion and confirm the required reset path is active. |
| 6.4.6.15(b) | 99 | TMSPort | Hardware | Compare all TMS connections with the physical port inventory, including internal modules. |
| 6.4.6.15(c) | 99 | TMSPort | Partial | Resolve external TMS wiring and verify that the mux selects the TMS arm under the required conditions. |
| 6.4.6.15(d) | 99 | TMSPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe the selected TMS route through the active TAP during retargeted operation. |
| 6.4.6.16(c) | 100 | ToTMSPort | Model | Materialize the implicit TMS connection when one eligible source exists in the bound module. |
| 6.4.6.16(d) | 100 | ToTMSPort | Partial | Resolve external TMS wiring and verify that the mux selects the TMS arm under the required conditions. |
| 6.4.6.16(e) | 100 | ToTMSPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Observe the selected TMS route through the active TAP during retargeted operation. |
| 6.4.6.16(f) | 100 | ToTMSPort | Hardware | Compare all TMS connections with the physical port inventory, including internal modules. |
| 6.4.6.17(a) | 101 | TCKPort | Model | Establish TCK equivalence in the assembled clock network, including ports without explicit wiring. |
| 6.4.6.18(b) | 102 | ToTCKPort | Model | Establish TCK equivalence in the assembled clock network, including ports without explicit wiring. |
| 6.4.6.19(a) | 102 | ClockPort | Hardware | Compare actual clock inputs against the declarations to discover missing ports. |
| 6.4.6.19(b) | 103 | ClockPort | Partial | Confirm the differential mate and polarity against the connected clock pair in the design. |
| 6.4.6.20(b) | 104 | ToClockPort | Partial | [L10-clock](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Bind external clock sources and compare the effective source and destination widths. |
| 6.4.6.20(c) | 104 | ToClockPort | Partial | Check the differential mate width after resolving the actual complementary clock across the hierarchy. |
| 6.4.6.20(f) | 104 | ToClockPort | Model | Verify the time value produced by the clock model when the clock period omits the unit. |
| 6.4.6.20(h) | 104 | ToClockPort | Model | Compute the output frequency from the bound source and multiplier and verify propagation downstream. |
| 6.4.6.20(i) | 104 | ToClockPort | Model | Compute the output frequency from the bound source and divisor and verify propagation downstream. |
| 6.4.6.20(j) | 104 | ToClockPort | Model | Check that the model treats a period-defined clock as an internal oscillator with its own time base. |
| 6.4.6.21(a) | 105 | TRSTPort | Model | Verify active-low TRST interpretation at the relevant endpoint in the model. |
| 6.4.6.21(b) | 105 | TRSTPort | Partial | Resolve external TRST wiring and verify that the mux selects the TRST arm under the required conditions. |
| 6.4.6.21(c) | 105 | TRSTPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Trace the selected TRST path during normal operation, including any data-controlled mux. |
| 6.4.6.21(d) | 105 | TRSTPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Trace the selected TRST path during assertion and verify that reset reaches the required targets. |
| 6.4.6.22(a) | 106 | ToTRSTPort | Hardware | Inspect the power-up circuitry and its behavior in the absence of an external TRST input. |
| 6.4.6.22(c) | 106 | ToTRSTPort | Partial | [L10-trst](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Complete the TRST connection and compare its resolved width with the output range. |
| 6.4.6.22(d) | 106 | ToTRSTPort | Model | Resolve whether the implicit TRST source is an input or the device reset mechanism. |
| 6.4.6.22(f) | 106 | ToTRSTPort | Hardware | Observe TRST propagation through the implementation during assertion. |
| 6.4.6.22(g) | 106 | ToTRSTPort | Model | Verify active-low TRST interpretation at the relevant endpoint in the model. |
| 6.4.6.22(h) | 106 | ToTRSTPort | Partial | Resolve external TRST wiring and verify that the mux selects the TRST arm under the required conditions. |
| 6.4.6.22(i) | 106 | ToTRSTPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Trace the selected TRST path during normal operation, including any data-controlled mux. |
| 6.4.6.22(j) | 106 | ToTRSTPort | Runtime | S07 checks whether a literal selector prevents the control from passing. Trace the selected TRST path during assertion and verify that reset reaches the required targets. |
| 6.4.6.23(c) | 107 | ToIRSelectPort | Binding | Compare active chain membership in IR and non-IR modes. The selected path depends on control state. |
| 6.4.6.23(d) | 107 | ToIRSelectPort | Partial | Trace all IR-select uses, including consumers hidden behind aliases or outside the document. |
| 6.4.6.24(a) | 108 | AddressPort | Model | Combine all address ports in declaration order and check the bit significance used by the address decoder. |
| 6.4.6.24(b) | 108 | AddressPort | Partial | [L11-address](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Expand implicit parent address buses and resolve external instances. Verify the final address drivers and absence of intervening logic. |
| 6.4.6.25(b) | 109 | WriteEnPort | Binding | Identify which addressed instances or registers can actually be written. Require a write enable when the resolved access modes demand one. |
| 6.4.6.25(c) | 109 | WriteEnPort | Partial | [L11-writeen](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Check implicit write-enable inheritance and resolve missing drivers back to the parent enable or a scan-register bit. |
| 6.4.6.26(b) | 109 | ReadEnPort | Binding | Determine readability of each addressed object from its implemented read path before requiring a read enable. |
| 6.4.6.26(c) | 110 | ReadEnPort | Model | Confirm that the model supplies the implicit low read-enable end state when no explicit state is present. |
| 6.4.6.26(d) | 110 | ReadEnPort | Partial | [L11-readen](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Resolve implicit and external read-enable sources and check their direct connection. |

### 6.4.7 Instance

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.7(a) | 111 | Instance | Partial | Load the referenced module libraries and namespace imports. An external definition can resolve an otherwise unknown module or create ambiguity. |
| 6.4.7(d) | 111 | Instance | Partial | Derive implicit and inherited connections for all instances. A locally absent port can acquire a connection when the hierarchy is bound. |
| 6.4.7(e) | 111 | Instance | Partial | Map each broadcast interface to all selected child bits, including those in externally defined modules. |
| 6.4.7(f) | 111 | Instance | Partial | [L10-child-scanin](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve the external scan input declarations and trace aliases to check each scan source and width. |
| 6.4.7(g) | 111 | Instance | Partial | [L10-child-datain](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve indirect address, enable, select and data connections. A term can still move between functions on a split bus when several assignments fit or the computed bounds leave its position uncertain. |
| 6.4.7(h) | 111 | Instance | Partial | [L10-child-clock](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Bind each external clock source and differential pair to its destination before comparing function and width. |
| 6.4.7(i) | 112 | Instance | Partial | [L10-child-tck](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Expand the complete TCK path, including external instances and inherited connections, then verify its type and width. |
| 6.4.7(j) | 112 | Instance | Partial | [L10-child-shiften](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Trace forwarded shift enables through all parents. A local width check cannot determine the origin of an inherited input. |
| 6.4.7(k) | 112 | Instance | Partial | [L10-child-captureen](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Cover implicit capture paths and unresolved external outputs, including the source behind a suppression mux. |
| 6.4.7(l) | 112 | Instance | Partial | [L10-child-updateen](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Cover implicit update paths and unresolved external outputs, including the source behind a suppression mux. |
| 6.4.7(m) | 112 | Instance | Partial | [L10-child-reset](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Bind inherited and external reset sources so their class and slice width are known for every destination. |
| 6.4.7(n) | 112 | Instance | Partial | [L10-child-tms](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve all TMS inputs and intermediate controls, including the selected bits of external instances. |
| 6.4.7(o) | 112 | Instance | Partial | [L10-child-trst](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve all TRST inputs and intermediate controls, including the selected bits of external instances. |
| 6.4.7(q) | 112 | Instance | Partial | The right-hand side uses the [parent scope](ieee1687-review.md#scope-of-instance-overrides). A missing child declaration still prevents matching the override name and type. |
| 6.4.7(r) | 112 | Instance | Runtime | Determine which chains are active or broadcasting and inspect the controls actually applied to them. |
| 6.4.7(s) | 112 | Instance | Model | Verify every omitted address connection against the assembled network. Local offset arithmetic does not establish the bit order at each decoder. |
| 6.4.7(t) | 112 | Instance | Model | Derive implicit write enables from the parent and check their effective sources in each child. |
| 6.4.7(u) | 112 | Instance | Model | Derive implicit read enables from the parent and check their effective sources in each child. |
| 6.4.7(v) | 112 | Instance | Model | Verify the source and bit order of each inherited data bit in the assembled hierarchy, including children outside the document. |
| 6.4.7(w) | 112 | Instance | Partial | Include cross-file module edges in cycle detection. A local acyclic graph can gain a back edge at link time. |
| 6.4.7(x) | 112 | Instance | Runtime | Check that the broadcast operation actually reaches every chain on each participating interface. |

### 6.4.8 ScanRegister

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.8(a) | 114 | ScanRegister | Hardware | Observe the register’s implemented shift direction relative to the declared endpoints. |
| 6.4.8(c) | 114 | ScanRegister | Partial | Trace inherited paths through external scan ports to the driving register and establish its actual shift direction. |
| 6.4.8(e) | 114 | ScanRegister | Partial | [L10-reg](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Nested load, reset and capture values are checked locally. Resolve external capture sources to finish the width comparison. |
| 6.4.8(h) | 114 | ScanRegister | Hardware | Compare the listed reset values and affected stages with reset-responsive storage in the real circuit. |
| 6.4.8(i) | 114 | ScanRegister | Partial | Resolve implicit reset associations and upstream routing. Counting local reset declarations alone cannot identify the effective reset. |
| 6.4.8(j) | 114 | ScanRegister | Binding | Determine the active capture source and predictability of its value at read time from the selected scan path. |
| 6.4.8(k) | 114 | ScanRegister | Hardware | Prove that both active and shadow paths retain their values while shifting is paused. |
| 6.4.8(l) | 115 | ScanRegister | Hardware | Verify shift latency and preservation of data over actual shift cycles. |
| 6.4.8(m) | 115 | ScanRegister | Runtime | Reconstruct the first active scan operation and check how unspecified bits were initialized. |
| 6.4.8(n) | 115 | ScanRegister | Runtime | Reconstruct the first scan operation after reset and check the precedence of reset and fill values. |
| 6.4.8(o) | 115 | ScanRegister | Runtime | Track values loaded by previous operations and verify preservation of unspecified bits. |
| 6.4.8(p) | 115 | ScanRegister | Partial | [L11-selection-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Trace indirect selection through aliases, forwarding logic and external interfaces to find every register bit requiring a reset. |
| 6.4.8(q) | 115 | ScanRegister | Hardware | Check the effect of the implemented reset on the update stage. |
| 6.4.8(r) | 115 | ScanRegister | Hardware | Verify that data outputs change under the specified update conditions in the circuit. |

### 6.4.9 DataRegister

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.9(b) | 120 | DataRegister | Partial | [L10-write](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve write data arriving through external modules. Known load, reset, enum and write data widths include inherited parameters. |
| 6.4.9(c) | 120 | DataRegister | Partial | [L10-write-enable](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Confirm the write enable is a single bit even when its source width depends on an external instance. |
| 6.4.9(f) | 120 | DataRegister | Runtime | Check the source of unspecified data bits on the first register selection. |
| 6.4.9(g) | 120 | DataRegister | Runtime | Check the precedence of fill choices on the first register selection after reset. |
| 6.4.9(h) | 120 | DataRegister | Runtime | Retain the prior register value to validate fill choices on subsequent selections. |
| 6.4.9(i) | 120 | DataRegister | Hardware | Compare the register’s implemented reset response with the ICL description. |
| 6.4.9(k) | 120 | DataRegister | Partial | Trace module data inputs and forwarded ports to the top level. Verify that the resolved write uses only those inputs or one register. |
| 6.4.9(l) | 120 | DataRegister | Binding | Trace address and enable drivers together to verify they all originate at top-level data inputs or at one scan register. |
| 6.4.9(m) | 120 | DataRegister | Partial | Expand implicit parent address buses and resolve external instances. Verify the final address drivers and absence of intervening logic. |
| 6.4.9(n) | 120 | DataRegister | Binding | Trace write data to the parent’s logical data inputs or scan register bits and exclude intervening logic over the full route. |
| 6.4.9(o) | 120 | DataRegister | Binding | Determine whether each register can be selected independently under the actual address decoding and enable constraints. |
| 6.4.9(q) | 121 | DataRegister | Partial | Identify the reset controlling each register, including implicit ports and parent wiring. |
| 6.4.9(r) | 121 | DataRegister | Runtime | Decode a matching write and check the value loaded from the low-order data bits. |
| 6.4.9(s) | 121 | DataRegister | Runtime | Decode a matching read and verify which output group member actually contributes. |
| 6.4.9(t) | 121 | DataRegister | Partial | Verify the complete logical data bus mapping and downstream uses through implicit connections and unloaded modules. |
| 6.4.9(u) | 121 | DataRegister | Partial | Resolve missing children, unknown offsets and mixed address sources. Check selections that depend on unresolved port widths and complete paths deferred at the work limit. |
| 6.4.9(v) | 121 | DataRegister | Partial | Check data capacity after loading external children and resolving outstanding parameter bindings. Revisit inherited intervals deferred at the work limit. |
| 6.4.9(w) | 121 | DataRegister | Binding | S06 checks the substituted names. Resolve the callback namespace to an ICL module above the register in its logical hierarchy, including any specified subnamespace. |
| 6.4.9(x) | 121 | DataRegister | Runtime | S06 checks that a read data source exists for the data argument. Execute the registered read callback and compare the substituted data with the requested operation. |
| 6.4.9(y) | 121 | DataRegister | Runtime | Execute the registered write callback and check the data substitution at the call site. |
| 6.4.9(z) | 121 | DataRegister | Runtime | Bind the selected register and verify the target substituted into each callback invocation. |

### 6.4.10 LogicSignal

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.10(b) | 123 | LogicSignal | Partial | [L10-compare](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Verify actual widths of missing external operands and any simultaneous constraints left after propagating fixed widths and pairwise relations. |
| 6.4.10(c) | 123 | LogicSignal | Partial | Associate externally defined operands with their specialized enumeration before checking membership. |
| 6.4.10(e) | 123 | LogicSignal | Partial | Evaluate the expression under defined operand values to verify the Boolean result. The parser checks its type. |
| 6.4.10(f) | 123 | LogicSignal | Partial | [L10-boolean](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Check that external declarations match the required scalar Boolean uses. The Tessent selector check depends on the vendor syntax described in (j). |
| 6.4.10(h) | 123 | LogicSignal | Partial | [L10-unsized](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Shared bounds can rule out a size. Supply actual operand widths to determine every unsized remainder and reduction. |
| 6.4.10(i) | 123 | LogicSignal | Model | Evaluate the expression with final operand widths and check zero or unknown-bit extension. |
| 6.4.10(j) | 124 | LogicSignal | Open | The printed production on page 123 lacks a conditional. [Tessent 2026.2](ieee1687-review.md#conditional-expressions) supplies vendor syntax, but its scalar behavior cannot settle the IEEE spelling, grouping or permitted arm widths. Strict mode still rejects it. |
| 6.4.10(k) | 124 | LogicSignal | Partial | Determine the enum owner for indirect and externally declared operands after resolving their full port declarations. |

### 6.4.11 ScanMux

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.11(a) | 124 | ScanMux | Partial | [L10-scan-code](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Confirm that the actual external scan selector width equals the feasible width inferred from the codes. Unsized codes alone can leave the width unknown. |
| 6.4.11(b) | 124 | ScanMux | Partial | [L10-scanmux](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve every external input and its selected range before comparing each mux arm with the bound output width. |
| 6.4.11(c) | 124 | ScanMux | Model | Evaluate overlapping selector matches in declaration order and check the selected input. Source order alone cannot prove priority behavior. |

### 6.4.12 DataMux

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.12(a) | 126 | DataMux | Partial | [L10-data-code](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Confirm that the actual external data selector width equals the feasible width inferred from the codes. Unsized codes alone can leave the width unknown. |
| 6.4.12(b) | 126 | DataMux | Partial | [L10-datamux](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve every external input and its selected range before comparing each mux arm with the bound output width. |
| 6.4.12(c) | 126 | DataMux | Model | Evaluate overlapping selector matches in declaration order and check the selected input. Source order alone cannot prove priority behavior. |

### 6.4.13 ClockMux

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.13(a) | 127 | ClockMux | Partial | [L10-clock-code](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Confirm that the actual external clock selector width equals the feasible width inferred from the codes. Unsized codes alone can leave the width unknown. |
| 6.4.13(b) | 127 | ClockMux | Partial | [L10-clockmux](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve every external input and its selected range before comparing each mux arm with the bound output width. |
| 6.4.13(c) | 127 | ClockMux | Model | Evaluate overlapping selector matches in declaration order and check the selected input. Source order alone cannot prove priority behavior. |

### 6.4.14 OneHotScanGroup

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.14(a) | 128 | OneHotScanGroup | Partial | [L10-scan-group](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Verify actual external widths, any remaining simultaneous constraints on several ports and connections through other module scopes. |
| 6.4.14(b) | 128 | OneHotScanGroup | Partial | [L11-scan-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. [Selected output slices](ieee1687-review.md#one-hot-group-forwarding) are traced locally. Follow scan muxes, parent inputs and missing modules in an assembled network. |
| 6.4.14(c) | 128 | OneHotScanGroup | Runtime | Determine the active scan sources at each operation and verify exactly one contributes. |
| 6.4.14(d) | 128 | OneHotScanGroup | Model | Evaluate competing scan sources and verify the model represents the indeterminate result. |

### 6.4.15 OneHotDataGroup

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.15(a) | 130 | OneHotDataGroup | Partial | [L10-data-group](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Explicit selections give a minimum span. Bind external whole ports to determine whether the actual total exceeds the data group width. |
| 6.4.15(b) | 130 | OneHotDataGroup | Partial | Sum the data outputs of all addressed children, including modules absent from this document. |
| 6.4.15(d) | 130 | OneHotDataGroup | Partial | [L11-data-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Resolve missing modules and variable positions between unknown-width terms before judging every selected driver in a forwarded data output. |
| 6.4.15(e) | 130 | OneHotDataGroup | Model | Evaluate the enabling conditions to identify a unique contributor or produce the required unknown result. |

### 6.4.16 ScanInterface

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.16(a) | 132 | ScanInterface | Binding | Inspect the full set of interfaces at the handoff boundary. A source module alone does not identify that boundary. |
| 6.4.16(b) | 132 | ScanInterface | Partial | [R02](ieee1687-review.md#interface-and-chain-load-values) checks supplied numbers. [R03](ieee1687-review.md#black-box-client-defaults) requires defaults on identifiable clients. Resolve implicit or missing interfaces and mixed wiring in the complete design. Compare each default with the scan length after global reset. |
| 6.4.16(c) | 132 | ScanInterface | Binding | Obtain the black-box path definition and verify its net inversion from the supplied design evidence. |
| 6.4.16(d) | 132 | ScanInterface | Partial | Resolve implicit controls and scan endpoints supplied by parents before inferring every interface type. |
| 6.4.16(e) | 132 | ScanInterface | Partial | Complete implicit associations and external endpoints, then validate the port counts and membership for the inferred interface type. |
| 6.4.16(f) | 132 | ScanInterface | Partial | Complete implicit associations and external endpoints, then validate the port counts and membership for the inferred interface type. |
| 6.4.16(g) | 132 | ScanInterface | Partial | Complete implicit associations and external endpoints, then validate the port counts and membership for the inferred interface type. |
| 6.4.16(h) | 132 | ScanInterface | Partial | Complete implicit associations and external endpoints, then validate the port counts and membership for the inferred interface type. |
| 6.4.16(i) | 133 | ScanInterface | Partial | Determine incoming shift and other omitted control associations from the complete client-side wiring. |
| 6.4.16(j) | 133 | ScanInterface | Partial | Determine outgoing shift and other omitted control associations from the complete host-side wiring. |
| 6.4.16(m) | 133 | ScanInterface | Binding | Evaluate selection conditions across the network to show each interface can be selected uniquely. |
| 6.4.16(p) | 133 | ScanInterface | Partial | Resolve ambiguous interface types before deciding whether a declared chain is on a host. |

### 6.4.17 AccessLink

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.4.17(a) | 135 | AccessLink | Partial | Link the entire device hierarchy to determine whether the access link is at the permitted boundary. |
| 6.4.17(b) | 135 | AccessLink | Partial | Compare instructions with the entity and opcodes in the external BSDL description. |
| 6.4.17(c) | 135 | AccessLink | Partial | Count entities across the assembled device, including links declared outside the parsed file. |
| 6.4.17(e) | 135 | AccessLink | Partial | Resolve module definitions outside the document and confirm their interface membership and chain counts. |
| 6.4.17(f) | 135 | AccessLink | Partial | [R04](ieee1687-review.md#accesslink-scan-inputs) checks the selected input connections. Select each BSDL opcode and verify the actual chain order between the TAP endpoints. |
| 6.4.17(g) | 135 | AccessLink | Runtime | [R05](ieee1687-review.md#accesslink-active-signals) checks declarations and references. Load each opcode to verify that the listed signals become active and unlisted signals become inactive. |

### 6.5.2 Alias

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.5.2(a) | 136 | Alias | Partial | [L10-alias](ieee1687-review.md#paired-widths-and-bit-positions) checks paired width limits. Resolve the actual width of each whole external target when a possible assignment fits the alias. |
| 6.5.2(e) | 136 | Alias | Partial | Resolve target declarations and selected port functions along paths through unloaded modules. |
| 6.5.2(f) | 137 | Alias | Partial | Resolve references in other files and check where aliases of nonlocal targets are consumed. |
| 6.5.2(g) | 137 | Alias | Partial | Follow aliases across files to check indirect uses of deep hierarchical targets. |
| 6.5.2(h) | 137 | Alias | Partial | [L11-alias-bit](ieee1687-review.md#paired-widths-and-bit-positions) checks a fixed position. Include runtime end-state changes and unresolved destinations when comparing overlapping assignments with reset values. |
| 6.5.2(i) | 137 | Alias | Runtime | Resolve the entire alias and show a feasible schedule for simultaneous access to all required bits. |
| 6.5.2(j) | 137 | Alias | Partial | Add all external alias edges before concluding that the combined reference graph has no cycle. |

### 6.5.3 Enum (enumeration)

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.5.3(a) | 138 | Enum (enumeration) | Partial | Establish a target for entirely unsized tables with no known users and check any users supplied outside the input. |

### 6.5.4 Parameter and LocalParameter statements

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.5.4(b) | 140 | Parameter and LocalParameter statements | Partial | Verify parameter uses introduced by expanded references against their actual destinations and contexts. |
| 6.5.4(c) | 140 | Parameter and LocalParameter statements | Partial | Determine the target width at each indirect use of an unsized parameter after all overrides. |
| 6.5.4(d) | 140 | Parameter and LocalParameter statements | Partial | Supply external overrides and evaluate integer operands above 2^127−1. A wide declaration alone does not exceed this bound if sizing or inversion leaves a small known magnitude. |
| 6.5.4(e) | 140 | Parameter and LocalParameter statements | Partial | Check string versus numeric uses after transitive overrides and external references are bound. |

### 6.7 Inferring information in implicit ICL

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.7(a) | 142 | Inferring information in implicit ICL | Model | Infer unstated control connections from the bound nonbroadcast interfaces and verify their effective drivers. |
| 6.7(b) | 142 | Inferring information in implicit ICL | Model | Expand broadcast controls using explicit select associations and verify the resulting connections. |
| 6.7(c) | 142 | Inferring information in implicit ICL | Hardware | Check the physical TMS connections against the explicitly declared ports, including apparently implicit paths. |

### 6.8 Active values for control signals

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.8(a) | 142 | Active values for control signals | Model | Resolve the control polarities from Table 5 and any permitted overrides, then compare the modeled active values. |
| 6.8(b) | 142 | Active values for control signals | Model | Verify that the model leaves signals without a specified polarity unconstrained. |

## PDL

### 7.1 Purpose

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.1(a) | 143 | Purpose | Binding | Identify the handoff module and inspect the retargeter’s chosen destination in the assembled network. |

### 7.3 Read and write sequencing

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.3.2(a) | 145 | Read-write with capture-shift-update sequence | Runtime | Check the first observation in the scheduled capture, shift and update sequence against the pending read. |
| 7.3.2(b) | 145 | Read-write with capture-shift-update sequence | Runtime | Compare the final update cycle with every requested write to establish that the values have taken effect. |

### 7.6 PDL general rules

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.6(b) | 152 | PDL general rules | Partial | Bind parameter and argument types to the ICL model and evaluate runtime substitutions where literal argument checks stop. |
| 7.6(c) | 153 | PDL general rules | Runtime | Track the control value of every writable object throughout execution. |
| 7.6(d) | 153 | PDL general rules | Runtime | Track expected outputs and register values as procedures run and the network changes state. |
| 7.6(e) | 153 | PDL general rules | Runtime | Inspect initialization and fallback choices in the binary control state of the executing tool. |
| 7.6(f) | 153 | PDL general rules | Runtime | Inspect the initial expected state before the first operation to confirm it starts unknown. |
| 7.6(g) | 153 | PDL general rules | Runtime | Observe which state changes are committed and which expectations are cleared at each apply boundary. |
| 7.6(h) | 153 | PDL general rules | Runtime | Check the assumptions made by the execution engine when accessing asynchronous ports. |
| 7.6(i) | 153 | PDL general rules | Runtime | Compare the generated stimulus, measurements and scan actions with the procedure requests. |
| 7.6(j) | 153 | PDL general rules | Binding | Resolve the target procedure and its callees against the instantiated module tree to identify the full reset scope. |
| 7.6(k) | 153 | PDL general rules | Partial | [K05](pdl/pdl-block-review.md#leading-level-0-comments) adds leading and grouped comments to the checks for separators, continuations and terminators. T11 covers grouped literal expansions with continuations. Verify remaining substituted words against the complete grammar. |

### 7.8 PDL numbers

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.8(a) | 156 | PDL numbers | Binding | Look up the declared width and direction of each unsliced ICL object to interpret its bit order. |
| 7.8(b) | 156 | PDL numbers | Model | Materialize the value at the target width and check low-order alignment and the actual padding bits. |
| 7.8(c) | 156 | PDL numbers | Partial | Obtain the final width of unsliced objects, dynamically indexed slices and active chains before deciding whether values fit. |

### 7.9.2 Prefixes

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.2(a) | 158 | Prefixes | Partial | Compute the effective scope from the dynamic caller and instance path when a literal prefix alone is insufficient. |

### 7.9.3 iPDLLevel

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.3(a) | 159 | iPDLLevel | Partial | Inspect commands reached through level-1 Tcl control flow and dynamic dispatch. The parser never executes user scripts. |

### 7.9.4 iProcsForModule

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.4(a) | 160 | iProcsForModule | Binding | Load the ICL module library and identify the module in the selected namespace. |

### 7.9.5 iProc

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.5(c) | 161 | iProc | Binding | Compare procedure formals with the bound module’s declared parameters to detect collisions. |
| 7.9.5(d) | 161 | iProc | Partial | Account for definitions from other files and redefinitions reached conditionally at runtime to select the active procedure. |

### 7.9.6 iUseProcNameSpace

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.6(a) | 161 | iUseProcNameSpace | Partial | [Q02](pdl/pdl-block-review.md#procedure-call-namespaces) checks local selections. Resolve instance-qualified calls and namespaces loaded outside this file. |

### 7.9.7 iPrefix

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.7(a) | 162 | iPrefix | Binding | Resolve the prefix against the caller’s ICL instance and confirm that the relative path exists. |
| 7.9.7(b) | 162 | iPrefix | Partial | Apply dynamically computed prefixes and indices to bound paths across calls. |
| 7.9.7(c) | 162 | iPrefix | Partial | Recover the bound caller path when a prefix is cleared inside a nested procedure. |

### 7.9.8 iCall

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.8(a) | 163 | iCall | Partial | Resolve external and instance-qualified procedure calls in the current module and namespace. |
| 7.9.8(b) | 163 | iCall | Partial | Check definition order across the loaded file sequence and actual Tcl control flow. |
| 7.9.8(c) | 163 | iCall | Partial | Follow namespace changes through dynamically selected calls and imported definitions. |
| 7.9.8(d) | 163 | iCall | Partial | Determine the callee’s required formals and the expanded argument count for dynamic or external calls. |
| 7.9.8(e) | 163 | iCall | Partial | Determine the callee’s total formals and the expanded argument count for dynamic or external calls. |
| 7.9.8(f) | 163 | iCall | Partial | Equal parameter defaults can prove a one-bit range. Resolve other symbolic defaults against the module and the active procedure. |
| 7.9.8(g) | 163 | iCall | Partial | [M01–M03](pdl/pdl-block-review.md#direct-self-calls) follow repeated positional substitutions. Resolve expanded lists, dynamic argument mappings and substitutions beyond the reported work limit. |
| 7.9.8(h) | 163 | iCall | Partial | Resolve dynamic callees, verify actuals against the bound ICL objects and check the restored context after each return. |
| 7.9.8(i) | 163 | iCall | Runtime | Inspect the expanded procedure with its effective caller prefix and verify the resulting target paths. |
| 7.9.8(j) | 164 | iCall | Runtime | Verify initialization of the execution context on entry to each procedure. |

### 7.9.9 iReset

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.9(a) | 164 | iReset | Runtime | Compare control and expected state before and after the executed reset. |
| 7.9.9(b) | 164 | iReset | Binding | Resolve the effective reset path and confirm that the reset cannot affect modules outside the target. |
| 7.9.9(c) | 164 | iReset | Runtime | Map the requested reset to its actual sources and check the applied reset stimulus. |
| 7.9.9(d) | 164 | iReset | Runtime | Compare the generated synchronous reset sequence with the required TAP transitions. |
| 7.9.9(e) | 164 | iReset | Runtime | Check the actual reset sequence chosen when a synchronous reset has no TMS path. |

### 7.9.10 iRead

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.10(a) | 166 | iRead | Binding | Identify each read target in ICL and check its readability, including access exceptions and aliases. |
| 7.9.10(b) | 166 | iRead | Partial | Resolve whole-object widths, parameterized indices and dynamically supplied ranges from ICL and the active procedure arguments. |
| 7.9.10(c) | 166 | iRead | Binding | Look up the target’s associated ICL enumeration and check membership in that exact table. |
| 7.9.10(d) | 166 | iRead | Runtime | Inspect the expected state and comparison masks after the read request. |
| 7.9.10(e) | 166 | iRead | Runtime | Verify that a requested observation is scheduled when the corresponding apply executes. |
| 7.9.10(f) | 166 | iRead | Runtime | Compare the reported read with the first observation in the executed operation. |

### 7.9.11 iWrite

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.11(a) | 167 | iWrite | Binding | Resolve each write target, including aliases, and check writability and selection restrictions. |
| 7.9.11(b) | 167 | iWrite | Partial | Resolve whole-object widths, parameterized indices and dynamically supplied ranges from ICL and the active procedure arguments. |
| 7.9.11(c) | 167 | iWrite | Binding | Look up the target’s associated ICL enumeration and check membership in that exact table. |
| 7.9.11(d) | 167 | iWrite | Runtime | Retain the previous controlled values to check preservation of X positions and replacement of specified bits. |
| 7.9.11(e) | 168 | iWrite | Runtime | Inspect the final state of the apply group to verify every requested write has taken effect. |
| 7.9.11(f) | 168 | iWrite | Runtime | Trace the active broadcast path during the write and check that the actual destinations are permitted. |

### 7.9.12 iScan

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.12(a) | 170 | iScan | Binding | Bind the named scan interface and establish that it has the required client role. |
| 7.9.12(b) | 170 | iScan | Binding | Resolve the parallel subchain name in the selected ICL interface and check its membership. |
| 7.9.12(c) | 170 | iScan | Partial | Evaluate the active scan chain and dynamic lengths, then compare both payloads against the actual shift count. |
| 7.9.12(d) | 170 | iScan | Model | Construct the selected scan path and compare payload orientation and bit order with the chain endpoints. |
| 7.9.12(e) | 170 | iScan | Runtime | Track scan input and expected output state separately over successive scan operations. |
| 7.9.12(f) | 170 | iScan | Runtime | Check the effect of a nonstable shift on the state used by the next access. |
| 7.9.12(g) | 170 | iScan | Runtime | Repeat a stable scan and compare the selected path and resulting data over repeated execution. |
| 7.9.12(h) | 170 | iScan | Runtime | Resolve the active instruction register path and check eligibility of the selected client TAP at execution time. |
| 7.9.12(i) | 170 | iScan | Runtime | Measure the active stable chain length after reset and compare it with the requested scan. |

### 7.9.13 iOverrideScanInterface

The [K01 tests](pdl/pdl-block-review.md#scan-interface-override-options)
resolve the option spelling. Local scheduling of this command remains
unsupported, so the binding and execution checks below stay open.

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.13(a) | 171 | iOverrideScanInterface | Binding | Trace the requested capture path to a controllable source and determine whether it can be enabled. |
| 7.9.13(b) | 171 | iOverrideScanInterface | Runtime | Verify forced capture control on the selected interface during the override. |
| 7.9.13(c) | 171 | iOverrideScanInterface | Runtime | Trace all reads during the override to rule out use of a disabled capture path. |
| 7.9.13(d) | 172 | iOverrideScanInterface | Binding | Trace the requested update path to a controllable source and determine whether it can be enabled. |
| 7.9.13(e) | 172 | iOverrideScanInterface | Runtime | Verify forced update control on the selected interface during the override. |
| 7.9.13(f) | 172 | iOverrideScanInterface | Runtime | Trace all writes during the override to rule out use of a disabled update path. |
| 7.9.13(g) | 172 | iOverrideScanInterface | Binding | Inspect the bound instance’s broadcast declaration and the selected interface before authorizing broadcast. |
| 7.9.13(h) | 172 | iOverrideScanInterface | Runtime | Inspect activation and the data copied to each broadcast recipient. |
| 7.9.13(i) | 172 | iOverrideScanInterface | Runtime | Compare the active length of the target chain with every follower at the time of broadcast. |
| 7.9.13(j) | 172 | iOverrideScanInterface | Runtime | Track the effective override across calls and subsequent operations until it changes. |
| 7.9.13(k) | 172 | iOverrideScanInterface | Binding | Trace the scan input to all consumers in the active topology to identify shared paths. |
| 7.9.13(l) | 172 | iOverrideScanInterface | Binding | Compare broadcast write widths across every selected register after resolving the fanout. |
| 7.9.13(m) | 172 | iOverrideScanInterface | Runtime | Verify broadcast starts only when requested by the user in the executed command sequence. |
| 7.9.13(n) | 172 | iOverrideScanInterface | Runtime | Compare actual broadcast loads with all requested data after scheduling. |
| 7.9.13(o) | 172 | iOverrideScanInterface | Runtime | Track enabled broadcasts until they are disabled and check how the engine handles conflicts. |
| 7.9.13(p) | 172 | iOverrideScanInterface | Runtime | Inspect every chain on the active interface to establish the scope of the override. |

### 7.9.14 iApply

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.14(a) | 173 | iApply | Runtime | Compare all direct and indirect scan register writes with the updates actually performed. |
| 7.9.14(b) | 173 | iApply | Runtime | Trace callback execution and show that its accesses are isolated within the apply group. |
| 7.9.14(c) | 173 | iApply | Runtime | Compare update cycle numbers for writes requested together. |
| 7.9.14(d) | 173 | iApply | Runtime | Inspect the merged schedule for preservation of updates required to occur together. |

### 7.9.15 iClock

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.15(a) | 174 | iClock | Binding | Resolve the clock name in the active ICL scope and check its port class. |
| 7.9.15(b) | 174 | iClock | Runtime | Trace the clock network through sensitized paths and compare the delivered clock with the request. |

### 7.9.16 iClockOverride

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.16(a) | 175 | iClockOverride | Binding | Identify the bound outgoing clock port and its underlying clock network. |
| 7.9.16(b) | 175 | iClockOverride | Binding | Resolve the replacement clock source and verify its legal connection to the destination. |
| 7.9.16(c) | 175 | iClockOverride | Runtime | Check the effective multiplier and resulting clock rate while the override is active. |
| 7.9.16(d) | 175 | iClockOverride | Runtime | Check the effective divider and resulting clock rate while the override is active. |
| 7.9.16(e) | 175 | iClockOverride | Runtime | Track whether the original clock source is retained or replaced in the effective clock network. |

### 7.9.17 iRunLoop

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.17(a) | 176 | iRunLoop | Binding | Check the referenced system clock’s ICL port class in the targeted instance. |
| 7.9.17(b) | 176 | iRunLoop | Runtime | Count actual system clock cycles between the scheduled loop boundaries. |
| 7.9.17(c) | 176 | iRunLoop | Runtime | Count actual TCK cycles between the scheduled loop boundaries. |
| 7.9.17(d) | 176 | iRunLoop | Runtime | Compare elapsed time in the generated pattern with the requested minimum duration. |
| 7.9.17(e) | 176 | iRunLoop | Partial | Track pending reads and writes across dynamic calls and conditional execution before the loop. |
| 7.9.17(f) | 176 | iRunLoop | Runtime | Check that later operations start only after the required wait has elapsed. |
| 7.9.17(g) | 176 | iRunLoop | Partial | [M06](pdl/pdl-block-review.md#direct-self-calls) checks re-entry. [M07–M26](pdl/pdl-block-review.md#distinct-clock-paths) count paths and group arguments for up to 16 choices per use. Check up to 12 paths together. Recheck after inferring required values and after combining paths with the same required alternatives. Count single-use alternatives by argument within each set. Combine the first and last 12 remaining paths within a limit of 4,096 stored coverage masks. Count arguments that can fill any one gap from their first available path onward. Skip assignments that cannot extend the first 12 paths. If the first search runs out of storage, retry with one-path choices deferred from the second path. Keep first-path choices explicit. Resolve conflicts outside that selection or budget, wider choices, correlated indices, opaque arguments and dynamic calls against the connected clock network. |

### 7.9.18 iMerge

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.18(a) | 177 | iMerge | Partial | Resolve Tcl expansions and dynamic procedure bodies before determining which commands enter a merge. |
| 7.9.18(b) | 177 | iMerge | Runtime | Compare emitted note positions with the expanded calls in the merged pattern. |
| 7.9.18(c) | 177 | iMerge | Runtime | Inspect independent expansion of each merged call before the scheduler interleaves operations. |
| 7.9.18(d) | 177 | iMerge | Partial | Track queue state at merge entry along every executed path, including external calls. |
| 7.9.18(e) | 177 | iMerge | Runtime | Inspect how the participating calls share control and expected state during execution. |
| 7.9.18(f) | 177 | iMerge | Partial | Check the queue at each actual return. A recursive call alone establishes neither termination nor the queue state on return. |
| 7.9.18(g) | 178 | iMerge | Runtime | Compare the combined state after the merge with the effects of all participating calls. |
| 7.9.18(h) | 178 | iMerge | Runtime | Trace resource ownership through the interleaved schedule to detect conflicting accesses. |
| 7.9.18(i) | 178 | iMerge | Runtime | Compare the operation order within each original call with the interleaved schedule. |
| 7.9.18(j) | 178 | iMerge | Runtime | Measure each loop in the interleaved schedule to verify the requested minimum wait. |
| 7.9.18(k) | 178 | iMerge | Partial | Inspect dynamic and external callees for resets inside the active merge. |

### 7.9.19 iTake

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.19(a) | 178 | iTake | Partial | Look up the named object in the bound module and confirm that it is an ICL resource. |
| 7.9.19(b) | 178 | iTake | Runtime | Check that a reservation covers the actual instance contents and nested objects. |
| 7.9.19(c) | 178 | iTake | Runtime | Verify that other merged calls cannot modify reserved resources during the reservation. |
| 7.9.19(d) | 179 | iTake | Runtime | Compare writes already applied to reserved objects with subsequent changes made by the retargeter. |
| 7.9.19(e) | 179 | iTake | Runtime | Track reservation ownership across the executed call stack. |
| 7.9.19(f) | 179 | iTake | Runtime | Inspect the flattened operation stream to ensure reservations survive expansion. |

### 7.9.20 iRelease

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.20(a) | 179 | iRelease | Binding | Look up the named object in the bound module and confirm that it is an ICL resource. |
| 7.9.20(b) | 179 | iRelease | Runtime | Check the ownership table for the instance and its nested resources after release. |
| 7.9.20(c) | 179 | iRelease | Runtime | Observe when changes from other merged calls become permissible after release. |
| 7.9.20(d) | 179 | iRelease | Runtime | Inspect retargeter access to the released objects after the reservation ends. |
| 7.9.20(e) | 179 | iRelease | Runtime | Verify that the caller observes the changed ownership state when the callee returns. |
| 7.9.20(f) | 179 | iRelease | Runtime | Compare the releasing context with the actual owner at the time of release. |

### 7.9.21 iNote

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.21(b) | 180 | iNote | Runtime | Compare note text and ordering in the generated pattern with the executed note commands. |

### 7.9.22 iState

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 7.9.22(a) | 182 | iState | Binding | Resolve state targets to registers or permitted top-level ports in the assembled hierarchy. |
| 7.9.22(b) | 182 | iState | Partial | Resolve whole-object widths, parameterized indices and dynamically supplied ranges from ICL and the active procedure arguments. |
| 7.9.22(c) | 182 | iState | Partial | Follow the prior simulated state and unknown-bit history to establish the effect of each X bit. |
| 7.9.22(d) | 182 | iState | Runtime | Verify the default effect on both the control and expected state models. |
| 7.9.22(e) | 182 | iState | Runtime | Replay overlapping assignments and check the final value of each affected bit. |
| 7.9.22(f) | 182 | iState | Runtime | Inspect the recorded write history for the target after the state command. |
| 7.9.22(g) | 182 | iState | Runtime | Inspect the recorded read history for the target after the state command. |
| 7.9.22(h) | 182 | iState | Runtime | Inspect the recorded comparison results for the target after the state command. |
| 7.9.22(i) | 182 | iState | Runtime | Compare operation queues and physical output before and after the state command to exclude side effects. |

## PDL level 1

### 8.4 Level-1 commands

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 8.4.1(a) | 185 | iGetReadData | Runtime | Check the binary representation returned for actual sampled data. |
| 8.4.1(b) | 185 | iGetReadData | Runtime | Check the hexadecimal representation returned for actual sampled data. |
| 8.4.1(c) | 185 | iGetReadData | Runtime | Check the decimal representation returned for actual sampled data. |
| 8.4.1(d) | 185 | iGetReadData | Runtime | Inspect the default readback representation when no format is specified. |
| 8.4.1(e) | 185 | iGetReadData | Runtime | Compare the returned result length with the effective object or scan width. |
| 8.4.1(f) | 186 | iGetReadData | Binding | Resolve the command’s target and check actual read access, including aliases and client restrictions. |
| 8.4.1(g) | 186 | iGetReadData | Binding | Bind the named scan interface and establish that it has the required client role. |
| 8.4.1(h) | 186 | iGetReadData | Binding | Resolve the parallel subchain name in the selected ICL interface and check its membership. |
| 8.4.1(i) | 186 | iGetReadData | Runtime | Compare the returned value with the first sample in the actual read operation. |
| 8.4.1(j) | 186 | iGetReadData | Runtime | Reconstruct the latest read for each bit across overlapping reads. |
| 8.4.1(k) | 186 | iGetReadData | Runtime | Check binary output for a bit with no prior read in the execution history. |
| 8.4.1(l) | 186 | iGetReadData | Runtime | Check hexadecimal output for a digit containing only unread bits. |
| 8.4.1(m) | 186 | iGetReadData | Runtime | Check hexadecimal output for a digit containing both read and unread bits. |
| 8.4.1(n) | 186 | iGetReadData | Runtime | Check the decimal result when the requested range includes unread bits. |
| 8.4.2(a) | 187 | iGetMiscompares | Runtime | Compare the length of the returned miscompare mask with the bound target width. |
| 8.4.2(b) | 187 | iGetMiscompares | Binding | Resolve the command’s target and check actual read access, including aliases and client restrictions. |
| 8.4.2(c) | 187 | iGetMiscompares | Binding | Bind the named scan interface and establish that it has the required client role. |
| 8.4.2(d) | 187 | iGetMiscompares | Binding | Resolve the parallel subchain name in the selected ICL interface and check its membership. |
| 8.4.2(e) | 187 | iGetMiscompares | Runtime | Reconstruct the latest comparison per bit, including unknown or unavailable comparisons. |
| 8.4.2(f) | 187 | iGetMiscompares | Runtime | Inspect the prefix of a binary miscompare result produced by the running tool. |
| 8.4.2(g) | 187 | iGetMiscompares | Runtime | Inspect the prefix of a hexadecimal miscompare result produced by the running tool. |
| 8.4.2(h) | 187 | iGetMiscompares | Runtime | Verify the default binary prefix and representation for actual miscompare data. |
| 8.4.3(a) | 188 | iGetStatus | Runtime | Compare the reported status with the number of failing bits in the comparison history. |
| 8.4.3(b) | 188 | iGetStatus | Runtime | Read the counter twice and verify that a clearing read returns the previous count before clearing it. |
| 8.4.3(c) | 188 | iGetStatus | Runtime | Compare each counter increment with the number of failing bits in the operation. |
| 8.4.4(a) | 188 | iSetFail | Runtime | Exercise the quit option and verify termination of the active procedure. |

## Recommendations

| Provision | Page | Subject | Status | Remaining check and reason |
|---|---:|---|---|---|
| 6.3.3(c) recommendation | 60 | ICL keywords | Advisory | Review identifiers for confusing keyword reuse. The grammar allows these names, so an unconditional rejection would remove legal inputs. |
| 6.4.4(f) recommendation | 74 | UseNameSpace | Advisory | Review namespace choices with the IP provider. Integration naming guidance depends on the delivered library. |
| 7.6(l) recommendation | 153 | PDL general rules | Advisory | Review whether boundary resets were requested in the test plan. The parser cannot infer that intent. |
| 7.9.21(c) recommendation | 180 | iNote | Advisory | Review whether the notes explain the procedure with enough detail for its intended users. |
| 7.9.21(d) recommendation | 180 | iNote | Advisory | Compare status messages with the intended diagnostic milestones of the test plan. |
