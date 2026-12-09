# Generic AccessLink export implementation plan

> Execute inline with superpowers:executing-plans and one fresh whole-branch review.

**Goal:** Preserve opaque generic controller source through flat serialization.
**Spec:** docs/superpowers/specs/2026-11-29-generic-access-link-export-design.md.
**Stack:** Existing C++17 parser, Netlist, serializer, native tests and batch audit.

## Global constraints

Start at master de5d862e9e70df5d2ebb24011088ea677f36bd76. Change only the ten
selected files; retain 117 stashes and foreign/sibling worktree state. No new
product dependency, controller interpretation, PDL mode, metadata version or
resource-limit relaxation. Preserve standard TAP serialization/binding behavior.

## Review focus

- Rewrite the actual declaration name, including nonreserved keyword names;
  preserve controller text, comments, quoted braces and every opaque payload byte.
- Separate files and repeated instances must use the correct owning document.
- Restored logical scopes must not redirect AST spans into synthetic documents.
- Source ownership and Netlist copies must survive Design destruction.
- Share source payloads and use indexed lookups; avoid scans per instance.
- Prove genuine generic acceptance while retaining standard and native binding
  boundaries; keep registry changes tied to actual batch results.
- Benchmark assertions must validate actual bytes and actual executed cases;
  no unsupported parent performance comparison or global speedup claim.

### Task 1: round-trip generic declarations

**Files:** src/pattern/pattern_netlist.h; src/pattern/pattern_netlist.cc;
src/pattern/pattern_flatten.cc; tests/src/pattern/pattern_flatten_test.cc;
tests/tests/src/pattern/test_audit_model_corpus.py;
tests/cases/model_source_acceptance.json; docs/src/pattern/pattern-generation.md; tracker/spec/plan;
owned tests/.task232-* and build/generic-access-link-export-20261129/.

**Interfaces:** Netlist indexes generic AstStatement pointers to their shared
ParsedDocument. AddScope records ownership. Declaration exports that source
slice with only the name token replaced; standard links keep the old error.
No new native test command-line interface is introduced.

- [x] Add functional native generic tests and update the audit fixture with
  required generic success plus a standard-link unsupported control. Build/run
  against old producers: expected actual native unsupported-serialization RED
  and required-generic audit RED, not compiler/link failures.
- [x] Add the shared source index and generic export branch. Run full normal
  native flatten and audit suites GREEN. Move exactly the newly canonical
  generic-only corpus entries into required; preserve all other outcomes.
- [x] Freeze final code and run full configured make check, all 48 product
  builds, 15 leak-enabled SAN native suites, full normal/SAN audit tests and
  default-model corpus checks (existing 500 ms allocator-release profile for
  sanitizer corpus measurements), 12 quality checks, 12 bounded measured processes,
  source build/install, ten exact package members and 4,136 input identities.
  Required checks must pass without skips or relaxed bounds.
- [x] Read the full selected staged diff, commit, then task-done:
  python3 tests/.task232-check.py. Obtain one fresh whole-branch review.
  Regrade findings; fix blocking findings in one verified test-first wave and
  defer Minors without a second review. Record every ruling and declined judgment.
- [x] Merge into master and verify source/product identities and affected
  native/audit behavior. Push, archive only owned state, detach the reusable
  worktree, safely retire the merged branch and commit/push closure bookkeeping.

Completed at `9c7ca27`, merged and pushed as `7855e2c`. Final review:
0 Critical, 0 Important, 2 new Minor findings; 2 remain deferred. All
48 qualification gates and seven merged checks pass; 117 stashes preserved.
Evidence: `build/generic-access-link-export-20261129/`.
