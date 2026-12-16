# IEEE 1687 rule ownership and follow-up

Use this handoff to assign work after the S01–S07 parser review at `61f5313`.
**Start with the 66 follow-up rules.** Each has a parser prerequisite
and a specific downstream check below. Some checks already have tests.
Look for a reproducible failure before changing code.

The [T11–T13 parser audit](ieee1687-review.md#continued-lists-wide-indices-and-split-ports)
adds evidence for 17 other IDs. The downstream assignments below still apply.

## Assignment index

Each of the 492 lettered rules in IEEE Std 1687-2014 Clauses 6–8 has one
primary owner here. Assign the next check to the stage that can observe
the relevant result. Multiple stages may contribute evidence. The 109
Local rules belong to parser maintenance. The other 383 still have open
questions in the [parser assessment](ieee1687-remaining.md). The 66 are
a subset of those 383. The 12 permissions and five recommendations are
outside the rule count.

| Primary owner | From the 66 | Other unfinished | Local maintenance | All rules |
|---|---:|---:|---:|---:|
| [Parser](#parser) | 0 | 7 | 109 | 116 |
| [Binding and elaboration](#binding-and-elaboration) | 26 | 146 | 0 | 172 |
| [Network model](#network-model) | 3 | 36 | 0 | 39 |
| [Retargeting and scheduling](#retargeting-and-scheduling) | 19 | 44 | 0 | 63 |
| [Pattern generation](#pattern-generation) | 4 | 5 | 0 | 9 |
| [Procedure execution](#procedure-execution) | 6 | 46 | 0 | 52 |
| [Readback and results](#readback-and-results) | 8 | 14 | 0 | 22 |
| [Hardware verification](#hardware-verification) | 0 | 18 | 0 | 18 |
| [Standards interpretation](#standards-interpretation) | 0 | 1 | 0 | 1 |
| **Total** | **66** | **317** | **109** | **492** |

The [S01–S07 review](ieee1687-review.md#additional-parser-checks) linked
150 distinct rules. Of these, 84 have Local or Partial parser checks.
The other 66 carry the [rule matrix](ieee1687-rules.md) labels Binding
(26), Model (1) and Runtime (39). They split across six downstream owners
below. For example, clock overrides
take effect during execution, but the clock model determines their
effective multiplier and divider. A scheduler picks an update cycle.
The generator must preserve it in the emitted pattern.

## How to take a rule

1. Pick one owner and start with its **From the 66** table. Search the
   [remaining checks](ieee1687-remaining.md) by exact rule ID for the open
   question. Use the [inventory](../../../tests/cases/ieee1687/rules.csv)
   and [fixtures](../../../tests/cases/ieee1687/validation.json) to find
   existing examples. Page numbers are printed pages of IEEE Std 1687-2014.
   Add 14 for the PDF page.
2. Check the cited rule and follow the [implementation flow](../../src/pattern/architecture.md).
   Compare with [known generator limitations](../../src/pattern/remaining-work.md).
   Use an existing downstream test or create a small reproducer with a
   contrasting control. Record the top, relevant bindings, initial state,
   tool revision, command, expected observation and actual result.
3. Report one outcome per rule. Link passing evidence and its limits,
   reproduce and fix a confirmed defect, or name the missing input or
   unsupported operation. Keep a parser prerequisite, a modeled replay
   and a device measurement distinct. Change the parser assessment only
   when the parser evidence changes.

## Worked example

For **§8.4.2(f), p. 187**, S02 rejects conflicting result formats.
The downstream question is whether `iGetMiscompares value -bin` returns a mask
with the `0b` prefix. The [runtime](../../../src/pattern/pattern_runtime.cc)
uses `HistoryValue` and `FormatHistory`. From the repository root with
`build/icl-pattern-generation` available, run the existing
[modeled readback test](../../../tests/src/pattern/test_modeled_data_readback.py).

```sh
python3 -B tests/src/pattern/test_modeled_data_readback.py build/icl-pattern-generation ModeledDataReadback.test_actual_storage_outputs_and_aliases
```

This passed at `61f5313`. The test expects `0b1001` for the register and
its output, and `0b0110` for the inverted alias. It covers the modeled
data path. Check other supported paths such as raw client scans separately.
A missing parser verdict alone gives no reason to change the formatter.

## Parser

Check tokens, grammar, local types and constraints decidable in one document. Preserve strict and compatibility behavior and diagnostic locations.

Start with the [ICL validator](../../../src/icl/icl_validation.cc), [PDL document](../../../src/pdl/pdl_document.cc) and [IEEE runner](../../../tests/src/test_ieee1687.py).

**Unfinished rules**

| Review task | Rule IDs |
|---|---|
| Check productions, grouping, separators and substituted word boundaries | 6.3.4(a), 7.6(k) |
| Check representability of sizes and index arithmetic before binding | 6.3.8(b), 6.3.10.4.1(c), 6.3.10.4.2(c) |
| Follow a scalar high shift enable through two local child bindings, with zero and unknown controls | 6.4.6.8(d) |
| Check static clock prerequisites beyond the current path and search limits. Defer dynamic arguments to execution | 7.9.17(g) |

**Local maintenance**

| Review task | Rule IDs |
|---|---|
| Maintain existing local ICL checks for tokens, names and values | 6.3.2(a), 6.3.2(b), 6.3.3(a), 6.3.6(a), 6.3.6(b), 6.3.7(a), 6.3.7(b), 6.3.7(c), 6.3.7(d), 6.3.8(a), 6.3.8(c), 6.3.8(d), 6.3.8(e), 6.3.8(f), 6.3.8(k), 6.3.9(a), 6.3.10.1(a), 6.3.10.1(b), 6.3.10.2(a), 6.3.10.2(b), 6.3.10.3(a), 6.3.10.4.1(a), 6.3.10.4.1(b), 6.3.10.4.2(a), 6.3.10.4.2(b), 6.3.10.4.2(d), 6.3.10.5(a), 6.3.10.5(b), 6.3.10.5(c), 6.3.11(b), 6.3.12(m) |
| Maintain local module and port checks | 6.4.3(a), 6.4.3(b), 6.4.4(a), 6.4.4(b), 6.4.4(c), 6.4.4(d), 6.4.4(e), 6.4.5(c), 6.4.5(d), 6.4.5(e), 6.4.5(f), 6.4.5(g), 6.4.5(h), 6.4.6.1(a), 6.4.6.2(a), 6.4.6.2(c), 6.4.6.6(a), 6.4.6.6(b), 6.4.6.7(a), 6.4.6.7(d), 6.4.6.8(a), 6.4.6.9(a), 6.4.6.10(a), 6.4.6.11(d), 6.4.6.14(a), 6.4.6.14(d), 6.4.6.15(a), 6.4.6.16(a), 6.4.6.16(b), 6.4.6.18(a), 6.4.6.20(a), 6.4.6.20(d), 6.4.6.20(e), 6.4.6.20(g), 6.4.6.22(b), 6.4.6.22(e), 6.4.6.23(a), 6.4.6.23(b), 6.4.6.25(a), 6.4.6.26(a) |
| Maintain other local ICL checks | 6.4.7(b), 6.4.7(c), 6.4.7(p), 6.4.8(b), 6.4.8(d), 6.4.8(f), 6.4.8(g), 6.4.8(s), 6.4.8(t), 6.4.9(a), 6.4.9(d), 6.4.9(e), 6.4.9(j), 6.4.9(p), 6.4.10(a), 6.4.10(d), 6.4.10(g), 6.4.15(c), 6.4.16(k), 6.4.16(l), 6.4.16(n), 6.4.16(o), 6.4.16(q), 6.4.17(d), 6.5.2(b), 6.5.2(c), 6.5.2(d), 6.5.3(b), 6.5.3(c), 6.5.4(a), 6.5.4(f), 6.5.5(a), 6.5.5(b) |
| Maintain local PDL checks | 7.6(a), 7.9.3(b), 7.9.5(a), 7.9.5(b), 7.9.21(a) |

## Binding and elaboration

Load the input set and select the top. Resolve instances, overrides, bit ranges, procedure scopes and permitted targets. Compare the resolved object with a deliberately wrong binding.

Start with the [Design](../../../src/pattern/pattern_design.cc), [netlist](../../../src/pattern/pattern_netlist.cc), [runtime target lookup](../../../src/pattern/pattern_runtime.cc) and [netlist tests](../../../tests/src/pattern/pattern_netlist_test.cc).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 6.4.9(w) | 121 | DataRegister | S06 checks the substituted names. Resolve the callback namespace to an ICL module above the register in its logical hierarchy, including any specified subnamespace. |
| 7.6(j) | 153 | PDL general rules | Resolve the target procedure and its callees against the instantiated module tree to identify the full reset scope. |
| 7.9.4(a) | 160 | iProcsForModule | Load the ICL module library and identify the module in the selected namespace. |
| 7.9.7(a) | 162 | iPrefix | Resolve the prefix against the caller’s ICL instance and confirm that the relative path exists. |
| 7.9.9(b) | 164 | iReset | Resolve the effective reset path and confirm that the reset cannot affect modules outside the target. |
| 7.9.10(a) | 166 | iRead | Identify each read target in ICL and check its readability, including access exceptions and aliases. |
| 7.9.10(c) | 166 | iRead | Look up the target’s associated ICL enumeration and check membership in that exact table. |
| 7.9.11(a) | 167 | iWrite | Resolve each write target, including aliases, and check writability and selection restrictions. |
| 7.9.11(c) | 167 | iWrite | Look up the target’s associated ICL enumeration and check membership in that exact table. |
| 7.9.12(a) | 170 | iScan | Bind the named scan interface and establish that it has the required client role. |
| 7.9.12(b) | 170 | iScan | Resolve the parallel subchain name in the selected ICL interface and check its membership. |
| 7.9.13(a) | 171 | iOverrideScanInterface | Resolve the capture enable of each referenced interface and check its data signal source. |
| 7.9.13(d) | 172 | iOverrideScanInterface | Resolve the update enable of each referenced interface and check its data signal source. |
| 7.9.13(g) | 172 | iOverrideScanInterface | Check each broadcast interface against the owning instance’s AllowBroadcastOnScanInterface list. |
| 7.9.15(a) | 174 | iClock | Resolve the clock name in the active ICL scope and check its port class. |
| 7.9.16(a) | 175 | iClockOverride | Resolve the overridden clock to a ToClockPort. |
| 7.9.16(b) | 175 | iClockOverride | Resolve the replacement source to a ClockPort or ToClockPort. |
| 7.9.17(a) | 176 | iRunLoop | Check the referenced system clock’s ICL port class in the targeted instance. |
| 7.9.20(a) | 179 | iRelease | Look up the named object in the bound module and confirm that it is an ICL resource. |
| 7.9.22(a) | 182 | iState | Resolve state targets to registers or permitted top-level ports in the assembled hierarchy. |
| 8.4.1(f) | 186 | iGetReadData | Resolve the command’s target and check actual read access, including aliases and client restrictions. |
| 8.4.1(g) | 186 | iGetReadData | Bind the named scan interface and establish that it has the required client role. |
| 8.4.1(h) | 186 | iGetReadData | Resolve the parallel subchain name in the selected ICL interface and check its membership. |
| 8.4.2(b) | 187 | iGetMiscompares | Resolve the command’s target and check actual read access, including aliases and client restrictions. |
| 8.4.2(c) | 187 | iGetMiscompares | Bind the named scan interface and establish that it has the required client role. |
| 8.4.2(d) | 187 | iGetMiscompares | Resolve the parallel subchain name in the selected ICL interface and check its membership. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Identify handoff modules, scan reachability, path membership and interface selection | 6.4.5(i), 6.4.5(j), 6.4.5(l), 6.4.6.23(c), 6.4.16(a), 6.4.16(c), 6.4.16(m), 7.1(a) |
| Check addressed access, predictable capture and selectable data sources | 6.4.6.25(b), 6.4.6.26(b), 6.4.8(j), 6.4.9(l), 6.4.9(n), 6.4.9(o) |
| Check target widths, procedure parameters and broadcast consumers | 7.8(a), 7.9.5(c), 7.9.13(k), 7.9.13(l) |
| Resolve final consumer widths, range ordering, aliases and signal functions | 6.3.5(a), 6.3.8(g), 6.3.8(h), 6.3.8(i), 6.3.8(j), 6.3.8(l), 6.3.10.4.2(e), 6.3.10.5(d), 6.3.10.5(e), 6.3.11(c), 6.3.12(a), 6.3.12(b), 6.3.12(c), 6.3.12(d), 6.3.12(e), 6.3.12(f), 6.3.12(g), 6.3.12(h), 6.3.12(i), 6.3.12(j), 6.3.12(k), 6.3.12(l) |
| Link ordered inputs, identify the top and check instance edges and parameters | 6.4.5(a), 6.4.5(b), 6.4.7(a), 6.4.7(d), 6.4.7(e), 6.4.7(f), 6.4.7(g), 6.4.7(h), 6.4.7(i), 6.4.7(j), 6.4.7(k), 6.4.7(l), 6.4.7(m), 6.4.7(n), 6.4.7(o), 6.4.7(q), 6.4.7(w) |
| Trace external sources, select membership and complete port ranges | 6.4.6.2(b), 6.4.6.2(d), 6.4.6.4(a), 6.4.6.5(a), 6.4.6.7(b), 6.4.6.7(c), 6.4.6.8(b), 6.4.6.9(b), 6.4.6.9(c), 6.4.6.10(b), 6.4.6.10(c), 6.4.6.11(a), 6.4.6.12(a), 6.4.6.12(b), 6.4.6.12(c) |
| Resolve reset, TAP and clock wiring across module boundaries | 6.4.6.13(d), 6.4.6.14(b), 6.4.6.14(g), 6.4.6.15(c), 6.4.6.16(d), 6.4.6.19(b), 6.4.6.20(b), 6.4.6.20(c), 6.4.6.21(b), 6.4.6.22(c), 6.4.6.22(h), 6.4.6.23(d) |
| Bind address, register data, enable, reset and capture endpoints | 6.4.6.24(b), 6.4.6.25(c), 6.4.6.26(d), 6.4.8(c), 6.4.8(e), 6.4.8(i), 6.4.8(p), 6.4.9(b), 6.4.9(c), 6.4.9(k), 6.4.9(m), 6.4.9(q), 6.4.9(t), 6.4.9(u), 6.4.9(v) |
| Resolve external widths, enum ownership, selectors and group endpoints | 6.4.10(b), 6.4.10(c), 6.4.10(f), 6.4.10(h), 6.4.10(k), 6.4.11(a), 6.4.11(b), 6.4.12(a), 6.4.12(b), 6.4.13(a), 6.4.13(b), 6.4.14(a), 6.4.14(b), 6.4.15(a), 6.4.15(b), 6.4.15(d) |
| Determine scan interface type, membership and defaults. Link AccessLink to the device and BSDL | 6.4.16(b), 6.4.16(d), 6.4.16(e), 6.4.16(f), 6.4.16(g), 6.4.16(h), 6.4.16(i), 6.4.16(j), 6.4.16(p), 6.4.17(a), 6.4.17(b), 6.4.17(c), 6.4.17(e) |
| Trace aliases across files and check parameter substitutions and enum consumers | 6.5.2(a), 6.5.2(e), 6.5.2(f), 6.5.2(g), 6.5.2(j), 6.5.3(a), 6.5.4(b), 6.5.4(c), 6.5.4(d), 6.5.4(e) |
| Resolve argument types, namespaces, operand widths and reservations against ICL | 7.6(b), 7.8(c), 7.9.6(a), 7.9.8(a), 7.9.10(b), 7.9.11(b), 7.9.19(a), 7.9.22(b) |

## Network model

Derive implicit connections and evaluate values, polarity, widths and clocks on a bound network. Compare against explicit connections or a small truth table.

Start with the [Logic](../../../src/pattern/pattern_logic.cc), [state](../../../src/pattern/pattern_state.cc), [clock](../../../src/pattern/pattern_clock.cc) and [state tests](../../../tests/src/pattern/pattern_state_test.cc).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 6.4.12(c) | 126 | DataMux | Use two overlapping codes with different data. Swap their order and verify that the selected data follows the first match. |
| 7.9.16(c) | 175 | iClockOverride | Compare the effective multiplier with and without the override. Check the inherited ICL value when omitted. |
| 7.9.16(d) | 175 | iClockOverride | Compare the effective divider with and without the override. Check the inherited ICL value when omitted. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Materialize bus mappings, tied controls, implicit routes and active levels | 6.4.6.6(c), 6.4.6.7(f), 6.4.6.8(c), 6.4.6.13(a), 6.4.6.13(b), 6.4.6.14(c), 6.4.6.14(f), 6.4.6.16(c), 6.4.6.21(a), 6.4.6.22(d), 6.4.6.22(g), 6.4.6.24(a), 6.4.6.26(c), 6.4.7(s), 6.4.7(t), 6.4.7(u), 6.4.7(v), 6.7(a), 6.7(b), 6.8(a), 6.8(b) |
| Evaluate clock equivalence, period, multiplier, divider and active override source | 6.4.6.17(a), 6.4.6.18(b), 6.4.6.20(f), 6.4.6.20(h), 6.4.6.20(i), 6.4.6.20(j), 7.9.16(e) |
| Evaluate inversions, expressions, prioritized muxes, one-hot selection and sized values | 6.3.11(a), 6.4.10(e), 6.4.10(i), 6.4.11(c), 6.4.13(c), 6.4.14(d), 6.4.15(e), 7.8(b) |

## Retargeting and scheduling

Choose an accessible path and legal order for the requested operations. Trace the selected routes and controls across each phase, including an infeasible case. Replay the schedule against the model.

Start with the [Scheduler](../../../src/pattern/pattern_scheduler.cc), [merge](../../../src/pattern/pattern_merge.cc), [resources](../../../src/pattern/pattern_resources.cc) and [scheduler tests](../../../tests/src/pattern/pattern_scheduler_test.cc).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 6.4.6.4(b) | 84 | CaptureEnPort | Check the selected mux path and propagated enable during actual capture cycles. |
| 6.4.6.5(b) | 86 | UpdateEnPort | Check the selected mux path and propagated enable during actual update cycles. |
| 6.4.6.9(d) | 91 | ToCaptureEnPort | Check the selected mux path and propagated enable during actual capture cycles. |
| 6.4.6.10(d) | 92 | ToUpdateEnPort | Check the selected mux path and propagated enable during actual update cycles. |
| 6.4.6.13(e) | 96 | ResetPort | Observe reset mux selections during normal operation to confirm that the intended reset path is sensitized. |
| 6.4.6.13(f) | 96 | ResetPort | Observe mux choices during TRST assertion and confirm the required reset path is active. |
| 6.4.6.14(h) | 98 | ToResetPort | Observe reset mux selections during normal operation to confirm that the intended reset path is sensitized. |
| 6.4.6.14(i) | 98 | ToResetPort | Observe mux choices during TRST assertion and confirm the required reset path is active. |
| 6.4.6.15(d) | 99 | TMSPort | Observe the selected TMS route through the active TAP during retargeted operation. |
| 6.4.6.16(e) | 100 | ToTMSPort | Observe the selected TMS route through the active TAP during retargeted operation. |
| 6.4.6.21(c) | 105 | TRSTPort | Trace the selected TRST path during normal operation, including any data-controlled mux. |
| 6.4.6.21(d) | 105 | TRSTPort | Trace the selected TRST path during assertion and verify that reset reaches the required targets. |
| 6.4.6.22(i) | 106 | ToTRSTPort | Trace the selected TRST path during normal operation, including any data-controlled mux. |
| 6.4.6.22(j) | 106 | ToTRSTPort | Trace the selected TRST path during assertion and verify that reset reaches the required targets. |
| 7.9.12(g) | 170 | iScan | Repeat `-stable` and compare the length of the black-box serial network across repetitions. |
| 7.9.12(h) | 170 | iScan | Trace `-ir` through SHIFT_IR on a client TAP. Try an ineligible interface and check the diagnostic. |
| 7.9.13(b) | 171 | iOverrideScanInterface | Trace the capture source during the override and verify zero for off and one for on. |
| 7.9.13(e) | 172 | iOverrideScanInterface | Trace the update source during the override and verify zero for off and one for on. |
| 7.9.14(c) | 173 | iApply | For `-together`, compare update cycle numbers for all writes. Also try an impossible combination and check rejection. Replay the emitted cycles. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Trace output enable, selection and capture or update propagation for each active interface | 6.4.6.7(e), 6.4.6.11(b), 6.4.6.11(c) |
| Select chains and opcode routes, check broadcasts and satisfy alias end states | 6.4.7(r), 6.4.7(x), 6.4.14(c), 6.4.17(f), 6.4.17(g), 6.5.2(h), 6.5.2(i) |
| Plan captures, updates, resets, callbacks and clock paths across apply groups | 7.3.2(a), 7.3.2(b), 7.9.9(c), 7.9.9(e), 7.9.10(e), 7.9.11(e), 7.9.11(f), 7.9.14(a), 7.9.14(b), 7.9.14(d), 7.9.15(b) |
| Resolve active scan lengths, stable paths and instruction scan eligibility | 7.9.12(c), 7.9.12(d), 7.9.12(i) |
| Enforce overrides, broadcast eligibility and data consistency over the selected routes | 7.9.13(c), 7.9.13(f), 7.9.13(h), 7.9.13(i), 7.9.13(m), 7.9.13(n), 7.9.13(o), 7.9.13(p) |
| Check interleaving, reservations and resource release | 7.9.18(h), 7.9.18(i), 7.9.19(b), 7.9.19(c), 7.9.19(d), 7.9.19(e), 7.9.19(f), 7.9.20(b), 7.9.20(c), 7.9.20(d), 7.9.20(e), 7.9.20(f) |

## Pattern generation

Inspect the generated PDL or STIL and replay it. Compare observable events, ordering, edge counts and elapsed time with the request. If the internal schedule is already wrong, trace back to retargeting.

Start with the [Generator](../../../src/pattern/icl_pattern_generation_main.cc), [STIL](../../../src/pattern/pattern_stil.cc), [clock serialization tests](../../../tests/src/pattern/test_clock_period_serialization.py) and [system clock tests](../../../tests/src/pattern/test_system_clocks.py).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 7.9.9(d) | 164 | iReset | Replay `-sync` with TRST present. Check the synchronous AccessLink reset sequence against the emitted TAP transitions. |
| 7.9.17(b) | 176 | iRunLoop | Count cycles on the selected system clock and verify the requested minimum independently of TCK. |
| 7.9.17(c) | 176 | iRunLoop | Count TCK cycles for both `-tck` and the default cycle form. Verify the requested minimum. |
| 7.9.17(d) | 176 | iRunLoop | Measure elapsed time for `-time` and check that all clocks continue running throughout the wait. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Replay generated stimulus and compare the content and placement of emitted notes | 7.6(i), 7.9.18(b), 7.9.21(b) |
| Count generated clock edges and verify minimum waits and later operations, including merged calls | 7.9.17(f), 7.9.18(j) |

## Procedure execution

Follow actual PDL calls, substitutions, queues, callbacks and state changes. Compare operation records and state before and after each command. Use controlled inputs for execution.

Start with the [Runtime](../../../src/pattern/pattern_runtime.cc), [access queue](../../../src/pattern/pattern_access_queue.h) and [runtime tests](../../../tests/src/pattern/pattern_runtime_test.cc).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 6.4.9(x) | 121 | DataRegister | S06 checks that a read data source exists for the data argument. Execute the registered read callback and compare the substituted data with the requested operation. |
| 7.9.8(i) | 163 | iCall | Inspect the expanded procedure with its effective caller prefix and verify the resulting target paths. |
| 7.9.13(j) | 172 | iOverrideScanInterface | Track the effective override across calls and subsequent operations until it changes. |
| 7.9.18(c) | 177 | iMerge | Inspect independent expansion of each merged call before the scheduler interleaves operations. |
| 7.9.22(f) | 182 | iState | Inspect the recorded write history for the target after the state command. |
| 8.4.4(a) | 188 | iSetFail | Run `-quit` inside a procedure and confirm that a following observable command never runs. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Track prior values, fills, reset effects, addressed reads and writes, and callback invocation | 6.4.6.6(d), 6.4.8(m), 6.4.8(n), 6.4.8(o), 6.4.9(f), 6.4.9(g), 6.4.9(h), 6.4.9(r), 6.4.9(s), 6.4.9(y), 6.4.9(z) |
| Check controlling and expected state, initialization and commits | 7.6(c), 7.6(d), 7.6(e), 7.6(f), 7.6(g), 7.6(h), 7.9.9(a), 7.9.10(d), 7.9.11(d), 7.9.12(e), 7.9.12(f) |
| Follow dynamic level changes, caller scope, procedure definitions, defaults and substitutions | 7.9.2(a), 7.9.3(a), 7.9.5(d), 7.9.7(b), 7.9.7(c), 7.9.8(b), 7.9.8(c), 7.9.8(d), 7.9.8(e), 7.9.8(f), 7.9.8(g), 7.9.8(h), 7.9.8(j) |
| Track overrides, queue state and independent call expansion through a merge | 7.9.17(e), 7.9.18(a), 7.9.18(d), 7.9.18(e), 7.9.18(f), 7.9.18(g), 7.9.18(k) |
| Check state assumptions, write history and requested termination | 7.9.22(c), 7.9.22(d), 7.9.22(e), 7.9.22(i) |

## Readback and results

Supply known observations and comparison history. Check returned strings, masks, unknown bits and status changes. State whether the observations came from a model or a device.

Start with the [Readback](../../../src/pattern/pattern_readback.cc), [history and formatting](../../../src/pattern/pattern_runtime.cc) and [modeled readback tests](../../../tests/src/pattern/test_modeled_data_readback.py).

**From the 66**

| Rule | Page | Subject | Evidence to collect |
|---|---:|---|---|
| 7.9.22(g) | 182 | iState | Inspect the recorded read history for the target after the state command. |
| 7.9.22(h) | 182 | iState | Inspect the recorded comparison results for the target after the state command. |
| 8.4.1(a) | 185 | iGetReadData | Return a known observation with `-bin` and compare the binary digits and `0b` prefix. |
| 8.4.1(b) | 185 | iGetReadData | Return a known observation with `-hex` and compare the hexadecimal digits and `0x` prefix. |
| 8.4.1(c) | 185 | iGetReadData | Return a known observation with `-dec` and compare the unprefixed decimal digits. |
| 8.4.2(f) | 187 | iGetMiscompares | Request `-bin` for a known miscompare mask. Check the `0b` prefix. See the [worked example](#worked-example). |
| 8.4.2(g) | 187 | iGetMiscompares | Request `-hex` for a known miscompare mask and check the `0x` prefix. |
| 8.4.3(b) | 188 | iGetStatus | Read the counter twice and verify that a clearing read returns the previous count before clearing it. |

**Other unfinished rules**

| Review task | Rule IDs |
|---|---|
| Check observations, read history, masks, formatting and failure counts | 7.9.10(f), 8.4.1(d), 8.4.1(e), 8.4.1(i), 8.4.1(j), 8.4.1(k), 8.4.1(l), 8.4.1(m), 8.4.1(n), 8.4.2(a), 8.4.2(e), 8.4.2(h), 8.4.3(a), 8.4.3(c) |

## Hardware verification

Obtain the corresponding RTL, netlist or device and a defined starting state. Compare the ICL model with a waveform, formal property or trace from that implementation. Record missing design inputs explicitly.

Start with the [Model coverage limits](../../src/pattern/pattern-model-coverage.md) and [independent comparisons](../../src/pattern/pattern-retargeting-references.md).

**Unfinished rules**

| Review task | Rule IDs |
|---|---|
| Compare handoff ports, control wiring, clocks, resets and pause behavior with the implementation | 6.4.5(k), 6.4.6.3(a), 6.4.6.3(b), 6.4.6.13(c), 6.4.6.14(e), 6.4.6.15(b), 6.4.6.16(f), 6.4.6.19(a), 6.4.6.22(a), 6.4.6.22(f), 6.7(c) |
| Verify storage, latency, reset effects and update behavior on the implemented registers | 6.4.8(a), 6.4.8(h), 6.4.8(k), 6.4.8(l), 6.4.8(q), 6.4.8(r), 6.4.9(i) |

## Standards interpretation

Resolve the conflicting language text before changing acceptance. Preserve both current profile outcomes until the interpretation is documented.

Start with the [Parser review](ieee1687-review.md) and [ICL conformance review](../../src/icl/icl-conformance-review.md).

**Unfinished rules**

| Review task | Rule IDs |
|---|---|
| Resolve the conditional expression grammar discrepancy and record the rationale | 6.4.10(j) |
