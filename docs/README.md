# icl_toolsets manuals

Start with the [user guide](../README.md) for installation, formatting,
editor setup and pattern generation. The documentation follows the repository
layout. [Source manuals](src/) describe behavior and implementation,
[test procedures](tests/) explain how to verify it, and
[Vim plugin documentation](vim-icl-pdl-modern/) covers editor integration.

## Use the tools

| Document | Purpose |
|---|---|
| [Pattern generator](src/pattern/pattern-generation.md) | Generate patterns, model reads, rewrite reset prerequisites and export STIL. |
| [Supported pattern models](src/pattern/pattern-model-coverage.md) | Check supported model and scheduler behavior, including qualified boundaries. |
| [PDL tools](src/pdl/pdl-tools.md) | Format and analyze PDL, build the language tools and run their checks. |
| [ICL language rules](src/icl/icl-conformance-review.md) | Check local syntax and semantic rules and their IEEE and vendor references. |
| [Literal parameter widths](src/icl/parameter-width-validation.md) | Understand shared diagnostics, bounds and test inputs. |
| [Vim plugin](vim-icl-pdl-modern/vim-icl-pdl-modern.md) | Configure ICL and PDL file detection, highlighting and indentation. |

## Develop and verify

| Document | Purpose |
|---|---|
| [Project requirements](requirements.md) | Product, architecture, quality, testing and delivery requirements. |
| [Developer guide](src/development.md) | Source layout, shared pipeline, build, test and packaging. |
| [Coding style](src/coding-style.md) | C++ naming, layout and Makefile conventions. |
| [Open pattern requirements](src/pattern/remaining-work.md) | State the remaining support boundaries and acceptance conditions. |
| [Retargeting comparisons](src/pattern/pattern-retargeting-references.md) | Reproduce IEEE-based and Tessent comparisons on named fixtures. |
| [Tessent goldens](tests/tessent-goldens.md) | Directional acceptance, reviewed fixtures, formatter testbenches and offline checks. |
| [Tessent differential harness](tests/tessent-oracle.md) | Prepare reference experiments and compare retargeted PDL. |
| [ICL verification](tests/src/icl/icl-verification.md) | Run syntax, diagnostics, coverage, editor and performance checks. |
| [Honza parser comparison](tests/src/icl/honza-icl-comparison.md) | Compare keyword, grammar, matching and corpus behavior. |
| [Independent syntax checks](tests/src/icl/icl-syntax-properties.md) | Exercise IEEE-derived syntax properties and live diagnostics. |
| [PDL block checks](tests/src/pdl/pdl-block-review.md) | Verify IEEE clauses 7–8 and compare the upstream PDL grammar. |
| [PDL syntax oracles](tests/src/pdl/pdl-syntax-oracles.md) | Exercise independent acceptance, formatting and live diagnostics. |
| [Formatter self-tests](tests/golden/formatter-self-tests.md) | Verify exact output, two-pass stability and CLI/LSP agreement. |
| [Vim and Neovim verification](tests/vim-icl-pdl-modern/test-plugin.md) | Verify filetype detection, syntax, loading, and plugin packaging. |
| [Clock replay evidence](tests/src/pattern/clock-evidence-reproduction.md) | Reproduce timed replay and clock evidence. |

## Fixtures and configuration

- [Test sources](../tests/cases/SOURCES.md) and the [EDA corpus](../tests/cases/EDA_CORPUS.md) identify fixture provenance and source categories.
- The [corpus deduplication policy](../tests/cases/CORPUS_DEDUPLICATION.md) explains canonical references and reviewed variants.
- [coc.nvim LSP settings](vim-icl-pdl-modern/doc/coc-lsp.json) and [CLI adapter settings](vim-icl-pdl-modern/doc/coc-cli.json) are ready-to-copy configuration examples.

Keep source manuals under `docs/src/`, verification procedures under
`docs/tests/`, and editor documentation under `docs/vim-icl-pdl-modern/`.
Record supported behavior and its limits in the manuals. Record unfinished
capabilities as requirements with acceptance checks.
