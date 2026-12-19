# Source map

Start with a symptom or an executable. The [developer guide](development.md#where-to-make-a-change)
pairs common changes with checks. The tables below link declarations and
implementations directly. Names in the ICL, PDL and generator sections belong
to `icl`, `pdl` and `pattern` respectively, unless qualified.

| If you are investigating… | Start here | Follow the data to |
|---|---|---|
| `icl-format` output | [CLI adapter](../../src/icl/icl_format_main.cc) | [ICL parse, layout and rendering](#icl-frontend) |
| `icl-lsp` diagnostics or references | [Server adapter](../../src/icl/icl_lsp_main.cc) | `ParsedDocument` and `SemanticWorkspace` |
| `pdl-format` output | [CLI adapter](../../src/pdl/pdl_format_main.cc) | [PDL command and word tree](#pdl-frontend) |
| `pdl-lsp` completion or navigation | [Server adapter](../../src/pdl/pdl_lsp_main.cc) | `pdl::Document` and `pdl::Workspace` |
| A problem in both languages | [Shared CLI and language server](#shared-cli-and-language-server) | Option parsing, I/O, framing, positions and workspace updates |
| `icl-pattern-generation` output | [Generator entry point](../../src/pattern/icl_pattern_generation_main.cc) | [Design, runtime, scheduler and replay](#pattern-generator) |
| Highlighting with the servers stopped | [Vim runtime](#vim-runtime) | File detection, syntax rules and buffer settings |

## Shared CLI and language server

The first four executables each define a small `Language` adapter. A CLI
creates a document for a job. The server keeps a parsed document for the
current buffer and formats it again without reparsing unchanged text.

```text
file or stdin   → FormatCli::Run → Language::Format → FormatDocument
                                                          ↓
                                                FormatParsedDocument
                                                          ↑
LSP open/change → LspServer::Open → parsed document → Formatting
                                           ↘ workspace → SemanticRequest
```

| Source | Responsibility |
|---|---|
| [format_cli.h](../../src/utility/format_cli.h) | `toolsets::FormatCli` parses options in `ParseArgs`, reads each job, calls the language formatter and handles output and check mode in `Emit`. Keep language-specific formatting out of this layer. |
| [text_input.h](../../src/utility/text_input.h) | `ReadTextStream` reports read errors to callers, including a failure after a partial read. |
| [file_output.h](../../src/utility/file_output.h) | `StagedTextFile::Prepare` creates and writes a sibling temporary file. `Publish` renames it. `WriteTextFile` wraps the two steps for a single file. See [replacement guarantees](development.md#formatter-io-and-parser-regression-checks). |
| [lsp_server.h](../../src/utility/lsp_server.h) | `RunLsp` starts `LspServer`. `ReadMessage` and `WriteMessage` handle framing. `Handle` dispatches requests. `Open`, `Close` and `WatchedFiles` maintain buffer and disk versions. `PublishDiagnostics`, `Formatting` and `SemanticRequest` produce editor responses. |
| [json.h](../../src/utility/json.h) · [json.cc](../../src/utility/json.cc) | `icl::Json` represents protocol values and serialized metadata. `Parse` delegates validation of a complete value to the internal `Parser`, `Find` looks up fields and `Serialize` writes encoded text. |
| [utf8.h](../../src/utility/utf8.h) · [text_position.h](../../src/utility/text_position.h) | `Utf8SequenceLength` and `IsValidUtf8` handle encoded input. `Utf16Index::Length` counts UTF-16 units between byte offsets using checkpoints. The [server](../../src/utility/lsp_server.h) converts positions at the protocol boundary with `SourcePosition` and `SourceOffset`. |
| [strong_components.h](../../src/utility/strong_components.h) | `StrongComponents` groups mutually reachable nodes by iterative traversal. Callers supply the graph and decide how to handle cycles. |

**Example.** If both CLIs format correctly but the editor replaces the wrong
range after a non-ASCII character, follow `Formatting` into the range helpers.
Test [both servers](../../tests/src/test_lsp_server.py) with the same text.
For stale results after saving a file, check [open-buffer precedence](development.md#editor-and-protocol-development)
and `Reindex` in the affected language.

## ICL frontend

A source location passes through three coordinate systems. The parser records
a `SourceSpan`, `ParsedDocument::Range` converts it to byte offsets, and the
server converts bytes to UTF-16 positions.

Keep the owning `ParsedDocument` alive while using token indexes or node
pointers. Its `IclDriver` stores the tokens and nodes in its `AstUnit`.
Keeping a copy of the source text alone cannot preserve those nodes.

| Source | Responsibility |
|---|---|
| [icl_lexer.l](../../src/icl/icl_lexer.l) · [icl_parser.yy](../../src/icl/icl_parser.yy) | Flex recognizes tokens and scanner states. Bison reduces productions and calls the driver to build nodes and check local rules. Edit these inputs and regenerate with Make. |
| [icl_driver.h](../../src/icl/icl_driver.h) · [icl_driver.cc](../../src/icl/icl_driver.cc) | `IclDriver::Parse` runs the scanner and parser. `RecordMatch` tracks locations. `MakeStatement` and `MakeBlock` construct nodes. `CheckBlockItems` and related checks enforce declaration rules. The driver retains the first error and its location. `AstPrinter` writes a diagnostic tree dump. |
| [icl_ast.h](../../src/icl/icl_ast.h) | `AstUnit` owns the syntax nodes and tokens. `AstNode` carries a span. `AstComment` preserves comments, `AstStatement` represents a statement and `AstBlock` holds a header and body. `Accept` dispatches to `AstVisitor`. Child pointers borrow from the owning arena. |
| [icl_semantics.h](../../src/icl/icl_semantics.h) · [icl_semantics.cc](../../src/icl/icl_semantics.cc) | `ParsedDocument` owns source, driver and line indexes. `Build` records declarations and `NameUse` entries. `UseAt` locates a use. `SemanticWorkspace::Reindex` updates cross-file indexes. `Resolve`, `Implementation` and `Complete` answer queries. `SymbolRef` refers back to a document and declaration index. |
| [format_tree.h](../../src/icl/format_tree.h) · [format_tree.cc](../../src/icl/format_tree.cc) | `BuildFormatTree` uses `FormatTreeBuilder` to walk the AST. Each `FormatNode` records layout, including indentation, blank lines and trailing comments. `RenderFormatTree` converts indentation levels to spaces using the requested width. |
| [format_job.h](../../src/icl/format_job.h) · [format_job.cc](../../src/icl/format_job.cc) | `FormatDocument` constructs a `ParsedDocument`. `FormatParsedDocument` accepts an existing one. `FormatRequest` carries the options and `FormatOutcome` provides diagnostics, rendered text and `ChangedFrom`. |

The scanner has file-scope state. Serialize parses and reset that state
between documents. A layout change such as keeping a trailing comment on
the closing brace belongs in the format tree. A new legal declaration also
needs [grammar and diagnostic cases](../tests/src/icl/icl-verification.md#check-a-grammar-block).
Hardware connectivity is checked later during [elaboration](#load-and-elaborate).

## PDL frontend

The editor tools parse Tcl syntax without evaluating it. The generator
uses the same document representation before [executing PDL](#execute-pdl-and-track-accesses).
The [PDL guide](pdl/pdl-tools.md#separate-language-pipeline) explains body
recognition, parser limits and Tcl dependencies.

| Source | Responsibility |
|---|---|
| [pdl_document.h](../../src/pdl/pdl_document.h) | `Document` owns the source and tree. `Command` and `Word` retain spans and nested structure. `ParseContext` carries level and binding information. `Workspace` indexes declarations across documents. |
| [pdl_document.cc](../../src/pdl/pdl_document.cc) | `Document::Parse` recognizes commands and bodies. `Analyze` and `AnalyzeWords` check known arguments, declarations and uses. `Specs` stores command rules. `FindCommandSpec` looks them up. `Keywords` supplies completion candidates. |
| [Formatting and lookup](../../src/pdl/pdl_document.cc) | `FormatDocument` and `FormatParsedDocument` reach `Document::Format` and `Render`. `Workspace::Reindex`, `Resolve` and `Complete` use scoped identities. Dynamic names can remain unresolved. |

In both languages, a `SymbolRef` borrows the document containing the
declaration. It stores a pointer and an index. When a workspace replaces
or removes a document, rebuild the indexes with `Reindex` and resolve symbols
again before using the results.

The PDL server accepts `.pdl`, `.tcl` and `.icl`. For an ICL file the adapter
selects the ICL import path, so an instrument declaration can participate
in PDL lookup. `Document::CanFormat` prevents a PDL formatting edit on that
file. Preserve this guard when changing [cross-language navigation](../../tests/src/pdl/test_pdl_document.py).

## Pattern generator

Follow [main](../../src/pattern/icl_pattern_generation_main.cc) from `Parse`
and `ArtifactPaths::Check` to `ExecuteInput`. The standalone reset report
stops after elaboration and calls `Publish` directly. Both `Publish` and
`WriteLog` recheck aliases after creating output directories. For ordinary logical output,
`GenerateMerged` chooses a merge strategy and `Generate` lowers operations.
Physical and STIL modes have separate dispatch paths. The [pattern internals](pattern/architecture.md)
explain the conditions under which each model can be replayed.

### Load and elaborate

| Source | Responsibility |
|---|---|
| [pattern_design.h](../../src/pattern/pattern_design.h) · [implementation](../../src/pattern/pattern_design.cc) | `Design::AddIcl` registers ordered module definitions. `SelectTop` and `ResolveInstance` choose the hierarchy. Later ICL definitions can replace earlier ones. `AddBsdl` rejects duplicate BSDL entities. |
| [pattern_expression.h](../../src/pattern/pattern_expression.h) · [implementation](../../src/pattern/pattern_expression.cc) | `EvaluateConstant` and `EvaluateInteger` resolve elaboration expressions. `Constant` retains the bit representation and supports sizing and integer conversion. |
| [pattern_netlist.h](../../src/pattern/pattern_netlist.h) · [implementation](../../src/pattern/pattern_netlist.cc) | `Elaborate` calls `Elaborator::Run` to build a `Netlist` of scopes and typed `NetlistNode` objects. `AliasResolver` follows alias chains and accumulates inversion. `ResolveSignal` and `Resolve` return ordered `BitReference` values. `CheckCombinationalConnections` checks the graph. Keep node identity, index and inversion together. |
| [pattern_logic.h](../../src/pattern/pattern_logic.h) · [implementation](../../src/pattern/pattern_logic.cc) | `CompileLogic` invokes the local `Compiler` to turn resolved logic into instructions. `EvaluateLogic` computes three-valued results, including cases in which a known input determines the result despite another unknown input. |
| [pattern_address.h](../../src/pattern/pattern_address.h) · [implementation](../../src/pattern/pattern_address.cc) | `AddressResolver::Resolve` maps a target and access kind to address bits, value and enable. `ResolveEnable` follows inherited control bindings. The resolver borrows an immutable netlist. |
| [pattern_data.h](../../src/pattern/pattern_data.h) · [implementation](../../src/pattern/pattern_data.cc) | `DataRegisterPlan` orders writes and groups feedback dependencies. `DataReadRoutes` traces output and scan-capture paths and their guards. `OneHotReadResolver` determines which contributor is selected before reading it. `LocalResetStructure` traces instance resets to [writable selector pins and register bits](pattern/pattern-generation.md#local-reset-structure). `ResetWiring` caches forwarded constants and compatible mux rows. `ResetMux::Forwards` checks whether one output bit always carries the same source. |
| [pattern_flatten.h](../../src/pattern/pattern_flatten.h) · [implementation](../../src/pattern/pattern_flatten.cc) | `SerializeIcl` emits canonical flat ICL and origin metadata. `RestoreFlatOrigins` validates and restores identities on reload. Verify a second serialization and replay the same PDL. |

### Bind TAPs and scan interfaces

| Source | Responsibility |
|---|---|
| [pattern_bsdl.h](../../src/pattern/pattern_bsdl.h) · [implementation](../../src/pattern/pattern_bsdl.cc) | `ReadBsdlTap` uses `Reader` to extract a named entity into `BsdlTap`. `Context` maps byte offsets to diagnostic locations. `CanonicalBsdlName` normalizes identifiers. `StandardTapRegisters` supplies standard register associations. |
| [pattern_access_link.h](../../src/pattern/pattern_access_link.h) · [implementation](../../src/pattern/pattern_access_link.cc) | `BindAccessLinks` delegates resolution of instructions, interfaces and active signals to `Binder`. The links borrow declarations. The owning `Design` must outlive every returned `AccessLink` and remain unchanged. |
| [pattern_tap.h](../../src/pattern/pattern_tap.h) · [implementation](../../src/pattern/pattern_tap.cc) | `TapController` tracks controller states and edge actions. `TapInstructionRegister` models instruction capture, shift and selection. `BuildTapDatapathModel` uses `Builder` to construct the instruction and data paths. Client wiring comes later. |
| [pattern_tap_network.cc](../../src/pattern/pattern_tap_network.cc) | `ElaborateTapNetwork` assembles the design, access links and controller models into a `TapNetwork`. `SerialAssembler` adds scan controls and connections. `TapLanes` indexes interface membership. `BindTessentTapClients` connects instruction hosts to receivers. |
| [pattern_tessent_tap.cc](../../src/pattern/pattern_tessent_tap.cc) · [pattern_tessent_icl_tap.cc](../../src/pattern/pattern_tessent_icl_tap.cc) | `BindTessentTaps` uses supplied BSDL. `BoundaryPins` traces wrapper pins to board connections. `FindTessentIclTapInputs` identifies typed ICL candidates. `BindTessentIclTaps` binds qualifying controllers from the exported ICL structure. |
| [pattern_tap_execution.h](../../src/pattern/pattern_tap_execution.h) · [implementation](../../src/pattern/pattern_tap_execution.cc) | `TapExecution` maintains live controller and network state. `Drive` sets inputs, `RisingEdge` and `FallingEdge` advance the model and `ReadTdo` observes the return. Check clock isolation before combining lanes. |

### Execute PDL and track accesses

| Source | Responsibility |
|---|---|
| [pattern_runtime.h](../../src/pattern/pattern_runtime.h) · [implementation](../../src/pattern/pattern_runtime.cc) | `Runtime::Execute` delegates to `Runtime::Impl`, which parses each input in context and runs instrumented Tcl under limits. `Operation` retains command, origin and call stack. `CheckBoundary` rejects unclosed merges, failed callback queues and unapplied accesses. `Finish` closes the stream. |
| [pattern_values.h](../../src/pattern/pattern_values.h) · [implementation](../../src/pattern/pattern_values.cc) | `ResolvePdlTarget` and `ValidatePdlAccessTarget` interpret names and slices. `PdlDataValue` resolves enum or numeric data. `PdlNumber` and `PdlCycleCount` handle numeric operands. |
| [pattern_access_queue.h](../../src/pattern/pattern_access_queue.h) | `QueuedAccesses` indexes pending requests by bit. `Assume` updates affected references. `DiscardRedundantCallbackFills` removes superseded fills and remaps the remaining indexes. |
| [pattern_resources.h](../../src/pattern/pattern_resources.h) · [implementation](../../src/pattern/pattern_resources.cc) | `ResourceReservations` tracks ownership across call scopes with `Enter` and `Change`. `Assigned` and `AssignedScans` record protected values. `CallbackConstraints` relates holds to pending accesses. |
| [pattern_merge.h](../../src/pattern/pattern_merge.h) · [implementation](../../src/pattern/pattern_merge.cc) | `MergeOperations` calls `Merger::Run` on a finished operation stream. `Batchable` checks which calls can share applies. Origins and call stacks survive merging. A combined candidate still needs scheduling and replay. Check serial fallback when changing ordering. |
| [pattern_readback.h](../../src/pattern/pattern_readback.h) · [implementation](../../src/pattern/pattern_readback.cc) | `MakeModeledReadback` supplies callbacks to the runtime. `ModelReadback` replays operations, tracks requested bits and records comparison history. A model value can differ from the expected PDL value. No live device is sampled. |

### Schedule, replay and publish

| Source | Responsibility |
|---|---|
| [pattern_scheduler.h](../../src/pattern/pattern_scheduler.h) · [implementation](../../src/pattern/pattern_scheduler.cc) | `ScanScheduler::Apply` plans ordinary accesses. `ApplyRawScans` handles raw requests. `Idle` and `TimedIdle` advance waits. A `ScanStep` carries the replayed operation details used by generation. |
| [pattern_symbolic.h](../../src/pattern/pattern_symbolic.h) · [implementation](../../src/pattern/pattern_symbolic.cc) | `SymbolicValue` pairs Z3 bits with a known mask. `SymbolicNetwork::Value` and `Read` compute modeled expressions. `Assign` updates assignments and invalidates derived results. |
| [pattern_state.h](../../src/pattern/pattern_state.h) · [implementation](../../src/pattern/pattern_state.cc) | `NetworkState` stores driven inputs, register values and reset history. `Assume` applies a state assertion. `Clock` advances storage. `Read` uses `SignalEvaluator` to cache dependencies within an event snapshot. `Restore` copies a validated state back. |
| [pattern_clock.h](../../src/pattern/pattern_clock.h) · [implementation](../../src/pattern/pattern_clock.cc) | `SystemClocks` tracks clock programs and overrides. `CheckTimeWait` validates elapsed waits. `CheckStandaloneTck` qualifies a client clock. `ElapsedWaitCycles` rounds duration up to complete cycles. |
| [pattern_opaque.h](../../src/pattern/pattern_opaque.h) · [implementation](../../src/pattern/pattern_opaque.cc) | `LowerOpaqueScans` handles eligible standalone programs. `OpaqueScanQueue` tracks pending scans, stable fills and lengths. `ExpandOpaqueChild` identifies opaque intervals within a modeled path. |
| [pattern_stil.h](../../src/pattern/pattern_stil.h) · [implementation](../../src/pattern/pattern_stil.cc) | `TapStil` checks pin and timing constraints, captures `TapVector` rows, adds comparisons and retimes pulses. `Append` checks a complete batch before emitting rows. `Finish` returns the STIL text. |

**Trace a write.** For a queued `iWrite` followed by `iApply`, inspect
the target in the runtime operations, then the goals in `ScanScheduler::Impl`.
In `Solve`, `ResolveScanTargets` maps requests to storage,
`AddScanGoals` adds obligations and `ConstrainDataUpdates` models updates.
`ReplaySolution` checks the model against concrete events. A `ScheduleLimit`
can trigger a retry with fewer assumptions. A write held in
reset may already have the requested value without an update. Test the
actual update boundary as well as the final value. See
[apply cases](../../tests/src/pattern/test_apply_end_state.py) and
[selector and reservation tests](../../tests/src/pattern/test_dependency_scheduling.py).

The CLI prepares all requested artifacts before publishing them. A failure
during preparation leaves the previous outputs in place. Publication uses
one rename per file, so an error on a later rename can leave earlier files
updated. An error log may be written separately. The
[CLI tests](../../tests/src/pattern/test_icl_pattern_generation_main.py)
cover failures and preservation of existing artifacts.

## Vim runtime

[File detection](../../vim-icl-pdl-modern/ftdetect/icl_pdl.vim) selects the
language. The [ICL](../../vim-icl-pdl-modern/ftplugin/icl.vim) and
[PDL](../../vim-icl-pdl-modern/ftplugin/pdl.vim) filetype plugins set buffer
options. The [ICL syntax](../../vim-icl-pdl-modern/syntax/icl.vim) and
[PDL syntax](../../vim-icl-pdl-modern/syntax/pdl.vim) files implement highlighting.
PDL loads the editor's `syntax/tcl.vim` first, then adds
[PDL-specific rules](../vim-icl-pdl-modern/vim-icl-pdl-modern.md#pdl-syntax-highlighting).
ICL has its own syntax rules. Both runtimes work independently of the C++ language servers.
Use [plugin verification](../tests/vim-icl-pdl-modern/test-plugin.md) to
check loading, file types and syntax groups in both editors.
