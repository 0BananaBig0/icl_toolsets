# Hierarchical local reset at scale

**Routine checks** require each Tessent process to finish in under 30
minutes. Only the [all-cases campaign](#all-cases-campaign) includes the
longer `hour` case. The [four new examples](#sub-100000-examples) include a shared
control domain with three 1,000-bit registers. The earlier 513-, 2,545- and
25,450-element cases passed in run `20261226_02`. Its retained
`summary-under-30m.json` covers those three cases. The two larger designs
from the original series appear only as historical measurements.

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

## Sub-100,000 examples

| ID | Domains | SIBs | Payload TDRs | Reset TDRs | Total elements | Payload width |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| d05 | 5 | 6,405 | 6,300 | 20 | 12,725 | 8 |
| d20 | 20 | 25,620 | 25,200 | 80 | 50,900 | 8 |
| d39 | 39 | 49,959 | 49,140 | 156 | 99,255 | 8 |
| wide | 1 | 1 | 3 | 4 | 8 | 1,000 |

The first three use the same workload and 20 banks per domain. In `wide`,
the single SIB opens a path through four reset TDRs and three adjacent
registers. Module `Domain` declares `tdr0[999:0]`, `tdr1[999:0]` and
`tdr2[999:0]` together. They share `ijtag_ce`, `ijtag_se`, `ijtag_ue`
and `ijtag_reset`. The parent connects the enables to its capture, shift
and update ports. The fourth reset stage drives the shared reset through
`d0000.ijtag_to_reset`. The path grows from one bit to 3,005 bits.
Bit 0 of each payload feeds the next register or the module output.

The wide caller fills successive registers with 125 copies of byte `A5`,
`3C` and `96`, reading each back before the next write. It replaces
`tdr0` with 125 copies of `5A`, reads it and checks that `tdr1` and
`tdr2` retained their original values. Six reads compare 6,000 bits across
3,000 distinct payload bits. Each scan can observe all three self-captures.
When a vendor frame compares all three, the checker verifies every bit and
credits at most one requested read on a stable frame. The full comparison
alone cannot identify which sibling the caller named. The source audit
and target-specific native traces check that distinction.

## What qualifies

| Stage | Required evidence |
| --- | --- |
| T1 | A fresh Tessent process reads the original ICL with the AccessProbe BSDL and executes the entire explicit caller. It exports a complete oracle procedure. This gate precedes every native operation on the case. |
| N1 | The native generator schedules the explicit caller unchanged. Check the nearest reset associations, every requested event and exact replay. |
| N2 | A separate invocation receives only the implicit caller, ICL and BSDL. Its rewritten caller must match the explicit input. Running that rewrite must reproduce N1 without adding releases. Replay N2's scheduled frames exactly. |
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

For the four new cases, use a separate empty run directory and repeat the
five stages above for each ID in the [examples table](#sub-100000-examples).
Use `--seconds 1790` for both vendor preparations. Verify the four receipt
chains and write `summary.md` and `summary.json` with

```sh
python3 -B "$runner" summarize --examples --run "$run"
```

The command exits nonzero if any comparison is incomplete. For a completed
case, `elapsed_s` spans the start of T1 preparation through publication of E
on the workstation clock. It includes transfers, waiting and local checks.
Vendor tool time and peak child RSS appear separately in the JSON.

`summarize` reports times without enforcing the budgets. After it succeeds,
run this separate check even if you changed `--seconds`. Each T1 and T2
tool time must be positive and below 30 minutes. The total elapsed time
for `d39` must be positive and below one hour. Reject the run if either
check fails.

```sh
python3 -B - "$run/summary.json" <<'PY'
import json
import sys

with open(sys.argv[1]) as source:
    cases = json.load(source)
for name in ('d05', 'd20', 'd39', 'wide'):
    for stage in ('T1', 'T2'):
        seconds = cases[name][stage]['tool_s']
        if not 0 < seconds < 1800:
            raise SystemExit(f"{name} {stage} outside budget at {seconds} s")
elapsed = cases['d39']['elapsed_s']
if not 0 < elapsed < 3600:
    raise SystemExit(f"d39 outside elapsed time budget at {elapsed} s")
PY
```

### All-cases campaign

After initial qualification, Codex and Pi may generate or run `hour` only
when the user explicitly requests verification of **all cases**. Keep it
out of routine checks and the four-example campaign.

The `hour` profile uses 320 domains with two banks each. Its 82,880 elements
include 41,280 SIBs, 40,320 payload TDRs and 1,280 reset TDRs. The explicit
caller requests 3,521 applies for 1,280 releases, 960 writes and 1,281 reads.
The 345-domain calibration in run `20261226_04` took 4,267.236 seconds in
T1, exceeding the 70-minute upper bound by 67 seconds. We reduced the
domain count and restarted at T1.

Use one fresh `$run` for all eight cases. Complete `hundreds`, `thousands`,
`ten_thousands`, `d05`, `d20`, `d39` and `wide` as above with their usual
budgets. For `hour`, pass `--all-cases` after **every** runner subcommand.
Each `generate` invocation still creates only the selected case.

```sh
case_dir="$run/test_hour"
python3 -B "$runner" generate --all-cases --run "$run" --case hour
python3 -B "$runner" prepare-vendor --all-cases --case-dir "$case_dir" --stage T1 --seconds 4500
```

Follow the same vendor and local steps above through E. Include
`--all-cases` on both `accept-vendor` calls, both `native` calls, the T2
`prepare-vendor` call and `compare`. Use the 4,500-second timeout for T2
as well. This is the default for each `hour` vendor launch. Aim for
50–70 minutes (3,000–4,200 seconds) each for T1 and T2. Check each
`tool_s` separately in `summary.json` after running the command below.
The full `elapsed_s` includes both launches.

```sh
python3 -B "$runner" summarize --all-cases --run "$run"
```

The command exits nonzero unless E passes for all eight cases in the same run.
It excludes the retired `hundred_thousands` and `millions` cases. The runner
rejects combining `--all-cases` with `--examples`.

## Hour qualification in run 20261226_05

Both Tessent Shell 2026.2 launches met the one-hour target. The full
qualification of this single case took **2 h 4 min 24 s**, including
transfers and verification. The original 345-domain calibration is
separate. The 320-domain case started with fresh T1 acceptance.

| Stage | Seconds | Peak child RSS (KiB) |
| --- | ---: | ---: |
| T1 original explicit caller | 3,543.385 | 3,508,700 |
| N1 native explicit | 6.536 | 212,956 |
| N2 native implicit | 6.952 | 213,012 |
| T2 published release caller | 3,615.070 | 3,506,072 |
| E equivalence | 28.117 | 242,708 |

T1 and T2 measure Tessent through export. The other rows measure local
stage time after prerequisite checks and the largest child RSS. All four
schedules agreed on 960 writes, 1,281 reads and 10,248 compared bits.
All 1,280 reset TDRs released in dependency order with zero reassertions.
N1 verified 42,240 nearest reset associations. The callers exercised 640
of 40,320 payload TDRs. Each native schedule shifted 2,073,752 bits and
each vendor schedule shifted 1,660,561. Both ordered reverse comparisons
passed. These are logical checks on one host configuration. Timing can
vary with the host and tool version.

The local evidence root is `.worktrees/reset-scale-evidence/run_20261226_05/`.
See `hour-inputs.zip`, `hour-results.json`, `qualification.log` and
`test_hour/stage/`. The remote launches are under
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_hierarchical_local_reset_scale/run_20261226_05/`.
Use the request nonces, receipt hashes and workstation timestamps to check
ordering across the two hosts. The clocks differ.

## Run 20261226_03

The local evidence directory is `.worktrees/reset-scale-evidence/run_20261226_03/`.
It contains the four input sets in `examples.zip` and in each case's
`inputs/` directory. The stage receipts link the inputs, commands, tool
hashes and result files. Each vendor request has its own nonce.
Remote attempts remain under
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_hierarchical_local_reset_scale/run_20261226_03/`.

All four cases passed T1, N1, N2, T2 and E with Tessent Shell 2026.2
and the dynamic generator. Each stage cell below gives **seconds / peak
child RSS in KiB**. T1 and T2 use tool time. N1, N2 and E use stage wall
time after predecessor verification and the largest measured child RSS.
The elapsed column also includes waiting between stages and any retries.
Cases can overlap while the vendor runs remain serial.

| Case | T1 | N1 | N2 | T2 | E | Elapsed seconds |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| d05 | 14.358 / 687,864 | 0.258 / 13,556 | 0.270 / 13,620 | 14.445 / 691,476 | 0.339 / 13,644 | 142.026 |
| d20 | 121.772 / 1,060,072 | 0.394 / 17,852 | 0.436 / 17,876 | 120.113 / 1,057,376 | 0.712 / 17,500 | 401.902 |
| d39 | 463.885 / 1,507,288 | 0.578 / 23,988 | 0.608 / 23,988 | 448.332 / 1,497,188 | 1.535 / 26,528 | 1,212.637 |
| wide | 7.230 / 624,236 | 19.970 / 99,744 | 37.424 / 99,920 | 7.181 / 623,364 | 11.848 / 87,868 | 332.392 |

| Case | Releases | Targeted payloads | Writes | Reads | Compared bits | N2 / T2 shifts | Reverse matches |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| d05 | 20 / 20 | 10 / 6,300 | 15 | 21 | 168 | 8,810 / 5,254 | 2 / 2 |
| d20 | 80 / 80 | 40 / 25,200 | 60 | 81 | 648 | 39,530 / 24,919 | 2 / 2 |
| d39 | 156 / 156 | 78 / 49,140 | 117 | 157 | 1,256 | 88,778 / 58,872 | 2 / 2 |
| wide | 4 / 4 | 3 / 3 | 4 | 6 | 6,000 | 42,084 / 42,075 | 2 / 2 |

All schedules agreed on the requested events and showed zero reset
reassertions. Each vendor invocation stayed below 30 minutes. The largest
case finished in 20 minutes 13 seconds, including setup and transfers.
Vendor processing dominated those three repeated networks. The wide
case used the general scheduler. Its native stages include separate
generation and replay processes. The patterns check retention and both
end bits without toggling every bit, so they establish no fault coverage.

The first wide N2 attempt exposed a validator error. The explicit caller
closes and reopens the SIB between releases. The implicit planner keeps
it open. The four extra route frames account for the difference between
42,088 shifts in N1 and 42,084 in N2. Comparing the two schedules byte
for byte rejected valid routing. The corrected check compares generation
from the rewritten caller with N1, since those inputs are identical.
Both native patterns must independently replay byte for byte. The failed
attempt remains under `test_wide/attempts/implicit-vs-explicit/`.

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

## Wide TDR performance in run 20261227_01

On this host the median time to generate the implicit schedule fell from
**14.62 to 10.60 seconds** (27.5%). The complete N2 stage fell from
**33.238 to 24.010 seconds** (27.8%). All six samples reproduced
the previous native PDL and resolved traces byte for byte.

### Where the time went

In an instrumented baseline run, N2 generation replayed 83 frames across
38 solves. This includes planning, strict checking of the rewrite and
generation from the implicit caller. A frame with 3,005 shifts needs
6,010 shift edges plus TAP transitions. Each of 253,364 calls to
`TapExecution::Controls` made 32 ordinary reads across 24 distinct
node and bit pairs. Each read built a fresh evaluator and
recomputed shared dependencies. These reads took 5.45 of 15.16 seconds.
They include 1.24 seconds for repeated pins alone.

Commit `41f5eb52` shares one evaluator during each call and discards it
before the next controller or state change. A call can retain the union
of the requested dependency graphs. Networks with one-hot sources keep
separate evaluations to preserve the per-read address resolution limit.
No scan edges, solver checks or replay passes were removed.

### Matched release measurements

A is `5d25bbdc` and B is `41f5eb52`. Both dynamic builds used GCC 16.2.1
with `-O2`, Z3 4.13.3 and Tcl 9.0 on the same Ryzen 7 H 260 under WSL2.
Before each timing run we verified T1 in [run 20261226_03](#run-20261226_03)
and copied all six files from `test_wide/inputs/` into a fresh directory,
checking each byte. Each sample ran N1 then N2 with limits of 300 seconds
and 20,480 MiB per child.

We ran three pairs in the order AB, BA, AB. The table gives median wall
seconds and ranges. Each full stage includes all child processes and the
checks in `native_outputs`. N2 repeat generates from the rewritten caller.

| Stage or process | A wall | B wall |
| --- | ---: | ---: |
| N1 | 18.678 (18.280–19.033) | 13.662 (13.562–13.866) |
| N1 generate | 9.47 (9.31–9.73) | 6.91 (6.90–7.25) |
| N1 replay | 9.07 (8.83–9.11) | 6.49 (6.43–6.62) |
| N2 | 33.238 (33.039–33.636) | 24.010 (23.755–24.062) |
| N2 generate | 14.62 (14.38–14.92) | 10.60 (10.58–10.70) |
| N2 repeat | 9.54 (9.38–9.93) | 6.83 (6.82–6.96) |
| N2 replay | 8.85 (8.78–8.96) | 6.30 (6.21–6.33) |

All 42 child processes completed. The N1 and N2 schedules remained
39,647 and 39,511 bytes respectively. Both release files remained
10,533 bytes. N2 repeat matched its own N1 and both scheduled replays
matched their source. Median N2 child CPU time fell from 33.02 to
23.75 seconds. Median peak child RSS was 104,192 KiB for A and
104,168 KiB for B. These results cover only `wide`.

### Fresh qualification

A separate run of B passed all five stages with Tessent Shell 2026.2.
T1 and T2 used 1,790-second limits and report tool time. The other
rows report stage wall time after prerequisite checks. E overlapped
the regression suite, so its timing serves only as context.

| Stage | Seconds | Peak child RSS (KiB) | Frames | Shifts |
| --- | ---: | ---: | ---: | ---: |
| T1 | 7.278 | 621,964 | 16 | 42,075 |
| N1 | 13.738 | 104,092 | 29 | 42,088 |
| N2 | 24.240 | 104,244 | 25 | 42,084 |
| T2 | 7.378 | 607,936 | 16 | 42,075 |
| E | 7.718 | 96,148 | — | — |

After T1 completed, the Zsh wrapper exited 1 on assignment to its
read-only `status` variable. A separate check confirmed launcher exit 0
and `reference_pass`. The importer accepted the complete bundle before
N1 ran. T2 received exactly `N2/released.pdl`.

N1 verified four nearest reset associations. All four schedules agreed
on four releases, zero reassertions, three targets, four writes, six
reads and 6,000 requested comparison bits. Both ordered reverse traces
matched. Scan costs stayed unchanged from run 20261226_03. All routes
spanned 1 to 3,005 DR bits. The shift differences come from the
SIB-only frames. N1 used 14, N2 used 10 and each vendor schedule used one.

Under `.worktrees/reset-scale-evidence/`, see
`wide_perf_20261227_01/profile/controls/scope-counts` for the diagnosis
and `wide_perf_20261227_01/benchmark/` for `host.txt`, `commands.txt`,
`samples.jsonl` and the per-process tables in `summary.txt`.
The separate `run_20261227_01/` directory holds `qualification.log`,
`qualification-details.log`, `qualified-bin/`, `remote-preflight/` and
the receipts in `test_wide/stage/`.
