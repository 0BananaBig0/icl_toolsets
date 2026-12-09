# Wide caller receipts implementation plan (Task227)

> **For agentic workers:** Use superpowers:executing-plans inline with one fresh whole-branch review.

**Goal:** Reproduce wider caller masks with honest geometry and measured limits.
**Architecture:** Existing fixture/driver gets one width dimension and small SAN sampling.
**Tech Stack:** Python unittest/subprocess, unchanged native products and limits.
**Spec:** docs/superpowers/specs/2026-11-29-wide-caller-receipts-design.md.

## Global constraints

Parent master 50f13241a55d075fe9a8c787246928be4074d214; branch codex/wide-caller-receipts.
Two existing Python files plus guide/tracker/spec/plan only. Preserve all48native
products,4,133unaffected inputs,117stashes and30s/10s/512MiB limits.
Default4 fixture tuples remain byte-exact; counts helper/callers stay compatible.

## Review focus

- Width must describe actual full native words,not just an echoed argument.
- Upper-bit caller goals/notes must survive source,flat and generated getters.
- Small custom grids must execute a real sanitizer control; default sampling stays64.
- Default4 aliases and every mode remain byte-compatible with parent fixtures.
- All measured failures and bounds stay visible; no general scalability claim.

### Task 1: qualify wider caller receipts

**Files:** tests/src/pattern/benchmark_mixed_callback_groups.py;
tests/src/pattern/test_mixed_callback_groups.py; docs/src/pattern/pattern-generation.md;
tracker/spec/plan; private tests/.task227-*;build/wide-caller-receipts-20261129.
**Interfaces:** fixture(targets,mode,width=4), actual receipt JSON and existing
mixed-alias fixture caller. One task; no inter-task dependencies.

- [x] Add32bit/four-target maintained11row regression,full word/literal notes,
 expected dimensions and invalid-width receipt preservation. Full normal module
 expected19methods/one assertion failure/zero errors on old --width parser.
- [x] Add width/probe values,correct counters and smallest-size SAN sample.
 Prove default4 fixture tuples identical to parent and full normal module GREEN.
- [x] Run full mixed modules normal/static/default-leak SAN:60executions/no skips.
 Run ten wide-grid reports:five widths,two current variants,three repeats,
 targets4/16 and actual SAN sample4; expected570rows all under unchanged bounds.
 Run existing mixed-alias module normal/static/SAN; expected all methods0.
- [x] Clarify guide and Task226 wording;package six exact files,verify inputs/
 products/retained evidence/whitespace. Commit selected diff;task-done command:
 python3 tests/.task227-check.py. Fresh whole-branch review,one repair wave if needed.
- [x] Merge,verify,push,archive owned state,detach retained worktree and retire
 branch;close tracker and push. Keep measured failures and broader open items.

The maintained width test also executes minimum width3 successfully after
checking width2 rejection/receipt preservation; the four probe values must fit
that accepted boundary. This adds one small11row run per native configuration.

Review repair: validate each actual p/spare binary word against full-width probe
words before publishing a receipt. A maintained64bit run checks leading zeros;
a wrapper delegates to the real native product and truncates only those words.
The previous driver falsely accepts11rows; the repaired driver must reject
before overwriting a retained receipt. Full mixed module now has20methods.

Completed at `a8cbc3a`, merged and pushed as `9b0e5ae`. Final review
disposition after one repair:0Critical/0Important/0newMinor. Two inherited findings resolved;
2 remain deferred. Twenty scoped qualification gates and seven merged
checks pass; all117stashes remain. Evidence: `build/wide-caller-receipts-20261129/`.
