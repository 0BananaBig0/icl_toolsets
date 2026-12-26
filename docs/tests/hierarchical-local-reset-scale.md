# Hierarchical local reset at scale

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
python3 -B "$runner" summarize --run "$run"
```

Repeat from `generate` for each remaining ID in the same run directory.
Set `--seconds` and `--memory-mib` for each launch using the preceding
measurements. The pilot budget is insufficient for large designs. The
summary always considers all five sizes and exits nonzero until all five
pass. It rechecks the receipt chain, current binary hashes, saved command
roles, coverage and both reverse traces. Archive failed attempts and any
invalidated successors, including their receipts, before retrying. A change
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
