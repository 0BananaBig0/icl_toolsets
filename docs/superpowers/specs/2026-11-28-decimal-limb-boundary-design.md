# Decimal limb boundary regression (Task226)

Close Task171's missing maintained limb-growth negative. Production DecimalBits
already rejects a carry beyond1,048,576bits. Add TestDecimalLimbLimit to the
existing native expression suite, through public EvaluateConstant on one token:
10^315652 must be an unsized numeric value with1,048,574bits and its known
315652zero low bits;10^315653 must reject with ICL literal exceeds bit limit.
Independent Python integer bit lengths are1,048,574and1,048,577. Preserve the
current producer and language cap, arithmetic scope and all existing tests.

Approaches: an oversized declared width would exercise a different guard; a
new parser seam or public API would expand scope. Choose the existing public
constant evaluator and neighboring decimal values. Put the test in the default
native suite after wide constant tests. Existing --wide-decimal/--wide-hex
benchmark entry points remain unchanged. Discovery pair cost is0.51s/7500KiB
optimized and0.77s/20412KiB leak-enabled SAN. Conversion remains quadratic;
these measurements do not promise general near-cap service latency.

This is a test-strength task: the correct producer should already pass. Prove
the gap with a temporary mutant disabling only the limb-growth guard: the parent
native suite must accept that mutant, while the strengthened suite must fail
specifically on the missing expected rejection. Compile temporary copies under
owned tests paths and archive/remove them before source packaging. Never modify
or commit production source for this experiment. Then build/run full normal and
leak-enabled SAN expression suites and existing pattern-expression-check's two
Python benchmark-harness methods. Run affected format/tidy/strict C++17 checks.

Only tests/src/pattern/pattern_expression_test.cc plus tracker/spec/plan change:4,135
inputs/4,134unaffected,48products with only two expression-test binaries rebuilt,
46unchanged products,117stashes/four exact package members. Retain broader
native/generator/build evidence by source/product identity; no fresh broad or
source-install claim. Record full suite wall/RSS with90s watchdog, without
altering producer limits. Parent master e5244daea74170e50512e5fa7dbd567c6f8888ef; branch codex/decimal-limb-boundary.
Standing question opt-out, inline and merge/push authorization apply. One fresh
whole-branch review, one blocking repair wave if necessary, no rereview. Four
inherited findings minus one candidate closure leaves three before new findings.
Archive only owned state and retire branch; preserve worktree and unrelated
state. Broader original tasks remain open; item1 stays excluded.

Quality scope: full-file tidy reports seven unchanged pre-existing missing-
brace warnings. Compare parent/current diagnostics exactly and run tidy with
the actual changed-line filter; retain both full-file failure logs explicitly.
Do not rewrite unrelated test bodies. All native/harness/format checks already
passed; reuse them only with exact input/product/log identities.
