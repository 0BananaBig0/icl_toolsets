# Tessent PDL differential procedures

Use the directional apply-group procedure in
[Tessent-qualified regression](tessent-goldens.md) for generator acceptance.
The local-reset comparisons here independently compare vendor and generator
operation traces on reviewed inputs. Their strict comparator exposes differences
in operations and end state. Use [supported models](../src/pattern/pattern-model-coverage.md)
for the current generator boundary.

## Nine design-dependent rules

Apply the [software acceptance criteria and evidence limits](../requirements.md#software-acceptance-and-hardware-verification)
independently. On 2026-12-20 we tested the following IEEE 1687-2014
rules with Tessent Shell 2026.2. The probes loaded ICL during setup in
the IJTAG pattern context and ran PDL in analysis with explicit initial
reset. Of 45 runs, 28 exported PDL, 16 returned diagnostics and one
crashed. Both local builds replayed all 28 exports in compatibility mode
with equal ordered apply groups. These are reverse comparisons. No offline
goldens were added or replaced.

| Rule | Software observations | Evidence still needed for a particular device |
| --- | --- | --- |
| 6.4.5(k) | A consistent port rename passed. Tessent reported ICL103 for an unassigned extra scan input. Strict generation rejected it. Default generation retained the usable client. Tessent and default generation also accepted a missing shift control that strict generation rejects. | Compare all handoff names and functions with the simulation model. |
| 6.4.6.15(b) | Removing TMS from the TAP interface failed on both tools. Keeping the reference while removing the declaration passed with the bound BSDL in Tessent and default generation. Strict generation rejected the undefined signal. | Check for omitted TAP inputs against the pin map. |
| 6.4.6.16(f) | Direct and inferred TMS forwarding through a board bridge passed. Both tools rejected a reference to a missing bridge output. | Check which host TAP outputs exist in the implementation. |
| 6.4.6.19(a) | Both tools rejected a missing or data-only clock target. Tessent needed the root clock configured in setup for the two-cycle wait. | Check the actual clock port and connectivity. |
| 6.4.6.22(a) | A standalone `ToTRSTPort` without a reset input passed. An unknown explicit source failed. | Verify power-up assertion and release with a circuit model and startup trace. |
| 6.4.8(h) | After a write of 10 and reset, Tessent exported a comparison against 0 with `ResetValue` and 10 without it. Local modeled readback independently returned those values. Both tools rejected a duplicate property. | Identify which registers actually respond to reset and with what values. |
| 6.4.16(c) | Tessent exported the visible path controls and rejected the opaque path as unconfigured. Local opaque replay preserves serial bit order. | Check net inversion using an internal path or measured serial trace. |
| 6.4.17(c) | One link passed. Duplicate `BSDLEntity` failed parsing. Two links on one TAP triggered a local multiple-driver diagnostic. Tessent exited 139 during elaboration, so that vendor comparison remains unresolved. | Check link ownership against the complete device interface map. |
| 6.7(c) | An implicit output without a TMS source failed. For an explicit constant output with no TMS input, Tessent and default generation accepted the model. Strict generation required the input. | Compare all TMS pins with the design inventory. |

### Design verification baseline

On 2026-12-20 at `808bc227`, the dynamic generator reproduced the
acceptance and rejection results for all 45 inputs in both profiles.
Compatibility mode accepted 31 and strict mode accepted 22. All 28
archived exports matched on reverse replay using the ordered apply
group comparator. The three input manifests, 45 vendor logs and 28
exports matched the recorded hashes. This check used the archived
Tessent 2026.2 results without running Tessent again.

The [optional verifier](ijtag-verification.md) now exercises all nine
checks on reference inputs. [G7–G9](ijtag-verification.md#optional-verification-criteria)
describe those separate tests. They impose no application input or
software acceptance requirements.
The device results remain partial. The three archived input manifests
contain ICL, PDL, Tcl and 13 BSDL files. They supply no matching HDL,
reviewed pin maps or observed traces. Preserve the vendor crash and the
profile differences above when assessing new evidence.

For the bridge checks, default generation accepts the exported chip's
TRST-to-reset connection. Strict generation rejects that source type on
the unmodified chip as well. Keep the profiles distinct when reproducing
the comparison. A successful export alone cannot establish whether an
undeclared pin exists.

The [remote workspace](#remote-test-organization) retains the inputs,
`SHA256SUMS`, per-case logs under `logs/tessent` and exported procedures
under `out/tessent` in `test_ieee1687_rules9/`. Use `run_20261220` for
the original cases, `run_bridges_20261220` for the board and pin controls,
and `run_clock_20261220` for the identical clock input with a 100 ns source.
Inspect the per-case log for the first diagnostic. The original summary
can include the echoed error handler. Avoid rerunning the two-link crash.

To check a successful export, use the same top, ICL and BSDL bindings.
Load the exported procedure followed by a PDL file containing `iCall oracle`.
Compare the vendor procedure and generated entry sequence with the
[ordered apply group comparator](tessent-goldens.md#ordered-apply-groups).
The [standalone client](../../tests/src/pattern/test_client_scan_controls.py)
and [board regressions](../../tests/src/pattern/test_raw_board_tap.py)
exercise the corresponding routing fixes without a license.

## Whole-register enum comparisons

On 2026-12-20, Tessent Shell 2026.2 and both generator builds agreed on the
six positive exports under `test_icl_enum/run_enum_20261220` and
`test_icl_enum/run_enum_route_20261220` in the [remote experiment area](#remote-test-organization).
Each reverse comparison matched the ordered apply groups. Both tools rejected
a narrower selection and a missing enum member.

To reproduce the routing check, use the four-bit scan client from
[test_tessent_full_range_enum](../../tests/src/pattern/test_pattern_netlist.py).
After reset, write only the leaf behind the mux. With `LongSetup = 4'b1010`,
the first apply must load `1010` into the selector for either `value` or
`value[3:0]`, and `0101` for `value[0:3]`. Check the leaf update in the next
apply. Strict generation requires the unranged spelling. The
[source regression](src/pattern/model-verification.md#reassemble-the-current-tessent-sources)
also checks the real CPU and PIC LBIST module sequences.

### Full-chip LBIST requests

The 12 probes under `test_icl_enum/run_lbist_20261220` use the original files
whose SHA-256 values appear in the EDA manifest. Each request resets the
network, writes `LongSetup` to `bist_setup` and applies the write. The
full-chip cases qualify the target with the instrument instance. Reproduce
these requests from each case's `source_0.pdl` and the top and ICL path in
`run.tcl`. Use the matching export with a final `iCall oracle` for reverse
replay.

| Top | Cases | Tessent 2026.2 | Local result in both builds |
| --- | ---: | --- | --- |
| `cpu_top` | 2 | Both exported five applies | Direct generation passed. Reverse and physical replay matched all five applies. |
| `piccpu` | 3 | All exported four applies | Direct generation passed. Reverse replay matched all four applies. Physical mode requires a TAP wrapper. |
| Instrument alone | 7 | Two unassigned scan port diagnostics, three unresolved modules and two missing TSDB metadata files | Multiple scan outputs require shared control scheduling. |

The [full-chip access queue](tessent-ijtag-access.md) records the baseline,
input and output hashes, control decisions and per-mode checks for these
five compatibility cases. Strict mode still rejects the ranged `RefEnum`
spelling. The seven instrument-only results above are historical diagnostics
and provide no equivalence evidence.

### Procedure arguments in MBIST files

The [PDL corpus](../../tests/cases/pdl_eda/README.md) contains 22 Tessent
files with a required argument after a default. The reduced procedures in
`test_pdl_formals/run_formals_20261220` demonstrate how 2026.2 binds them.
For `iProc check {{a 2} {b }} {...}`, the call `iCall check 3 10` binds
`a=3` and `b=10`. With zero or one argument Tessent rejects the call.
Spelling the second formal as `{b ""}` supplies an actual empty default
and permits a zero-argument call. Local validation enforces IEEE 1687-2014
§7.9.5(a) in both profiles. It rejects the first declaration before any
call. See the remote logs for the bindings. Omit the diagnostic Tcl
`puts` when testing local execution because the generator provides no
standard output channel to PDL. These probes test only the declaration
and call, independently of the MBIST tool environment.

## Protected scheduling comparison

Use Tessent Shell 2026.2 with the generator's local-reset artifact. The
resource probes in
`tests/cases/ours/pattern_generation/resources/oracle_cases.json` use the
AccessProbe BSDL, a two-bit SIB and a select-qualified instrument.

| Probe | Strict comparison observation |
| --- | --- |
| Persistent/default take | Both write `gate=11` then `leaf.value=10100101` and preserve `gate=11`. Tessent also emits explicit TAP instruction write/read/apply and splits iState into bits. |
| Explicit release | Both open the gate and write the target. The generator's final gate is `00`. The vendor export retains `01`. |

The trace helper preserves literal `iState` commands and operands. Protect the
order and assumptions when investigating differences. The maintained child
select is explicitly qualified by the SIB. The licensed bundles for these
cases are under `test_icl_toolsets/test_protected_scheduling`, including
`tessent-reservations-qualified-resources` and `tessent-reservations-local-reset`.

## Transitive local-reset rewrite

Prepare the local-reset manifest from the repository root, then run and
compare as described under [Commands](#commands).

```sh
python3 tests/tessent_oracle.py prepare \
  --manifest tests/cases/ours/pattern_generation/local_reset/oracle_cases.json \
  --generator build/icl-pattern-generation --output build/local-reset-oracle
```

Preparation stages the generator-produced `--only_release_local_reset` artifact for
Tessent and the flattened PDL for comparison. The transitive fixture's strict
trace differs, including the final SIB state. The reference export is PDL
(`write_patterns -pdl`). Golden qualification can also request
`write_patterns result.v -verilog -pattern_sets oracle` and retain the complete
`result.v*` bundle. Offline regression uses the explicitly certified outputs.

## Primary-input comparison

Use `EqualWidthProbe_0096`, `WidthProbe_xx96` and
`AscendingWidthProbe_xx96` for Port contributions. The generator groups a
write to `data` as `0b10010110`. Tessent 2026.2 represents those bits as writes
to `data[7]` through `data[0]`. The examples drive `enable=1` in the same apply
group. The strict trace preserves the different spelling. The six writes to
unknown padding are maintained expected rejections.

The vendor bundles live in `test_icl_toolsets/test_primary_input_writes`
under the remote experiment root, in `tessent-primary-reference` and
`tessent-primary-comparison`. The directional apply-group certificate
procedure handles the bit-write grouping separately.

## Reset-passthrough comparison

For `AccessLink_ExplicitReset` and `AccessLink_ProcedureReset`, pass the
byte-preserving local-reset PDL artifact to Tessent. In these probes the
generator handles instruction selection inside retargeting and the vendor
export includes `iWrite tap.INSTRUCTION[3:0] 0b0011`,
`iRead tap.INSTRUCTION[3:0] 0b0001`, and an `iApply` before the core writes.
Tessent also spells `core.r` as `core.r[7:0]`. Use the literal comparison
to preserve these differences. `SerialWrite` records Tessent error ICL71-1
for an incomplete vendor interface.

Use `test_icl_toolsets/test_reset_passthrough` for remote runs. The existing
`test_equivalence` directory includes prefixed reference and comparison
bundles. See [the generator manual](../src/pattern/pattern-generation.md)
for the supported end-to-end reset-release workflow.

## Remote test organization

The local mount `/home/banana/remote_eda/lianghuaxiao/test/tessent_ijtag`
corresponds to `/data/workspaces/lianghuaxiao/test/tessent_ijtag` on
`lianghuaxiao@192.168.6.20`. Use `test_icl_toolsets/` under the remote root. Keep probes in descriptive
`test_<topic>` directories such as `test_oracle`, `test_contributors`,
`test_domains`, `test_address_defaults`, `test_tap_signals`, `test_equivalence`,
`test_reset_passthrough` and `test_connections`. Use a fresh run directory for
each execution and keep generated evidence outside Git.

Harness bundles record `case_directory_prefix: "test_"` and place each case
in `test_<case-id>`, keeping logical case IDs unchanged. For example:

```text
test_equivalence/
  tessent-prefixed-reference/
    bundle.json
    test_AccessLink_ExplicitReset/
      design_0.icl
      model.bsdl
      source_0.pdl
      run.tcl
```

The runner and comparison command require this explicit layout marker
even when the case list is empty.
Prepare a fresh bundle if the marker is missing. Both commands reject
unsupported prefixes, escaping case IDs and case directory symlinks.

## Input contract

In comparison mode the generator receives the original ordered ICL and PDL
inputs, with `--output ours.pdl --only_release_local_reset local_reset.pdl`. Tessent receives
the same ICL and **only `local_reset.pdl`**. This preserves the user's requirement
that Tessent need not discover/release local-reset TDRs itself. Missing generator,
failed execution or missing rewrite cannot pass as a successful comparison.

Reference-only mode is explicitly separate. It accepts original PDL only for
cases whose manifest declares that they need no local-reset rewrite. Such runs
measure vendor behavior; they do not compare our generator. The inspected
existing-network cases have global reset connections and no local-reset TDRs.
An explicit source `iReset` supplies initial state where needed; pattern sets
open with `-no_initial_ireset` so the harness does not secretly add a reset.

`tests/cases/ours/pattern_generation/oracle_cases.json` lists reviewed pairings,
top modules, ordered sources, reset policy and expected outcomes. Original EDA
ICL sources are reconstructed from their deduplicated module manifest using
`icl_corpus_inventory` and its shared parser. No second ICL parser or duplicate
vendor module library is introduced. The adapted iWrite sequence lives in
`tests/cases/tessent/pattern_generation/`, with attribution to the user's
`test/tessent_ijtag/test_iWrite/test_iWrite.tcl`. Byte-for-byte vendor imports
remain in `tests/cases/pdl_eda/`; that directory's integrity manifest is unchanged.

Module reconstruction emits namespace directives only at actual context changes,
including resets back to the global namespace. Tessent 2026.2 rejected an
intermediate version that emitted redundant `NameSpace;` directives in the two
global-only network cases (`Name spaces for ICL Modules are not yet supported`).
The corrected preparation produces byte-identical inputs/scripts to the eleven
successful expected-outcome reference runs, verified by their stored hashes.
Namespaced inputs remain intact and may expose this vendor limitation; our IEEE
parser's namespace support is not restricted to match the vendor.

## Commands

Run from the repository root; choose a fresh output directory for each run:

```sh
make tessent-oracle-check BISON=/usr/bin/bison
python3 tests/tessent_oracle.py inventory --output build/oracle-inventory.json
python3 tests/tessent_oracle.py prepare --reference-only --output build/oracle-reference

# Comparison requires generator-produced local-reset output; unsupported cases fail:
python3 tests/tessent_oracle.py prepare \
  --generator build/icl-pattern-generation --output build/oracle-comparison
```

Copy the prepared bundle and `tests/tessent_oracle.py` into a new directory
under `test_icl_toolsets/test_<topic>` in the authorized remote experiment area.
Use descriptive topic/run names without random suffixes and never overwrite a
previous run. On lianghuaxiao's EDA host:

```sh
python3 tessent_oracle.py run --output oracle-reference \
  --tessent /data/eda/mentor/tessent_2026/tessent_2026.2/bin/tessent
```

After copying a comparison bundle's results back:

```sh
python3 tests/tessent_oracle.py compare --output build/oracle-comparison
```

The static trace helper `build/pdl_pattern_trace` uses `pdl::Document`; it never
executes Tcl. It compares a flattened main sequence with Tessent's zero-argument
`oracle` procedure, preserving command order and operand spelling. Comments,
PDL-level declarations and notes are omitted. Dynamic substitution, variables,
unresolved calls/merges and ambiguous entries are unsupported, not silently
accepted. Different vector grouping or scheduling needs review. Equal static
operations alone do not establish hardware equivalence or shortest patterns.

## Reference address-contribution expectations

Use the address-contribution cases in the reference manifest with Tessent Shell
2026.2. The expected results are:

| Cases | Expected and observed outcome |
| --- | --- |
| Equal-width Port contribution, `0x0096` | PDL exported successfully |
| 16-bit descending/ascending group, `0bXXXXXXXX10010110` | Both exported PDL successfully; low eight source bits driven and enable asserted |
| Both 16-bit groups, `0x0096`, `0xff96`, `0b10010110XXXXXXXX` | All six rejected writes to bits fixed to unknown |
| Existing `test_iWrite` and `test_multi_from_so_sib` networks | Both exported PDL with explicit scan-register/SIB configuration |

The static trace helper parses successful exports. These cases exercise right
alignment with unknown leading bits for OneHotDataGroup Port contributions.
DataRegister and Instance contributions use the distinct fixtures below.

The inventory hashes all ICL/PDL inputs and classifies them as manifest cases,
generated syntax, syntax negatives or unpaired. Pair unpaired files with a
reviewed design and procedure entry before vendor execution. Reference jobs run
serially with a 120-second per-case timeout by default. To measure inventory
wall time and peak RSS, run:

```sh
/usr/bin/time -f 'elapsed=%e peak_kib=%M' python3 tests/tessent_oracle.py \
  inventory --output build/fresh-inventory.json
```

## Harness checks

An expected error requires a matching diagnostic and an ordinary
`tool_error`. A subprocess signal or a shell status of 128 plus a valid
signal counts as `crash` even if Tessent first printed the expected
diagnostic. A timeout also fails the comparison. The [multi-link logs](tessent-ijtag-access.md#reproduction-records)
show this sequence for exit 139.

`make tessent-oracle-check BISON=/usr/bin/bison` runs 26 Python harness tests and
17 static-trace tests (including multiple rejection subcases). Checks cover
original/rewrite routing, expected-error enforcement, timeout handling, stale
outputs, altered scripts/rewrites, inventory accounting, exact source module
reconstruction (including namespace resets), unsafe Tcl substitution and
ambiguous procedure entries, missing or invalid bundle layout markers and
unsafe case paths.
Subprocess protocol fixtures simulate the tools only in unit tests; they are
not evidence of generator/vendor equivalence. Native generator verification is
recorded separately in [the generator guide](../src/pattern/pattern-generation.md).

The trace requires literal words. Comparison requires a successful reference
expectation and unchanged hashed inputs and outputs. Preserve exact vendor
imports separately from source-attributed adaptations.

## Addressed-instance data defaults

The additional fixture `tests/cases/tessent/pattern_generation/address_defaults.icl`
is a completed adaptation of the *Tessent Shell Reference Manual v2023.4*,
`Instance`, Example 2. The exact local topic is
`htmldocs/tshell_ref/topics/Command_Instance_id9dd6ea02.html` under the manual
root. `tests/cases/ours/pattern_generation/address_partial_data.icl` supplies
independent explicit-binding, split-bus and insufficient-width variants. All
five use `write_address_child.pdl`; none requires a local-reset TDR release.
They are included in the maintained oracle manifest.

The topology probe `tests/src/pattern/tessent_address_defaults.tcl` loads both fixture
files beside the script. Set `ICL_TOOLSETS_PROBE_TOP` to one of the five top
module names below (default `AddressDefaultsTop`). Run in a fresh directory:

```sh
ICL_TOOLSETS_PROBE_TOP=SplitDefaultTop tessent -shell \
  -dofile tessent_address_defaults.tcl -logfile tessent.log
```

It uses `patterns -ijtag`, queries fan-in after `set_current_design` in setup,
then enters analysis to export PDL. Expected-error probes exit nonzero; that is
not a successful pattern export. Use the oracle harness for automated outcome
classification. Tool-generated logs/PDL belong under ignored `build/` locally.

Observed with **Tessent Shell 2026.2** in the isolated remote directory
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_address_defaults`:

| Top module | Observed data connectivity and pattern outcome |
| --- | --- |
| `AddressDefaultsTop` | Child `data[7:0]` maps to parent `data[15:8]`; `iWrite child.r 0x96` exports PDL driving address 5 (instance 4 plus register 1) |
| `SplitDefaultTop` | Child `upper[3:0]` maps to `{zfirst[1:0], asecond[0:1]}`, and `lower[0:3]` maps to `asecond[2:5]`; PDL export succeeds |
| `PartialDataTop` | Explicit child `data[7:4]` maps to `override_data[3:0]`; remaining child data bits have no fan-in; the requested write has no solution |
| `ExplicitDataTop` | Explicit `upper` maps to `override_data`; the entire `lower` port has no fan-in; the requested write has no solution |
| `ShortDataTop` | Elaboration fails with ICL48-1: parent logical data width 4 is smaller than required child width 8 |

IEEE 1687-2014 §6.4.6.6(c), printed p.87, defines logical data ordering:
ports top-to-bottom, each vector left-to-right. §6.4.7(v), printed p.112,
requires addressed-instance data defaults. The narrower-child leading-bit
mapping and suppression of the **entire child logical data bus** by any explicit
data binding are measured vendor behavior, not additional quoted IEEE rules.

The probe also shows that child AddressPort and WriteEnPort/ReadEnPort fan-in
includes address arithmetic/selection: child `address[1]` depends on parent
`address[1]` and `address[0]`. Enables depend on the full parent address. These control fan-ins reflect address decoding. The connectivity probe checks
Tessent's elaboration and PDL export. See the
[directional DataRegister comparison](tessent-goldens.md#dataregister-qualification)
for generator replay.

## Addressed register and instance contributors

`tests/cases/ours/pattern_generation/addressed_contributors.icl` supplies complete
self-constructed direct-register and nested-instance probes for IEEE 1687-2014
§6.4.15(b,c). Additional modules exercise mixed source widths and split logical
data buses in local tests. Tessent Shell 2026.2 ran the eight maintained cases in
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_contributors`.

Both tested groups have a 16-bit output supplied by an 8-bit contributor; the
instance case reverses the group/output vector direction. Observed results:

| Operation, for each contributor type | Tessent result |
| --- | --- |
| `iWrite observed 0x0096; iApply` | Rejects the leading output bits as fixed to unknown |
| `iWrite observed 0bXXXXXXXX10010110; iApply` | No solution; writing through this output does not automatically establish the addressed storage value in these probes |
| `iWrite target 0x96; iApply; iRead observed 0bXXXXXXXX10010110; iApply` | Exports PDL successfully |
| Same direct write, then `iRead observed 0x0096; iApply` | Also exports PDL, including comparisons of the high output bits |

`target` is an alias for the actual register. The successful direct writes drive
address 1 in the direct-register case and 17 (instance 16 plus register 1) in the
instance case. The failed writes identify the leading bits as structurally
unknown. A successful `iRead` on a primary output records an expected comparison;
it does **not** prove that the ICL model supplies those expected values or that
hardware would pass the test. In particular, the second read result must not be
interpreted as zero padding. No pattern simulation or hardware-equivalence check
was performed.

Run the maintained oracle manifest to check these expected vendor outcomes.
Parse successful exports with the shared trace helper and verify the retrieved
input and script hashes. The retained vendor bundle is
`build/address-contributors-final-evidence/`.

## Address-domain probes

The self-constructed `address_domains/` fixtures separate each top into its own
input file: Tessent validates modules while loading, so an invalid unused module
can contaminate another probe. Tessent Shell **2026.2** ran these cases in
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_domains`.
The corrected isolated run matched **5/5 measured expectations**:

| Top | Observed result |
| --- | --- |
| `ExplicitParentAddress` | ICL114-1 rejects explicit AddressPort input binding on an AddressValue instance, even when it is the complete parent address bus |
| `ExplicitScanAddress` | ICL128-1 rejects an addressable instance without parent AddressPort definitions; diagnostic explicitly says direct address bindings are currently unsupported |
| `ScanAddressBoundary` | An ordinary bank instance driven by one ScanRegister is accepted; writing `bank.child.r` drives register address 1 plus instance offset 4, write enable, and data through `control[17:0]` |
| `AddressOverflow` | Parent address width 2, instance offset 4, register address 1: exports root address **1**, truncating the mathematical sum 5 |
| `WideZeroAddress` | Direct register address `8'b00000001` under a 2-bit logical address is accepted and exports address 1 |

The bank's scan register declares `ResetValue 0`, required by Tessent ICL79-1
for its ReadEnPort source's implicit `iApplyEndState 0`. The runner still opens
with `-no_initial_ireset`; this declaration does not execute a reset. Earlier
unsuccessful probes lacked that declaration or overrode an unsigned parameter
with a sized value (ICL36-1), so they did not establish address behavior.

IEEE 1687-2014 §6.4.9(r,s,u), printed p.121, requires additive computed addresses
and sufficient logicalAddress width. Our address resolver rejects sum 5 on a
2-bit bus; Tessent's measured truncation is recorded as a vendor difference,
not adopted as a standard rule. Explicit parent bindings remain supported by the
resolver under §6.4.7(s)'s explicit-connection exception, despite the Tessent
limitation. These two cases are intentional compatibility differences and
must not become claims of identical generator/vendor output.

Generated evidence resides in `build/address-domains-corrected-evidence/`.
The maintained manifest contains 29 cases. Three successful exports have been
checked by the shared PDL trace parser; no hardware simulation or completed
pattern-generator comparison is claimed.

## AccessLink with external BSDL

`AccessLink_ActiveSignal` is a complete self-constructed ICL/BSDL/PDL input set
under `tests/cases/ours/pattern_generation/access_link/`. Its BSDL defines a
four-bit TAP instruction register and distinct IJTAG_ON/IJTAG_OFF opcodes. Both
instructions select the instrument interface; only IJTAG_ON activates
`tap.long_setup`, which selects the instrument register in a ScanMux.

Tessent Shell **2026.2** successfully loaded the BSDL, elaborated the network and
exported these operations (no initial reset):

```tcl
iWrite tap.INSTRUCTION[3:0] 0b0011
iRead tap.INSTRUCTION[3:0] 0b0001
iApply
iWrite core.r[7:0] 0b10010110
iApply
```

The initial exploratory fixture included a ResetPort and ResetValue; Tessent
rejected ambiguous reset inference (ICL124-1) because the generated TAP has
multiple ToResetPorts. The final fixture omits reset behavior to isolate
instruction selection; it does not assume the register starts at zero. The
handwritten exploratory runner is `tests/src/pattern/tessent_access_link.tcl`.
Generated expanded ICL stays under ignored `build/`; it parses with our shared
ICL frontend but is not a verified independent model of the TAP.

The maintained oracle manifest accepts an optional **single** `bsdl` repository
path per case, matching Tessent's `read_icl -bsdl_file` option. Each such case
requires `bsdl_entity`, either one name or a nonempty list of names
unique without regard to case. The harness stages and hashes one
`model.bsdl`. The generator and trace reader receive one
`--bsdl ENTITY model.bsdl` per name. See the
[multiple-TAP manifests](../../tests/cases/ours/pattern_generation/multiple_taps/probe_cases.json)
and the [observed import limit](tessent-ijtag-access.md#bound-tap-replay).

An optional `active_tck_period_ns` supplies a positive whole nanosecond
period to the generator and Tessent. The optional Tessent setting
`compare_constant_capture_values` accepts `on`, `off` or `auto`. Omitting
either key keeps the tool default. The round-trip checks compare these
settings, the job outcome and the staged Tcl with the case definition.
At recording and offline replay, each directly copied ICL, PDL and BSDL
file must also match its repository source hash. An `icl_origin` design
is assembled from the manifest modules and has a separate staged hash.
Changing a setting requires a separate run.

Inventory includes explicitly declared inputs regardless of filename extension
(including `.vhd` BSDL files). A missing, changed or out-of-repository BSDL
fails staging or validation. Use the remote test directory
`test_icl_toolsets/test_domains` for the vendor reference run and check the
trace for the instruction and data operations above.

## Indexed ActiveSignal probes

Three self-constructed variants under
`tests/cases/ours/pattern_generation/access_link/` exercise descending `[3:1]`,
ascending `[1:3]` and single-bit `[3]` ActiveSignals, each connecting an indexed
bit to the instrument's mode input. The variants load `simple.icl` first and
replace only `AccessTop`; the common instrument definition is not duplicated.
The maintained manifest records all three as expected vendor syntax errors.

Tessent 2026.2 rejects the brackets in these ActiveSignals declarations with
ICL1-1 before pattern export. IEEE 1687-2014 §6.4.17 permits
`reg_port_signal_id` for ActiveSignals. The local parser accepts the indexed
forms and the instruction component resolves indexed outputs using the
shared range and parameter evaluator. Use local model and replay cases for
the [indexed ActiveSignals](../src/pattern/pattern-model-coverage.md#bsdl-and-tap-behavior)
scope. The vendor oracle checks the measured rejection.
