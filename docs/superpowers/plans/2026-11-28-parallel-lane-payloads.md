# Parallel lane payloads implementation plan (Task223)

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Make exchanged equal-width lane histories observable in the benchmark.
**Architecture:** Deterministic low lane tags with a matched scalar concatenation.
**Tech Stack:** Existing Python unittest, ICL/PDL fixture and native products.
**Spec:** docs/superpowers/specs/2026-11-28-parallel-lane-payloads-design.md.

## Global constraints

Parent master 712398ac42e0efe23001488e79712779c2d5bb21; branch codex/parallel-lane-payloads.
Two Python files plus tracker/spec/plan;4,135inputs/4,133unaffected/48unchanged
products/117stashes/five package members. Existing shapes and limits intact.
Use exact immutable Task155 parent hash813d89eea03129b27e0dd0133d7a63240ee246e48c5a1f48ce1f0aa2da3edf43.

## Review focus

- Equal-width lanes must differ without changing their capture timing.
- Scalar control payload must match the ordered parallel concatenation.
- Opaque unknown and implicit omitted-lane behavior must remain unchanged.
- Narrow smoke and skewed large widths must keep valid widths and bounds.
- A getter swap must fail because data identity differs, preserving old output.

### Task 1: qualify lane-specific observations

**Files:** tests/src/pattern/benchmark_modeled_parallel_raw.py;
tests/src/pattern/test_modeled_parallel_raw.py; tracker/spec/plan;
private tests/.task223-* helpers; build/parallel-lane-payloads-20261128.
**Interfaces:** Existing inputs(widths,mode), native replay and immutable negative
parent. No native API changes; one task, no inter-task dependencies.

- [x] Add literal parallel/scalar/opaque [4,4] controls and swapped-getter negative
  in the existing module. Run normal full module: expected18methods/two assertion
  failures/zero harness errors before fixture changes.
- [x] Tag low payload bits before scalar collapse and use their concatenation.
  Full normal module must pass18methods/zero skips.
- [x] Run full module normal/static/default-leak SAN, expected54methods/zero skips;
  full normal/static93row matrices and SAN9row smoke,195positive rows plus three
  real old-parent rejection controls. Package five exact files and check inputs,
  products/parent identity, retained evidence and whitespace. Commit selected
  diff; task-done command: python3 tests/.task223-check.py.
- [x] Fresh whole-branch review; regrade and repair blocking findings once.
- [x] Merge and verify both full normal/static modules, push, archive owned state,
  detach retained worktree and retire branch; close tracker and push.

Qualification correction: current implicit-lane outputs contain history-omission
notes that quote iScan. Count actual iScan command lines rather than substring
occurrences while retaining exactly2*lane_count fields. The first full matrix
passed90rows and then falsely rejected128valid commands plus quoted notes;
archive that RED. The maintained positive control also covers implicit [4,4]
captures0,8. Restart final suites and matrices; no native change or limit change.

Completed at `f33b234`, merged and pushed as `6345e54`. Independent
review: 0 Critical, 0 Important, 0 new Minor issues. One inherited finding
is resolved and 7 remain deferred. Ten qualification gates and five
merged checks pass. All 117 stashes remain. Broader evidence is retained by
identity. Evidence: `build/parallel-lane-payloads-20261128/`.
