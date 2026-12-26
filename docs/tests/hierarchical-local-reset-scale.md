# Hierarchical local reset at scale

**Current scope** includes files for which each Tessent run takes less than
30 minutes. The 513-, 2,545- and 25,450-element cases all passed. The other
two sizes appear only as historical measurements. The retained
`summary-under-30m.json` contains the three qualifying cases.

This campaign tests whether the generator can discover, release and retain
four nested resets per domain. It uses one complete design per size and two
callers with the same payload operations. Only the explicit caller contains
release commands. The [source generator](../../tests/src/pattern/local_reset_scale.py)
writes both callers from one event stream and audits the instance edges.
The [independent replay](../../tests/src/pattern/local_reset_scale_check.py)
derives the requested events separately.

## Network and workload

| Case | Domains | Banks per domain | SIBs | Payload TDRs | Reset TDRs | Total | Reset share |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| hundreds | 1 | 4 | 257 | 252 | 4 | 513 | 0.780% |
| thousands | 1 | 20 | 1,281 | 1,260 | 4 | 2,545 | 0.157% |
| ten_thousands | 10 | 20 | 12,810 | 12,600 | 40 | 25,450 | 0.157% |
| hundred_thousands | 100 | 20 | 128,100 | 126,000 | 400 | 254,500 | 0.157% |
| millions | 1,000 | 20 | 1,281,000 | 1,260,000 | 4,000 | 2,545,000 | 0.157% |

These are construction counts. Each SIB, release bit and eight-bit payload
counts once. Every bank has 63 individually gated payloads. Every payload has
exactly four reset ancestors. Global reset clears each release latch and holds
the storage behind it at zero even when the segment is hidden. After global
reset, only the first stage can retain a one. A child's write needs its parent
released **before** that update.

The caller writes and reads the first payload of the first bank and the last
payload of the last bank. It overwrites and reads the first, then checks that
the second retained its value. After all domains it reads the very first byte
again. This visits all reset chains and two payloads per domain. It does not
exercise every payload individually.

Only SIBs, payload TDRs and local-reset TDRs store scan data in the network.
Each SIB has a select expression (`sel & open`) and a bypass `ScanMux`.
Each reset TDR drives its child through a `DataMux` and `ToResetPort`,
implementing `parent_reset OR NOT release`. The TAP and BSDL provide access.

## What qualifies

| Stage | Required evidence |
| --- | --- |
| T1 | A fresh Tessent process reads the original ICL with the AccessProbe BSDL and executes the entire explicit caller. It exports a complete oracle procedure. This gate precedes every native operation on the case. |
| N1 | The native generator schedules the explicit caller unchanged. Check the nearest reset associations, every requested event and exact replay. |
| N2 | A separate invocation receives only the implicit caller, ICL and BSDL. The generated caller must match the explicit projection. Repeat it and replay the scheduled frames. |
| T2 | A fresh Tessent process executes exactly N2's published `released.pdl` with the original setup. The T1 receipt cannot authorize this step even when both submitted programs have identical bytes. |
| E | Replay four resolved schedules against the event model. Independently invoke each vendor procedure through the generator and compare every resolved apply in order with its original export. |

The model checks old-route capture and update, masks, held reset storage,
transient changes, release order, persistence, observations and final bytes.
It counts additional Tessent capture checks separately. Different access
opcodes for the same interface and different SIB routes can produce different
shift totals. The two reverse comparisons each require exact ordered groups.
These are logical scan checks. The campaign does not certify physical pin
waveforms, timing, STIL or strict IEEE acceptance.

## Reproduce

Use a fresh run directory below the ignored report root. Build the generator
and trace helper using the [build instructions](../src/pattern/pattern-generation.md).
The [checkpoint runner](../../tests/src/pattern/run_local_reset_scale.py)
expects both binaries in the same directory. The offline tests use stubs.

```sh
set -eo pipefail
make build/icl-pattern-generation build/pdl_pattern_trace
runner=tests/src/pattern/run_local_reset_scale.py
python3 -B tests/src/pattern/test_local_reset_scale.py -v
gen="$PWD/build/icl-pattern-generation"
trace="$PWD/build/pdl_pattern_trace"
mkdir -p .worktrees/reset-scale-evidence
run=$(mktemp -d "$PWD/.worktrees/reset-scale-evidence/run_XXXXXXXX")
id=hundreds
case_dir="$run/test_$id"
python3 -B "$runner" generate --run "$run" --case "$id"
python3 -B "$runner" prepare-vendor --case-dir "$case_dir" --stage T1 --seconds 120
```

