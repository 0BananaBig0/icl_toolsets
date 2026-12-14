# Literal parameter-width validation

The shared parser diagnoses significant-bit truncation
when a sized literal's width resolves through local numeric literal defaults
or scalar parameter aliases. Forward references work in declaration order or
reverse order. Zero widths are rejected too. Both icl-format and icl-lsp use the
same AST metadata and driver check; formatting preserves the original spelling.

For example, the following reports the overflowing literal on its own line:

```icl
Module Example {
  DataInPort d;
  Parameter VALUE = $WIDTH'H1_FF;
  Parameter WIDTH = $BITS;
  LocalParameter BITS = 8;
}
```

Changing `BITS` to 9 clears the diagnostic in both modes.
IEEE 1687-2014 §6.3.8(j,o), printed 63–64 (PDF 77–78),
explicitly permits parameter sizes and requires an error if a set
bit would be truncated. Its SIZE=2 / `$SIZE'h3` and `$SIZE'hF` examples are now
complete fixtures in `tests/cases/standard/lexical/parameter_size_*.icl`.

## Implementation and bounds

`ParsedValue` retains an optional literal magnitude bounded by `size_t`.
Based numbers and decimal integers share the checked conversion helper. Unknown
digits and arithmetic overflow leave the magnitude unresolved; values never wrap.
The existing Kahn dependency traversal propagates scalar aliases in O(V+E).
Parameter-width literals are retained until the module closes, then checked by
the existing arbitrary-width digit validator. Per-module pending checks are
cleared before the next module. Attribute names never enter the parameter map.

This driver check uses default values. An instance override expression refers
to the enclosing module's scope. Its left-hand parameter name does not shadow
that scope. The driver defers instance binding, arithmetic, inversion,
concatenations, unknown magnitudes and values beyond `size_t`.

With `--strict-ieee`, the [document validator](../../../src/icl/icl_validation.cc)
also evaluates local expressions using checked signed 128-bit arithmetic,
compares known enum widths and rechecks child ports, attributes and register
properties using direct instance overrides. A sized reset must match the
bound width even if it matches the module default.
See [D02 and D04](../../tests/src/ieee1687-review.md#icl-findings) for examples.

An integer expression can use a parameter larger than 2^63−1 and produce
a small result. For example, `Parameter P=18446744073709551616;` gives
`$P%7` the value 2. A final index must be in 0 through 2^63−1 and a
literal width must be in 1 through 2^63−1. These are implementation
limits. See [V01–V03](../../tests/src/ieee1687-review.md#integers-after-sizing-and-arithmetic)
for unknown digits, wide complements and the generator's separate bounds.

For a sized literal, only retained X bits count toward an unknown end state.
For example, `4'hX0` keeps four zeros and `5'hX0` keeps one X and four zeros.
When the width depends on a parameter or alias, the grammar diagnoses any X
that survives every positive width. Strict mode checks the remaining digits
once the target width is known. Resolved comparisons use runs of equal bits
and shared concatenations, so padding a number to a large declared width
does not require one allocation per bit. See [W01–W03 and W06](../../tests/src/ieee1687-review.md#wide-values-and-indices).

## Verification

`tests/cases/ours/parameter_widths/` covers forward aliases, bases, underscores,
zero and partial-nibble boundaries, nested use, scope and bounded-conversion
overflow. Unresolved-value cases protect against confusing a component with
its enclosing expression. The live diagnostic checks include correcting
`BITS` from 8 to 9, line and severity, and clearing the diagnostic.

```sh
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format --block parameter
python3 tests/src/icl/test_icl_diagnostics.py --binary build/icl-lsp
python3 tests/src/icl/benchmark_icl.py --binary build/icl-format --repeats 7 \
  --output build/parameter-width-performance.json
```

The benchmark includes forward alias chains of 1,000, 4,000 and 16,000
declarations alongside merged ICL. Use the same compiler, flags and inputs for
comparisons.
