# Project requirements

These are the acceptance targets for **icl_toolsets**. The repository provides `icl-format`, `icl-lsp`, `pdl-format`,
`pdl-lsp` and the experimental `icl-pattern-generation`. See
[language-tool verification and limits](tests/src/icl/icl-verification.md) for reproducible checks
and [corpus deduplication](../tests/cases/CORPUS_DEDUPLICATION.md) for corpus
classification and audit methods.

`icl-pattern-generation` elaborates ordered ICL inputs and executes PDL to
produce a retargeted pattern. The formatters and language servers analyze
source without executing it. See [supported models](src/pattern/pattern-model-coverage.md),
[generator verification](src/pattern/pattern-generation.md#current-verification),
and [open requirements](src/pattern/remaining-work.md) for the current boundaries.

## Software acceptance and hardware verification

Record three separate results for each applicable rule or feature.

1. **IEEE 1687-2014 conformance.** Check the ICL and PDL rules at the
   stage that can decide them. Apply [L3](#language-conformance-and-references)
   when the standard leaves a choice open.
2. **Tessent compatibility.** Require reproducible comparisons for supported
   workflows. Run a valid case and a contrasting case with the same top,
   bindings and initial state. Record the Tessent release, options, inputs,
   stage reached, acceptance or rejection, and diagnostic reason. Compare
   observable behavior through execution and replay when applicable. Document
   intentional profile differences. A crash, unavailable license or missing
   prerequisite leaves the affected vendor comparison unresolved.
3. **Design correspondence.** Report separately whether ICL matches a
   specific implementation. Use matching RTL, a netlist, design inventories,
   simulation or measured traces. For example, a missing reference can be
   diagnosed from ICL alone. Detecting a pin omitted from both the
   declarations and references needs an independent port inventory.
   Software acceptance does not require physical silicon. Keep unverified
   hardware obligations open even when both software checks pass.

For generator acceptance, require either directional round trip with identical
ordered `iApply` groups. Re-export local output in Tessent or replay Tessent's
source export locally. Independent writes within a group may reorder. Changed
values, overlapping effects, waits, resets and apply boundaries remain significant.
Independent local/vendor schedules from the original PDL need not agree. A target
must be selected at its update; closing its SIB on that same edge is permitted.
Record directions separately and preserve formatter PDL/testbench qualification.
Flat single-TAP output must retain instruction scans and capture comparisons;
exported instruction-register operations must be accepted on replay. Unknown
reset opcode bits must never be silently filled into an unrelated instruction.
See [certification and offline regression](tests/tessent-goldens.md) and
the [Tessent comparison for nine design-dependent rules](tests/tessent-oracle.md#nine-design-dependent-rules).


Generator component models describe observable ports, behavior/state and
connections to other components or ports. Treat primitives such as ScanRegister
as atomic behavioral units; internal flip-flop or gate wiring is not required.

## Product behavior

- **P1 — Formatter:** `icl-format` must format ICL as a language-aware formatter,
  comparable in purpose to clang-format. Support files, standard input, standard
  output, a separate output file, in-place updates, indentation options and a
  non-mutating CI check. Preserve comments, strings and language meaning;
  formatting must be deterministic and idempotent. Report invalid input and I/O
  errors clearly, with reliable exit statuses and without damaging input files.
- **P2 — Language server:** `icl-lsp` must provide coc.nvim-compatible diagnostics,
  formatting, completion, definition/declaration navigation, implementation
  navigation, references, hover, document symbols and workspace symbols. Resolve
  scoped and cross-file ICL names, including unopened workspace documents, and
  update results when files or buffers change. Implementation navigation means
  finding ICL module definitions; do not imply HDL reconstruction or vendor
  elaboration. Ambiguous names must not produce invented targets.
- **P3 — Protocol correctness:** respect LSP framing, UTF-16 positions, document
  versions, request/notification semantics and error responses. Malformed input
  must not corrupt subsequent messages or leave stale document results. Keep
  diagnostics off protocol stdout. Bound resource use for hostile input.

## Pattern generator

- **G1 — Ordered inputs and entry points.** Resolve ICL module replacements
  in input order by namespace and module identity. Execute PDL files in order,
  so a later procedure replacement affects subsequent calls only. Procedure
  identity includes the ICL module and PDL namespace. Report replacement
  locations. Select an explicit top or the unique root. Input top-level calls
  define the entry sequence.
- **G2 — Model and artifacts.** Reuse the shared ICL and PDL frontends. Keep
  observable primitive behavior, scope and connections in the elaborated
  model. Emit deterministic PDL and a readable flat ICL model with enough
  identity information to replay the original PDL. The reset-only rewrite
  preserves procedure definitions and inserts caller-side prerequisite releases.
- **G3 — State and scheduling.** Preserve selection at update, the separation
  of capture, shift and update, prior fill, actual observation history,
  reservations, reset effects and ordered applies. Qualify aliases, parallel
  access and raw scan paths using the visible model. Treat missing or opaque
  observed data as unknown. Model readback describes modeled state. Live
  readback requires a hardware adapter.
- **G4 — Failures and publication.** Diagnose invalid input, unavailable
  routes, unsupported operations and resource exhaustion with the relevant
  source and call context. Reject artifact paths that alias inputs or each
  other. Stage artifacts until generation succeeds. For a series of artifact
  renames, report any partial publication accurately.
- **G5 — Replay and verification.** With the same options and initial state,
  require byte-identical flat ICL after serializing the flat model again.
  Require byte-identical generated PDL when retargeting the original PDL
  against the flat model or retargeting the generated PDL against the original
  model. For supported workflows, check these three fixed points alongside
  state, capture, ordering and rollback. Use independent replay for small
  models and maintain an inventory of IEEE ICL primitives, PDL commands and
  observed vendor defaults with supported, rejected and unresolved cases.
  Compare real vendor outputs where the vendor supports the feature. Use
  IEEE-derived cases and independent models for the other features. Measure
  representative scale before making performance claims.
- **G6 — Native TAP operation from ICL.** For controller-driven pattern
  generation, assume each controller is an IEEE 1149.1 TAP. Use the standard
  TAP state transitions for reset, instruction scans and data scans.
  Inferring a custom controller's next-state logic is outside scope.
  This assumption applies to each TAP on a board and preserves existing
  standalone scan interfaces. When ICL describes the TAP data paths and
  controls, build an internal model without requiring a separate BSDL file.
  Bind the client interface and pins. Establish instruction register width,
  capture and reset behavior, and map instruction encodings to data paths,
  including BYPASS. When ICL declares `IDCODE`, require reset to select
  its explicit opcode and verify the route to a 32-bit identification
  register with capture bit zero set to one. Otherwise reset selects
  BYPASS. Use the model to execute `iReset`, `iScan -ir`, data scans and
  `iApply`, and verify capture and replay. Diagnose missing or ambiguous
  information before executing an affected operation. Never guess opcodes
  or identification data from pin names.
  A [standard AccessLink](src/pattern/pattern-retargeting-references.md#accesslink-and-external-bsdl-dependency)
  that names a `BSDLEntity` still requires the matching BSDL model.
  Apply [L3](#language-conformance-and-references) to controller behavior
  that IEEE 1687-2014 leaves open.

### IJTAG network verification

These acceptance targets cover the access network up to each instrument's
interface. Exclude LBIST, MBIST, EDT, OCC and other instrument algorithms.
Keep verification optional so existing ICL-only generation, standalone
clients, TAP operation and both language profiles retain their behavior.

- **G7 — Compare ICL with an independent design.** Bind the ordered ICL
  inputs, top, parameters and BSDL models to a named implementation revision.
  Use an independently elaborated port and connection inventory, such as
  Yosys JSON with a reviewed map of access roles and physical pins. Check
  both directions for required access ports. Allow extra functional ports.
  Preserve instance identity, bit indices, direction, width and polarity.
  Do not infer a role from a spelling or count a generated pin as an
  authored declaration.
- **G8 — Generate structural verification patterns.** Use the existing
  elaborator and scheduler to target each observable scan register and
  each ScanMux input in the selected network. Respect allowed loads,
  prerequisites, shared controls and work limits. Record the actual
  selected paths, shifted lengths, apply boundaries, expected returns
  and care masks. Distinguish attempted, selected and independently
  observed targets. Explain every gap, including blocked access,
  unsupported constructs and exhausted budgets. A selected path alone
  cannot distinguish two branches with identical observable responses.
- **G9 — Compare independent observations.** Replay generated probes on
  matching HDL or compare independently captured traces tied to the same
  inputs, initialization and stimulus. Check reset, clock edges, capture,
  shift, update, serial order and cared values at the specified sample
  points. A SIB may close on the target update. Check the preceding
  capture and the resulting route separately. Preserve unknowns. Missing
  observations cannot satisfy a cared comparison.

Apply the following IEEE 1687-2014 checks to each relevant object.

| Rule | Design evidence and acceptance criterion |
| --- | --- |
| §6.4.5(k), p. 80 | All handoff access ports have the required functions and exact simulation-model names. |
| §6.4.6.15(b), p. 99 | An existing TMS input associated with an interface used for retargeting has a TMSPort declaration. |
| §6.4.6.16(f), p. 100 | An existing forwarded TMS output on such an interface has a ToTMSPort declaration. Check its mapped connection. |
| §6.4.6.19(a), p. 102 | A functional clock used by `iClock` has the corresponding ClockPort declaration and binding. |
| §6.4.6.22(a), p. 106 | For ToTRSTPort without TRSTPort, observe assertion after power-up and release by first use at the declared polarity. |
| §6.4.8(h), p. 114 | Exercise reset from distinguishable prior values. Each reset-responsive ScanRegister declares ResetValue. Compare its observed value with the declaration and test retention separately. |
| §6.4.16(c), p. 132 | Verify non-inversion across each black-box scan interface with an independent path or a distinguishing serial sequence at the known latency. |
| §6.4.17(c), p. 135 | Match exactly one standard AccessLink to each device-level IEEE 1149.1 interface, with at most one BSDLEntity per link. Resolve aliases without conflating TAPs that share individual pins. |
| §6.7(c), p. 142 | Check every existing TMS input against the declarations, including pins absent from all ICL references. |

Record pass, fail, unresolved or not applicable per object and rule. Require
evidence for exclusions. Keep structural coverage and replay verdicts
separate from the rule results. A mismatch fails verification. Missing,
ambiguous or stale evidence and incomplete required coverage prevent
success. Identify the relevant object, probe, first differing bit or edge,
expected and observed values, input identities and tool versions. Preserve
prior valid outputs on failure. Include positive, negative and missing
evidence cases for each rule. Report fixture results separately from
qualification of a particular device.

## Language conformance and references

The [parser review](tests/src/ieee1687-review.md) records the original
IEEE 1687-2014 differences and the regression checks for D01–D15, W01–W06, B01–B10,
G01–G12 and the [direct source and PDL cases](tests/src/ieee1687-review.md#direct-sources-and-pdl-syntax).
Use the [individual assessments](tests/src/ieee1687-rules.md)
to look up a provision by clause and letter. The requirements below are the
acceptance targets. The review records which ones still need work.

- **L1 — Complete ICL syntax:** support IEEE 1687-2014 ICL grammar, lexical rules,
  keywords and the associated validity constraints implemented by the tools.
  Review one complete syntax block before proceeding to the next: for example,
  Enum before DataOutPort. Continue through all port, register, mux, group,
  instance, alias, parameter, namespace, AccessLink and expression constructs.
  Include recursive/nested productions, optional forms, identifier boundaries,
  numeric/string literals, comments, malformed forms and error paths. Record
  clause references, supported forms and tests in the
  [conformance review](src/icl/icl-conformance-review.md).
- **L2 — Separate languages:** ICL and PDL have different grammars, lexical rules
  and keyword sets. Never reuse a common token definition or mix their rules.
  PDL uses Tcl parsing APIs and a separate PDL tree, command specification and
  tests; it does not use ICL Flex/Bison tokens or grammar. Never evaluate source
  during formatting or analysis. The two PDL tools share their entire language
  pipeline; transport/CLI infrastructure may be shared across languages.
- **L3 — Reference authority.** Apply the following order to every
  implementation decision, both when sources conflict and when IEEE 1687-2014
  leaves behavior unspecified. This includes ICL and PDL parsing, formatting,
  language services, pattern generation and TAP modeling.
  **IEEE 1687-2014 > Tessent > Synopsys > open-source tools.**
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
  and a control in Tessent. If that evidence is missing or inconclusive,
  check relevant Synopsys documentation, tool results or source files,
  then compare an applicable open-source tool at a recorded revision.
  Record the clause, manual topic, release or revision, input, stage reached
  and outcome. Distinguish an observed input from a successful tool run.
  Import alone cannot establish evaluation or retargeting behavior.

  If the evidence still leaves a choice, document the interpretation and
  its limits. Emit a warning when the affected parser, formatter, language
  server or generator uses it. Test the chosen behavior, warning location
  and a control that stays quiet. See the
  [conditional expression experiments](tests/src/ieee1687-review.md#conditional-expressions).
- **L4 — Independent comparison:** compare
  [Honza255/icl_parser](https://github.com/Honza255/icl_parser) in three ways:
  tests it has that we lack, keywords it defines that we lack, and grammar or
  regex matching capabilities for which we have no equivalent. Check each gap
  against IEEE 1687, implement justified missing support and record dispositions
  in the [comparison](tests/src/icl/honza-icl-comparison.md). A keyword count alone is not a
  grammar audit.
  For pattern generation, also inspect its retargeting implementation and tests
  for applicable ideas, verifying its actual capabilities before relying on it.
  Third-party implementation behavior is not normative authority.

### IEEE 1687-2014 parser requirements

- **L5 — Validation modes.** Keep compatibility mode as the default for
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
- **L6 — ICL validation.** In strict mode apply Clause 6 to tokens, declarations,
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
  For [addressable data groups](tests/src/ieee1687-review.md#addressable-data-groups),
  resolve instance offsets in the declaring scope. Check computed addresses
  against the supplying address bus and require distinct addresses for
  different registers contributing to the same group. Follow selected
  child outputs and aliases without counting repeated paths to one register
  twice. Check the capacity for inherited write data in declaration order,
  excluding only explicitly supplied bits. Preserve independent scan-driven
  address paths. Bound the work on shared hierarchies and wide sums. Report
  incomplete checks in both the formatter and language server.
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
  Validate each numeric
  `DefaultLoadValue` on `ScanInterface` and `Chain` with the applicable
  parameter overrides. Require a [black-box client default](tests/src/ieee1687-review.md#black-box-client-defaults)
  on the interface or on each declared chain when the module and client
  type are known locally. Defer checks that require the reset scan length.
  See the
  [groups and clocks cases](tests/src/ieee1687-review.md#groups-and-clocks).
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
- **L7 — PDL validation.** Apply Clauses 7 and 8 to the declared level. Require
  a complete literal [initial level and version](tests/src/pdl/pdl-block-review.md#pdl-level-declarations)
  in strict mode. Check substitutions under the preceding level. Apply
  [literal level-1 checks](tests/src/pdl/pdl-block-review.md#literal-level-1-commands)
  to statically expanded PDL arguments and straight-line procedures. Apply
  a later level switch when every possible valid expansion of its Tcl
  arguments selects that level. Check level-0 command
  placement, separators, arguments, options and literal widths. Track module and
  namespace bindings, preceding local procedures, argument counts, outstanding
  requests, clocks and merge restrictions through statically resolvable calls.
  Start each procedure in the [global call namespace](tests/src/pdl/pdl-block-review.md#procedure-call-namespaces).
  Apply `iUseProcNameSpace` within that procedure and clear the selection
  with `-`. An explicit namespace on an `iCall` takes precedence.
  For [Tcl-supplied declarations](tests/src/pdl/pdl-block-review.md#procedure-bindings-supplied-by-tcl),
  keep the known module, namespace, procedure and formal positions.
  Defer checks that depend on a possible redefinition until a later
  literal declaration establishes the target again.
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
  than available arguments. After forced matches, set aside paths that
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
- **L8 — Evidence for each rule.** Record the clause, printed page, provision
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

- **A1 — One AST and pipeline per language:** each language pair must share its AST definition
  and implementation, parser, document analysis and formatting logic. Share the
  processing chain as far toward its end as their functions allow; do not split
  early and duplicate equivalent operations. CLI argument/options structures,
  file handling and LSP transport/workspace handling may differ. Reuse parsed
  documents where appropriate. See the [developer guide](src/development.md).
- **A2 — Maintenance and regression protection.** Correct or remove behavior
  that conflicts with the project requirements. Refactor when it improves
  correctness or structure. Preserve validation and error handling.
  Before deleting or restructuring code, identify the affected rules and
  extensions. Add any missing tests and run them on the original code.
  Establish passing cases for every behavior to retain, including valid
  inputs, required rejections, diagnostics and formatting. Include affected
  generator outputs or replay checks when execution changes. Reproduce each
  defect with a separate failing case and a nearby valid control.

  After the change, rerun the same cases and the applicable broader suites.
  Previously compliant behavior must still pass. Record the rule and evidence
  for any intentional expectation change. Preserve original corpus inputs
  and audit history. Reuse existing helpers and remove dead or redundant
  code. Avoid speculative abstractions. Use CodeGraph for discovery when
  available. Current source and reproducible checks take precedence over
  stale indexes.
- **A3 — Performance:** verify representative real merged ICL and larger/deeper
  inputs. Record input size, command, environment, wall time and peak memory for
  performance claims. Avoid repeated parsing/scans and unnecessary per-file
  subprocesses where batching or shared state fits the workload. Report tested
  scale and limits; no fixed latency target has yet been specified.
- **A4 — Google style:** handwritten `src/` must follow Google C++ style for
  file, type, class, function, variable and constant naming, header structure,
  class interfaces, comments and layout. Embedded C++ follows the same rules;
  generator-defined interfaces keep their required names. Apply the documented
  Makefile conventions while preserving GNU Make semantics. Maintain style
  checks and review the aspects they cannot enforce. See
  [coding style](src/coding-style.md) for exact conventions and tooling boundaries.

## Tests, provenance and coverage

- **T1 — Handwritten logic:** aim to execute every handwritten grammar/scanner
  rule and action, including its success and error paths, and maximize coverage
  of all handwritten code. Generated Bison/Flex implementation is excluded;
  handwritten logic in `.yy`/`.y` and `.l` files is not. Measure rule hits and
  line/branch coverage separately. The current strict gate is 100% lines and
  90% raw branches; it remains unmet in the last recorded measurement. Hitting
  all productions/rules does not establish full action or branch coverage.
- **T2 — Behavioral checks:** include positive/negative grammar cases, nesting,
  lexical boundaries, malformed input, golden formatting, content preservation,
  idempotence, CLI errors and file safety. Test LSP framing, malformed messages,
  UTF-16, document lifecycle, workspace resolution and editor integration.
  Borrow applicable public Flex/Bison/parser/formatter/LSP practices, documented
  in [testing practices](tests/src/icl/icl-verification.md#test-design).
  For maintained golden cases, require `F(input) == expected` and
  `F(F(input)) == F(input)` through CLI and LSP formatting. Ordinary regression
  must not rewrite expected files; explicit updates require successful checks
  and review. See [formatter self-tests](tests/golden/formatter-self-tests.md).
- **T3 — Example sources:** turn IEEE grammar/regex examples and Tessent examples
  into test inputs. Complete partial examples with the minimum valid context
  and identify those additions. Keep fixtures in `tests/`, categorized by source
  (IEEE, Tessent, named repositories, Synopsys SLM, self-constructed) and syntax
  block as appropriate. Record origin, license and modifications. New test
  scripts must mirror the tested source path beneath `tests/`.
- **T4 — Real EDA corpus:** include collected ICL from the requested
  `tessent_ijtag`, `tessent_2026.2_usage_examples` and `syn_slm` sources.
  `test_syn_slm_icl` under `tessent_ijtag` belongs to Synopsys SLM; the other
  inputs there belong to Tessent. Never modify external source originals.
  Detect duplicate file contents and namespace-aware module definitions;
  consolidate redundant objects to one canonical copy and preserve source
  mappings. Same-named but different modules are not duplicates. Keep only
  explicitly justified, hash-pinned repeats needed for independent examples,
  formatter variants or other distinct assertions. Treat malformed fixtures
  conservatively. Follow the [corpus policy](../tests/cases/CORPUS_DEDUPLICATION.md).
  Remote agent-created Tessent experiments must follow the `test_Local_Reset`
  organization: one `test_icl_toolsets` parent with descriptive `test_<topic>`
  subdirectories. Individual newly prepared case directories also use
  `test_<case-name>`. Do not add opaque random suffixes. Preserve earlier inputs
  and results in clearly named run subdirectories; do not overwrite evidence.
- **T5 — Honest verification:** run focused checks and the broader checks required
  by the change; record commands, outcomes and skipped/unavailable suites. Do
  not infer full regression or editor success from compilation, schema checks,
  partial suites or historical results. Known acceptance gaps stay visible.
  Keep maintained tests tied to current behavior, deliberate rejections,
  reusable comparison methods or fixture provenance. Remove obsolete tests
  once their covered contract is absent and the surviving suite is verified.

- **T6 — Independent syntax oracle:** complement production/rule coverage with
  IEEE-derived metamorphic tests whose expected acceptance does not come from
  our grammar. Require valid whitespace/comment and recursive-index variants to
  parse, and nested block comments to fail. Exercise every classified corpus
  expectation through live LSP edits. Report exclusions and avoid treating a
  finite corpus as proof of full language support.
- **T7 — Live syntax checking:** share the CLI parser and AST; publish diagnostic
  versions and UTF-16 token/EOF ranges, ignore stale edits, and clear errors on
  correction or close. Preserve the documented first-error policy and line-only
  fallback for semantic checks that lack columns.

- **T8 — Context combinations:** systematically test IEEE nonreserved keywords
  in declaration/reference positions, including every port kind. Reparse and
  check formatting stability, exercise the same inputs through live LSP edits,
  and adjudicate ambiguous malformed-name mutations against the normative
  token/production rules. Keep this oracle independent of implementation tokens.

## Build, delivery and documentation

- **D1 — Build:** provide dynamic and static variants of all five executables (the
  four formatter/LSP commands plus `icl-pattern-generation`) and
  target deployment on Rocky Linux 8 and newer compatible environments. Git
  builds require C++17 with 128-bit integer support, Boost.Multiprecision headers, GNU Make 4.3+,
  Bison 3.8+ and Flex 2.6+. Static variants
  require static runtime libraries and real static Tcl for PDL; dynamic builds
  must work without static libraries. PDL requires matching Tcl development
  headers/libraries; the generator additionally requires Z3, including its static
  archive for a static build. ICL-only editor builds must remain usable without
  Tcl or Z3.
  Source archives must build without invoking Bison/Flex by including generated
  parser/scanner sources in the archive. Verify compatibility on the actual
  target before claiming it; an archive build on a newer host is insufficient.
- **D2 — Git hygiene:** do not track automatically generated parser/scanner
  output, binaries, build trees, distribution archives, coverage reports, caches,
  CodeGraph outputs or generated stress data. Hand-maintained scripts and the
  explicitly requested vendor/example test inputs and provenance are maintained
  source material. Distribution-only generated files stay outside Git.
- **D3 — Installation:** install all five commands with a configurable prefix,
  defaulting to `$HOME/.local`, record installed paths and support uninstall.
  For runtime releases, execute installation commands and verify the installed
  programs, then print the coc.nvim `icl` and `pdl` server entries, each supplying
  language services and formatting, plus standalone formatter usage. The
  installer must not modify personal editor settings. Distinguish
  the tested LSP setup from the optional CLI adapter's unverified end-to-end
  behavior.
- **D4 — Documentation and license:** use `icl_toolsets` for repository identity
  and retain the five documented executable names. The root README
  must explain features, limitations, installation and use for customers.
  Developer guides and project requirements belong in `docs/`; fixture
  provenance/licenses may stay beside their inputs. Keep the MIT project
  license and third-party notices. Document package names according to the
  actual build output rather than renaming them implicitly.
- **D5 — Local workspace layout:** use `.worktrees/` for local Git worktrees
  and retained report directories, with coverage under `.worktrees/coverage/`.
  Keep them ignored and preserve Git worktree registrations when relocating
  checkouts. Cleanup must not remove sibling checkouts or archived reports.

## Acceptance evidence map

| Requirements | Main evidence/checks |
|---|---|
| [Software acceptance and hardware verification](#software-acceptance-and-hardware-verification) | [IEEE assessments](tests/src/ieee1687-rules.md), [Tessent comparisons](tests/tessent-oracle.md#nine-design-dependent-rules) and separate, design-specific evidence where available. |
| P1, L1–L4 | Conformance and Honza comparison records; `make check-dynamic`, golden and CLI tests. |
| L5–L8 | [Two-mode CLI and LSP checks](tests/src/ieee1687-review.md#verification), [rule assessments](tests/src/ieee1687-rules.md), [ICL corpus](../tests/cases/EDA_CORPUS.md) and [PDL corpus](../tests/cases/pdl_eda/README.md). |
| P2–P3 | LSP semantic/protocol suites; `make coccheck`; `make nvimcheck` when claiming that client. |
| A1–A4 | Source review, before-and-after regression results, shared AST/unit checks, performance measurements, `make formatcheck`, `make namingcheck`. |
| T1 | `make gramcov` and `make coverage`, with distinct rule/line/branch results. |
| T2–T5 | Source manifests, corpus audit, `make corpuscheck`, runnable checks and documented limits. |
| G1–G5 | Dynamic and static generator checks, flat and reset replay, modeled observations, scheduler tests and offline Tessent goldens. |
| G6 | [ICL-only TAP example](src/pattern/pattern-generation.md#operating-a-tap-from-icl-alone) and [controller, replay and invalid routing tests](../tests/src/pattern/test_multiple_tap_scheduling.py). |
| [G7–G9](#ijtag-network-verification) | [Nine design-dependent rules](tests/tessent-oracle.md#nine-design-dependent-rules), independent implementation inventories, per-route coverage and [observed replay results](tests/ijtag-verification.md) for each qualified design. |
| D1–D3 | Dynamic/static builds where supported, `make dist`, extracted archive build with generators disabled, installed-path smoke tests. |
| D4 | README/docs link checks, package contents, license/provenance review. |
| D5 | `git worktree list`, ignored-report checks and the Makefile cleanup regression. |

See the [documentation index](README.md) for the maintained records. New evidence
must state its scope and date; a requirements checklist is not itself a test result.

## Pattern scheduling scalability

For many TDR/SIB requests in one `iApply`, trace reset sources,
group targets using the same reset signal, and release prerequisite controls
from roots to leaves. Trace IJTAG select dependencies similarly and configure
compatible groups together. Signal identity (including polarity) and dependency
depth are separate: unrelated reset signals can have the same depth.

Use dependency-guided heuristics or greedy batching for production-scale
networks; do not enumerate every possible pattern. Prefer reusing open paths,
sharing prerequisites, and reducing shifted bits and controller transitions.
Preserve user ordering/barriers and validate candidates through concrete replay.
Reconvergent logic may require a graph rather than a strict tree, and shared
signals do not establish simultaneous scan accessibility. Small exhaustive
models remain useful as independent test oracles. Report heuristic results and
resource limits honestly; do not claim global minimality without proof.

## PDL delivery acceptance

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
analysis and formatter; non-evaluating Tcl parsing does not waive authored-code
coverage or permit execution of imported procedures.