Follow the [remote organization rules](tessent-oracle.md) and the site's
licensed execution procedure. For each vendor step verify the installation,
available license, disk and RAM. Use a new attempt directory on the approved
EDA host. Copy only the stage's `bundle/`, `tests/tessent_oracle.py` and
`tests/src/pattern/local_reset_scale_job.py` into it. The launcher checks
the input inventory and both Python files against the request. In that
directory run the following in the initialized login shell.

```sh
python3 -B local_reset_scale_job.py bundle \
  /data/eda/mentor/tessent_2026/tessent_2026.2/bin/tessent
```

Retain the entire executed bundle, including `launch.json`, and copy it
back as `T1/returned/`. Do not overwrite the prepared copy. Check the
process status before import. The importer checks the selected executable,
commands, version, logs, launch request, original inputs and exported body.

```sh
python3 -B "$runner" accept-vendor --case-dir "$case_dir" --stage T1 --returned "$case_dir/T1/returned"
python3 -B "$runner" native --case-dir "$case_dir" --stage N1 --generator "$gen"
python3 -B "$runner" native --case-dir "$case_dir" --stage N2 --generator "$gen"
python3 -B "$runner" prepare-vendor --case-dir "$case_dir" --stage T2 --seconds 120
```

Run the same remote procedure for the **new T2 bundle** and return it to
`T2/returned/`. Then run

```sh
python3 -B "$runner" accept-vendor --case-dir "$case_dir" --stage T2 --returned "$case_dir/T2/returned"
python3 -B "$runner" compare --case-dir "$case_dir" --generator "$gen" --trace "$trace"
```

Repeat from `generate` for `thousands` and `ten_thousands` in the same run
directory. The recorded vendor budgets were 180 and 360 seconds respectively.
Verify the three qualifying cases without launching another process on the EDA
host. This rechecks the receipt chain, current binary hashes, saved command
roles, coverage and both reverse traces.

```sh
PYTHONPATH=tests/src/pattern python3 -B - "$run" <<'PY'
import sys
from pathlib import Path
from run_local_reset_scale import verified_stages

for name in ('hundreds', 'thousands', 'ten_thousands'):
    case = Path(sys.argv[1]) / ('test_' + name)
    for receipt in verified_stages(case):
        if 'vendor' in receipt and not 0 < receipt['vendor']['tool_s'] < 1800:
            raise SystemExit(f"{name} outside the time budget")
    print(name, 'PASS')
PY
```

The original `summarize --run "$run"` command checks all five sizes.
Its nonzero exit records the incomplete historical campaign. Archive failed
attempts and any invalidated successors, including their receipts, before retrying. A change
to the original design, binding or callers requires a fresh T1.

## Capacity

