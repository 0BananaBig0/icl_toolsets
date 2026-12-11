# ICL verification

The [ICL conformance guide](../../../src/icl/icl-conformance-review.md) documents
IEEE 1687-2014 Clause 6 behavior and compatibility. The
[development guide](../../../src/development.md) describes build prerequisites,
the shared parser and the LSP. Run these commands from the repository root.

## Functional checks

```sh
make check-dynamic
make syntaxcheck keywordcheck pdl-syntaxcheck corpuscheck
make formatcheck namingcheck
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block enum
```

`check-dynamic` includes parser and formatter regression, corpus inventories,
real stdio LSP diagnostics, generation and solver checks, offline Tessent replay,
grammar reachability and editor syntax checks. `make check` also builds static
tools and runs the static runtime and flatten suites. See the
[block coverage procedure](../../block-coverage-audit.md) for independent block
selection and the [syntax properties](icl-syntax-properties.md) for IEEE-derived
input transformations. ICL and PDL use separate expectations. The PDL frontend
has its own [static syntax checks](../pdl/pdl-syntax-oracles.md).

For a real coc.nvim session, set `COC_PLUGIN` to the installed coc.nvim checkout
and `COC_VIM` to the Vim executable. The test runs with isolated editor state.
`make nvimcheck` uses the built-in LSP client in current Neovim releases,
with isolated state and diagnostic, formatting and invalid-buffer assertions. See
[editor integration](../../../vim-icl-pdl-modern/vim-icl-pdl-modern.md) for setup and scope.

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
