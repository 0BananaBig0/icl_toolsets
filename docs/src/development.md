# Developer guide

Start in the repository root. The [source map](architecture.md) lists each tool's entry point, the classes it calls and the state they own. Use the [feature index](../README.md#features-and-limits) to check supported behavior before changing it.

## First build

Use a C++17 compiler, Boost.Multiprecision headers, GNU Make 4.3 or newer, Bison 3.8 or newer and Flex 2.6 or newer.
The PDL tools need Tcl 8.6 or newer development files and `pkg-config`. The generator also
needs Z3. Check [build prerequisites](../../README.md#build-and-install)
and the [Tcl build notes](pdl/pdl-tools.md#builds) for overrides.
You can run the binaries from `build/` without installing them.

```sh
make -j4 dynamic
printf 'Module Demo { ScanInPort si; }\n' | build/icl-format
make unitcheck goldencheck
```

The formatter should print a module named `Demo` containing `ScanInPort si;`.
A passing golden check means the reviewed examples match through the CLI
and language server and stay unchanged on a second pass. For an ICL-only
checkout, start with `make icl-dynamic unitcheck`. The PDL pair builds with
`make pdl-dynamic`. Full checks require Python 3.10+ and the dependencies
listed in the [verification guide](../tests/src/icl/icl-verification.md).

## Where to make a change

| Goal | Implementation steps | First check |
|---|---|---|
| Accept a new ICL construct | Check the [language rules](icl/icl-conformance-review.md). Add positive and negative cases to [the manifest](../../tests/cases/conformance.json). Update the scanner only for new tokens, the grammar for syntax and the driver for local validation. Trace new declarations into the semantic index. | [Block checks](../tests/src/icl/icl-verification.md#check-a-grammar-block), then `make syntaxcheck keywordcheck gramcov` |
| Change formatter layout | Add a minimal input and reviewed expectation. For ICL, adjust tree construction or rendering. For PDL, distinguish command bodies from braced data. Preserve comments, tokens and literal data. | [Golden tests](../tests/golden/formatter-self-tests.md) |
| Add a PDL command | Update `Specs()` and command-specific checks in [pdl_document.cc](../../src/pdl/pdl_document.cc). Test literal and dynamic arguments. If the generator must execute it, implement and test that behavior separately in `Runtime`. | `make pdlcheck`, then `make pattern-runtime-check` for execution |
| Change editor navigation | Trace the request from `LspServer::SemanticRequest` to the language workspace. Test unsaved edits, close/reopen, cross-file lookup and UTF-16 ranges. | [Protocol checks](#editor-and-protocol-development) |
| Extend the model or add a port | Track the declaration through `Design`, `Elaborate`, signal validation, `SerializeIcl` and `RestoreFlatOrigins`. Check source and flat behavior with the same PDL. | `make pattern-netlist-check pattern-flatten-check` |
| Change scheduling or readback | Identify the requested bits and reservations. Compare symbolic choices with the concrete replay, then check the generated PDL and observed values. | `make pattern-scheduler-check pattern-readback-check` and [model verification](../tests/src/pattern/model-verification.md) |
| Change Vim highlighting or indentation | Edit the [runtime](../../vim-icl-pdl-modern/) and add a focused probe alongside the existing editor tests. | [Plugin checks](../tests/vim-icl-pdl-modern/test-plugin.md) |

Keep hand-written inputs under `src/`. Edit [the grammar](../../src/icl/icl_parser.yy)
or [the scanner](../../src/icl/icl_lexer.l) and rerun `make icl-dynamic` to
regenerate files under `build/gen/`. Never edit the generated C++ there.
Use [coding style](coding-style.md) and the [project requirements](../requirements.md)
when reviewing the change.

## Reproduce and debug

Reduce the issue to a single input before running the full suite.
For example, use these checks to separate parser acceptance, formatting
and editor protocol behavior.

```sh
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block enum
python3 tests/golden_test.py --language pdl --case 'nested*' --server build/pdl-lsp
python3 tests/src/test_lsp_server.py --icl build/icl-lsp --pdl build/pdl-lsp
```

- For a parse error, inspect the first diagnostic and the offending source span.
  If only the editor range is wrong, check byte-to-UTF-16 conversion in the
  [server](architecture.md#shared-cli-and-language-server).
- For changed formatting, compare the first output to the saved expectation
  and format it again. Review the reason for any difference before an explicit
  [baseline update](../tests/golden/formatter-self-tests.md#updating-the-baseline).
- For an unexpected pattern, run the [serial example](pattern/pattern-generation.md#complete-serial-example)
  with `--debug` and inspect the flattened model in `debug/` beside the output.
  Compare matching source, flat and generated runs. A solver resource limit
  leaves reachability undecided. See [planning and replay](pattern/architecture.md#planning-and-replay).
- For memory or lifetime errors, start with the [C++ safety checks](#c-safety-checks).

## Build and test

Run commands from the repository root. Set `BISON=/path/to/bison` if the
default version is too old. Run `make check` and `make coverage` sequentially
because they generate some of the same fixtures.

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

### Coverage and test placement

The coverage gate currently requires 100% lines and 90% raw branches and is not
met by the last recorded run. Full rule coverage does not prove that all actions
or error branches have executed. See [verification](../tests/src/icl/icl-verification.md) for the
measurement scope and remaining gaps. Generated Bison/Flex implementation code
is excluded; handwritten `.l`/`.yy` logic and C++ headers remain in scope.

See [generator verification](pattern/pattern-generation.md#current-verification)
for pattern-specific checks.

Coverage reports are stored under `.worktrees/coverage/` (ignored by Git).
Instrumented binaries and counters remain in `build/cov/`. `make coverage`
moves gcov's output into the report folder before applying the strict gate;
`make clean` removes both locations. To reread existing reports without rerunning
the tests, use `cd .worktrees/coverage && python3 ../../tests/coverage.py`.
Only that coverage subdirectory is removed by `make clean`; sibling checkouts
and archived reports are retained.

The [coverage reader](../../tests/coverage.py) requires reports for its source inventory and includes additional
emitted header reports whose gcov source paths resolve to the project's
`src/` files. This includes inline code in the readback queue and graph helpers.

Place new test scripts under `tests/`, mirroring the source path.
Keep cases under `tests/cases/` by provenance and grammar block. Include
positive, negative, nested and malformed inputs where applicable.
Use the [ICL verification guide](../tests/src/icl/icl-verification.md#test-design)
for independent expectations and the [PDL block review](../tests/src/pdl/pdl-block-review.md)
for Tcl-specific cases.

The duplicate audit compares exact file bytes and namespace-aware module
identities. Whole-file formatting variants and complete examples can require
repeated module definitions; each retained group needs a specific reason and
exact occurrence hashes. Follow [the deduplication record](../../tests/cases/CORPUS_DEDUPLICATION.md)
when updating canonical paths or source manifests.

## Editor and protocol development

After `make icl-dynamic`, choose the check that matches the symptom.
These tests start the server directly, so you can reproduce failures
without installing an editor plugin.

```sh
# Navigation, completion, workspace updates and UTF-16 positions
python3 tests/src/icl/test_icl_lsp.py --binary build/icl-lsp
# Command-line exits, message framing and malformed JSON
python3 tests/src/icl/test_icl_protocol.py --binary build/icl-lsp
# Diagnostic ranges, document versions and recovery after a correction
python3 tests/src/icl/test_icl_diagnostics.py --binary build/icl-lsp
```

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
After a change, test stale member removal and duplicate-member ambiguity.
Measure reference lookup with the PDL workspace benchmark.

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

### Source layout

Includes are relative to `src`, for example `"icl/icl_ast.h"` and
`"utility/json.h"`. Installed headers preserve these categories beneath
`include/icl-format/`. Use that directory as the include root. Authored object
files mirror the same categories under `build/`. Coverage builds use `build/cov/`.
Reinstalling removes obsolete flat headers only when
the previous installation manifest records them; unowned files are preserved.
Component tests mirror the source tree under `tests/src/icl/`,
`tests/src/pdl/`, and `tests/src/pattern/`. The shared CLI and language-server
checks in `tests/src/` exercise both languages. The Vim integration runner is
under `tests/vim-icl-pdl-modern/`, with focused syntax and corpus inputs in
its `syntax/` directory. Shared runners and fixtures stay in `tests/` and
`tests/cases/`.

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
| `.worktrees/<task>/` | Registered checkout. Inspect the branch and path with `git worktree list`. |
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

The [Makefile](../../Makefile) uses the package name `icl-format` and
writes `build/dist/icl-format-1.0.0.tar.gz` for version 1.0.0.
The archive contains generated parser/scanner sources and a `.prebuilt` marker,
so recipients can build without Bison or Flex. Tcl and Z3 dependencies
still apply to their respective targets.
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

Run the CLI checks for both languages and the ICL path benchmark.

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
