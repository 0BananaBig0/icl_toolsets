# Developer guide

Start with [project requirements](../requirements.md). User installation and editor
instructions are in the [main README](../../README.md).

## Source layout

| Directory | Responsibility |
|---|---|
| `src/icl/` | ICL AST, Flex/Bison frontend, semantic analysis, formatter and LSP adapters. |
| `src/pdl/` | Independent PDL/Tcl document frontend, formatter and LSP adapters. |
| `src/pattern/` | Pattern-generator entry point, netlist/model elaboration, replay, scheduling and solver support. |
| `src/utility/` | Shared CLI/LSP infrastructure, JSON, file I/O and text/UTF-8 helpers. |

Includes are relative to `src`, for example `"icl/icl_ast.h"` and
`"utility/json.h"`. Installed headers preserve these categories beneath
`include/icl-format/`. Use that directory as the include root. Authored object
files mirror the same categories under `build/` (also in coverage builds);
generated parser/scanner sources stay under `build/gen/`. Executable names and
locations are unchanged. Reinstalling removes obsolete flat headers only when
the previous installation manifest records them; unowned files are preserved.
Component tests mirror the source tree under `tests/src/icl/`,
`tests/src/pdl/`, and `tests/src/pattern/`. The shared CLI and language-server
checks in `tests/src/` exercise both languages. The Vim integration runner is
under `tests/vim-icl-pdl-modern/`, with focused syntax and corpus inputs in
its `syntax/` directory. Shared runners and fixtures stay in `tests/` and
`tests/cases/`. Use the Make targets below from the repository root.

## Shared architecture

The two ICL executables link the same scanner, parser, AST definitions, document
analysis and formatting implementation. `ParsedDocument` owns the source,
parser driver, AST and semantic index. The formatting chain is:

```text
source -> shared Flex/Bison parser -> shared AST -> format tree -> rendered text
                                          |
                                          +-> scoped declarations/references
```

`FormatDocument` builds a document for a CLI job; `FormatParsedDocument` formats
an existing document. The LSP retains the parsed document until its text changes,
so formatting can reuse it. Keep diagnostics, style normalization and change
detection in the shared layers. CLI file handling/options and LSP protocol,
workspace management and responses form the necessary outer boundaries.

| Source | Responsibility |
|---|---|
| `src/icl/icl_lexer.l`, `src/icl/icl_parser.yy` | ICL tokens, grammar productions and local validation actions. |
| `src/icl/icl_ast.h`, `src/icl/icl_driver.{h,cc}` | Shared AST ownership, source spans, parser state and validation helpers. |
| `src/icl/icl_semantics.{h,cc}` | Parsed documents, scoped declarations/references and workspace resolution. |
| `src/icl/format_tree.{h,cc}` | Layout decisions and rendering. |
| `src/icl/format_job.{h,cc}` | Shared formatting requests, outcomes and diagnostics. |
| `src/utility/format_cli.h`, `src/{icl,pdl}/*_format_main.cc` | Shared CLI implementation and language adapters. |
| `src/utility/lsp_server.h`, `src/{icl,pdl}/*_lsp_main.cc`, `src/utility/json.{h,cc}` | Shared LSP services/transport and separate language adapters. |
| `src/pdl/pdl_document.{h,cc}` | Shared PDL source tree, non-evaluating Tcl parsing, analysis and formatting; see [PDL tools](pdl/pdl-tools.md). |

The ICL AST uses three node shapes: comment, statement and header/body block. Nodes
are non-copyable and owned by an `AstUnit` arena; child pointers are non-owning.
Formatting walks the AST through `AstVisitor`. Source spans do not depend on
generated Bison types. Semantic indexing and formatting share those spans;
protocol positions are converted to UTF-16 for LSP clients.

Separate parsing, layout and rendering responsibilities. For example, a legacy
`PortGroup` list can stay on one line, while a line comment forces a multiline
layout. A trailing comment on a closing brace must stay attached to that brace.
These are layout decisions, not additional grammar productions.

The scanner has file-scope state and is not reentrant. Parse serially and reset
scanner state between documents; do not introduce concurrent parsing without
changing that ownership model. The semantic index is not a hardware elaborator.
ICL and PDL must keep separate language definitions.

### DataMux width resolution

The elaborator finalizes omitted DataMux widths after registering instance
declarations and before connecting input bindings or consumers. A shared
operand reader supplies declared widths, slice spans and sized literals.
A whole reference to another omitted-width DataMux is a dependency. The
width pass visits those dependencies iteratively and requires every fully
sized row to agree. An explicit slice supplies its span immediately, and
connection resolution still checks the indices. This allows an acyclic
bit slice of the mux itself.

