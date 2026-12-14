# PDL tools: architecture, builds and limits

`pdl-format` and `pdl-lsp` edit IEEE 1687-2014 PDL. They never execute source,
retarget procedures, apply vectors or access hardware. User commands and editor
setup are in the [README](../../../README.md).

## Separate language pipeline

```text
PDL/Tcl source -> Tcl parsing API -> pdl::Document -> analysis/formatting
                                                    |          |
                                               pdl-lsp     pdl-format
```

Both tools consume the same source-preserving command/word tree, spans,
declarations, references and formatter in `src/pdl/pdl_document.{h,cc}`. PDL does
not reuse ICL grammar, tokens or AST definitions. `format_cli.h` and
`lsp_server.h` share file handling and protocol behavior across language adapters.
PDL workspace navigation reads ICL through the existing ICL parser and projects
its declarations into navigation records; it does not parse ICL with Tcl.
Imported ICL buffers are explicitly ineligible for PDL formatting, preventing
an empty PDL tree from replacing their contents. Both language servers ignore
nonregular watched paths (including directories and FIFOs), discard stale disk
symbols when a file becomes unreadable, and preserve open-buffer precedence.
Checked stream reading is shared with the formatter CLI in `text_input.h`.

The frontend calls `Tcl_ParseCommand`, `Tcl_ParseExpr` and `Tcl_SplitList`.
Expression parsing requires interpreter stack storage, so it creates an
uninitialized interpreter per thread. It never calls `Tcl_Init` or any evaluation
API. A regression using an `exec touch` substitution verifies non-execution.

Recognized braced bodies include `iProc`, `proc`, `if`, `foreach`, `lmap`, `for`,
`while`, `catch`, `try` and `namespace eval`. Literal expressions are checked;
`switch` pattern/body lists are validated while retaining their original spelling.
Other braced words remain data. Command substitutions are checked and retained
verbatim. Source NUL bytes and inputs exceeding the Tcl parser's supported count
are rejected; recursive script parsing is limited to 128 levels. An iterative
delimiter preflight enforces this limit before Tcl recursively parses command
and array substitutions, including substitutions in expressions. Escaped
brackets, comments and opaque braced data do not consume substitution depth.
Excessive nesting produces a diagnostic in both the formatter and language
server; no PDL is evaluated.

## Builds

Dynamic builds require Tcl development headers and its real shared library,
discovered with `pkg-config tcl`. Override `TCL_CFLAGS` and `TCL_LIBS` for another
installation. Tcl 8.6 and Tcl 9 count types are handled, but this delivery was
tested with Tcl 9.0.2 only.

```sh
make pdl-dynamic BISON=/usr/bin/bison
make pdlcheck BISON=/usr/bin/bison
```

Fully static builds require static C/C++ runtimes and a real Tcl archive built
for the selected headers. A stub archive cannot supply parsing. If the system
does not provide the archive, build upstream Tcl in the ignored build tree:

```sh
mkdir -p build/deps
curl -L https://codeload.github.com/tcltk/tcl/tar.gz/refs/tags/core-9-0-2 \
  -o build/deps/tcl9.0.2.tar.gz
tar xzf build/deps/tcl9.0.2.tar.gz -C build/deps
mkdir -p build/deps/tcl-static
cd build/deps/tcl-static
ac_cv_header_zlib_h=no ../tcl-core-9-0-2/unix/configure \
  --disable-shared --disable-load --without-system-libtommath
make -j4
cd ../../..
make static TCL_STATIC_LIB=build/deps/tcl-static/libtcl9.0.a
```

This configuration bundles Tcl's compression/math dependencies. Other Tcl builds
may require additional archives; override `TCL_STATIC_LIBS` for their complete
link flags. Dependency sources and generated binaries stay out of Git. Tcl keeps
its own upstream license; source distributions of this project do not bundle Tcl.
Installation includes [third-party notices](../../third-party-notices.md) for the
documented Tcl build. Alternate Tcl builds retain their corresponding notices.

Static ELF binaries have no interpreter or `NEEDED` shared-library entries.
GNU ld nevertheless warns about optional Tcl NSS calls in static glibc. The tools
do not evaluate Tcl commands, but the presence of those functions means universal
glibc-independent portability is not claimed. Validate the actual target host.
Dynamic/static installation uses the same four command names; choose one variant
per prefix, or install the other variant into a separate prefix.

## Validation and static-analysis limits

