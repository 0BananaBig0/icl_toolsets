# Opaque annotation parser copies (Task228)

Resolve Task174's rejected oversized-mask parser-copy finding in
ReadOpaqueChildHistoryNote. Keep the existing prefix, comment/status tags,
locale whitespace, exactly three fields, lowercase binary alphabet, root/child
interface validation and1,048,576bit mask limit. Parse non-owning token views;
reject an oversized mask before copying it and copy an accepted mask once.
Node-name lookup still creates its existing bounded-by-name lookup strings.
This targets avoidable whole-annotation/mask copies,not every allocation in Tcl,
file parsing or arbitrary node-name lookup. No new limits or public API changes.

Approaches: pre-capping total annotation bytes would reject valid whitespace or
long names; changing public Netlist lookup types broadens the change. Choose a
local view tokenizer using the current C++ locale whitespace facet. It scans
input linearly with constant extra token space; accepted output owns its mask.

Prove the actual old native generator allocates more payload-sized blocks for
an oversized recognized annotation than an equal-length inert-prefix control.
Reuse the project's LD_PRELOAD allocation-measurement approach with a standalone
benchmark under tests/src/pattern. Compare matched process commands and actual
outputs at two rejected mask sizes; retain parent baselines and exact counts.
Do not preload sanitizer processes. Fresh normal paired measurements
must remove the parser's excess allocations; report runtime/RSS without an
unmeasured global speedup claim. Normal and default-leak SAN native opaque tests
cover valid whitespace/tags, malformed fields and the rejected mask boundary.
Run affected full CLI modules, native suites, quality and packaging; retain or
rerun wider checks according to exact source/product impact.

Standing question opt-out and inline/integration authorization apply. Parent
master a5789a85f175d4c1f6e09899463fa4146006922f; branch
codex/opaque-annotation-copy. Preserve117stashes,worktree/siblings and item1
exclusion. One independent whole-branch review,one blocking repair wave,no
rereview; two inherited findings minus one candidate leaves one before review.
Broader original items stay open. Archive only owned task state and retire the
completed branch after merge/verification/push.

Allocation interposition measures the dynamic normal product. Fully static
products cannot load LD_PRELOAD; static and sanitizer products receive fresh
functional/native replay checks without an allocation-counter claim.

The original Task174 reviewer probe uses oversized masks with ordinary client
names and records three payload copies per direct parser call. The matched
generator baseline records six excess allocations; repaired pairs record zero.
Reproduce with a dynamic normal product:

    python3 tests/src/pattern/benchmark_opaque_annotation_allocations.py build/icl-pattern-generation /tmp/opaque-note-copies

The full repository check passes228Python reports/3,593reported methods,with
five optional reference-ANTLR skips (3,588executions). Restore the original
parser commit333f8bc7a54964138ac14a34fde9e942c496436d and runtime4.7.2 under
owned/tmp; all six adapter methods then pass with zero skips. Retain both
configurations and source archive checksums. The skipped suite is rerun alone
on unchanged code; do not relabel the full command as a no-skip invocation.
Final scoped qualification has33gates,including that reference follow-up.