The prepass charges fixed widths and a minimum of one bit per unresolved
operand before retaining dependencies. The usual aggregate expansion and
connectivity checks run on the resolved widths. Inferred vectors serialize
with explicit ranges so archived models retain their dimensions.
[Native elaboration tests](../../tests/src/pattern/pattern_netlist_test.cc) ·
[Reference comparison](pattern/pattern-retargeting-references.md#ieee-datamux-with-omitted-width)

## Pattern-generation architecture

The generator consumes the existing language frontends. It does not add a
second ICL or PDL parser, and editor tools do not execute the runtime.

```text
ICL ParsedDocument/AST -> ordered Design -> elaborated Netlist -> TAP expansion
PDL Document          -> bounded Runtime -> ordered Operation records
                                          |
                                          v
                           ScanScheduler / symbolic constraints
                                          |
                                          v
                           NetworkState / TapExecution replay
                                          |
                                          v
                           staged PDL and optional flat ICL or STIL
```

| Source | Responsibility |
|---|---|
| `pattern_design.*`, `pattern_netlist.*`, `pattern_expression.*`, `pattern_logic.*` | Ordered module registry, specialized hierarchy, external connections and behavioral models. |
| `pattern_bsdl.*`, `pattern_access_link.*`, `pattern_tap.*`, `pattern_tap_network.*` | BSDL metadata, AccessLink resolution, TAP controller and child wiring. |
| `pattern_runtime.*` | Bounded Tcl/PDL execution and source-attributed operations; no invented hardware readback. |
| `pattern_state.*`, `pattern_tap_execution.*` | Unknown-initial hardware state and concrete event execution. |
| `pattern_symbolic.*`, `pattern_values.*`, `pattern_scheduler.*` | Z3 constraints, PDL values/targets and complete-scan scheduling. |
| `pattern_opaque.*` | Qualified opaque shift intervals, held selectors, width checks and private return histories. |
| `pattern_stil.*` | Select timeplates and serialize vectors captured during committed TAP replay. |
| `pattern_flatten.*`, `icl_pattern_generation_main.cc`, `file_output.h` | Canonical structural output, CLI orchestration and shared staged file replacement. |

The `--skip_child_blocks` selection is matched against the CLI's ordered
`--icl` inputs. `Design::AddIcl` passes the selected read mode to the shared
parser. The top-level comment action accepts the prefix at the first Tessent
`child_block_beginning` pragma. Independently loaded modules can supply an
instance referenced by the retained prefix. The mode preserves input order,
namespace and replacement rules. Nested comments and strings stay on the
ordinary parse path, and malformed syntax in the retained prefix still fails.

`PdlDataValue` resolves read/write enum operands from `NetlistNode::enumeration`
on the original target declaration before alias-bit mapping. It uses the shared
elaborated constants and PDL bit-sizing helper; no second enum parser or global
member-name lookup is involved. Numeric-only commands continue using `PdlNumber`.

`Runtime::WriteCallbackSource` builds automatic callback prerequisites from
resolved bit references. A `DataMux` contributes a route for each output bit
whose source reference agrees across compatible rows. The comparison covers
node, index, literal, inversion, and virtual signal. Selector resolution follows
aliases, sourced child `DataInPort` bits, and ungated `DataOutPort` bits.
For a `LogicSignal`, the bounded walk evaluates resolved operands with
`EvaluateLogic`, using X for unresolved operands. A controlling value or
known mismatch can yield a binary result despite unknown inputs. The walk
caches each wire bit before caller inversion. The runtime treats unresolved
selector bits as independently variable and caches the representative
source and the agreed bit positions per mux. A single covering code proves
coverage.
Otherwise, the bounded check subtracts compatible row codes from the
possible selector region.
A coverage hole or exhausted mux coverage budget leaves every bit to ordinary
scheduling. A source disagreement leaves the affected bit to ordinary scheduling.
The dependency walk reports a resource-limit error if it exhausts its budget.
[Downstream callback tests](../../tests/src/pattern/test_downstream_write_callbacks.py)

When a masked write has a cared automatic bit and only Xs in the ordinary
portion of the same data register, keep the ordinary projection pending
through effect resolution. At a single inferred callback's implicit apply,
the dependent write can supply the register's fill. Both native generation
and incremental readback use the same suppression decision. An explicit
apply, read, reset or controlling state change leaves the original fill in
the ordinary queue. Held and superseded requests also preserve that fill.
[Masked callback comparison](pattern/pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)

When a queued fill becomes redundant before a state assumption,
`QueuedAccesses::Assume` updates the latest surviving read and write
references for each affected bit. The readback suite checks overlapping slices,
inverted aliases, and the reference indexes after fill removal. Run
`make pattern-readback-check`. [Readback tests](../../tests/src/pattern/pattern_readback_test.cc)

Modeled readback replays expanded ordinary writes from the callback body and
keeps abstract callback storage unknown. Verify endpoint observations with
`test_callback_endpoint_readback.py` and repeat with `--local_reset` when changing
callback replay or reset settlement. [Endpoint readback](pattern/pattern-generation.md#actual-endpoint-observations-in-write-callbacks)

For primary-write solver changes, use the callback-state benchmark to compare
source, flat, and generated PDL with the preceding executable. It exercises
callback-heavy and unused-declaration controls and records actual emitted
operations. [Primary solver benchmark](pattern/pattern-generation.md#primary-solver-state-in-callback-heavy-models)

`SymbolicNetwork::Logic` represents each gate with a one-bit value and a
one-bit known mask. Gates with operands and terms up to 64 bits can use the
shared three-valued `EvaluateLogic` routine. The evaluator reads numeral bits
and masks from the current data-view cache, including numeral parts of
bit-vector concatenations, and represents unresolved bits as X. A fully
concrete evaluation or a binary result proved from partial information enters
the cache as a numeral pair. This keeps fixed gate chains compact downstream.
Unresolved results, wider expressions and virtual reset references use the
Z3 expression path. Assigning inputs invalidates derived results in both cases.
[Symbolic regression](../../tests/src/pattern/pattern_symbolic_test.cc) · [Shared decoder benchmark](pattern/pattern-retargeting-references.md#shared-multi-input-logic)

DataMux elaboration uses direct literal selector bits to identify reachable
rows. It records a shared row when the existing bounded coverage check proves
that the reachable codes cover the selector region and all those rows use the
same ordered source references. Live and virtual reset bits remain variable.
One coverage-work allowance bounds the proofs for an elaboration. Muxes with
unproved coverage or competing sources use the ordinary selection rules.

`SymbolicNetwork::Value` uses the proved source in its dependency walk and
passes that payload to `Compute`. It checks the saved selector region and
opcodes against the current node and verifies that compatible sources still
agree. This keeps edited netlists correct without repeating coverage
subtraction. The caller's scan or data view and enable checks apply to the
payload. Elaboration and TAP assembly validate the full declared graph,
including selector and row connections. Source equality uses the same index,
polarity, literal and virtual-signal rules as callback routing.
[Identical-row comparison](pattern/pattern-retargeting-references.md#data-mux-rows-with-identical-sources)

For mixed-alias projections, run `benchmark_mixed_callback_aliases.py` with
`--binary`, `--parent`, `--sanitized`, and `--output`. The control queues
ordinary and callback accesses separately and compares emitted operations and
fresh readback getters. [Mixed-alias benchmark](../../tests/src/pattern/benchmark_mixed_callback_aliases.py) · [Mixed-alias usage](pattern/pattern-generation.md#mixed-ordinary-and-callback-alias-bits)

`NetworkState::Assume` handles supported `iState` snapshots. The scheduler checks
every alias target through shared validation before committing any changes;
the TAP executor delegates to the same state method. Port assumptions use no
clock/reset processing. The scheduler reads each affected object's previous
vector once, then edits its selected bits, avoiding repeated whole-vector copies.

For wide write-only networks, `ScanScheduler::Impl::TryGreedy` first
minimizes the number of controls to drive. It passes each control's
load XOR fill to `MinimizeBits` in name order. Packing these unsigned
values most significant bit first into 32-bit objectives preserves the
lexicographic order, including when a selector spans two objectives.

During a trial scan without TAP or event scheduling, the planner can keep
a visible selector at its fill when every bit is known and the current
value matches. If the targets are already on the active path, it tries
this shortcut only for a single path with independent ScanRegister holds,
inactive constant or absent resets, and no client controls or shared input
paths. A held output or a derived reset can couple selector choices.
Explicit final writes remain free to change selectors. If the trial hits a
schedule limit, the planner retries without fixing the selectors. Raw
preparation keeps its own route checks. A failed trial leaves live state
untouched and a missing schedule can fall back to joint solving.
[Dependency tests](../../tests/src/pattern/test_dependency_scheduling.py) ·
[Measurement procedure](pattern/pattern-retargeting-references.md#sparse-writes-to-a-wide-scan-network)

The primary and mixed scan/parallel schedulers serialize `iApplyEndState`
overrides from concrete replay state. A parallel comparison-only frame in a plain
`iApply` carries the logical write for a known held DataRegister value when
its controllers require no scan update and any local reset is inactive.
This preserves the boundary before restoration on replay.

For a scan-driven DataRegister, an explicit held-value write requires a
controller update under IEEE 1687-2014 §7.9.14(a). When a parallel comparison
holds an override immediately before the final update of the same apply,
the scheduler marks the comparison with `ScanStep::defer_apply`. The PDL
writer emits the apply after the update. An existing `-together` group can
include the comparison when it adds no writes. If a pin restores the default
before a separate scan, group the pin drive with the comparison and keep
the scan separate. A single intervening drive
of pins independent of the DataRegister network can share the group with
a final plain scan. Preserve the pin values and omit intermediate override
writes in that case. Concrete replay still samples the comparison before
the update and retains each step's TAP vectors.
Check byte-identical source, flat and generated replay, modeled comparison
status, explicit repeated writes and reset releases with the
[end-state tests](../../tests/src/pattern/test_apply_end_state.py).

Registers model ports, state, behavior and connections to other components;
they are not expanded into internal flip-flop/gate netlists. The scheduler uses
runtime interface membership and must replay candidate scans before committing
state. `iApply -together` adds a shared update-cycle constraint; replay must
confirm actual updates, not merely matching final values (a held reset may
already provide those values). Prerequisite scans and read observations retain
their own ordering. TCK idle replay uses the same native event engine and
commits state only after successful completion. Fixed-point detection compares
all network storage, driven inputs and reset state at complete cycles in known
Run-Test/Idle; the output count is never shortened.
Native state records known reset assertions through each propagation pass, so
idle replay clears fill even when a reset pulse ends within the same cycle.
For single-TAP STIL output, idle replay records the first cycle's pin values
after driving TMS and TDI and before the rising edge. The same external pulse
repeats while the scheduler checks internal state and reservations. The exporter
selects the TCK timeplate before the `Loop`. For counts above the signed
32-bit STIL reader guarantee, nested loops and a remainder preserve the full
PDL count. The file size stays bounded by a few copies of the captured vector
even at the maximum 64-bit count. [IEEE 1450-1999 §§6.12 and 22.6](https://roos.com/roos/documentation.nsf/7c1245d5147b542c88257ead000c5462/92102f712ce51df48825783800832332/%24FILE/ieee1450.pdf#page=68)
The CLI appends the vector after replay succeeds and stages both outputs only
after the whole program validates. The board-TAP regression checks the pulse
count, overrides, flat replay and output preservation. The modeled raw-scan
regression also exercises ordinary counted waits between fully modeled scans.

On standalone scan chains, `IdleRegisterClocks` admits a derived edge
only for receivers with fixed scan controls and stable capture sources.
The held-register proof resolves ordinary data connections to reset-free
update storage with one interface and literal-zero update enable. It
caches eligibility by register while qualifying the topology. The generated
clock still captures on its rising edge and commits on its falling edge.
The same plan records scalar root reset sources by traversing reset-port
connections and accumulating their polarity. `Idle` checks their normalized
levels before the wait. Only the root TCK drivers change during the wait, so
these reset inputs stay inactive across the entire replay.
[Standalone replay tests](../../tests/src/pattern/test_modeled_scan_readback.py)

For STIL elapsed waits, `SystemClocks::CheckTimeWait` checks clock fanout,
reservations, and both phases of the stationary TAP model. The scheduler
then snapshots the current driven pins. The exporter uses the default
tester timeplate with all TCKs low and TDO comparisons masked. Decimal time
conversion rounds up exactly before using the same bounded loop serializer
as counted waits. The raw-scan regression checks a cared read after the wait
and replays the generated PDL on flat ICL. [Board-TAP tests](../../tests/src/pattern/test_raw_board_tap.py)

The raw-history backlog regression applies two equal-width scans before any
getter. It checks the latest return and mask, the accumulated status, and
status clearing on source and flat ICL. Replaying the generated PDL must
reproduce the output byte for byte.
[Raw readback tests](../../tests/src/pattern/test_modeled_raw_readback.py)

Physical PDL replay also accepts stationary elapsed waits without STIL.
`CheckTimeWait` proves that the wait leaves the modeled TAP state invariant
before execution continues. The modeled readback path retains prior
observations and counts through the same check.
[Physical readback regression](../../tests/src/pattern/test_modeled_raw_readback.py)

On a standalone client, `Runtime` checks the supplied period's clock
topology once with `SystemClocks::CheckStandaloneTck`. The check reuses
the clock fanout analysis and checks every scalar forwarding path. A mux
may gate or invert a child clock. The counted idle replay samples each
child clock before and after both root edges. After Tcl argument
expansion and pending-access validation, `ElapsedWaitCycles` rounds each
duration up using decimal arithmetic. Record the counted operation before
merged scheduling, modeled readback and generation consume it. This also
lets opaque queues apply the same length and fill checks as for a counted
wait. Source positions still identify the original command. Pass the same
period into the verification runtime when rewriting local reset sources.
[Standalone client regression](../../tests/src/pattern/test_client_scan_controls.py) ·
[Comparison and scale test](pattern/pattern-retargeting-references.md#standalone-client-elapsed-waits)

On a bound TAP with `--active_tck_period`, `SystemClocks::WaitActiveTck` checks the
initialized root route and clock fanout, rounds the duration up to an
exact count, and replays it through `ScanScheduler::Idle`. Pattern
generation and modeled readback share this method. Physical mode commits
the updated scan fill and STIL records the same pulses using the matched
timeplate. The logical, physical and local-reset tests exercise the
recorded counts, register state and output rollback.
[Modeled TAP regression](../../tests/src/pattern/test_modeled_tap_readback.py)

Independent TAP groups with separate root TCKs use the same counted-idle
path. `TapExecution::CheckClockIsolation` checks for cross-clock data, control
and reset dependencies using the proof shared with STIL retiming. The
scheduler verifies a distinct return and clock per member, storage ownership,
clock levels, and idle state. When the clock profiles differ only within
the common period, `TapStil` writes one waveform table with the configured
edges per clock. Only qualified idle vectors select it. The isolation proof
lets the counted state replay preserve exact results at any such edge offsets.
[TAP group rotation and reservation tests](../../tests/src/pattern/test_multiple_tap_scheduling.py)

STIL lifecycle checkpoints use the same TAP scheduler and timeplates as final
generation. They track routing bits, explicit writes, and held resources to
build the cleanup operations. Final replay appends the vectors once, in source
order across sets and registered procedures. Physical cleanup groups writes
by the owning TAP, with data applies before instruction applies.
[Pattern-set tests](../../tests/src/pattern/test_pattern_sets.py)

For a serial TAP cascade, the bound topology identifies the upstream
prefix for each exposed return. `ReplayTapStep` captures vectors from that
prefix. `TapStil` declares shared tester inputs once by role and skips
internal TDO links. Timeplate selection checks only the clocks each vector
pulses, so a parked peer can have a different period. For a named raw scan
with distinct active timeplates, `TapStil::CascadeTiming` builds one
common-period schedule. It checks each serial sampling window and the
selected return strobe. `ReplayTapStep` runs the schedule beside the
simultaneous baseline. It checks reservations independently and requires
the complete `TapExecution` states, including latches and event histories,
to agree after each cycle. The existing event-work budget bounds the
additional phases. Grouped applies retain simultaneous Update timing.
[Board-TAP tests](../../tests/src/pattern/test_raw_board_tap.py)

`ExpandOpaqueChild` can follow a modeled scalar `DataOutPort` on an opaque
child's `SelectPort` path. It traces the `Source` connections to the held
selector and checks the matching bypass conditions. Unrelated data outputs
continue through the ordinary PIO path. The return-use check keeps the opaque
serial bits on the scan route and private storage out of exported ICL.

For scalar one-hot returns, `ExpandOpaqueChild` follows each port arm in
both the reverse scan walk and the forward check for uses of private data.
It treats a traversed scan output's `Enable` as a required high value,
resolving inversion and forwarding to the held selector. Check selection
on the edge from the opaque output to its input. This includes the leaf's
own enable before a bypass that shares the input can join the path.
The proof handles 64 selectors per pass and keeps only conditions
common to all paths at a join. `RawRoute` still checks the actual enables
on each apply. Exercise direct, nested and inverted outputs, unequal
widths in serial calls, reservations and ambiguous selections with the
[opaque route regressions](../../tests/src/pattern/test_dynamic_opaque_routes.py).
The [opaque unit test](../../tests/src/pattern/pattern_opaque_test.cc)
also connects a one-hot return directly to a capture input in the
elaborated netlist to check that private shift data cannot leak.

`LowerOpaqueScans` handles standalone opaque root programs containing
`iScan`. Programs without a scan use the general wait path.
`DescribeOpaqueScans` records whether the common client interface
has a direct TCK. `LowerOpaqueScans` and modeled
readback both use `OpaqueScanQueue::IdleCycles` to reject pending scans
and validate the count with `PdlCycleCount`. Emit one logical wait
per command. The queue has no modeled clock-driven storage, so the wait
cost is independent of the cycle count. It leaves every chain's fill,
length and requested history unchanged. The readback path returns before
accessing the native scheduler, which is absent for these roots.
Check [per-chain fills](../../tests/src/pattern/test_opaque_parallel_scan.py)
and [serial call histories](../../tests/src/pattern/test_opaque_root_serial_merges.py).

Counted `iRunLoop` commands use `TckIdleCount` in generation and modeled
readback. For an opaque child, `ScanScheduler::Idle` requires a logical
client clock, validates public reservations and checks `CheckRawResets`
and `RawChain` before replay. `RawTemplate` traces the clock and scan
enables to their root pins. With capture, shift and update low, no
interval consumes a fill. Keep the opaque queues untouched while
`ClientIdleCycle` checks the held resources on both edges. The existing
fixed-point check stops replay once the network state repeats.
Exercise [stable and unknown lengths](../../tests/src/pattern/test_multiple_opaque_children.py),
[serial waits](../../tests/src/pattern/test_opaque_serial_merges.py) and
[readback across long waits](../../tests/src/pattern/test_opaque_child_raw.py).

The modeled root raw path qualifies scalar `OneHotScanGroup` returns with
two or more distinct scan output ports with explicit Enables. `RawTemplate`
traces the Enables to held terminals. `RawRoute` checks the contributors for
one known active output and records its original branch index and enabled
outputs. It reads each held register once per route, even when Enables share
the register or its forwarding path.
`RawSegmentFor` uses those selections to locate child offsets and checks
that an enabled child return belongs to the active root path. Scan controls and
point-in-time raw history checks then run on the same concrete state.
`Port ~child.so` carries inversion in the selected bit reference. The root
walk accumulates that inversion, and `RawSegmentFor` translates the child
payload and comparison into the physical root coordinates. The stored child
history applies the same projection to recover the local return polarity.
For nested groups, `RawTemplate` resolves each contributor through scan
ports and aliases to a subgroup or an enabled output. It stops at an
explicit Enable. `RawRoute` memoizes activity per subgroup in the current
snapshot and distinguishes a zero-hot subgroup from an unresolved group
on the traversal stack. Only groups on the selected serial path enter
the metadata used by `RawSegmentFor`. This keeps inactive subgroup choices
out of child replay and history.
[Root raw regressions](../../tests/src/pattern/test_modeled_root_scan.py)

Independent TAPs with a shared root TDI use the same targeted raw replay.
`CheckIndependentChains` checks the declared input of each lane before
letting their paths converge at the tester pin. The isolation check
validates exclusive storage ownership, peer TCK and scan controls, and
direct reset ancestry with the bound reset polarity. It also qualifies
shared TMS for STIL. Copies of the scheduler retain the exporter when
validating this topology. Both raw apply APIs enforce a single request
on the qualified shared-input paths. The STIL exporter records each shared
drive once and uses the active controller's timeplate.
[Board-TAP tests](../../tests/src/pattern/test_raw_board_tap.py)

Alias hardware-use validation runs after resolving connections and before
restoring flattened origins. `CheckAliasConsumers` propagates immediate-child
internal-object restrictions through local wrappers with a reverse dependency
queue. PDL can use these aliases. Hardware can use aliases of child output
ports. The queue visits each alias and resolved dependency at most once.

See [current support](pattern/pattern-generation.md) and the
[supported models](pattern/pattern-model-coverage.md) before extending an unsupported path.

## Build and test

Run from the repository root. Override `BISON` when the default executable is
older than 3.8. Python 3.10+ is needed for the full test suite; individual integration
checks may need additional tools described by their scripts.

| Command | Checks or output |
|---|---|
| `make dynamic` | All five dynamic executables in `build/`; the generator also needs Z3. |
| `make static` | All five static variants; requires static runtime, Tcl and Z3 libraries. |
| `make pdlcheck` | PDL functional/LSP tests, complete vendor corpus and source-attributed block cases. |
| `make check-dynamic` | Full dynamic functional suite, live corpus diagnostics, syntax properties, corpus audit and grammar/scanner rule coverage. |
| `make keywordcheck` | Independent keyword/identifier-context matrix through CLI and live LSP. |
| `make syntaxcheck` | Independent IEEE whitespace/comment and nested-index transformations; generated inputs remain ignored. |
| `make check` | Full suite with the default dynamic/static build prerequisites. |
| `make unitcheck` | AST/layout/JSON unit assertions without generating the parser. |
| `make goldencheck` | ICL/PDL byte-exact golden outputs, second-pass stability, CLI/LSP parity and runner safeguards. |
| `make corpuscheck` | Importer/provenance checks and all maintained ICL duplicate checks. |
| `make pattern-scheduler-check pattern-generation-check` | Focused scheduler and generator CLI/replay checks. |
| `make pattern-scheduler-static-check pattern-generation-static-check` | The same contracts with static executables. |
| `make gramcov` | Distinct Bison production and Flex rule hits. |
| `make coverage` | Strict handwritten line/branch coverage gate. |
| `make nvimcheck` | Neovim built-in LSP integration. |
| `make coccheck` | Real Vim -> coc.nvim -> icl-lsp integration. |

### C++ safety checks

The normal C++17 build treats selected warnings as errors for handwritten
sources. These cover uninitialized values, missing returns, returning local
addresses, ignored results marked `[[nodiscard]]`, array bounds, deletion
through a nonvirtual destructor, invalid shifts, overflow, null arguments
and unsafe format strings. Diagnostics depend on the compiler and optimizer.
Check the result of file staging, publishing, writing and stream reads before
using the output. Generated Flex/Bison sources keep their own compile rules.

Use the following checks alongside `make check`. None installs tools.
Start with `make -j4 staticcheck` to inspect code without running it.

| Command | Scope and failure conditions |
|---|---|
| `make staticcheck` | Cppcheck and clang-tidy over the handwritten translation units. Clang Static Analyzer checks memory allocation and release, leaks, null dereferences, stack escapes and uninitialized data. Additional checks flag dangling handles, use after move and C++20 extensions in C++17 code. Findings fail the target. Style checks remain in `make namingcheck`. |
| `make sanitizercheck` | Builds the five dynamic tools in `build/sanitize/` with Clang, AddressSanitizer, UndefinedBehaviorSanitizer and libstdc++ assertions. Runs unit tests, formatter and language server golden cases, pattern runtime and readback tests, invalid argument shutdown and a client scan. Undefined behavior stops the process. |
| `make memcheck` | Valgrind checks the normal unit binary and a modeled client scan. Memory errors and definite or indirect leaks fail the target. Inspect possible leaks separately, including interior pointers held by Tcl and Z3. |
| `make -j4 safetycheck` | Runs all three targets and [negative tests](../../tests/test_safety.py) that require diagnostic failures on deliberately unsafe examples. |

Use the normal Tcl and Z3 development files. The checked Linux toolchain
uses GCC 16, Clang and clang-tidy 22, compiler-rt, Cppcheck 2.22, Valgrind
3.27 and Python 3.14. Set `CLANG_TIDY`, `CPPCHECK`, `VALGRIND` or
`SANITIZER_CXX` to select other executables. For example, use
`make sanitizercheck SANITIZER_CXX=g++` with GCC sanitizer libraries.
The sanitizer target rebuilds from source on every run so a previous
compiler or uninstrumented object cannot bypass checks. The normal static
binaries do not link sanitizer runtimes. Valgrind uses local debug symbols
and skips network lookups.

On Linux, run `ASAN_OPTIONS=detect_leaks=1 make sanitizercheck` in an
environment where LeakSanitizer can inspect threads. Debuggers and some
sandboxes prevent this. A failed leak scan leaves verification incomplete.
For diagnostics, `ASAN_OPTIONS=detect_leaks=0 make sanitizercheck` still
checks address errors and undefined behavior. Run the leak-enabled check
again outside that restriction. The combined target includes a deliberate
leak and will fail if leak detection is disabled.

#### Inspect possible Tcl allocator losses

On the client fixture, Fedora's Tcl 9 allocator kept pooled blocks at exit.
Valgrind classified about 1.5–1.7 MB as possibly lost across runs. To check individual
allocations, use the [Tcl source tree](pdl/pdl-tools.md) for the same ABI
and build a private shared library with Tcl's `PURIFY` option. The following
commands run from the project root and require the normal dynamic build.

```sh
work=$(mktemp -d)
src="$PWD/build/deps/tcl-core-9-0-2"
(
  cd "$work" &&
  CFLAGS='-O2 -g -DPURIFY' "$src/unix/configure" --enable-shared --without-system-libtommath &&
  make -j3 libtcl9.0.so
)
make memcheck
fixture=tests/cases/ours/pattern_generation/client_controls
LD_LIBRARY_PATH="$work" valgrind --enable-debuginfod=no --leak-check=full \
  --show-leak-kinds=all --errors-for-leak-kinds=definite,indirect,possible \
  --error-exitcode=99 build/icl-pattern-generation \
  --icl "$fixture/network.icl" --top_module ClientTop \
  --pdl "$fixture/idle_access.pdl" --model_readback --output "$work/client.pdl"
cmp "$work/client.pdl" build/valgrind-client.pdl
```

The allocation-by-allocation run produced identical PDL with zero errors
and zero definite, indirect or possible losses. The library override applies
only to this diagnostic process. Keep the normal allocator for production.
The CLI releases Tcl and Z3 at exit after the thread-local parser has closed.

These checks cover specific diagnostics and executed paths. They cannot
prove Rust-style borrowing, lifetime or thread safety. Keep using RAII,
prefer values and unique ownership, and check that a view or reference cannot
outlive its owner.

### Compare with Tessent or an independent model

Use the same ordered ICL inputs, top, BSDL and PDL for both tools. Use the
[directional Tessent procedure](../tests/tessent-goldens.md#commands) to prepare
and run a vendor bundle or replay a vendor export. Record command acceptance,
ordered applies and cared comparisons for each direction. The fixtures and
logs should identify the Tessent release and the command context and mode.

For features unavailable in Tessent, use the applicable IEEE clauses to define
the expected behavior. Exercise them with independently known controls and
record the clause, inputs and results in the test or its comparison notes.

- **Counted and elapsed TAP waits.** Use the [SliceTop ICL](../../tests/cases/ours/pattern_generation/resources/slices.icl)
  and [AccessProbe BSDL](../../tests/cases/ours/pattern_generation/access_link/simple.bsdl).
  The Tcl below uses these files under the names `slices.icl` and `simple.bsdl`.
  Run the native tool with the same files and a PDL program containing
  `iProcsForModule SliceTop`, `iReset`, and `iRunLoop 3 -tck` on separate lines.
  Compare the wait window after reset using waveform definitions and expanded
  loop counts. Check both TCK edges, held TMS and TRST, and any cared TDO after
  the wait. Repeat with `iRunLoop -time 250ns` and a distinct pattern set
  name. At the same 100 ns tester period, check for three cycles with TCK
  held low. [Single-TAP run and results](pattern/pattern-retargeting-references.md#single-tap-wait-comparison-on-2026-12-09)

  ```tcl
  # Tessent patterns -ijtag, setup
  set_context patterns -ijtag
  read_icl slices.icl -force -bsdl_file simple.bsdl
  set_current_design SliceTop
  set_system_mode analysis
  # Tessent patterns -ijtag, analysis
  set_ijtag_retargeting_options -tck_period 100ns
  open_pattern_set counted -no_initial_ireset
  iReset
  iRunLoop 3 -tck
  close_pattern_set
  write_patterns tessent.pdl -pdl -pattern_sets counted
  write_patterns tessent.stil -stil -pattern_sets counted
  ```

  ```sh
  icl-pattern-generation --icl slices.icl --bsdl AccessProbe simple.bsdl \
    --pdl counted.pdl --output native.pdl --stil native.stil \
    --stil_timing 100 25 75 20
  ```
- **Modeled raw-scan waits.** Use the `raw_scan_tck_idle` source with its
  companion ICL and positive wait counts for the vendor run. Compare Tessent
  exports from source and normalized PDL, then replay locally on source and
  flat ICL. Verify the next capture and the remembered scan fill after idle.
  Keep the native zero-count no-op as a separate negative vendor control.
  [Fixture](../../tests/cases/ours/pattern_generation/raw_scan_tck_idle/README.md) · [Modeled idle cycles](pattern/pattern-generation.md#tck-idle-cycles-in-modeled-raw-programs)
- **Elapsed waits with active TCK.** Compare a reset-only SliceTop pattern,
  a 250 ns elapsed wait and a three-cycle counted wait at 100 ns. In
  Tessent, declare TCK with `-pulse_always`. In native generation, set
  `--active_tck_period 100`. Check the pulse count and edge offsets after
  reset, replay the exported PDL on the original and flat ICL, and run the
  modeled rotation test to verify state changes and history.
  [Tessent and native procedure](pattern/pattern-retargeting-references.md#active-tck-during-an-elapsed-wait)
- **Elapsed waits on independent TCKs.** Compare the reset-only and elapsed STIL
  files for the independent board. Decode each clock's edges within the
  common timeplate, check each rotating register, and replay the counted PDL on
  source and flat ICL.
  [Three-TAP Tessent comparison](pattern/pattern-retargeting-references.md#elapsed-waits-on-an-independent-tck-group)
- **Pattern-set ownership in STIL.** Use the archived SliceTop inputs and
  `run.tcl` under `build/pattern-set-ownership-20261203/{carry,released,default}/`.
  Pass each workload with `--pattern_set first --no_initial_ireset --pdl first.pdl
  --pattern_set second --pdl second.pdl`. Add `--no_initial_ireset` before the
  second PDL file for the carry and released cases. For STIL, use a 100 ns
  default timeplate. Compare the held-gate rejection, target load, and reset
  boundary. Inspect the final gate value in each export. To check initial
  restoration, write and apply `core.gate=1` in the first set, then carry
  into a second set that writes and applies `core.target=5` and runs
  `iRunLoop -time 250ns`. In Tessent patterns -ijtag / analysis, close
  the second set with `close_pattern_set -network_end_state initial` and
  export both sets in order. In native PDL, add `--network_end_state initial`
  to the second set.
  [Comparison results](pattern/pattern-retargeting-references.md#pattern-lifecycle-in-stil)
- **Repeated closed TAP routes.** Use the same SliceTop ICL and AccessProbe
  BSDL. From the repository root, run the 32-set workload below with each
  generator build. Increase `count` to 128 for the larger case. Compare the
  two outputs byte for byte. Repeat with the debug ICL in place of the source
  ICL and BSDL. To compare with Tessent, run each `open_pattern_set repeat_N`
  with its default reset, execute the same three PDL commands, and use
  `close_pattern_set -network_end_state initial`. Compare the target writes,
  gate values, wait durations and restored instruction. The fixture maps two
  instructions to the same scan interface.
  [Measured workload](pattern/pattern-retargeting-references.md#repeated-closed-tap-routes)

  Scheduler checkpoints share immutable plan entries. Match scheduler state
  separately from TAP execution state because the two track reset and control
  events separately. Reuse replays the serial scans before publishing the
  stored fill and checks that the final TAP state and recorded vectors match.

  ```bash
  count=32
  work=$(mktemp -d)
  printf '%s\n' 'iWrite core.target 5' 'iApply' 'iRunLoop -time 250ns' > "$work/access.pdl"
  options=()
  for ((i=0; i<count; i++))
  do
      options+=(--pattern_set "repeat_$i" --network_end_state initial --pdl "$work/access.pdl")
  done
  model=tests/cases/ours/pattern_generation
  /usr/bin/time -f 'seconds=%e peak_rss_kib=%M' \
      build/icl-pattern-generation --icl "$model/resources/slices.icl" \
      --bsdl AccessProbe "$model/access_link/simple.bsdl" "${options[@]}" \
      --output "$work/out.pdl" --stil "$work/out.stil" \
      --stil_timing 100 25 75 20 --debug
  ```
- **Mixed instruction preparation and raw data.** Run
  `python3 tests/src/pattern/test_raw_tap_dr_scan.py build/icl-pattern-generation`
  and repeat with the static executable. The shared queue guard checks that
  all ordinary operands resolve to the bound instruction register and that
  the last writes cover it with known bits. Generation and modeled readback
  apply the instruction before resolving the data route. STIL also checks
  that preparation produced one instruction scan. Compare the grouped and
  split forms and replay the Tessent export with `--physical_pdl`.
  [Comparison inputs and procedure](pattern/pattern-retargeting-references.md#ordinary-instruction-preparation-and-raw-data-scan-in-one-apply)
- **Serial TAP cascades.** Run `test_raw_board_tap.py` with both generator
  builds. Compare source, flat and generated outputs and decode cared bits
  by TDO pin name. Check which clocks pulse on midpoint and final-return
  scans. Decode one common-period scan with unequal offsets and check each
  clock edge and return strobe. For negative controls, change a cared bit,
  make one downstream rise coincide with its predecessor's fall, or give
  two active clocks different periods. The previous outputs must survive.
  [Tessent procedure and results](pattern/pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)
- **Fixed mux callback routes.** Run
  `test_downstream_write_callbacks.py` with each generator build. Compare
  automatic and explicit callback requests on literal and wired selectors.
  Check the invocation count, argument bits, and modeled endpoint on
  source, flat ICL, and generated replay. Change a wildcarded input
  during the callback. Check coverage across overlapping codes in one row
  and across rows with the same source. Remove a code or change the polarity
  or order of a compatible row's bits, and use a callback that raises an
  error if invoked. Check that the previous outputs survive.
  For rows that share only part of the source, verify a PDL write slice and
  a sliced ICL `WriteDataSource`. Check the callback argument and observe the
  endpoint with its unrequested bits initialized.
  Compare a full-word mask with the write slice. After queuing the masked
  write and before applying it, call `iGetReadData` on a previously completed
  endpoint read. Then verify the new value and the native fill of an independent
  port. Include a callback that applies a read before resetting the caller's
  pending write.
  For a selector forwarded through child `DataOutPort` connections, compare
  against its equivalent literal selector. Check inversion and range direction.
  Use an output with a disabled enable and a runtime input as negative controls.
  [IEEE selector test](pattern/pattern-retargeting-references.md#forwarded-child-selector-test)
  [Literal comparison](pattern/pattern-retargeting-references.md#fixed-data-mux-write-callback-comparison) · [Wired comparison](pattern/pattern-retargeting-references.md#wired-data-mux-selector-comparison) · [Partially decoded comparison](pattern/pattern-retargeting-references.md#partially-decoded-data-mux-selector-comparison) · [Multiple-code comparison](pattern/pattern-retargeting-references.md#multiple-codes-in-a-data-mux-row) · [Identical-source row comparison](pattern/pattern-retargeting-references.md#data-mux-rows-with-identical-sources) · [Slice comparison](pattern/pattern-retargeting-references.md#data-mux-slices-with-shared-callback-bits) · [Mask comparison](pattern/pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)
- **Shared tester TDI.** Use the same raw program on the separate-input
  and shared-input boards and compare cared bits by selected interface.
  Check the pulse clocks and timeplates and then repeat on flat ICL.
  Run the peer-reset and active-low Test-Logic-Reset controls in both builds.
  [Comparison procedure](pattern/pattern-retargeting-references.md#shared-tester-tdi-comparison)
- **Shared tester TMS.** Repeat the independent-board comparison with the
  TMS pins joined, first with separate TDI and then with common TDI. Check
  each controller's mode at its own rising edge and all selected TDO strobes.
  [Comparison procedure](pattern/pattern-retargeting-references.md#shared-tester-tms-comparison)
- **Child-block skipping and alias boundaries.** In Tessent setup, apply
  `read_icl -skip_child_blocks` to the selected ICL loads in their original
  order. Compare the retained module definitions and confirm that a separately
  loaded child binds to the retained parent. For aliases, compare a legal child
  output alias, an alias of a child register used by PDL, and a hardware consumer
  of that wrapper. Record the rejection stage for each tool. The Tessent Shell
  Reference Manual v2023.4 gives the option in `Command_ReadIcl_idb38248e2.html`
  and the pragma in `Command_ReadDesign_id931fa10b.html`.
  [Native child-block test](../../tests/src/pattern/test_icl_pattern_generation_main.py) · [Child-block usage](../../README.md#generate-pdl-patterns) · [Alias comparison](pattern/pattern-generation.md#alias-instance-boundaries)
- **Decimal constant width.** Run `make pattern-expression-check` and
  compare the adjacent inputs with Python's arbitrary-precision integers.
  `python3 -c 'print((10**315652).bit_length(), (10**315653).bit_length())'`
  reports 1,048,574 and 1,048,577 bits. The native test checks the first
  value and rejects the second at the 1,048,576-bit cap.
  [Native expression test](../../tests/src/pattern/pattern_expression_test.cc)
- **Independent timing checks.** Decode STIL vector repeats and apply the
  resulting pin events to the controller RTL and the source and flat ICL
  models. Check state at both clock edges and change a cared comparison to
  confirm the replay detects it. [Timed RTL procedure](pattern/pattern-generation.md#timed-rtl-reference-for-independent-taps) · [STIL compiler and fixture](pattern/pattern-generation.md#stil-vectors-for-independent-tck-rates)
- **Independent stationary waits.** After the scheduler verifies scan
  ownership and TCK isolation, it checks one rising and one falling phase
  on a trial copy. Both phases must retain modeled state and held values
  apart from the clock levels. Run the independent TAP history and raw
  board STIL tests to verify source, flat, and generated replay. The
  changing-peer and coupled-clock cases check output preservation.
  [Clock-low wait comparison](pattern/pattern-retargeting-references.md#clock-low-elapsed-waits-on-independent-tcks)
- **Timed active waits.** Resolve the CLI timeplates
  to root TCK node IDs after elaboration. Generation, named phases and
  modeled readback pass this profile through `SystemClocks::WaitActiveTck`.
  The decimal duration parser rounds the minimum up to whole nanoseconds.
  `RoundTimedTckWait` uses GCD reductions to compute the common cycle
  boundary and checks the shared period and duration for overflow. `TimedIdle`
  checks the rounded aggregate pulse budget before creating events, then
  advances a trial TAP execution by timestamp. Falling edges precede
  rising edges at shared timestamps. The scheduler checks reserved values
  across every transition. STIL emits the resulting fixed clock levels
  over each interval. Commit the trial and emit the original elapsed
  command after a successful wait. Independent TAPs with one effective
  period retain counted replay. Capture coupling selects timed replay
  when the caller provides per-pin profiles, including at a common period.
  [Reproduction, model checks and vendor comparison](pattern/pattern-retargeting-references.md#unequal-period-elapsed-wait)
- **Capture-coupled waits.** For timestamped waits, check that the root
  clock domains separate after removing scan-register `CaptureSource`
  edges from the dependency graph. Restore those edges to identify groups
  of coupled clocks. For coincident edges within a group, replay each
  ordering from the state before that timestamp and compare with grouped
  replay. Include reset and control events from that timestamp in the
  comparison and check reservations after each transition. The wait
  budget counts pulses and extra trial edge evaluations. Check the cost
  before enumerating the orders. Counted waits in physical PDL or STIL
  modes, clock-low waits, and retimed concurrent STIL scans retain strict
  clock isolation checks.
  [Edge-order checks and vendor comparison](pattern/pattern-retargeting-references.md#capture-coupled-elapsed-waits)
- **Simultaneous IR and DR applies.** Mixed `-together` groups select the
  phase for each TAP. The IR path starts with TMS `1100` and the DR path
  uses `0100` to align capture and the final update edge. Track the IR
  TAPs in `ScanStep` and check actual capture, ownership, and held state
  during concrete replay. TAPs sharing TMS need the same phase choices.
  [Operation and vendor comparison](pattern/pattern-generation.md#independent-ir-and-dr-phases-across-taps)
- **Derived scan clocks.** Export the held source from
  `ModeledScanReadback.held_register_clock_source("1'b0")` in the standalone
  replay test. The Tessent patterns -ijtag setup check reads the ICL and
  selects `Chains`. Remove the unused `ClockForward` module, `ClockMux gate`,
  and `forwarded` instance to isolate the derived connection diagnostic.
  For an independent edge check, drive the parent update value through
  `8, 0, 8, 0, 8, 0`. Hold `6` at the first rising child edge, change
  it to `12` before the first falling edge, and then to `10x0` before the
  third rising edge. The child starting at `3` observes `0011` before the
  first falling edge, then `0110`, `1100`, and `10x0` after the falls.
  [Held capture comparison](pattern/pattern-retargeting-references.md#held-capture-data-on-a-derived-scan-clock) · [Independent root reset comparison](pattern/pattern-retargeting-references.md#derived-tck-with-a-root-reset)

The coverage gate currently requires 100% lines and 90% raw branches and is not
met by the last recorded run. Full rule coverage does not prove that all actions
or error branches have executed. See [verification](../tests/src/icl/icl-verification.md) for the
measurement scope and remaining gaps. Generated Bison/Flex implementation code
is excluded; handwritten `.l`/`.yy` logic and C++ headers remain in scope.

Run full regression and coverage sequentially because their fixture-generation
paths overlap. The [generator verification](pattern/pattern-generation.md#current-verification)
describes the checks for pattern behavior.

Coverage reports are stored under `.worktrees/coverage/` (ignored by Git).
Instrumented binaries and counters remain in `build/cov/`. `make coverage`
moves gcov's output into the report folder before applying the strict gate;
`make clean` removes both locations. To reread existing reports without rerunning
the tests, use `cd .worktrees/coverage && python3 ../../tests/coverage.py`.
Only that coverage subdirectory is removed by `make clean`; sibling checkouts
and archived reports are retained.

The reader requires reports for its source inventory and includes additional
emitted header reports whose gcov source paths resolve to the project's
`src/` files. This includes inline code in the readback queue and graph helpers.

For focused checks:

```sh
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block enum
python3 tests/golden_test.py --binary build/icl-format --server build/icl-lsp
python3 tests/golden_test.py --language pdl --case 'nested*' --server build/pdl-lsp
python3 tests/src/icl/test_icl_lsp.py --binary build/icl-lsp
python3 tests/src/icl/test_icl_protocol.py --binary build/icl-lsp
```

Use [testing practices](../tests/icl-testing-practices.md) and the existing runners when
adding cases. New test scripts belong under `tests/`, mirroring the tested source
path. Cases belong under `tests/cases/`, grouped by provenance and grammar block.
Maintain positive, negative, nested, boundary and malformed-input coverage.
Do not weaken an expectation merely because a reference parser accepts it.

See [the Verilator comparison](../tests/verilator-testing-practices.md) for the adopted
golden/scenario practices and architecture decisions. Expected files are reviewed
test specifications. `--update` is an explicit maintenance operation and is never
used by regression; inspect its diff before accepting a formatting change.
See [formatter self-tests](../tests/golden/formatter-self-tests.md) for the exact first/second
pass contract, explicit baseline updates and their limitations.

The duplicate audit compares exact file bytes and namespace-aware module
identities. Whole-file formatting variants and complete examples can require
repeated module definitions; each retained group needs a specific reason and
exact occurrence hashes. Follow [the deduplication record](../../tests/cases/CORPUS_DEDUPLICATION.md)
when updating canonical paths or source manifests.

### Audit the default model corpus

Run `make model-corpus-check` from the repository root. The audit builds a
parser inventory, elaborates each accepted module with its default inputs,
serializes it to flat ICL, reloads it, and checks for canonical output.
Inspect `build/model_source_audit.json` for the per-module stage and
diagnostic. The audit writes `ok: false` when it starts and records success
only after both inventory steps pass. If another requested target fails
before the audit starts, Make may leave the previous report on disk.
A default elaboration failure occurs before flat serialization.

You can combine the audit with other build or test targets in one parallel
Make invocation. Make compiles the parser and model objects shared by the
audit and generator once.

```sh
make -j4 corpuscheck syntaxcheck build/icl-pattern-generation-static
```

The cascaded one-hot example shows how to isolate a fixture declaration
error by comparing the exact source with a single change to the supplied
register and rerunning the inventory.
[Cascaded one-hot model comparison](pattern/pattern-retargeting-references.md#ieee-cascaded-one-hot-model)

For [shared serial returns](pattern/pattern-generation.md#shared-midpoint-and-final-returns),
`RawTemplate` follows each enabled contributor upstream through scalar
forwarding ports and aliases. Stop at storage or another group. Record each
enabled output once, reusing the cached terminal for shared wiring.
Only the outer Enable participates in contributor selection. `RawRoute`
checks all traversed Enables against the held state and records the actual
outputs for child access. A disabled intermediate output invalidates a
selected path but can remain disabled during bypass.

Run [the midpoint history test](../../tests/src/pattern/test_dynamic_child_prefix.py)
to compare seven physical returns with the final ordinary register reads,
then switch back to the midpoint with an ordinary grouped write. The masked
comparison counts one mismatch and clears status once. The
[root scan tests](../../tests/src/pattern/test_modeled_root_scan.py)
check disabled and unknown intermediate outputs, invalid selections and
`-stable` across a length change. Both suites run with each generator build.

When qualifying a callback declaration, run the model audit and the
`test_ieee_callback_example_replays_connected_endpoint` method in
`tests/src/pattern/test_modeled_data_readback.py` with each generator
binary. It checks procedure dispatch and actual endpoint notes through
source, flat and generated replay. The final comparison expects `0x3c`
and records the actual `0x3d` with one miscompare.
[Callback comparison](pattern/pattern-retargeting-references.md#ieee-callback-register-comparison)

The instance example checks canonical replay of three wired client
interfaces and their broadcast declarations. Use the isolated vendor
variants to distinguish port membership, black-box load requirements
and namespace support.
[Instance and interface comparison](pattern/pattern-retargeting-references.md#ieee-instance-and-client-interface-example)

The generator and TAP network elaborator keep the lookup explicitly
qualified after each top selection. The canonical name still determines
artifact names and PDL module binding. The CLI regression loads the two
IEEE namespace files together and checks `::ex1`, `ex1ns::ex1`, and
ambiguous `ex1`, including generated replay and output retention.
[Namespace comparison](pattern/pattern-retargeting-references.md#qualified-root-module-selection)

A standard TAP link that still references a child instance stops at
`serialize` in the default audit. Keep that result separate from configured
replay. The generator calls `ElaborateTapNetwork` with the source hierarchy
and BSDL before `SerializeIcl` writes the bound model. The replay test runs
source and generated PDL against both the source hierarchy and the bound
flat model. Its failure cases assert that missing BSDL, missing child
instances and missing reset wiring preserve previous PDL and flat ICL.

```sh
make pattern-flatten-check pattern-flatten-static-check
make model-corpus-check
python3 tests/src/pattern/test_tap_pdl_replay.py build/icl-pattern-generation
python3 tests/src/pattern/test_tap_pdl_replay.py build/icl-pattern-generation-static
```

For BSDL defaults and built-in data registers, run the focused check with
each generator binary.

```sh
python3 tests/src/pattern/test_raw_tap_builtin_dr.py build/icl-pattern-generation
python3 tests/src/pattern/test_raw_tap_builtin_dr.py build/icl-pattern-generation-static
```

[Modeled BSDL forms and Tessent results](pattern/pattern-model-coverage.md#bsdl-and-tap-behavior)

The WarpTAP comparison isolates a rejected scan source and tests it in
both register range directions.
[Current corpus results](pattern/remaining-work.md) · [Configured TAP regression](../../tests/src/pattern/test_tap_pdl_replay.py) · [WarpTAP scan endpoint comparison](pattern/pattern-retargeting-references.md#warptap-scan-output-endpoints)

## Editor and protocol development

The real editor check is separate because Vim/Neovim and coc.nvim are not build
dependencies. `tests/setup_coc.sh` can prepare a test environment; inspect its
downloads and installation steps before running it. For an existing installation:

```sh
make coccheck COC_VIM=/path/to/vim COC_PLUGIN=/path/to/coc.nvim
```

Keep editor checks isolated from personal configuration. The tested Vim/coc
setup and the untested optional CLI adapter are distinguished in the verification
report. Vim's `.icl` association must be overridden with `setlocal filetype=icl`;
`setfiletype` alone may leave the file classified as Clean. coc.nvim forwards the
buffer's indentation setting to LSP formatting.

Both servers advertise full-document synchronization. They ignore ranged
change notifications without advancing the document version. Workspace discovery excludes
hidden and build directories and does not follow symlink directories. Open
documents override disk content; watched file events update unopened documents.
Completed statements in an incomplete module can remain useful for completion,
but stale symbols from a previous document version must not survive an update.
The workspace indexes ICL members by document, module, and name on reindex.
Use the reference-lookup benchmark to check lookup time, stale member removal,
and duplicate-member ambiguity after changes to the index.

```sh
python3 tests/src/pdl/test_pdl_document.py --server build/pdl-lsp --benchmark
```

The benchmark measures lookup over one ICL module with many ports and one PDL
file with matching reads. The regression checks the two-second query budget at
32,000 objects. Parsing and editor startup are outside the measured query.

Canonical filesystem identities deduplicate disk declarations. Each client URI
retains its own buffer version and text. Queries use the requesting URI's overlay
when aliases have different unsaved text. Closing an alias restores another
overlay or reads the current disk target. Watched changes remove stale entries
for deleted or retargeted aliases. Invalid UTF-8 is rejected before disk indexing.

Procedure identities keep their binding, namespace and name in distinct key
fields. Runs of two or more colons act as Tcl namespace separators. A single
colon remains part of the name. PDL object lookup excludes enum labels.
Known `namespace eval` bodies have namespace variable scope, while
substitutions in the caller use its frame. Static `global` binds qualified names
and array bases. Relative Tcl calls may fall back to global names. Unknown
namespace or dynamic command words remain unresolved. Supported global Tcl
builtins such as `::proc` retain their spelling and use the same syntax checks.

The shared position index stores UTF-16 prefix counts at 256-byte checkpoints.
Position lookup examines only the remainder of the checkpoint span. Reference
tests cover multibyte characters, stale edits and long lines without measuring
parse time as part of lookup.

Protocol limits are currently 8192-byte headers, 64 MiB payloads and JSON nesting
of 256. Invalid framing terminates the stream; malformed JSON in a valid frame
must not consume the next frame. Unsupported requests return `-32601`; unknown
notifications are ignored. Keep diagnostics off protocol stdout.

## Source distribution and generated output

### Local workspace layout

Finish each task by committing its verified changes on the task branch and
merging into the appropriate integration branch, normally `master`. Delete the
merged task branch with `git branch -d`; do not accumulate completed branches.
Before worktree cleanup, preserve any uncommitted drafts and move continuing
work onto its active task branch. Retain only branches needed for unfinished work.

Use `.worktrees/` as the single ignored location for local Git worktrees and
retained reports. Local contents may include:

| Path | Role |
|---|---|
| `.worktrees/icl-conformance/` | Registered detached Git checkout; inspect with `git worktree list`. |
| `.worktrees/coverage/` | Generated gcov reports; recreated by `make coverage`. |
| `.worktrees/<report>/` | Local report directory without a Git worktree registration. |

These local contents are not required to build or install the tools and are
not included in a clone. Git worktrees are identified by Git's registration,
not merely by being inside `.worktrees/`. Use `git worktree move` when relocating
a registered checkout; use ordinary file moves for report directories.

### Source archives and installation

```sh
make dist
```

This writes `build/dist/icl-format-1.0.0.tar.gz`. The current Makefile package
identifier remains `icl-format`; the Git repository is `icl_toolsets`.
The archive contains generated parser/scanner sources and a `.prebuilt` marker,
so a recipient can build with the C++ compiler and Make without Bison/Flex.
The archive also includes `docs/`, the test sources and fixture provenance.

Generated parser/scanner files, binaries, archives, coverage reports, caches,
graphs and generated stress fixtures must stay out of Git. Imported vendor ICL
and reviewed test expectations/provenance are maintained test inputs. Keep
temporary extraction and analysis output under ignored `build/`.

`make install-dynamic` and `make install-static` install all five tools using the
same command names and write an installation manifest. They print one `icl`
and one `pdl` language-server entry, each supplying diagnostics, navigation and
shared-engine formatting, plus standalone CLI usage. The optional external CLI
adapter has a [coc.nvim configuration](../vim-icl-pdl-modern/doc/coc-cli.json).
Exercise the installed executable paths during installation verification.

## Code navigation and quality

Use an available CodeGraph index to discover callers, dependencies and existing
helpers. Treat current source as authoritative when an index is stale or absent;
fall back to targeted searches. `make codegraph` produces `.codegraph/` outputs:
Python helper graphs, compiler-generated C++ header dependencies and rendered
dependency graphs. Those files are generated aids and are not source code.

Follow the required [Google coding style](coding-style.md), including names,
headers, class interfaces and layout. Run `make formatcheck` and
`make namingcheck` alongside the relevant functional checks. Prefer
existing shared code and the standard library. Remove redundant or dead code
without removing error handling or required tests. Avoid speculative abstractions.
For performance changes, measure representative merged ICL and larger/deeper
inputs with command, toolchain, input size, wall time and peak memory recorded.
Do not claim a speedup from code inspection alone.

### Check scheduler C++17 portability

After generating the parser headers in `build/gen`, run the Clang syntax
check from the repository root. The extension warning catches C++20-only
code that otherwise compiles with `-std=c++17`. Use the include directory
for the Z3 headers selected by your build.

```sh
clang++ -std=c++17 -fsyntax-only -Werror=c++20-extensions \
  -Isrc -Ibuild/gen -isystem build/deps/z3-4.13.3/include \
  src/pattern/pattern_scheduler.cc
```

## Formatter I/O and parser regression checks

The common formatter CLI reads files and stdin through checked stream reads.
File output uses a unique sibling temporary file, checked writes, metadata
updates, sync and close, then rename. A failure before replacement leaves the
destination unchanged. Existing symlinks retain their link and resolve to the
target; dangling output symlinks are rejected. Replacement preserves ownership
and ordinary permission bits, but does not preserve extended attributes or ACLs.
Other hard links retain the previous inode. Directory sync and concurrent
external changes are outside this replacement guarantee.

Run the focused checks for both languages with:

```sh
python3 tests/src/test_format_cli.py --icl build/icl-format --pdl build/pdl-format
python3 tests/src/icl/test_icl_semantics.py --binary build/icl-format --benchmark
```

The CLI suite injects write failures with a child-only file-size limit. These
children set `GCOV_PREFIX=/dev/null` because the same limit would truncate gcov
counter files. Their exit-time coverage counters are deliberately excluded;
their functional assertions still run. Normal I/O cases contribute counters
when run against instrumented binaries.

ICL name uses retain token-index spans into the shared parsed document instead
of copying each dotted path prefix. Comparison operand source spans come from
the grammar, preserving enum context through parentheses, subscripts and unary
operators. PDL declarations reuse a variable identity within the same owner,
namespace and name; subsequent assignments are references to that identity.

The path benchmark runs 500, 1000, 2000, and 4000 repeated dotted components.
Its wall time includes process startup. A separate regression runs the
4000-component case under a 128 MiB address-space limit.
