# ICL block verification

The [ICL conformance guide](../src/icl/icl-conformance-review.md) maps IEEE
1687-2014 Clause 6 to tool behavior and Tessent compatibility. Use
[conformance.json](../../tests/cases/conformance.json) for case sources, clauses,
ordered block names and expected results. The corpus separates IEEE examples,
Tessent inputs, upstream inputs and independently authored cases.

## Per-block checks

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

## Recursive and lexical evidence

- Enum: wide decimal/hexadecimal values, partial-nibble truncation, concatenated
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
  concatenations and nested index expressions. Alias permits deep hierarchy;
  ordinary source references retain their narrower IEEE hierarchy rules.
- Instance, AccessLink, Parameter and Attribute cover namespaces, body contexts,
  forward references, cycles/type mismatches, balanced Generic payload nesting,
  comments/strings containing delimiters and malformed/unterminated forms.
- Lexical cases cover number bases, width tokens, underscores, longest-match
  boundaries, comments, strings/escapes, nonreserved keywords, CRLF, BOM and
  invalid bytes. Existing depth tests reach 200 nested parentheses, long
  expressions and unary chains; this is finite stress coverage, not an
  unbounded recursion guarantee.

## Related verification

The [ICL verification guide](src/icl/icl-verification.md) gives the full
regression, external comparator, coverage and benchmark commands. The
[syntax edge fixtures](../../tests/cases/ours/syntax_edges/README.md) and
[Clang testing practices](src/icl/clang-testing-and-icl-status.md) explain
layout-preserving transformations and context-sensitive identifiers.
[Literal parameter-width checks](../src/icl/parameter-width-validation.md)
cover bounded defaults and forward aliases.
