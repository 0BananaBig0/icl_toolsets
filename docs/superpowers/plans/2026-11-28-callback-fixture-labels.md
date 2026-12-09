# Callback fixture labels implementation plan (Task224)

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Label original fixture dimensions without claiming actual replay work.
**Architecture:** Two explicit fixture-prefixed receipt keys and native matrix test.
**Tech Stack:** Existing Python unittest, benchmark and unchanged native products.
**Spec:** docs/superpowers/specs/2026-11-28-callback-fixture-labels-design.md.

## Global constraints

Parent master 86396ae9c4fce9f20a9783cf994e2f11c3f4f60f; branch codex/callback-fixture-labels.
Two Python files plus guide/tracker/spec/plan;4,135inputs/4,133unaffected,
48unchanged products/117stashes/six package members. No input/native/dependency/
Makefile changes. Historical measurements and all driver checks stay intact.

## Review focus

- Controls and expanded generated replay must not claim original workload as actual.
- Every owner/mode/size receipt row must expose the same clear fixture schema.
- Real source/flat/generated replay and endpoint checks remain active.
- Normal/static/default-leak SAN matrix runs keep their real metrics and flags.
- Guide distinguishes current keys from historical receipt names and measurements.

### Task 1: clarify callback receipt dimensions

**Files:** tests/src/pattern/benchmark_callback_execution.py;
tests/src/pattern/test_callback_execution.py; docs/src/pattern/pattern-generation.md;
tracker/spec/plan; private tests/.task224-* helpers;
build/callback-fixture-labels-20261128.
**Interfaces:** Existing JSON results and full native callback suite. One task,
no inter-task dependencies or native APIs.

- [x] Add maintained full21row receipt regression; full normal module expected
 41methods/one assertion failure/zero errors on old driver.
- [x] Rename fixture_applies/fixture_operand_bits_per_apply only, clarify guide
  paragraph without rewriting historical numbers; expected whole-module GREEN.
- [x] Run full module normal/static/default-leak SAN:123methods/zero skips and
 63real benchmark rows. Package six exact files; verify inputs/products,
 retained evidence/whitespace. Commit selected diff; task-done command:
 python3 tests/.task224-check.py.
- [x] Fresh whole-branch review; regrade and repair blocking findings once.
- [x] Merge and verify both normal/static full modules, push, archive owned state,
 detach retained worktree and retire branch; close tracker and push.

Completed at `2a72cb0`, merged and pushed as `eb84c39`. Independent
review: 0 Critical, 0 Important, 1 new Minor issues. One inherited finding
is resolved and 7 remain deferred. Seven qualification gates and five
merged checks pass. All 117 stashes remain. Broader evidence is retained by
identity. Evidence: `build/callback-fixture-labels-20261128/`.
