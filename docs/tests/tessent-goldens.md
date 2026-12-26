# Tessent-qualified offline regression

Generator qualification uses `tests/tessent_roundtrip.py`; formatter qualification
uses `tests/tessent_golden.py`. Tessent runs only when explicitly creating a
standard. Normal `make check` compares local output with stored standards without
Tessent, SSH or a license service.

## What each test establishes

| Tool | Qualification with Tessent | Ordinary offline check |
| --- | --- | --- |
| `icl-pattern-generation`, forward | Local generator(A.icl, A.pdl) → B; Tessent(A.icl, B) → C; compare B/C by ordered apply groups. | Regenerate B exactly; compare with the stored vendor trace and check local idempotency. |
| `icl-pattern-generation`, reverse | Tessent(A.icl, A.pdl) → B; local generator(A.icl, B) → C; compare B/C by ordered apply groups. | Replay stored B locally, require the certified C bytes and matching groups, then check local idempotency. |
| `icl-format` | Original ICL/source PDL versus formatted ICL/same PDL: compare exported PDL and complete Verilog testbench bundles. | Exact formatted bytes and idempotency. |
| `pdl-format` | Source ICL/original PDL versus same ICL/formatted PDL: compare exported PDL and complete Verilog testbench bundles. | Exact formatted bytes and idempotency. |

Each direction is recorded separately. Either successful direction qualifies the
case under the requested rule. Independently generated local/vendor schedules
from the original PDL may choose different routes or schedules. The separate
strict fixed-point and formatter checks retain their comparison policies.

Forward qualification feeds the **flat output**, never `--only_release_local_reset` output,
to Tessent. It can stage source cases requiring automatic local-reset release.
Reverse qualification feeds original source PDL to Tessent; cases marked as
requiring local-reset insertion remain blocked in that direction because Tessent
does not supply those releases. No missing prerequisites or TAP operations are
silently removed to obtain a match.

A round trip checks schedule stability for the particular model, initial state,
inputs and vendor version. It is not a proof of all requested target values,
complete retargeting support or hardware timing. Source-intent tests and concrete
state replay remain separate regression obligations.

### Ordered apply groups

`pdl_pattern_trace --apply-groups TOP --icl FILE ...` uses the shared PDL parser,
ICL elaboration, target/alias resolution and numeric conversion, without executing
Tcl or running the scheduler. Independent writes within one group may reorder;
whole-register and bitwise spellings resolve to the same bits. Overlapping writes
retain their last effective assignments (an X write retains an earlier queued
controlling value). Reads and state assumptions remain explicit.

