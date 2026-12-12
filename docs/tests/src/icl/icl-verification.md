# ICL verification

The [ICL conformance guide](../../../src/icl/icl-conformance-review.md) documents
IEEE 1687-2014 Clause 6 behavior and compatibility. The
[development guide](../../../src/development.md) describes build prerequisites,
the shared parser and the LSP. Run these commands from the repository root.

Use a focused [block check](#check-a-grammar-block) while editing. For the
broader checks have Python 3.10+, Vim and Neovim available along with the
[build dependencies](../../../../README.md#build-and-install). The optional
[Honza integration](#honza-antlr-comparison) needs a reference checkout
and matching Python runtime. An unavailable comparison is unrun.

## Functional checks

```sh
make check-dynamic
make syntaxcheck keywordcheck pdl-syntaxcheck corpuscheck
make formatcheck namingcheck
```

`check-dynamic` includes parser and formatter regression, corpus inventories,
real stdio LSP diagnostics, generation and solver checks, offline Tessent replay,
grammar reachability and editor syntax checks. `make check` also builds static
tools and runs the static runtime and flatten suites. See the
[block coverage procedure](#check-a-grammar-block) for independent block
selection and the [syntax properties](icl-syntax-properties.md) for IEEE-derived
input transformations. ICL and PDL use separate expectations. The PDL frontend
has its own [static syntax checks](../pdl/pdl-syntax-oracles.md).

For a real coc.nvim session, set `COC_PLUGIN` to the installed coc.nvim checkout
and `COC_VIM` to the Vim executable. The test runs with isolated editor state.
`make nvimcheck` uses the built-in LSP client in current Neovim releases,
with isolated state and diagnostic, formatting and invalid-buffer assertions. See
[editor integration](../../../vim-icl-pdl-modern/vim-icl-pdl-modern.md) for setup and scope.

## Test design

Start with an IEEE rule or a reviewed compatibility decision. Record the
expected outcome and source in [conformance.json](../../../../tests/cases/conformance.json).
Keep the IEEE examples, vendor exports, upstream inputs and locally constructed
cases distinguishable. Use production binaries for end-to-end checks.

| Question | Evidence to collect |
|---|---|
| Does the construct parse? | Pair a positive case with one invalid variation in the same block. Check complete input consumption and the first diagnostic. Use [named corpus cases](https://tree-sitter.github.io/tree-sitter/creating-parsers/5-writing-tests.html) and [Clang-style diagnostic expectations](https://clang.llvm.org/docs/InternalsManual.html#verifying-diagnostics). |
| Does the formatter preserve the input? | Compare tokens, comments, strings, whitespace variations and the [reviewed golden output](../../golden/formatter-self-tests.md). Check stability on a second pass. A stable output can still be wrong. |
| Does the editor recover? | Send a bad edit and a correction through the [live diagnostics runner](../../../../tests/src/icl/test_icl_diagnostics.py). Check the version, UTF-16 range and removal of stale diagnostics. See [live diagnostics](icl-syntax-properties.md#live-syntax-checking) and [clangd protocol tests](https://raw.githubusercontent.com/llvm/llvm-project/main/clang-tools-extra/clangd/test/protocol.test). |
| Which paths executed? | [Flex traces](https://westes.github.io/flex/manual/Debugging-Options.html) identify matched scanner rules. [Bison traces](https://www.gnu.org/software/bison/manual/html_node/Tracing.html) identify reduced productions, including alternatives on the same line. Measure [action and branch coverage](#coverage) separately. |

Choose the test that exercises the changed layer. The
[LLVM testing guide](https://llvm.org/docs/TestingGuide.html) describes the roles
of unit tests and end-to-end regressions. For a change to a shared parser,
also exercise unsaved edits and range mapping, as illustrated in the
[clangd testing walkthrough](https://clangd.llvm.org/design/code).

The [syntax transformations](icl-syntax-properties.md) check legal variations.
The [mutation runner](../../../../tests/fuzz.py) uses deterministic mutations.
[Clang's fuzzers](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/tools/clang-fuzzer/README.txt)
use coverage feedback to explore inputs. Keep the status of each feature
separate from test counts, as in [Clang's support tables](https://clang.llvm.org/cxx_status.html).
Passing cases cannot establish exhaustive coverage or hardware connectivity.
When an independent parser disagrees, check the clause and record the
decision in the [comparison record](honza-icl-comparison.md).

## Check a grammar block

```sh
make dynamic
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block enum
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block data_out_port
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format
make gramcov
```

Begin with Enum and DataOutPort, then follow the manifest order for the other
ports, registers, signals and muxes, groups and interfaces, instances, access
links, declarations, module structure and lexical rules. Select positive and
negative cases by block. One file can cover multiple blocks. For example,
the Tessent `chip2.icl` fixture checks ScanMux, DataMux and ClockMux.

`make gramcov` attributes trace reachability to each classification in
`build/gramcov/blocks.json`. Shared dependencies such as Module headers, comments
and numeric values appear in multiple block counts. The runner uses temporary
file spooling with a 180-second per-input bound, and fails on a crash, timeout,
empty selection, empty rule table or disagreement with classified acceptance.
`--no-fail` only relaxes unreached-rule failures.

### Boundary cases

- Enum covers wide decimal/hexadecimal values, partial-nibble truncation, concatenated
  widths, nested unsigned arithmetic, parameter references, duplicates and
  mismatched widths. DataOutPort then adds ranged/hierarchical/inverted sources,
  concatenations, singleton Source/Enable/RefEnum and nested Attribute values.
- Every other port reuses the checked lexical dependencies while testing its
  own permitted body items, empty-body rules, ranges, comments and invalid
  properties. Clock-factor/Period units and polarity are independently covered.
- Registers and OneHot groups cover nested addressable versus selectable forms,
  callback arguments, value/signal/Enum alternatives and disallowed nesting.
  ScanInterface covers Chain bodies, property placement and duplicate names.
- LogicSignal composes parentheses, reductions, unary and binary operators,
  comparisons and unknown numeric arguments. Muxes combine code lists, source
  concatenations and nested index expressions. Alias permits deep hierarchy.
  Ordinary source references retain their narrower IEEE hierarchy rules.
- Instance, AccessLink, Parameter and Attribute cover namespaces, body contexts,
  forward references, cycles/type mismatches, balanced Generic payload nesting,
  comments/strings containing delimiters and malformed/unterminated forms.
- Lexical cases cover number bases, width tokens, underscores, longest-match
  boundaries, comments, strings/escapes, nonreserved keywords, CRLF, BOM and
  invalid bytes. Existing depth tests reach 200 nested parentheses, long
  expressions and unary chains. These tests establish behavior at finite depths.

See the [syntax edge fixtures](../../../../tests/cases/ours/syntax_edges/README.md)
and [parameter-width checks](../../../src/icl/parameter-width-validation.md)
for bounded defaults and forward aliases.

## Check keywords as identifiers

Run `make keywordcheck` when changing the scanner, keyword list or a grammar
context that accepts a name. IEEE 1687-2014 §6.3.3(b) and §6.3.10 allow
keywords as identifiers. The [runner](../../../../tests/src/icl/test_icl_keyword_contexts.py)
substitutes [92 legal names](../../../../tests/cases/ours/keyword_contexts/names.txt)
and four malformed spellings into 58 [context templates](../../../../tests/cases/ours/keyword_contexts/).
The legal list includes the 75 word spellings from the pinned comparison.
The templates cover port kinds, scope and module names, signals, register
and mux references, interfaces, groups and callback names.

The case `A$suffix` illustrates why the context matters. In a callback
procedure slot, IEEE 1687-2014 §6.4.9 allows procedure `A` followed by a
parameter argument. They form two tokens. Rejecting the whole statement
as a malformed scalar would encode the wrong expectation.

The runner batches 64 cases per inventory call and keeps one LSP process.
It checks CLI acceptance, content and idempotence, then compares versioned
editor diagnostics, output bytes and full-document ranges. Invalid inputs
must produce no formatting edit. Generated cases and results stay under
`tests/generated/ours/keyword_contexts/`.

## Honza ANTLR comparison

Use the revision and case adjudication in the
[Honza comparison](honza-icl-comparison.md). Install the runtime in an isolated
environment and use the same Python and reference checkout for both commands.

```sh
mkdir -p build/reference
git clone https://github.com/Honza255/icl_parser.git build/reference/honza
git -C build/reference/honza checkout --detach 333f8bc7a54964138ac14a34fde9e942c496436d
python3 -m pip install --target build/reference/python antlr4-python3-runtime==4.7.2
export PYTHONPATH="$PWD/build/reference/python"
export ICL_REF_DIR="$PWD/build/reference/honza"
python3 tests/tests/test_antlr_diff.py
python3 tests/antlr_diff.py --binary build/icl-format
```

The adapter checks lexer and parser diagnostics and requires EOF. The reference
tests require a configured checkout. The comparator returns 77 for missing
reference dependencies and 1 when the reference accepts a local rejection.
Adjudicate differences in either direction against
IEEE and `tests/cases/upstream/differential-adjudication.json`. Acceptance
differences can be intentional.

## Coverage

```sh
make gramcov
make coverage
```

`gramcov` reports the Bison productions and Flex rules executed by the maintained
corpus. `coverage` merges execution of handwritten source, including parser
actions, lexer rules and headers, with a strict 100% line and 90% branch gate.
This gate remains an [acceptance requirement](../../../requirements.md) and
has outstanding coverage gaps. Compiler-emitted cleanup and exception branches
remain in the denominator. Rule reachability measures a separate property.

On a GCC version supporting native condition coverage, use an isolated build
to inspect masking MC/DC. Count each condition group in the exact source's
`lines[].conditions` arrays. This supplements the line/branch gate.

```sh
make dynamic BUILD_DIR=build/conditions \
  CXXFLAGS='-O0 -g --coverage -fcondition-coverage' -j4
python3 tests/src/icl/test_icl_conformance.py --binary build/conditions/icl-format
python3 tests/regression.py --binary build/conditions/icl-format
mkdir -p build/conditions/reports
(cd build/conditions/reports && gcov -j -g -b -o .. ../icl_parser.o ../icl_lexer.o)
```

## Performance

Use the same compiler, build flags and inputs across measurements. The CLI
benchmark includes merged vendor files, repeated modules, long integer
expressions, large literals and forward parameter alias chains. The stdio
benchmark records document opening and cached formatting and symbol requests.
The integer regression checks scaling as term count increases. Large
decimal conversions near width boundaries retain quadratic worst-case work.

```sh
python3 tests/src/icl/benchmark_icl.py --binary build/icl-format \
  --output build/performance.json
python3 tests/src/icl/benchmark_icl_lsp.py --binary build/icl-lsp \
  --output build/performance-lsp.json
python3 tests/src/icl/test_integer_scaling.py --binary build/icl-format
```

For a controlled comparison, add `--baseline /path/to/baseline/icl-format`
to the CLI benchmark.
