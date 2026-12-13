# Developing icl_toolsets

This repository builds two formatters, two language servers and an experimental
pattern generator for IEEE 1687 ICL and PDL. It also ships a standalone Vim
and Neovim plugin. For installation and command-line usage, start with
the [user guide](../README.md).

## Start here

1. [Build and run a first example](src/development.md#first-build) from a checkout.
2. [Trace a request](src/architecture.md) from its executable to the classes,
   functions and data structures involved.
3. [Find where to make a change](src/development.md#where-to-make-a-change)
   and run the smallest relevant test. Use the [debugging guide](src/development.md#reproduce-and-debug)
   to narrow down a failure.
4. Check [coding style](src/coding-style.md), [C++ safety](src/development.md#c-safety-checks)
   and the [acceptance criteria](requirements.md#acceptance-evidence-map)
   before submitting a change.

## Features and limits

| Feature | Behavior and limits | Implementation | Verification |
|---|---|---|---|
| IEEE 1687-2014 validation | [Parser requirements and modes](requirements.md#ieee-1687-2014-parser-requirements) | [ICL checks](src/icl/icl-conformance-review.md#rule-by-rule-validation), [PDL checks](src/pdl/pdl-tools.md#validation-and-static-analysis-limits) | [Findings and reproductions](tests/src/ieee1687-review.md), [individual rule assessments](tests/src/ieee1687-rules.md), [remaining checks and reasons](tests/src/ieee1687-remaining.md) |
| ICL parsing and formatting | [Language rules](src/icl/icl-conformance-review.md), [parameter widths](src/icl/parameter-width-validation.md) | [Scanner, parser, AST and layout](src/architecture.md#icl-frontend) | [Grammar blocks and identifiers](tests/src/icl/icl-verification.md#check-a-grammar-block), [syntax properties](tests/src/icl/icl-syntax-properties.md) |
| PDL and Tcl formatting | [Recognized syntax and static analysis](src/pdl/pdl-tools.md) | [Command and word trees](src/architecture.md#pdl-frontend) | [Block review](tests/src/pdl/pdl-block-review.md), [syntax checks](tests/src/pdl/pdl-syntax-oracles.md) |
| Editor diagnostics, completion and navigation | [Buffer handling and protocol limits](src/development.md#editor-and-protocol-development) | [Shared server and adapters](src/architecture.md#shared-cli-and-language-server) | [CLI and LSP agreement](tests/golden/formatter-self-tests.md), [live diagnostics](tests/src/icl/icl-syntax-properties.md#live-syntax-checking) |
| PDL execution and pattern generation | [Worked example](src/pattern/pattern-generation.md#complete-serial-example), [command support](src/pattern/pattern-generation.md#command-support), [supported models](src/pattern/pattern-model-coverage.md) | [Source map](src/architecture.md#pattern-generator), [scheduling and replay](src/pattern/architecture.md) | [Model verification](tests/src/pattern/model-verification.md), [remaining requirements](src/pattern/remaining-work.md) |
| Vim and Neovim highlighting | [Plugin setup](vim-icl-pdl-modern/vim-icl-pdl-modern.md) | [Runtime scripts](src/architecture.md#vim-runtime) | [Plugin and packaging tests](tests/vim-icl-pdl-modern/test-plugin.md) |

The editor tools parse PDL without executing it. The generator executes
supported procedures against an elaborated model. A syntax check alone
cannot tell you whether a particular access is schedulable.

## Tests and release checks

- [Choose a Make target](src/development.md#build-and-test), [add a regression](src/development.md#coverage-and-test-placement)
  or [review a formatting baseline](tests/golden/formatter-self-tests.md#updating-the-baseline).
- [Measure rule and code coverage](tests/src/icl/icl-verification.md#coverage)
  and [benchmark the frontends](tests/src/icl/icl-verification.md#performance).
- [Audit the model corpus](tests/src/pattern/model-verification.md#audit-the-default-model-corpus)
  and [compare replay results](tests/src/pattern/model-verification.md#compare-with-tessent-or-an-independent-model).
- [Build a source archive](src/development.md#source-archives-and-installation)
  and review the [delivery requirements](requirements.md#build-delivery-and-documentation).

## Reference material

| Need | Reference |
|---|---|
| Product and engineering contracts | [Project requirements](requirements.md) |
| Independent syntax comparison | [Honza ANTLR parser](tests/src/icl/honza-icl-comparison.md) |
| Pattern timing, scheduling and vendor behavior | [IEEE and Tessent comparisons](src/pattern/pattern-retargeting-references.md), [archived clock reproduction](tests/src/pattern/clock-evidence-reproduction.md) |
| Vendor fixtures and new experiments | [Offline goldens](tests/tessent-goldens.md), [Tessent comparison harness](tests/tessent-oracle.md) |
| Test data ownership | [Fixture sources](../tests/cases/SOURCES.md), [EDA corpus](../tests/cases/EDA_CORPUS.md), [duplicate policy](../tests/cases/CORPUS_DEDUPLICATION.md) |
| Editor configuration | [coc.nvim language servers](vim-icl-pdl-modern/doc/coc-lsp.json), [optional CLI adapter](vim-icl-pdl-modern/doc/coc-cli.json) |
| Redistribution | [MIT license](../LICENSE), [third-party notices](third-party-notices.md), [Z3 license](licenses/Z3.txt) |

When changing a feature, update its behavior and ownership under `docs/src/`
and its verification procedure under `docs/tests/`. Keep plugin instructions
under `docs/vim-icl-pdl-modern/` and provenance beside the fixtures. Link to
the maintained procedure wherever another page needs it.
