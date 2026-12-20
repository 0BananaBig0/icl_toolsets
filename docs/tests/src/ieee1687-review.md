# IEEE 1687-2014 parser review

**The parsers do not establish full compliance.** See the [remaining
rules and reasons](ieee1687-remaining.md) for every partial or unresolved
rule and the separate recommendations. The [direct source and PDL review](#direct-sources-and-pdl-syntax)
adds 170 fixtures for 35 provisions. A further 27 ICL fixtures help fill
all 61 missing example links for Local and Partial entries.

**All 15 reproduced differences are fixed in `--strict-ieee` mode.** D06 and
D09 are legal and now pass. The other 13 inputs now get a diagnostic. All
15 controls pass. The default mode still accepts every original input.
These results cover the [reproductions](#reproducing-the-differences) and
their tested variants.

The [one-hot group checks](#one-hot-group-forwarding) cover ten provisions.
They follow selected output slices and detect impossible widths even when
some child definitions are missing.
The [addressable data group checks](#addressable-data-groups) add 221
examples for 19 provisions. They catch 98 additional errors in strict
mode and preserve default behavior on every new input.
The [repeated port checks](#repeated-external-ports) extend the same width
constraints to fixed targets and mux selectors and use them to locate
individual bits. They add examples for 40 partial provisions.
The [shared width checks](#shared-widths-across-statements) use constraints
from other statements in the same module and binding. They add 245 examples
for 37 provisions, including 119 previously missed errors.

A follow-up at `cdeaaf5` found further gaps in [wide values and indices](#wide-values-and-indices).
The W01–W06 tests cover 15 lettered provisions. Each remains partial
where the check needs a known target, binding or prior command.

The [alias source checks](#alias-sources) add 193 ICL inputs across 15
provisions. Compared with `0a78a61`, strict mode rejects 98 more inputs
and clarifies two diagnostics. Default output and diagnostics match for
all 193. All 4,688 earlier input and profile combinations retain their
acceptance results. The strict diagnostic for `I-deep` now explains why
even a second alias cannot use its target.

The [integer checks](#integers-after-sizing-and-arithmetic) add 89 ICL
inputs across 13 provisions. Compared with `b2ed2c0`, strict mode accepts
52 more inputs and changes 23 diagnostics. Default output and diagnostics
match for all 89. Both profiles preserve all 4,510 earlier CLI results.

The [parameter and argument review](#parameter-overrides-and-procedure-arguments)
at `cb2c1fa` found errors that appeared only after substituting values, as
well as missed and incorrectly rejected logic expressions. B01–B10 add 103
fixtures and update the evidence for 23 lettered provisions.

The [groups and clocks review](#groups-and-clocks) adds 140 fixtures for
29 provisions. Four ICL provisions move from Binding to Partial now that
strict mode can check their locally resolved connections.

The [nested parameter review](#nested-icl-parameters) adds 523 inputs
for 63 provisions. Compared with `834a9e4`, strict mode catches 187
more invalid ICL inputs, accepts nine legal inputs it rejected and
gives a more specific diagnostic for three others. Default output
and diagnostics stayed identical on all 523 inputs. Tessent agreed
with strict mode on ten [override examples](#scope-of-instance-overrides)
and twelve [register examples](#register-enums-and-reset-values).

The [mixed-level PDL cases](pdl/pdl-block-review.md#procedure-declarations-across-levels)
check which procedure arguments are known when a level-0 call uses a
level-1 definition. Q01 covers 51 inputs, including 28 strict-mode
differences from `dc09af5`. The [namespace checks](pdl/pdl-block-review.md#procedure-call-namespaces)
move §7.9.6(a) from Binding to Partial. Q02 covers 38 inputs, including
ten checked with Tessent. Q03 and Q04 check which declarations can
replace an earlier procedure and which calls still have known effects.
Q05–Q09 cover alternative placements of Tcl list arguments and changes
in the order of declarations and calls. Across Q01–Q09, 315 new PDL
inputs cover 16 provisions. Compared with `dc09af5`, strict mode accepts
73 previously rejected inputs, diagnoses 66 more errors and gives a
more specific diagnostic in ten other cases. Default output and
diagnostics match on all 315.

The original review on 2026-12-13 at `85bf0f7` found eight missed ICL
errors, two rejected ICL permissions and five missed PDL errors. The
findings tables below preserve those observations for comparison.

Start with [project requirements L5–L8](../../requirements.md#ieee-1687-2014-parser-requirements)
for the intended behavior. Use the [rule-by-rule assessment](ieee1687-rules.md)
to look up a particular clause, including [ICL ports](ieee1687-rules.md#ports),
[registers](ieee1687-rules.md#registers), [PDL calls](ieee1687-rules.md#pdl-definitions-prefixes-and-calls)
and [level-1 results](ieee1687-rules.md#pdl-level-1).

## Additional parser checks

On 2026-12-16, S01–S04 added checks associated with 100 distinct lettered
rules. S05–S07 added 50 more. These exclude M26 and its companion ICL
changes. The [matrix](ieee1687-rules.md) gives the printed page and input
IDs for each rule. The count describes the scope of the examples. A single
parser correction can affect many rules, and a syntax check on a command
cannot establish its effect on the device.

Compared with 42afb63, strict mode now rejects 181 more inputs. All 216
controls still pass. Every linked letter has both outcomes. For counting
parser corrections, separate the 84 Local or Partial entries from the
66 entries where the parser only checks a prerequisite.

| Batch | Local | Partial | Binding | Model | Runtime | Linked letters |
|---|---:|---:|---:|---:|---:|---:|
| S01–S04 | 4 | 46 | 25 | 1 | 24 | 100 |
| S05–S07 | 18 | 16 | 1 | 0 | 15 | 50 |

For example, reversing two conflicting readback options exercises the same
check in S02. Neither order establishes which prefix the tool returns under
§8.4.2(f) or (g). The parser cannot establish those 66 provisions from a
single input. Even for the 62 Partial entries, cases outside the tested
conditions remain. The [backlog](ieee1687-remaining.md) retains all 383
rules with unfinished verification.

| Group | Inputs | New rejections | What the parser can establish |
|---|---:|---:|---|
| S01 | 36 | 16 | A scalar shift output is tied high through one-bit logic, a literal mux choice or an immediate child input. Mixed Boolean operators group from the right under §6.4.10 on p. 123. |
| S02 | 115 | 57 | [Tcl supplies a known list of arguments](pdl/pdl-block-review.md#literal-level-1-commands). Check the resulting operand names, value widths, option combinations and command placement, including results commands in Clause 8. |
| S03 | 62 | 26 | In a stream of literal level-1 procedures, check definitions, prefixes, argument counts, queued work and merge restrictions. S02 and S03 both exercise §§7.9.6(a) and 7.9.8(a). Count those letters once. |
| S04 | 57 | 26 | A qualified module has one direction for each port name and a consistent type for each parameter. Intersect possible output functions only where selected bits overlap on one instance in one binding. |
| S05 | 40 | 18 | An external name cannot denote both an instance and a scan interface in one module. Import an inner port's local index span and directly constrained width into a deep alias, respecting overrides. |
| S06 | 45 | 22 | Callback argument boundaries come from the grammar on p. 118. Check parameterized names, numeric arguments, arithmetic and the read data source for `<D>`. Concatenated strings need only a classification of their spelling. |
| S07 | 42 | 16 | Identify enable muxes with two literal arms including zero and no control. Check when a fixed selector always bypasses the required control, including a higher-priority wildcard match. Actual capture, update and reset timing still need execution evidence. |

For example, a child can bind a data input to a constant while another
instance of the same module binds it to a different value. S01 checks
the two inputs separately. It follows at most 64 evaluation steps along a
path and shares a work budget of the larger of 65,536 or four times the
token count with literal mux comparisons. Comparing each pair of slices
costs one step, including repeated references to wide parameters. The
[nested binding test](../../../tests/src/icl/test_icl_nested_bindings.py)
uses a 20,000-bit code repeated 20,000 times. When the budget runs out,
the parser leaves the mux choice unresolved. Cycles, missing drivers and
unknown selectors do not prove a high output.

The S08 follow-up adds three controls for §6.4.6.8(d) on p. 90. A scalar
shift input passes through two child instances before driving a
`ToShiftEnPort`. High fails in strict mode. Zero and unknown are accepted.
Compatibility mode accepts all three. The validator skips subtrees without
shift outputs and visits distinct input bindings breadth first for up to
64 levels under the shared work budget. It checks all outputs at a level
before expanding children. The nested binding test puts a high sibling
beside both deep and wide subtrees with varying data inputs. The generator
checks literal ties through scalar shift and data inputs separately.
On a 158,778-byte input with 4,096 such paths tied low, three runs of `icl-format --strict-ieee` had medians of 0.04 seconds
on both versions. Peak RSS went from 15,264 KiB to 15,272 KiB
(GCC 16.2.1, Linux, dynamic binaries, GNU time).

The [Honza grammar](icl/honza-icl-comparison.md) accepted 213 of the 220
new ICL sources at parse time. It rejected both S05-link inputs at the
AccessLink body and five S01 inputs at the identifier `s`. These are
grammar comparisons only. No new vendor import or execution is claimed.

## Scope and results

The reference is [IEEE Std 1687-2014](https://standards.ieee.org/ieee/1687/3931/),
Clauses 6–8, printed pp. 56–189 (PDF pp. 70–203). The detailed productions and
rules govern this review. Annexes A–C are informative. Page references below
use printed numbers. Add 14 for the PDF page.

The [inventory](../../../tests/cases/ieee1687/rules.csv) matches the
lettered blocks by clause, page, letter and provision type. It covers 492 rules,
12 permissions and 5 recommendations. Nested lists count under their parent
letter. **Eleven findings relate to lettered provisions**, including two
permissions. **Four more concern grammar productions** (D12–D15). The
production findings sit outside the row counts.

| Clause | Local | Partial | Open reproductions | Binding | Model | Runtime | Hardware | Advisory | Open | Total |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 6 · ICL | 116 | 129 | 0 | 14 | 33 | 34 | 18 | 2 | 1 | 347 |
| 7 · PDL | 5 | 29 | 0 | 24 | 2 | 73 | 0 | 3 | 0 | 136 |
| 8 · PDL level 1 | 0 | 0 | 0 | 6 | 0 | 20 | 0 | 0 | 0 | 26 |
| **Total** | **121** | **158** | **0** | **44** | **35** | **127** | **18** | **5** | **1** | **509** |

- **Local** means the frontend implements the stated document check or
  permits the specified syntax. **Partial** identifies the part it checks
  and a boundary such as unresolved values or calls. **Open reproductions** counts
  outstanding differences among the eleven reviewed lettered provisions.
- **Binding** requires resolved objects, roles or connections. **Model** needs
  inferred values or network behavior. **Runtime** needs execution, scheduling
  or readback. **Hardware** needs an implementation or a simulation model.
  Parser acceptance leaves these obligations unverified.
- **Advisory** marks guidance. **Open** marks §6.4.10(j), whose ternary
  operator has no matching production on p. 123.

These counts describe the scope of the evidence. They cannot yield a
conformance percentage. For example, the PDL tools recognize the four
level-1 commands, while their 26 lettered provisions concern binding or
execution. The review covers the two shared editor frontends. See the
[generator model scope](../../src/pattern/pattern-model-coverage.md) for
separate execution support.

## ICL findings

The observations in this table describe `85bf0f7`, before the fixes.

| ID | Clause and page | Expected behavior and observed difference |
|---|---|---|
| D01 | 6.3.7(a), p. 62 | A line comment ends with LF or CRLF. The scanner accepts EOF and the formatter adds a newline. |
| D02 | 6.3.8(j), p. 64 | Reducing a child width from two bits to one discards a significant bit of an attribute literal. Strict mode misses the truncation. |
| D03 | 6.3.12(d), pp. 70–71 | A reset input may feed a data mux for reset distribution. The parser also accepts that mux driving an ordinary data output. |
| D04 | 6.4.8(e), p. 114 | A two-bit register instance retains a one-bit sized reset. The declaration fits only under the original parameter value. |
| D05 | 6.4.8(p), p. 115 | A scan register directly selects a scan mux. The missing known reset for that selector bit goes undiagnosed. |
| D06 | 6.4.8(u), p. 115 | A bare register name in `ScanInSource` selects its rightmost bit. Strict mode reports a rightmost-bit error. Explicit `r[0]` works for `r[3:0]`. |
| D07 | 6.4.9(u), p. 121 | Two registers in one group share the same address. Strict mode accepts the collision even with no parent offsets. |
| D08 | 6.4.9(v), p. 121 | A two-bit addressable register fits its output group but exceeds the one-bit logical data input. Strict mode accepts it. |
| D09 | 6.4.11(d), p. 125 and 6.4.6.23(d), p. 107 | A two-input `ScanMux` can use `ToIRSelectPort` as selector. Strict mode rejects the selector class. |
| D10 | 6.5.2(h)(4), p. 137 | An alias end state reaches a register without a reset via another alias. Strict mode catches the direct reference and misses the indirect one. |

The [lexer](../../../src/icl/icl_lexer.l) now checks line endings in strict mode.
The [validator](../../../src/icl/icl_validation.cc) rechecks attributes and
register properties for direct and inherited overrides. It maps mux outputs to split port
functions and checks just the bits used directly by scan selectors. It resolves
implicit scan inputs, checks local group addresses and data input capacity,
permits IR selection on two-input scan muxes and traces alias end states
through slices and inversions. Transitive selection fanout, accumulated
parent addresses and full instance elaboration still require a model.
The width of an integer expression and the number of bits in a register
are separate limits. The validator checks [bounded arithmetic](#integers-after-sizing-and-arithmetic),
requires a final index through 2^63−1 and compares resolved register
values across their entire width.

## Continued lists, wide indices and split ports

T11–T13 correct parser behavior for **17 distinct rules** out of the
133 Local or Partial candidates at `0ce65be` outside M26 and S01–S07.
The baseline audit ran 1,241 linked inputs and 4,076 variations of
whitespace, comments, line endings, namespaces and identifiers. Each
counted ID has an input whose strict acceptance changed. The other
116 candidates had no demonstrated defect in this review. The six Local
and eleven Partial classifications remain in place. See the
[ownership handoff](ieee1687-rule-ownership.md) for downstream work.

| Group | New inputs | Printed clauses | What changed |
|---|---:|---|---|
| T11 | 23 | §§7.6(a,b,k), 7.9.3(a,b), 7.9.5(a,b), 7.9.8(f,g), pp. 152–153, 159, 161, 163 | [Continued lists](pdl/pdl-block-review.md#literal-level-1-commands) preserve a known level switch, version, argument list or procedure definition. The level-0 checks then see restricted commands, missing terminators, invalid substitutions, omitted defaults and positional arguments. |
| T12 | 15 | §§6.3.10.4.1(c), 6.3.10.4.2(c), pp. 66–67 | [Arithmetic](#integers-after-sizing-and-arithmetic) can reduce a large intermediate to a small index. Tests cover both range directions and keep negative results, unknown operands, zero divisors and excessive widths invalid. |
| T13 | 19 | §§6.4.16(e–h,k,q), pp. 132–133 | Count each port declaration selected by a split name (§6.4.5, pp. 80–81). Two separately declared shift or TMS controls still count as two when one `Port` names both. Select controls may repeat. Two client pairs need separate chains, each with one scan input and one output. |

In T13, `ShiftEnPort p[0]; ShiftEnPort p[1];` declares two ports.
`Port p;` selects both and fails the same check as listing them individually.
`Port p[1];` selects just one. A single declared range counts once.
The parser leaves external connections to the binding stage.

The compatibility comparison used 5,492 earlier fixtures and 3,029 files.
All default results and all prior PDL results were identical. In strict ICL,
the V03 literal, addition, multiplication, remainder and high-bit parameter
overflow examples now pass. Subtraction still yields a negative result and
division still exceeds the final index limit. Three rejected parameters
(`V02-high`, `V02-padded-high` and `V03-unsized-over`) now describe the
unsigned storage bound. These diagnostic changes add no rule IDs.

## PDL findings

The observations in this table describe `85bf0f7`, before the fixes.

| ID | Clause and page | Expected behavior and observed difference |
|---|---|---|
| D11 | 7.6(k)(3), p. 153 and 7.7, pp. 154–155 | Level 0 accepts form feed between a command and its operand. The grammar allows space, tab and line continuation there. |
| D12 | 7.9.5, p. 160 | Level 0 accepts a nested one-element formal `{{a}}`. The nested production requires a name and a default. A required argument uses `{a}`. |
| D13 | 7.7, p. 154 and 7.9.12, p. 169 | Level 0 accepts braced decimal scan data `{1}`. Use bare decimal or a braced binary or hexadecimal payload. |
| D14 | 8.4.1, p. 184 and 7.7, p. 155 | `iGetReadData` accepts an indexed object with `-chain`. The option belongs to the scan-interface alternative, which has no vector index. |
| D15 | 8.4.2, p. 187 and 7.7, p. 155 | `iGetMiscompares` accepts the same invalid combination. A scalar interface name with a chain is syntactically valid. |

The [PDL frontend](../../../src/pdl/pdl_document.cc) checks source spans
alongside Tcl tokens for level-0 separators, procedure formals and scan
data. Both level-1 readback commands now require a scan-interface path
when a literal target is used with `-chain`. An indexed register remains
valid without that option. Dynamic Tcl values still require execution.

## Direct sources and PDL syntax

Compared with `c8a0535`, strict mode rejects 73 additional invalid ICL
fixtures and 14 additional invalid PDL fixtures. Ten valid ICL fixtures
now pass. The default profile keeps the same acceptance results for all
197 new sources. In both profiles the formatter preserves the command
after a continued comment, including one ending on an empty line.

| Group | Clauses | Check |
|---|---|---|
| H01, H11 | 6.4.6.24(b), .25(c), .26(d), 6.4.7(g), 6.4.9(m) | Map address and enable inputs to matching parent ports or scan register bits. Follow direct local aliases, reversed slices and split destinations. |
| H02, H13 | 6.4.6.8(d) | Reject known high bits on shift outputs, including unsized constants beside external references. |
| H03, H12 | 6.3.12(b,d), 6.4.6.13(d), .14(g), .15(c), .16(d), .21(b), .22(h) | Check direct reset, TMS and TRST data paths for a two-input mux with the matching control on each selected bit. Resolve each parameter binding independently. |
| H04, H12 | 6.4.6.4(a), .5(a), .9(c), .10(c) | Check the constant zero alternative of an identified capture or update suppression mux on each applicable interval. |
| H05 | 6.4.9(k) | A selectable register takes direct local write data from inputs or from slices of one register. |
| H06, H10, H15 | 7.6(k) | Require an unescaped LF or CRLF after a level-0 comment. Compare the command list after formatting continued comments. |
| H07 | 7.6(b), 7.8(c), 7.9.8(f,h), .10(b), .11(b), .22(b) | Infer one bit for equal symbolic range endpoints in level 0 and check significant overflow, including arguments and defaults. |
| H09 | 6.4.9(t) | Reject unrelated direct consumers of the logical data inputs in a module with addressable registers or children. |
| H14 | 6.3.12(b,d–k) | Disallow inversion of plain control references. Preserve legal reset, clock and data inversion. |
| H16 | 6.3–6.5 | Exercise namespace changes, lexical boundaries, control cardinality, register enums, interface chains and AccessLink placement. |
| H17 | 6.4.6.24(b), .25(c), .26(d), 6.4.7(g) | When an external width is unresolved, check the fixed end of an unsized literal against the corresponding split input. Defer positions that depend on the external width. |

For example, `H12-swapped` changes which mux arm carries reset between
the default and the overridden binding. Each binding is legal. In
`H12-lost` the override removes the only reset input and must fail.
`H10-crlf` checks that the AST still contains `iReset` after formatting.
A second formatting pass alone would miss a command swallowed by a comment.

H08 is the [remaining provisions](ieee1687-remaining.md) inventory check.
It compares each nonlocal assessment with the report and verifies the
page and example links of the complete matrix. The new checks update
35 rows, 16 of which move from Binding to Partial. H16 links examples
to another 61 rows without changing their status. The original revision
and current binaries agree on all 27 H16 inputs in both profiles.
Indirect fanout, externally supplied widths and dynamic calls still limit
the results.

## Groups and clocks

Compared with `3c492e3`, strict mode diagnoses 38 additional ICL and 17
additional PDL errors in the [new cases](../../../tests/cases/ieee1687/validation.json).
It also accepts 10 legal ICL inputs that previously failed. All 140 inputs
remain accepted in the default profile. Use the group IDs below with the
[IEEE runner](#verification) to repeat each comparison between profiles.

| Group | IEEE 1687-2014 | What the tests establish |
|---|---|---|
| G01 | 6.4.5(g,h), 6.4.6.11(a), 6.4.6.12(a), 6.4.8(p), 6.4.16(d–h,o,q) | An interface reference can span multiple port functions. Check each function once per reference. Only bits used for selection need a known selector reset. |
| G02 | 6.4.7(e) | On a known child, resolve each `AllowBroadcastOnScanInterface` name. Connections must cover all selected input bits, including slices under a parameter override. |
| G03 | 6.4.6.12(c), 6.4.7(g,i) | Match source slices to the destination bits they drive. A `ToSelectPort` driving a broadcast select requires `Source`. An adjacent clock function can drive a clock input. |
| G04 | 6.4.14(a), 6.4.15(a–c) | Recompute group and member widths under direct overrides. Scan port lists must match exactly. Data port lists, member registers and logical child outputs may be narrower. |
| G05 | 6.4.14(b), 6.4.15(d) | Check each selected output part for an enable. Follow simple child output forwarding. Recognize addressed data instances and a scan group feeding a scan output. |
| G06 | 7.6(b), 7.9.7(b), 7.9.8(h), 7.9.17(g) | Match each resolved `iRunLoop -sck` operand to an earlier `iClock` across local level-0 calls. Arguments, trailing defaults, prefixes, indices and declaration order affect the result. |
| G07 | 6.4.17(e) | When `u` has a sole named interface `f`, both `u` and `u.f` in an IEEE 1149.1 AccessLink require a single chain. |
| G08 | 7.9.17(g) | Twelve declarations expand to 1,200 distinct clocks. A missing clock remains distinguishable even when there are more paths than source bytes. |
| G09 | 6.4.6.12(c), 6.4.7(g), 6.4.8(p) | An external term of unknown width leaves the positions of a known prefix and suffix intact. For an uncertain interior position, require a `ToSelectPort` source if the entire possible span drives broadcast selects. Defer ambiguous split input types. |
| G10 | 6.4.14(b) | A transparent wrapper can receive an enabled scan signal from its parent. Reaching its input leaves the enable unresolved, regardless of split declaration order. A disconnected output without an enable fails. |
| G11 | 6.4.8(p) | Take the union of selected bit ranges across interfaces. A nested range cannot hide an unknown reset in the wider selection. |
| G12 | 6.4.16(d–f,i,j) | Explicit host controls or a single scan endpoint can identify a host even when the module provides both shift directions. Mixed controls remain invalid. |

The four newly partial checks cover select association and direct broadcast
wiring in §§6.4.6.11(a), 6.4.6.12(a,c) and 6.4.7(e). Full hierarchy
elaboration, transitive selection, complex enable paths and simultaneous
activation require a network model. For PDL, an unresolved declaration
may supply a later clock within its known scope. It cannot repair a missing earlier declaration.
The parser does not execute Tcl or infer physical clock connections.

## Level-0 operands and clocks

The [U01–U05 cases](pdl/pdl-block-review.md#level-0-operands-and-clocks)
exercise ten lettered provisions. Compared with `0d2b98c`, strict mode
rejects 111 additional invalid inputs. All 215 inputs retain the same
compatibility results. The rule classifications remain partial because
the checks stop at the boundaries described in the [remaining PDL checks](ieee1687-remaining.md#pdl).

| Group | IEEE 1687-2014 provisions | Inputs | New strict errors | What the parser can prove |
|---|---|---:|---:|---|
| U01 | 7.6(b), 7.8(c), 7.9.8(f–h), 7.9.10(b), 7.9.11(b), 7.9.22(b) | 48 | 24 | Repeated module parameters select a single bit across defaulted or forwarded range endpoints. |
| U02 | 7.6(b), 7.8(c), 7.9.8(f–h), 7.9.10(b), 7.9.11(b), 7.9.12(c), 7.9.22(b) | 39 | 19 | A direct self-call can violate an operand type, an explicit slice width or a scan length. |
| U03 | 7.6(b), 7.9.8(f,h), 7.9.17(g) | 84 | 40 | The known port or hierarchy can rule out a clock match even when an operand is unresolved. |
| U04 | 7.6(b), 7.8(c), 7.9.8(f,h), 7.9.10(b), 7.9.11(b), 7.9.22(b) | 30 | 18 | A helper's same-named argument cannot change which parameter supplies a slice endpoint in another procedure. |
| U05 | 7.9.17(g) | 14 | 10 | Callers sharing a clock setup can reuse a match. An intervening change to that setup requires a fresh comparison. |

## Addressable data groups

Strict ICL checks each locally resolved module and parameter binding.
For example, in `O06-port-bad`, register `r` has address 1. Instance `x`
adds 2. The group that selects `x.q` already contains a different
register at 3, so the formatter and language server report a duplicate.
Reaching `r` twice through different paths still counts as one register.
Two instances of the same module contain separate registers.

The table counts differences from `11baa3a` for each fixture set. The
group numbers describe regression sets. The [rule assessment](ieee1687-rules.md)
links each input to its applicable provisions.

| Set | Inputs | New strict rejections | Checks and controls |
|---|---:|---:|---|
| O01 | 22 | 9 | §§6.3.8, 6.4.7(b), 6.5.4. Evaluate an instance offset in the declaring module even when the child definition is missing. Check numeric type, sizing and overrides. |
| O02 | 23 | 10 | §6.4.9(u). Follow local group references. Distinguish shared paths from two registers at the same address. |
| O03 | 54 | 23 | §§6.4.7(s), 6.4.9(r,s,u). Add successive offsets, retain carry bits and check the effective address against the supplying bus. Compare known read contributors. |
| O04 | 22 | 9 | §§6.4.6.6(c), 6.4.7(v), 6.4.9(v). Check inherited data capacity even for registers without a read output. |
| O05 | 21 | 10 | §§6.4.6.24, 6.4.7(g,s), 6.4.9(m,u,v). Distinguish parent address connections from independent scan sources. Check address fit for private registers. |
| O06 | 24 | 12 | §§6.4.9(u), 6.4.15(d). Track individual outputs, aliases, concatenations and reversed selections. |
| O08 | 25 | 9 | §§6.4.6.6(c), 6.4.7(v), 6.4.9(v). Subtract explicit input slices in declaration order. Check the remaining logical positions through each parent. |
| O09 | 18 | 9 | §§6.4.6.7(f), 6.4.9(s,u). A selected range containing every possible location of a moving source always receives that source. |
| O10 | 12 | 7 | §6.4.9(u). Check partial selections that must overlap the source at both extremes. A two-bit source occupying either [3:2] or [2:1] must contribute to bit 2. |
| **Total** | **221** | **98** | **All 221 default results are unchanged.** |

The [nested binding tests](../../../tests/src/icl/test_icl_nested_bindings.py)
also generate O07 stress cases. These include 5,000 forwarded groups,
two 4,001-bit addresses with a shared suffix, repeated parameters and a
hierarchy with two instances per level. The validator reuses comparisons
within a binding. It limits address arithmetic, inherited intervals and
forwarding to a shared budget of the larger of 65,536 units or four times
the token count. On exhaustion it reports `group address checks incomplete`
and identifies the first affected group. Tests check the CLI, formatted
round trip and live diagnostics, including a prior AccessLink warning.

Both profiles retain the same status, output and diagnostics for the
4,228 earlier fixtures. All 2,566 ICL corpus paths retain their default
results. In strict mode the example [addressable.icl](../../../tests/cases/standard/data_register/addressable.icl)
still fails. The first error now concerns the instance offset on line 9,
which needs more than the declared 12 address bits. The earlier diagnostic
concerned the direct register on line 11.

Missing children, unknown address bits, independent address sources and
unresolved selections can prevent a comparison. The checks do not run a
read or write, prove decoder behavior, or establish the mapping in an
external network. See the [remaining obligations](ieee1687-remaining.md#icl).

## Distinct clock paths

The [M07–M26 examples](pdl/pdl-block-review.md#distinct-clock-paths)
exercise §7.9.17(g), p. 176, in both profiles. M07–M10 added 31 strict
errors compared with `f9861eb`. M10 checks two existing error positions.
M11 added 14 strict errors compared with `9fd4a3c` and M12 added 12
compared with `0f0cf48`. M13 added 16 strict errors compared with
`dcd0078`. M14 added 14 strict errors compared with `2cba5e8`.
M15 added 17 strict errors compared with `258c2b9`. M16 added 11
strict errors compared with `49000c3`. M17 added 11 strict errors
compared with `9f9f428`. M18 added 14 strict errors compared with
`fc9d444`. M19 added nine strict errors compared with `f7504aa`
and preserved two earlier errors and their positions. M20 added
12 strict errors compared with `fe1451d`. M21 added ten strict errors
compared with `01c2277`. M22 added 12 strict errors compared
with `0ab8ec3`. M23 added 15 strict errors compared with `5e44d59`.
M24 added 19 strict errors compared with `94571df`. M25 adds 17
strict errors compared with `117aa69`. One earlier error retains
its location and all 19 positive controls pass. Default output
is unchanged on all 37 cases. Both modes preserve CLI status,
output and diagnostics on all 1,721 earlier PDL fixtures and all
463 PDL files under `tests/cases`.

| Group | Inputs | New strict errors | What the parser checks |
|---|---:|---:|---|
| M07 | 27 | 15 | Each distinct literal path needs an earlier declaration. |
| M08 | 15 | 7 | Paths outside all declared scopes need separate unprefixed arguments. |
| M09 | 16 | 9 | Reusing an argument under another prefix preserves the terminal name and index. |
| M10 | 2 | 0 | A definite missing declaration takes priority over a count failure. |
| M11 | 29 | 14 | Process loops in call order. A unique earlier declaration fixes the argument's relative path for the invocation. |
| M12 | 26 | 12 | Check earlier alternatives against forced values and count how many paths one value per argument could cover. |
| M13 | 30 | 16 | Exclude choices that leave too little coverage for other loops. Check the argument values still required. |
| M14 | 26 | 14 | Check the first 12 unresolved paths together, using at most one relative value per argument. |
| M15 | 36 | 17 | Set aside paths covered by an argument with only one candidate value. Check the first and last groups of 12 separately. |
| M16 | 26 | 11 | Group arguments that offer identical choices at every first use. Check whether they can supply all their candidate values together. |
| M17 | 26 | 11 | Check up to 12 paths that each depend on a single argument group, even when other loops separate them. |
| M18 | 30 | 14 | Fill the remaining places with paths that have the fewest available groups. Break ties by first use and check in call order. |
| M19 | 28 | 9 | Require a value when more paths than available arguments depend on it as their only reusable choice. Check coverage again once. |
| M20 | 26 | 12 | When more paths than arguments share the same reusable choices, require at least one of them. Keep the alternatives together when checking the other paths. |
| M21 | 23 | 10 | Count only arguments with a single-use alternative among the paths being checked. Keep shared values consistent across overlapping pairs. |
| M22 | 35 | 12 | Check whether the first and last 12 remaining paths can use the same argument values. Defer if more than 4,096 stored coverage masks would be needed. |
| M23 | 38 | 15 | Count arguments that can fill any one gap from a particular path onward. Check availability at each first use. |
| M24 | 39 | 19 | Skip partial assignments that cannot cover the first 13 paths even if every remaining argument supplies its maximum. |
| M25 | 37 | 17 | Defer one-path choices for arguments available everywhere in the combined selection. Keep the most free arguments for each set of covered paths. |
| M26 | 19 | 5 | Account for arguments available from the second selected path. A later declaration cannot fill the first gap. |

Strict mode now rejects `M22-thirteen` at `u.v.a`. Each group of
12 paths is possible on its own. Combining the groups exposes the
conflict. The same check catches `M22-wide18` and `M22-wide24`.

In `M23-fifteen`, two extra arguments can each fill any one gap.
Strict mode now rejects the loop on `u.v.a` even when the extra
declarations occur at different points in the procedure.

In `M24-reuse`, add `iClock $s` and `iClock $d` under `t2` in
`M23-fifteen` before returning to the root. Each can now
supply both `b` and `t2.b` with one value. The two paths `w0.d`
and `w1.d` still consume two distinct arguments. Without `z = b`,
the other three arguments would have to supply `t2.b`, `t3.b`
and `t4.b` separately, leaving `a` uncovered. With `z = b`, both
extra declarations under `t2` are redundant and the original
conflict remains. Strict mode now rejects the loop on `u.v.a`.

In `M25-five`, the root declarations for `x`, `y` and `z` follow
those for `s`, `d`, `e`, `f` and `g`. The same choices are available
as in `M24-five`. Strict mode now rejects both 18-path procedures
at `u.v.a`.

In `M26-late`, the eight root declarations in `M25-extra8` move after
the first loop on `t0.b`. All 20 earlier uses can be supplied. Strict
mode reports `u.v.a` at line 74, zero-based LSP position [73, 18].
Removing `w0.d` admits the assignment in `M26-caller`. Default behavior
is unchanged on all 19 examples. Compared with `6b91cf1`, five new
errors and five preserved errors leave nine valid controls.

The rule remains Partial. Move the same eight declarations one loop
later, just after `t1.b`. Enumeration still finds the first conflict
at `u.v.a`, but strict mode accepts it. Those arguments miss both
initial uses and do not qualify for the new reduction. Resolving all
such cases needs further work within the storage bound.

## Direct self-calls

The [M01–M06 cases](pdl/pdl-block-review.md#direct-self-calls) cover 14
lettered provisions. Compared with `7517b72`, strict mode rejects 83
additional invalid inputs. The other 93 controls pass. Compatibility mode
retains identical results for all 176 inputs. Comparing the old and new
CLIs also gave identical status, output and diagnostics on the previous
4,052 fixtures and all 463 PDL files under `tests/cases` in both modes.

| Group | IEEE 1687-2014 provisions | Inputs | New strict errors | What the parser can prove |
|---|---|---:|---:|---|
| M01 | 7.6(b), 7.9.8(f–h) | 28 | 12 | Repeated substitutions can put a name in a numeric operand or a number in a name operand. |
| M02 | 7.8(c), 7.9.5(d), 7.9.8(f–h), 7.9.10(b), 7.9.11(b), 7.9.12(c), 7.9.22(b) | 32 | 15 | A value exceeds the tightest fixed width required by a repeated call. |
| M03 | 7.8(c), 7.9.8(f–h), 7.9.10(b), 7.9.11(b), 7.9.12(c), 7.9.22(b) | 46 | 24 | A value overflows the particular slice or scan length supplied with it. |
| M04 | 7.9.17(e), 7.9.18(d) | 24 | 11 | A read or write remains queued at loop entry, or a scan, read or write remains queued at merge entry. |
| M05 | 7.9.18(k) | 14 | 7 | A merged self-call includes a reset directly or through a known local helper. |
| M06 | 7.9.17(g) | 32 | 14 | The next clock operand lacks a possible earlier declaration under the applicable prefix. |

All 14 provisions remain partial. The parser can warn when substitution
stops early. External bindings, dynamic calls and actual return state
still require [further evidence](ieee1687-remaining.md#pdl).

## Repeated external ports

IEEE 1687-2014 §6.3.12(a), printed page 70, makes a bare vector name
refer to the whole vector, subject to the specific exceptions for its
use. Even without a child definition, two copies of the same whole path
in one list must have the same positive width. If `u.x[7]` and `u.x[3]`
also occur, each whole `u.x` occupies at least five bits. The explicit
selections still contribute one bit each. A different instance or leaf
is independent.

For example, in a seven-bit alias `u.x,d,u.x`, a scalar `d` occupies
bit 3. A six-bit alias is impossible. In `u.x,u.y,d,u.y,u.x`, the two
ports can have different widths, yet `d` still occupies the middle bit.
These conclusions let the validator check end states and the destination
of a known signal even when other parts of the list remain unbound.

Run the [IEEE tests](#verification) with `--group E01` through
`--group E11`. Of 788 distinct inputs, strict mode rejects 334 and
accepts 454. Compared with `3f4e03a`, 315 previously missed errors now
produce diagnostics. In default mode all 788 inputs preserve the same
output and diagnostics. Both modes preserve the results for all 2,566
ICL corpus files and all 6,038 earlier ICL and PDL checks.
The [Honza comparison](icl/honza-icl-comparison.md#differential-procedure)
records the syntax differences for identifiers and enable sources.

| Group | Cases | New errors detected | Rule and behavior |
|---|---:|---:|---|
| E01 | 118 | 58 | §§6.3.8(j,l), 6.3.12(a,l), 6.4.6–9, 6.4.11–13(b), 6.5.2(a). Check the total width of a port source, connection, register input, mux arm or alias. |
| E02 | 69 | 33 | §§6.4.11–13(a). Check sized mux codes against achievable selector widths in either code order. An unsized term can absorb spare bits. |
| E03 | 70 | 25 | §§6.4.6.24(b), 6.4.7(g), 6.4.8(p), 6.4.14(b), 6.4.15(d), 6.5.2(h). Check address connections, reset values, group enables and alias states at forced offsets. |
| E04 | 111 | 39 | Bound the positions in E03 from both ends of the list. Preserve the known end of an unsized number. |
| E05 | 80 | 30 | Reserve growth required by the other occurrence counts. Two copies of one path and three of another need one extra bit per copy to consume five spare bits. |
| E06 | 52 | 21 | With counts 3, 4 and 5, only the first path can grow when six bits remain. |
| E07 | 60 | 20 | §§6.4.6.9(c), 6.4.6.10(c), 6.4.12(b). Require zero on the suppression arm at known capture and update control bits. |
| E08 | 60 | 20 | Check positions shared by different pairs of increments, such as 3 + 5 and 4 + 4. |
| E09 | 52 | 16 | §§6.4.14(b), 6.4.15(d). Adjacent constants form one disabled span even if the boundary moves. |
| E10 | 56 | 28 | Bound the space available between disabled spans. A repeated port must also fit at its other occurrences. |
| E11 | 60 | 25 | Ignore unreachable intermediate widths when computing prefix and suffix bounds. Test nine spare bits for counts 3, 4 and 5 and the 64-bit calculation limit. |

The [width check](#one-hot-group-forwarding) tests whether a single list
can fill the target. The separate position check uses counts of whole
references before and after each term. It calculates the largest attainable
growth on each side for up to 64 remaining bits using a fixed table. Larger
remainders use divisibility, complementary pairs and bounds on how much of
each path precedes the term. This limits work on wide buses. The 64-bit
threshold applies to the position calculation only.

The bounds can miss a fixed position in larger lists. Multiple moving
spans can require a common assignment. The shared width checks below
can reject incompatible totals, but they do not recompute positions.

## Paired widths and bit positions

The L10 and L11 groups extend 49 distinct Partial rules. Together with
M26 they cover 50 rules. Compared with `6b91cf1`, all 131 new inputs
retain their default behavior. The two CLI profiles preserve exit codes,
formatted output and diagnostics on the previous 4,964 fixtures and
3,029 ICL and PDL files under `tests/cases`.

| Group | Inputs | New strict errors | Checks |
|---|---:|---:|---|
| L10 | 89 | 43 | Positive widths, scalar enables, literal fit, instance inputs, mux codes and arms, registers, aliases and group limits across 40 rules |
| L11 | 23 | 11 | Split address and enables, selected reset bits, suppression muxes, group enables and overlapping alias end states across nine rules |

Under §6.3.12(a), p. 70, a whole vector has one width in a binding.
For example, `L10-data` requires four bits for `u.p,u.r` and also four
for `u.p,u.p,u.r`. The second source needs at least five bits because
`u.p` occurs twice. In `L10-data-ok`, the first total is three bits.
Widths of one and two then satisfy both declarations.

When two ports share a fixed amount of extra space, put it all on
one side or the other to obtain bounds for another expression.
Moving one bit changes that expression by the difference between
the two occurrence counts. In `L10-odd`, three copies of one port
and one of its partner can occupy six, eight or ten bits, never seven.
The check uses the greatest common divisor of those changes and
the other terms' increments. It works without expanding vectors.

A direct alias or output with a single whole source fixes that source's
width within the effective parameter binding. With at most one remaining
unknown width, including an unsized number, a known target fixes the
positions of the other terms. In `L11-address`, `u.x` takes three bits
of a seven-bit input, so the next bit drives the address. A constant
there violates §6.4.6.24(b), p. 108. A direct register bit passes.
`L11-sliced` shows why a slice alone cannot fix the whole width.

These checks leave general systems of simultaneous sums unresolved.
For example, replace `u.p,u.r` and `u.p,u.p,u.r` in `L10-data` with
`u.p,u.r,u.s` and `u.p,u.p,u.r,u.s` and make both targets six bits.
This still requires a zero-width port, but the three-term equation
does not provide a pair. Unknown external port functions, network
state and other positions can also need additional evidence.

## Shared widths across statements

Under IEEE 1687-2014 §6.3.12(a), an unindexed vector generally denotes the
whole vector. The same instance port cannot be one bit wide for a Boolean
operation and two bits wide for a comparison. Strict mode checks uses
together within each module and effective parameter binding. Different
instance paths, case-sensitive names and parameter specializations remain
independent. The parser never opens other files to infer widths.

For example, both of these aliases require four bits in total. The mux
can use code `15`. Changing the code to `16` needs a fifth bit and triggers
`inconsistent signal widths`, even though the individual port widths are
unknown.

```icl
Module M {
  DataInPort d;
  Instance u Of Missing;
  Alias a[3:0] = u.x,u.y;
  Alias b[3:0] = u.y,u.x;
  DataMux q SelectedBy u.x,u.y { 15:d; }
}
```

Each selected interval contributes its own width. The span from the
lowest to highest observed index bounds the whole port. A single index
such as `u.x[7]` alone leaves room for a one-bit port declared at index 7.
The validator combines sums and differences between pairs, substitutes
forced widths and checks the remaining totals against significant literal
bits and repeated port counts. It visits terms and connections without
enumerating bus bits or all possible assignments.

| Group | Inputs | New errors detected | Rule and behavior |
|---|---:|---:|---|
| L01 | 13 | 5 | §§6.3.12(a), 6.4.10(b,h). Two copies of a whole port cannot have odd total width. Keep this constraint under inversion and parentheses. |
| L02 | 25 | 14 | §6.4.10(a,b,d,f,h). Share operand widths through comparisons, bitwise operators and Boolean uses. Preserve reductions and parameter overrides. |
| L03 | 70 | 35 | §§6.4.6–9, 6.4.10(f), 6.4.11–15, 6.5.2(a). Combine port, register, alias, mux and group requirements. Scan groups require exact widths. Data groups allow shorter lists. |
| L04 | 25 | 10 | §§6.4.11–13(a). Require a selector to fit the largest unsized code, including alternatives and concatenations. |
| L05 | 22 | 13 | §§6.3.12(a), 6.4.10(b,h), 6.5.2(a). Propagate equal widths and exact fits. Compare reordered or proportionally repeated lists. |
| L06 | 25 | 11 | §§6.3.8(l), 6.4.6.7(b), 6.4.10(b,h), 6.4.12(a), 6.4.15(a), 6.5.2(a). Compare upper and lower bounds on the same sum after allowing for independent terms. |
| L07 | 21 | 9 | §§6.3.12(a), 6.4.7(g), 6.5.2(a). Link a missing child input to its source. A selected destination constrains the span of the port. |
| L08 | 16 | 8 | §§6.3.12(a), 6.4.10(b,h). Follow fixed differences through chains, including cycles and arithmetic limits. |
| L09 | 28 | 14 | §§6.3.12(a), 6.4.10(b,f), 6.5.2(a). Check cycles of paired sums and differences. Three ports whose pairwise sums are all three bits would require fractional widths. |

Compared with `7d12b82`, strict mode rejects 119 additional inputs and
keeps the other 126 valid. The default mode preserves all 245 results.
All 7,614 earlier checks and all 2,566 corpus files in both modes retain
their prior results. The [Honza comparison](icl/honza-icl-comparison.md#differential-procedure)
records the four syntax differences among these inputs.

The [remaining checks](ieee1687-remaining.md#icl) still include systems of
several simultaneous sums that cannot be reduced by these checks. In
particular, a relation involving three or more independent unknowns can
remain unresolved. Neither acceptance nor a consistent set of widths proves
that a child module exists, has the required port type or uses a particular
index origin. The checks cover 35 Partial and two Local provisions. Their
classifications remain unchanged.

## One-hot group forwarding

Run the [IEEE runner](#verification) with `--group F01` through `--group F08`.
The 267 cases include seven original inputs retained alongside explicit
ascending variants. Compared with `90c2539`, strict mode rejects 137 more
inputs, accepts three more and changes five diagnostics in these groups.
Compatibility results match for every input. Both profiles preserve exit
status, output and diagnostics on all 2,566 ICL corpus files.

| Group | IEEE 1687-2014 | Cases | What the tests establish |
|---|---|---:|---|
| F01 | 6.4.14(a) | 18 | Two copies of a whole external port cannot fill a three-bit scan group. Each additional bit of port width increases the total by two. With several ports, the remaining width must be divisible by the greatest common divisor of their occurrence counts. |
| F02 | 6.4.14(a), 6.4.15(a) | 32 | In one list, `u.p[7:5]` proves that each whole `u.p` spans at least three bits. Other instances and port names are independent. A scan list must match exactly and a data list may be shorter. |
| F03 | 6.4.15(d) | 47 | Trace a data output through child ports, split ranges and concatenations. An enable on the output or an address on the supplying instance qualifies its bits. A disabled neighbor matters only when selected. |
| F04 | 6.4.14(b) | 47 | Trace scan outputs to enabled ports or another scan group. Stop at a parent input or mux whose upstream control requires the network. |
| F05 | 6.3.12(a), 6.4.5(g,h), 6.4.6.12(c), 6.4.7(i), 6.4.8(p) | 34 | Check the effect of whole-port order on enables, broadcast selects, clock connections and register reset bits. |
| F06 | 6.4.14(a) | 13 | Two copies of one port and three of another can occupy five or seven bits. Six is impossible even though the occurrence counts have no common factor. |
| F07 | 6.4.14(b), 6.4.15(d) | 40 | Reject an unavoidable disabled driver even when its selected index varies. Follow reversed ranges, adjacent disabled terms, and sized and unsized constants. |
| F08 | 6.4.14(b), 6.4.15(d) | 36 | Trace constant-driven child outputs. When a block moves as a unit, a selection must fit between its disabled ranges or outside them. An external port between those ranges may expand. |

After accounting for minimum spans, the scan check finds the smallest
reachable width increment for each remainder modulo the smallest occurrence
count. Any remaining multiple can be filled by widening that port. This
decides feasibility for one list with independent unknown ports. The
[shared width checks](#shared-widths-across-statements) also compare
constraints from different lists.

For example, a six-bit output `z[5:0]` driven by `ext.p,v.q[2:0],ext.r`
has two possible layouts when the external widths are unknown. Either
`q[1]` or `q[2]` drives `z[3]`. If both belong to the same disabled
output, the check fails. If one may be enabled, the answer depends on
the external definition. A two-bit selection cannot fit into a one-bit
enabled gap. The validator checks the largest available gap between the
relevant disabled ranges. It defers cases requiring a shared assignment
across separate movable blocks or paths through other modules.

The [nested tests](../../../tests/src/icl/test_icl_nested_bindings.py)
exercise 2,000 forwarding levels and 1,000 readers. F03 and F04 also select
individual bits of a 2³²-bit output without expanding it.

### Tessent split port order

IEEE 1687-2014 pp. 70 and 80 require the full range of an unindexed
vector and a consistent direction across its pieces. Single-bit pieces
give no direction. The Tessent Shell v2023.4 command reference describes
`get_icl_fanins` with `-stop_on pin`. In Tessent 2026.2 we used
`set_context patterns -ijtag`, `read_icl` and `set_current_design Probe`,
queried each pin, then ran `write_icl` and `set_system_mode analysis`.
For example, in a wrapper with `DataOutPort z[1:0]` driven by two
separately declared bits of child output `u.q`, query the wrapper instance
`w` from the top module.

```tcl
get_name_list [get_icl_fanins {w.z[0]} -stop_on pin]
get_name_list [get_icl_fanins {w.z[1]} -stop_on pin]
```

| Wrapper source | Driver of `w.z[0]` | Driver of `w.z[1]` |
|---|---|---|
| `u.q` in either declaration order, or `u.q[1:0]` | `w.u.q[0]` | `w.u.q[1]` |
| `u.q[0:1]` or `u.q[0],u.q[1]` | `w.u.q[1]` | `w.u.q[0]` |

All five wrapper queries reached analysis. Four split input cases and
four mixed `ToSelectPort` and `DataOutPort` cases gave the same ordering
and reached analysis. For a mixed `SelectPort` and `CaptureEnPort` input,
four binding diagnostics identified the actual driver of `s[1]`. It was
`v.y[1]` for `InputPort s=v.y` and `v.y[0]` for `InputPort s[0:1]=v.y`.
Those probes failed elaboration because the capture input was driven by
a data output. We used only the reported mapping.

Ten local-output group probes failed binding even with both enables.
All twelve child-output group probes reached analysis even with both
enables absent. The enable checks therefore follow §§6.4.14(b) and
6.4.15(d). The Tessent evidence resolves only the implicit direction.
Strict mode uses descending order when all pieces are single bits.
A declared wider range supplies its direction, and a written selection
keeps its own order.

Seven previous selector, clock and broadcast tests now spell out `[0:1]` to
preserve their ascending connections. F05 retains their original bare
references. Two now expose an unknown selector reset or a missing
broadcast source. Five report a different first error. The other 5,067 historical input and profile
combinations have identical CLI responses.

## Parameter overrides and procedure arguments

Use `--strict-ieee` for checks that depend on another declaration, expression
width inference or a known call. All 103 B cases remain valid in the default
profile. Compared with `cb2c1fa`, strict mode rejects 19 additional ICL
and 31 additional PDL inputs and accepts 10 previously rejected ICL
inputs. The other cases include controls and checks on the formatted text.
The [fixtures](../../../tests/cases/ieee1687/validation.json)
include the complete inputs, diagnostics and accepted variants.

| Group | IEEE 1687-2014 | What the parser checks |
|---|---|---|
| B01 | 6.4.10(a–d,f–h) | A direct override can change a result width, a selected index or the value of a logic operand. A one-bit signal compared with an unsized parameter can accept 1 and reject 2. |
| B02 | 6.3.12(d), 6.4.10(c,k) | A split port used as data must supply data on every selected part. Only one unranged declaration can own an enum comparison. |
| B03 | 6.3.8(j,l), 6.3.11(c), 6.5.3(a) | Sized members must agree even in an unused enum. A sized peer or a known user can supply the missing width of one unsized term. Unsized members must fit every known user. |
| B04 | 7.8(c), 7.9.5(d), 7.9.8(f–h), 7.9.10(b), 7.9.11(b), 7.9.22(b) | For a local level-0 call, match positionals and omitted trailing defaults. Check explicit read, write and state slices after forwarding arguments. |
| B05 | 7.9.12(c) | Check both scan payloads when a call supplies a length, a value or both. Discarded zero and X digits are legal. |
| B06 | 6.3.11(c), 6.4.10(h) | For two-bit `d`, the expression `&2 & d` groups as `&(2 & d)`. Here `d` supplies the width for 2. The standalone reduction `&(1'b0,4)` has no width for 4. |
| B07 | 7.6(b), 7.9.8(h) | Check the operand type after substitution. A scalar enum name can supply write data. A scan length requires a number. A default of `r($i)` selects exactly one bit even when the index is unknown. |
| B08 | 7.8(c), 7.9.12(c) | When several literal values reach one unresolved target, the highest set bit among them determines its minimum width. See the [branching call benchmark](pdl/pdl-block-review.md#branching-call-benchmark). |
| B09 | 6.4.10 grammar | In both profiles, formatting keeps the reduction tokens in `& &d` and `\| \|d` separate. Otherwise a second parse would see a Boolean operator. |
| B10 | 6.4.10(h) | In `d & 1 & 0`, the width of `d` determines the width of both unsized operands. A final one-bit result can also supply a width. An unconstrained reduction cannot. |

The strict checks use module defaults, nested instance bindings and known
level-0 calls in one document. They leave external
instances, unknown return states, unresolved arguments and runtime behavior to
tools with that context. The four changes to Partial in Clause 7 concern
substitution, omitted defaults, positional order and evaluation of local
calls. They do not establish full procedure execution.

## Nested ICL parameters

At `834a9e4`, a direct override could trigger a width diagnostic that
disappeared when an intervening module forwarded the same parameter.
For example, the declaration below fits the defaults. The instance under
`Root` needs two bits for the attribute but receives only one.

```icl
Module Leaf {
  Parameter W = 2;
  DataInPort d;
  Attribute data = $W'b11;
}
Module Mid {
  Parameter P = 2;
  DataInPort d;
  Instance u Of Leaf { Parameter W = $P; InputPort d = d; }
}
Module Root {
  DataInPort x;
  Instance outer Of Mid { Parameter P = 1; InputPort d = x; }
}
```

Strict mode reports significant truncation on the attribute. Changing
`P` in `Root` to 2 makes the file valid. The default profile accepts
both inputs. The [111 cases](../../../tests/cases/ieee1687/validation.json)
cover 40 lettered provisions. Strict mode now catches 51 additional errors.
The other 60 strict outcomes and all 111 default outcomes are unchanged.

| Group | Sources | Evidence |
|---|---:|---|
| N01 | 30 | Forwarded widths, arithmetic, local parameters, string versus numeric overrides, sized indices and attributes. See §§6.3.5, 6.3.8, 6.3.10, 6.4.7 and 6.5.4–5. |
| N02 | 52 | Port sources, enables, register loads, resets, capture, data, logic comparisons, mux codes and arms, groups, aliases and enum users. See §§6.4.6–15 and 6.5.2–3. |
| N03 | 29 | Split ports, scan taps, selector resets, addressed members, nested groups, wide and concatenated values, sibling overrides and isolated alias end states. See §§6.3.8, 6.4.5–9, 6.4.15 and 6.5.2–3. |

Six provisions now have local checks for the full parameter path within the
document. The validator compares enum widths with data inputs (§6.4.6.6(b)),
data outputs (§6.4.6.7(d)), scan registers (§6.4.8(f)) and aliases
(§6.5.2(c)). It sizes alias end states (§6.5.2(d)) and resolves numeric
and string attribute parameters (§6.5.5(b)). External definitions, the
[integer limits](#integers-after-sizing-and-arithmetic) and the resource
limit below still apply.

The validator caches checks by module and parameter overrides. Each
connection and set of end-state constraints retains its own instance
path. Equal sized bit patterns can share a check across different
concatenations. The cache distinguishes X from 0 and 1. For unsized
literals beyond machine precision, it ignores separators and case
but preserves the radix and digits until the target size is known.
Two different arithmetic overrides per level can create exponentially
many distinct combinations.
The strict parser budgets the greater of 1,000,000 tokens or four times
the input token count for additional nested bindings. It charges the
length of the target module before building a new environment. Direct
bindings and reuse of a cached binding incur no charge. A warning gives
the name and line of the first skipped module. If an earlier warning
already occupies the document's diagnostic span, the messages share that
span. Diagnostics for proven errors still take priority.

Run `python3 tests/src/icl/test_icl_nested_bindings.py --build build`
for the [generated hierarchy checks](../../../tests/src/icl/test_icl_nested_bindings.py).
The CLI and live server exercise a shared hierarchy 1,024 levels deep,
a branching example with distinct values, warning recovery and a
zero-width attribute that only fails after 32 levels of forwarding.
They also compare a 128-bit override with two concatenated 64-bit
halves. Both paths must reach the same failing attribute even when
13 branching levels repeat those alternatives. The same check pairs
a 129-bit literal with an inverted literal of equal value. Different
low bits, high bits or X bits still require distinct bindings. Another
test prepends one bit at a time for 8,192 levels and uses every inverted
parameter as an index.

The same test generates four more §6.4.10(b,h) inputs. Two slices of
2^63 bits each overflow a 64-bit width when concatenated. Reducing
each slice by one bit fits. Two unsized comparison operands have no
width to infer from, but sizing one operand resolves the other.

N10 checks §6.3.5(a) with six wide parameter expressions. For example,
`64'h0,64'h1` and `128'h1` have the same magnitude. Both can supply a
literal width of one. Zero, unknown or unrepresentable widths still fail.

The generated cases compare differently grouped periodic parameters
at 25 levels of doubling. The cache treats X as a distinct symbol and
uses the [Fine–Wilf periodicity bound](https://www.sciencedirect.com/science/article/pii/S0890540107001411)
for exact comparisons. The same bound applies to known register values,
addresses and alias end states. A register reset must be known on the
slice covered by an alias end state. [Register defaults](#register-enums-and-reset-values)
allow X to match either binary value. The generated tests
exercise both a data register and a pair of aliases whose end states
come from an enclosing instance.

N13 covers the position of X digits in §6.4.10(g). An override can
supply X to a comparison argument as in `d == $W`. Using the same
value in `$W == 1'b0` puts X in the left operand, which strict mode
rejects. Eleven pairs cover forwarded binary, hexadecimal and unsized
values, Boolean and bitwise operators, reductions, concatenations and
a reference to an external port. The check is local to the expression
and its parameter bindings. It does not predict runtime signal values.

## External ICL selections

N04 covers §§6.3.10.4.1(c), 6.3.10.4.2(c) and 6.4.10(d). In
`u.q[$W-2]`, the module using the name supplies `$W`. The parser checks
the expression there, including when an enclosing instance overrides the
parameter or an external definition is missing. Strict mode diagnoses a
negative index, a string, an undefined parameter or division by zero.
The 21 sources include 11 errors previously missed in strict mode.
This completes the local substitution check in §6.4.10(d). Checking
whether the selected bits exist still requires the external declaration.

N05 adds 40 sources. An external signal can have an unknown declaration
and a known selection width. Under §§6.3.10.4.1(a) and 6.3.10.4.2(a),
`u.q[7]` selects one bit and both `u.q[7:6]` and `u.q[6:7]` select two.
Strict mode uses these widths for connections, logic, muxes, one-hot groups,
alias end states and the space left for an unsized number. For example,
`Alias a[1:0] = u.q[8], d;` places a scalar `d` at bit 0. Its end state
can be checked against another alias of `d`. The 18 previously accepted
errors have matching controls. Whole external ports, enum tables and
target types still require the missing definitions.

N06 adds 40 sources. An unresolved port consumes at least one bit.
An unsized number also needs at least one bit (§6.3.12(l)). For example,
a two-bit output cannot take `u.x, 2`. After reserving one bit for
`u.x`, only one bit remains for 2. The same minimum applies to group
members and to alias offsets. In `u.x, d, u.y`, a scalar `d` must occupy
the middle bit of a three-bit alias. A wider alias leaves its position
uncertain, so checks that depend on that position wait for binding.
The prefix and suffix remain fixed in either case.

N07 adds 69 logic expressions for §6.4.10(a,b,f,h) and numerical
boundaries for §6.3.8(j). In a bitwise expression, either operand can
supply a fixed width. Without one, the parser keeps the larger minimum
of the two operands. Concatenation adds those minima. For example,
`(u.x & 4), (u.y | 2)` needs at least five bits, even before the two
external ports are bound. The strict parser checks the resulting limits
at comparisons, Boolean operators and the one-bit result. A reduction
can still accept a wide argument. The controls include 2 to the power
of 200 and the adjacent integers.

N08 adds 36 split input cases for §§6.4.6.24(b), 6.4.6.25(c) and
6.4.6.26(d). The minimum for an unsized number includes every significant
bit. In a four-bit input connected to `z.a, 2, z.b`, the literal must
occupy both middle bits. In a five-bit input it must occupy the center
bit, but the two adjacent bits depend on the external widths. Strict
mode rejects a literal on an address or enable bit whenever the overlap
is certain, in either index direction.

N09 adds 51 cases for §§6.4.11(a), 6.4.12(a) and 6.4.13(a).
Scan, data and clock muxes use a common selector width across all
codes, including alternatives separated by `|`. A selector containing
`z.a, d` needs at least two bits when `d` is scalar. A one-bit code is
therefore invalid even if the definition of `z` is absent. A sized code
also constrains earlier unsized codes. When only external binding can
supply the width, a concatenation with a single unsized term can wait
for that binding.

## Scope of instance overrides

N12 covers 38 sources. Strict mode evaluates the right-hand side of
`Parameter B = $A;` in the module containing the instance. Loading the
child is only necessary to check the name and type of `B` against its
declaration (§6.4.7(q)). Missing child definitions used to hide 13
local errors, including division by zero, an undefined parameter and
significant truncation. The default profile accepts all 38 sources.

The string concatenation example in §6.5.4 on printed page 139 suggests
that one override could supply a value to a sibling override. The rules
leave lookup precedence unclear. On 2026-12-14 we ran ten fresh Tessent
Shell 2026.2 sessions using `patterns -ijtag`, `read_icl`,
`set_current_design Probe` and `write_icl`. The complete inputs in
[validation.json](../../../tests/cases/ieee1687/validation.json) match
the tested files by SHA-256.

| N12 cases | Tessent result |
|---|---|
| `constant`, `literal`, `parent`, `string-parent` | Bound and exported numeric and string controls. |
| `shadow-parent`, `shadow-sibling` | A parent value of 4 and an override of 2 produced a four-bit child port. Connecting four bits passed and two bits failed. |
| `sibling`, `sibling-default`, `string-sibling`, `undefined` | Reported an unknown parameter. Neither another override nor the child default supplied the reference. |

The controlled results support the existing parent lookup for resolved
children. The parser now uses that same lookup when only the parent is
available. The ten `N12-external-*` fixtures remove the child definition.
The remote evidence is in
`test_icl_toolsets/test_parameter_scope/run_20261214_override_sources`.
Use the shared `run.tcl` from each case's `out/tessent` directory.

## Register enums and reset values

N14 covers §§6.4.8(g,s,t) and 6.4.9(j,p). Strict mode checks named
register defaults and resets against the register's own enum. A bare
capture name can also denote a signal. If both meanings are available,
the enum wins. The 17 local cases include an enum value that changes
after two intervening modules forward a parameter. The new value can
conflict with the default even when the original value matched.

The comparison treats X as unconstrained. A pair of known bits must
match at every position, including those above bit 63. This resolves the
case of an X in the default opposite a known reset bit using the observed
Tessent behavior. The local check concerns the two declared values.
It does not verify how the device initializes or reacts to reset.

| Reset | Default | ScanRegister | DataRegister |
|---|---|---|---|
| `01` | `01` | Accept | Accept |
| `01` | `00` | Conflict | Conflict |
| `01` | `0X` | Accept | Accept |
| `0X` | `01` | Accept | Accept |
| `0X` | `0X` | Accept | Accept |
| `01` | `X0` | Conflict | Conflict |

Tessent Shell 2026.2 and strict mode agreed on all 12 inputs on
2026-12-14. Each Tessent session used `patterns -ijtag` setup,
`read_icl`, `set_current_design Probe` and `write_icl`. SHA-256
comparisons matched the tested sources to the fixtures. Remote results
are under `test_icl_toolsets/test_register_load_values`. Use the six
data cases in `run_20261214_default_x` and the six scan cases in
`run_20261214_scan_controls`. The first six scan attempts omitted the
interface controls and are excluded. The compatibility profile accepts
all 29 N14 fixtures.

The [generated tests](../../../tests/src/icl/test_icl_nested_bindings.py)
compare all 243 pairs of two-bit and three-bit words over `0`, `1` and
`X` against a six-bit expansion. They also exercise two long repeating
values with different periods. In one
complete cycle, positions can meet exactly when their indices have the
same remainder modulo the greatest common divisor of the periods. Strict
mode compares the ranges of remainders for known zeros on one side and
known ones on the other. For example, if only the last bit in each period
is known, the only conflict can be at the final bit of the joint cycle.
The tests include this case and a shorter register where the two bits
never meet.

For a partial cycle, overlapping remainders alone cannot prove a conflict.
The validator checks the actual slices. It also uses slices when a repeated
part would need more than 64 different starting offsets. To limit work on
repeated values containing X, it allows the greater of 65,536 operations
or four per input byte for these comparisons. This counts comparisons of
overlapping periods, their parts and the offsets visited. Exhaustion
produces one warning naming the line of the first incomplete
`DefaultLoadValue`. Normal comparisons continue and proven errors still
take priority. These limits apply to §§6.4.8(s) and 6.4.9(j).

## Alias sources

For a register declared as `s[0:7]`, the rightmost bit is `s[7]`. If
`Alias a[7:0]=s;` names that register, `ScanInSource a[0];` selects the
correct tap. Selecting `a[7]` reaches `s[0]` instead. Both bits may be
used together as write data from one register.

| Group | Inputs | Strict checks |
|---|---:|---|
| A01 | 16 | §6.5.2(e). Validate each declaration in a split alias target, including child ports. A slice confined to a legal port remains legal. |
| A02 | 29 | §§6.3.12(c), 6.4.6.2(b), 6.4.8(c). Trace scan taps through local aliases. A data input may contribute to a scan output concatenation but cannot supply a register's `ScanInSource`. The bare register permission in §6.4.8(u) applies to a direct register name. |
| A03 | 17 | §6.5.2(f,g). An alias of a direct child port may feed another alias. Reject an instance input that uses it as a signal, including when the receiver's definition or the exact destination bit is unavailable. |
| A04 | 30 | §§6.4.6.13(d), .14(g), .15(c), .16(d), .21(b), .22(h). Data driving reset, TMS or TRST must pass through a two-input `DataMux` with the matching control. An alias may feed the data arm. |
| A05 | 32 | §6.4.9(k). Check direct and aliased terms together. Allow any combination of module data inputs or slices of one register. Follow only the selected part of a mixed alias. |
| A06 | 23 | §6.5.2(f,g). If any target crosses two or more instances, no ICL construct may reference that alias, including another alias. Two separate single-level targets do not trigger (g). |
| A07 | 21 | §6.4.9(t). An alias of an addressed module's logical data input cannot feed unrelated logic or a selectable register. A slice selecting only register bits remains legal. |
| A08 | 25 | §6.3.12(d). An alias may name a local data output. That output cannot supply a local data signal. Check the selected bits in scan outputs, logic, muxes, captures, enables and instance inputs. |

The validator follows each selected interval once per binding and source
category. For example, a scan tap has a rightmost-bit constraint and a
write can use the whole register. Writers that share a slice must agree
on its source. The
[hierarchy regression](../../../tests/src/icl/test_icl_nested_bindings.py)
checks 5,000 aliases shared by 1,000 writers through the CLI and language
server. The [remaining checks](ieee1687-remaining.md#icl) include tracing
module inputs back to top-level ports and checking the actual mux behavior.

### Tessent alias probes

The Tessent Shell Reference Manual v2023.4 `Alias` topic describes alias
chains and restricts hierarchical targets to PDL use. On December 14,
2026, 15 fresh Tessent Shell 2026.2 sessions in `patterns -ijtag` tested
the first 15 A06 [fixtures](../../../tests/cases/ieee1687/validation.json).
Each run attempted `read_icl`, `set_current_design Probe`, `write_icl` and
`set_system_mode analysis` in order.

| A06 suffix | Local input `d` | Direct child `u.o` | Grandchild `u.v.o` |
|---|---|---|---|
| `base` declares the alias | Analysis | Analysis | Analysis |
| `chain` declares another alias of it | Analysis | Analysis | Rejected at import |
| `drive` sources a data output | Analysis | Analysis | Rejected at import |
| `forward` or `sliced` references it before declaration | — | Analysis | Rejected at import |
| `parent` references the alias from a parent module | — | Rejected at design binding | Rejected at design binding |

The two-level chain result confirms that §6.5.2(g) includes another
alias declaration. In `A06-one-drive`, Tessent retained `Source a` in
the export. The default parser accepts this extension. Strict mode applies
§6.5.2(f) to a port declared in another module and rejects the signal use.
In both parent cases Tessent rejected the target type at binding. Strict
mode permits the one-level alias chain under (f) and rejects the two-level
one under (g). The probes did not execute PDL or verify retargeting.

Nine further sessions tested `A08-out-*`, `A08-logic-*` and `A08-scan-*`.
All passed import. Each source was a local data output `p`, the alias
slice selecting `p`, or the adjacent slice selecting data input `d`.
Tessent rejected all six uses of `p` at design binding. The data output
and logic cases selecting `d` reached analysis. All three scan cases also
reported an ambiguous implicit scan interface at binding.

Four more runs supplied `ShiftEnPort se;` and
`ScanInterface client { Port si; Port so; Port se; }`. The control with
`Source si;` reached analysis. Tessent rejected both ways of selecting
`p` and the slice selecting `d` at binding, now without the interface
diagnostic. Strict parsing permits the data alternative in
`concat_scan_signal` on printed p. 70. This does not establish a working
scan path.

## Integers after sizing and arithmetic

Each group checks the CLI and live language server with and without
`--strict-ieee`. Run `python3 tests/src/test_ieee1687.py --build build --group V01`
and substitute `V02` or `V03` for the other groups.

| Group | Inputs | Clauses and checks |
|---|---:|---|
| V01 | 19 | §§6.3.5(a), 6.3.8(b,g–l), 6.3.10.4, 6.3.11(a), 6.5.4(d). The value of `4'hX2` is 2. At width 5 one unknown bit survives. Discarding a set bit remains an error, even when the discarded digits also contain X. |
| V02 | 20 | §§6.3.5(a), 6.3.8(b,g–j), 6.3.10.4, 6.3.11(a), 6.5.4(d). Inversion applies across the declared width. For example, `~65'h1fffffffffffffffe` yields 1. A double inversion and concatenation with a trillion-bit zero prefix also yield a usable index. |
| V03 | 50 | §§6.3.5(a), 6.3.8(b,j,l), 6.3.10.4, 6.3.11(a), 6.4.7(q), 6.5.4(d). Resolve arithmetic before checking a width, index or endpoint. Cover local and inherited parameters, right grouping, negative intermediates, zero divisors, overflow and truncation. |

The strict frontend tries checked signed 128-bit arithmetic first. On
overflow it retries that expression with up to 1024 magnitude bits using
Boost.Multiprecision. For example, `170141183460469231731687303715884105728%7`
resolves to 2. Stored operands and arithmetic results must fit in unsigned
128 bits. A final index must be in 0 through
2^63−1 and a literal width in 1 through 2^63−1. These implementation bounds
keep the affected rules [partial](ieee1687-remaining.md#icl).
An explicitly sized constant may be wider than 128 bits. The validator
records which of the value and its complement fit in 128 unsigned bits.
It combines these magnitudes during concatenation, so inversion can
reuse them without walking the parameter chain. Unknown bits that
survive sizing still prevent integer conversion.

The generator still uses checked signed 64-bit expression operands and
intermediates. The [expression tests](../../../tests/src/pattern/pattern_expression_test.cc)
check that a later division or remainder cannot hide generator overflow.

## Wide values and indices

Use the group ID with the [fixture runner](#verification). For example,
`python3 tests/src/test_ieee1687.py --build build --group W03` checks alias
end states in both modes through the formatter and the language server.

| Group | Printed clauses | What the tests establish |
|---|---|---|
| W01 | 6.3.8(g–i,l), 6.4.8(s), 6.4.9(j) | Strict mode detects disagreement at bit 64 between `65'h10000000000000000` and `65'b0`. An X in the reset leaves that bit unconstrained. Binary X represents one bit and hexadecimal X represents four. |
| W02 | 6.4.8(p) | Strict mode checks directly selected bits of a register reset in either index direction, including the source reset and receiving index under an enclosing override. An unknown bit outside the selection is harmless. |
| W03 | 6.3.8(j,l), 6.5.2(h) | Strict mode checks overlapping assignments and reset values through reversed and inverted slices, split ports and nested parameter overrides. Both modes accept `1'bX0` as zero and reject `5'hX0` as an end state because one X bit survives. When the target determines the width, strict mode checks the resolved bits. |
| W04 | 7.8(c), 7.9.10(b), 7.9.11(b), 7.9.22(b) | Both modes reject `iWrite r(18446744073709551616:18446744073709551615) 4`. Its two-bit slice accepts `0bX11`. The same fit check applies to numeric `iRead` and `iState` data. |
| W05 | 7.9.17(g) | In a known level-0 call path, strict mode matches `iClock c[0x10000000000000000]` to `iRunLoop 1 -sck c(18446744073709551616)`. Index zero is a different clock. |
| W06 | 6.4.9(u) | Strict mode detects duplicate direct group addresses after sizing, zero extension, inversion and parameter concatenation. |

The ICL validator stores runs of identical bits and reuses parameter values.
It checks each instance’s incoming assignments together with its own alias
end states. See the [measurements](../../src/icl/icl-conformance-review.md#wide-value-checks).
A 100,000,000,001-bit zero needs one run. PDL uses the literal digits to
compute endpoint differences. Dynamic indices and unknown digits in range
endpoints can leave a width unresolved. Object widths without explicit
slices require ICL binding. The tools do not run Tcl to infer these values.

## Reproducing the differences

Build the tools using the [verification commands](#verification). Run each
input separately on standard input, for example with
`build/icl-format --strict-ieee` or `build/pdl-format --strict-ieee`.
Omit the flag to compare compatibility mode. An accepted input returns 0.
A rejected input returns 2 with a diagnostic. Leave off `--check` here
because it can return 1 for a valid file that needs formatting.

Strict mode accepts D06 and D09 and rejects the other 13 original inputs.
Both modes accept every control.
Compatibility mode accepts all 15 original inputs. Each control changes
only the indicated text and isolates a parsing decision. It need not
describe a functionally equivalent device.

### ICL inputs

For D01, send the exact bytes without a trailing line ending. Change
`'%s'` to `'%s\n'` for the control.

```sh
printf '%s' 'Module M { DataInPort d; } //tail' | build/icl-format --strict-ieee
```

Each of the following blocks is a separate input. For the control, make
the indicated replacement once.

**D02** Change `W = 1` to `W = 2`.

```icl
Module M {
  DataInPort d;
  Instance c Of C {
    Parameter W = 1;
  }
}
Module C {
  Parameter W = 2;
  DataOutPort q;
  Attribute a = $W'b11;
}
```

**D03** Change `DataOutPort` to `ToResetPort`.

```icl
Module M {
  DataInPort s;
  ResetPort r;
  DataMux m SelectedBy s {
    1'b0 : r;
    1'b1 : s;
  }
  DataOutPort q {
    Source m;
  }
}
```

**D04** Change `W = 2` to `W = 1`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source c.o;
  }
  Instance c Of C {
    Parameter W = 2;
    InputPort i = i;
  }
}
Module C {
  Parameter W = 1;
  ScanInPort i;
  ScanOutPort o {
    Source r[0];
  }
  ScanRegister r[$W - 1:0] {
    ScanInSource i;
    ResetValue 1'b0;
  }
}
```

**D05** Change `ScanInSource i;` to `ScanInSource i; ResetValue 1'b0;`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source m;
  }
  ScanRegister r {
    ScanInSource i;
  }
  ScanMux m SelectedBy r {
    1'b0 : i;
    1'b1 : r;
  }
}
```

**D06** Change `ScanInSource r;` to `ScanInSource r[0];`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source s;
  }
  ScanRegister r[3:0] {
    ScanInSource i;
  }
  ScanRegister s {
    ScanInSource r;
  }
}
```

**D07** Change the first `AddressValue 0;` to `AddressValue 1;`.

```icl
Module M {
  DataInPort d;
  AddressPort a;
  WriteEnPort we;
  ReadEnPort re;
  DataOutPort q {
    Source g;
  }
  OneHotDataGroup g {
    DataRegister r {
      AddressValue 0;
    }
    DataRegister s {
      AddressValue 0;
    }
  }
}
```

**D08** Change `DataInPort d;` to `DataInPort d[1:0];`.

```icl
Module M {
  DataInPort d;
  AddressPort a;
  WriteEnPort we;
  ReadEnPort re;
  DataOutPort q[1:0] {
    Source g;
  }
  OneHotDataGroup g[1:0] {
    DataRegister r[1:0] {
      AddressValue 0;
    }
  }
}
```

**D09** Change `SelectedBy ir` to `SelectedBy d`.

```icl
Module M {
  TMSPort t;
  ToIRSelectPort ir;
  DataInPort d;
  ScanInPort i;
  ScanOutPort o {
    Source m;
  }
  ScanRegister a {
    ScanInSource i;
  }
  ScanRegister b {
    ScanInSource i;
  }
  ScanMux m SelectedBy ir {
    1'b0 : a;
    1'b1 : b;
  }
}
```

**D10** Change `ScanInSource i;` to `ScanInSource i; ResetValue 1'b1;`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source r;
  }
  ScanRegister r {
    ScanInSource i;
  }
  Alias a = r;
  Alias b = a {
    iApplyEndState 1'b1;
  }
}
```

### PDL inputs

D11 uses a literal form feed (byte 0x0C). Replace `\f` with one space
for the control.

```sh
printf 'iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\niProc p {} { iRead\fr; }\n' | build/pdl-format --strict-ieee
```

**D12** Change `{{a}}` to `{a}`.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc p {{a}} { iApply; }
```

**D13** Change `{1}` to `{0b1}`.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc p {} { iScan si 1 -si {1}; iApply; }
```

**D14** Change `r(0)` to `r`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iGetReadData r(0) -chain c
```

**D15** Change `r(0)` to `r`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iGetMiscompares r(0) -chain c
```

## Conditional expressions

**J01, J04 and J05 · §6.4.10(f, g, j), pp. 122–124.** Rule (f) calls for a one-bit
condition. Rule (j) requires evaluation of both alternatives and equal
widths. The operator list and grammar omit the conditional. Consequently
`--strict-ieee` diagnoses `?` and the IEEE interpretation remains open.
The Tessent Shell Reference Manual v2023.4 topic `LogicSignal` did not
supply this missing production either.

### Choosing the compatibility behavior

Tessent Shell 2026.2 ran each constructed input separately in
`patterns -ijtag` setup mode with `read_icl`, `set_current_design` and
`write_icl`. The counts below use the completed export and its output
file. They include repeated controls. Ports `a`, `b` and `c` are scalar,
and `ab` and `bc` each have two bits.

| Run | ICL exports | Distinguishing observations |
|---|---:|---|
| `syntax` | 8/9 | Both `a ? b : c` and `(a ? b : c)` passed. A two-bit literal in the false alternative failed. |
| `widths` | 7/15 | A two-bit selector, two two-bit alternatives, two unsized alternatives, bare X and a missing colon failed. A comparison can provide the selector. |
| `operands` | 9/9 | Compact spelling, explicit nesting, one unsized alternative and an unsized condition passed. |
| `literals` | 6/8 | A concatenation and an inverted two-bit literal failed. `a ? 2 : c` imported successfully. |
| `ranges` | 5/9 | Both `ab[1:0]` and `ab[0:1]` failed as alternatives. `ab[1:1]` passed as a selector. `a ? (1 \| 0) : 1` failed because neither alternative supplies a width. |
| `unary` | 4/8 | `a ? ~(1 \| 0) : b` passed. Replacing `b` with `1` failed. Logical negation provided a one-bit result. Tessent rejected the prefix reduction example during parsing. |

The [Honza255 grammar](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/icl_parser/icl.g4#L330-L343)
has no conditional production. The [ANTLR comparison driver](../../../tests/antlr_diff.py)
at this revision counted lexical errors, parse errors and trailing input.
The reference rejected all 51 inputs containing `?` and accepted the seven
controls. These observations establish a vendor dialect. They leave the
IEEE production unspecified.

Tessent exported `a ? b : b ? a : c` as `(a ? b : b) ? a : c` and
`a ? b ? a : c : b` as `a ? (b ? a : c) : b`. Compatibility mode follows
this grouping. Boolean operators bind more tightly. Write `a ? b : (b ? a : c)`
to put the second choice in the false alternative. The formatter retains
the original parentheses and comments. A literal X remains illegal outside
the comparison value under (g).

### Generation and warnings

A separate experiment drove the write enable of a data register `r` from
the expression. A child output `mask.out` forwarded an input tied to
`1'bx`. In `patterns -ijtag` analysis mode each case opened a pattern set
without an initial reset and attempted `iWrite r 1`, `iApply`, close and PDL
export. The `apply_patterns` and `apply_controls` runs exported 2/6 and
3/6 PDL files respectively. A direct input, a constant one and a controllable
selector with both alternatives high worked. With `mask.out` as selector,
neither two ones nor two copies of the same controllable input yielded a
solution. The all-zero case was permanently disabled. These outcomes
measure write feasibility. They do not define a general three-valued truth
table.

The generator conservatively returns X for an unknown selector, even for
identical alternatives. Both the [concrete evaluator](../../../src/pattern/pattern_logic.cc)
and [symbolic model](../../../src/pattern/pattern_symbolic.cc) apply that
choice. Elaboration checks one-bit operands after binding and rejects
significant truncation, including the unsized 2 above. Compatibility
formatting checks directly visible widths and leaves binding to elaboration.

Successful compatibility inputs produce one warning at the first `?` per
ICL document. The CLI sends it to stderr, both language servers publish
severity 2 for ICL buffers, and the generator includes it in its messages.
Errors take precedence. Formatting, `--check` exit status and native PDL
syntax are unchanged by the warning.

Run `python3 tests/src/test_ieee1687.py --build build --group conditional`
for the 30 paired cases. The [logic](../../../tests/src/pattern/pattern_logic_test.cc),
[symbolic](../../../tests/src/pattern/pattern_symbolic_test.cc) and
[flat replay](../../../tests/src/pattern/test_icl_pattern_generation_main.py)
tests check evaluation and generation independently. The EDA workspace
retains the eight runs under
`test_icl_toolsets/test_logic_signal_ambiguities/run_20261213_<run>`.
Each has a `run.tcl` and `test_<case>/probe.icl`, with logs in
`logs/tessent/` and exports in `out/tessent/` under that case. Two setup
attempts (`apply` and `apply_tied`) are excluded from the results because
of a circular control and an unsaved-pattern exit prompt respectively.

## Repeated ICL properties

R01 covers the repeated items in §§6.4.6.16 and 6.4.16 (printed pages
100 and 131–133). Table 4 on p. 81 marks `Attribute` as repeatable
and shows `Source` without that marker for `ToTMSPort`. The introduction
to §6.4.6 directs readers to the detailed port definitions. Under
§6.3.4(a), both profiles use the grammar on p. 100. It allows repeated
items including `Source`, and the port rules give no explicit limit.
For comparison, §6.4.6.9(a) explicitly limits `ToCaptureEnPort` to
one `Source`. Both modes enforce that limit.

The interface and chain productions each allow repeated
`DefaultLoadValue` items in the same body.
The [Honza255 grammar](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/icl_parser/icl.g4#L371-L383)
also allows repeated interface and chain items. The Tessent Shell Reference
Manual v2023.4 topic `ToTMSPort` explicitly limits `Source` to one.

On 2026-12-14, nine fresh Tessent Shell 2026.2 sessions in
`patterns -ijtag` setup tested three declarations. The control specified
one property. Each variant repeated it with the same or a different value.
For each control, `read_icl`, `set_current_design Probe` and `write_icl`
succeeded. All six repeats failed at `read_icl` with a duplicate diagnostic.

| Declaration | Property | Single value | Identical repeat | Different repeat |
|---|---|---|---|---|
| `ToTMSPort b` | `Source` | `a` | `a`, `a` | `a`, `1'b1` |
| `ScanInterface client` | `DefaultLoadValue` | `1'b0` | `1'b0`, `1'b0` | `1'b0`, `1'b1` |
| `Chain c` | `DefaultLoadValue` | `1'b0` | `1'b0`, `1'b0` | `1'b0`, `1'b1` |

Both modes preserve repeated items in source order. The first repeated
keyword triggers a portability warning even for identical values.
The tool reports it once per document. If a conditional expression
already has a warning, the combined message stays at the first `?`
and includes the first repeat's line number. Separate chains can
each have a default. Both modes reject a default outside the chains
when chains exist (§6.4.16(l)). The generator rejects repeats in the
selected hierarchy because it cannot infer a unique source or load.

Compared with `08a8684`, nine strict successes now also parse by default.
Four more fragments parse by default while strict mode still reports
the missing signal, invalid interface or parameter errors in
`R01-invalid-source`, `I95`, `R02-first` and `R02-last`. Both modes
report significant truncation in `R02-repeat`. The IEEE runner requires every strict
success to parse in compatibility mode. This covers 1,569 ICL and 739
PDL successes in the current fixture set.

Run `python3 tests/src/test_ieee1687.py --build build --group R01` to
check the nine inputs and three additional controls. Remote inputs and
logs remain in `test_icl_toolsets/test_repeated_icl_properties/run_20261214_cardinality`
with a shared `run.tcl` and one `test_<case>` directory per model.

## Interface and chain load values

R02 covers §6.4.16(b) and the numeric and parameter rules in §§6.3.8,
6.3.11 and 6.5.4. The strict validator previously inspected only the
ports in each interface and chain. It now checks every `DefaultLoadValue`
against the parameter values available for that instance.

```icl
Module Probe {
    Parameter W = 2;
    ScanInPort si;
    ScanOutPort so;
    ShiftEnPort se;
    ScanInterface client {
        Port se;
        Chain c { Port si; Port so; DefaultLoadValue $W'b10; }
    }
}
```

The literal fits at `W = 2`. If an instance overrides `W` with 1, the
literal loses a set bit and strict mode reports the error at `$W'b10`.
The check also applies when the parent forwards a known override. It
rejects missing or string parameters in numeric positions, inverted
unsized values and concatenations with two unsized terms. One unsized
term can still take its width from the reset scan length.

Run `python3 tests/src/test_ieee1687.py --build build --group R02`
for the 23 cases. R03 covers when a default is mandatory.

## Black-box client defaults

Under §§6.4.5 and 6.4.16(b), an explicit client on a black-box module
needs a `DefaultLoadValue`. When the interface declares chains, each
chain needs its own default. For example, removing the default in the
[preceding example](#interface-and-chain-load-values) makes strict mode
report the missing value at `Chain c`. Giving `so` a `Source si;` instead
describes a wired path and removes that requirement.

Strict mode infers a black box from a module containing only ports and
interfaces, allowing parameters, aliases, enums and attributes. An explicit
port source or internal component stops this inference. The check uses
the existing interface classification, including an implicitly associated
shift input. It applies to the client type in §6.4.16(e). Host and TAP
interfaces have separate types under (f)–(h). The formatter reports
explicit connection errors before this inferred requirement.

On 2026-12-14, ten Tessent Shell 2026.2 sessions in `patterns -ijtag` read
the models with `read_icl`. Seven passed `set_current_design Probe`,
`write_icl` and `set_system_mode analysis`. The other three failed at
`set_current_design` with `ICL104-1`.

| Model | Reached analysis | Missing default at design binding |
|---|---|---|
| Client with no chains | R01-interface-control | R03-missing |
| One explicit chain | R01-chain-control | R03-chain-missing |
| Two explicit chains | R03-both | R03-second-missing |
| Wired output or omitted interface | R03-wired, R03-no-interface | — |
| Client-TAP | R03-tap, R03-tap-missing | — |

The [earlier broadcast example](../../src/pattern/pattern-retargeting-references.md#ieee-instance-and-client-interface-example)
also reported ICL104. The new inputs and logs are in
`test_icl_toolsets/test_repeated_icl_properties/run_20261214_black_box_loads`.
Compatibility mode accepts omissions during editing. [§6.4.16(b) remains partial](ieee1687-remaining.md#6416-scaninterface)
because a single document may omit interfaces or wiring and a port count
cannot establish the reset scan length.

### Implicit shift direction

A bare pair can have both a single `ShiftEnPort` and a single
`ToShiftEnPort` available. Sections 6.4.16(d)–(j) and 6.7 describe the
types and implicit connections but give no tie-break for this pair.
Following the [reference policy](../../requirements.md#language-conformance-and-references),
strict mode uses the client interpretation observed in Tessent 2026.2.
List the outgoing shift explicitly to indicate a host.

In eleven further comparisons, Tessent read every model. At
`set_current_design` it reported `ICL104-1` for all four bare pairs
without a load, including reversed shift declarations and an interface
named `host`. It also rejected a missing load with an explicit input
shift, with only an implicit input shift, or with a chain. An explicit
output shift, an implicit output shift alone, a loaded pair and a
loaded chain all reached analysis. The fixtures are `R03-shift-*` and
`R03-implicit-shift`. See the sibling runs `run_20261214_implicit_direction`
and `run_20261214_implicit_pair_load`. The latter contains the corrected
loaded pair. An earlier input put the load outside the interface and
failed at import, so it is excluded from the comparison.

Run `python3 tests/src/test_ieee1687.py --build build --group R03`.
Of the 59 cases, 28 isolate the requirement and 31 add a default to an
earlier positive control. The original inputs remain in their original
groups. Only their strict expectations changed. The paired `-loaded`
controls pass in both modes and retain the earlier checks for port
membership, broadcast, reset selection and access links.

## AccessLink scan inputs

R04 covers §§6.4.7(d)–(e) and 6.4.17(e)–(f). The serial connection in
§6.4.17(f) supplies the selected scan input. Annex E.29 and E.30 illustrate
why that connection can be omitted from the instance. For example,
`u.si` below receives its scan data through `tap`.

```icl
Module Cell {
    ScanInPort si;
    ScanOutPort so { Source si; }
    ShiftEnPort shift;
    ScanInterface client { Port si; Port so; }
}
Module Top {
    Instance u Of Cell;
    AccessLink tap Of STD_1149_1_2001 {
        BSDLEntity Chip;
        ON { ScanInterface { u.client; } }
    }
}
```

Strict mode resolves `u.client` and the shorthand `u` before checking
connection coverage. A reference to an unloaded child still defers.
For a known child without a declared interface, a bare instance requires
one scan input and one scan output. A named interface must supply both
endpoints and exactly one chain. Selecting the same bits in several
instructions is legal. An explicit `InputPort` driver overlapping those
bits conflicts with the serial connection. A disjoint slice, unrelated
scan input, required data input or broadcast select still needs its own
connection. Compatibility mode leaves these decisions to elaboration.

The original `I-link` and four G07 single-chain controls explicitly drive
the selected input. Their source text remains intact. Strict mode now
reports the overlap first. The corresponding `R04-` controls remove that
driver to isolate the previous checks, including missing black-box defaults.
Run `python3 tests/src/test_ieee1687.py --build build --group R04`.

On 2026-12-14, Tessent Shell 2026.2 in `patterns -ijtag` loaded the
[maintained model](../../../tests/cases/ours/pattern_generation/access_link/simple.icl)
with its [companion BSDL](../../../tests/cases/ours/pattern_generation/access_link/simple.bsdl).
The named, shorthand, undeclared single-pair and explicit single-chain
variants passed `read_icl`, `set_current_design AccessTop`, `write_icl` and
`set_system_mode analysis`. An explicit scan input driver failed at
`set_current_design` with ICL98. A variant with two indistinguishable
interfaces failed with ICL137, which does not isolate shorthand lookup.
See the [connection probes](../../src/pattern/pattern-retargeting-references.md#accesslink-connection-precedence-probes)
and `test_icl_toolsets/test_access_link_validation/run_20261214_interfaces`
on the EDA host. Actual opcode selection and serial order still require
the BSDL and an executable model.

## AccessLink active signals

R05 covers the declarations used by §6.4.17(g), whole-vector references
under §6.3.12(a) and data input widths under §6.4.7(g). Annex E.30
illustrates the qualified name. In this example the `mode` output belongs
to `tap`. The child receives a single bit.

```icl
Module Child { DataInPort enable; }
Module Top {
    Instance u Of Child { InputPort enable = tap.mode[2]; }
    AccessLink tap Of STD_1149_1_2013 {
        BSDLEntity Chip;
        ON { ActiveSignals { mode[3:1]; } }
    }
}
```

Strict mode resolves declarations in any order. It rejects `tap.missing`,
an index outside the declared extent and a scalar used as an indexed
output. A reference to `tap.mode` without an index here has width three.
Changing `enable` to `enable[2:0]` would accommodate that whole output.
Generic link bodies remain opaque. No BSDL file is read during formatting.

An active signal cannot serve directly as an enabled output in a
`OneHotScanGroup` or `OneHotDataGroup` (§§6.4.14(b) and 6.4.15(d)).
A port forwarding the signal into such a group needs its own `Enable`.
The six `R05-*-group-*` examples check both groups and both kinds of
reference, including the ports with an explicit enable.

The [TAP model](../../../src/pattern/pattern_tap.cc) combines indexed
selections of one output across instructions. The validator uses the same
outer bounds and keeps the first range's direction. For example, selecting
bits 5 and 7 gives a three-bit extent. The
[TAP tests](../../../tests/src/pattern/pattern_tap_test.cc) check the
inactive middle bit and overlapping ranges under different opcodes.
Scalar and indexed declarations of the same output conflict. The parser
does not calculate the activity of an instruction.

The Tessent Shell Reference Manual v2023.4 `AccessLink` example connects
`bsdl_tap.long_setup` to an instance input. In the [R04 experiment](#accesslink-scan-inputs),
Tessent 2026.2 accepted the scalar output under one or both instructions
through analysis and rejected `tap.unknown` at `set_current_design`
(ICL56). It rejected an indexed declaration at `read_icl` (ICL1).
The IEEE production on p. 134 permits vector identifiers. Both parser
modes retain this syntax. The
[Honza255 grammar](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/icl_parser/icl.g4#L394-L402)
also uses the scalar or vector production. The Synopsys TestMAX 2026.03
`read_icl` manual describes the BSDL argument without specifying how to
combine indexed selections.

Run `python3 tests/src/test_ieee1687.py --build build --group R05` for
54 cases, including the nine `R05-probe-*` inputs used in Tessent.
The static checks leave [§6.4.17(g)](ieee1687-remaining.md#6417-accesslink)
as a runtime obligation.

### Combining active signal indices

R06 covers an interpretation of §6.4.17(g) that the tools above could
not settle. When one link lists a signal with different index expressions,
both modes warn at the first differing selection. The output spans the
lowest through highest indices, following the first selection's direction.
A single index in the first selection gives descending order. For example,
`mode[5]` and `mode[7]` imply `mode[7:5]`. The generator keeps bit 6
inactive unless another instruction asserts it.

The check compares the index tokens within one link, ignoring whitespace
and comments. Distinct expressions can warn even if a later parameter
binding gives them the same value. Reusing the same expression, declaring
a single indexed signal or using the same name on separate links stays
quiet. A generic link has no such interpretation.

The formatter, both language servers for ICL buffers and the generator
share one warning per document. A conditional expression keeps its own
diagnostic location when both messages appear together. Errors take
precedence. Run `python3 tests/src/test_ieee1687.py --build build --group R06`
and the [generator test](../../../tests/src/pattern/test_icl_pattern_generation_main.py)
`Generator.test_tap_active_signal_range_warning` to check the warning,
its location and the quiet controls. R05 also tests overlapping and
sparse selections.

## Compatibility

Use the default mode for the documented dialects. Use `--strict-ieee`
on the formatter or in the server launch arguments for a portability
check. The modes have distinct acceptance sets. The
[L3 conflict policy](../../requirements.md#language-conformance-and-references)
uses only IEEE 1687-2014 and Tessent, in that order. Other dialects
remain compatibility inputs.
An extension adds a form to the default language. A subset describes a
tool that supports fewer IEEE forms. Both parser modes retain those forms.
Before changing these checks, exercise both modes under
[the A2 regression requirements](../../requirements.md#shared-architecture-and-code-quality).

**Tool subsets.** The Tessent IJTAG User’s Manual v2023.4, “ICL and PDL
Limitations”, lists ICL namespaces, callback data registers, alias
`AccessTogether`, `iApply -together` and `iScan -stable` among its
limitations. These restrictions apply to that release. They do not
override IEEE syntax. The [pinned open-source grammar](icl/honza-icl-comparison.md#differential-procedure)
restricts capture and update sources to single signals. Both local modes
allow the concatenations in §§6.4.6.9–10. The Synopsys examples establish
observed spellings only. They cannot establish a missing feature.

| IEEE form | Default | Strict | Evidence |
|---|---|---|---|
| Repeated `ToTMSPort` sources | Accept and warn | Accept and warn | [Table 4 ambiguity and Tessent 2026.2 import](#repeated-icl-properties), I94 and R01 |
| Repeated interface or chain defaults | Accept and warn | Accept and warn | [Tessent 2026.2 import](#repeated-icl-properties), I136, R01 and R02 |
| ICL `NameSpace` and `UseNameSpace` | Accept | Accept | H16-namespace |
| Separate read and write callback registers | Accept | Accept | [IEEE callback example](../../../tests/cases/standard/data_register/callback.icl) |
| `iApply -together`, `iScan -stable`, `iState -LastReadValue` | Accept | Accept | P49, P33 and P35 |
| Concatenated capture or update source | Accept | Accept | L03-capture-2 and L03-update-2 |

**Extensions and other differences.** The conditional expression has
conflicting IEEE text. The abbreviated header is an editing fragment.
The remaining vendor additions apply only in compatibility mode.

| Example | Default | Strict | Evidence |
|---|---|---|---|
| `LogicSignal gate { a ? b : c; }` | Accept and warn | Reject | [Tessent 2026.2 experiments](#conditional-expressions), J01 |
| `ToTCKPort` with `Source`, parameterized clock divider | Accept | Reject | Tessent Shell Reference 2023.4, [ICL topics](../../src/icl/icl-conformance-review.md), I97 and I-factor |
| `iOverrideScanInterface u.client -update on -capture on` | Accept | Reject | [Tessent 2026.2 option order](pdl/pdl-block-review.md#scan-interface-override-options), K01 and P22. Both profiles reject the Table 6 spellings with `En` suffixes |
| `iNote -comment "payload [expr {1 + 2}]"` in a level-0 procedure | Accept | Reject | [Tessent 2026.2 note arguments](pdl/pdl-block-review.md#note-arguments), K06. Tessent exported `payload 3`. The local generator rejects execution at level 0 |
| `iApply -end_in_pause`, `iTake r -persistent` | Accept | Reject | Tessent Shell Reference 2023.4, [PDL topics](../../../tests/cases/pdl_eda/README.md#compatibility-evidence), P17 and P27 |
| `iRunLoop -tck 10` | Accept | Reject | [Observed Synopsys SLM input](../../../tests/cases/pdl_eda/README.md#compatibility-evidence), P19. The count-first form is portable |
| `Instance u of C;` | Accept | Reject | [Origen extension](../../src/icl/icl-conformance-review.md), I142. Use `Of` for portable ICL |
| Abbreviated `iPDLLevel 0` | Accept | Reject | Fragment support, P02. Use `iPDLLevel 0 -version STD_1687_2014` for a complete stream |
| Significant scan overflow or required formal after a default | Reject | Reject | P61 and P41. Preserve the original vendor diagnostic cases |

The [ICL corpus](../../../tests/cases/EDA_CORPUS.md) and
[PDL corpus](../../../tests/cases/pdl_eda/README.md) identify input
provenance. A vendor file can contain an extension or a genuine error.
The conditional, K01 and K06 experiments exercised Tessent import and retargeting.
R01 compared ICL import and export. The other rows report offline parser behavior.
No hardware was exercised.

## Verification

Run from the repository root with the [build prerequisites](../../src/development.md#first-build).
The corpus audit also builds model tools that require Z3.

```sh
make -j4 icl-dynamic pdl-dynamic BISON=/usr/bin/bison
python3 tests/src/test_ieee1687.py --build build
python3 tests/src/icl/test_icl_nested_bindings.py --build build
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format
python3 tests/block_review.py --binary build/icl-format
python3 tests/src/icl/test_icl_diagnostics.py --binary build/icl-lsp
make syntaxcheck keywordcheck pdlcheck corpuscheck BISON=/usr/bin/bison
```

Run a single rule with `python3 tests/src/test_ieee1687.py --build build --group D05`
or replace `D05` with any group in D01–D15, W01–W06, B01–B10, G01–G12,
H01–H07, H09–H17, `conditional`, K01–K06, N01–N14, Q01–Q09, R01–R06,
V01–V03, A01–A08, F01–F08, [E01–E11](#repeated-external-ports),
[L01–L09](#shared-widths-across-statements), [L10–L11](#paired-widths-and-bit-positions), [M01–M06](#direct-self-calls),
[M07–M26](#distinct-clock-paths),
[O01–O06 and O08–O10](#addressable-data-groups), [S01–S07](#additional-parser-checks),
[T11–T13](#continued-lists-wide-indices-and-split-ports) or
[U01–U05](#level-0-operands-and-clocks). The December 13–16, 2026 checks
used dynamic binaries built with GCC 16.2.1 and Bison 3.8.

| Check | Evidence after the fixes |
|---|---|
| [IEEE runner](../../../tests/src/test_ieee1687.py) | 3,572 ICL and 1,977 PDL sources × two modes = 11,098 checks, each comparing CLI and LSP |
| ICL | 2,180 conformance cases, 714 block cases, 30,082 syntax variants (263 seeds excluded), 5,568 keyword cases and 8 diagnostic tests |
| PDL | 212 block cases and 438 syntax properties. The 453 vendor paths map to 137 streams, with 115 accepted and 22 expected diagnostics |
| Mixed-level declarations and calls | 51 sources for Q01, 38 for Q02, 65 for [Q03](pdl/pdl-block-review.md#procedure-bindings-supplied-by-tcl), 44 for [Q04](pdl/pdl-block-review.md#clock-and-queue-checks-after-redefinition), 24 for Q05, 32 for Q06, 28 for Q07, 14 for Q08 and 19 for Q09 |
| Included in the IEEE runner | 102 sources for D01–D15, 106 for W01–W06, 103 for B01–B10, 140 for G01–G12, 197 for H01–H07 and H09–H17, 30 for J01, J04 and J05, 8 each for K01 and [K02](pdl/pdl-block-review.md#continued-scan-data), 15 for [K03](pdl/pdl-block-review.md#level-0-command-terminators), 67 for [K04](pdl/pdl-block-review.md#pdl-level-declarations), 33 for [K05](pdl/pdl-block-review.md#leading-level-0-comments), 31 for [K06](pdl/pdl-block-review.md#note-arguments), 111 for [N01–N03](#nested-icl-parameters), 257 for [N04–N09](#external-icl-selections), 6 for [N10](#nested-icl-parameters), 60 for [N11](pdl/pdl-block-review.md#significant-bits-in-calls), 38 for [N12](#scope-of-instance-overrides), 22 for [N13](#nested-icl-parameters), 29 for [N14](#register-enums-and-reset-values), 12 for [R01](#repeated-icl-properties), 23 for [R02](#interface-and-chain-load-values), 59 for [R03](#black-box-client-defaults), 36 for [R04](#accesslink-scan-inputs), 54 for [R05](#accesslink-active-signals) and 8 for [R06](#combining-active-signal-indices). All 250 original audit inputs retain their strict acceptance results. See [R01](#repeated-icl-properties) for the changed default expectations |

The [matrix](../../../tests/cases/ieee1687/rules.csv) links examples for
354 of 509 rows, covering all 121 Local and 158 Partial provisions.
A linked input demonstrates one or more cases within the stated scope.
The 91 historical gaps each have at least one strict
acceptance and one strict rejection in the [fixture set](../../../tests/cases/ieee1687/validation.json).
The runner checks these expectations, formatting stability, rejection
without edits and diagnostic agreement. A shared example can exercise
several rules. D12–D15 cover productions outside the lettered inventory.
