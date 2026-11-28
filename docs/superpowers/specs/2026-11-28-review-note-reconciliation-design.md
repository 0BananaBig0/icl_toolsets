# Review-note reconciliation (Task225)

Reconcile three nonblocking notes against current evidence, without changing
producer or test behavior. Correct Task224 normal/SAN four-decimal wall times
to nearest rounding2.0245/8.1866 in tracker and Task224spec; static1.9244 is
already correct. Preserve raw receipts, measured RSS and all memory-scope limits.

Task157's native test asserts SerializeIcl(restored)==text in each of three
rounds before checking restored properties. Therefore text is already a fixed
point; passing the serialized output onward yields identical bytes. Re-reading
the same text does not weaken that assertion. Close this as an already-satisfied
canonical fixed-point contract, supported by fresh normal/SAN flatten suites;
do not add a redundant state assignment or claim a producer repair.

Task160's header-only physical success performs no CSU, scan or Apply. Document
this intentional no-operation result separately from physical capability;
stateful ordinary and raw scans on the opaque topology retain rejection and
old-output preservation. Verify all three cases on normal/static/default-leak
SAN products and run the existing opaque-child module on all three. Close the
consistency note by explaining this existing behavior, without claiming opaque
physical support or changing any guard.

Approaches: adding guards to reject an operation-free file or changing an
already-fixed-point loop would alter correct existing behavior or add redundant
code. Choose source-backed adjudication and local documentation corrections,
with one independent review confirming both interpretations before integration.
Also reconcile five stale integration statements for Tasks155/156/158 in the
current tracker against their recorded integration and master ancestry; preserve
historical qualification counts and broader open items.

Only tracker, Task224spec and this spec/plan change: four Markdown files;
4,135unchanged inputs/48unchanged products/117stashes/four exact package members.
Fresh checks: two flatten native suites, three opaque-child reports57methods,
nine direct CLI cases; package/whitespace/identities and retained broad/build
receipts. This is documentation and current-behavior review, with no invented
RED or product repair. Parent master eb4f16c4ad9c2e6b0f9cd9775dbaa6d2b574eec4; branch codex/review-note-reconciliation.
Standing question opt-out, inline and merge/push authorization apply. One fresh
whole-branch review; regrade findings by effect, blocking doc corrections in one
wave if necessary, no rereview. Seven inherited notes minus three candidate
closures leaves four before new findings. Archive only owned state; preserve
reusable worktree and unrelated state. Broader original tasks remain open;
item1 stays excluded.
