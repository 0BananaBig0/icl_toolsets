# Independent syntax properties and live diagnostics

`make syntaxcheck` applies IEEE-permitted transformations to known positive
inputs and requires continued acceptance. Expected results come from IEEE
permissions independently of the Bison and Flex source. A clean rejection of
a valid transformation fails this check.

## Normative basis and transformations

The reference is IEEE 1687-2014, printed pages 59–62 (PDF pages 73–76):
§6.3.2 tokens, §6.3.4(11–12) grouping and whitespace, §6.3.6 whitespace,
§6.3.7 comments, and §6.3.8 numeric expressions. For each eligible positive
seed, in manifest/block order, the runner:

1. Inserts a block comment and a line comment at each existing whitespace gap.
2. Replaces whitespace runs with CRLF or newline-plus-tab separators.
3. Wraps literal numeric indices/range endpoints in parentheses to depths 1, 4
   and 16, exercising recursive numeric expressions.
4. Inserts a forbidden nested block comment and requires rejection.

Quoted strings and existing comment contents are protected. Line-comment newline
termination is retained. This checks existing token boundaries; it does not claim
that comments may be inserted inside identifiers or between an apostrophe and a
base letter. Unit tests check these transformations independently of the parser.

The maintained script is `tests/src/icl/test_icl_metamorphic.py`. Generated inputs and
`results.json` stay under ignored `tests/generated/ours/metamorphic/`. The report
maps seed indices to conformance entries, including original source attribution,
and records counts, exclusions and unexpected results. The runner passes batches
of 128 paths to the existing inventory helper instead of starting a parser process
for each input. `--block enum` selects a block; unknown or empty selections fail.

## Scope and adjudication

Positive conformance seeds longer than 4096 characters, the `eda-corpus` block,
files named for Generic AccessLink payloads, and Origen `#include` examples are
excluded. This bounds generated storage and avoids applying ICL token rules to
opaque vendor payloads. Their original acceptance expectations remain covered by
the corpus and live LSP suites. Generated variants are checked for acceptance,
not formatter output equivalence.

## Live syntax checking

`tests/src/icl/test_icl_diagnostics.py` sends every classified conformance case as a
versioned edit over real stdio LSP transport. Its expected acceptance is maintained
in the manifest, rather than copied from formatter output. Dedicated fixtures
cover unexpected parser tokens, illegal characters, NUL, EOF (including the Generic AccessLink scanner state), Unicode before an
error, semantic error ranges in CRLF files, stale edits, correction, close and
reopen. The LSP retains the shared parser's first error, including byte locations,
and converts locations to UTF-16 for editor clients. Semantic errors that supply
only a line number retain a whole-line range, excluding CRLF.

Diagnostics are published on open/edit, carry the tracked document version, clear
on correction/close, and reset version tracking when reopened. Checking a valid
document no longer renders formatted text just to obtain a success status. The
shared parsed document and AST still serve both executables; no separate LSP
parser or PDL tokens were introduced.

## Reproduction and limits

```sh
make syntaxcheck BISON=/usr/bin/bison
python3 tests/src/icl/test_icl_diagnostics.py --binary build/icl-lsp
make check-dynamic formatcheck namingcheck BISON=/usr/bin/bison -j4
```

Use the [ICL verification guide](icl-verification.md) for the independent
reference, coverage and performance commands. Exact LSP checks use the shared
parser's first error and source locations. Full parameter and width
elaboration and vendor connectivity DRC remain separate requirements.
