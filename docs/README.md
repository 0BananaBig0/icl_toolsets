# icl_toolsets documentation

The [main README](../README.md) is the user guide: installation, command-line
usage, editor setup, supported features and practical limitations.

The manuals follow the repository layout. [Source docs](src/) describe the
programs, [test docs](tests/) cover reproduction and acceptance, and
[Vim plugin docs](vim-icl-pdl-modern/) cover editor integration and configuration.

## Development and acceptance

| Document | Purpose |
|---|---|
| [Project requirements](requirements.md) | Current product, architecture, quality, testing and delivery requirements. |
| [Pattern-generation user guide](src/pattern/pattern-generation.md) | Build, command support, runnable serial/TAP/alias examples, replay checks, output safety and remaining requirements. |
| [Pattern-generation design](superpowers/specs/2026-10-25-icl-pattern-generation-design.md) | Project scope and architecture. |
| [Pattern-generation model coverage](src/pattern/pattern-model-coverage.md) | Current model/runtime/scheduler support, remaining gaps and dated implementation evidence. |
| [Retargeting comparisons](src/pattern/pattern-retargeting-references.md) | Tessent and independent-model procedures, fixtures and results. |
| [Tessent-qualified standards](tests/tessent-goldens.md) | Current directional acceptance policy, certified cases, formatter/testbench qualification and offline checks. |
| [Tessent oracle history](tests/tessent-oracle.md) | Earlier independent-source comparisons, BSDL contract, corpus accounting and retained remote evidence. |
| [Combined language/editor audit](tests/combined-language-audit.md) | Sequential ICL/PDL block revalidation, upstream comparison, highlighting fix and verification. |
| [PDL tools](src/pdl/pdl-tools.md) | Separate Tcl/PDL architecture, static dependency build, analysis limits and verification. |
| [PDL block review](tests/src/pdl/pdl-block-review.md) | IEEE clauses 7–8, PDL fixtures, upstream comparison and syntax-review evidence. |
| [Developer guide](src/development.md) | Shared pipeline, source layout, build/test commands, `.worktrees/` layout and contribution practices. |
| [Coding style](src/coding-style.md) | Required Google C++ naming/layout, generator exceptions and Makefile conventions. |
| [ICL conformance review](src/icl/icl-conformance-review.md) | Block-by-block IEEE/vendor evidence and compatibility decisions. |
| [Honza parser comparison](tests/src/icl/honza-icl-comparison.md) | Keyword, grammar, matching and test-case comparison with the reference repository. |
| [Independent syntax checks](tests/src/icl/icl-syntax-properties.md) | IEEE-derived metamorphic acceptance checks and live diagnostic verification. |
| [Clang methods and ICL status](tests/src/icl/clang-testing-and-icl-status.md) | LLVM comparison, systematic identifier contexts and fresh reference-parser results. |
| [Testing practices](tests/icl-testing-practices.md) | Public parser, formatter, LSP, Flex and Bison practices used here. |
| [Formatter self-tests](tests/golden/formatter-self-tests.md) | Two-pass stability, saved expected outputs, CLI/LSP agreement and explicit baseline updates. |
| [Verilator testing comparison](tests/verilator-testing-practices.md) | Adopted golden/scenario practices and test-runner safeguards. |
| [Literal parameter widths](src/icl/parameter-width-validation.md) | Shared local width diagnostics, bounds and regression evidence. |
| [Verification and limits](tests/src/icl/icl-verification.md) | Dated correctness, coverage, editor and performance evidence, including unmet gates. |

## Runtime and navigation reviews

| Document | Findings and evidence |
|---|---|
| [Symbol identity and namespace scopes](src/pdl/review-symbol-identity.md) | Collision-free Tcl procedure keys, namespace variable frames and completion. |
| [CLI, namespace and source ownership](src/pdl/review-cli-namespace-copy.md) | Checked indentation arguments, namespace normalization and LSP source-copy reduction. |
| [Expressions, navigation and positions](src/icl/review-expression-navigation-position.md) | Tcl expression checks, ICL member resolution and UTF-16 lookup scaling. |
| [Encoding and qualified Tcl commands](src/pdl/review-encoding-qualified-tcl.md) | Invalid UTF-8 handling, qualified builtins and workspace URI behavior. |
| [Workspace indexing and Tcl resolution](src/icl/workspace-resolution-review.md) | File identity, open overlays, Tcl bindings and the reference-lookup benchmark. |
| [Runtime/corpus review](tests/src/runtime-corpus-review.md) | Formatter/LSP/editor fixes, corpus verification and remaining limits. |

Read each report's scope and date; the current requirements remain the acceptance
targets. Later runtime reviews supplement the language-block audits rather than
claiming a new proof of complete language conformance.

## Fixtures and editor examples

| Document | Purpose |
|---|---|
| [Test sources](../tests/cases/SOURCES.md) | Fixture provenance and source categories. |
| [EDA corpus](../tests/cases/EDA_CORPUS.md) | Tessent/Synopsys SLM collection and source-to-module mappings. |
| [Corpus deduplication](../tests/cases/CORPUS_DEDUPLICATION.md) | Latest corpus consolidation, canonical references and retained test variants. |
| [coc.nvim LSP settings](vim-icl-pdl-modern/doc/coc-lsp.json) | Recommended editor configuration. |
| [coc.nvim CLI formatter settings](vim-icl-pdl-modern/doc/coc-cli.json) | Optional coc-diagnostic adapter. |

Source/licensing metadata remains alongside the test fixtures it describes.
Place component manuals under the matching `docs/src/`, `docs/tests/`, or
`docs/vim-icl-pdl-modern/` path. Keep project-wide requirements at the root of `docs/`.

## Verification and open work

For current generator evidence, start with the
[verification summary](src/pattern/pattern-generation.md#current-verification) and
[model ledger](src/pattern/pattern-model-coverage.md#current-evidence-and-remaining-work).
The [completion tracker](src/pattern/remaining-work.md) lists the remaining work.
They distinguish local regression, sanitizer coverage, vendor certificates and
remaining requirements. Indexed vector inputs are locally tested; the latest
vendor qualification covers computed ports, child-enable ownership and merged
observations. Neither establishes complete retargeting or hardware timing.

The [earlier Tessent comparisons](tests/tessent-oracle.md#prefixed-layout-rerun-2026-10-27)
retain differing independent-source traces under their original comparison policy.
Current acceptance uses the [directional ordered-apply policy](tests/tessent-goldens.md).
Remote experiments retain the `test_icl_toolsets/test_<topic>` layout, modeled on
`test_Local_Reset`; earlier inputs and results remain evidence.
