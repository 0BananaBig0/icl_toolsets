# Project requirements

**icl_toolsets** targets IEEE 1687-2014. Its experimental pattern generator
reads the IJTAG network description in ICL and the requested operations in
PDL. It generates **replayable PDL that releases local resets before the
operations that depend on them**. For supported accesses, the generator
inserts the necessary reset-control writes and applies automatically.

| Tool | Input | Required result |
| --- | --- | --- |
| `icl-pattern-generation` | Ordered ICL and PDL files | Retargeted level-0 PDL with the required reset releases and scan-path setup |
| `icl-format`, `pdl-format` | Source in the corresponding language | Deterministic formatting or a check result, without execution |
| `icl-lsp`, `pdl-lsp` | Documents and workspace files in the corresponding language | Diagnostics, formatting and navigation, without execution |

The application uses ICL for structure and PDL for operations. Reading,
elaborating or simulating HDL designs is outside the product scope.
There is no planned support for Verilog, SystemVerilog, VHDL or
implementation netlists. The existing [BSDL binding](#g6-native-tap-operation-from-icl)
applies only when a standard AccessLink explicitly names a BSDL entity.

Model the access network through each instrument interface. Include
anything described in ICL that affects selection, reset, capture, shift
or update, even inside an instrument module. The generator is responsible
only for signals represented in the ICL/PDL access model. Do not infer,
drive or verify signals outside that model. If a modeled access depends
on a control whose required value cannot be established, report the
blocked access or unresolved prerequisite. Exclude the internal algorithms
of LBIST, MBIST, EDT, OCC and other instruments.

This document defines acceptance targets. For current support, see the
[generator coverage](src/pattern/pattern-model-coverage.md),
[generator verification](src/pattern/pattern-generation.md#current-verification),
[remaining work](src/pattern/remaining-work.md) and
[language-tool verification](tests/src/icl/icl-verification.md).

[Compatibility](#repository-compatibility-policy) ·
[Generation](#pattern-generator) · [Reset release](#local-reset-tdr-release) ·
[Acceptance](#software-acceptance-and-hardware-verification) ·
[Editor tools](#product-behavior) · [Language rules](#language-conformance-and-references) ·
[Architecture](#shared-architecture-and-code-quality) ·
[Tests](#tests-provenance-and-coverage) · [Delivery](#build-delivery-and-documentation) ·
[Evidence](#acceptance-evidence-map)

## Repository compatibility policy

This repository does not maintain backward compatibility with its own
earlier releases. This policy applies to all tools, libraries, scripts
and editor plugins. Do not add or retain aliases, wrappers, fallback
readers or configuration modes solely to support an older release.

Preserve required functions and their roles. When a replacement fulfills
all responsibilities of an existing function or code block, migrate its
callers and remove the superseded implementation. For example, if both
blocks perform tasks A and B, one verified implementation is sufficient.
If the replacement covers only B, retain or relocate A. Verify each
responsibility under [A2](#a2-maintenance-and-regression-protection).

When a CLI, API, setting or generated format changes, update in-tree callers,
tests and documentation together. Document any required configuration
changes or artifact regeneration. Preserve current functionality, replay
and verification evidence.

Use only IEEE 1687-2014 and Tessent as external authorities under
[L3](#l3-reference-authority), in that order. The default
compatibility mode covers external language dialects and editing
fragments. Keep strict IEEE validation and supported editor protocols.

## Pattern generator

### G1. Ordered inputs and entry points

1. Load ICL files in order. Identify each module by namespace and module
   name. A later definition replaces the earlier definition of that module.
2. Use the explicitly selected top or the unique root. Elaborate its
   hierarchy, parameters and connections with the shared ICL frontend.
3. Execute PDL files in order using the shared PDL frontend. Top-level
   calls define the entry sequence. Identify a procedure by ICL module,
   PDL namespace and procedure name. A replacement affects subsequent
   calls only. Pending operations retain their resolved target, caller
   context and clock across files and replacements. Report the source
   locations of replacements in both languages.

Keep the default compatibility profile and the existing `--strict-ieee`
checks. Apply the [reference policy](#language-conformance-and-references)
when an IEEE rule and a vendor example appear to disagree.

### G2. Model and outputs

Model each component by its observable ports, state, behavior and
connections. Treat primitives such as `ScanRegister` as atomic units.
The model needs no internal gate or flip-flop wiring.

| Output | Contents |
| --- | --- |
| Main pattern (`--output`) | Deterministic, fully scheduled PDL. Include required local-reset releases and scan-path setup even when the caller requests no other output. |
| Release commands (`--local_reset_commands`) | Additional PDL fragment with only distinct local reset release writes in first-use order and their apply boundaries. |
| Reset-only rewrite (`--only_release_local_reset`) | Additional source PDL with prerequisite reset writes and applies at caller sites. Preserve the original operations and procedure definitions. Do not insert extra writes solely to open a scan path. |
| Flat model (`--debug`) | Readable flat ICL retaining the identities needed to replay the original PDL. |
| Reset map (`--local_reset_structure`) | Optional [mapping of instances to reset controls](src/pattern/pattern-generation.md#local-reset-structure). An ICL-only request for this report produces no PDL. |
| [Local reset reassertion report](src/pattern/pattern-generation.md#local-reset-reassertion-report) | When user PDL reasserts a released local reset, write `<output-stem>.rpt` beside the main PDL. Identify the affected reset, module, instance, controlling value change, PDL file and line, procedure, command and apply site. |

### G3. State and scheduling

#### Local-reset TDR release

A test data register (TDR) can control the local reset of other registers.
Determine the release value from the ICL connections, active polarity and
modeled state. A register's name or `ResetValue` alone cannot identify
a reset controller.

Reuse each release until an effective PDL operation reasserts that reset.
An unchanged scan load, ordinary comparison or superseded queued write
does not count as a reassertion. Preserve explicit user writes. Only omit
redundant logical loads when replay preserves the full ordered scan loads,
comparisons and generated PDL.

1. Trace each target's reset sources. If a reset-control TDR has its own
   reset, follow that dependency upstream. Identify which controls need a write.
2. Make the controlling TDR or writable pin accessible. Use `iWrite` and
   `iApply` to release upstream resets before programming their dependent
   controls. Group compatible independent releases when safe.
3. Establish the required scan path and perform the requested access
   once the target is released and selected. Re-evaluate the route after
   each update. Preserve unrelated state, pending comparisons, reservations
   and user ordering throughout.
4. For the optional [reset-only rewrite](src/pattern/pattern-generation.md#local-reset-output),
   combine source files in input order. Insert releases before the
   affected caller group without flushing pending operations early.
   Include writable pin controls and restrict pin writes to the required
   bits. Reuse an explicit release inside a call when it precedes the
   dependent access. Reject a rewrite with no safe caller boundary.
   Preserve procedure definitions byte for byte. Replay the rewrite to
   check the original operation sequence before publishing it.
5. For the optional [release commands](src/pattern/pattern-generation.md#local-reset-commands),
   include automatic and explicit releases observed at logical applies.
   Keep the first occurrence of each canonical target or slice and value.
   Preserve dependencies and omit empty applies. A later reassertion
   still requires a fresh release in the main program and caller rewrite.

**Example.** In the [nested reset fixture](../tests/cases/ours/pattern_generation/local_reset/README.md),
`root` releases `branch.release`, which releases both leaf registers.
The reset-only output inserts these operations before `iCall configure 10`.

```tcl
iWrite root 0b1
iApply
iWrite branch.release 0b1
iApply
```

The main pattern also programs `gate` to reach the leaves. The reset-only
rewrite leaves route setup to the retargeter. The two release values
above are specific to this fixture.

#### Scan state and observations

Keep capture, shift and update distinct. The target must be selected
at its update. A segment insertion bit (SIB) may close on that same edge.
Preserve the preceding capture comparison and use the resulting route
for subsequent scans.

Preserve prior fill, actual observation history, reservations, reset effects
and ordered applies. Check aliases, parallel access and raw scans against
the visible model. Treat unavailable or opaque observed data as unknown.
Modeled readback describes model state. Live readback would require a
hardware adapter and is outside the generation workflow.

For literal replay of exported TAP patterns, `--physical_pdl` preserves
the supplied scan loads, including loads discarded by reset. It requires
one capture, shift and update sequence per nonempty `iApply` and cannot
be combined with `--only_release_local_reset` or `--local_reset_commands`.
Automatic release applies to retargeting
logical requests. For a physical register apply on a multi-TAP model,
identify one owner from the bindings and verify that its peers can stay
idle. Preserve instruction capture, data loads and reservations for
standard BSDL bindings and supported Tessent controllers. Reject mixed
owners or ambiguous isolation before publication.

#### Selection, clock events and observations

For strict independent selection, account for shared data sources when
a reset and every enabled vector load preserve equality or inversion.
Use only proved relations. Leave unknown reset bits and unexamined
relationships free. Keep independent inputs and differing reset values
as reachability controls.

A fixed serial path may pass through a mux with a known literal selector
or a complete set of identical returns. Preserve source polarity, shared
shift storage, per-lane capture and once-only updates. A missing code or
an ambiguous return cannot establish a fixed route.

For elapsed waits, preserve the last applied observation until another
read updates it. Check reservations at intermediate events, including
changes that reverse before the wait ends. When selected updates clock
data storage, include those effects in coincident edge checks and later
fill values. Apply these rules to expanded logical callbacks. Only
actual endpoint observations can provide modeled readback.
Reading a fixed primary output must retain unrequested history bits.
Avoid extra pin drives when the applied state already permits the read.

#### Pattern scheduling scalability

For many TDR or SIB requests in one `iApply`, group targets by reset
signal and polarity. Release prerequisites from roots to leaves.
Two unrelated signals can have the same dependency depth. Trace select
dependencies in the same way and configure compatible groups together.

Use dependency-guided heuristics or greedy batching for production-scale
networks. Avoid exhaustive enumeration. Prefer reusing open paths, sharing
prerequisites and reducing shifted bits and controller transitions.
Preserve user ordering and barriers. Validate candidates by concrete replay.
Use a graph when dependencies reconverge. Shared signals alone do not
establish simultaneous scan accessibility. Small exhaustive models remain
useful as independent test oracles. Report heuristic results and resource
limits accurately. Claim global minimality only with proof.

When scheduling exhausts the solver budget, follow [A3](#a3-performance).
For example, investigate greedy hitting sets for shared prerequisites
or local repair when a reservation changes. Check every proposed schedule
against the current state and all active constraints.

For a logical full write to hidden self-capturing storage followed by a
read of the same register, two independent TAP lanes sharing TCK may
use a greedy sequence of individually verified frames. This exception
covers two through six initially closed, active-high selectors and a
target of at most 256 bits. Joint search retains its 128-bit limit.
Allow at most one positive counted TCK wait
between the applies. Both idle edges must preserve state. Preview the
exact count and require unchanged state and fill. Execute the real wait
once in its original position. Verify each selector's routing effect, every
required instruction comparison and the final capture route by replay.
If any check fails, discard the entire trial before ordinary scheduling.
The sequence need not have globally minimal cost.

For other short parallel TAP schedules, prove candidate costs against the full
constraints after removing any candidate-specific assumptions. Keep the
same tie order, replay checks and fallback when a proof is inconclusive.
For a mixed instruction and data update, preserve the final simultaneous
group and every required peer capture. Before replacing symbolic shifts
with whole loads, establish that the lanes have independent serial inputs
and storage and that the enabled registers match the selected paths for
each phase. Check the preparatory scan and the final scan separately.

### G4. Failures and publication

Diagnose invalid inputs, unavailable routes, unsupported operations,
unresolved reset prerequisites and exhausted work limits. Include the
relevant source location and call context. Distinguish a search limit
from proof that a target is unreachable.
For a deferred operand error, identify the original operation and call
as well as the apply that exposed the error.

Reject output paths that alias an input or another output. Stage artifacts
until generation succeeds. If publication requires several renames and
only some succeed, identify exactly which artifacts were published.

### G5. Replay and verification

Use the same options and initial state for each replay. Require the
following byte-for-byte matches for supported workflows.

| Replay | Required match |
| --- | --- |
| Serialize the flat ICL model again | Original flat ICL |
| Execute the original PDL against the flat ICL | Original generated PDL |
| Execute the generated PDL against the original ICL | Original generated PDL |

Also check state, capture, ordering and rollback. Use independent replay
on small models. Maintain an inventory of IEEE ICL primitives, PDL commands
and observed Tessent defaults with supported, rejected and unresolved cases.
Compare exported PDL using the [Tessent round trips](#tessent-round-trips).
Use IEEE-derived cases and
independent models elsewhere. Measure representative scale before making
performance claims.

### G6. Native TAP operation from ICL

For controller-driven generation, model each controller as an IEEE 1149.1
test access port (TAP). Apply this assumption to every TAP on a board.
Continue to support standalone scan interfaces. Inferring a custom
controller's next-state logic is outside scope.

- **Binding.** When ICL describes the TAP data paths and controls, build
  the model directly from ICL. Bind the client interface and pins.
  A [standard AccessLink](src/pattern/pattern-retargeting-references.md#accesslink-and-external-bsdl-dependency)
  that names a `BSDLEntity` still requires its matching BSDL model.
- **Instructions.** Establish the instruction register width, capture and
  reset behavior. Map instruction encodings to data paths, including BYPASS.
  When ICL declares `IDCODE`, require reset to select its explicit opcode.
  Verify the route to a 32-bit identification register whose bit 0
  captures 1. Otherwise reset selects BYPASS.
- **Execution.** Use the standard TAP state transitions for reset,
  instruction scans and data scans. Execute `iReset`, `iScan -ir`, data
  scans and `iApply` against that model. Verify capture and replay.
- **Incomplete information.** Diagnose missing or ambiguous information
  before executing an affected operation. Never guess opcodes or identification
  data from pin names. Apply [L3](#language-conformance-and-references)
  to behavior that IEEE 1687-2014 leaves open.

## Software acceptance and hardware verification

Evaluate **IEEE 1687-2014 conformance** and **Tessent compatibility**
separately. These are the only external sources of evidence for software
acceptance. Neither check requires HDL files, simulation, tester waveforms
or a physical device. Keep local tests for correctness and replay.

- **IEEE 1687-2014.** Check each ICL or PDL rule at the stage that can
  decide it. Use [L3](#language-conformance-and-references) where the
  standard leaves a choice open.
- **Tessent compatibility.** For supported workflows, compare a valid
  case and a contrasting case with the same top, bindings and initial
  state. Record the release, options, inputs, stage reached, acceptance
  or rejection and diagnostic reason. Compare observable execution and
  replay where applicable. Document intentional profile differences.
  A crash, unavailable license or missing prerequisite leaves that vendor
  comparison unresolved.

### Tessent round trips

For generator acceptance, require a match in at least one direction.
Record each direction separately.

| Direction | Comparison |
| --- | --- |
| Local to Tessent | Re-export the locally generated pattern in Tessent. Compare the re-export with that pattern. |
| Tessent to local | Replay the exported Tessent PDL locally. Compare the local result with that export. |

Require identical ordered `iApply` groups. Independent writes within a
group may reorder. Values, overlapping effects, waits, resets and apply
boundaries remain significant. Two tools scheduling the original PDL
independently may choose different valid schedules.

Bind the comparison to the actual BSDL entities, clock period and
capture options. Record a changed model or nondefault setting as a
separate control. A match on that control leaves the original failure
or difference open. Keep explicit comparisons even when Tessent omits
inferred constant captures.

For a single TAP, preserve instruction scans and capture comparisons in
flat output. Accept exported instruction-register operations on replay.
Never fill unknown reset opcode bits in a way that selects an unrelated
instruction. Preserve the separate formatter PDL and testbench
qualification. See [certification and offline regression](tests/tessent-goldens.md).

### IJTAG network verification

Check what the supplied ICL and PDL establish. For example, the generator
can diagnose a reference to an undeclared port. If the ICL omits both a
physical pin and every reference to it, the files alone cannot establish
that the pin exists.

Record correspondence to a particular device separately when independent
evidence exists. Leave unverified design facts unresolved. They do not
block software acceptance. The [nine design-dependent rules](tests/tessent-oracle.md#nine-design-dependent-rules)
and [optional repository checks G7–G9](tests/ijtag-verification.md#optional-verification-criteria)
document this distinction. They are separate from the application and its
acceptance criteria.

## Product behavior

The following requirements cover the formatters and language servers.

### P1. Formatter

`icl-format` must format ICL as a language-aware formatter,
comparable in purpose to clang-format. Support files, standard input, standard
output, a separate output file, in-place updates, indentation options and a
non-mutating CI check. Preserve comments, strings and language meaning.
Formatting must be deterministic and idempotent. Report invalid input and I/O
errors clearly, with reliable exit statuses and without damaging input files.

### P2. Language server

`icl-lsp` must provide coc.nvim-compatible diagnostics,
formatting, completion, definition/declaration navigation, implementation
navigation, references, hover, document symbols and workspace symbols. Resolve
scoped and cross-file ICL names, including unopened workspace documents, and
update results when files or buffers change. Implementation navigation means
finding ICL module definitions. Do not imply HDL reconstruction or vendor
elaboration. Ambiguous names must not produce invented targets.

### P3. Protocol correctness

Respect LSP framing, UTF-16 positions, document
versions, request/notification semantics and error responses. Malformed input
must not corrupt subsequent messages or leave stale document results. Keep
diagnostics off protocol stdout. Bound resource use for hostile input.

### PDL delivery acceptance

The PDL formatter and language server share non-evaluating Tcl parsing, source
preserving formatting, local validation, diagnostics, completion and navigation.
Build both dynamic and fully static variants. Static analysis resolves scoped
names and leaves runtime-dependent Tcl behavior unresolved. See [PDL tools](src/pdl/pdl-tools.md)
for builds, verification and supported boundaries.

PDL review must follow clauses 7–8 block by block, with the preceding block's
checks confirmed before the next. The [block review](tests/src/pdl/pdl-block-review.md) records
normative references, source-attributed positive/negative cases, recursive Tcl
handling and the separate Honza PDL grammar comparison. Keep ICL examples and
keywords out of the PDL grammar. Both PDL executables must use the same AST,
analysis and formatter. Non-evaluating Tcl parsing does not waive authored-code
coverage or permit execution of imported procedures.

## Language conformance and references

The [parser review](tests/src/ieee1687-review.md) records the original
IEEE 1687-2014 differences and the regression checks for D01–D15, W01–W06, B01–B10,
G01–G12 and the [direct source and PDL cases](tests/src/ieee1687-review.md#direct-sources-and-pdl-syntax).
Use the [individual assessments](tests/src/ieee1687-rules.md)
to look up a provision by clause and letter. The requirements below are the
acceptance targets. The review records which ones still need work.

### L1. Complete ICL syntax

Support IEEE 1687-2014 ICL grammar, lexical rules,
keywords and the associated validity constraints implemented by the tools.
Review one complete syntax block before proceeding to the next. For example,
review Enum before DataOutPort. Continue through all port, register, mux, group,
instance, alias, parameter, namespace, AccessLink and expression constructs.
Include recursive/nested productions, optional forms, identifier boundaries,
numeric/string literals, comments, malformed forms and error paths. Record
clause references, supported forms and tests in the
[conformance review](src/icl/icl-conformance-review.md).

### L2. Separate languages

ICL and PDL have different grammars, lexical rules
and keyword sets. Never reuse a common token definition or mix their rules.
PDL uses Tcl parsing APIs and a separate PDL tree, command specification and
tests. It does not use ICL Flex/Bison tokens or grammar. Never evaluate source
during formatting or analysis. The two PDL tools share their entire language
pipeline. Transport/CLI infrastructure may be shared across languages.

### L3. Reference authority

**IEEE 1687-2014 > Tessent.** These are the only external authorities.

Apply this order to every implementation decision, including cases where
sources conflict or IEEE 1687-2014 leaves behavior unspecified. It covers ICL
and PDL parsing, formatting, language services, pattern generation and TAP
modeling.

Follow the normative IEEE productions, rules and permissions. Informative
examples help interpret them. A lower-priority source may supply an
extension or fill a gap, but cannot redefine a standard construct.
Distinguish a tool extension from a tool supporting only a subset of
IEEE syntax. A tool restriction alone must never cause either parser
mode to reject an IEEE construct. Record the tool version and stage
where the restriction was observed. Classify contradictory IEEE text
separately from both extensions and tool restrictions.
Preserve the supplied tool-produced, user-modified merged ICL as a
regression baseline. Record source and version when using online references
or mirrors.

When IEEE leaves a point open, consult the applicable Tessent IJTAG, ATPG,
user and command reference manuals. Where possible, run a minimal case
and a control in Tessent. If evidence is missing or inconclusive,
mark the Tessent comparison unresolved. Do not use another tool to
settle the question. Record the clause, manual topic, release, input, stage reached
and outcome. Distinguish an observed input from a successful tool run.
Import alone cannot establish evaluation or retargeting behavior.

If the evidence still leaves a choice, document the interpretation and
its limits. Emit a warning when the affected parser, formatter, language
server or generator uses it. Test the chosen behavior, warning location
and a control that stays quiet. See the
[conditional expression experiments](tests/src/ieee1687-review.md#conditional-expressions).

### L4. Independent comparison

Retain the [existing grammar comparison](tests/src/icl/honza-icl-comparison.md),
Synopsys and open-source examples, provenance and compatibility tests.
They demonstrate inputs the tools should continue to handle. They cannot
establish IEEE conformance, supply missing semantics or qualify a Tessent
round trip. No new comparison with those tools is required.

### IEEE 1687-2014 parser requirements

#### L5. Validation modes

Keep compatibility mode as the default for
`icl-format`, `pdl-format`, `icl-lsp` and `pdl-lsp`. Support documented
Tessent, Synopsys and open-source extensions alongside IEEE syntax.
Identify each extension by source and test it in both modes. Every
strict success must also parse in compatibility mode. Preserve repeated
`ToTMSPort Source` and `ScanInterface` or `Chain DefaultLoadValue` items
in order and warn about Tessent portability once per document. Reject
repetitions during generation when the selected model needs a unique
property. Keep explicit IEEE singleton and placement checks. Preserve
the editing fragments covered by the
[compatibility cases](tests/src/ieee1687-review.md#compatibility).
When two dialects require incompatible interpretations, apply L3.
If both are needed, a documented, explicit dialect option may select
the alternative. Test each selection and the default on the same input.
Retain expected errors in vendor files. Provide `--strict-ieee` on all four
tools for checking a complete file or buffer independently. Apply the
selected mode to both diagnostics and formatting. In strict mode reject an
extension in its syntactic role without reserving a legal identifier of the
same spelling. Keep standalone Tcl buffers in Tcl mode.
In both modes reject errors visible in the literal itself, including
significant scan overflow and inversion of unsized ICL numbers. Use strict
mode for checks that need surrounding declarations or earlier commands.

#### L6. ICL validation

In strict mode apply Clause 6 to tokens, declarations,
namespaces, expressions, signal classes and widths. Resolve forward references,
split ports and known instances in the document. Check each instance using its
parameter overrides, including affected attributes, register properties,
logic expressions and unused enums. Check each selected part of a split
signal against the bits it drives. Propagate overrides through
[nested local instances](tests/src/ieee1687-review.md#nested-icl-parameters).
Check [callback arguments and control paths](tests/src/ieee1687-review.md#additional-parser-checks)
under each known binding. Reject contradictory uses of an unloaded
module's names, directions and parameter types. Keep unknown port
functions separate for disjoint slices and different instances.
Reuse checks for equivalent parameter bindings while preserving separate
connections and end-state assignments for sibling instances. Bound the
work for distinct combinations and warn when checks remain incomplete.
When X can match either bit, compare complete repeating register values
without expanding the joint cycle. Bound the work on partial repetitions
and warn if a load and reset comparison remains undecided.

##### Addresses and inherited data

For [addressable data groups](tests/src/ieee1687-review.md#addressable-data-groups),
resolve instance offsets in the declaring scope. Check computed addresses
against the supplying address bus and require distinct addresses for
different registers contributing to the same group. Follow selected
child outputs and aliases without counting repeated paths to one register
twice. Check the capacity for inherited write data in declaration order,
excluding only explicitly supplied bits. Preserve independent scan-driven
address paths. Bound the work on shared hierarchies and wide sums. Report
incomplete checks in both the formatter and language server.

##### Broadcast and AccessLink bindings

For known broadcast interfaces, check
select input coverage and require a source on directly connected
`ToSelectPort` drivers. Apply overrides to one-hot group widths. Check
enables through simple output forwarding and require one scan chain on
known IEEE 1149.1 AccessLink interface references. Count the
[selected scan inputs](tests/src/ieee1687-review.md#accesslink-scan-inputs)
as connected. Reject overlapping explicit drivers and keep checking
every unselected bit and required data or broadcast input.
Resolve [qualified active signals](tests/src/ieee1687-review.md#accesslink-active-signals)
within the named standard link. Check indices and widths without
requiring an external BSDL file. Warn when a link combines
[different index expressions for one active signal](tests/src/ieee1687-review.md#combining-active-signal-indices).

##### Default loads and black-box clients

Validate each numeric
`DefaultLoadValue` on `ScanInterface` and `Chain` with the applicable
parameter overrides. Require a [black-box client default](tests/src/ieee1687-review.md#black-box-client-defaults)
on the interface or on each declared chain when the module and client
type are known locally. Defer checks that require the reset scan length.
See the
[groups and clocks cases](tests/src/ieee1687-review.md#groups-and-clocks).

##### External paths and widths

Within each module and effective parameter binding, use the same positive
width for each whole occurrence of a
[repeated external path](tests/src/ieee1687-review.md#repeated-external-ports).
Include the span of its selected indices across statements. Check
[shared widths](tests/src/ieee1687-review.md#shared-widths-across-statements)
in logic expressions, child input connections, port and register sources,
aliases, muxes and one-hot groups. Require fixed targets and sized codes
to fit exactly. Preserve significant bits in unsized codes even if no code
has an explicit size. Allow an unsized number to occupy the remainder
independently of unsized numbers in other expressions.
For [paired widths](tests/src/ieee1687-review.md#paired-widths-and-bit-positions),
check the range and divisibility of repeated uses against the shared sum.
Use a direct alias or output whose sole source is a whole external port
to fix its width in this binding. When the target then fixes every
remaining width, use the resulting positions even for forward references.
Use proven bit positions when checking split inputs, register resets,
alias end states, suppression muxes and group enables. Keep different
instance paths independent. Defer checks that require external bindings.

##### One-hot groups and control signals

Check each [one-hot group port list](tests/src/ieee1687-review.md#one-hot-group-forwarding)
against the exact scan width or maximum data width. Account for repeated
whole references and explicit slices of the same external port. Trace the
selected output bits through concatenations under their instance overrides.
Respect the written direction of each range. When all parts are single
bits and the reference omits the range, follow Tessent's descending order.
Defer conclusions that depend on unavailable drivers or network state.
Check direct address and enable inputs against matching parent ports or
scan register bits, including local alias slices. Reject tied-high bits on
shift outputs and inverted plain control signals. Check each identified
control mux by parameter binding and bit range. Require a matching control
arm and a constant zero alternative for capture or update suppression.

##### Alias targets and sources

Check each selected declaration of a split alias target. Reject an ICL
signal use of a hierarchical alias even if the receiving module is missing.
When one target crosses two or more instances, reject ICL references
to that alias even in another alias declaration.
Follow [local alias slices](tests/src/ieee1687-review.md#alias-sources)
when checking scan taps and selectable register write sources. Check
direct and aliased write terms together. Require a two-input `DataMux`
when an aliased data term drives reset, TMS or TRST. Flag unrelated
uses of an addressed module's logical data inputs, including through
aliases. Allow an alias to name a local data output. Reject that output
as a local data source even when the reference goes through an alias.

##### Expression sizing and arithmetic

Infer widths only when the expression or its user supplies enough
information. Apply right grouping to strict bitwise expressions. Enforce local
source, selector, reset, address, interface and alias constraints. Compare
all resolved bits, including those above bit 63. Apply sizing before testing
for unknown bits. Use the retained bits of a sized or inverted parameter
when an integer is required. Check [expression intermediates](tests/src/ieee1687-review.md#integers-after-sizing-and-arithmetic)
before narrowing a final width or index. Reject arithmetic overflow,
division by zero, negative results and zero widths. Preserve the
pattern generator's separate arithmetic limits.
Avoid allocating storage proportional to the declared
width of a padded literal. Accept the permitted forms as well as enforcing
prohibitions. See the
[ICL findings](tests/src/ieee1687-review.md#icl-findings).

#### L7. PDL validation

Apply Clauses 7 and 8 to the declared level. Require
a complete literal [initial level and version](tests/src/pdl/pdl-block-review.md#pdl-level-declarations)
in strict mode. Check substitutions under the preceding level. Apply
[literal level-1 checks](tests/src/pdl/pdl-block-review.md#literal-level-1-commands)
to statically expanded PDL arguments and straight-line procedures. Apply
a later level switch when every possible valid expansion of its Tcl
arguments selects that level. Check level-0 command
placement, separators, arguments, options and literal widths. Track module and
namespace bindings, preceding local procedures, argument counts, outstanding
requests, clocks and merge restrictions through statically resolvable calls.

##### Procedure binding

Start each procedure in the [global call namespace](tests/src/pdl/pdl-block-review.md#procedure-call-namespaces).
Apply `iUseProcNameSpace` within that procedure and clear the selection
with `-`. An explicit namespace on an `iCall` takes precedence.
For [Tcl-supplied declarations](tests/src/pdl/pdl-block-review.md#procedure-bindings-supplied-by-tcl),
keep the known module, namespace, procedure and formal positions.
Defer checks that depend on a possible redefinition until a later
literal declaration establishes the target again.

##### Level-0 separators and notes

In strict mode require an unescaped semicolon, LF or CRLF to end a level-0
command and an unescaped LF or CRLF after a comment. Check separators
before and between [leading comments](tests/src/pdl/pdl-block-review.md#leading-level-0-comments),
including those grouped by Tcl. A continued newline
counts as whitespace, including before a grouped scan data prefix. Apply
the same rule when checking a scan length supplied through an argument.
In both modes preserve the next command after a continued comment. Treat
equal level-0 index arguments as a one-bit range, including known calls
and defaults. Tolerate malformed `iNote` arguments under §7.9.21(a).
In level 0, allow [Tessent note substitutions](tests/src/pdl/pdl-block-review.md#note-arguments)
and list expansion in the default formatter and language server. Parse
them without evaluation. Retain the level-0 restrictions on executing Tcl
in the generator and on accepting these forms in strict mode.

##### Arguments, widths and pending operations

In both modes check literal data against explicit slices even when the
indices exceed 64 bits. Match static clock indices by value in strict mode.
For known level-0 calls, check operand types and explicit slice and scan
widths using positional arguments and omitted defaults. Preserve scope when
forwarding arguments. Compare repeated module parameters without binding
them to same-named caller arguments. For [direct local self-calls](tests/src/pdl/pdl-block-review.md#direct-self-calls),
propagate new operand requirements until they stabilize. Keep a target
or scan length paired with its data from the same invocation. Bound
repeated substitutions, including work inherited by callers, and warn
in the CLI and language server at the first call with incomplete checks.
Check pending operations on re-entry to a loop or merge. Check for
resets throughout a merged procedure, including known helpers. Leave
termination and actual return state to the runtime.

##### Clock declarations and first uses

Resolve clock names and indices in call order,
with the applicable prefix. A clock declaration must precede the use it
satisfies. An unknown index preserves the port name. An unknown name
preserves the prefix. Count each symbolic declaration at most once
per invocation when checking distinct literal paths. Repeated uses
of one path can share a declaration. If only one declaration can
supply a literal clock, keep the required relative path for that
argument throughout the invocation. A prefix change preserves the
full relative path, including any index. For a loop with at most
16 possible argument and path pairs, retain the choices available
at first use. Exclude values ruled out by other loops. Reject a set
of uses if even the best single value for each argument cannot
cover enough distinct paths. For each path, exclude choices that
would leave too few clocks for the other paths. If the remaining
choices require a particular relative path, count that value once.
Reject incompatible values for one argument or more required values
than available arguments.

##### Bounded checks for unresolved clock paths

After forced matches, set aside paths that
one unbound argument can cover with its only candidate value. When
more than 12 paths remain unresolved, group unbound arguments that
offer identical relative values at exactly the same first uses.
Set aside the paths they cover if the group has at least one argument
per distinct candidate value. Check the first 12 and last 12 remaining
paths separately. If both checks pass, also check the first 12 paths
whose available arguments all belong to one group per path. If fewer
than 12 qualify, fill the remaining places with paths having the
fewest available groups. Prefer earlier uses for ties. Check the
enlarged set in call order. Within each set, one value per argument
must supply all the paths together. If these checks pass, look for
paths where only one argument and value pair can cover another
unresolved path. When more paths than available arguments share
that same sole reusable choice, require its value and repeat the
coverage checks once. When more paths than available arguments
share exactly the same set of reusable choices, at least one of
those choices must supply them. Check this requirement once with
the other paths, retaining every alternative in the set. For smaller
sets of paths, count only the distinct arguments that can cover
a path in the set with a single-use choice. Check in first-use
order. An argument shared by several sets still has one value.
Check the larger sets first to preserve their diagnostics. Allow
one further bounded check if the smaller sets also require choices.

##### Combined clock coverage and storage limits

If no earlier diagnostic applies, check the first and last 12
remaining paths together. Include overlapping paths only once,
in first-use order. Store at most 4,096 coverage masks, including
the empty mask. If an argument can supply any one path from its
first available path onward and no value covers two paths, count
it toward one uncovered path at or after that point. An argument
available on every selected path can fill any one gap unless
committed to a value covering several paths. If this search runs
out of space and some reusable arguments miss only the first path,
release the masks and retry once. Check first-path choices explicitly
and allow the unused arguments to fill gaps only from the second
selected path onward. For equal coverage keep the assignment with
the most such arguments still free.
The first 12 paths have already passed. Skip a partial assignment if even
the best contribution from each remaining argument cannot cover
the first 13 paths together. Defer if the remaining check needs
more storage.
See the
[operand checks](tests/src/pdl/pdl-block-review.md#level-0-operands-and-clocks)
and [clock declaration cases](tests/src/pdl/pdl-block-review.md#distinct-clock-paths).
Keep distinct paths separate even when substitution produces
more paths than source bytes. Combine repeated requirements without expanding the
call tree. Check level-1 command forms without running Tcl. See the
[PDL findings](tests/src/ieee1687-review.md#pdl-findings).

#### L8. Evidence for each rule

Record the clause, printed page, provision
type, scope and evidence in the [rule matrix](../tests/cases/ieee1687/rules.csv).
Preserve the original audit fields when changing a disposition. For a parser
correction include a counterexample and a control in
[validation.json](../tests/cases/ieee1687/validation.json), with separate
expectations for each mode. Verify CLI and LSP agreement and stable formatting
on success. On rejection require CLI exit 2, no formatted output, no in-place
change and no LSP formatting edits. For valid input, `--check` must return
1 if formatting would change the file and 0 otherwise. Identify any dependence
on external definitions, model state, execution or hardware. Report those
dependencies separately from parser results. Keep a [list of remaining
checks](tests/src/ieee1687-remaining.md) with a reason for each partial or
unresolved rule. Distinguish recommendations from mandatory rules. Check
clause IDs, pages, subjects and statuses against the current assessment.
Link each Local or Partial entry to at least one runnable fixture.

## Shared architecture and code quality

### A1. One AST and pipeline per language

Each language pair must share its AST definition
and implementation, parser, document analysis and formatting logic. Share the
processing chain as far toward its end as their functions allow. Do not split
early and duplicate equivalent operations. CLI argument/options structures,
file handling and LSP transport/workspace handling may differ. Reuse parsed
documents where appropriate. See the [developer guide](src/development.md).

### A2. Maintenance and regression protection

Correct or remove behavior
that conflicts with the project requirements. Refactor when it improves
correctness or structure. Preserve validation and error handling.
Before deleting or restructuring code, identify the affected rules and
extensions. Add any missing tests and run them on the original code.
Establish passing cases for every behavior to retain, including valid
inputs, required rejections, diagnostics and formatting. Include affected
generator outputs or replay checks when execution changes. Reproduce each
defect with a separate failing case and a nearby valid control.

After the change, rerun the same cases and the applicable broader suites.
All behavior required by the current specification must still pass.
Record the rule and evidence for any intentional expectation change.
Preserve original corpus inputs and audit history. Reuse existing helpers
and remove dead or redundant code. Avoid speculative abstractions.
Use CodeGraph for discovery when
available. Current source and reproducible checks take precedence over
stale indexes.

### A3. Performance

When a difficult search or optimization task repeatedly hits resource
limits or scales poorly, reproduce the bottleneck and search for applicable
greedy algorithms and other heuristics. Agents may search the web for
papers and public implementations using general problem descriptions.
Keep private inputs and project code out of queries. Use these sources
for algorithm ideas. [L3](#l3-reference-authority) still governs behavior.

Record the sources used, the assumptions each method needs and how they
fit the workload. Compare promising candidates with the current approach
on equivalent inputs under the same limits. Check correctness and
completion rates alongside time and memory. Preserve required proofs,
replay and fallback behavior when a heuristic cannot establish a result.

Verify representative real merged ICL and larger/deeper
inputs. Record input size, command, environment, wall time and peak memory for
performance claims. Avoid repeated parsing/scans and unnecessary per-file
subprocesses where batching or shared state fits the workload. Report tested
scale and limits. No fixed latency target has yet been specified.

### A4. Google style

Handwritten `src/` must follow Google C++ style for
file, type, class, function, variable and constant naming, header structure,
class interfaces, comments and layout. Embedded C++ follows the same rules.
Generator-defined interfaces keep their required names. Apply the documented
Makefile conventions while preserving GNU Make semantics. Maintain style
checks and review the aspects they cannot enforce. See
[coding style](src/coding-style.md) for exact conventions and tooling boundaries.

## Tests, provenance and coverage

See [corpus deduplication](../tests/cases/CORPUS_DEDUPLICATION.md) for classification and audit methods.

### T1. Handwritten logic

Aim to execute every handwritten grammar/scanner
rule and action, including its success and error paths, and maximize coverage
of all handwritten code. Exclude generated Bison/Flex implementation.
Include handwritten logic in `.yy`, `.y` and `.l` files. Measure rule hits and
line/branch coverage separately. The current strict gate is 100% lines and
90% raw branches. It remains unmet in the last recorded measurement. Hitting
all productions/rules does not establish full action or branch coverage.

### T2. Behavioral checks

Include positive/negative grammar cases, nesting,
lexical boundaries, malformed input, golden formatting, content preservation,
idempotence, CLI errors and file safety. Test LSP framing, malformed messages,
UTF-16, document lifecycle, workspace resolution and editor integration.
Borrow applicable public Flex/Bison/parser/formatter/LSP practices, documented
in [testing practices](tests/src/icl/icl-verification.md#test-design).
For maintained golden cases, require `F(input) == expected` and
`F(F(input)) == F(input)` through CLI and LSP formatting. Ordinary regression
must not rewrite expected files. Explicit updates require successful checks
and review. See [formatter self-tests](tests/golden/formatter-self-tests.md).

### T3. Example sources

Turn IEEE grammar/regex examples and Tessent examples
into test inputs. Complete partial examples with the minimum valid context
and identify those additions. Keep fixtures in `tests/`, categorized by source
(IEEE, Tessent, named repositories, Synopsys SLM, self-constructed) and syntax
block as appropriate. Record origin, license and modifications. New test
scripts must mirror the tested source path beneath `tests/`.

### T4. Real EDA corpus

Include collected ICL from the requested
`tessent_ijtag`, `tessent_2026.2_usage_examples` and `syn_slm` sources.
`test_syn_slm_icl` under `tessent_ijtag` belongs to Synopsys SLM. The other
inputs there belong to Tessent. Never modify external source originals.
Detect duplicate file contents and namespace-aware module definitions.
Consolidate redundant objects to one canonical copy and preserve source
mappings. Same-named but different modules are not duplicates. Keep only
explicitly justified, hash-pinned repeats needed for independent examples,
formatter variants or other distinct assertions. Treat malformed fixtures
conservatively. Follow the [corpus policy](../tests/cases/CORPUS_DEDUPLICATION.md).
For remote Tessent experiments created by an agent, follow the
`test_Local_Reset` layout. Use one `test_icl_toolsets` parent with
descriptive `test_<topic>` subdirectories. Individual newly prepared case directories also use
`test_<case-name>`. Do not add opaque random suffixes. Preserve earlier inputs
and results in clearly named run subdirectories. Do not overwrite evidence.

### T5. Honest verification

Run focused checks and the broader checks required
by the change. Record commands, outcomes and skipped/unavailable suites. Do
not infer full regression or editor success from compilation, schema checks,
partial suites or historical results. Known acceptance gaps stay visible.
Keep maintained tests tied to current behavior, deliberate rejections,
reusable comparison methods or fixture provenance. Remove obsolete tests
once their covered contract is absent and the surviving suite is verified.

### T6. Independent syntax oracle

Complement production/rule coverage with
IEEE-derived metamorphic tests whose expected acceptance does not come from
our grammar. Require valid whitespace/comment and recursive-index variants to
parse, and nested block comments to fail. Exercise every classified corpus
expectation through live LSP edits. Report exclusions and avoid treating a
finite corpus as proof of full language support.

### T7. Live syntax checking

Share the CLI parser and AST. Publish diagnostic
versions and UTF-16 token/EOF ranges, ignore stale edits, and clear errors on
correction or close. Preserve the documented first-error policy and line-only
fallback for semantic checks that lack columns.

### T8. Context combinations

Systematically test IEEE nonreserved keywords
in declaration/reference positions, including every port kind. Reparse and
check formatting stability, exercise the same inputs through live LSP edits,
and adjudicate ambiguous malformed-name mutations against the normative
token/production rules. Keep this oracle independent of implementation tokens.

## Build, delivery and documentation

### D1. Build

Provide dynamic and static variants of all five executables (the
four formatter/LSP commands plus `icl-pattern-generation`) and
target deployment on Rocky Linux 8 and newer compatible environments. Git
builds require C++17 with 128-bit integer support, Boost.Multiprecision headers, GNU Make 4.3+,
Bison 3.8+ and Flex 2.6+. Static variants
require static runtime libraries and real static Tcl for PDL. Dynamic builds
must work without static libraries. PDL requires matching Tcl development
headers/libraries. The generator additionally requires Z3, including its static
archive for a static build. ICL-only editor builds must remain usable without
Tcl or Z3.
Source archives must build without invoking Bison/Flex by including generated
parser/scanner sources in the archive. Verify compatibility on the actual
target before claiming it. An archive build on a newer host is insufficient.

### D2. Git hygiene

Do not track automatically generated parser/scanner
output, binaries, build trees, distribution archives, coverage reports, caches,
CodeGraph outputs or generated stress data. Hand-maintained scripts and the
explicitly requested vendor/example test inputs and provenance are maintained
source material. Distribution-only generated files stay outside Git.

### D3. Installation

Install all five commands with a configurable prefix,
defaulting to `$HOME/.local`, record installed paths and support uninstall.
For runtime releases, execute installation commands and verify the installed
programs, then print the coc.nvim `icl` and `pdl` server entries, each supplying
language services and formatting, plus standalone formatter usage. The
installer must not modify personal editor settings. Distinguish
the tested LSP setup from the optional CLI adapter's unverified end-to-end
behavior.

### D4. Documentation and license

Use `icl_toolsets` for repository identity
and retain the five documented executable names. The root README
must explain features, limitations, installation and use for customers.
Developer guides and project requirements belong in `docs/`. Fixture
provenance/licenses may stay beside their inputs. Keep the MIT project
license and third-party notices. Document package names according to the
actual build output rather than renaming them implicitly.

### D5. Local workspace layout

Use `.worktrees/` for local Git worktrees
and retained report directories, with coverage under `.worktrees/coverage/`.
Keep them ignored and preserve Git worktree registrations when relocating
checkouts. Cleanup must not remove sibling checkouts or archived reports.

## Acceptance evidence map

| Requirements | Main evidence/checks |
|---|---|
| [Software acceptance](#software-acceptance-and-hardware-verification) | [IEEE assessments](tests/src/ieee1687-rules.md) and [directional Tessent comparisons](tests/tessent-goldens.md). |
| P1, L1–L4 | IEEE rule assessments, Tessent comparisons, `make check-dynamic`, golden and CLI tests. |
| L5–L8 | [Two-mode CLI and LSP checks](tests/src/ieee1687-review.md#verification), [rule assessments](tests/src/ieee1687-rules.md), [ICL corpus](../tests/cases/EDA_CORPUS.md) and [PDL corpus](../tests/cases/pdl_eda/README.md). |
| P2–P3 | LSP semantic and protocol suites, `make coccheck` and, when claiming support for that client, `make nvimcheck`. |
| A1–A4 | Source review, before-and-after regression results, shared AST/unit checks, performance measurements, `make formatcheck`, `make namingcheck`. |
| T1 | `make gramcov` and `make coverage`, with distinct rule/line/branch results. |
| T2–T5 | Source manifests, corpus audit, `make corpuscheck`, runnable checks and documented limits. |
| T6–T8 | [Independent syntax cases and live edits](tests/src/icl/icl-syntax-properties.md) and [PDL syntax oracles](tests/src/pdl/pdl-syntax-oracles.md). |
| G1–G5 | Dynamic and static generator checks, flat replay, modeled observations, scheduler tests and offline Tessent goldens. |
| [Local-reset release](#local-reset-tdr-release) | [Nested and independent reset controls](../tests/cases/ours/pattern_generation/local_reset/README.md), [caller rewrite and replay tests](../tests/src/pattern/test_icl_pattern_generation_main.py). |
| G6 | [ICL-only TAP example](src/pattern/pattern-generation.md#operating-a-tap-from-icl-alone) and [controller, replay and invalid routing tests](../tests/src/pattern/test_multiple_tap_scheduling.py). |
| D1–D3 | Dynamic/static builds where supported, `make dist`, extracted archive build with generators disabled, installed-path smoke tests. |
| D4 | README/docs link checks, package contents, license/provenance review. |
| D5 | `git worktree list`, ignored-report checks and the Makefile cleanup regression. |

See the [documentation index](README.md) for the maintained records. New evidence
must state its scope and date. A requirements checklist is not itself a test result.
