# ICL conformance and language services

The grammar and checks follow normative IEEE 1687-2014 Clause 6. The
[Honza comparison](../../tests/src/icl/honza-icl-comparison.md) maps the pinned
ANTLR grammar to the local grammar. Tessent-specific forms are identified by
their vendor references. See [block verification](../../tests/src/icl/icl-verification.md#check-a-grammar-block)
for case selection and [ICL verification](../../tests/src/icl/icl-verification.md)
for reference comparison, coverage and performance commands.

## Rule-by-rule validation

See the [current audit](../../tests/src/ieee1687-review.md#icl-findings) for
the original differences and their regression checks and the [assessment by clause](../../tests/src/ieee1687-rules.md)
for the scope of each check. The project tracks these under
[L5–L8](../../requirements.md#ieee-1687-2014-parser-requirements).

The [rule matrix](../../../tests/cases/ieee1687/rules.csv) indexes 492 rules,
12 permissions and 5 recommendations from IEEE 1687-2014 Clauses 6–8.
Page numbers are printed pages. The `audit` and `audit_note` columns describe
the original implementation. The `disposition` column records the scope of
the checks, including the permissions in §§6.4.8(u) and 6.4.11(d).
Use `examples` to find
[source and expected results](../../../tests/cases/ieee1687/validation.json).
An empty examples field means there is no dedicated probe in this suite.
Each of the 91 historical gaps has a rejection and an acceptance example.
Some probes exercise more than one constraint. Run both modes through each
formatter and language server with `python3 tests/src/test_ieee1687.py --build build`.

| Clause | Historical gaps | Checks added or extended |
|---|---:|---|
| 6.3 | 11 | Keyword case, hierarchical spacing and depth, reference classes, parameter types, literal fit, inferred widths and inversion |
| 6.4 | 63 | Modules and namespaces, split ranges, all 26 port kinds, child connections with overrides, register sources, logic, muxes, one-hot groups, interfaces and chains |
| 6.5 | 6 | Alias eligibility and cycles, enum width, parameter uses and conflicting end states |
| 7.9 | 11 | Version declaration, local calls and formal counts, scan length, prior clocks, pending operations and merge boundaries, resource names |

Use `--strict-ieee` to check each complete document in isolation. The
validator resolves local declarations, including forward ICL declarations,
with checked integer arithmetic and interval bounds. It checks known child
ports, attributes and register values using [nested parameter overrides](../../tests/src/ieee1687-review.md#nested-icl-parameters).
It warns if the number of distinct bindings exhausts the work budget
or if [repeated register values containing X](../../tests/src/ieee1687-review.md#register-enums-and-reset-values)
exhaust the comparison budget.
For [external paths](../../tests/src/ieee1687-review.md#external-icl-selections)
it checks the local index expression and counts each selected bit.
The [width checks](../../tests/src/ieee1687-review.md#shared-widths-across-statements)
use the module, effective parameter binding and complete instance path.
For instance, an `InputPort p=d;` connection in `u` with scalar `d` requires
one bit. A two-bit alias of `u.p` then fails even if the child declaration
is missing. Selected connections instead constrain the span of `p`.
Different instances can use different widths. Cross-file navigation
leaves the diagnostic unchanged.
Only explicit vector declarations can be indexed. For a multi-bit register
driving `ScanInSource`, the bare name denotes the rightmost bit under
§6.4.8(u). For `r[3:0]` that bit is `r[0]`. For `r[0:3]` it is `r[3]`.
The narrower `ScanInSource`
production excludes ordinary data inputs even though §6.3.12 permits data
in concatenated output sources.

Strict mode recognizes extensions by their syntactic role. For example,
`PortGroup` remains legal as a name. Default mode retains includes as text,
vendor groups, mux attributes, parameterized clock factors and legacy
lowercase `of`. It also retains historical unsized lists in enum, mux and
alias end-state fragments. Both modes reject unsized inversion and multiple
unsized terms in ordinary signal concatenations. The block notes below
describe the compatibility baseline. Both modes accept and preserve repeated
`ToTMSPort` sources and `ScanInterface` or `Chain` defaults with a warning.
The [R01 probes](../../tests/src/ieee1687-review.md#repeated-icl-properties)
confirm that Tessent 2026.2 rejects repetitions even for identical values.

For §6.3.9, strict accepts escaped quotes and backslashes per the string
production on printed page 140. For §6.5.4(d), a sized parameter with a known
unsigned integer value is usable in an index. The ternary reference in
§6.4.10(j) has no corresponding grammar on printed page 123. Strict mode
rejects the Tessent spelling at `?`. The [PDL review](../../tests/src/pdl/pdl-block-review.md)
covers all 24 command forms and level-0 call analysis.
The [procedure namespace probes](../../tests/src/pdl/pdl-block-review.md#procedure-call-namespaces)
distinguish the ICL module binding from the procedure namespace used
by a call. The PDL parser can check local definitions without loading ICL.
Confirming the module exists under §7.9.4(a) still requires the design.

The [B01–B03, B06, B09 and B10 cases](../../tests/src/ieee1687-review.md#parameter-overrides-and-procedure-arguments)
cover strict logic and enum checks. The validator applies inherited overrides
to signal bounds, indices, numeric operands and enum members. It checks each
selected port function in a split source. A sized enum member fixes the
table width. For an entirely unsized table, testing the narrowest known
user suffices to detect any loss of set bits. Strict bitwise expressions
group from the right under §6.4.10. This lets a later operand supply the
missing width inside a reduction. Parentheses still delimit the expression.
Strict mode also infers the width of a bitwise chain from either side or
from its result. The compatibility parser keeps the grouping used for
pattern generation. Both formatters keep adjacent reduction tokens separate.

The [alias source checks](../../tests/src/ieee1687-review.md#alias-sources)
follow selected intervals through concatenations, reversals and instance
overrides. A scan tap must reach the rightmost bit of a scan register.
When the same slice also supplies write data, the register may contribute
any of its bits. Each write must still select one register or data inputs.
An alias cannot replace a required reset, TMS or TRST data mux, turn a
local output into a data source or expose an addressed data input to
unrelated logic. [Tessent probes](../../tests/src/ieee1687-review.md#tessent-alias-probes)
cover hierarchical uses and output references.

The parser cannot establish full IEEE compliance. Scan-path reachability
(§6.4.5(i)), transitive selection fanout (§6.4.8(p)), complete elaboration,
external bindings and hardware behavior require additional context. Generic
AccessLink content stays opaque. Strict [integer expressions](../../tests/src/ieee1687-review.md#integers-after-sizing-and-arithmetic)
use checked signed 128-bit arithmetic. A final index or literal width must fit in
a signed 64-bit integer. The validator compares resolved resets, defaults, alias
end states and direct addresses beyond 64 bits. It follows alias slices in
either direction and checks overlapping assignments per instance path.
See [wide values and indices](../../tests/src/ieee1687-review.md#wide-values-and-indices).
Tcl execution, live state and retargeting are outside this check.
Vendor regression uses stored inputs and offline goldens.

### Measurement on Linux x86-64 under WSL2

GNU C++17 with `-O2`, three CLI runs per input, median wall time in ms and
maximum RSS in KiB. The baseline was `edfdda7`. Use
`tests/src/icl/benchmark_icl.py --binary build/icl-format`,
`tests/src/icl/benchmark_icl_lsp.py --binary build/icl-lsp` and
`tests/src/pdl/benchmark_pdl.py` with Python 3.

| Compatibility input | Bytes | Baseline ms / KiB | Updated ms / KiB |
|---|---:|---:|---:|
| Merged Tessent ICL | 141671 | 9.4 / 7484 | 10.5 / 7604 |
| Merged ICL × 16 | 2266736 | 129.5 / 54368 | 132.3 / 54516 |
| Generated PDL | 100065 | 16.7 / 14532 | 15.3 / 14628 |
| Generated PDL | 1000051 | 122.4 / 84064 | 120.3 / 84140 |

For the largest ICL buffer, LSP open/format/symbol requests measured
119/17/59 ms before and 120/19/70 ms after. Measurements varied under
concurrent builds. The initial loaded run took 168 ms for the largest ICL
format and 144 ms for the largest PDL format. Treat these figures as observations.

Using the same formatters with `--strict-ieee` on stdin, a chain of 3,000
instance connections (213814 bytes) took 52 ms and 25632 KiB. A chain of
16,000 scalar aliases from bit zero of a 100000000001-bit input (345821 bytes)
took 79 ms and 36000 KiB. A level-0 chain of 5,000 procedures each calling
its predecessor twice (221750 bytes) took 40 ms and 27464 KiB. These exercise
sparse widths and shared calls without expanding the declared bus or call tree.

### Shared alias sources

The `shared_aliases(10000, 5000)` input from the
[hierarchy regression](../../../tests/src/icl/test_icl_nested_bindings.py)
uses a 10,000-step alias chain for a scan tap and 5,000 writers. On Linux
x86-64 under WSL2, GCC 16.2.1 with `-O2`, seven alternating runs measured
the following median wall time and peak RSS. Other regressions were running
on the same machine. Use `/usr/bin/time -f '%e %M' build/icl-format` with
input on stdin and output redirected to `/dev/null`. Add `--strict-ieee`
for the shared aliases. Wall times include process startup.

| Input | Bytes | 0a78a61 ms / KiB | 3eb4e54 ms / KiB |
|---|---:|---:|---:|
| Merged Tessent ICL | 141671 | 15.8 / 7748 | 15.1 / 7692 |
| Merged Tessent ICL × 16 | 2266736 | 181.5 / 56852 | 181.2 / 56760 |
| Advanced_FlexScan.icl | 689451 | 113.4 / 35464 | 120.0 / 35408 |
| Shared aliases in strict mode | 496820 | 140.8 / 40576 | 160.0 / 41472 |

The strict check now follows the selected intervals and compares their
origins across writers. Traversal reuses a checked interval for later
writers in the same parameter binding. It does not allocate a table
indexed by the declared bus width.

### Alias end-state checks

For D10, each of 600 parent modules declared an output, an instance
`u` of the next module and `Alias a = u.a { iApplyEndState 1; }`.
The leaf declared an output `r` and `Alias a = r;`. The 52,026-byte input
ran through `/usr/bin/time -f '%e %M' build/icl-format --strict-ieee`
on stdin, with stdout redirected to `/dev/null`. On Linux x86-64 with
GCC 16.2.1 and `-O2`, the first implementation used 117,732 KiB and 0.13 s.
After sharing path prefixes and checking constrained intermediate aliases,
two runs used 10,088 and 10,092 KiB and took 0.01 s each. A separate
345,927-byte local chain with 16,001 aliases and one end state took
0.08–0.09 s and at most 39,588 KiB over six runs.

### Wide value checks

The W01 and W03 follow-up tests exercise sharing in the strict validator.
The figures below are maximum RSS from three runs per input on Linux
x86-64, GCC 16.2.1, C++17, `-O2`, measured with
`/usr/bin/time -f '%e %M' build/icl-format --strict-ieee < input.icl >/dev/null`.
The comparison starts at `bc657f2`, the first implementation of W01–W06.
The timer reported 0.00 s for each corrected example.

| Input | Bytes | Initial RSS (KiB) | After sharing (KiB) |
|---|---:|---:|---:|
| Equivalent 33,554,432-bit register values | 1,306 | 69,128 | 5,128 |
| 17 levels of repeated instance aliases | 2,315 | 95,096 | 5,004 |

To scale `W01-period`, start with `P0` and `Q0` both equal to `2'b10`.
Double the preceding P value 24 times and triple the preceding Q value
15 times by concatenation. Compare `$P24` to the concatenation of Q values
with indices 0, 2, 6, 8, 10, 10, 11, 12, 13 and 15 in that order.
For the hierarchy case use `W03-repeated` without the forwarded parameter.
Each parent declares two instances of the previous module and concatenates
their aliases. Only the last alias has an end state of zero. With the
forwarded parameter retained, 45 levels took at most 5,596 KiB over three
runs. Adding the 65-bit concatenated local parameter in
`W03-shared-binding` at each of the 46 modules took at most 5,724 KiB.
These measurements cover repeated assignments. Distinct assignments
or distinct bindings may require separate validation.

## Enum — syntax and local checks verified

Evidence: §6.5.3, printed 137–138 / PDF 151–152; dependencies §§6.3.7–8,
6.3.10.2, 6.3.12. Tessent Shell Reference v2023.4,
`tshell_ref/topics/Command_Enum_id3fd7e051.html`.

- Replaced the generic attribute body with nonempty `enum_item` productions.
- Enum symbols accept keywords, including Instance and AccessLink.
- Numeric values accept the specified concatenation, inversion and recursive
  unsigned integer arithmetic; strings, signal identifiers and boolean operators
  are rejected. Inter-token and standalone comments survive formatting.
- The lexer distinguishes decimal integers, based literals and time values;
  validates base-specific digits; removes unsupported signed/octal/z/? spellings;
  permits decimal separators, parameter widths and whitespace after a base.
- Detects duplicate member names, duplicate enum names within a module, and
  unequal statically known member widths, including sized concatenations.
  Strict mode also resolves known local parameter widths and compares explicit
  member widths with the declaring object's width. Unsized values and widths
  that change during elaboration still need the consuming context.
- `tests/cases/conformance.json` records provenance and acceptance independently
  of the directory name. The runner checks acceptance, content and idempotence.
- Moved the fabricated nested-enum positive to the rejection corpus (§6.5.3);
  replaced the signed Verilog literal in the old positive block review. No merged
  Tessent fixture was modified. Tessent's Enum example contains overflowing
  constants; the derived test explicitly records corrections to those values.

## DataOutPort — syntax and local cardinality verified

IEEE §6.4.6.7 printed 88/PDF 102; Tessent Shell Reference v2023.4
`Command_Dataoutport_ide13afa16.html`. Honza `dataOutPort_def` and four item
alternatives agree with the normative grammar. Empty braces are accepted as
IEEE specifies even though Tessent prose recommends the semicolon form.

Added dedicated port productions, unsigned expression ranges, qualified signal
references, optional inversion, numeric sources, typed attribute concatenation,
and unique Source/Enable/RefEnum checks. Keywords work as names and references.
Dependencies reuse the same numeric and comment productions as Enum. String
scanning now supports literal/escaped newlines (§6.3.9), and nested block
comments are rejected (§6.3.7).

## DataInPort and ScanInPort

DataInPort (§6.4.6.6) accepts Attribute, RefEnum and DefaultLoadValue.
RefEnum is a singleton. ScanInPort (§6.4.6.1) accepts Attribute in its body.
The classified corpus checks the detailed IEEE and Tessent forms.

## Remaining port blocks — syntax and local properties

Reviewed each port independently against IEEE 1687-2014 §6.4.6.1–26,
printed 82–110 (PDF 96–124), using positive and negative test cases.
Every port uses the same header, range, comment, attribute and signal grammar.
The shared driver enforces the permitted properties and stated singleton rules.
Empty bodies are rejected for ToSelectPort, ToResetPort, ToClockPort and
ToTRSTPort; comments alone do not satisfy their required item.

ToClockPort additionally rejects mutually exclusive properties and frequency
factors without Source. Period accepts a decimal integer with any of the seven
IEEE units, joined or separated, including inter-token comments. ActivePolarity
requires the exact literal 0 or 1. Both merged Tessent fixtures are unchanged.

Evidence-backed compatibility rules:

- ScanOutPort LaunchEdge Falling: Zadegan et al., “Reusing and Retargeting
  On-Chip Instrument Access Procedures in IEEE P1687”, Listings 3 and 8,
  PDF pages 5 and 9, https://www.ida.liu.se/labs/eslab/publications/pap/db/farza_DTM12.pdf.
  No other LaunchEdge value or port placement is inferred from this evidence.
- ToTCKPort Source: Tessent Shell Reference v2023.4,
  `tshell_ref/topics/Command_Totckport_idec26fb0a.html`, explicitly labeled a
  property absent from IEEE 1687-2014. Source remains a singleton.
- Parameterized FreqMultiplier/FreqDivider: Tessent v2023.4
  `Command_Toclockport_ide389c67c.html`, clockGen example. Arbitrary expressions
  and parameterized Period are not admitted without supporting evidence.
- The one-source limit on ToTMSPort is a Tessent v2023.4 restriction
  (`Command_Totmsport_id112d7e41.html`). IEEE Table 4 marks only Attribute
  as repeatable. Both modes follow the detailed grammar and rules on
  p. 100, which omit a singleton limit. ResetPort ActivePolarity and
  ClockPort DifferentialInvOf remain repeatable for the same reason.

Honza `icl.g4` at 333f8bc7a54964138ac14a34fde9e942c496436d defines all
26 port keywords; all are matched here. Its ToCaptureEnPort and ToUpdateEnPort
Source alternatives use a single signal whereas normative §§6.4.6.9–10 allow
concatenation. Classified standard fixtures preserve that broader legal syntax.
Its other port-body alternatives match the normative shapes reviewed here;
its grammar alone does not enforce the local cardinality/exclusivity rules.

Removed the unsupported ToDoPort keyword and the last generic port-body fallback.
ToDoPort remains usable as an ordinary identifier. No matching port declaration
was found in IEEE, Honza or the local Tessent Shell Reference topics. Old
fabricated positives with illegal empty bodies, property combinations, repeated
Period or unprefixed range parameters were corrected, with negative counterparts
in the classified corpus. No hardware elaboration, signal type/width resolution,
retargeting or full semantic DRC is claimed by these checks.

Per-block classified fixtures (each positive also checks content and idempotence):

## ScanRegister and DataRegister

IEEE §6.4.8 (printed 113–116/PDF 127–130) and §6.4.9 (printed
117–122/PDF 131–136), compared with Honza's corresponding productions and
Tessent v2023.4 `Command_Scanregister_idc6d7ce0a.html` /
`Command_Dataregister_iddd11b495.html`.

ScanRegister shares the strict declaration/range/signal/attribute machinery with
ports, adding its own permitted properties and singleton counts. ScanInSource
is one signal; CaptureSource is a concatenation; ResetValue and DefaultLoadValue
are numeric concatenations or one enum symbol. Arbitrary members and nested
blocks are rejected. Compatibility mode accepts the semicolon and empty-body
forms. Strict validation requires `ScanInSource` under §6.4.8(b), resolves
local sources and enum members, and compares known reset and default bits.
A register bit driving a scan mux selector or an interface select directly
requires a known reset. See [D04–D06](../../tests/src/ieee1687-review.md#icl-findings).

DataRegister has a distinct body entry point, also used for nested declarations.
Its common properties reuse the same grammar and validation as ScanRegister.
Selectable/addressable/read-callback/write-callback properties are mutually
exclusive; non-Attribute properties are singletons. Empty braces are rejected.
The shared AST construction checks rule e: explicit addressable declarations
belong inside OneHotDataGroup, and other explicit access types belong outside.
Declarations without an access type remain syntactically incomplete rather than
being assigned an invented type.

Callback syntax is IEEE ICL: namespace, then a separate procedure name, then
zero or more numeric/string/parameter/<D>/<R> arguments. Namespace qualification
has the exact depth and parameter positions specified in §6.4.9; it is not an
unbounded `::` sequence. Tessent v2023.4 explicitly says callback functionality
is unsupported, so no vendor shorthand was inferred. The lexer remains ICL-only.
The normative WriteEnSource production permits an extra inversion before a
data_signal, including two consecutive `~` operators; this is tested explicitly.

Source examples include both Tessent ScanRegister examples (with the sensor's
stray semicolon before a ScanOutPort body removed), its DataRegister example,
and completed IEEE selectable/addressable/callback examples. The IEEE callback
example's unquoted string parameter M3 is quoted per §6.5.4, and its missing
instance is supplied. Former synthetic positives with missing callback names,
mixed access types, Selectable/Addressable blocks, unsupported members, nested
indices or string ResetValue are now corrected or classified as negatives.

## LogicSignal and multiplexers

Reviewed IEEE §6.4.10–13, printed 122–127/PDF 136–141, and Tessent Shell
Reference v2023.4 LogicSignal/ScanMux/DataMux/ClockMux topics. Honza's four
corresponding productions omit Tessent conditional expressions and mux
Attributes.

LogicSignal now has one expression, layered Boolean/bitwise/reduction/comparison/
concatenation/unary/unsigned arithmetic productions, recursive parentheses,
keyword references and comments. Comparisons require a numeric concatenation or
scalar enum symbol on the right. Unknown digits are allowed only in that right
operand. Strings, arbitrary properties, signal arithmetic and unsupported
operators are rejected. Compatibility mode accepts the
[Tessent 2026.2 conditional](../../tests/src/ieee1687-review.md#conditional-expressions)
with a warning at the first `?`. It checks explicit multibit operands,
including slices with unequal literal endpoints, and rejects pairs of
unsized alternatives, including bitwise chains with no sized operand.
Inverting such a chain with `~` leaves its width unresolved, while logical
negation with `!` produces one bit.
Whole signal and parameter-dependent widths need elaboration.
The formatter preserves token order and explicit parentheses.
Strict mode checks known operand widths and local enum references. It also
tracks equal operand widths through bitwise expressions. If `u.x` must be
as wide as `u.y,d` and `d` is scalar, `u.x,u.y` must occupy an odd number
of bits. A reduction produces a single bit without forcing its operand
to be scalar. More general combinations can still require elaboration.

The muxes share a numeric
selection-list grammar (`|` between concatenations) and signal concatenation
syntax. At least one actual selection is required. Attributes are explicitly a
Tessent extension; their order and the selection priority order are preserved.
The old arbitrary assignments, bare-source and empty-table alternatives were
removed. The documented pre-standard ScanMux form with a scalar identifier
selector remains; omitted SelectedBy is rejected for DataMux and ClockMux.
The pre-standard compatibility form is from LiU P1687 Listings 3 and 8.
Strict mode permits a `ToIRSelectPort` selector on a two-input ScanMux.
A DataMux using a control input must drive the matching control at its
known direct destinations. See [D03 and D09](../../tests/src/ieee1687-review.md#icl-findings).
The [direct source cases](../../tests/src/ieee1687-review.md#direct-sources-and-pdl-syntax)
check each mux at the boundaries of its input and output slices for each
parameter binding. A reset on one bit cannot satisfy a reset output on
another. For capture or update suppression the other arm must be zero on
the corresponding bits. Direct TMS, TRST, TCK and enable references use
plain signals. Reset, clock and ordinary data references can be inverted.

For known children, the validator follows address and enable connections
through local aliases to the selected scan register bits. It rejects
intervening inversions and unrelated data drivers. It checks literal and
parameter terms on shift outputs even beside an unresolved external
reference. It also checks direct write-source grouping and unrelated uses
of addressed data inputs. The [remaining ICL checks](../../tests/src/ieee1687-remaining.md#icl)
include implicit buses, indirect fanout and external connections.

Completed standard examples and normalized Tessent chip2 examples are classified
by source. The two genuine merged files retain their original checksums.
The constructed `tessent_style.icl` was incorrectly pinned as a vendor positive:
its original bytes and checksum now remain in the rejection corpus because it
contains `LogicSignal { Source TCK; }`. A corrected derived positive is classified
under ours. Old invented bare ClockMux inputs likewise have negative counterparts.

## OneHot groups and ScanInterface/Chain

IEEE §6.4.14–16, printed 127–133/PDF 141–147, compared individually with
Honza's matching productions and Tessent v2023.4 OneHotScanGroup,
OneHotDataGroup, ScanInterface and Chain topics.

OneHotScanGroup accepts a nonempty Port list. OneHotDataGroup accepts Port,
Instance and DataRegister items, sharing the same signal syntax without admitting
AccessLink or unrelated nested blocks. Register placement checks remain shared.
The Tessent OneHotDataGroup example documents concatenated DataRegister
AddressValue, extending the IEEE number-only form; the verifier exercises this extension in multi-level and isolated examples.

Strict mode compares the resolved scan port list width with the exact group
width. A data port list, addressed register or logical child output must fit
within its group. Nested overrides can change either side of the comparison.
For external ports the validator uses the span of explicit selections
and the number of whole references to reject impossible widths.
It follows the selected bits of split or concatenated outputs through
child instances. A local enable, an addressed data instance or an upstream
scan group can supply the required control. Unknown drivers, scan muxes
and parent wiring can still require elaboration. See the
[one-hot group tests and Tessent ordering probes](../../tests/src/ieee1687-review.md#one-hot-group-forwarding).

ScanInterface and Chain have distinct, nonempty bodies. Their Port statement
requires a local scalar/vector name, without hierarchical paths, inversion or
concatenation. Attribute and numeric DefaultLoadValue properties are shared;
Chain cannot nest. Duplicate chain names are rejected within one interface,
while separate interfaces may reuse names. Both modes warn on repeated
`DefaultLoadValue` within one body. Separate defaults in different chains
do not trigger this warning. When
chains are declared, both modes reject an outer default (§6.4.16(l)).
Strict mode checks every [interface and chain default](../../tests/src/ieee1687-review.md#interface-and-chain-load-values)
for numeric operands and explicit widths after known parameter overrides.
An explicit [black-box client](../../tests/src/ieee1687-review.md#black-box-client-defaults)
needs a default on the interface or on each chain. The length of the reset
path remains a model check. Strict mode also checks declared interface
membership, control types and scan pairs. It considers every function in
a split reference, uses the control
direction to infer an implicit shift, and combines overlapping selection
ranges before checking register resets. Full selectability requires network analysis. Completed standard examples
and all six Tessent interface/chain examples are retained by source.

No OneHotScanInterface production was found in IEEE, Honza or Tessent. Its
unsupported declaration/keyword was removed; the word remains a valid identifier.
Old positives with nested/ranged Chain, generic Source, or DefaultLoadValue
outside a chain were corrected with negative counterparts. Original P2654 SIB
files use lowercase `port`, without a documented extension authorizing it; their
bytes remain in fail/p2654, with corrected derived positives under ours.
The PDL-separation test now exercises ICL iApplyEndState in its actual Alias
context rather than an illegal ScanInterface property, which has a negative test.

## Instance and AccessLink

IEEE §6.4.7 (printed 110–112/PDF 124–126) and §6.4.17 (printed
133–135/PDF 147–149), with Tessent v2023.4 Instance and AccessLink topics.
Each block was tested independently before implementation.

Instance now has dedicated input connection, parameter override, Attribute,
broadcast and AddressValue productions. Names can be keywords and comments may
separate tokens. A module reference has at most one namespace qualifier, including
the explicit global `::Module` form. The documented Origen lowercase `of` extension
is retained only for Instance. Tessent examples document concatenated addresses,
which are shared with DataRegister. The parent AST construction rejects explicit
addressed instances outside OneHotDataGroup. Strict mode checks for missing
addresses inside groups, duplicate direct register addresses, local address
and data bus capacity, overlapping input ranges, required connections,
override types and cycles in the locally resolved hierarchy. Modules in other
files and full instance elaboration remain outside this check.

Default mode accepts the comma lists used in the generic and Inst4 examples.
Strict mode follows the single-name production. Repeat the statement to
name multiple interfaces. On known children the validator checks coverage
of the selected input ranges and requires a source on a directly connected
broadcast `ToSelectPort`. In a concatenation an unresolved width can leave
interior positions ambiguous. A known prefix and suffix still have fixed
positions. Tessent documents broadcasting as unsupported.
Standard examples and both vendor Instance examples are completed; the second
vendor example's stray `7` in a WriteEnPort declaration is removed explicitly.
Old invented OutputPort entries, generic properties and deep namespace chains
are corrected or retained as negative fixtures.

AccessLink has separate standard 1149.1 and Generic entry points. The standard
form requires one leading BSDLEntity, one or more named instructions, and nonempty
ScanInterface/ActiveSignals lists. Interface references allow an instance with an
optional single interface component. Strict mode checks known children
for one selected scan pair. A bare instance selects its sole interface.
Without an interface declaration, the child needs a single scan pair.
Only [the selected input ranges](../../tests/src/ieee1687-review.md#accesslink-scan-inputs)
acquire an implicit connection from the link.
Each standard link declares its own scalar or indexed active signals.
Strict mode resolves [qualified outputs](../../tests/src/ieee1687-review.md#accesslink-active-signals)
such as `tap.mode` as data sources and checks their ranges. An instruction
can assert a subset of an output shared with another instruction.
Duplicate instruction names and access-link names are rejected at their proper
scopes. The grammar permits ActiveSignals-only instructions; the vendor's stronger
ScanInterface requirement is not imposed on IEEE inputs.

Generic controller contents have implementation-defined semantics. A separate
Flex start condition collects balanced nested braces, strings and comments in
linear time and preserves the payload byte-for-byte in the shared AST. The
formatter changes the outer ICL layout only. This is opaque ICL content, not a
second PDL parser or shared PDL token set. Unexpected EOF, unterminated quotes/
comments and nested block comments fail, and the scanner resets before the next
file. A golden fixture checks payload whitespace exactly; the whitespace suite
checks Generic variants for content preservation and idempotence rather than
requiring their intentionally preserved payload whitespace to become identical.
Standard 1149.1 input continues to receive normal nested formatting.

Honza's Generic AccessLink rule does not consume its body (its raw block is an
unused lexer fragment). The normative clause explicitly defines that body, so the
old upstream free-text rejection fixture is now a positive. The generic type
`STD_1149_1` remains an ordinary implementation-defined identifier; legacy payloads
such as BSDL_Entity/ScanPath are preserved there, but are rejected when incorrectly
attached to the standard `STD_1149_1_2001`/`2013` types.

## Alias, Parameter, Attribute and module structure

Sources: IEEE1687-2014 §§6.5.2,6.5.4–5 (printed136–140/PDF150–154),
§§6.4.2–5 (printed73–78/PDF87–92), and lexical dependencies6.3.4–8.
Tessent Shell Reference v2023.4 topics Command_Alias_id2ff00152.html,
Command_Parameter_id6095dafa.html, Command_Localparameter_idc06e0fee.html,
Command_Attribute_id811c3f4b.html, Command_Module_idf9751e45.html,
Command_Namespace_id86c09529.html and Command_Usenamespace_id12b11dc1.html.
Honza ICL grammar was compared for each corresponding production. Tessent explicitly
does not implement NameSpace/UseNameSpace; IEEE governs those forms.

Alias now has dedicated signal-reference concatenation and property rules. Numeric,
string, parameter and arbitrary-expression sources are rejected; one inversion per
signal is supported. RefEnum is a singleton. AccessTogether and iApplyEndState are
repeatable according to the normative grammar. End-state checks reject unknown
bits retained after [sizing](parameter-width-validation.md). The default parser
accepts empty braces for compatibility with observed merged ICL. Both real user merged
files retain their original hashes. The Alias vendor example's overflowing 4'haa
was corrected to 4'ha in the derived fixture and recorded in its provenance.

Parameter/LocalParameter share typed concatenation rules with Attribute. Named AST
metadata survives comments between keyword/name/value tokens. Direct-child parameter
names are unique across Parameter and LocalParameter, and Attribute names are unique
within each containing element. Repeated distinct attributes remain legal; five old
same-name repeatability cases were corrected with their original text kept as negatives.
Local default parameter types and cycles use a linear O(V+E) dependency traversal,
including forward references and parameter-sized literals. Unsized numeric concatenation
and statically resolved mixed string/number concatenation are rejected. Instance overrides
resolve references in their enclosing scope, so `Parameter Size = $Size` is not
erroneously treated as a self-cycle. Missing modules, instance elaboration, resolved
widths and full hardware consistency are not asserted by these local checks.

NameSpace is file-level only; UseNameSpace is legal at file/module scope. Both support
keyword identifiers, comments and an omitted name for root scope. Module names likewise
support keywords/comments. Module-level AllowBroadcastOnScanInterface was removed;
it belongs in Instance. Compatibility mode accepts empty documents and empty
module bodies for editing and for §6.4.4 examples. Strict mode requires a
complete input and a nonempty module body. Redefinition is allowed by
§6.4.5(a). The formatter preserves source order and both definitions.

The arbitrary fallback bodies and generic expressions for Reg, Field and Connection
were removed, along with their special tokens. No corresponding declaration exists in
IEEE's exhaustive module-item list, Honza, or Tessent's complete Module statement list.
The alleged tutorial Connection example lacks a retrievable citation and now remains
byte-preserved as a negative under fail/published. Other invalid synthetic positives
were preserved under fail/ours or the classified corpus. PortGroup is retained as a
LiU P1687 Listing8 compatibility form, not as Tessent or IEEE2014 syntax. Its comma
list now rejects leading/doubled/trailing/missing commas and comment-only lists.

A compatibility regression covers whitespace and comments between the size
and base. Strict validation checks adjacency under §6.3.8(a) for resolved
literals. Flex collects the combined literal with maximal
munch, avoiding a Bison ambiguity with adjacent numeric callback arguments. Numeric
metadata skips only its token's trivia, while formatting keeps the original spelling
and comments. Zero widths, nested comments and two independent sizes still fail.
The normative no-whitespace rule between quote and base remains enforced.

## Lexical rules and compatibility

IEEE 1687-2014 §§6.3.5–10 governs whitespace, literal forms and identifiers.
Strict line comments require LF or CRLF. The default accepts EOF as well.
The scanner rejects truncation of nonzero bits in explicitly sized literals
and validates bounded local parameter defaults before formatting. See
[literal parameter-width validation](parameter-width-validation.md) for
forward aliases and elaboration limits. Strings preserve IEEE-permitted
escapes. Hierarchical dots require adjacent identifiers. Paths deeper than
one instance are permitted in Alias under §6.3.10.5.

## Shared semantic documents and LSP

`ParsedDocument` owns the driver, AST and scanner tokens with exact byte spans.
Formatting uses `FormatParsedDocument` in both frontends. Semantic lookup uses
module scopes, namespace directives and instance targets. Unresolved or
ambiguous targets produce no speculative links. Enum lookups follow RefEnum,
including CaptureSource's precedence over same-named signals with fallback to
signal resolution. Indexed, concatenated and hierarchical operands retain
their signal interpretation. PortGroup member references include commented
names.

The LSP retains completed statements before an incomplete edit and converts
byte offsets to UTF-16 at the protocol boundary. Workspace files are indexed
with open text taking precedence. Completion interprets keyword names in
context, including an Instance type or a namespace named Of and a signal named
Of in a Source concatenation. Implementation navigation returns ICL Module
bodies. The [developer guide](../development.md) describes architecture and
editor setup.