Group order, apply options/boundaries, resets, waits and other executable commands
remain significant. A new apply cannot be removed merely because the final state
matches. Dynamic/unhandled commands, pending actions at a non-apply boundary,
unknown targets and AccessTogether aliases fail qualification. AccessTogether
needs explicit group-obligation support before it can be canonicalized safely.
Repeated state assumptions retain their order, including known-to-X history.
The general resolver bounds expansion to 256 Ki bits per trace.
Canonicalization uses ordered maps, O(expanded bits × log distinct bits).
For [repeated scan segments](../src/pattern/pattern-generation.md#repeated-scan-segments),
the static reader instead bounds expansion to 256 Ki bits per apply and emits
one resolved group at a time. Both paths retain the same ordered JSON format.
Discard partial output if the trace process fails.

A TDR must be selected before its update. Its controlling SIB may close on that
same update. The scheduler regression uses the existing ResourceAccessTop
TAP/SIB fixture to verify this transition and reopening before a later write.

Directional snapshots under `tests/golden/tessent_roundtrip/` preserve the direction,
comparison policy, original source hashes, staged inputs/scripts, raw vendor
export, local output, binary/version provenance and compared trace. Ordinary
checks never refresh them. The 114 directional certificates cover 78 source
cases (58 forward and 56 reverse), alongside seven separately stored legacy
certificates. They include pin/vector cases, TAP/SIB and reset reservations, data
registers, shadow storage, mixed I/O, computed ports, control ownership and
merged observations. The fixture descriptions below give each qualification's
scope, comparison result and replay inputs.

## Modeled IJTAG controls

The [2026-12-20 runs](tessent-ijtag-access.md#live-tessent-comparisons-on-2026-12-20)
added 10 forward and 11 reverse certificates from Tessent Shell 2026.2.
The [manifest](../../tests/cases/ours/tessent_golden/cases.json) names the
exact inputs. Run `python3 -B tests/tessent_roundtrip.py check --build build`
from the repository root to replay the stored directions.

| Source cases | Forward | Reverse | What the comparison preserves |
| --- | --- | --- | --- |
| `CopyDifferent`, `ResetEnabled` | Pass | No export | Generated access with unequal reset bits, with and without a reset port |
| `SeedPair` | Pass | Pass | Explicit state of the pair before the target write |
| `NamedFixed`, `NamedDirect` | Extra reads | Pass | Tessent added comparisons against zero on both chains when re-exporting the writes |
| `NamedCared` | Pass | Pass | The fixed-mux request explicitly reads both captures |
| `Tap1` | Missing option | Pass | Tessent omitted `-together` on re-export. Reverse replay retains Tessent's instruction and two applies |
| `TapPlain` | Pass | Pass | Same request with plain `iApply` |
| `WaitClient` | Pass | Pass | A counted wait followed by direct endpoint operations |
| `Mirror4`, `Mirror4096` | Pass | Pass | Assumed pin state and an unknown top-bit read |
| `MirrorCare4`, `MirrorCare4096` | Pass | Pass | Top-bit comparison with one, without a pin write |

The two TAP schedules can select different encodings of the same path
when generated independently. The forward check uses the local encoding
and the reverse check uses the exported encoding. Neither check equates
different instruction bits, skips comparisons or merges apply boundaries.

### Binding and timing controls

The [follow-up runs](tessent-ijtag-access.md#binding-and-timing-controls)
added eight forward and four reverse comparisons. A dash means the
direction was outside that control.

| Case | Forward | Reverse | Scope |
| --- | --- | --- | --- |
| `NamedFixedCaptureOff`, `NamedDirectCaptureOff`, `NamedCaredCaptureOff` | Pass | — | Suppress inferred constant comparisons and retain explicit reads |
| `SharedSelections`, `SharedSelectedMux` | Extra reads | Pass | Shared storage with separate selects, fixed or switched return |
| `SharedSelectionsCaptureOff`, `SharedSelectedMuxCaptureOff` | Pass | — | Same named paths with inferred constant comparisons disabled |
| `DoubleReset` | Pass | Pass | Two source resets followed by one TCK and the surviving endpoint operations |
| `ElapsedClient` | Pass | Different wait | 250 ns minimum at 100 ns per cycle, emitted as three TCKs locally |
| `SecondEntity` | Pass | Pass | One AccessLink with its own `ProbeB` file |

The shared-return inputs deliberately request zero after writing nonzero
values. These checks compare the order, targets and expected bits in PDL.
They do not establish that the expected bits would match a device.

## TAP and reset qualification

All eight forward jobs and seven eligible reverse jobs exported successfully.
The original transitive-reset PDL is blocked in reverse preparation: Tessent
does not supply the needed reset releases. Its forward input is our **flat PDL**,
not the reset-only artifact, and its ordered apply groups match Tessent's export.

| Case | Forward | Reverse |
| --- | --- | --- |
| ScalarPins, EqualWidthProbe_0096, WidthProbe_xx96 | Existing standards retained | Existing standards retained |
| resource_persistent, resource_default, resource_release | Certified | Certified |
| sib_close_reopen | Certified | Certified |
| transitive_releases | Certified | Blocked: source requires reset releases |

The new close/reopen input updates a selected leaf while closing its SIB, then
requires the SIB to reopen before the next update. Tests also retain every TAP
instruction write, capture comparison and apply. Reset-held storage in a scan
is represented by a read without an expected value, not a write it cannot accept.
No comparator policy was weakened to obtain these matches. Original source
schedules still need not agree between tools.

Remote evidence (serial jobs, descriptive names) is retained under:

```text
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_directional_reset_roundtrips/tap-replay-forward/
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_directional_reset_roundtrips/tap-replay-reverse/
```

Local retrieved bundles are `build/tap-replay-{forward,reverse}-evidence`.
Certification rechecks all staged source/script hashes, completion status,
vendor export hashes and exact regenerated forward input bytes. Only the nine
new immutable `.expected` standards are added; no existing standard is replaced.
This qualifies these inputs and models, not all controller/reset topologies or
RTL timing. Preparing the default reverse manifest reports the one reset blocker
and returns nonzero; its seven prepared jobs remain executable.

## End-state qualification

The `end_state_tap` forward certificate qualifies automatic SIB opening, closing
with the target update, an explicit subsequent SIB override, and final restoration.
It reuses ResourceInstrument and AccessProbe rather than duplicating their models.

Both directions exported successfully for `end_state_ports` and `end_state_tap`
with Tessent Shell 2026.2. Only the TAP forward direction matched ordered apply
groups. The other three comparisons remain failures, with no standard recorded:

- Tessent inserts an initial zero drive for the primary-input end-state source;
  the local generator starts with the explicit write. This adds an apply group.
- Both reverse exports end with the explicit override still active. The local
  generator appends the final restoration required by IEEE 1687-2014 6.5.2(h6).
  The staged oracle procedure export therefore is not a fixed point locally.

Attach the directive to the ultimate DataInPort and write through the inverted
DataOutPort in the vendor probe. Tessent rejects the directive on the
DataOutPort with ICL62-1. Local tests check direct paths and inverted sources
against IEEE 6.5.2(h5). Keep extra applies and initialization operations in
the comparison.

Remote evidence is under
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_apply_end_state/`,
in `end-state-source-forward` and `end-state-source-reverse`. Earlier rejected
probes remain in `end-state-forward` and `end-state-reverse`. Local retrieved
bundles use the corresponding `build/*-evidence` names. No new formatter or RTL
simulation qualification is claimed by these runs.

The [DataRegister end-state example](../src/pattern/pattern-generation.md#dataregister-end-state-example)
also runs in Tessent Shell 2026.2. Use the standalone DataRegister
[reference dofile](../../tests/golden/tessent_roundtrip/data_register_selectable-reverse/inputs/run.tcl.expected).
Set the design to `EndState`, put the ICL in `design_0.icl` and run the dofile
in separate directories named `vendor-source` and `vendor-generated`. Use
the original PDL as `source_0.pdl` in the first and the generated PDL as
`source_0.pdl` in the second. Extract the ordered apply groups from both
exports with the same model.

```sh
build/pdl_pattern_trace vendor-source/result.pdl oracle \
  --apply-groups EndState --icl end-state.icl
build/pdl_pattern_trace vendor-generated/result.pdl oracle \
  --apply-groups EndState --icl end-state.icl
```

Both exports care for `observed=1` before restoration and `observed=0`
after it. The source export compares and restores in the same apply.
The generated input export retains a separate restore apply and repeats
the held data and enable writes in the comparison apply. The source export
also runs in the local generator via `iCall oracle` and schedules a
separate restoration. The ordered-apply comparison reports a mismatch
in each direction.

### Scan-driven end-state comparison

Repeat the [end-state procedure](#end-state-qualification) with the
[scan-driven model](../src/pattern/pattern-generation.md#scan-driven-dataregister-restoration).
Use `scan-end.icl` for both trace commands and `out/scan-end.pdl` for the
generated input. Include the complete `client` interface. Tessent Shell
2026.2 reports ICL71-1 when the model has only scan input and output
ports with no scan controls.

Tessent produces byte-identical `oracle` procedures for the two inputs.
Both exports compare one, restore zero once and then compare zero.
For the forward check, compare the local trace below with the trace from
`vendor-generated`. For the reverse check, compare the trace from
`vendor-source` with the result of invoking its procedure locally.

```sh
build/pdl_pattern_trace out/scan-end.pdl '' --apply-groups EndState --icl scan-end.icl
printf 'iCall oracle\n' > out/invoke.pdl
build/icl-pattern-generation --icl scan-end.icl \
  --pdl vendor-source/result.pdl out/invoke.pdl --output out/reverse.pdl
build/pdl_pattern_trace out/reverse.pdl '' --apply-groups EndState --icl scan-end.icl
```

| Direction | Ordered apply result |
| --- | --- |
| Local PDL to Tessent | The local pattern has three applies. Tessent emits four, holding `idle_value=1` during the first comparison and restoring `bus=0b10` separately. |
| Tessent export to local | Invoking `iCall oracle` retains four applies. The local generator also emits `bus=0b11` for the explicit held-value write in the comparison group. |

Both directional checks report a mismatch. Keep the explicit override and
controller writes when comparing apply groups.

## DataRegister qualification

Three certificates exercise selectable and addressed primary-input storage:

- `data_register_selectable`: both forward and reverse fixed points pass.
- `data_register_addressed`: the reverse fixed point passes, covering two
  registers sharing an address bus followed by independent comparisons.

The reviewed addressed forward output remains unqualified: during a read with
held write-enable, Tessent repeats the unchanged data-bus write. The local pattern
retains that already-driven value. Ordered apply groups therefore differ under
the unchanged comparison policy; the reverse certificate qualifies this case.

`data_register_address_defaults` reuses the existing nested offset/unequal-width
model. Both directions execute successfully after inherited ReadEnPort writes
were resolved through the shared address resolver, but neither comparison passes.
Tessent adds an initial enable-zero apply and explicit internal `child.re` override
markers and repeated data writes. Local output resolves that inherited control
to the root pin. These operations are retained by the comparator; no certificate
was created for this case.

All source, staging, exports and unsuccessful comparisons remain available in:

```text
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_data_register_execution/
  data-register-forward/
  data-register-reverse/
  data-register-reviewed-forward/
```

Local retrieved bundles use the corresponding `build/*-evidence` names.
`build/data-register-certification.log` records the six final certification
attempts. The three successful comparisons have immutable directional standards.

## Scan-driven DataRegister qualification

The `scan_data_selectable` TAP-backed probe writes a selectable DataRegister twice
and reads it through a ScanRegister CaptureSource. Fresh Tessent 2026.2 runs pass
both directional fixed points. The immutable standards are
`scan_data_selectable-forward` and `scan_data_selectable-reverse` under
`tests/golden/tessent_roundtrip/`.
These are finite-case qualifications, not proof of arbitrary DataRegister support.

The first standalone probe was rejected by Tessent ICL71-1 because it lacked the
scan-interface controls needed for elaboration. The corrected fixture uses the
existing AccessProbe BSDL and explicit client controls. Tessent emits the data-bus
and capture-register writes, then the captured comparison on the later read.
This observation agrees with the standard's Capture-before-Update model; it does
not establish behavior for untested callback or feedback registers.

Evidence is retained below the existing remote
`test_icl_toolsets/test_data_register_execution/` directory in
`scan-data-source-reverse-tap/` and `scan-data-forward/`. Local retrieved bundles
are `build/scan-data-vendor-tap-result/` and `build/scan-data-vendor-forward-result/`.
The comparator retains ordered apply groups and allows independent operation
ordering within each group; no initialization or repeated writes were discarded.
Formatter/testbench certificates and RTL simulation were not regenerated.

## Comparison and immutable standards

Formatter qualification also exports `result.v` with
`write_patterns result.v -verilog -pattern_sets oracle` in both independent jobs.
The relative basename is identical. Every `result.v*` artifact must be present
and match, including `.0.vec`, `.cfg` and `.info.dict` sidecars observed with
Tessent 2026.2. Added, omitted, empty-main, linked or changed artifacts fail
qualification. Export hashing is streamed in 1 MiB blocks.

The `leading-date-comment-v1` policy normalizes only a precisely matched Date
line in the initial contiguous comment header (`//`, or `#` for `.info.dict`).
Everything else remains byte-sensitive, including executable content, vectors,
timing, filenames, other comments and `Idstamp`. Raw files remain preserved as
`.expected` artifacts. Schema-2 certificates store raw SHA-256 hashes, compared
hashes and the policy; offline checks validate the exact inventory and hashes.
Legacy PDL-only formatter certificates require explicit recertification. The
existing schema-1 generator standard retains its separate PDL criterion.

Matching generated testbenches strengthens evidence for these selected cases;
it does not execute the testbenches or establish RTL simulation equivalence.

Legacy schema-1/2 and formatter pattern comparison reuses `pdl_pattern_trace` and the shared PDL parser.
It compares module binding and ordered executable commands, including operands,
bit/range spelling and apply boundaries. It ignores comments, `iNote`, PDL level
declarations and the exported zero-argument `oracle` wrapper. It never executes
PDL while comparing traces. Unsupported/dynamic traces fail qualification.

That legacy policy has no regrouping, numeric normalization or reordering.
A behaviorally equivalent alternative schedule can therefore fail this strict
check. Such a failure is not automatically a product bug and is never silently
accepted as a new standard.

Offline checks use **exact bytes** for the local tool artifacts. Each snapshot
contains those artifacts and the original/candidate vendor PDL exports with
`.expected` suffixes, plus a
`snapshot.json` recording the case definition, source hashes, artifact hashes,
ordered vendor input/script hashes, executable hash, vendor versions, console
hashes and compared operation trace. The current case manifest must still agree
with the snapshot. Changing a source, its order, the top or a staged Tcl script
requires explicit recertification.

Recording rechecks input/export hashes, immutable preparation metadata, console
completion/error status and version, both vendor traces and, for formatters, complete testbench bundles before publishing.
A failed validation leaves no snapshot. Existing destinations, including dangling
symlinks, are refused. Recording stages a complete directory before publishing;
use a fresh destination and a single maintainer for snapshot publication.
These are reproducible evidence records, not cryptographic signatures.

The user explicitly requested stored generated standards. They live under
`tests/golden/tessent/` and `tests/golden/tessent_roundtrip/`; repeated vendor wrappers/design text there are intentional
expected-output fixtures. Their `.expected` suffix keeps them separate from the
source corpus without weakening its duplicate audit. Binaries, generated parsers,
logs and remote workspaces
remain ignored and are not committed. No ordinary test updates a standard.

## Commands

Run the offline regression:

```sh
make tessent-golden-check BISON=/usr/bin/bison
# Included by make check and make check-dynamic.
```

Prepare one direction in a new bundle:

```sh
make dynamic build/pdl_pattern_trace BISON=/usr/bin/bison
python3 tests/tessent_roundtrip.py prepare --direction forward \
  --output build/forward-roundtrip
python3 tests/tessent_roundtrip.py prepare --direction reverse \
  --output build/reverse-roundtrip
```

The default manifest is `tests/cases/ours/tessent_golden/cases.json`. Each bundle
has one job per case. Reverse replay invokes the exported zero-argument `oracle`
procedure explicitly. Original source order, top and companion BSDL are retained.
The runner uses serial jobs with bounded subprocess timeouts.

The maintained reverse certificates for `tessent_iwrite`,
`tessent_multi_from_so`, and `ScanAddressBoundary` use the archived Tessent
2026.2 exports. Preparation checks the exact source and command hashes.
`ScanAddressBoundary` also has a forward certificate from a fresh Tessent
2026.2 run on the native PDL. The original and generated workloads both
export the same 18-bit controller load for `0x96` in one apply.

Copy a prepared bundle and `tests/tessent_oracle.py` into a fresh descriptive
`test_icl_toolsets/test_<topic>` directory on the authorized EDA host. Run:

```sh
python3 tessent_oracle.py run --output forward-roundtrip \
  --tessent /data/eda/mentor/tessent_2026/tessent_2026.2/bin/tessent
```

Retrieve the results, then record a passing direction to a **new** destination:

```sh
python3 tests/tessent_roundtrip.py record \
  --bundle build/forward-roundtrip-evidence \
  --case ScalarPins --direction forward \
  --output build/reviewed-scalar-forward
```

For reverse, select the reverse bundle and `--direction reverse`. Existing
unchanged `vendor_goldens` bundles can also be certified with this command;
forward uses their generator candidate job, reverse their original source job.
The unrelated job need not pass. Source/input/export hashes and console status
are rechecked before publication.

Formatter staging and certification retain their existing commands:

```sh
python3 tests/tessent_golden.py prepare --output build/new-formatter-goldens
python3 tests/tessent_golden.py record \
  --bundle build/new-formatter-goldens-evidence \
  --case ScalarPins --tool icl-format --output build/reviewed-scalar-format
```

Review the record and file diff before adding it under `tests/golden/tessent/`.
To replace a previous standard after an intentional change, record to a fresh
scratch directory, review the differences, and explicitly replace the previous
snapshot in Git. Do not remove a failure by blindly regenerating goldens.

## Strict fixed-point and testbench comparison

The seven strict snapshots comprise six formatter snapshots with full Verilog
testbench bundles and the ScalarPins generator snapshot with PDL-only
fixed-point comparison. The formatter cases compare original and formatted
input. ScalarPins compares generated PDL against the vendor re-export.

Use the [protected scheduling procedure](tessent-oracle.md#protected-scheduling-comparison)
to reproduce the strict comparison. The optional stronger ScalarPins
testbench comparison retains vector-file comments identifying flattened
`data` and `enable` writes in place of the original `observed` write. These
comments cause a strict bundle mismatch. EqualWidthProbe_0096 and WidthProbe_xx96
exercise the separate directional policy above, which compares the bit
assignments of a vector write with the per-bit vendor export.

The original source/candidate bundles are preserved below the remote test
root in `test_vendor_goldens/tessent-goldens`. The formatter testbench bundles
are under `test_testbench_goldens/tessent-testbench-goldens`. Retrieve and
verify input, PDL and testbench hashes before certifying.

## Leak detection and offline timing

Use `ASAN_OPTIONS=detect_leaks=1` for the instrumented native scheduler and CLI
suites. Run where LeakSanitizer can attach to its tracer. The installed Z3
library is outside the instrumented build.

```sh
/usr/bin/time -f 'elapsed_seconds=%e max_rss_kib=%M' python3 tests/tessent_golden.py check
```

### Hidden-storage certification

`shadow_slice_high`, `shadow_slice_release`, `shadow_slice_alias` and
`shadow_slice_partial_write` use the original self-constructed
`pattern_generation/resources/slices.icl` TAP network. The target shares controls
with its bypass register and therefore clocks while hidden. Each case passed
fresh Tessent 2026.2 forward and reverse runs and the schema-3 recorder's source,
input/export hash, successful-console and ordered apply-group checks. Eight new
certificates are stored under `tests/golden/tessent_roundtrip/`; ordinary checks
run offline, preserving all prior certificate comparison policies.

Vendor working directory:
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_hidden_scan_events/run_2026_10_29_initial/`.
Local raw evidence is ignored under `build/hidden-events-evidence/`. The low-bit
take/write case remains an expected reservation failure and is tested locally;
it is not a positive round-trip standard. These cases qualify their specific
phase-controlled shadow behavior, not arbitrary gates, feedback or multiple TAPs.


## Mixed parallel/serial frames

Two new forward certificates, `mixed_primary_data-forward` and
`mixed_scan_data-forward`, qualify selectable DataRegisters with parallel data /
scan enable and scan data / parallel enable respectively. Tessent 2026.2 accepts
our flattened PDL and preserves its ordered apply groups.

Both reverse jobs also export successfully, but fail ordered-group comparison:
local replay separates combined primary read/write frames. No reverse certificate
was recorded. Expected comparisons in the exported PDL do not prove hardware
values; IEEE-required DataRegister update events and scan-controller updates were
retained even where the vendor source schedule differs.

Authored sources are in `tests/cases/ours/pattern_generation/mixed_io/`. Raw
initial PDL and testbench/vector probes are under
`test_icl_toolsets/test_mixed_io/run_2026_10_29_with_scan_interface/` on the EDA
host. Certified bundle inputs and exports are in the same remote project's
`mixed-io-forward/` and `mixed-io-reverse/` directories, with local copies under
`build/test_mixed_io/`. Only passing forward evidence was recorded as immutable
schema-3 standards. This run did not simulate RTL or refresh formatter certificates.


## Port, control and merge qualification

All three new self-constructed cases pass both directional ordered-apply fixed
points with Tessent Shell 2026.2. They share the small `PortControlTop` TAP
network under `tests/cases/ours/pattern_generation/port_control_merge/` and reuse
AccessProbe BSDL; they are not copied vendor designs.

| Case | Behavior exercised | Forward | Reverse |
| --- | --- | --- | --- |
| `port_control_computed` | Inverted DataOutPort writes backed by scan storage and an intervening observation | Certified | Certified |
| `port_control_ownership` | Applied take/write on a child WriteEnPort, explicit replacement and release | Certified | Certified |
| `port_control_merge` | Two independent procedures with read/write requirements at two apply depths | Certified | Certified |

The forward input is the local **flat PDL**, and reverse input is the original
source PDL. All six exports completed successfully; all six certifications
passed the unchanged bit-resolved, ordered-apply comparison. No boundary,
comparison, reset or instruction was deleted to obtain a match. Initial local
fixture preparation caught invalid ResetSource syntax; it was corrected to the
existing implicit-reset model before running vendor jobs.

Remote scripts, staged inputs, logs and exports remain in:

```text
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_port_control_merge/run_2026_10_30/port-control-merge-forward-valid/
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_port_control_merge/run_2026_10_30/port-control-merge-reverse-valid/
```

Retrieved evidence is `build/port-control-merge-{forward,reverse}-evidence`;
certification output is `build/port-control-merge-certification.log`.
Immutable standards are the six `port_control_*_{forward,reverse}` directories
under `tests/golden/tessent_roundtrip/`. Their hashes, vendor traces and local
idempotency are checked offline. The added dynamic/static
`tests/src/pattern/test_port_control_merge.py` separately checks source versus
flattened ICL, repeated flat serialization and generated-PDL replay.

These standards qualify these source/model combinations. They do not qualify
all logic gates, arbitrary control networks, multi-TAP execution, clock timing,
RTL simulation, formatter output or the entire input corpus.

## Multiple standalone client interfaces

Two reverse certificates qualify separate selectable clients and shared storage
accessed through different clients. Tessent 2026.2 exported the original sources;
local replay preserved the ordered apply groups and reached a fixed point.
These two cases do not certify arbitrary reset cascades or multi-TAP
behavior.

Reproduce preparation with tests/tessent_roundtrip.py prepare --manifest
tests/cases/ours/pattern_generation/multiple_clients_cases.json --direction reverse
--output <fresh-bundle>. Evidence is retained remotely under
test_icl_toolsets/test_multiple_clients/run_2026_11_13_01/
multiple-client-reverse-final-bundle and locally under
build/multiple-client-reverse-final-evidence. Recorded snapshots are
multiple_clients_separate-reverse and multiple_clients_shared-reverse.

## Selected multi-client chain groups

The reverse multiple_client_chain_groups case passes unchanged ordered-apply
comparison and local fixed-point replay.

Manifest: tests/cases/ours/pattern_generation/multiple_client_chain_groups_cases.json.
Frozen snapshot: tests/golden/tessent_roundtrip/multiple_client_chain_groups-reverse.
Tessent 2026.2 evidence: test_icl_toolsets/test_multiple_client_groups/
run_2026_11_13_01/multiple-client-groups-reverse-bundle on the authorized host,
retrieved as build/multiple-client-groups-reverse-evidence. The local certificate
logs are build/multiple-client-groups-certificate.log
and build/multiple-client-groups-goldens.log. This qualifies the saved two-client,
two-chain-per-client fixture only; broader model equivalence remains unverified.

## ShiftEn-only clients

The reverse shift_enable_clients certificate passes unchanged ordered-apply
comparison and local fixed-point replay.

Manifest: tests/cases/ours/pattern_generation/shift_enable_clients_cases.json.
Snapshot: tests/golden/tessent_roundtrip/shift_enable_clients-reverse.
Tessent 2026.2 evidence: test_icl_toolsets/test_shift_enable_clients/
run_2026_11_13_01/shift-enable-clients-reverse-bundle on the authorized host,
retrieved as build/shift-enable-clients-reverse-evidence. Certification and
offline checks are recorded in build/shift-enable-clients-certificate.log and
build/shift-enable-clients-goldens.log. Only the saved two-client fixture is
certified; general event-model equivalence remains unverified.

## All-port reservations and DataRegister state

Two reverse certificates preserve ordered apply groups and local fixed-point
replay: port_reservations and data_register_state.
The latter retains whole/sliced DataRegister iState and subsequent comparisons;
the former qualifies membership and release of otherwise unwritten serial ports.

Snapshots are tests/golden/tessent_roundtrip/port_reservations-reverse and
data_register_state-reverse. The subset manifests are the corresponding
*_cases.json files under tests/cases/ours/pattern_generation.
Tessent 2026.2 evidence is retained under the authorized remote test_icl_toolsets:
test_port_reservations/run_2026_11_13_01/port-reservations-reverse-bundle and
test_data_register_state/run_2026_11_13_01/data-register-state-certificate-bundle.
Retrieved copies are build/port-reservations-reverse-evidence and
build/data-register-state-certificate-evidence. The initial state acceptance
probe used the oracle harness and is retained separately; certification uses
the round-trip harness. These fixtures do not certify arbitrary clocks, reset
dependencies or observation-history commands.

## Mixed storage reset dependencies

The data_reset_probe reverse certificate preserves ordered apply groups and
local replay for a DataRegister-selected DataMux gating a ResetPort. The stored
snapshot is tests/golden/tessent_roundtrip/data_reset_probe-reverse; its subset
manifest is tests/cases/ours/pattern_generation/data_reset_probe_cases.json.
This certifies the saved mux fixture, not arbitrary reset graphs.

Tessent 2026.2 passed the final bundle under authorized remote
test_icl_toolsets/test_data_reset_dependencies/run_2026_11_13_01/
data-reset-mux-final-bundle. Retrieved evidence is
build/data-reset-mux-final-evidence; certification is recorded in
build/data-reset-certificate.log/.exit(0).

Two earlier failed probes remain separate: data-reset-certificate-bundle used
a direct DataRegister-to-ResetPort connection, rejected at elaboration as
ICL65-1; data-reset-mux-certificate-bundle used a legal mux but invalid
iState rst stimulus on a ResetPort. The final fixture uses iReset and a mux
between the inherited reset and a constant, without that invalid state command.
Neither failed probe is counted as acceptance or equivalence evidence.

The existing mixed_scan_data forward certificate was refreshed using fresh
Tessent evidence in data-reset-mixed-forward-bundle under the same remote run
directory, retrieved as build/data-reset-mixed-forward-evidence. Excluding
instruction-only scans from DataRegister updates permits the preparatory IR
scan before the enable write; the requested data writes/reads retain their
order. The unchanged ordered-apply comparator passes the new vendor export
(build/data-reset-mixed-certificate.log/.exit0). The old snapshot remains in
Git history and build/data-reset-mixed-old-certificate; it was not used to
certify the new ordering.

## Queued state assumptions

The original pending-iState probes are rejected by Tessent 2026.2, which reports
pending iWrite/iRead targets; LastReadValue is unsupported as well. These results
do not determine the normative controlling/expected overwrite semantics.

The first generated forward fixture was accepted, but Tessent omitted an empty
iApply boundary. Exact ordered-apply comparison failed; no certificate was
installed. Evidence remains in build/queued-state-forward-evidence and
build/queued-state-certificate.log/.exit(1).

The revised fixture includes an observation in both apply groups. Its generated
PDL passes fresh vendor execution and unchanged comparison in
build/queued-state-observed-forward-evidence and
build/queued-state-observed-certificate.log/.exit(0).
Snapshot: tests/golden/tessent_roundtrip/queued_state-forward.
This qualifies that generated output, not vendor acceptance of original pending
state input. Directional coverage becomes48 (21forward/27reverse),32cases,
plus seven legacy standards.

Remote evidence is under
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_queued_state/run_2026_11_13_01,
in queued-state-probe-bundle, queued-state-forward-bundle and
queued-state-observed-forward-bundle respectively.

## DataRegister reset-release artifact

The local-reset artifact tests/cases/ours/pattern_generation/data_reset_release.pdl
is generated from data_reset_release_request.pdl using data_reset_probe.icl.
A CLI test reproduces the artifact byte-for-byte, preserving the configure
procedure and inserting the release in the caller.

Tessent 2026.2 accepts the forward generated output but adds a known-reset read
comparison to the first target scan. Exact forward comparison therefore fails
in build/data-reset-release-certificate.log/.exit(1); that evidence remains in
build/data-reset-release-forward-evidence. The comparison policy is unchanged.

A fresh reverse run starting from the generated local-reset artifact passes
unchanged local replay of the vendor export:
build/data-reset-release-reverse-evidence and
build/data-reset-release-reverse-certificate.log/.exit(0).
Snapshot: tests/golden/tessent_roundtrip/data_reset_release-reverse.
This qualifies the recorded reset-mux artifact, not every reset
rewrite or direct DataRegister-to-ResetPort connection.

Remote evidence is under
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_data_reset_releases/run_2026_11_13_01,
in data-reset-release-forward-bundle and data-reset-release-reverse-bundle.

## Self-feedback reset mux

Tessent 2026.2 accepts feedback_reset.icl/.pdl, which selects a reset-mux branch
from the target register's output port. During global reset both mux branches
are zero even while the selector is unknown. The local concrete/symbolic mux
precision fix preserves that known reset and avoids an invented startup scan.
The vendor export now replays unchanged:
build/feedback-reset-mux-reverse-certificate.log/.exit(0), with the snapshot in
tests/golden/tessent_roundtrip/feedback_reset-reverse.

The first probe referenced an internal child register instead of an output port
and failed vendor elaboration; its logs remain in feedback-reset-reverse-evidence.
The corrected port probe passed vendor execution, but initially failed reverse
comparison because of the extra local scan. That failed comparison remains in
build/feedback-reset-reverse-certificate.log/.exit(2). No comparator or vendor
artifact changed when the mux evaluation was fixed.

Corrected remote evidence is under
/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_feedback_resets/run_2026_11_13_02,
in feedback-reset-port-reverse-bundle; local evidence is in
build/feedback-reset-port-reverse-evidence. This certificate covers this fixture,
not arbitrary serial-dependent reset events.

## Alias consumer probes

These Tessent 2026.2 probes investigate ICL acceptance; they add no directional
equivalence certificate. The corrected controls produce the following results:

| Alias source | Direct DataOutPort consumer | Wrapper Alias consumer |
|---|---|---|
| Local register | Accepted | Accepted |
| Immediate-child output port | Accepted | Accepted |
| Immediate-child register | ICL57-1 rejection | ICL57-1 rejection at wrapper definition |
| Two-level output port | ICL57-1 rejection | ICL57-1 rejection at wrapper definition |
| Two-level register | ICL57-1 rejection | ICL57-1 rejection at wrapper definition |

A mixed local/two-level alias is also rejected when the hardware consumer uses
only its local slice. The local implementation applies the specific §6.5.2(g)
two-level restriction, including Alias consumers. Its conflict with the broader
§6.3.10.5 supplies the reference for immediate-child rules.

Local logs/hashed inputs/results are in build/alias-consumer-controls-evidence,
from lianghuaxiao@192.168.6.20:/tmp/icl-alias-consumers-controls-20261113.
The existing tests/tessent_oracle.py harness runs all11 cases serially. Its
observational all-expected-ok baseline yields exit1: four accepted and seven
rejected cases. That exit is retained rather than relabeled as a passing suite.
The initial run omitted mandatory scan-interface controls; its local/child-port
ICL71 failures are preserved in build/alias-consumer-probe-evidence and do not
establish alias rejection. Existing50directional/seven legacy standards remain
unchanged.


## Standalone TCK waits

`standalone_idle/forward` passes exact ordered-apply comparison with Tessent 2026.2.
The certificate is in tests/golden/tessent_roundtrip/standalone_idle-forward.
It covers3- and5-cycle waits between explicit standalone-client accesses.
The source explicitly reads the reset value during its initial write/apply.
No reverse certificate or general clock-gate equivalence is claimed.

The first vendor run passed execution but failed exact comparison because its
initial apply added a reset-value read absent from local input. Retained evidence:
build/standalone-idle-forward-evidence and standalone-idle-vendor-record.log/.exit(2).
The corrected fixture was freshly prepared and run; no comparator was changed.
Its evidence is build/standalone-idle-observed-forward-evidence and
standalone-idle-observed-vendor-record.log/.exit(0). Remote source is
lianghuaxiao@192.168.6.20:/tmp/icl-standalone-idle-20261113/
standalone-idle-observed-forward-prepared. Vendor execution logs and exit0
are retained locally as standalone-idle-observed-vendor-run.log/.exit.


## Capture/update mux selectors

Two Tessent 2026.2 forward standards qualify nested standalone capture and update gating. The local generator prepares each selector before the requested register observation or write; Tessent re-exports the generated PDL with identical ordered apply groups under the unchanged comparator. CaptureSource1010 is distinct from reset0000. All19 staged file hashes match.

Reverse capture exported but failed exact group comparison; reverse update source export rejected automatic suppression-state assignment under the default vendor policy. Both failed attempts remain in build/control-mux-operation-vendor/evidence. No reverse certificate or general gating/TAP/clock claim is made. Source fixtures and limitations are maintained in tests/cases/ours/pattern_generation/control_mux_operations/README.md.

## Logical read identities and reference exports

Five forward fixtures now retain logical DataRegister read targets in native
PDL while Tessent exports their physical observers. Schema4 uses
`reference-vendor-equivalence-ordered-applies-v1`: compare fresh vendor exports
of the previously certified generated program and the current generated program,
then check the current native logical trace separately. Exact native regeneration
and local idempotency remain required. Existing schema3 comparisons are unchanged.

`tests/tessent_roundtrip.py record --source-bundle REFERENCE` adds the second
fresh bundle to forward certification. A reference bundle can contain the original
source PDL sequence. For a previously certified generated program, its prepared
`reference_certificates` map must contain that case's schema3 forward certificate;
the executed PDL input must match that certificate's exact `flat.pdl` hash and
unchanged case/source hashes. The bundle preparation command records scaffolding;
copy the certified input and update its prepared input hash before vendor execution.
Both fresh exports must match the prior certified ordered trace. The snapshot
retains the prior certificate, reference inputs/export and both jobs' provenance.

Independent original-source schedules may differ. The queued-state original
still rejects pending `iState`; these refreshes certify generated exports and
make no new claim that Tessent accepts that source. See
[supported readback scope](../src/pattern/pattern-model-coverage.md#logical-and-physical-readback).

Schema4 record and offline checks reconstruct the canonical vendor execution
script from the recorded top,ordered ICL/PDL inputs,BSDL and testbench setting,
and compare it with the preserved `run.tcl`. Declared original-source input
metadata cannot relabel a run that actually executed a generated program. Prior
certificates require generator and vendor-console hashes plus consistent case,
source,successful vendor-job,input,artifact and ordered-trace bindings.