At revision `121a0fdb`, N1 exhausted the scan solver budget on the 513-element
case and the event budget on the 2,545-element case. Both stopped on the first
release. The 25,450-element case hit the scheduler's structural limit.
The [compact scheduler](../src/pattern/pattern-generation.md#repeated-scan-segments)
checks repeated module templates, tracks changed instance state and opens
the requested domain in parent-first order. It closes the previous entrance
on the same update. This avoids constructing a solver graph of every leaf.
The general solver still handles inputs outside the proven profile.

Every data frame still shifts all domain selectors. Visiting D domains can
therefore require quadratic output in D. The trace helper writes one resolved
group at a time, and the comparator reads the groups incrementally. The
generator still holds its source and output in memory. A complete replay
that preserves its caller also retains a source-sized copy.

## Run 20261226_01

The retained local root is `.worktrees/reset-scale-evidence/run_20261226_01/`.
The EDA host retains vendor attempts below
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_hierarchical_local_reset_scale/run_20261226_01/`.
The run used the default generator mode and Tessent Shell 2026.2. Each
`test_<id>/stage/` directory contains the original input inventory and
verified receipts. See `summary.json` for per-process timing, emitted sizes,
active path lengths, shift counts and schedule differences. See
`remote-preflight/` for the executable hashes and remote session records.
The workstation and EDA host clocks differed. To verify order, follow the
local predecessor digests and the unique request nonce in each remote launch
record. Comparing timestamps across the two hosts can reverse apparent order.

The following cells show **wall seconds / peak child RSS in KiB**. Construction
uses GNU time for the complete Python process. Vendor wall time covers the
remote launcher and its child processes. Native and comparison times include
stage processing after prerequisite checks, with the largest measured child
RSS. The Python comparison driver's own peak is recorded separately in
`compare.time`. File transfer, queueing and previous failed attempts are
excluded. The samples measure completion under these conditions, without
establishing a latency guarantee.

| Elements | Construction | T1 | N1 | N2 | T2 | E |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 513 | 0.07 / 23340 | 7.254 / 575116 | 0.183 / 12716 | 0.246 / 12728 | 7.303 / 578696 | 0.233 / 12896 |
| 2,545 | 0.07 / 23828 | 7.506 / 594472 | 0.181 / 12828 | 0.246 / 12892 | 7.554 / 583064 | 0.236 / 12956 |
| 25,450 | 0.09 / 23872 | 36.313 / 807548 | 0.323 / 14584 | 0.382 / 14460 | 36.254 / 812236 | 0.517 / 14868 |
| 254,500 | 0.33 / 23792 | 3156.833 / 3022300 | 1.140 / 44960 | 1.110 / 45124 | 3172.963 / 3015644 | 4.713 / 66340 |
| 2,545,000 | 2.64 / 24564 | Cancelled | Blocked | Blocked | Blocked | Blocked |

The coverage columns below count effective changes and requested reads,
excluding retained scan loads and extra vendor comparisons. A pass requires
matching projections from all four schedules and both reverse comparisons.

| Elements | Domains | Releases | Reassertions | Targets | Writes | Reads | Known bits | Shifts N2 / T2 | Equivalence |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| 513 | 1 | 4 | 0 | 2 | 3 | 5 | 40 | 1,411 / 834 | PASS |
| 2,545 | 1 | 4 | 0 | 2 | 3 | 5 | 40 | 1,667 / 1,074 | PASS |
| 25,450 | 10 | 40 | 0 | 20 | 30 | 41 | 328 | 18,250 / 11,109 | PASS |
| 254,500 | 100 | 400 | 0 | 200 | 300 | 401 | 3,208 | 324,970 / 236,199 | PASS, over budget |
| 2,545,000 | — | — | — | — | — | — | — | — | Excluded during T1 |

For the first three sizes the original resolver and the compact reader
produced byte-identical JSON for all twelve traces. Their `parity/` directories
retain the original resolver output. The original N1 failures under the same
180-second and 20,480 MiB process limits remain in `attempts/original/`.
The three failures took 2.81, 3.57 and 1.83 seconds and reached 133,004,
214,464 and 429,424 KiB respectively. The corresponding new generation
processes completed in 0.06, 0.05 and 0.06 seconds with 12,468, 12,728 and
14,400 KiB peaks. The original processes stopped before producing a schedule.

At 254,500 elements the original resolver failed on N1 at
`core.d0064.b18.p45` with an ICL object expansion limit after 8.87 seconds
and 1,814,020 KiB peak RSS. The new reader resolved that trace in 0.18 seconds
at 25,540 KiB. Original-resolver parity at this size is unavailable. The
independent checker verified all four projections and both reverse paths.
N1 also verified all 128,400 nearest reset associations.

### Attempts excluded from qualification

- A separate synthetic one-bank diagnostic reached the trace reader's limit
  before receiving T1 approval. This breached the vendor-first rule. Its
  reconstruction and record are under `diagnostic-ungated/`. It contributes
  no qualification or performance evidence. All five campaign designs stayed
  behind the T1 gate.
- The 2,545-element T2 launcher initially passed a file left in a shell loop
  variable instead of the Tessent executable. The operating system denied
  execution. The run used a fresh request and the verified binary for its
  successful second attempt.
- At 254,500 elements, the first T1 timed out at 900 seconds after logging
  312 applies. The second completed all 1,101 applies and produced an export
  after its SSH session ended. Loss of the Python parents prevented the
  required process receipts. Both attempts remain under `attempts/`. The
  replacement launch protects the complete process chain from SSH loss.
- The 2,545,000-element case exceeded the revised cutoff during T1. The
  process was stopped after about 2 hours 55 minutes with 348 of 11,001
  applies logged and a sampled RSS of 19,378,644 KiB just before termination.
  That sample is not a peak measurement. No T1 receipt was accepted and no
  native tool ran on this design.

### Repository checks

`regression-04.log` records the successful combined dynamic, static, static
runtime and static flatten checks. The run used the installed ANTLR reference,
reached 342 grammar and 120 scanner rules and passed 11,240 IEEE checks.
`static-02.log` records the static IEEE checks, seven offline Tessent goldens
and 114 directional round trips. The three executable hashes in
`binary-02.sha256` matched after rebuilding. `focused-03.log` records 40
offline campaign tests, 26 oracle tests, 34 local-reset tests per generator
and 18 trace tests. Formatting and naming checks passed in `style-04.log`.
