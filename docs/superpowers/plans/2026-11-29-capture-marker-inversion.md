# Capture marker inversion implementation plan

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Keep missing capture markers visible to native completeness checks.
**Architecture:** Move the existing inlineable inversion helper into value utilities, then preserve nonbinary markers in that shared implementation.
**Tech Stack:** C++17, existing native suites and real generator benchmarks.
**Spec:** docs/superpowers/specs/2026-11-29-capture-marker-inversion-design.md.

## Global constraints

Parent master 19760be42e023d8bf8637fedc5820ed3dbd8ff90. Preserve 22 production call
sites, valid 0/1/x behavior, the limit of 1,048,576 bits, dependencies and 117 stashes.
Only values header, scheduler helper removal, symbolic native test and
tracker/spec/plan change. No new PDL input, topology or timing claim.

## Review focus

- Header utility and scheduler must use one implementation without a stale private copy.
- Optional inversion must preserve ? and x at every position while complementing 0/1.
- Unknown observations and missing observations must remain distinct.
- The behavior-preserving move must precede a real marker assertion RED, not a link failure.
- Performance comparisons must retain actual parent identities and unsupported control omissions.

### Task 1: preserve missing markers

**Files:** src/pattern/pattern_values.h; src/pattern/pattern_scheduler.cc;
tests/src/pattern/pattern_symbolic_test.cc; tracker/spec/plan;
owned tests/.task231-*;build/capture-marker-inversion-20261129.
**Interfaces:** Existing InvertBits(std::string,bool) call signature is retained
as an inline value utility; all 22 existing call sites remain unchanged.

- [x] Move the exact old helper body from scheduler to values header. Compile
 and run the existing full normal scheduler suite; expected 0. Record exact
 function-body relocation and unchanged scheduler source outside that removal.
- [x] Add TestBitInversionMarkers to default symbolic suite with literal
 01x?/10x?, ?x/?x and empty pairs plus disabled identity. Run it against the
 moved old body; expected exit 1 with the missing-marker assertion. Flip only
 binary digits, run the full symbolic suite GREEN,retain x and ?.
- [x] Freeze final source and run full make check with exact pinned ANTLR
 reference/runtime configured. Rebuild all 48 tracked products, run 15 SAN native
 suites and affected SAN CLI modules, three-repeat normal/static grids of 57 rows,
 C++ quality and source-build/install. Expected no failed/skipped required
 checks; all 114 benchmark processes meet 10s/512MiB. Package six exact members
 and verify 4,136 inputs / 4,133 unaffected, 48 products and 117 stashes.
- [x] Commit selected diff; task-done: python3 tests/.task231-check.py.
 Obtain one fresh whole-branch review;one blocking RED-to-GREEN repair wave
 if needed, no rereview. Record every Minor and declined judgment.
- [x] Merge to master, verify copied qualified products and relevant modules,
 push, archive owned state, retire branch and commit/push tracker closure.

Completed at `db8ac9c`, merged and pushed as `47335aa`. Final review:
0 Critical, 0 Important, 0 new Minor findings. The inherited marker finding is
resolved; 0 findings remain deferred. All 38 qualification gates and nine
merged checks pass; 117 stashes are preserved. Evidence:
`build/capture-marker-inversion-20261129/`.
