# Decimal limb boundary implementation plan (Task226)

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Maintain a regression for the existing decimal limb-growth cap.
**Architecture:** Public evaluator neighbor inputs plus a private guard mutant.
**Tech Stack:** C++17 native expression suite, existing Python benchmark controls.
**Spec:** docs/superpowers/specs/2026-11-28-decimal-limb-boundary-design.md.

## Global constraints

Parent master e5244daea74170e50512e5fa7dbd567c6f8888ef; branch codex/decimal-limb-boundary.
Only one existing C++ test and tracker/spec/plan change. Production bytes and
1,048,576bit language cap unchanged; no dependencies or Makefile changes.
4,135inputs/4,134unaffected/48products/two changed test binaries/117stashes.
Use project Clang for sanitizer builds; system g++ lacks its sanitizer runtime.

## Review focus

- Negative must reach decimal limb growth, not declared-width or parser guards.
- Adjacent accepted value must retain the existing cap and known numeric bits.
- Parent suite must miss the mutant and new suite must reject it specifically.
- Production source and all46other native products must remain exact bytes.
- New default test must keep wide benchmark flag behavior and resource scope.

### Task 1: maintain limb boundary coverage

**Files:** tests/src/pattern/pattern_expression_test.cc; tracker/spec/plan;
private tests/.task226-* and mirrored temporary C++ copies;
build/decimal-limb-boundary-20261128.
**Interfaces:** EvaluateConstant, native default main and existing benchmark flags.
One task; no inter-task dependencies.

- [x] Add TestDecimalLimbLimit and default-main call. Compile temporary single-
 guard mutant with parent/new native tests; expected parent0,new1 with missing
 expected rejection. Production source hash stays fixed.
- [x] Build/run correct normal and leak-enabled SAN full expression suites;
 expected both0 and accepted neighbor/rejected over-limit case. Run existing
 two Python harness methods and format/tidy/strict C++17 checks; expected0.
- [x] Archive/remove temporary copies, package four exact files and verify inputs,
 46unchanged/two rebuilt products,retained evidence/whitespace. Commit selected
 diff; task-done command: python3 tests/.task226-check.py.
- [x] Fresh whole-branch review; regrade and repair blocking findings once.
- [x] Merge, copy only qualified expression-test products if needed, verify,
 push, archive owned state and retire branch; close tracker and push.

Quality scope: full-file tidy reports seven unchanged pre-existing missing-
brace warnings. Compare parent/current diagnostics exactly and run tidy with
the actual changed-line filter; retain both full-file failure logs explicitly.
Do not rewrite unrelated test bodies. All native/harness/format checks already
passed; reuse them only with exact input/product/log identities.

Completed at `9efa651`, merged and pushed as `1e72101`. Independent
review:0Critical/0Important/1newMinor. One inherited finding is resolved and
4 remain deferred. Thirteen scoped qualification gates and five merged
checks pass. Full-file tidy retains seven pre-existing warnings; changed-line
tidy passes. All117stashes remain. Evidence: `build/decimal-limb-boundary-20261128/`.
