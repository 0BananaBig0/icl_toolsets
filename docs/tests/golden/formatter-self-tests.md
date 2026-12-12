# Formatter self-tests and saved expected output

For an input file `A`, let `B = F(A)` and `C = F(B)`, using the same formatting
options each time. The tests enforce two separate properties:

1. **Idempotence:** `C == B`, compared byte for byte. The first output is the
   expectation for the second pass; no second `.expected` file is needed.
2. **Golden regression:** `B == G`, where `G` is the previously reviewed saved
   output. This detects changes across program versions, even if the new
   behavior is itself stable.

The CLI golden runner checks filename and stdin input agreement, exit status,
timeouts, and the second formatting pass. With `--server`, it also checks:

- Opening `A` reports no syntax diagnostics and formats to `B`.
- Sending `B` through `didChange` reports no syntax diagnostics and returns no
  formatting edit. This checks the editor update path as well as stability.
- Whole-document edit ranges match the source, including UTF-16 positions.

`make goldencheck`, `make check`, `make check-dynamic`, and `make coverage`
include both CLI/LSP pairs. Standalone use remains available:

```sh
make goldencheck BISON=/usr/bin/bison
python3 tests/golden_test.py --binary build/icl-format --server build/icl-lsp
python3 tests/golden_test.py --language pdl \
  --binary build/pdl-format --server build/pdl-lsp
# Focus on one group of cases:
python3 tests/golden_test.py --language pdl --case 'nested*' \
  --server build/pdl-lsp
```

There are currently 13 ICL pairs under `tests/golden/` and six PDL pairs under
`tests/cases/ours/pdl/golden/`. Inputs use `.icl` or `.pdl`; saved expected bytes
use `.expected`. Existing corpus, conformance, and property tests provide
broader idempotence checks. The golden suite intentionally pins selected layout
contracts rather than storing another copy of the entire generated corpus.

## Select cases and diagnose failures

The [shared runner](../../../tests/golden_test.py) defaults to ICL.
Quote `--case` patterns so the shell passes them unchanged. An empty selection
fails. The default ten-second timeout applies to each formatter invocation.
For slow instrumented builds, adjust it explicitly. To compare static binaries,
supply the matching server as well.

```sh
python3 tests/golden_test.py --language pdl --timeout 30
python3 tests/golden_test.py --binary build/icl-format-static --server build/icl-lsp-static
python3 tests/golden_test.py --language pdl --binary build/pdl-format-static --server build/pdl-lsp-static
```

The [PDL cases](../../../tests/cases/ours/pdl/golden/README.md) include
recursive command bodies, multiline braced data, substitutions, expansion
and adjacent comments. Check their diagnostics with the [PDL block tests](../src/pdl/pdl-block-review.md).
If a case disappears or the runner accepts a failing executable, run
[the runner self-tests](../../../tests/tests/test_golden_test.py). They
cover missing files, filters, byte mismatches, both input modes, timeouts,
process exits and update safeguards. Timeouts bound direct formatter children.

### Upstream examples

- For case selection, expected failures and explicit baseline updates, see the
  [Verilator](https://github.com/verilator/verilator) revision reviewed on 2026-10-24.
  Its [regression driver](https://github.com/verilator/verilator/blob/63685a23525c7022e17c0b4e5fea6226c42b0306/test_regress/driver.py)
  and [negative diagnostic example](https://github.com/verilator/verilator/blob/63685a23525c7022e17c0b4e5fea6226c42b0306/test_regress/t/t_lint_width_bad.py)
  illustrate the test design. Its [internals guide](https://github.com/verilator/verilator/blob/63685a23525c7022e17c0b4e5fea6226c42b0306/docs/internals.rst)
  explains how visitors separate tree traversal from node ownership.
- For layout changes, compare Clang's [line parser](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/lib/Format/UnwrappedLineParser.h),
  [formatting cases](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/unittests/Format/FormatTest.cpp)
  and [stability checks](https://raw.githubusercontent.com/llvm/llvm-project/main/clang/unittests/Format/FormatTestBase.h).
  Here the formatter and language server share the parsed document for each language.

The local runner needs neither upstream tool.

## Updating the baseline

Ordinary regression never creates or changes expected files. A missing
expectation or mismatching output is a failure. After an intentional formatting
change, review its output and independent syntax/content tests, then explicitly
update the affected expectations:

```sh
python3 tests/golden_test.py --language pdl --case 'nested*' \
  --server build/pdl-lsp --update
git diff -- tests/cases/ours/pdl/golden/
make check-dynamic BISON=/usr/bin/bison -j4
```

An update checks filename/stdin agreement, second-pass stability, and any
requested LSP checks for **all selected cases before writing any expectation**.
Validation failure leaves them unchanged. Writes are ordinary file writes;
filesystem failures during the write phase are reported but are not a
multi-file transaction. Update only after reviewing the reason for a change;
a failed comparison is not itself a reason to accept new output.

Only intentionally maintained `.expected` files belong in Git. Temporary
formatted files, logs, generated corpora, parser/scanner output and binaries
stay outside Git.

## What these checks cannot prove

A formatter that consistently deletes a declaration can still be idempotent.
Recording that bad output as a golden would preserve the bug. Keep independent
syntax acceptance/rejection, token/literal preservation, standards-based cases,
and reference comparisons. Likewise, formatting checks do not establish LSP
definition/reference/completion correctness; those have separate protocol and
semantic tests. Collected PDL is parsed and formatted, never evaluated.
