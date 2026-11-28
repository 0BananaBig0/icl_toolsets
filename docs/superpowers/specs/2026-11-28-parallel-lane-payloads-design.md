# Parallel lane payloads (Task223)

Close Task155's equal-width lane oracle finding. Distinct modeled lanes must
receive distinct first-stage payloads so exchanged histories cannot satisfy
identical expectations. Keep the existing repeated upper-bit pattern and encode
the lane index in the low min(width, max(1, (lane_count-1).bit_length())) bits.
Build payloads before combining scalar widths; the scalar control loads their
concatenation. Opaque lanes retain unknown captures. Both stages, capture-before-
update checks, implicit fills and all original matrix shapes stay intact.

Approaches: random payloads reduce reproducibility; wholly unrelated constants
would lose the matched scalar control. Choose deterministic low lane tags and
reuse all existing native capture assertions. Qualified scales have 8/32/64
lanes of at least32 bits, the unequal [4,2] smoke shape and one long skewed lane.
For arbitrary narrower lanes, tags may truncate; no claim says a width can
encode more distinct indices than its bit capacity.

Two maintained controls: literal [4,4] parallel captures must be0,0,8,9; scalar
capture must be0,0x89 and opaque captures remain unknown. A negative swaps all
lane getter targets while retaining scan loads: old identical words falsely
pass, new tagged words fail at actual return mismatch1/0 and preserve old output.
Observe RED before editing the fixture, then full GREEN normal/static/default-
leak SAN: three reports,18methods each/54total methods/zero skips. Run full93row matrices normal and
static, and9row SAN smoke:195positive rows plus three actual immutable historical
parent negative controls. Do not fake parent failures. Preserve45s/512MiB replay
and60s process bounds; no speedup claim or sanitizer large-matrix claim.

Only benchmark_modeled_parallel_raw.py, test_modeled_parallel_raw.py and tracker/
spec/plan change. Preserve4,133unaffected of4,135inputs,48products,117stashes;
package five byte-exact members. Retain prior broad/native/build evidence by
identity. Parent master 712398ac42e0efe23001488e79712779c2d5bb21; branch codex/parallel-lane-payloads.
Standing question opt-out and inline/merge/push authorization apply. One fresh
whole-branch review, one blocking repair wave if needed, no rereview. Eight
inherited findings minus one candidate closure leaves seven before new findings.
Archive only owned ledger/helpers and retire branch; preserve reusable worktree
and unrelated state. Broader original tasks remain open; item1 stays excluded.

Qualification correction: current implicit-lane outputs contain history-omission
notes that quote iScan. Count actual iScan command lines rather than substring
occurrences while retaining exactly2*lane_count fields. The first full matrix
passed90rows and then falsely rejected128valid commands plus quoted notes;
archive that RED. The maintained positive control also covers implicit [4,4]
captures0,8. Restart final suites and matrices; no native change or limit change.