The [parser requirements](../../requirements.md#ieee-1687-2014-parser-requirements)
define the two validation modes. In strict level 0, separate words with
spaces, tabs or line continuations. Use `{a {b 1}}` for a required formal
and one with a default. Write decimal scan data bare. Grouped scan data
requires a binary or hexadecimal prefix. In level 1, `iGetReadData` and
`iGetMiscompares` with `-chain` require an unindexed interface path.
See the [PDL regression cases](../../tests/src/ieee1687-review.md#pdl-findings).

Normative references: IEEE 1687-2014 clauses 7.5.3 (Tcl compatibility and vector
indices), 7.6 (level-0), 7.7–7.8 (PDL tokens/numbers), 7.9 (commands), and clause 8
(level-1). These rules differ from ICL clause 6. Sized ICL literals such as
`4'hF` are rejected as PDL values; PDL supports decimal, `0x`/`0b` forms, unknown
digits, argument references and permitted enum names. `iScan` data can span lines.

The local validator checks command arities, recognized options, procedure
argument lists, literal numeric values and explicit level-0 command restrictions.
Compatibility choices: missing `iPDLLevel` permits level-1 Tcl/PDL fragments;
abbreviated `iPDLLevel 0` / `1` declarations are accepted. Full portable declarations
should include `-version STD_1687_2014`. `iProc` needs a preceding module binding.

With `--strict-ieee`, start a PDL stream with a full declaration such as
`iPDLLevel 0 -version STD_1687_2014`. Write this first declaration literally.
Once level 1 is active, the parser can recognize a
[level switch supplied by a Tcl list](../../tests/src/pdl/pdl-block-review.md#pdl-level-declarations).
For example, `iPDLLevel 0 {*}$options` selects level 0 for subsequent
commands if the options are valid. The tools never execute Tcl to
determine the list contents.
End level-0 commands with a newline
or semicolon and put procedure bodies under the appropriate module binding.
The validator checks local calls against preceding definitions and tracks
pending operations, merge boundaries and earlier clock declarations through
known level-0 calls. An unqualified call without a local definition fails
in this mode. Instance paths, external prefixes, recursion and dynamic Tcl
can leave effects unknown. The server keeps standalone `.tcl` buffers in Tcl
mode and uses the ICL validation policy for `.icl` navigation documents.
The generator retains its own elaboration and apply-time diagnostics.

In a level-0 procedure, the default formatter and server accept
`iNote -comment "count [expr {1 + 2}]"` and `iNote {*}{-comment marker}`.
They preserve the input expressions without evaluating them. Strict mode
and the pattern generator reject both forms at level 0. For literal
brackets use braces around the text or escape the brackets. Numeric
vectors such as `bus[7:0]` work in both profiles. See the
[Tessent comparison](../../tests/src/pdl/pdl-block-review.md#note-arguments).

The LSP supplies syntax diagnostics, formatting, completion, definition,
declaration, implementation, references, hover and symbols. For procedures,
implementation navigation returns their source definition. Statically named
Tcl namespaces and PDL module/procedure namespaces are separate. Duplicate
procedure definitions in one stream use the last definition; ambiguous definitions
across streams remain unresolved. Literal ICL module/object references and
instance prefixes support cross-language navigation.

Static array writes and reads resolve to the same base variable, including
literal bases with dynamic indices. Literal `variable` declarations in Tcl
procedures bind local names to namespace variables. Completion retains lexical
Tcl namespaces, PDL module/call namespaces and procedure arguments, including
unfinished procedure bodies; empty completed bodies do not leak arguments into
the enclosing scope. These records are shared by navigation and completion in
the PDL document, without evaluating Tcl.

This is conservative static analysis, not complete Tcl/PDL semantic evaluation:

- Unknown commands and dynamically constructed script bodies remain
  opaque. Runtime command names, aliases, `eval` and dataflow are not inferred.
- ICL width overflow, enum membership and full connectivity are not checked for
  PDL values. Timing and command scheduling require a retargeting environment.
- Completion covers keywords, statically visible procedures, local and namespace
  variables, and explicit namespace bindings;
  contextual ICL object completion is not yet supplied.
- Formatting preserves word spelling and data, normalizes command boundaries,
  and removes most blank lines; it does not reflow quoted/dynamic script bodies.
- The first diagnostic is reported; this is not a full PDL conformance claim.
  Runtime-dependent command restrictions require a retargeting environment.

The [block review](../../tests/src/pdl/pdl-block-review.md) records the subsequent IEEE clauses 7–8
audit, literal object/procedure path checks, quoted-body validation, Tcl
continuation fixes and maintained positive/negative command fixtures. Known
quoted bodies are analyzed while their spelling is preserved in output.

The [independent syntax checks](../../tests/src/pdl/pdl-syntax-oracles.md) add a bounded Tcl oracle,
IEEE command/lexical properties, nested inputs and CLI/LSP agreement checks.
Literal multiword `expr` arguments are concatenated before syntax checking;
dynamic expression construction is deferred. These checks do not execute PDL.

## Reproducible verification

```sh
make check-dynamic formatcheck namingcheck BISON=/usr/bin/bison
make pdl-syntaxcheck BISON=/usr/bin/bison
python3 tests/src/pdl/test_pdl_tools.py \
  --formatter build/pdl-format-static --server build/pdl-lsp-static
readelf -l build/pdl-lsp-static
readelf -d build/pdl-lsp-static
python3 tests/src/pdl/benchmark_pdl.py
python3 tests/src/test_lsp_server.py --icl build/icl-lsp --pdl build/pdl-lsp
python3 tests/src/pdl/test_pdl_document.py --server build/pdl-lsp --benchmark
make coverage BISON=/usr/bin/bison
```

The PDL regression requires Python 3 and `tclsh` for harmless Tcl execution
equivalence checks (the formatter itself never evaluates source).
`tests/src/pdl/test_pdl_tools.py` exercises real executable boundaries and stdio LSP,
including nested scripts versus data, comments, substitutions, source preservation,
invalid-input preservation, non-execution, numbers, options, module bindings,
qualified Tcl namespaces, ICL bracket navigation, correction and incomplete input.
Fixtures are classified in [test sources](../../../tests/cases/SOURCES.md).

The benchmark generates inputs in memory, reports actual input size, median wall
time across three processes and maximum child peak RSS via GNU time. Expected
workload is interactive editing of roughly 100 KB–1 MB procedure files. Parsing
and rendering traverse commands/words. Variable resolution uses a map keyed by
scope, namespace and base name instead of scanning every declaration for every
use. Other symbol kinds can still require declaration scans; runtime Tcl behavior
is outside this benchmark's scope.
Coverage includes the shared template headers and PDL sources; generated Tcl,
Flex and Bison internals are excluded. The strict 100% line / 90% branch acceptance
gate remains enabled even when unmet. Dated results are recorded below.

### Live PDL editor check

Use [the coc.nvim configuration](../../vim-icl-pdl-modern/doc/coc-lsp.json)
with the repository's filetype detection and an isolated editor environment.
Open valid and invalid PDL files. Check filetype, diagnostic line, preservation
of the invalid buffer, formatting parity with `pdl-format --indent 4`, and
procedure definition, completion and document symbols.

### Performance checks

`test_pdl_document.py` checks exact reference locations for 32,000 declarations
and 32,000 reads (926,670 bytes), with a two-second optimized-build request
budget. This measures queries after parsing. The CLI benchmark covers parsing,
analysis and rendering on generated inputs at two sizes.

```sh
python3 tests/src/pdl/test_pdl_document.py --server build/pdl-lsp --benchmark
python3 tests/src/pdl/benchmark_pdl.py
```

Run `python3 tests/src/pdl/benchmark_pdl.py --clock-chain` for level-0 calls
that each declare a distinct clock and invoke their predecessor. On Linux
x86-64 under WSL2 with GNU C++17 and `-O2`, the 2,000-procedure input
(88710 bytes) used 171768 KiB and 0.29 s in a single run before sharing
clock summaries. With shared summaries the median of three runs was
0.025 s with maximum RSS of 19076 KiB. At 5,000 procedures (226710 bytes)
the median was 0.057 s with maximum RSS of 36004 KiB.

## Vendor PDL corpus

The maintained [EDA PDL corpus](../../../tests/cases/pdl_eda/README.md) feeds byte-unique complete files to `make pdlcheck` and coverage runs. Hashes,
source attribution, whole-stream retention and exact duplicate elimination are
checked. The manifest records expected acceptance and preserves IEEE argument-order rejections. The corpus README distinguishes documented
Tessent options from observed SLM compatibility forms and records static-analysis
limits. Dynamic module bindings, procedure namespaces and prefixes are accepted without
inventing definition targets. Explicit `iPrefix -` / `iUseProcNameSpace -` restore
known default context.

The boundary-scan inputs cover the documented Tessent
`iScan -skip_model_state_simulation` flag. Shared parsing accepts it as a
zero-argument option while retaining duplicate-option and numeric validation.
Vim/Neovim highlighting and five positive/negative block cases accompany it.
This does not add retargeting or pattern execution to the language tools.
