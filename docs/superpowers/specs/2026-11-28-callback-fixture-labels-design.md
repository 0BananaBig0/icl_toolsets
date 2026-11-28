# Callback fixture receipt labels (Task224)

Close Task153's misleading fixture-dimension labels. Rename applies to
fixture_applies and operand_bits_per_apply to fixture_operand_bits_per_apply
in benchmark_callback_execution.py. Values remain the original four-group,
four-bit-per-target callback fixture dimensions. Controls access one endpoint
per group; generated replay expands its own Apply structure. The explicit
fixture prefix makes this scope clear without claiming executed-work counters.
Keep all commands, inputs, outputs, hashes, measurement and checks unchanged.

Approaches: adding a Tcl input/output counter would add parsing and native-work
claims; only fixture labels are required. Choose two explicit key names and a
local guide clarification. Historical51process measurements and archived old
receipts stay historical. No speedup claim.

Add one maintained test to test_callback_execution.py: run the actual driver
with supplied binary as current and parent, repeats1, then require all21rows
across64/256/1024targets and seven owner/mode combinations per size. Require both
fixture-prefixed keys, values4 and4*targets, and no old keys. Old driver output
must fail by assertion before changing it. This current/current run tests schema
and exact replay; it makes no historical parent performance claim. Use a120s
test subprocess bound, retaining the driver's180s per-process limit. Discovery
normal21rows peaked at2.0711s per process/106992KiB; keep workload and record
current comparable summary metrics without claiming an improvement.

Run full module normal/static/default-leak SAN: three reports41methods each,
123total/no skips, including63actual benchmark rows. Two Python files plus guide/
tracker/spec/plan change:4,135inputs/4,133unaffected/48unchanged products,
117stashes/six exact package members. Retain broad/native/build evidence by
identity. Parent master 86396ae9c4fce9f20a9783cf994e2f11c3f4f60f; branch codex/callback-fixture-labels.
Standing question opt-out, inline and merge/push authorization apply. One fresh
whole-branch review and one blocking repair wave if needed; no rereview. Seven
inherited findings minus one candidate closure leaves six before new findings.
Archive only owned ledger/helpers, retire branch, preserve reusable worktree and
unrelated state. Broader original tasks remain open; item1 stays excluded.

The existing callback-execution driver has a 180s per-process timeout and no RSS
acceptance cap. Final peaks are 2.0246s/107256KiB normal,1.9244s/107344KiB static
and8.1867s/551452KiB sanitizer (about538.5MiB). These are measurements for the
unchanged workload, not a512MiB memory qualification or speedup. Other benchmarks'
limits remain unchanged. The maintained whole-driver test uses120s.
