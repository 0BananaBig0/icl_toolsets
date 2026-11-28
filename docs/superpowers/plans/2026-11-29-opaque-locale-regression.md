# Opaque locale regression implementation plan

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Detect a future ASCII-only opaque-history tokenizer regression.
**Architecture:** Native API under a scoped custom whitespace facet; producer unchanged.
**Tech Stack:** C++17 existing opaque native suite, installed build dependencies.
**Spec:** docs/superpowers/specs/2026-11-29-opaque-locale-regression-design.md.

## Global constraints

Parent master864b32bdd1292a50bdcf80b48ceee6c2fde7f858; preserve production bytes,
4,135unaffected inputs,46unchanged products and117stashes. Only existing opaque
native test plus tracker/spec/plan changes; four exact package members.

## Review focus

- Custom @ whitespace must distinguish current locale from classic ASCII splitting.
- Scoped cleanup restores C++ and C locales before backing table destruction.
- Both success and thrown assertion paths retain safe facet lifetime.
- Fault control mutates only a private producer copy; live producer stays exact.
- Broad/source-build/reference evidence is retained by relevant identity,not relabelled fresh.

### Task 1: cover custom locale whitespace

**Files:** tests/src/pattern/pattern_opaque_test.cc; tracker/spec/plan;
owned tests/.task229-*;build/opaque-locale-regression-20261129.
**Interfaces:** public parser signature and all production logic unchanged.

- [x] Retain parent native test source; build a private classic-locale producer
 and prove old harness exits0. Add custom-facet test with exact client/child IDs
 and0b10xx0011 output; strengthened harness must exit1 on that private mutant.
- [x] Build real normal/SAN opaque test binaries; both full native suites must
 pass with detect_leaks=1/halt_on_error=1. Verify production byte identity.
- [x] Run format,changed-line tidy,strict C++17,package four exact members;
 validate4,136inputs/48products,retained evidence and117stashes. Remove private
 nested sources before packaging. Commit;task-done:python3 tests/.task229-check.py.
- [x] Obtain one independent review; fix blockers in one test-first wave if
 needed,no rereview. Record Minors and every declined judgment explicitly.
- [x] Merge to master,verify copied qualified test product and native suite,
 push,archive owned state,retire branch and commit/push tracker closure.

Completed at `2736aed`, merged and pushed as `d4270fa`. Final review
disposition0Critical/0Important/1newMinor;one inherited finding resolved,
2remain deferred. Eleven qualification gates/four merged checks pass;
117stashes preserved. Evidence: `build/opaque-locale-regression-20261129/`.
