# Literal parameter-width validation

The shared parser diagnoses significant-bit truncation
when a sized literal's width resolves through local numeric literal defaults
or scalar parameter aliases. Forward references work in declaration order or
reverse order. Zero widths are rejected too. Both icl-format and icl-lsp use the
same AST metadata and driver check; formatting preserves the original spelling.

For example, the following reports the overflowing literal on its own line:

```icl
Module Example {
  Parameter VALUE = $WIDTH'H1_FF;
  Parameter WIDTH = $BITS;
  LocalParameter BITS = 8;
}
```

Changing BITS to9 clears the diagnostic. IEEE1687-2014 §6.3.8(j,o), printed63–64
(PDF77–78), explicitly permits parameter sizes and requires an error if a set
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

This is conservative default-value validation, not instance elaboration. An
Instance override expression refers to the enclosing module's scope; its
left-hand parameter name does not shadow that scope. Overridden child-module
instantiations are not evaluated. Arithmetic expressions, inversion,
concatenations, unknown values, values beyond `size_t` and unresolved external
references stay deferred. In particular, the formatting grammar does not define
an arithmetic evaluator; evaluating its reductions would risk wrong precedence.
Enum width equality and consuming-object widths still need fuller elaboration.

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
