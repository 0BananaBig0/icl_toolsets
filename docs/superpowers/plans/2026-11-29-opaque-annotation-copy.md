# Opaque annotation copies implementation plan

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Reject oversized opaque-history masks without parser payload copies.
**Architecture:** Local string_view tokenizer; unchanged public API and limit.
**Tech Stack:** C++17, existing native suites and Python allocation measurement.
**Spec:** docs/superpowers/specs/2026-11-29-opaque-annotation-copy-design.md.

## Global constraints

Parent master a5789a85f175d4c1f6e09899463fa4146006922f.
Preserve1,048,576bit mask limit, locale whitespace, tags, topology checks and
owned result lifetime. No dependency or unrelated parser changes;117stashes.

## Review focus

- Leading/trailing/repeated locale whitespace remains equivalent to stream extraction.
- Missing/extra fields and invalid binary text remain informational annotations.
- Views never outlive the operation; successful returned masks own their data.
- Measurement compares equal-length real-native inputs and actual allocation counts.
- Whole-input allocation claims remain separate from this local parser's work.

### Task 1: remove rejected-mask copies

**Files:** src/pattern/pattern_opaque.cc;
tests/src/pattern/pattern_opaque_test.cc;
tests/src/pattern/benchmark_opaque_annotation_allocations.py;
tracker/spec/plan; owned tests/.task228-* and build/opaque-annotation-copy-20261129.
**Interfaces:** ReadOpaqueChildHistoryNote signature and caller behavior unchanged.

- [x] Add real allocation benchmark with equal-length inert-prefix control at
 rejected mask sizes1,048,577 and4,194,304bits. Run old product; expected positive
 recognized-prefix allocation excess and a failing acceptance assertion.
- [x] Add native parser contract cases; implement local views using locale
 whitespace and retain all existing validation. Rebuild affected products.
 Expected baseline allocation acceptance GREEN and complete opaque native suite0.
- [x] Run normal paired measurements and affected full CLI modules;
 normal/default-leak SAN native suites, relevant quality, packaging and source/
 product/117stash identities. Record actual commands/counts and retained scope.
- [x] Commit selected diff; task-done: python3 tests/.task228-check.py.
 Fresh whole-branch review and one test-first blocking repair wave if needed.
- [x] Merge to master,verify merged products/modules,push,archive only owned
 state,retire branch and commit/push tracker closure. Keep broader items open.

Allocation interposition measures the dynamic normal product. Fully static
products cannot load LD_PRELOAD; static and sanitizer products receive fresh
functional/native replay checks without an allocation-counter claim.

Qualification accounting: full make check exits0 with228reports/3,593reported
methods,including five optional reference skips. A separate exact pinned
parser/runtime run executes all six adapter methods with no skips. Retain the
full result and this follow-up as distinct gates;33scoped gates in total.

Completed at `054e048`, merged and pushed as `459d0d7`. Final review
disposition0Critical/0Important/1newMinor;one inherited finding resolved,
2 remain deferred. All33qualification gates and nine merged checks
pass;117stashes preserved. Evidence: `build/opaque-annotation-copy-20261129/`.
