# Wide caller-mask receipts (Task227)

Close Task161's unmeasured caller-width cost and Task226's harness wording note.
Add --width (integer>=3, default4) to benchmark_mixed_callback_groups.py and
fixture(targets,mode,width=4). Reuse the existing fixture helper and replace its
controlled four-bit declarations with the requested width; create spare ports
at the same width. For widths>4 set bit min(width-1,31) in each of four distinct
probe values, keeping values uint32-compatible and proving data above the old
nibble. Default4 fixtures remain byte-identical for every existing mode/caller.

Make receipt geometry width-aware: width field, width*targets declared bits,
2*width input bits, width times actual source/generated operand counts. Keep
measured Applies/frames/endpoints/postconditions/getters and exact replay checks.
Expected zero scan fields remain labelled expected. Generated getter replacement
and note expectations use the actual four probe values. Select the smallest
requested target count for the sanitizer control; default64/256/1024 retains64,
and custom small grids now execute their sanitizer control instead of skipping.
Preserve30s process and10s/512MiB acceptance bounds, flags and dependencies.

Approaches: a private one-off measurement would remain hard to reproduce; a
new driver would duplicate existing replay/counter checks. Choose the existing
width-aware driver with one optional dimension. Maintain a real32bit/four-target
11row regression on every native variant, including exact full-word output and
literal2147483649..2147483652 notes; invalid width2 rejects before receipt writes.
Old driver must fail the positive command by assertion before implementation.
Prove default4 fixture compatibility against parent source across existing modes
and sizes, and exercise the mixed-alias caller that reuses fixture's default.

Discovery establishes real limits, not a speedup:128bits/64targets takes9.095s
normal and sanitizer hits its native time limit;32bits/64targets and64bits/16
sanitizer source cases exceed512MiB despite correct output. Preserve all receipts.
Qualify the predeclared grid widths4/16/32/64/128,targets4/16,normal and static
current products, real sanitizer sample4,three repeats/source-flat-generated:
ten complete reports570rows under unchanged bounds. Full mixed module normal/
static/SAN has20distinct methods in three reports(60executions),including the
new32bit/four-target check. Broader large-scale optimization remains item10.

Only mixed benchmark, existing mixed test, guide/tracker/spec/plan change:
two Python files and four Markdown files;4,135inputs/4,133unaffected/48unchanged
products/117stashes/six exact package members. Retain broad/native/build evidence
by identity, no fresh such claims. Parent master 50f13241a55d075fe9a8c787246928be4074d214; branch codex/wide-caller-receipts.
Standing question opt-out,inline and merge/push authorization apply. One fresh
whole-branch review,one blocking repair wave if needed,no rereview. Four inherited
findings minus two candidate closures leaves two before new findings. Archive
only owned state,retire branch,preserve worktree/siblings. Item1 stays excluded;
broader original tasks remain open. Correct Task226 wording to two distinct
harness methods run in both variants,four executions,without changing receipts.

The maintained width test also executes minimum width3 successfully after
checking width2 rejection/receipt preservation; the four probe values must fit
that accepted boundary. This adds one small11row run per native configuration.

Discovery provenance: the initial128bit/64target source used original small
values1..4. Subsequent16/32/64/128bit probes used the stated upper-bit value
pattern. These are boundary measurements with distinct payloads/scales,not an
old/new matched performance comparison. Final grid uses the maintained pattern.

Review repair: validate each actual p/spare binary word against full-width probe
words before publishing a receipt. A maintained64bit run checks leading zeros;
a wrapper delegates to the real native product and truncates only those words.
The previous driver falsely accepts11rows; the repaired driver must reject
before overwriting a retained receipt. Full mixed module now has20methods.
