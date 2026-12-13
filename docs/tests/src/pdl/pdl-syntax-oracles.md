# Independent PDL syntax validation

This review checks source parsing and static syntax diagnostics only. Both
`pdl-format` and `pdl-lsp` retain the same `pdl::Document` AST, parser, analysis
and formatting implementation. ICL retains its separate parser and tokens.
No pattern generation or retargeting is part of this work.

Run `python3 tests/src/test_ieee1687.py --build build` for the additional
[portable and compatibility cases](../../../../tests/cases/ieee1687/validation.json).
Both modes compare literal scan data against a known length in either direction
and check explicit object slices. Truncating a one is an error. Leading zeros
or unknown digits can be discarded. A substituted length or unsliced external
object may require execution or a bound ICL model. The eight-bit example with
spaced hexadecimal data is retained as a negative case alongside a 16-bit control.

## Methods

The runner is [test_pdl_syntax_properties.py](../../../../tests/src/pdl/test_pdl_syntax_properties.py).
Its expectations do not import production command tables or validators.

| Method | Scope and independent evidence |
|---|---|
| IEEE production instances | All 24 PDL commands, valid/invalid numeric and object spellings, command-specific negative forms; expectations authored from clauses 7–8. iNote intentionally has no parameter-rejection case because its normative rule prohibits such errors. |
| Metamorphic layout tests | LF, CRLF, tabs and backslash-newline variants must retain the seed's acceptance result. |
| Recursive construction | Valid and invalid iWrite inside nested known script bodies at depths 1, 2, 8 and 32. Existing functional cases also check the 128-level limit. |
| Differential Tcl oracle | Tcl itself classifies bounded constructed examples of builtin control structures, lists, expressions and lexical boundaries. |
| Tool consistency | Every case exercises formatter exit status, refusal to output invalid source, real stdio LSP diagnostics and CLI/LSP formatting parity. Accepted formatting must be idempotent. |

Maintained seeds live under `tests/cases/standard/pdl/` and
`tests/cases/ours/pdl/`. Concrete cases are reproducible under ignored
`tests/generated/pdl_syntax/`. JSON reports go under ignored `build/`.

The oracle creates a fresh safe Tcl interpreter for each maintained example,
with a 10,000-command limit and a 10-second batch subprocess timeout. Each tool
process has a five-second timeout. Oracle failures or budget exhaustion fail the
runner instead of becoming acceptance results. No vendor PDL is evaluated.
A Tcl execution error is an acceptance oracle only for these carefully chosen
examples: undefined variables/commands and hardware errors generally say nothing
about syntax. For example, `try {} finally -` is syntactically accepted but fails
at runtime; it is retained separately in `review_probes.json` with static
acceptance expected. PDL vector spellings are tested against IEEE seeds, not
against ordinary Tcl command-substitution behavior.

The [block conformance guide](pdl-block-review.md) documents the Honza255 comparison.
Its separate PDL grammar has all 24 command names but unresolved productions and
no runnable PDL fixture suite at the reviewed revision; it is a checklist, not
an independent acceptance oracle.

## Static Tcl checks

The shared parser checks literal structure for if, loops, catch, proc, set, try,
switch and expr. It follows Tcl's unambiguous option and handler abbreviations,
checks literal lists and multiword expressions, and retains lexical error
priority. Dynamic options, lists, expansions and script bodies defer dependent
checks. Maintained Tcl oracle cases exercise these distinctions using bounded,
harmless scripts.

## Reproduce

```sh
make pdl-syntaxcheck BISON=/usr/bin/bison
make pdlcheck BISON=/usr/bin/bison
make check-dynamic formatcheck namingcheck BISON=/usr/bin/bison -j4
make coverage BISON=/usr/bin/bison -j4
make pdl-static BISON=/usr/bin/bison -j4
python3 tests/src/pdl/test_pdl_syntax_properties.py \
  --formatter build/pdl-format-static --server build/pdl-lsp-static
```

`pdlcheck` includes the property suite once; coverage runs it against instrumented
binaries with a separate report path. Dynamic and static builds share ordinary
object files and should not be built concurrently.

## Scope

The frontend reports the first diagnostic and bounds script nesting to 128
levels. Runtime-generated commands and bodies, escaped switch-list elements
requiring source mapping and some multiword script construction remain outside
static analysis. Missing or abbreviated level declarations and documented
vendor extensions remain supported compatibility forms.
