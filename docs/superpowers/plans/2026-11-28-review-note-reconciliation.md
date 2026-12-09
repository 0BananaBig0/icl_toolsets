# Review-note reconciliation implementation plan (Task225)

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Correct receipt prose and close notes whose existing contracts hold.
**Architecture:** Source-backed adjudication, native/CLI evidence and local errata.
**Tech Stack:** Existing native and Python suites; four Markdown files only.
**Spec:** docs/superpowers/specs/2026-11-28-review-note-reconciliation-design.md.

## Global constraints

Parent master eb4f16c4ad9c2e6b0f9cd9775dbaa6d2b574eec4; branch codex/review-note-reconciliation.
No product/test behavior changes, dependencies or new maintained test scripts.
All4,135inputs/48products/117stashes retained; four exact package members.
No fresh broad/build pass, physical opaque support or speedup claim.

## Review focus

- Canonical equality must imply the claimed repeated fixed point before closure.
- Header-only physical output must contain no events, and stateful cases reject.
- Negative CLI cases retain original output on all three native variants.
- Correct prose rounding must preserve raw receipts/RSS/scope, not rewrite evidence.
- Integration statements need historical receipts and current master ancestry.

### Task 1: reconcile review notes

**Files:** docs/src/pattern/remaining-work.md;
docs/superpowers/specs/2026-11-28-callback-fixture-labels-design.md;
this spec/plan; private tests/.task225-* helpers;
build/review-note-reconciliation-20261128.
**Interfaces:** Existing source/tests, Task224 raw metrics and integration history.
No inter-task dependencies or implementation changes; no TDD behavior change.

- [x] Confirm fixed-point assertion and five stale integration statements;
 run normal/SAN flatten suites plus three opaque-child modules and nine native
 CLI probes. Expected all actual0 for harness checks/57methods with zero skips,
 header-only physical success and stateful failures with retained output.
- [x] Correct normal/SAN rounding, reconcile integration prose and explain existing
 fixed-point/no-op contracts. Expected source/behavior unchanged.
- [x] Package four exact files, verify all inputs/products/retained evidence and
 whitespace, commit selected diff. Task-done command: python3 tests/.task225-check.py.
- [x] Fresh whole-branch review; regrade, settle declined scope and required fixes.
- [x] Merge, verify identities/prose, push, archive owned state and retire branch;
 close tracker and push while preserving worktree and siblings.

Completed at `d0ab905`, merged and pushed as `ce88307`. Independent
review: 0 Critical, 0 Important, 0 new Minor issues. Three inherited notes
are closed and 4 remain deferred. Ten qualification gates and three
merged checks pass. All 117 stashes remain. Broader evidence is retained by
identity. Evidence: `build/review-note-reconciliation-20261128/`.
