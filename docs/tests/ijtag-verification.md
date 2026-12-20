# Verify an IJTAG access network

This optional repository test retains the identifiers G7–G9 for traceability.
It is separate from [pattern generation and software acceptance](../requirements.md#ijtag-network-verification).
Its design files, simulators and observations are outside the application interface.
It compares independently identified access ports, generates authorized scan
probes and checks observed samples. A pass applies to the supplied design
revision, reviewed mapping, timing and probes. Keep the [Tessent comparison](tessent-oracle.md#nine-design-dependent-rules)
and the [device investigation queue](tessent-ijtag-access.md) separate.

## Run the reference design

From the repository root, use the dynamic generator build environment
(including Z3 and Tcl), Python 3.9+ on Linux, Yosys and Icarus Verilog.

```sh
make ijtag-verification-check
cd tests/src/pattern/device
run=$(mktemp -d)
yosys -q -p "read_verilog chain.v; hierarchy -check -top Chain; proc; check -assert; write_json $run/ports.json"
python3 ../verify_ijtag.py chain.json --yosys "$run/ports.json" \
  --bench bench.sv chain.v --emit "$run/replay"
python3 ../verify_ijtag.py chain.json --yosys "$run/ports.json" \
  --trace "$run/replay/observed"
```

Build just the native helper with `make build/ijtag_model`. This leaves
the installed commands unchanged. The [chain fixture](../../tests/src/pattern/device/chain.v)
has two nested SIBs and a three-bit retained register. Seven probes
exercise three registers, both inputs of each mux and 68 serial bits over
30 scans. The [testbench](../../tests/src/pattern/device/bench.sv) samples
the device directly. The driver receives only stimulus. The regression
also inverts the RTL capture and requires a failing SO comparison.

The command writes JSON to stdout. Exit 0 means all applicable checks
passed, 1 means a mismatch and 3 means incomplete evidence or coverage.
A mismatch takes precedence over a gap. Exit 2 identifies invalid input,
stale or malformed traces, elaboration errors or tool failures. Use a
**new** directory for each `--emit`. The directory holds `report.json`,
`stimulus`, the per-probe source PDL and any supplied or simulated
`observed` file. A failed verification cannot replace an earlier run.

The report includes the request, digests, tool information, typed model,
per-rule results, per-object evidence and events. Check `coverage` for
scheduled routes, `observed` for witnessed targets and `replay` for
comparisons. A scheduled branch still requires a matching observation.
A missing sample or unknown cared bit leaves a gap. A known wrong bit
fails even if another bit is unknown. Bit offsets start at zero in the
displayed string. Serial strings are chronological, register strings
follow ICL declaration order and expected `x` masks a comparison.

## Prepare a design

Start with the [manifest](../../tests/src/pattern/device/chain.json).
The designer supplies an independent inventory and confirms the revision
and configuration of the RTL, simulation and ICL. Keep the original Yosys
hierarchy and port indices. Preserve the ordered ICL source set. Do not
use the ICL export itself to infer missing implementation ports.

| Manifest key | Meaning |
| --- | --- |
| `revision`, `top`, `rtl_top`, `strict` | Nonempty revision and top names. Set the boolean profile explicitly. Use the ICL parameter values from the supplied definitions and instance bindings. External overrides are unsupported. |
| `icl`, optional `bsdl` | Ordered file names relative to the manifest. Each BSDL item has `entity` and `path`. The generator's frontend owns binding and rejects duplicate BSDLEntity clauses. |
| `scopes` | Map each ICL instance path to a scope record. The top key and its RTL path are empty strings. Include each handoff scope, even if it has no ports. |
| `taps` | Complete list of physical device interfaces. Each maps `tap_scan_in`, `tap_scan_out`, `tap_scan_mode`, `tap_scan_clock` and optional `tap_scan_reset` to RTL top pins. An empty list asserts no device TAP. Omitting the list leaves the check open. |
| `loads` | Map exact scan register names to arrays of allowed binary words. Each word requests an independent reset and probe. Include authorized prerequisite values, including IR opcodes. No implicit permission for filler writes. |
| `observe` | Names of accessible register update points, ScanMux branch witnesses, startup outputs and opaque interfaces. The driver maps each name to the actual design point. |
| `opaque` | Optional map from interface name to authorized positive latency. This must agree with a sized ICL default load. The driver must have access at that boundary. |
| `timing`, `budget` | Use `csu-v1` below. The optional probe budget defaults to 128, maximum 1,024. Each opaque polarity also costs one attempt. |

Each scope specifies a dot-separated RTL instance `path`, `complete`
boolean and `roles` mapping **all** local pin names to exact ICL port
kinds or `functional` for unrelated pins. Use the local pin lists
`low` for active-low controls, `iclock` for clocks used by iClock and
`retarget` for TMS inputs and forwarded TMS outputs on retargeted
interfaces. Include empty lists explicitly. A missing role, incomplete
scope or ambiguous signal mapping prevents a pass. BSDL-generated pins
cannot establish an authored ICL declaration. The physical TAP comparison
uses the complete role-to-net tuple so individual shared pins are allowed.

For each permitted word the helper uses the scheduler for the write and
an additional comparison on an explicit self-capture. It checks each
actual load before publishing the probe. It follows the selected SO to SI
path with the pre-update selector values, then applies the loads. The
report includes the logical apply number and all prerequisite scans.
Only complete scalar updates and single-TAP or standalone paths are
supported. Parallel lanes, mixed TAPs, callbacks and unresolvable paths
remain gaps. Segmented port mappings and indirect clock or TMS logic
may also need additional evidence. A blocked or unselected row never
counts as covered. Limit runs to 4,096 requested words, 65,536 bits of
opaque latency, one million event symbols, 64 MiB per input or tool
output and 60 seconds per subprocess. Existing scheduler limits still apply.

## Capture independent samples

For an external run, omit both `--bench` and `--trace`, specify
`--emit`, then drive the resulting `stimulus` with the reviewed driver.
Expect exit 3 until the required samples are available. Run again with
`--trace FILE` and the same inputs and helper. Alternatively, pass a
trusted bench and source paths explicitly with `--bench`. Icarus compiles
top `bench` in a private directory. The manifest cannot launch a bench.

The first line of both files is the same run identifier. It binds the
manifest, helper, ordered sources, Yosys inventory and scheduled events.
Treat it as a consistency check. The caller must establish provenance
and protect the capture. Each remaining stimulus line contains
`id command target input output width serial` separated by spaces.
A dash denotes an unused field. Each observation is one JSON object
with the same zero-based integer `id` in order and the actual `edges`.
Use lowercase `x` or `z` for unknown data. Keep the entire event even
when some observation points are unavailable. Omit unavailable samples.
The verifier validates the fields for each event, including samples
outside the active path. A reset release cannot change known retained
bits, even before the first write.

| Command | Required csu-v1 samples |
| --- | --- |
| `power` | `PF` marks power-up and first use. In `state`, report the two sampled levels per startup pin bit in declaration order. |
| `reset` | `AR` marks asynchronous assertion and release with TCK stopped. Supply `asserted` and `state` maps. Check reset values and retention after release, including both reachable prior levels for every update bit. |
| `scan`, `ir`, `dr` | Prefix TAP events with `I` or `D` for the observed phase. Record `C` on rising capture, one `S` per rising shift and `U` on falling update. Sample `so` before each shift, `route` as zero-based elaborated row numbers before update, then `state` after update. Include known held registers. |
| `shift` | Shift at the named opaque boundary, one `S` per bit. Return `so` including initial unknowns. Check both the sequence and its complement after the known delay. |

For example, the first scan of the reference design has this shape.

```json
{"id":1,"edges":"CSU","so":"0","route":{"a":0,"child.b":0},"state":{"outer":"0","child.inner":"0","child.leaf.payload":"xxx"}}
```

## Optional verification criteria

These criteria apply only when running this separate check. Limit the
comparison to the IJTAG access network and instrument interfaces. Exclude
instrument algorithms. Preserve ordinary generation, standalone clients,
TAP operation and both language profiles.

- **G7 — Compare ICL with an independent design.** Bind the ordered ICL
  inputs, top, parameters and BSDL models to a named implementation revision.
  Use an independently elaborated port and connection inventory, such as
  Yosys JSON with a reviewed map of access roles and physical pins. Check
  both directions for required access ports. Allow extra functional ports.
  Preserve instance identity, bit indices, direction, width and polarity.
  Do not infer a role from a spelling or count a generated pin as an
  authored declaration.
- **G8 — Generate structural verification patterns.** Use the existing
  elaborator and scheduler to target each observable scan register and
  each ScanMux input in the selected network. Respect allowed loads,
  prerequisites, shared controls and work limits. Record the actual
  selected paths, shifted lengths, apply boundaries, expected returns
  and care masks. Distinguish attempted, selected and independently
  observed targets. Explain every gap, including blocked access,
  unsupported constructs and exhausted budgets. A selected path alone
  cannot distinguish two branches with identical observable responses.
- **G9 — Compare independent observations.** Replay generated probes on
  matching HDL or compare independently captured traces tied to the same
  inputs, initialization and stimulus. Check reset, clock edges, capture,
  shift, update, serial order and cared values at the specified sample
  points. A SIB may close on the target update. Check the preceding
  capture and the resulting route separately. Preserve unknowns. Missing
  observations cannot satisfy a cared comparison.

Apply the following IEEE 1687-2014 checks to each relevant object.

| Rule | Design evidence and acceptance criterion |
| --- | --- |
| §6.4.5(k), p. 80 | All handoff access ports have the required functions and exact simulation-model names. |
| §6.4.6.15(b), p. 99 | An existing TMS input associated with an interface used for retargeting has a TMSPort declaration. |
| §6.4.6.16(f), p. 100 | An existing forwarded TMS output on such an interface has a ToTMSPort declaration. Check its mapped connection. |
| §6.4.6.19(a), p. 102 | A functional clock used by `iClock` has the corresponding ClockPort declaration and binding. |
| §6.4.6.22(a), p. 106 | For ToTRSTPort without TRSTPort, observe assertion after power-up and release by first use at the declared polarity. |
| §6.4.8(h), p. 114 | Exercise reset from distinguishable prior values. Each reset-responsive ScanRegister declares ResetValue. Compare its observed value with the declaration and test retention separately. |
| §6.4.16(c), p. 132 | Verify non-inversion across each black-box scan interface with an independent path or a distinguishing serial sequence at the known latency. |
| §6.4.17(c), p. 135 | Match exactly one standard AccessLink to each device-level IEEE 1149.1 interface, with at most one BSDLEntity per link. Resolve aliases without conflating TAPs that share individual pins. |
| §6.7(c), p. 142 | Check every existing TMS input against the declarations, including pins absent from all ICL references. |

Record pass, fail, unresolved or not applicable per object and rule. Require
evidence for exclusions. Keep structural coverage and replay verdicts
separate from the rule results. A mismatch fails verification. Missing,
ambiguous or stale evidence and incomplete required coverage prevent
success. Identify the relevant object, probe, first differing bit or edge,
expected and observed values, input identities and tool versions. Preserve
prior valid outputs on failure. Include positive, negative and missing
evidence cases for each rule. Report fixture results separately from
qualification of a particular device.

## Reference evidence and limits

The [regressions](../../tests/src/pattern/test_ijtag_verification.py)
use both positive and deliberately corrupted observations. Missing evidence
also has a separate check for each rule.

| IEEE 1687-2014 | Fixture and contrast |
| --- | --- |
| 6.4.5(k) | Chain and Bridge inventories. An extra functional pin is allowed. Changing bus order or omitting an access pin fails. |
| 6.4.6.15(b), 6.7(c) | Bridge and AccessTop. Contrast declared TMS with an omitted input and a generated pin. |
| 6.4.6.16(f) | Bridge. Disconnect the forwarded output from its source net. |
| 6.4.6.19(a) | Host and Bridge. Change the mapped child clock connection or use a data port as a clock. |
| 6.4.6.22(a) | Bridge. Compare active-low startup with a missed pulse, late release and unknown assertion. |
| 6.4.8(h) | Chain. Corrupt asynchronous assertion, held storage or a deselected register. |
| 6.4.16(c) | Opaque. Contrast eight-bit delay with inversion, one-bit slip and unknown output. |
| 6.4.17(c) | AccessTop with AccessProbe BSDL. Compare a single TAP, an aliased duplicate and distinct TAPs sharing pins. |

Only Chain uses the live Yosys and Icarus path in these tests. The other
checks use independent fixture inventories or synthetic trace vectors.
The TAP comparison checks link ownership. A design-specific bench must
drive the controller for physical replay. The event protocol checks the
reported phases and digital values. It does not verify analog timing.

### CDC 1

In [chain.v](../../tests/src/pattern/device/chain.v), Chain, child and
child.leaf share top tck directly at 1:1. Rising-edge shadows supply the
return path. Falling-edge updates drive the mux and select inputs.
Yosys hierarchy, process conversion and structural checks passed. Icarus
exercised capture, shift and update. No independent clock crosses the
fixture boundary. Half-cycle physical timing was untested.

### RDC 1

Top reset asserts asynchronously on outer and child.inner. The leaf
update register retains its value. The fixture driver stops TCK during
assertion and release and allows the selects to settle before capture.
Icarus checked both SIB resets and payload retention. The contract
excludes reset during an active shift. Recovery, removal and physical
CDC/RDC signoff remain outside this fixture.
