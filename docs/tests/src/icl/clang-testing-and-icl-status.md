# Clang testing practices for ICL

## What Clang actually establishes

Neither clang-format nor clangd proves that every possible C++ program is handled
correctly. Clang tracks standard features and defect reports, tests representative
and problematic inputs, and fixes newly discovered failures. Its
[C++ status tables](https://clang.llvm.org/cxx_status.html) distinguish supported,
partial and unsupported features by language mode/release. A test-suite pass is
not a proof of language completeness.

The two tools also have different responsibilities:

- **clangd** builds on Clang's parser, AST and diagnostic machinery. Its own tests
  cover editor features, marked source positions/ranges, unsaved-buffer behavior
  and LSP transport. See the [architecture and testing walkthrough](https://clangd.llvm.org/design/code).
- **clang-format** uses formatting-oriented token/line analysis and cannot replace
  compiler validation. It checks expected output, stability on already formatted
  input, whitespace perturbations and incomplete input. See
  [FormatTestBase.h](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/unittests/Format/FormatTestBase.h)
  and [UnwrappedLineParser.h](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/lib/Format/UnwrappedLineParser.h).
- **Clang diagnostics** are tested with small inputs annotated with expected
  errors/warnings, including their text and locations; missing, extra or misplaced
  diagnostics fail verification. See the
  [diagnostic verifier documentation](https://clang.llvm.org/docs/InternalsManual.html#verifying-diagnostics).
- **LLVM testing** combines unit tests, targeted regression cases and broader
  program suites. Its [testing guide](https://llvm.org/docs/TestingGuide.html)
  describes lit/FileCheck and test organization. Clang also has
  [coverage-guided fuzzers](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/tools/clang-fuzzer/README.txt)
  for malformed inputs and more structured generated programs.

These are transferable methods, not a requirement to adopt LLVM's build system
or add lit/googletest to this small C++/Python project. This repository continues
to share one parser and AST between its formatter and LSP as required.

## Mapping to this repository

| Method | Existing or added evidence | What it does not establish |
|---|---|---|
| Standard-feature inventory | Normative block review, 26 port kinds, pinned Honza keyword and 268-production mapping | That an implementation branch is correct in every combination |
| Positive/negative regression tests | Classified conformance manifest; first-error LSP range/version tests | Every malformed program or every diagnostic message |
| Formatter output/stability checks | Golden files, content preservation, reparse/idempotence, whitespace properties | Hardware connectivity or PDL behavior |
| Shared compiler frontend for LSP | Shared parsed document/AST; every manifest case sent through live edits | Full clangd-equivalent semantic analysis or multi-error recovery |
| Context variation | New 92-name × 58-context matrix plus malformed-name controls | Exhaustive combinations of every ICL construct |
| Independent implementation comparison | Real Honza ANTLR parser, with token exhaustion and lexer errors checked | The reference is not a normative oracle |
| Fuzzing and coverage | Deterministic mutation fuzzing, 334/334 reductions and 119/119 scanner rules | Current mutation fuzzing is not libFuzzer-style coverage guided; rule reachability is not branch coverage |

## Identifier context check

`make keywordcheck` takes 58 maintained templates in
`tests/cases/ours/keyword_contexts/` and substitutes 92 independently maintained
legal scalar names, including all 75 word spellings in the pinned comparison.
It also tries four malformed scalar spellings from IEEE examples. Expected
acceptance follows **IEEE 1687-2014 §6.3.3(b), printed 60/PDF 74**, which permits
keywords as identifiers, and **§6.3.10, printed 65–68/PDF 79–82**.

Every port declaration is included. Other contexts cover module/namespace names,
parameters and references, enum names/members, attributes, registers, muxes,
logic operands, aliases, instance module/namespace references, hierarchical
references, scan interfaces/chains, one-hot groups, and callback names. Context
seeds are syntax examples; they do not claim complete referenced hardware or PDL
models. No PDL lexer, grammar or shared token definitions were introduced.

This adapts the compiler practice of testing the same permitted construct in
multiple contexts. It is not claimed that LLVM uses this exact ICL matrix.
The runner uses batches of 64 files and one persistent LSP process. It checks
individual acceptance, CLI content preservation/reparse/idempotence, versioned
LSP acceptance, exact formatting text/ranges, and no edits on invalid input.
Each template is formatted once; renaming its identifiers derives the expected
formatted output for the matrix. This cross-checks the two frontends without
starting a CLI subprocess for every generated case.
Generated inputs/results stay under ignored `tests/generated/ours/keyword_contexts/`.

The initial run identified a wrong negative expectation: in a callback procedure
slot, `A$suffix` is procedure `A` plus a parameter argument, not one scalar name.
The complete statement is allowed by §6.4.9, printed 118/PDF 132, and the lexical
separation rules. The expectation was corrected after reading that production;
the parser was not weakened. The corpus audit also caught an identical module
in two new templates; the module-name template was reduced to an empty module,
preserving its purpose without adding a duplicate exemption.

The runner compares complete byte-for-byte formatter output. On the LSP side it
also checks the full-document replacement range. The
[ICL verification guide](icl-verification.md) covers reproduction and the
independent Honza ANTLR comparison.
