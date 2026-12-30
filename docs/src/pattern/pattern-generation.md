# Pattern generation

`icl-pattern-generation` executes PDL and retargets supported instrument accesses
through an elaborated ICL network. It emits replayable PDL, with optional flat
ICL, source-preserving reset releases, modeled readback and STIL. Use the
[model coverage guide](pattern-model-coverage.md) to check whether a topology is
supported and the [open requirements](remaining-work.md) for unresolved cases.

| Task | Jump to |
|---|---|
| Try a complete flow | [Build](#build-and-run) · [Serial example](#complete-serial-example) · [Commands](#command-support) |
| Select an access path | [DataRegisters](#dataregister-access) · [Standalone scans](#standalone-scan-topology) · [Opaque roots](#opaque-root-scans) · [TAPs](#tessent-generated-tap-controllers) |
| Control a sequence | [Merges](#merge-scheduling) · [Reservations](#resource-reservations) · [Reset](#reset-and-initial-state) · [Clocks](#clocks-and-waits) |
| Check results | [STIL](#exporting-tap-vectors-as-stil) · [Callbacks](#explicit-dataregister-callback-execution) · [Observations](#modeled-observations) · [Verification](#current-verification) |
| Change the generator | [Source map](../architecture.md#pattern-generator) · [Implementation details](architecture.md) · [Model tests](../../tests/src/pattern/model-verification.md) |

## Build and run

Install the repository's build prerequisites and Z3
development files. You can also set `Z3_CFLAGS` and `Z3_LIBS`, or build the
pinned Z3 4.13.3 dependency under `build/` with `make z3-deps`. A static build
needs static Tcl and Z3 archives. The Makefile accepts `Z3_PREFIX` and
`Z3_STATIC_LIB`. [Build prerequisites](../../../README.md#build-and-install)

```sh
make dynamic
build/icl-pattern-generation --help
```

Use `make static` for `build/icl-pattern-generation-static` or
`make install-dynamic` to install the dynamic tools. The editor-only targets
`make icl-dynamic` and `make pdl-dynamic` do not need Z3. The commands below
run from the repository root unless otherwise stated.

```sh
build/icl-pattern-generation --icl design.icl overrides.icl \
  --pdl setup.pdl procedures.pdl --top_module Top \
  --output result/Top.pdl --debug --log result/run.log
```

- Supply ICL and PDL in execution order. A later ICL definition replaces a
  module of the same name in the same namespace with a warning. In
  `--strict-ieee` mode, local constraints such as duplicate properties and
  unknown bits in `iApplyEndState` apply to the surviving module. Every
  definition must still parse. A literal zero width such as `0'b0` is an
  invalid size token even in a replaced module (IEEE 1687-2014 §6.3.8,
  p. 62). PDL procedure replacements affect subsequent calls. A read
  or write queued before replacement retains its original binding and
  caller. A later apply can report both locations for an invalid value.
- Omit `--top_module` when there is one uninstantiated module. Use `::Top`
  for root scope or `library::Top` for a named namespace. An unqualified name
  must be unique. [Qualified namespace example](pattern-retargeting-references.md#qualified-root-module-selection)
- Use `--skip_child_blocks FILE...` on inputs listed under `--icl` to skip
  Tessent child blocks in those files. `--skip_child_block` and `--skip` are aliases.
- Output defaults to `out/<top>.pdl`. `--debug` writes `debug/<top>.icl` beside
  the output. `--log` copies diagnostics to a separate file. Input and output
  paths must be distinct, including symlink and hardlink aliases.

| Output option | Use |
| --- | --- |
| Default PDL | Schedule logical requests. Generated PDL expands procedure access and includes prerequisite writes and applies. |
| `--debug` | Preserve the elaborated topology, hierarchy associations and bound TAP metadata for flat-model replay. |
| `--local_reset_structure PATH` | Write [local reset controls](#local-reset-structure) as JSON. With ICL alone this produces no PDL. |
| `--local_reset_commands PATH` | Write just the [local reset commands](#local-reset-commands) once per distinct release write. |
| `--only_release_local_reset PATH` | Also write the input program with required reset releases inserted at caller sites. |
| `--physical_pdl` | Interpret each qualified nonempty register apply as one exact TAP capture, shift and update. Supply the flag on replay. |
| `--model_readback` | Enable getters backed by modeled storage and captures on qualified routes. |
| `--stil PATH` | Also export pin vectors and cared comparisons for qualified TAP patterns. |

Diagnostics identify the source command and call chain. Unsupported structure
or operations and solver or replay budget failures need different remedies.
Generation validates the artifacts before moving staged files into place.
A failure during publication can occur after an earlier file has been renamed.

## Complete serial example

Save this as `network.icl`.

```icl
Module Network {
  ScanInPort si;
  ScanRegister gate { ScanInSource si; }
  ScanRegister target[3:0] { ScanInSource gate; }
  ScanMux route SelectedBy gate { 1'b0: gate; 1'b1: target[0]; }
  ScanOutPort so { Source route; }
}
```

Save this as `configure.pdl`.

```tcl
iPDLLevel 0
iProcsForModule Network
iState gate 0
iWrite gate 1
iWrite target 10
iApply -together
```

`iState gate 0` declares a starting hardware state the caller must establish.
A `ResetValue` in ICL supplies the value on a modeled reset event.
The first generated scan opens `gate`. The second writes `gate` and
`target` on one update edge. The target is bypassed during the first scan.

```sh
bin=build/icl-pattern-generation
"$bin" --icl network.icl --pdl configure.pdl --output result/Network.pdl --debug
"$bin" --icl result/debug/Network.icl --pdl configure.pdl --output result/from-flat.pdl
"$bin" --icl network.icl --pdl result/Network.pdl --output result/second-pass.pdl
cmp result/Network.pdl result/from-flat.pdl
cmp result/Network.pdl result/second-pass.pdl
```

For this example, each comparison checks deterministic serialization and
scheduling. Inspect the model's capture and output paths separately when
validating expected device values.

## Command support

| Command | Execution |
| --- | --- |
| `iPDLLevel`, `iProcsForModule`, `iProc`, `iCall`, `iPrefix`, Tcl expressions | The bounded runtime expands commands in order. Procedure module scope and instance prefix resolve the targets and parameters. |
| `iWrite`, `iRead`, `iApply` | Queue accesses and schedule them at apply. Writes use controlling fill for X or unselected bits. Reads use expected values only for comparison. |
| `iScan` | Request an exact-width interface, chain or qualified TAP scan. |
| `iState` | Supply a data, controlling-value or observation assumption without a hardware transaction. |
| `iReset`, `iReset -sync` | Reset the top-level model and cancel queued accesses. `-sync` requests a clocked TAP reset. |
| `iTake`, `iRelease` | Reserve or release supported resource bits. An applied explicit write or later `iState` establishes the protected value. |
| `iMerge -begin`, `iMerge -end` | Run valid merged calls in source order or batch compatible calls. |
| `iClock`, `iClockOverride`, `iRunLoop` | Select a versioned clock definition, wait relative to a supported clock, advance TCK or wait for an elapsed duration on qualified models. |
| `iGetReadData`, `iGetMiscompares`, `iGetStatus` | Query observation history. Use `--model_readback` for modeled actual data and comparisons. |
| `iSetFail "message"` | Report each Level 1 execution once on stdout and in the optional `--log`. Continue without changing `iGetStatus` or emitting a level-0 command. Internal rewrite attempts and verification runs do not repeat the message. |
| `iSetFail "message" -quit` | Abort Level 1 execution, report the message and leave existing pattern outputs in place. Tcl `catch` cannot resume execution. |
| `iNote` | Record literal or Tcl-computed text. STIL carries each line as a comment at the action boundary. |
| `iOverrideScanInterface` | [Set client capture, update or broadcast](#override-a-standalone-scan-interface) on modeled standalone clients. |

This table covers execution. The formatter and language server accept a broader
syntax.

### Operands and apply groups

Use register, port or alias names in the current instance scope. Slices and
concatenated or inverted alias bits map in declaration order. Enums resolve
against the selected declaration's `RefEnum`, with the actual instance
parameters. An alias needs its own enum declaration. A numeric operand or enum
must fit the selected width without losing significant bits.

An unsized enum member takes the width of the register, port or alias using it.
For example, two registers of widths 2 and 4 can share
`Enum E { Run = 1; }`. Their `DefaultLoadValue Run;` values are
`2'b01` and `4'b0001`. In `Run = 1'b1,0;`, only the unsized zero expands
to fill the remaining bits, producing `2'b10` and `4'b1000`. The unsized
element needs at least one bit. An explicitly sized member must match the
register width. The same sizing applies to reset and capture values,
logic comparisons and broadcast writes. A broadcast write still needs
the width of the longest register in the group.

For an enum comparison in a `LogicSignal`, write `bist_setup == LongSetup`
for IEEE 1687-2014 §6.4.10(k). Default generation also accepts the explicit
whole range used in [Tessent LBIST models](../../tests/tessent-oracle.md#whole-register-enum-comparisons).
For a declaration `bist_setup[2:0]`, the expression `bist_setup[2:0] == LongSetup`
uses the declared order. Writing `[0:2]` reverses the bits before comparison.
A partial selection cannot use the whole register's enum. Strict generation
rejects both explicit ranges.

The trailing option `-ignore_when_value_already_present auto|off|on` retains
the original write operand and the generator's explicit-load policy. For
example, `iWrite data 1 -ignore_when_value_already_present off` requests
value 1. Use a separate explicit apply where the device protocol requires an
observable update event.

Repeated writes to a bit use the latest requested value. An unqualified read
or X expectation has no cared comparison bits, but still requests a capture
for a supported target. Ordinary `iApply` may use multiple transactions.
`iApply -together` requires all queued writes to share an update cycle.
Prerequisite operations may precede it. Ordinary reads can use separate
captures. The scheduler checks a selected read through the actual capture route
and preserves its requested data through preparation, including TAP instruction
setup and reset release. Unselected bits and inactive observation arms may
change when doing so preserves the requested observation.

For vector-port references in Tcl, put literal bracketed targets in braces when
needed, for example `iWrite {data[0]} 1`. The runtime recognizes supported
PDL ranges and handles parameterized selections. Use
[the Tcl runtime documentation](../pdl/pdl-tools.md) for parser and execution details.

### Typed vector-port functions

Disjoint, contiguous vector functions can share a base name while retaining
their type, direction-dependent attributes, enum and clock properties. Whole-bus
and selected references use the declared bit order across the functions.
Overlaps, gaps, mixed directions and scalar or non-port collisions are errors.
Access and enum eligibility follow the functions selected by the operand.

### Alias instance boundaries

Use the instance connections declared by ICL when a reference crosses into a
child. Aliases retain logical name, bit order and polarity at their legal
scope. Parent hardware references reach child output terminals, and child
input bindings can consume legal sibling outputs. Expose internal sources with
the appropriate typed port. PDL may use an alias for otherwise inaccessible
child storage within the permitted alias scope. Such an alias cannot drive an
ICL hardware connection, including through a wrapper or slice. Clock, reset
and interface controls also need legal terminal kinds and ownership. Flat ICL
retains the instance associations used to resolve these references.

An ICL `ScanOutPort` sourced directly from a ScanRegister must use the
rightmost declared bit. For `DR[2:0]` use `DR[0]`, and for `DR[0:2]` use
`DR[2]`. [Endpoint comparison](pattern-retargeting-references.md#warptap-scan-output-endpoints)

### Alias access-group example

An Alias with `AccessTogether` groups the supported members it resolves to,
including nested aliases and slices. Writes share one update. Reads in that
alias share a capture. Independent requests in a plain apply can use a separate
transaction. The rule applies to qualified scan, DataRegister and primary-port
accesses.

```sh
mkdir -p out/access-together
cat > out/access-together/input.pdl <<'PDL'
iProcsForModule Network
iState gate 0
iWrite pair 1
iWrite c 0
iApply
PDL
build/icl-pattern-generation \
  --icl tests/cases/ours/pattern_generation/access_together.icl \
  --pdl out/access-together/input.pdl --output out/access-together/result.pdl --debug
```

In the fixture, `pair` aliases `a, ~b` behind one mux route and `c` uses the
other. The generated pattern resolves the inversion and retains a common
`iApply -together` for `pair`.

Alias `iApplyEndState` defines known per-bit defaults along ungated direct
paths to supported ScanRegisters, DataRegisters, primary DataInPorts or
compatible constants. Defaults on registers agree with their reset values.
An explicit write overrides the default for its apply. A later apply or final
cleanup restores it. An end-state update can close a scan gate on the same
edge that writes its target. Automatic restoration respects reservations.
[Alias end-state reference](pattern-retargeting-references.md#alias-end-state-obligations)

### DataRegister end-state example

Save this ICL as `end-state.icl`.

```icl
Module EndState {
  DataInPort data;
  DataInPort en;
  DataRegister value {
    WriteDataSource data;
    WriteEnSource en;
    ResetValue 1'b0;
  }
  DataOutPort observed { Source value; }
  Alias idle_value = value { iApplyEndState 1'b0; }
}
```

Save the following PDL as `end-state.pdl`.

```pdl
iProcsForModule EndState
iReset
iWrite value 1
iApply
iRead observed 1
iApply
iRead observed 0
iApply
```

```sh
build/icl-pattern-generation --icl end-state.icl --pdl end-state.pdl \
  --output out/end-state.pdl --debug
```

The first comparison sees the override. The generated PDL names the held
register value in that comparison frame so replay preserves it until the
following restore frame. The second comparison sees the default. Use
`out/end-state.pdl` with either the source ICL or `out/debug/EndState.icl`
to regenerate the same sequence.

### Scan-driven DataRegister restoration

Use the same `end-state.pdl` with this model saved as `scan-end.icl`.
The high bit of `bus` enables writes and the low bit supplies the data.

```icl
Module EndState {
  ScanInPort si;
  SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
  UpdateEnPort update; TCKPort clock;
  ScanInterface client {
    Port si; Port so; Port select; Port capture; Port shift; Port update; Port clock;
  }
  ScanRegister bus[1:0] { ScanInSource si; ResetValue 2'b00; }
  DataRegister value { WriteDataSource bus[0]; WriteEnSource bus[1]; ResetValue 1'b0; }
  ScanOutPort so { Source bus[0]; }
  DataOutPort observed { Source value; }
  Alias idle_value = value { iApplyEndState 1'b0; }
}
```

```sh
build/icl-pattern-generation --icl scan-end.icl --pdl end-state.pdl \
  --output out/scan-end.pdl --debug
build/icl-pattern-generation --icl out/debug/EndState.icl --pdl out/scan-end.pdl \
  --output out/replay.pdl
cmp out/scan-end.pdl out/replay.pdl
```

The first scan loads `bus=0b11`. The next apply groups `iRead observed 0b1`
with `iWrite bus 0b10`. The parallel comparison samples the held one before
the scan restores zero. The final comparison sees zero. The replay produces
the same three applies. [Tessent comparison](../../tests/tessent-goldens.md#scan-driven-end-state-comparison)

## PDL bit indices

Use decimal, hexadecimal or binary indices in parentheses or square
brackets. For a register declared as `value[3:0]`, these writes select
the same two bits in the same order.

```tcl
iWrite value(3:2) 1
iApply
iWrite value[0x3:0b10] 1
iApply
```

Each endpoint has its own base. Reversing the endpoints reverses the bit
order. The generator accepts upper- and lowercase prefixes, including for
clock and reservation targets. Each index must be known, within the
declared vector and representable as a nonnegative signed 64-bit integer.
An X in data can mask a comparison. An X in an index cannot select a bit.

## IEEE generator checks

Add `--strict-ieee` to generation and both replays to check a narrower
IEEE 1687-2014 profile. Omitting the option retains compatibility with
inferred controls, coupled enables and variable opaque scan lengths.

### Strict output and replay

The main pattern uses a versioned level-0 procedure. The generator checks
the complete output with the strict PDL parser before publishing it.
For example, a local reset controlled by a single active-low TDR could yield

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule Chains
# icl-pattern-generation entry
iProc generated_pattern {} {
iReset
iWrite release 0b1
iApply
iWrite a.value 0b0111
iApply
}
```

IEEE 1687-2014 §7.5.4 leaves entry selection to the tool. Pass the generated
file alone with the same top and options to replay it. The exact header,
marker comment and sole procedure identify the entry. Keep the end of the
file as generated, with no extra comments or blank lines after the closing
brace. An unmarked procedure library remains inert. When loading the
pattern with other PDL files, a pattern set or explicit setup or end
calls, invoke the procedure explicitly.
For example, a separate caller file can contain

```tcl
iPDLLevel 1 -version STD_1687_2014
iCall generated_pattern
```

The optional `--only_release_local_reset` file preserves the caller's source form.
Only the main output uses the level-0 wrapper.

### Repeated scan segments

For a single BSDL-backed TAP, the generator can share a scan description
across repeated domains, banks and leaves. It checks every connection,
including the serial order and the reset chain, before using this path.
Each instance retains its own state. A domain switch closes the previous
entrance while opening the requested one. The route **before** that update
determines which bits shift. A child release takes effect only after its
parent has released on an earlier update.

This path supports a literal initial reset followed by individual whole
payload accesses or monotonic releases, and replay of complete scan frames.
It checks an inserted release sequence by scheduling the rewritten caller
again with automatic insertion disabled. Other inputs and options, including
strict IEEE checking, Tcl and physical replay, use the general implementation.
See the [scale campaign](../../tests/hierarchical-local-reset-scale.md)
for measured coverage and limits.

### Ordered strict inputs

A versioned stream must start with `iPDLLevel 0 -version STD_1687_2014` or
`iPDLLevel 1 -version STD_1687_2014`. The initial declaration must be
literal. The generator checks the stream before running Tcl and rejects
an initial version established only at execution, including by a computed
command or an expanded list. An inactive Tcl branch establishes no version.
Each file must finish its own commands and comments. Later
files may inherit the level and module binding. End an explicit top-level
`iPDLLevel` declaration with a semicolon, LF or CRLF. In level 1, a
later switch using `{*}` list expansion follows Tcl syntax. Later
definitions can replace earlier procedures.
Diagnostics use file-local positions.
For example, declare a reset in a procedure for the target module.
A module binding alone does not allow a top-level `iReset`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule M
iProc start {} { iReset }
iCall start
```

An uncalled procedure can still fail a source check. The parser can
check literal operands. At level 1 it traces local calls in files containing
only straight-line procedure declarations and bindings. Executing a
top-level call or other Tcl code takes the file outside this analysis.
The runtime checks the active binding at each procedure declaration
and the active call frame on reset, including inside Tcl branches.
Procedures keep their strict checks when invoked through
`--test_setup_icall` or `--test_end_icall`. Under §§7.9.8(d) and (e),
the number of supplied arguments must fall between the required and
total formal counts. This limit also applies to a final formal named
`args` in a versioned strict procedure.

In a level-0 library containing only declarations, explicit bit ranges
and scan lengths can expose an oversized literal before execution.
Executable streams keep width errors at the command or apply boundary
so Tcl can catch them. Empty files and files containing only comments
or separators leave the stream's version checks in effect. Appending a
headerless caller cannot disable those checks. Leading commands before
the first version declaration are an error. Entirely unversioned inputs
retain the existing fragment behavior and ordered runtime checks.

### Strict ICL bindings

Under §6.4.9(o), each selectable or addressable DataRegister needs a
control assignment that selects it alone. The generator checks write
enables and address decodes together. For example, `en` and `en & en2`
cannot select the second register alone. Distinct direct input enables
take a fast path. For other controls the generator also checks whether
any enabled write could change a known reset bit. For example, a register
that resets to 1 and uses `en` for both write data and enable always
holds or loads 1. Its inverse cannot enable another register after reset.
If a second bit resets to 1 and only loads the first, it also stays at 1.
Two bits that reset to 1 and can only copy each other stay at 1 as
well. To check dependencies, the solver allows simultaneous writes and
discards any candidate bit that can change. It repeats this test with
the remaining candidates until all of them stay fixed under every write.

Within one vector, bits loaded from the same source can change together.
For example, if both reset to zero and copy the same input, neither
stays fixed but their XOR stays zero. An inverted copy with the opposite
reset value keeps the XOR at one. The check groups copies only when their
source, polarity relative to reset and common write event establish the
relationship. [Enumerated cases](../../tests/tessent-ijtag-access.md#selection-after-reset)

The additional check allows 4,096 bit visits including retries, with
a two-second budget and a 100 ms limit per solver query. Unknown reset values and unproved
bits stay unconstrained. A successful binding check does not establish
reachability for a sequence of operations. The scheduler still has to
find a route, and a search limit leaves reachability unresolved.

The option checks authored ICL modules together, including libraries
outside the selected hierarchy. The last definition of each qualified
module name wins. For example, a parameter override in one file can make
a register too wide for its enum in another. Splitting those files or
changing the top does not suppress that check. Each file retains its own
namespace defaults. Errors refer to the original input locations.

In strict generation every supplied definition must parse. Use `Of`
for an instance, end a line comment with LF or CRLF and escape only
quotes or backslashes in ICL strings. Keep a numeric width next to its
quote and omit whitespace inside a hierarchical identifier, including
its index. A keyword such as `of` can still be a name. Checks for duplicate
properties, incompatible access types and local name conflicts apply
to the surviving definition, even when the top never uses it.
Without `--strict-ieee`, the generator keeps
its existing spelling extensions and checks each file immediately.

A single vector `ResetPort` or `TRSTPort` can feed an equally
wide `ToResetPort` or `ToTRSTPort` of the same family without a
`Source` in strict mode. For example, `ResetPort r[0:1]` feeds
`ToResetPort out[3:2]` in order, so bit 0 drives bit 3. The connection
inverts each bit if the active polarities differ. Count direct child
outputs as well. A child's `ToTRSTPort` can supply either reset family,
and its `ToResetPort` can supply a reset. Give an explicit source if
there are several candidates or to use a vector in compatibility mode.
Registers with a `ResetValue` also need an unambiguous reset. A local
reset and a direct child reset output count as two candidates. Strict
flat replay resolves register resets again in the restored hierarchy,
including when the flat file came from compatibility mode.

In a versioned strict PDL stream, a level change built from Tcl arguments
must include the version. The new level takes effect at execution, even
when the source checker could not determine it. If Tcl catches a failed
`iProcsForModule`, the last successful module and namespace still apply.

When replaying a generated flat top, keep the same authored library files
and input order. The generator checks the restored top on the assembled
graph and runs shared source checks on the remaining definitions.
When the restored top has a single scope, its declarations also undergo
source checks in isolation. In a hierarchy, flattened child inputs can
appear as output ports, so the original port roles come from the graph.
The graph retains scan port pairs, address and enable sources, enum
widths and control mux inputs. A fixed selector that always bypasses
the required control input fails even when an earlier wildcard row
hides that input. Keep the source files for checks that require the
original spelling or the full set of module definitions.
Editor syntax options are separate. A pass
covers the checks below and carries no general conformance guarantee.

- At a handoff with multiple scan inputs or outputs, associate every
  scan endpoint with a scan interface or a named chain. The generator
  accounts for pins bound to a TAP controller. A single pair can still
  use an implicit interface.
- The target needs a shift input for standalone scan access and a capture
  input for a top scan register with explicit capture data. A bound TAP
  supplies its own controls. Check instance inputs, broadcast selects,
  selector reset bits and distinct client selection before scheduling.
- A primary data input feeding a scan interface select cannot be written
  directly. A scan register controlling a SIB can still be written. Use
  separate write enables for independently selected data registers and
  keep callback register accesses in separate applies.
- Supply an unsized parameter in an index expression. Use a sized default
  to establish opaque scan length. After reset an eight-bit default requires
  an eight-bit scan. A stable scan keeps that length for the next load.
  A non-stable load leaves the following length open.
- A mirrored input can be read through a directly connected primary output
  outside the select path. Strict mode also permits this for split input
  declarations and inside `iMerge`. In compatibility mode, name the output
  in merged reads. With `--model_readback`, queries refer to the captured
  sample. Changing the driven input leaves the earlier sample intact.
  A read alias may combine the mirrored bits with independently readable
  scan or data registers. The generator still rejects such reads when the
  alias requires `AccessTogether` or a register requires a read callback.

## Override a standalone scan interface

Use `iOverrideScanInterface` with explicit interface references and
independent scalar primary data drivers for capture and update.
A standalone client can have one fixed register per lane. Capture and
update overrides also support a single muxed output when every branch
traces through local registers to the same client input. A disabled update
blocks writes even to a register behind the bypass mux. Broadcast still
requires fixed register lanes. An override
takes effect at subsequent transactions and persists until replaced for
that option. Generation retains the commands for replay.

```tcl
iOverrideScanInterface child.client -capture off -update on
iWrite child.value 9
iApply
iOverrideScanInterface child.client -capture on
iRead child.value 9
iApply
```

For broadcast, declare `AllowBroadcastOnScanInterface client;` in both
instances. The first client must be on the active return path. Wire the
corresponding inputs to the same scan source, use an explicit select for
each client and drive the follower select from a dedicated data input.

```tcl
iOverrideScanInterface a.client b.client -broadcast on
iWrite a.value 0b1001
iApply
iOverrideScanInterface a.client b.client -broadcast off
```

Only write the active target and give its full width. A four-bit follower
receives 1001. A two-bit follower retains 10 because the least significant
bit enters first. The follower cannot be longer than the target. Only one
broadcast group can be active at a time. Raw scans, switched serial routes,
TAP overrides and opaque clients remain outside this subset.
[Complete models and sample checks](../../../tests/src/pattern/test_client_scan_controls.py)

## Combinational primary-input writes

A supported write to a computed DataOutPort or alias asks the solver to drive its
underlying primary inputs. This example generates one apply that drives
`data` to `0x96` and `enable` to 1.

```icl
Module Pins {
  DataInPort data[7:0];
  DataInPort enable;
  DataOutPort value[7:0] { Source data; Enable enable; }
}
```

```tcl
iProcsForModule Pins
iWrite value 0x96
iApply
```

### Computed data-port writes

A solver can justify supported forwarding, inversion, DataMux, LogicSignal
and OneHotDataGroup paths. It prefers requested data and controlling fill,
then fewer primary drives, with deterministic tie breaking. Unrelated inputs
stay undriven. A OneHotDataGroup needs one known-enabled contributor for
defined data. Zero, multiple or uncertain enables yield unknown data.
[Port-write comparison](pattern-retargeting-references.md#combinational-port-writes)

For `ScanMux` and `DataMux`, the first matching row wins. For example,
at selector `10`, a row for `1x` takes precedence over a later row for
`10`. Reversing the rows changes the selected source. The flat model
preserves the original order. An exported TAP's instruction table still
requires unique opcodes. See [mux limits](pattern-model-coverage.md#resource-limits-and-failure-behavior).

A bare `DataMux` uses the common width of its sized alternatives. Unsized
constants fill that width. When all alternatives are unsized, the default is
one bit. Declared ranges keep their order. Use an explicit range when loading
the IEEE eight-bit example into Tessent 2026.2.
[Width example and comparison](pattern-retargeting-references.md#ieee-datamux-with-omitted-width)

## DataRegister access

Use `iWrite` and `iRead` for selectable or addressed DataRegisters. The
generator resolves inherited address and enable connections, instance offsets,
shared buses, data slices, enums and routed observations. Its read paths follow
supported forwarding, inversion, DataMux routes and OneHotDataGroup selection.
Multiple incompatible addresses can split in plain `iApply`. They cannot
share the one update required by `iApply -together`.

```sh
fixture=tests/cases/ours/pattern_generation/data_registers
build/icl-pattern-generation --icl "$fixture/addressed.icl" \
  --pdl "$fixture/addressed.pdl" --output out/addressed.pdl --debug
```

### Mixed parallel and serial frames

Writes can justify a DataRegister's data, address and enables through primary
inputs, scan storage or both. The generator applies primary inputs atomically
and settles cascaded data updates after qualified scan events. A scan-driven
write can require an explicit update even if the data is already held.
A pin-only write still drives the requested pins when the values match
the previous apply. Holding a pin during an unrelated scan cannot satisfy
that request. Capture uses the selected route before that frame's update. Two reads
colliding on a capture bit may require separate scans.

```sh
root=tests/cases/ours/pattern_generation
build/icl-pattern-generation --icl "$root/scan_data_registers/vendor.icl" \
  --pdl "$root/scan_data_registers/vendor.pdl" \
  --bsdl AccessProbe "$root/access_link/simple.bsdl" \
  --output out/scan-data.pdl --debug
```

A mixed schedule can alternate primary and serial frames. A request that
forces separate primary and scan writes onto the same update edge is outside
that frame model. On ordinary primary reads, an output's data fan-in can
protect held storage while pin changes establish the read route. With
`--model_readback`, actual read delivery also requires the route to be known.
For a read with a fixed route and no required final changes, the scheduler
first tries the current pin values, even without writable data registers.
If the trial succeeds, only the requested bits enter read history. If it
fails, the ordinary search can still prepare the route.
A write-only operation does not take on the logical observation scope of an
independent read.

Bounded feedback components settle in simultaneous snapshots, beginning with
actual pre-event storage. Self-holds retain data, convergent loops may settle,
and oscillations fail. For a group of N bits with no downstream reset
state, the solver considers at most the smaller of 32 and 3^N rounds.
At fixed inputs, a repeated word over 0, 1 and x can only repeat the
same transitions. Groups with reset sinks retain the 32-round bound.
Feedback can pulse a ScanRegister reset even when its
final level is inactive. Qualified interface-free models retain the resulting
reset on uniquely owned, acyclic scan sinks with no writable-data feedback
from those sinks. Unknown assertions preserve uncertainty. This is a digital
storage model. [Feedback and reset regression](../../../tests/src/pattern/test_data_register_feedback.py)

## Named pattern sets and scan setup/end procedures

Use `--pattern_set NAME` before the PDL files for each set. Files before the
first set can define procedures. Each set issues `iReset` on entry unless
`--no_initial_ireset` carries state and outstanding reservations from the
previous set. Closing the set applies pending accesses. Generated PDL records
boundaries with `iNote` and writes the sets in order.

```sh
build/icl-pattern-generation --icl design.icl --pdl procedures.pdl \
  --pattern_set configure --pdl open.pdl \
  --pattern_set measure --no_initial_ireset --network_end_state initial \
  --pdl readback.pdl --output session.pdl
```

The default `--network_end_state keep` preserves the current routing
configuration. `reset` restores known reset values and `initial` restores
known set-entry values. Both preserve explicitly written or reserved routing
bits. Set cleanup and alias `iApplyEndState` use their respective defaults.

For test setup and end, load the procedure definitions and register their calls.

```sh
build/icl-pattern-generation --icl design.icl --pdl procedures.pdl \
  --test_setup_icall open_gate 1 --test_setup_network_end_state keep \
  --test_end_icall read_target --test_end_network_end_state reset_all \
  --output setup-end.pdl
```

Setup defaults to `reset` and end to `reset_all`. Both accept `keep`.
Registering either call starts the setup/end sequence with one `iReset`
after the PDL files run. Use a separate invocation for named pattern sets.
`reset_all` can also restore explicitly written, unreserved routing bits.
A persistent setup reservation can constrain the end procedure until final
cleanup. For qualified TAP models, STIL records the complete ordered stream
including resets and cleanup. In physical PDL, cleanup applies one TAP at a
time. The lifecycle tests include carryover, reserved controls and reset,
capture and apply ordering. [Pattern-set tests](../../../tests/src/pattern/test_pattern_sets.py)
## Bind a standard AccessLink before flat export

When a standard `AccessLink` selects a child `ScanInterface`, keep the
source ICL and its child instances with the matching BSDL. The link
selects the interface by instance, and the BSDL defines the instruction
opcodes and TAP pins.
Load each entity with `--bsdl ENTITY FILE`. With `--debug`, the
generator writes the bound model to `debug/<top>.icl` beside the PDL.
That flat model contains the bound TAP information for subsequent replay.

For the `MultiTapTop` fixture, run from the repository root.

```sh
fixtures=tests/cases/ours/pattern_generation/multiple_taps
build/icl-pattern-generation --top_module MultiTapTop \
  --icl "$fixtures/single_explicit.icl" --bsdl ProbeA "$fixtures/models.bsdl" \
  --pdl "$fixtures/single_explicit.pdl" --debug --output build/accesslink/result.pdl
build/icl-pattern-generation --icl build/accesslink/debug/MultiTapTop.icl \
  --pdl build/accesslink/result.pdl --output build/accesslink/replay.pdl
cmp build/accesslink/result.pdl build/accesslink/replay.pdl
```

If generation reports a missing BSDL entity, supply the model for the
entity named by `BSDLEntity`. If it reports an unknown instance, load
the source hierarchy containing that instance. For multiple TAPs with
implicit reset wiring, supply the actual reset connections in ICL before
generating patterns. [Tessent comparison](pattern-retargeting-references.md#compare-standard-accesslink-binding-in-tessent)

## Select a TAP instruction and scan data in one apply

For a single bound TAP, queue a complete binary instruction write, an
optional instruction comparison, and one exact-width raw data scan. The
instruction transaction executes first, regardless of the order in which the
ordinary and raw requests were queued.

```tcl
iReset
iWrite tap.INSTRUCTION 3
iRead tap.INSTRUCTION 1
iScan jtag 8 -si 0x96 -so 0
iApply
```

Use either `--physical_pdl` or `--stil FILE` with the model and command file.
The generated PDL contains a separate apply for each physical scan. With
`--physical_pdl --model_readback`, get the instruction history with
`iGetReadData tap.INSTRUCTION` and the raw return with `iGetReadData jtag`.
Use a plain `iApply` for the group. Place other ordinary targets and
additional raw scans in separate applies.
[Test model and Tessent comparison](pattern-retargeting-references.md#ordinary-instruction-preparation-and-raw-data-scan-in-one-apply)

## Raw scans through a one-hot return

Modeled `iScan` can traverse a scalar `OneHotScanGroup` with two or more
distinct `ScanOutPort` contributors with explicit Enables. Each enable must
resolve through wiring to a binary literal or held `ScanRegister` bit. Start
with `iReset`. One contributor must be known enabled and every other
contributor must be known disabled. Use the exact length of the active
route at the start of the apply.

In the example model, a one-bit root scan opens the child. While the route
is open, use its local eight-bit interface to write `0xA6`. The generator
lowers the local scan into a nine-bit root scan and retains the exact
child read history in `--model_readback` mode.

```tcl
iReset
iScan client 1 -si 1 -so 0
iApply
iScan child.local 8 -si 0xa6 -so 0 -stable
iApply
```

Use `-stable` when the requested route must stay selected after update.
A scan that opens or closes the path uses plain `iScan`.
[Fixture and Tessent comparison](pattern-retargeting-references.md#raw-scans-through-a-one-hot-return)

In the three-way fixture, a three-bit route selector holds `001` for
bypass, `010` for child A, and `100` for child B. A root scan through
either child is 11 bits. Each active child also has its own eight-bit
local interface. Its `iGetReadData` value remains available after switching
the root to the other child. A switch between the two children requires a
plain scan because the storage changes even though the root width stays 11.
[Three-way operations and comparison](pattern-retargeting-references.md#three-way-one-hot-return)

With `Port ~a.so`, inversion sits between child A and the three-bit route
selector. During a root scan through A, complement the three load bits for
`mode` and the eight expected return bits from A. The child-local
`iScan a.local` still uses A's local polarity. Its modeled getters return
the local captured value, and the generator translates the physical root scan.
[Inverted return comparison](pattern-retargeting-references.md#inverted-one-hot-return)

One-hot groups can nest directly or through forwarded scan ports. An
inactive subgroup can have all its contributors disabled. The active
route still needs a single known return at each selected group. An
explicit Enable on a forwarded output controls that output's participation
in its parent group. If the output is selected, native also checks the
subgroup behind it before replaying the scan.
[Nested return comparison](pattern-retargeting-references.md#nested-one-hot-returns)

### Shared midpoint and final returns

An enabled output can feed both a midpoint return and the next scan
register. The outer return's Enable selects the one-hot contributor.
Every enabled output on the selected path must also be known active.
Use the mode held **before** the scan to choose the length.

| Held mode | Storage from scan input to output | Length |
| --- | --- | --- |
| `001` | `head`, `mode` | 5 |
| `010` | `head`, `a.value`, `mode` | 8 |
| `100` | `head`, `a.value`, `b.value`, `mode` | 12 |

Run the seven-scan example from the repository root.

```sh
fixture=tests/cases/ours/pattern_generation/gated_sib_raw
build/icl-pattern-generation --icl "$fixture/midpoint.icl" --top_module Top \
  --pdl "$fixture/midpoint.pdl" --debug --output out/midpoint.pdl
build/icl-pattern-generation --icl out/debug/Top.icl --top_module Top \
  --pdl out/midpoint.pdl --output out/replay.pdl
cmp out/midpoint.pdl out/replay.pdl
```

The fourth scan writes `0110` into B and selects the midpoint. The next
scan changes A to `100` while B holds its value. After bypass, the final
12-bit capture is `01 100 0110 100`. Use `--model_readback` and
`iNote [iGetReadData client -bin]` after each apply to inspect the returns.
On either path through A, `iScan a.local 3 -si 5 -so 0 -stable` changes
only A's load. Query `iGetReadData a.local -bin` for its local capture.
The root getter retains the last explicit root scan.
[Tessent comparison](pattern-retargeting-references.md#shared-midpoint-comparison)

## Standalone scan topology

A serial path may use indexed or inverted inputs, mux-selected routes, nested
clients, and equivalent forwarded observations. A declared client uses its own
select, capture, shift, update and test clock. One ungated path can have
multiple equivalent or inverted return ports. The generator selects a stable
return and checks the effective controls for each operation.

Simultaneous standalone clients need known selection, disjoint lanes, and
shared phase and TCK pins. A client may expose a scalar route or several
disjoint named chains. Without an explicit interface, the generator can infer
independent lanes whose outputs each lead back to a distinct input bit.
Indexed vector one-hot returns can participate in these independent lanes.

Fixed ungated inferred lanes may share one input. Loads must agree on one
physical input stream after accounting for inversion. A shorter lane uses the
most significant prefix of the longest load. For example, 13 (`1101`) and 3
(`11`) can share a four-bit and a two-bit lane, and 13 and 1 cannot. Outputs
at multiple boundaries of aligned storage can share a stream and clock the
common storage once. Unrequested loads must preserve their required values.
This inferred shared-input case requires qualified inactive or root-forwarded
resets. Named, switched, gated or TAP shared-input paths have their own
constraints.

### Hidden serial storage events

For a full scan the backend first checks whether complete-shift replay is
equivalent to the interface's clock events. When those events can change
storage outside the shift path, the bounded event scheduler tracks the storage
that actually captures, shifts, updates, holds or resets on those edges.
A register outside the path needs qualified controls and an observable
preservation proof when a later access relies on its held data.
[Hidden-client fixture](../../../tests/cases/ours/pattern_generation/hidden_client/README.md)

A register behind a bypass mux can still shift and update. When a logical
write cannot preserve all assigned bits at the visible length, the
scheduler tries [additional shift counts](architecture.md#extended-scans-for-hidden-registers)
before adding a transaction. Reservations can cover slices or several
registers. All active lanes shift together. A read in the same apply
observes the original capture, even when extra bits leave the chain.

The scheduler checks actual shifts and updates before committing a
candidate. A known capture can supply part of the final value. Without
that evidence, the scan may need to reach the full input depth.
On a standalone client or a single TAP, the scheduler can use a
separate primary-port frame alongside the extended scan. It checks the
actual drive order, held bits and applicable end states. A standalone
parent may use the extra shifts while an opaque child stays inactive
through capture, shift and update. Opening the child at the update leaves
its queued scan available for the next transaction. Explicit raw and
exact physical scan lengths stay unchanged.

For example, use [`slices.icl`](../../../tests/cases/ours/pattern_generation/resources/slices.icl)
with [`simple.bsdl`](../../../tests/cases/ours/pattern_generation/access_link/simple.bsdl)
bound to `AccessProbe`. Open the gate, write `1011` to the target while
closing the gate, then change the gate again while the target is hidden.

```tcl
iPDLLevel 1
iProcsForModule SliceTop
iReset
iWrite core.gate 1
iApply
iTake core.target
iWrite core.target 11
iWrite core.gate 2
iApply -together
iWrite core.gate 0
iApply
iRelease core.target
```

The final scan shifts `110100` in time order. The first four bits
restore `1011` to the target shift stages and the final two load `00`
into the gate. The [reservation](#resource-reservations) keeps the
target's update value at `1011` throughout this scan.

### Dependency-guided scheduling

Write-only applies on networks with at least 32 ScanRegisters can use a
dependency-guided planner. It tries a direct scan first, then opens reachable
SIBs and releases resets in verified batches. Requested partial or X writes
keep their original controlling fill. The planner respects reservations, and
retains the bounded solver as a fallback for incompatible prerequisites.
The maintained fixtures cover 40 nested SIBs and up to 1,024 branches
with competing selectors on one serial path.

#### Greedy selection and repair on one scan path

For a standalone logical write with hidden targets, the planner first
looks for 32 to 4,096 visible one-bit controls whose values and fills
are zero. Resets must be absent or fixed inactive. This method excludes
TAPs, clients, shared inputs, event scheduling, raw preparation and
data-register operations.

Each hidden target must have only blocked scan mux edges leading to it.
At least one control of those edges must change to expose the target.
The planner collects those alternatives in one row per target and
excludes controls held at zero. A control can cover several rows.
Selectors that depend on a one-hot group use the general planner.
Even a narrow contributor can make an upper bit unknown through its
enable, so tracing only the source bit could miss a control.
The planner accepts up to 64 required targets, 64 participating controls
and eight alternatives per row. Dependency collection allows 65,536
bit visits across the rows.

The planner separates groups that share no controls. In each group it
first chooses the control that covers the most remaining rows, breaking
ties in favor of later names. This choice can cost an extra write. For
example, with rows {0,2}, {1,2}, {0,3} and {1,4}, choosing gate2 first
requires three writes. Gates 0 and 1 together cover all four rows.

To repair the selection, the planner branches on a row with the fewest
choices. It reuses the best result for each set of uncovered rows.
Disjoint rows require distinct writes, so their count bounds how much a
branch can improve the current result. The planner minimizes the number
of changes, then the unsigned load XOR fill in register name order.
The search can grow exponentially. It stops at 8,192 expanded states
and checks a 400 ms deadline before expanding a new state. The result
may change at most 32 controls.

Changing one input of an AND can cover a row while leaving the target
hidden. The planner therefore traces the proposed path for all targets
and replays the batches on a private copy. If qualification, search or
replay fails, the general planner starts from the original state.
[Sparse cover measurements and limits](../../tests/tessent-ijtag-access.md#sparse-selector-cover-and-repair)

#### General prerequisite search

For 32 or more candidate control registers, the general planner tries
to prove a sparse set of prerequisite writes. Initially it forbids every
write. When a set of prohibitions causes a contradiction, at least one
register in that set must be driven. The planner removes the whole set
before probing again. The sets are therefore disjoint, so their count
is a lower bound on the number of writes.

If each set contains one register, the planner checks that no route
can omit or change a mandatory write. With competing choices, meeting
the bound requires exactly one write per set and none outside them.
The planner first tries the last register by name in each set, so
earlier registers can keep their fills. If that combination fails,
it retries the same count without the preference. A feasible candidate
must still survive a check for a smaller unsigned load XOR fill in
register name order, with every choice at that count available.
This keeps the existing order even if a different route shifts fewer bits.

Overlapping choices may need more writes. For example, if each pair
among three gates must have at least one open gate, the disjoint sets
give a lower bound of one write. Every solution needs at least two.
Discovery stops after sixteen disjoint sets of up to eight registers.
When the solver rules out the lower bound, the planner tries to expand
each competing set with the drives from a new conflict. It tests each
candidate group against the original assertions with every drive outside
the group unrestricted. A contradiction with at most one group write
proves that the group needs at least two writes. The planner sums only
disjoint groups and uses their per-group limits at the resulting lower
bound.

If that count also fails, the solver can identify two or more group
limits that conflict jointly. The planner tries just those groups,
provided their union fits in eight registers. It removes the tentative
limits and asks whether the union can use at most the sum of the group
minima. The proof keeps every outside drive free. Only a contradiction
replaces the disjoint groups with their union and raises the lower bound
by one. A shared selector can contribute only once.

The planner checks a strengthened total with the same tight-count
and unsigned tie proofs. When successive proposals still admit a better
tie, the last proposal uses the bounded prefix search described below.
For higher counts it removes the per-group
limits and tries successive counts through sixteen writes.
Each count includes every candidate register, since an optimal route
can use a register outside the discovered groups.

At the first feasible larger count, the planner tries to keep each
load XOR fill bit zero, starting with the most significant bit of the
first register by name. It checks only bits that are one in the current
solution. If 32 bit probes do not suffice, it drops the prefix
choices and tries a greedy candidate at that same minimum count.

The greedy search initially forbids every write. On each conflict it
recomputes a set of permitted writes, choosing the register that covers
the most uncovered conflicts and preferring the later register name on
a tie. It learns up to sixteen possibly overlapping conflicts of at most
eight registers each. The solver must find a feasible load for the
permitted registers. Both searches remove all temporary preferences
before asking whether any better unsigned tie exists at the minimum
count. Only a proof that none exists can authorize replay.

The planner prepares the proof assertions once for the current network
state and keeps them across the drive-assumption queries. Preparation
counts toward the 400 ms deadline for starting proof queries. Each
attempted lower bound allows four checks, with a 100 ms limit per query.
An inconclusive proof or an exhausted search leaves the original
optimizer in charge. [Reserved merge and tie tests](../../../tests/src/pattern/test_dependency_scheduling.py)

During concrete replay, a full standalone shift of at least 32 bits
on one lane can use the serial stream to reconstruct the final shift
storage in one traversal. The planner traces the post-capture path,
accounts for inversions and drives the last input bit. This requires
stable route selectors and inactive resets. Reservations must refer
only to held ScanRegister values. Sampled reads, client controls,
event scheduling and one-hot returns retain per-clock replay. Capture,
update and the final state comparison still run on every frame.
The next frame starts from the resulting state, including any releases.

A closed scan edge contributes no observation, input length or source
constraint. Folding constant gates keeps a known bypass from duplicating
the downstream observation expression at every branch. The planner
still replays each scan against the modeled state.
Normal scheduling minimizes the horizon within its modeled alternatives.
[Dependency fixtures](../../../tests/cases/ours/pattern_generation/dependency_scheduling/README.md)

For a sparse write, copy [wide.icl](../../../tests/cases/ours/pattern_generation/dependency_scheduling/wide.icl)
and add `Alias pair[15:0] = target0, target1 { AccessTogether; }` inside
`WideDependencies`. Run the following PDL with `--debug`.

```tcl
iReset
iWrite pair[15:8] 0xa5
iApply
```

The first 64-bit scan opens only `gate0` and `gate1`. The next 80-bit
scan writes `0xa5` to `target0` and reloads `target1` with its reset fill
of zero in the same update. Look for `iApply -together` in the generated
PDL. Each additional closed branch adds one gate bit to each scan.
[Scale measurements and Tessent comparison](pattern-retargeting-references.md#sparse-writes-to-a-wide-scan-network)

## Raw interface and chain readback

Use `iScan INTERFACE LENGTH [-si DATA] [-so EXPECTED] [-stable]`. Include
`-chain NAME` for a named lane. Use `iScan -ir` for an eligible bound TAP
instruction path. The effective length must match the route at its capture.
Missing input defaults to zero, missing expected output to X. Short operands
pad to the requested width. An explicitly sized payload wider than the scan
fails without truncation. The latest validated request per interface/chain
wins at apply. `iReset` cancels pending requests.

Start a modeled raw program with `iReset`. A fixed standalone root or an
accessible child scan can be lowered through modeled wrappers, aliases,
inversions and qualified switched routes. If a child is bypassed, ordinary
writes may establish the route before its raw request. The generator can
prepare certain child paths automatically through held modeled selectors.
A raw child request refers to its local bit order and width. The output may
shift a longer root path, with modeled fill around the child interval.
[Modeled preparation fixture](../../../tests/cases/ours/pattern_generation/automatic_child_raw/README.md)

Qualified modeled root and child routes accept a plain apply with ordinary
preparation and an exact raw request. Prep loads precede the raw scan, and
logical raw history belongs to that explicit request. Raw groups that require
a common update with unrelated ordinary writes, or an unsupported route or
ownership combination, fail. Separate applies make the intended ordering
explicit. [Queue comparison](pattern-retargeting-references.md#ordinary-preparation-and-modeled-raw-queues)

With `--model_readback`, query `iGetReadData client` and
`iGetMiscompares client` after applying a raw scan. Add `-chain NAME` for a
named lane. An explicit applied request establishes its history width.
Register, child, root and named-chain histories are distinct. IR and DR on the
same interface share its latest raw history. Implicit fills for other lanes
and root lowering needed to reach a child preserve the other logical histories.
A new getter after replaying expanded PDL checks that history scope.

A known `iGetStatus` count includes cared miscompares from each scan applied
since the last clear. `iGetStatus -clear` clears that count and preserves
the latest raw return and miscompare mask for subsequent getters.

### TCK idle cycles in modeled raw programs

Apply pending requests before a counted TCK wait. A qualified standalone
client can replay idle edges through the same modeled clock and controls.
A bound TAP needs initial reset and Run-Test/Idle. A subsequent raw scan
observes the resulting actual state. Previous raw history stays available
until the next applied request to that logical target.
[Fixed opaque children require reset and a bound TCK.](#wait-between-scans-of-fixed-opaque-children)
[Raw TCK fixture](../../../tests/cases/ours/pattern_generation/raw_scan_tck_idle/README.md)

## Modeled parallel raw scans

One qualified root client may execute fixed disjoint ScanRegister chains on
shared controls. Each group captures together, shifts for the longest lane and
updates together. Short lanes use their own modeled fill. A lane can be named
`default` explicitly. An omitted lane shifts its retained controlling fill
under the same width and route checks. Its previous logical raw history
remains available. Distinct interfaces and arbitrary shared storage need
separate supported routes.

A fixed route can include a ScanMux with a literal selector. If every
selector value reaches the same source with the same inversion, that
route also qualifies. The same check applies to shared input and shared
storage paths without an explicit interface. Parallel raw chains still
require distinct storage. The generator validates the full table before
using an identical return with an unknown selector.

Save the following as `model.icl`.

~~~icl
Module Chains {
 ScanInPort si[3:2];
 ScanRegister a[3:0] {ScanInSource si[3]; CaptureSource a; ResetValue 0;}
 ScanRegister b[1:0] {ScanInSource si[2]; CaptureSource b; ResetValue 0;}
 ScanOutPort so[5:4] {Source a[0], b[0];}
 SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanInterface client {
  Port sel; Port ce; Port se; Port ue; Port ck;
  Chain first {Port si[3]; Port so[5];}
  Chain second {Port si[2]; Port so[4];}
 }
}
~~~

Save this as `source.pdl`.

~~~tcl
iPDLLevel 1
iReset
iScan client -chain first 4 -si 9 -so 15
iScan client -chain second 2 -si 2 -so 3
iApply -together
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetStatus -clear]
iScan client -chain first 4 -si 6 -so 0
iScan client -chain second 2 -si 1 -so 0
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetStatus]
~~~

Generate the pattern with modeled readback.

~~~sh
build/icl-pattern-generation --icl model.icl --pdl source.pdl \
  --top_module Chains --model_readback --debug --output result.pdl
~~~

The six numeric notes are 0, 0, 6, 9, 2, 3. The first capture returns the reset
values, and the cared expectations 15 and 3 give six mismatching bits. The
second capture returns the preceding loads 9 and 2, then its update loads
6 and 1. The last count of 3 covers only the cared mismatches after the clear.

## Opaque root scans

An unsourced scalar or qualified disjoint named root return can represent
a black-box shift path. Declare a numeric, explicitly sized
`DefaultLoadValue` for the interface or chain. The maximum aggregate scan
payload is 1,048,576 bits. Stable fills and defaults drive the input. Modeled
output remains X. An expected comparison chooses care bits.

### Wait between opaque root scans

For programs containing opaque root `iScan` commands, bind a scalar
`TCKPort` on the common client interface. Finish pending scans with
`iApply` before `iRunLoop N` or `iRunLoop N -tck`. For the
[opaque root fixture](../../../tests/cases/ours/pattern_generation/opaque_root_scan/README.md),
run this logical PDL with `--model_readback`.

```tcl
iPDLLevel 1
iProcsForModule Opaque
iScan client 8 -si 150 -so 0bx -stable
iApply
iRunLoop 3
iNote [iGetReadData client -bin]
iNote [iGetStatus]
```

The generated wait is `iRunLoop 3 -tck`. The notes report `0bxxxxxxxx`
and `0` because the scan ignored every comparison bit. Waiting adds no
capture and preserves any earlier miscompare mask and status.

On named chains the wait applies to the shared clock once. It preserves
each chain's stable payload and length, including a length different
from its default. Supply all chains explicitly if they have no known
fill. A wait does not establish reset defaults or recover an unknown
length after a non-stable scan. These rules also apply in serial `iMerge`
calls. An [explicit client period](#elapsed-waits-on-a-standalone-scan-client)
can convert elapsed time to counted TCK cycles. System-clock waits and
physical output remain unsupported for opaque root scans.
[Tessent comparison](pattern-retargeting-references.md#counted-waits-on-opaque-roots)

## One fixed-width opaque child on a scalar scan route

Fixed-width opaque leaves can sit between ordinary ScanRegisters on a complete
static scalar root route. Each scalar ScanInterface must declare a numeric, explicitly
sized DefaultLoadValue, and each request must use that declared width. Pure
scalar wrappers are supported. The root controls must describe a supported
native capture/shift/update route, and child selection must follow the root
SelectPort.

Save this as `opaque-child.icl`.

~~~icl
Module ChildLeaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanOutPort so;
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; DefaultLoadValue 8'b0; }
}
Module Top {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister head[2:0] { ScanInSource si; CaptureSource head; ResetValue 3'b0; }
 Instance child Of ChildLeaf {
  InputPort si = head[0]; InputPort sel = sel; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 ScanRegister tail[4:0] { ScanInSource child.so; CaptureSource tail; ResetValue 5'b0; }
 ScanOutPort so { Source tail[0]; }
 ScanInterface client {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
  DefaultLoadValue 16'b0;
 }
}
~~~

Save this as `opaque-child.pdl`.

~~~tcl
iPDLLevel 1
iProcsForModule Top
iReset
iWrite head 5; iWrite tail 19; iApply
iScan child.local 8 -si 0xa5 -so 0x3c -stable; iApply
iNote [iGetReadData child.local -bin]
iRead head 5; iRead tail 19; iApply
iNote [iGetReadData head -dec]; iNote [iGetReadData tail -dec]
~~~

Run the source, exported flat model and generated PDL.

~~~sh
build/icl-pattern-generation --icl opaque-child.icl --pdl opaque-child.pdl \
  --top_module Top --output example/source.pdl --debug --model_readback
build/icl-pattern-generation --icl example/debug/Top.icl --pdl opaque-child.pdl \
  --top_module Top --output example/flat.pdl --model_readback
build/icl-pattern-generation --icl opaque-child.icl --pdl example/source.pdl \
  --top_module Top --output example/generated.pdl --model_readback
~~~

All three outputs contain result notes `0bxxxxxxxx`, `5` and `19`. The
opaque return stays unknown, while surrounding registers keep their modeled
captured values. A nonempty ordinary parent access shifts through the opaque
interval.

Multiple fixed leaves can share an eligible scalar root path, with their
stable or reset-default payloads used when implicitly traversed. The hardware
scan width includes every active interval. A local scan requires its declared
width and does not replace the previous requested root history. A non-stable
scan can invalidate a fill needed by a future traversal. Another explicit
stable scan or reset can establish the missing fill.

### Fixed opaque leaves on bypass routes

Scalar bypass routes using a binary `ScanMux` or a direct or nested
`OneHotScanGroup` can include fixed-width opaque leaves. Begin
with `iReset`. Open the modeled bypass explicitly using a parent scan, or
request the child and let the generator open it when the selector can be
justified on an allowed modeled path. The selector must be writable through
an accessible route. In the supported active-leaf case, preparation may
cross opaque intervals with a known stable/default payload. A new raw request
cannot supply a fill for an earlier preparation scan. Model and hardware
replay track the input fill separately from the unknown opaque output.
General opaque controller state, dynamic widths, independently clocked
leaves and TAP-backed opaque storage are outside these routes.
[Preparation regression](../../../tests/src/pattern/test_opaque_child_preparation.py) ·
[Active-leaf regression](../../../tests/src/pattern/test_opaque_crossing_preparation.py)

### Select an opaque leaf through a one-hot return

Start with [one_hot.icl](../../../tests/cases/ours/pattern_generation/gated_sib_raw/one_hot.icl).
In `RawSibLeaf`, remove the `ScanRegister value` declaration, replace
the output with `ScanOutPort so { Enable sel; }` and add `DefaultLoadValue 8'b0;` to
`ScanInterface local`. The load declares the eight-bit interval and its
default fill. Leave the parent and bypass unchanged. Run this PDL with
`--model_readback` on the resulting ICL.

```tcl
iPDLLevel 1
iProcsForModule Top
iReset
iScan child.local 8 -si 0xa6 -so 0bx -stable
iApply
iRead open 1
iApply
iNote [iGetReadData open -bin]
iNote [iGetReadData child.local -bin]
```

The generator first writes `open` to 1, then shifts `0b101001101` through
the nine-bit root path. The notes report `0b1` and `0bxxxxxxxx`. The stable
payload supplies the next scan's fill. Comparing a cared unknown bit makes
the modeled status unknown.

For explicit root scans, count the path selected **before** each apply.
A three-bit selector with bypass, four-bit and seven-bit leaves takes
3, 7 and 10 bits as it switches between them, including in serial
`iMerge` calls. Each active group must have one known enabled return.
[Comparison and replay](pattern-retargeting-references.md#opaque-one-hot-comparison)

### Wait between scans of fixed opaque children

On the scalar routes above, use `iRunLoop N` or `iRunLoop N -tck` after
`iReset`. Apply pending scans and writes first. The root needs a bound
TCK, inactive resets and a known route. For example, insert these lines
after the first `iApply` in the one-hot example.

```tcl
iRunLoop 3
iRunLoop 5 -tck
```

The generated PDL keeps both waits, for eight idle cycles in total.
The selector stays open. The same stable fill remains available, and
the two notes still report `0b1` and `0bxxxxxxxx`. A wait creates no
read, clears no status and cannot restore a lost fill. These rules also
apply between serial `iMerge` calls. Use logical PDL only. For elapsed
time, supply an [explicit client period](#elapsed-waits-on-a-standalone-scan-client).
System-clock waits and physical output are outside this case. Standalone
[opaque roots](#wait-between-opaque-root-scans) have separate fill rules.
[Tessent control and native tests](pattern-retargeting-references.md#idle-tck-on-an-opaque-child-route)

### Forward an opaque child selector through a modeled output

Put the held selector in a modeled instance with a one-bit `DataOutPort`
whose `Source` is the selector register. In the parent, use the instance
output as the child's `SelectPort` input and the bypass `ScanMux` selector.
Keep the selector on the accessible modeled scan route so the opening apply
can update it while the opaque child is bypassed.

Run `iReset` and request the fixed-width child scan, for example
`iScan child.local 8 -si 0xa6 -stable` followed by `iApply`. The generator
opens the route through the modeled selector before shifting the payload.
With `--model_readback`, the child's actual bits remain unknown. A separate
`iRead` of the modeled selector can observe its new value.
[Fixture and comparison](pattern-retargeting-references.md#opaque-child-with-a-modeled-selector-output)

## Physical reset-pattern replay

Use `--physical_pdl` when a vendor export specifies bits shifted into an
existing TAP route. With ordinary PDL those same values are final logical
goals. For example, a scan can load a value that a reset asserted on the
update edge immediately clears. Physical replay checks the outgoing bits
before updating and retains the final storage and controlling fill after
reset, while preserving the emitted load word.

```sh
build/icl-pattern-generation --physical_pdl --icl model.icl \
  --bsdl AccessProbe model.bsdl --pdl exported.pdl --output physical.pdl --debug
build/icl-pattern-generation --physical_pdl --icl debug/Top.icl \
  --pdl physical.pdl --output replay.pdl
```

Replace `Top` with the selected module. Use scan-only storage, an initial TAP
reset, a known route and qualified controls. Each nonempty register apply uses
one TAP capture/shift/update with binary loads. Omitted bits must have known
fill. Comparisons can mask with X. Literal comparison failures reject replay.
For qualified physical `--model_readback`, the getter returns actual bits
and status records comparison failures. Cared STIL comparisons must pass.

For [several BSDL-bound TAPs](../../tests/tessent-ijtag-access.md#bound-tap-replay),
give one `--bsdl ENTITY FILE` per entity, even when they share a file.
Use a separate physical apply for each instruction or data scan. All
registers in one apply must belong to the same TAP. On a common TCK,
the generator holds the idle peer's TMS low. If both TCK and TMS are
shared, it cannot isolate that scan. A separate TCK can remain low.
Ordinary logical scheduling may include peer loads and comparisons.

On a qualified board, each exact raw apply names one target and one full-width
IR or DR route. Bound DR paths can include ordered instrument registers and
built-in BYPASS or IDCODE. Separate ordinary accesses from exact scans unless
using the single-TAP instruction preparation shown above. Logical raw replay
on a qualified scalar TAP can shift literal X in IR, modeled DR and supported
built-in paths. That path needs held instruction selection, canonical clock
and phase forwarding, inactive immutable resets and compatible reservations.
Physical PDL and STIL use binary scan input. Physical mode replays the current
route and rejects
unsupported features such as mixed data access, `iState`, `iMerge`, alias
end-state defaults, `--local_reset_commands` and `--only_release_local_reset`.
Its qualified waits are described under
[clocks and waits](#clocks-and-waits).

## Tessent-generated TAP controllers

For a design exported with Tessent Shell 2026.2 `write_icl -hierarchical`,
supply the chip ICL, its original BSDL entity, and any enclosing board ICL.
The generator binds the exported instruction register, opcode muxes, and
typed TAP FSM to the TDI, TDO, TCK, TMS and optional TRST pins.

TMS and TRST can traverse a scalar `DataMux` that always selects the
corresponding board signal. The mux may drive the TAP input directly or
drive a bridge's `ToTMSPort` or `ToTRSTPort`. Use a one-bit constant
selector, for example a constant `LogicSignal` or a bridge data input
wired to a literal. A writable input's default value cannot guarantee
the route throughout reset and normal operation.

A scalar bridge can also forward TMS or TRST directly from its corresponding
input. A single unambiguous TMS input can supply an implicit `ToTMSPort`
source. The board connection must preserve polarity and reach a matching
pin. A standalone scan client can coexist with unused scalar TMS or TRST
inputs at the top level, including direct forwarding to unused outputs.
The generator checks for other consumers before ignoring those pins.
See the [Tessent comparisons](../../tests/tessent-oracle.md#nine-design-dependent-rules).

The fixture below uses separate scan inputs and returns for each chip.
From the repository root, replay the two-chip Tessent procedure with these
commands.

```sh
fixture=tests/cases/ours/pattern_generation/tessent_hierarchical_tap
work=$(mktemp -d)
printf 'iPDLLevel 1\niProcsForModule Board\niCall test\n' > "$work/board-call.pdl"
build/icl-pattern-generation --top_module Board \
  --icl "$fixture/singleA/complete.icl" "$fixture/singleB/complete.icl" \
        "$fixture/board_distinct/board.icl" \
  --bsdl ProbeA "$fixture/ProbeA.bsdl" --bsdl ProbeB "$fixture/ProbeB.bsdl" \
  --pdl "$fixture/board_shared/result.pdl" "$work/board-call.pdl" \
  --debug --output "$work/board.pdl"
```

Tessent emitted the same sequential PDL for the shared-clock and separate-clock
boards. It loads opcode `0100`, compares IR capture to `0001`, and writes
`0101` to each instrument. The flat ICL in `$work/debug/Board.icl` retains the
BSDL and revalidates the TAP and host wiring on reload. It can replay
`$work/board.pdl` without the original BSDL files.

The `board_midpoint` fixture connects the tester's DINA to A.TDI and
A.TDO to both DOUTA and B.TDI. B.TDO drives DOUTB. Its two named
interfaces give different scan lengths.

| Interface | Return | IR bits | DR bits with A in BYPASS and B in IDCODE |
|---|---|---:|---:|
| `IFA` | DOUTA | 4 | 1 |
| `IFB` | DOUTB | 8 | 33 |

For example, after `iReset`, the first scan below loads A's BYPASS opcode
and B's IDCODE opcode. The second compares B's 32-bit IDCODE and A's
one-bit BYPASS capture. B supplies the first bit at DOUTB.

```tcl
iScan -ir IFB 8 -si 0xf2 -so 0x11
iApply
iScan IFB 33 -si 0 -so 0x10000003
iApply
```

For an ordinary instrument write on B, the generator can select SAMPLE on
A and include A's boundary register in the same data scan. To replay the
four frames exported by Tessent, use `board_midpoint/board.icl` and
`board_midpoint/result.pdl` in the command above. The `board_cascade`
fixture extends this connection to three chips. A scan at IFC passes through
A, B and C. A scan at IFB passes through A and B while C stays in idle.
With BYPASS, IDCODE and BYPASS loaded respectively, IFC captures 34 bits.
Each chip forwards a scalar TDO to the next chip's TDI. The board exposes
each return and controls each chip's TMS and reset pins independently.
The `board_serial` fixture shares TCK, TMS and TRST and exposes only the
last chip’s TDO. Unaddressed chips in that chain use BYPASS when their
reservations allow it. Forked returns can use separate scan loads for one
ordinary `iApply`. Writes on different branches cannot share one scan load
with `iApply -together`.
A scan register outside the serial returns must have an independent clock
or controls that keep capture, shift and update inactive during the scan. The diagnostic names
any register whose isolation cannot be established. Register PDL and raw
interface scans use one IR or DR phase per frame.

On Tessent-exported chips with independent data paths, writes to instruments
on separate named TAP interfaces require ordinary `iApply`. A request to
commit both writes with `iApply -together` reports that the writes require
different scan loads.

### Operating a TAP from ICL alone

The generator assumes an IEEE 1149.1 TAP controller. Its built-in state
machine supplies the transitions for TMS and TCK, so you do not need to
describe next-state equations in ICL. The design still determines which
pins drive the TAP, how the instruction register resets and which data
path each instruction selects. A generic AccessLink alone supplies too
little information to execute scans.

Load the controller module together with its child's ICL declaration.
For example, a TAP without an external reset pin can use this declaration.

```icl
Module StateMachine {
  TCKPort ck;
  TMSPort ms;
  ToIRSelectPort mode;
  ToResetPort reset;
}
```

The parent connects `ck` and `ms` to its client pins and uses the child's
`mode` output to select between the instruction and data paths. Each TAP
instance keeps its own state. The generator recognizes Tessent's
DFT-inserted `mentor::ijtag_node` /
`tap_controller` family and controllers with the same wiring and no vendor
attributes. It uses its [native TAP model](pattern-retargeting-references.md#native-tap-controller-timing)
to execute the scans. A [standard AccessLink](pattern-retargeting-references.md#accesslink-and-external-bsdl-dependency)
that references a BSDL entity still needs its matching device description.
Boundary Scan Description Language (BSDL) is part of IEEE 1149.1.
IEEE 1687-2014 §6.4.17 specifies how ICL links to that description.

For an untagged controller, check the following connections.

1. Provide one scalar client TAP interface with scan input and output,
   TCK, TMS and optional TRST. Connect those controls directly to a child
   state machine with `ToIRSelectPort` and `ToResetPort`.
2. Drive the serial output from a `ScanMux` selected by the child's
   `ToIRSelectPort`. Select the instruction register's serial bit on one
   and the data mux on zero. Use the entire instruction register to select
   the data mux.
3. Use an instruction register at least two bits wide with a binary capture
   value ending in `01` and a `RefEnum` with an all-ones `BYPASS` opcode.
   Set `ResetValue` to the [IDCODE opcode](#reading-idcode-after-reset)
   if declared, otherwise to BYPASS. Route BYPASS explicitly to a
   one-bit register that captures zero. Both registers
   shift from the client scan input. A wildcard alone cannot identify BYPASS.
4. Expose reset, capture, shift and update outputs. For each host path,
   match the host select decoder to the instruction codes that route its
   return. Any declared instruction or BYPASS register must match the wiring.

Run this example from the repository root with the built generator.
It removes the Tessent attributes from a temporary copy of the controller.

```sh
corpus=tests/cases/pass/tessent/eda
top=chip_top_rtl1_tessent_tap_main
work=$(mktemp -d)
sed '/^[[:space:]]*Attribute tessent_/d' \
  "$corpus/${top}_fb33604de4d0ce75.icl" > "$work/controller.icl"
cat > "$work/source.pdl" <<'PDL'
iPDLLevel 1
iReset
iScan -ir tap_client 4 -si 15 -so 1
iApply
iScan tap_client 1 -si 1 -so 0
iApply
iNote [iGetReadData tap_client -bin]
PDL
build/icl-pattern-generation --top_module "$top" \
  --icl "$work/controller.icl" "$corpus/${top}_fsm_bf20eb113a8d5606.icl" \
  --pdl "$work/source.pdl" --physical_pdl --model_readback \
  --output "$work/result.pdl"
cat "$work/result.pdl"
```

After reset, the first scan checks IR capture against `0001` and loads
the all-ones BYPASS opcode. The second checks that the one-bit BYPASS
register captured zero before shifting in one. Look for `iNote 0b0` in the
output. This value comes from the model. Reading a physical device requires
a hardware adapter.

The same operations work at the `tap` interface of the complete Tessent
`chip_top` design. For these internal scans, the generator checks that
external scan receivers stay inactive and that writable data registers have
independent clocks. A receiver with a forced or ambiguous select, or a
functional clock wired to TAP stimulus, can prevent the transaction.

The structural check runs when both `tessent_instrument_type` and
`tessent_instrument_subtype` are absent. A file with either attribute
uses the existing vendor checks. A client interface alone, or an IR
selector switching two ordinary registers, does not establish a controller.
See the [remaining TAP work](remaining-work.md#scan-topology-and-controller-events).

### Reading IDCODE after reset

Declare `IDCODE` in the instruction register's `RefEnum` and set the
register's `ResetValue` to that opcode. The matching data mux arm must
select the serial output bit of a local 32-bit `ScanRegister` driven by
the TAP scan input. Supply its binary `CaptureSource` with bit 0 set to
one. If present, `tessent_device_id_reg` requires an explicit `IDCODE`
opcode and must name that register.

For a single inserted TAP with external data registers, use
`--physical_pdl` to scan the ID directly. The generator checks that
the scan leaves external storage unchanged. It rejects a data clock
driven by TCK or an active or unknown external scan event.

The [example controller](../../../tests/cases/ours/pattern_generation/icl_idcode/model.icl)
uses a three-bit instruction register. Reset loads `010`, so the first
data scan reads the ID without an intervening instruction scan. Run this
from the repository root.

```sh
fixture=tests/cases/ours/pattern_generation/icl_idcode
work=$(mktemp -d)
build/icl-pattern-generation --strict-ieee --top_module Plain \
  --icl "$fixture/model.icl" --pdl "$fixture/source.pdl" \
  --physical_pdl --model_readback --debug --output "$work/result.pdl"
grep '^iNote 0b' "$work/result.pdl"
```

The [PDL sequence](../../../tests/cases/ours/pattern_generation/icl_idcode/source.pdl)
reads the modeled word `0x10000003` three times, once after initial reset,
once after switching from BYPASS back to IDCODE and once after
`iReset -sync` from BYPASS. Each line should show
`iNote 0b00010000000000000000000000000011`. The opcode and word belong
to this example. Use the values defined by your device.

### Legacy device binding and tester rates

For a board made from multiple standard AccessLinks, Tessent Shell 2026.2
can expand the original devices individually. In `patterns -ijtag` setup,
read a device ICL with its matching `read_icl -bsdl_file` input, select that
device with `set_current_design`, and export it with
`write_icl -hierarchical`. Repeat per device and assemble the exported
modules under a board top. Preserve the original TCK, TMS, TDI, TDO and
reset connections. The legacy example needs an explicit child ResetPort
connection on each device.

Tessent 2026.2 also supports this sequence in one `patterns -ijtag` setup
session. Put each device and its AccessLink in a separate ICL file and load
any shared leaf definitions once. Select each device immediately after
reading its matching BSDL. The board ICL connects the elaborated TAP pins
and reset ports. Omit bindings for unused BSDL pins that the resulting ICL
does not declare.

```tcl
set_context patterns -ijtag
read_icl explicitA.icl -bsdl_file ProbeA.bsdl
set_current_design OriginalA
read_icl explicitB.icl -force -bsdl_file ProbeB.bsdl
set_current_design OriginalB
read_icl board-no-functional-pin.icl -force
set_current_design MultiTapTop
```

The board then proceeds to analysis. It generated the same PDL and STIL
vectors as the separate `write_icl -hierarchical` flow.

To run different tester rates in sequence, set the rate on each Tessent
pattern set. In `patterns -ijtag` analysis on the expanded distinct-clock
board, the following generates one STIL file with two waveform tables.

```tcl
open_pattern_set first -tester_period 100ns -tck_ratio 1
iWrite cA.a.value 5
iApply
close_pattern_set
open_pattern_set second -no_initial_ireset -tester_period 200ns -tck_ratio 1
iWrite cB.a.value 10
iApply
iRead cA.a.value
iRead cB.a.value
iApply
close_pattern_set
write_patterns combined.stil -stil -pattern_sets {first second}
```

Both TCK pins follow the current pattern set's period. The second set carries
the TAP state from the first. Downgrading `W39` allowed a 100 ns/50 ns STIL
export, but its faster TAP failed instruction and data comparisons during
pin replay. Use the independently scheduled STIL example below for concurrent
rates. [Tessent comparison procedures](pattern-retargeting-references.md#compare-standard-accesslink-binding-in-tessent)

### Timed RTL reference for independent TAPs

Use the optional Icarus Verilog check with the Tessent 2026.2
`chip_top_rtl1_tessent_tap_main.v` instrument source, including its FSM.

```sh
make pattern-timed-tap-check TESSENT_TAP_RTL=/path/to/chip_top_rtl1_tessent_tap_main.v
```

The check obtains both TAPs' physical IR and DR frames in one generator run,
using separate `iApply` calls for the named interfaces.
It drives two copies of the controller at 100 ns and 200 ns with a 25 ns
start offset, then resets the first controller while the second TCK is high.
The simulator and native pin replay compare TAP state, instructions, controls
and enabled TDO after each input event. TDO comparisons sample before the
shift edge. The native test runs both hierarchical and flat ICL, and a
deliberately wrong comparison must fail in both RTL and native replay.
The simulation uses zero-delay stubs for the clock and control buffers.

### STIL vectors for independent TCK rates

The [two-rate STIL example](../../../tests/src/pattern/timed_tap_two_rate.stil)
replays the timed RTL check using a common 25 ns tester-vector period and
separate CKA and CKB levels. CKA rises every 100 ns and CKB every 200 ns.
The TDO compares are strobed 1 ns before their respective shift edges.

The independent Semi-ATE STIL compiler decoded 216 vectors. RTL replay
preserved all 164 digital pin transitions, passed all 19 TDO compares,
and matched 162 native pin snapshots at shared timestamps. Changing a
clock edge or a TDO expectation fails the verification. The compiler
version, command and traces are in `build/tessent-timed-tap-stil-20261203/`.
The example uses 2 ns TRST pulses and zero-delay buffer models. A physical
run requires the tester pin map and the DUT's pulse, setup and hold limits.

The same common-period approach also works with the Tessent 2026.2 legacy
board pattern that writes and reads both instruments. Start from a working
equal-rate export on the independent-TCK board. Keep TAP A's pin times and
change each TAP B time `t` to `2t + 25 ns`, including reset, mode, data and
TDO strobes. Encode both streams as pin events in 25 ns STIL vectors. This
preserves the number of TCK edges and scales each compare's timing together
with its own TAP's shift edge. Use this transformation for the tested board
with independent TAP pins and instrument storage.

The decoded retimed pattern had 449 vectors and preserved all 270 pin drive
transitions and 16 TDO compares. Pin replay on hierarchical and flat ICL
passed every compare and left the held instrument values at 5 and 10. The
replay uses an explicit held-value capture source for each test register.
The baseline, retimed STIL and reproduction command are in
`build/tessent-instrument-two-rate-20261204/`.

### Independent IR and DR phases across TAPs

On equivalent TCK wiring, common-phase scans can shift independent lanes
with different widths, including a peer's current instrument, IDCODE or
BYPASS path. A shared TMS keeps the TAPs in the same phase. Use explicit
reset connections for multiple TAPs and initialize them before use.

A simultaneous group may update one TAP's instruction register and an instrument
ScanRegister in another TAP's data path. The controllers need distinct TMS pins and the
existing equivalent-clock, disjoint-lane and explicit-reset conditions.
AccessTogether aliases can also group the mixed accesses. A same-TAP IR/DR
group or a mixed group behind shared TMS remains impossible and is rejected.

Use the two-TAP fixture's `tapA`, `tapB` and instrument `b` in this program.

```tcl
iPDLLevel 0
iProcsForModule MultiTapTop
iReset
iWrite tapB.INSTRUCTION 3
iApply
iWrite tapA.INSTRUCTION 3
iWrite b.value 13
iApply -together
iRead b.value 13
iApply
```

The IR and DR paths align their capture/shift/update boundaries and update on
one falling TCK edge. The extra DR idle cycle does not authorize changing held
storage. Generated PDL retains a simultaneous group even when the original
AccessTogether group only requested reads. IR reads observe the BSDL capture
pattern, which can differ from the held instruction.

A known instrument capture needs an appropriate CaptureSource. This mixed
group is supported by logical scheduling on disjoint equivalent-clock lanes.
Arbitrary phases and overlapping serial paths require their own qualified
routes. The Tessent 2026.2 comparison using this two-TAP model stops at
`set_current_design`, before running PDL.

### Same-edge TAP updates in a pin pattern

Tessent 2026.2 rejects raw scans on two named interfaces in one `iApply`.
For independent scan paths with shared TCK and separate TMS, a pin emitter
can align a pair of already retargeted packets. From Run-Test/Idle, build
each TAP's IR or DR sequence with its own TMS, TDI and cared TDO. Give the
shorter sequence enough leading idle cycles to align both Update states and
their falling TCK edge. Check that those idle cycles preserve the instrument
state and that both scan paths remain selected throughout their shifts.
The tester vectors can use one STIL waveform table with separate TMS, TDI
and TDO characters per TAP. [IEEE 1450](https://standards.ieee.org/ieee/1450/10488/)

On the Tessent-inserted two-TAP board, this produced 49 vectors with 37
cared compares. The RTL and the source and flat ICL replays agreed on 98
snapshots. Both TDRs committed on the falling edge at 1975 ns. A mixed
DR/IR pair committed at 3875 ns. Advancing the DR lane by one cycle preserved
every TDO comparison and moved its update to 3775 ns. Check update timing
as well as TDO when verifying an `iApply -together` pattern. The pin-level
prototype and reproduction script are in `build/tap-same-edge-study-20261204/`.


## Merge scheduling

Begin a merge with an empty apply queue. Put only direct `iCall` and `iNote`
commands between `iMerge -begin` and `iMerge -end`. Direct notes run first.
Each called procedure must enter and return with an empty queue. Nested
merges through a call are supported. Place `iReset` outside all merged calls,
including callback bodies.

The scheduler batches compatible ordinary calls one apply per call per round,
preserving each call's apply order. That requires disjoint ownership across the
whole set of calls, including aliases, storage, selectors and combinational
dependencies. Even disjoint slices of one object can retain serial order to
preserve controlling fill. Resource commands, waits, together groups, raw
scans and callback dispatch can require serial execution. Incompatible or
failed batch trials fall back to fresh serial scheduling. STIL and pattern
lifecycle modes can impose further restrictions.
[Merge fixture](../../../tests/cases/ours/pattern_generation/merge/README.md)

### Raw scans and histories in merged calls

Compatible modeled scalar root, child, named-chain and single bound TAP raw
calls run as complete serial streams. Qualified opaque child and standalone
opaque-root calls also run serially. Existing route, width, fill, reservation
and reset rules apply. `--model_readback` reports captures in source-time order
in or after the calls, with opaque data unknown. It can serialize otherwise
batchable calls when a provider must deliver each source-time observation.
Exact physical PDL rejects merge.

```tcl
iPDLLevel 1
iProcsForModule Modeled
iProc shift_word {before word} {
    iScan client 8 -si $word -so $before
    iApply
}
iReset
iMerge -begin
iCall shift_word 0 0x96
iCall shift_word 0x96 0x3c
iMerge -end
```

Run against
[`modeled_root_scan/model.icl`](../../../tests/cases/ours/pattern_generation/modeled_root_scan/model.icl).
The second call compares the previously shifted word and loads a new one.

## Resource reservations

Use `iTake resource` before an applied explicit write or `iState` to protect
a known value. Taking an object by itself permits the generator to configure
it until the caller assigns it. An earlier apply is outside the new take.
A protected value can change through a subsequent explicit write or valid
assumption. Automatic preparation, idle edges, feedback settlement and
end-state cleanup must respect it.

Membership includes registers, all declared ports, alias bits and instance
subtrees. Assignment and clock eligibility still depend on the resource and
operation. Partial alias and slice releases follow resolved
physical bits, including inversion and reversed ranges. Child calls inherit
takes, and return releases only acquisitions made in that call. Explicit
`iRelease` can release inherited ownership.

Use `iTake -persistent` to keep a take across calls and later inputs. An absent
or empty resource selects the effective instance from the call and prefix.
Named sets carry these reservations when opened with `--no_initial_ireset`.
`iReset` clears ownership. Take the resource again before assigning a new
protected value. `iState` cannot assign an unknown protected value or pin
unsupported controller-owned instruction storage. Qualified explicit root raw
scans may drive the standalone interface's pins while preserving their saved
reservation values for subsequent ordinary scheduling. Child scans check
applicable port constraints on their actual events. Storage protection still
applies to both forms.
[Reservation examples](../../../tests/cases/ours/pattern_generation/resources/README.md) ·
[Raw ownership examples](../../../tests/cases/ours/pattern_generation/raw_scan_reservations/README.md)

When a [longer scan](#hidden-serial-storage-events) depends on a
reservation, generated PDL brackets the assignments needed for replay
with `iTake` and `iRelease`. Taking `core.target[1:0]` leaves the upper
bits free, even after a full-width assignment. Separate controlling
`iState` commands on `[3:2]` and `[1:0]` can establish a whole target.
A raw scan can refresh an already assigned hold in place. It cannot
establish protection for a previously unwritten take. Generation
requires a replayable assignment for every bit used by an extended scan.

Two [scheduler diagnostics](architecture.md#reservation-and-capture-conflicts)
identify conflicts before a search reaches its limit.

- `reserved goal conflict` identifies the physical bit, its held value
  and the conflicting requirement. Check which assignment established
  the hold and whether the requested setup may change that bit.
- `selection resets … before capture` means that selecting the register
  always resets a bit needed for a pending read. Check the reset source
  and polarity during selection. Releasing ownership alone cannot recover
  the original value.

## Reset and initial state

Model state starts unknown. For a bound TAP, use `iReset` before the first
scan or nonzero TCK wait. Reset uses a wired TRST if present. Controllers
without a TRST drive reset through five TMS-high cycles and return to idle.
`iReset -sync`
forces the clocked path with wired TRST inactive. Register reset and its
polarity follow ICL wiring and ResetValue. A child procedure cannot promote a
reset to the root.

A reset cancels pending reads, writes, raw scans and callbacks without
executing them and clears resource ownership. Canceled commands still need
valid targets and operand syntax. Issued read histories and comparison counts
have their own lifetime. Use `iState` on qualified top-level inputs or storage
if the caller already knows their state. Its default and
`-LastWrittenValue` forms update controlling state and overlapping queued
operands on supported routes. Its `-LastReadValue` and
`-LastMiscompareValue` forms supply history only. Assumptions do not issue
clock, reset or callback events.

### Local reset structure

Run this command to find the `iWrite` target that controls each instance's
local reset in the [nested example](../../../tests/cases/ours/pattern_generation/local_reset/nested.icl).

```sh
build/icl-pattern-generation \
  --icl tests/cases/ours/pattern_generation/local_reset/nested.icl \
  --local_reset_structure reset.json
```

```json
{"a":"branch.release","b":"branch.release","branch":"root"}
```

Both `a` and `b` receive reset from `branch.reset_out`. That port forwards
the output of a mux. Its selector is the writable TDR `branch.release`.
The instance `branch` itself depends on `root`. For this model, after
`iReset`, issue `iWrite root 1` and `iApply`, then `iWrite branch.release 1`
and `iApply`.

Keys and targets use dotted paths relative to the selected top. A top-level
target has no prefix. A vector bit retains its index, such as `ctrl.q[2]`.
The report follows reset forwarding and aliases to the nearest reset mux.
It identifies a writable selector pin when available, or the controlling
register bit. It skips wildcard selector positions and follows any mux bit
that always forwards the same source. A register whose write enable is tied
low cannot control reset. Instances with only global reset or no writable
control are omitted. An empty report is `{}`. If an instance has distinct
writable controls, generation fails with the instance and conflicting targets.

Use `--top_module`, `--bsdl` and the usual ICL input options as needed.
Without `--pdl`, the command writes only the JSON and an optional `--log`.
With `--pdl`, the report covers the whole elaborated design, including
instances the program never accesses. The map describes wiring. Release
values, ordering and whether a write is schedulable depend on the model and
current state. Use [`--only_release_local_reset`](#local-reset-output) to insert and
verify the release sequence for a specific program.

### Local reset commands

Use `--local_reset_commands PATH` to collect the local reset releases
used by a logical PDL program. For example, run this from the repository root.

```sh
d=tests/cases/ours/pattern_generation/local_reset
build/icl-pattern-generation --icl "$d/nested.icl" \
  --pdl "$d/procedures.pdl" "$d/main.pdl" \
  --output out/main.pdl --local_reset_commands out/releases.pdl
```

The complete contents of `out/releases.pdl` are

```tcl
iWrite root 0b1
iApply
iWrite branch.release 0b1
iApply
```

The first apply releases the register that controls the second reset.
Independent controls can share an apply. The generator uses the modeled
reset state at each logical apply, including explicit writes and automatic
releases. In an apply that mixes logical writes and a raw scan, the
generator collects releases from the logical preparation before the scan.
For a reset with multiple active controls, it drops a control if the
reset stays inactive with that bit and previously dropped bits unknown.
It keeps the first occurrence of each resolved target or slice
and binary value across all input files. It drops empty groups and writes
an empty file if no local resets are released.

Use this fragment in the matching module and initialization context.
It omits the global `iReset`, procedure definitions, calls, user data,
comparisons and scan setup. It does not decode raw scan payloads or
reconstruct transient changes within a single logical apply. It requires
`--pdl` and cannot be combined with `--physical_pdl`. Choose a path
distinct from the inputs and other outputs.

The main pattern still releases a reset again after reassertion. Use
`--only_release_local_reset` for a replayable copy of the caller's
program with releases at the appropriate sites. You can request both
files in the same run.

### Local-reset output

`--only_release_local_reset PATH` joins the PDL files in command-line order and also
publishes source with any needed reset-control writes and applies inserted
before whole caller groups. It preserves procedure definition bytes and
retains the original operations. The fully scheduled main output additionally
includes any needed scan-route setup. If a single input needs no rewrite, its
reset-source output is byte-identical.

Releasing a local reset does not insert an `iReset`. In the
[nested example](../../../tests/cases/ours/pattern_generation/local_reset/README.md),
the input issues one `iReset`. The reset-only rewrite writes `root=1`
once, then `branch.release=1` once, each followed by an `iApply`.
The next two scans keep `root` at 1. Standalone logical output can omit
repeated automatic loads if replay reproduces the full ordered scan
loads and comparisons and repeats the same omissions. Explicit writes,
TAP, physical, timed, modeled readback and STIL output retain their loads.
For automatic resets at
sequence boundaries, see [named sets and setup/end calls](#named-pattern-sets-and-scan-setupend-procedures).

The planner follows transitive reset sources and actual polarity. It releases
ancestors before dependent controls and can batch independent releases.
Preparatory applies must preserve pending read data and avoid flushing an
original queue early. Taken-but-unwritten bits cannot be assigned by the
rewrite, and held reservations stay protected. For a repeated Tcl caller, a
verified wrapper can evaluate argument substitutions once and specialize
releases to the observed argument or invocation sequence. Every candidate is
re-executed with its original operation order.

The caller rewrite follows both registers and writable primary inputs.
For example, when a mux passes the inactive global reset only with
`enable=1`, the rewrite inserts `iWrite enable 0b1` and `iApply` before
the dependent group. A pin controlling a reset on a register must be
released before writing that register. Unchanged pin slices stay out of
the rewrite. If the procedure already applies the release before use,
the caller needs no extra write. For a partly released reset, the preview
uses pin bits supplied by prior applies or controlling `iState` commands
at the blocked access. The solver constrains caller writes separately
against the reservations in force before the call.

If a procedure resets the network and then accesses a target held in local
reset, a release inserted before the call can be lost. Main generation can
schedule the release after the reset. The caller-only rewrite cannot insert
it inside the procedure. When this prevents publication, the diagnostic
includes the reset, affected target and call site. Use separate reset and
access calls to give the rewrite a safe insertion point, or issue the
release and apply inside the original procedure.
Unresolved reset sources, event dependencies or exhausted solver limits produce
diagnostics before publication.
[Reset fixture](../../../tests/cases/ours/pattern_generation/local_reset/README.md)

### Local reset reassertion report

When a PDL operation changes a modeled local reset from released to
asserted, the generator writes a report beside the main PDL. This works
with or without `--only_release_local_reset`. For example, use the nested
fixture from the repository root.

```sh
d=tests/cases/ours/pattern_generation/local_reset
work=$(mktemp -d)
cat > "$work/calls.pdl" <<'PDL'
iProc block {} {
    iWrite root 0
    iApply
}
iCall configure 10
iCall block
iCall configure 3
PDL
build/icl-pattern-generation --icl "$d/nested.icl" \
  --pdl "$d/procedures.pdl" "$work/calls.pdl" \
  --output "$work/main.pdl" --only_release_local_reset "$work/released.pdl"
cat "$work/main.rpt"
```

The report traces `root 1 -> 0` to `iWrite root 0` in `block` and its
`iApply`. Reset propagates to the branch and both leaves. The next
`configure` call needs both releases again. Direct writes are identified
by the effective changed bits. A merged write retains its original
`iApply` site. The trace excludes wildcard selector bits and inactive
mux branches. For indirect effects the report lists the
queued operations and the committing command. It compares modeled levels
at operation boundaries. It cannot identify unmodeled signals or pulses
that settle between those boundaries.

An initial reset, an automatic set boundary and loads that preserve a
release produce no new report. A later successful run without events
refreshes an existing generator report with an empty result. Keep
unrelated files away from the report path. The generator rejects a
`--log` path that would overwrite an existing reset report.

### Comparing local-reset designs with Tessent

Generate both artifacts using `--only_release_local_reset released.pdl --output native.pdl`.
Give Tessent `released.pdl` to compare against the logical source sequence with
local resets deasserted. Use `native.pdl` for the separate reverse test of the
scheduled main pattern. Direct TAP test-logic-reset wiring requires no
reset-control TDR write.

```sh
python3 tests/tessent_oracle.py prepare \
  --manifest tests/cases/ours/pattern_generation/local_reset/oracle_cases.json \
  --generator build/icl-pattern-generation --output /tmp/ijtag-reset-comparison
```

Fresh remote bundles conventionally use `test_<case-id>` directories under
`test_icl_toolsets/test_<topic>`. A bundle records its prefix and the harness
honors the layout of markerless archives. Follow the preparation, execution and
comparison procedure for the resulting bundle. [Tessent oracle](../../tests/tessent-oracle.md)

## Clocks and waits

### Single-TAP idle example

```sh
mkdir -p out/tck-example
cat > out/tck-example/input.pdl <<'PDL'
iProcsForModule AccessTop
iReset -sync
iWrite core.r 0x59
iApply
iRunLoop 100 -tck
iRead core.r 0x59
iApply
PDL
fixture=tests/cases/ours/pattern_generation/access_link
build/icl-pattern-generation --icl "$fixture/simple.icl" \
  --bsdl AccessProbe "$fixture/simple.bsdl" --pdl out/tck-example/input.pdl \
  --output out/tck-example/result.pdl --debug
build/icl-pattern-generation --icl out/tck-example/debug/AccessTop.icl \
  --pdl out/tck-example/result.pdl --output out/tck-example/replay.pdl
cmp out/tck-example/result.pdl out/tck-example/replay.pdl
```

All 100 TCK cycles survive replay. Use `iRunLoop COUNT -tck` after applying
pending requests. `COUNT` defaults to TCK, and `-tck COUNT` is also accepted.
Counts are unsigned 64-bit integers without X. Zero cycles need no TAP
initialization. Nonzero TAP waits require explicit reset and a qualified idle
route. A standalone client can execute a counted wait without a TAP reset.

Idle replay can skip a repeated stable snapshot while preserving the complete
requested count. Changing snapshots have a bounded replay budget. Qualified
standalone gating and inversion use the actual local edges. A single held
ScanRegister bit may drive a derived child TCK under known direct controls and
inactive reset. Related edges sample the pre-event state. Ambiguous polarity,
reconvergent capture and clock transitions, and a clock and select changing
together require a qualified event model.
[Derived TCK comparison](pattern-retargeting-references.md#derived-tck-with-a-root-reset)

### Relative system-clock waits

`iClock PORT` checks a scalar or indexed clock bit. `iRunLoop COUNT -sck PORT`
uses that checked definition after pending accesses have been applied. Supported
clock-only routes follow forwarding, aliases, mux selection, ratios, inversion
and qualified differential partner associations. A change to the effective root
or reduced ratio after applying controls requires a fresh check. Known held
levels on the selected root's possible fanout can forbid positive waits.
Potential non-clock fanout and unknown or uncovered selection can reject
even when only duration is requested.

On a clock running at 3/10 of the root frequency, two local cycles take
seven root cycles. Normalized PDL can name the root and the already-scaled
count. Frequency-only waits preserve modeled state. On a qualified physical TAP
route, use an external SCK with one-to-one frequency and unchanged phase.
Recheck when its phase or inversion changes.
[Relative wait comparison](pattern-retargeting-references.md#relative-system-clock-wait-comparison)

### Embedded oscillator relative waits

A ToClockPort with a positive `Period` is its own clock root, including an
indexed or hierarchical instance bit. ICL accepts bare periods in ns and
explicit s, ms, us, ns, ps, fs and as units. A Period declaration is exclusive
with Source, frequency factors and DifferentialInvOf. Equal periods keep
separate root identities. A descendant scales once relative to that oscillator.
[Oscillator and source-terminal comparisons](pattern-retargeting-references.md#source-terminals-and-oscillator-comparisons)

### System-clock override snapshots

`iClockOverride` replaces one eligible ToClockPort definition. Each omitted
source or frequency field comes from the original ICL definition. Previously
checked clock versions retain the saved definition until another `iClock`.
Overrides and checks survive procedure return and reset. Native checks still
evaluate applied mux selection and active reservations. Cycles, including
cycles through inactive alternatives, fail validation.

```tcl
iClockOverride child.osc -period 20 ns
iClockOverride child.osc
iClock child.osc
iRunLoop 3 -sck child.osc
```

If `child.osc` declares `Period 10ps`, the empty override restores `10 ps`.
Explicit `-period` requires a positive value and may include attached or
separate units, decimals or the supported negative exponent spelling. It is
exclusive with source and ratio options. Generated period syntax uses separated
value and unit operands, refining exact values when needed. For example,
`1.25us` becomes `1250 ns` and `1.0e-9s` becomes `1 ns`. Extremely fine
values can retain their native decimal or exponent spelling. Tessent 2026.2
comparison uses canonical separate integer operands.

Components connected to an explicit period override retain their logical
clock operations. A retained source/ratio override emits an explicit source,
multiplier and divider. Give it an explicit representable source if the ICL
default is a mux, alias, inverted or missing source. An independent component
can still lower to root-relative waits. A source connection added later in
the program can make a component retained from the start.

Associated flat ICL preserves original clock kinds and names, including
secondary differential bindings and indexed clock functions. `iClock` and
`iRunLoop -sck`, and source and target operands of `iClockOverride`, can also
resolve the encoded flat clock name when its association is present. Literal
declaration names take priority. Use original names for programs that also
run directly against source ICL. [Clock usage fixtures](../../../tests/src/pattern/test_system_clocks.py)

### Absolute-time waits without clock-driven state

`iRunLoop -time 250ns` expresses elapsed time. In logical mode it can retain
the literal on storage-free and qualified clock-independent DataRegister
models. Bound TAPs can retain a clock-low wait from Run-Test/Idle when the
serial state and controls satisfy the invariance check. Physical replay checks
the same idle requirements on its qualified routes. Pending accesses must be
applied before waiting. Clock-driven data or control routes need an applicable
event model. Invariant waits preserve applied histories and comparison counts.
[Clock-only wait comparison](pattern-retargeting-references.md#clock-only-elapsed-wait)

### Elapsed waits on a standalone scan client

Use `--active_tck_period NS` with a positive whole number of nanoseconds.
The logical generator rounds each `iRunLoop -time` up to complete TCK
cycles. For example, save this as `elapsed.pdl`.

```tcl
iPDLLevel 1
iProcsForModule ClientTop
iReset
iWrite value 9
iApply
iRunLoop -time 250ns
iRead value 9
iApply
iNote [iGetReadData value -dec]
```

```sh
build/icl-pattern-generation \
  --icl tests/cases/ours/pattern_generation/client_controls/network.icl \
  --pdl elapsed.pdl --active_tck_period 100 --model_readback --output result.pdl
```

The result contains `iRunLoop 3 -tck`, which takes 300 ns at the specified
period. The note reports 9. Replay generated counted PDL without the
period option. Replay the original or `--only_release_local_reset` source with the
same period. Finish pending requests before waiting. Each wait preserves
earlier observations. A subsequent read can see changes from capture and
update edges inside the wait.

Declare one scalar root `TCKPort` on an explicit client `ScanInterface`.
Scalar child clocks can forward, gate or invert that TCK. A disabled gate
contributes no pulses to its child. An inverted child can update from the
previous shift value before its first capture. The count always refers to the
root clock. ScanRegister and DataRegister storage and qualified opaque scan
intervals follow the reset, reservation and scan-length rules for counted
waits. Independent clocks, frequency conversion, clock values used as data,
physical PDL and STIL output remain unsupported in this mode.
[Tessent and register-state checks](pattern-retargeting-references.md#standalone-client-elapsed-waits)

## Exporting TAP vectors as STIL

```sh
fixture=tests/cases/ours/pattern_generation/raw_tap_dr
build/icl-pattern-generation --icl "$fixture/model.icl" \
  --bsdl RawDrProbe "$fixture/model.bsdl" --pdl "$fixture/source.pdl" \
  --output out/stil/retargeted.pdl --stil out/stil/program.stil \
  --stil_timing 100 25 75 20
```

`--stil_timing PERIOD RISE FALL STROBE` uses whole nanoseconds and requires
`0 < strobe < rise < fall < period`. In this example TCK rises at 25 ns,
falls at 75 ns, and TDO is compared at 20 ns in each 100 ns cycle. STIL pins
come from the top-level ICL model. The output drives reset, TMS and TDI at
period start and distinguishes held-low clocks from pulses. A failed cared
comparison prevents publication. Confirm the pin map and DUT timing limits
for the target tester.

The C++ exporter validates each row against the active pin map before
appending a batch. A rejected row leaves earlier batches intact. Concurrent
retiming takes one pulse per row. Use repetitions for idle output only after
retiming. Independent idle clocks may have different edges within the same
period.

Add `--stil_clock_timing CKB 200 50 150 40` for a 200 ns timeplate on root pin
`CKB`. The default timeplate remains in use for reset. With independent TAPs,
give register PDL independent TMS, TDI and TDO pins. Use one TAP per apply
with `--physical_pdl`. In ordinary scheduling, a qualified concurrent
`iApply -together` can shift independent scan lanes at their configured rates.
The exporter aligns the Update falling edges, preserves each TDO strobe
offset and verifies the retimed pin sequence. The domains need independent
scan and control paths, with a stable shared TRST permitted.
[Unequal-rate RTL and STIL examples](#timed-rtl-reference-for-independent-taps)

A counted `iRunLoop 3 -tck` after reset or an apply emits three TCK pulses
on each participating root under the qualified idle timing. An invariant
`iRunLoop -time 250ns` normally holds every TCK low. The exporter rounds up to
whole cycles of the default tester period, even when another period is
selected for a TCK's scans. The example's 100 ns default gives three
clock-low cycles. A zero wait adds no vectors. Long stable waits can use
nested STIL loops. [Single-TAP comparison](pattern-retargeting-references.md#single-tap-wait-comparison-on-2026-12-09) ·
[Independent-clock comparison](pattern-retargeting-references.md#clock-low-elapsed-waits-on-independent-tcks)

### Pulse TCK during an elapsed wait

Use `--active_tck_period NS` for an elapsed wait that pulses qualified bound
TAPs in Run-Test/Idle. Start from explicit reset, finish pending applies,
start with each participating TCK low and leave TRST inactive. A single TAP
may use the default period. For an independent group, each modeled controller
owns its scan storage and has a scalar, exposed root clock and return.

A selected update can also load enabled DataRegisters. The generator
preserves their most recent definite load or reset for later fills.
With explicit edge timing, all coincident roots participate in the
order check when they can clock data storage. A reservation must hold
through each change, even if the last edge restores the original bit.
[Counted and timed comparison](../../../tests/src/pattern/test_multiple_tap_scheduling.py)

At a common 100 ns period, `iRunLoop -time 250ns` can normalize to
`iRunLoop 3 -tck`. Use the same period and concurrent group for equipment
replay. Explicit timing can require a retained elapsed literal. For unequal
periods, use both the default timeplate and exact per-root TCK overrides.

```sh
build/icl-pattern-generation --icl board.icl tap.icl tap_fsm.icl --pdl wait.pdl \
  --active_tck_period 100 --stil_timing 100 25 75 20 \
  --stil_clock_timing CKB 200 50 150 40 --output wait-out.pdl --stil wait.stil
```

A 200 ns wait with those timeplates pulses the default TCK twice and CKB
once. The generator rounds a 250 ns minimum up to 400 ns, the next common
cycle boundary. It retains the elapsed literal for the unequal periods.
Give native replays the same options, including when replaying with
`--physical_pdl` or `--model_readback` without STIL output. Omission of
`--active_tck_period` selects a clock-low wait. The common period and rounded
duration must fit in unsigned 64-bit nanoseconds. Work is bounded to 4096
pulses and edge trials per wait, reduced for larger models.

With explicit default and per-TCK timeplates, a supported receiver can
capture a producer's storage at its own rising edge. The timing must
determine the capture or yield the same state under every coincident
edge order. For example, a CKB capture at 50 ns sees the old value before
a CKA update at 75 ns. At 90 ns it can see the new value. Coincident,
order-dependent captures reject with their timestamp. Controls, reset
and serial routes remain isolated. A later read can observe updates caused
by the wait. The previously applied read history remains available.
[Active single TAP](pattern-retargeting-references.md#active-tck-during-an-elapsed-wait) ·
[Independent TAPs](pattern-retargeting-references.md#elapsed-waits-on-an-independent-tck-group) ·
[Unequal periods](pattern-retargeting-references.md#unequal-period-elapsed-wait) ·
[Capture coupling](pattern-retargeting-references.md#capture-coupled-elapsed-waits)

### Share one TDI across independent TAPs

On an independent board, both TAP interfaces can name the same scalar
root `ScanInPort`. Give each controller its own TCK and TDO. You can also
[share TMS](#share-one-tms-across-independent-taps).
Connect each register to its owning TAP's clock and scan controls. Keep
each register's reset either inactive or directly tied to that TAP's TRST
or Test-Logic-Reset output. The model checks the declared reset polarity
and rejects a reset driven through another controller's register.

Start with `iReset`. For a raw transfer submit one named, full-width
binary IR or DR scan per apply. The other controller stays in
Run-Test/Idle with its clock low. STIL lists the common TDI once and
compares only the selected return. Raw scans support separate clock
overrides, `--physical_pdl` and `--model_readback`.

For a logical transfer, address a single owner or queue independent
writes in one `iApply`. The generator can select instructions from reset.
It tries a common scan for compatible writes to all lanes and can use
separate scans with the other clocks parked. For example, equal-width
noninverted lanes can load `1001` and `0110` in separate scans. A read
on one owner can follow those writes. If instruction setup would change
a requested capture bit, select that instruction in a separate apply
before requesting the read.

Use `iApply -together` to require a common update. Every coincident
shift needs compatible TDI data and matching timing, including the
rising edge. On isolated fixed paths with separate TCK, TMS and TDO
pins, the generator can pause individual clocks during Shift-DR.
For example, two four-bit registers can capture together, load 9 and 6
and update together. The following table shows the six shift slots.

| Signal | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| Shared TDI | 1 | 0 | 1 | 0 | 1 | 0 |
| Clock for 9 | Pulse | Pulse | Low | Pulse | Pulse | Low |
| Clock for 6 | Low | Pulse | Pulse | Low | Pulse | Pulse |

Read the TDI row only on each register's pulses. The first register
shifts `1001` and waits in Exit1-DR during slot 6. The second shifts
`0110`. Comparisons follow the local shifts. Raw scans and physical
transfers keep their specified shift counts.

If a joint write on fixed paths would exceed the replay limit,
the generator can try a shorter sequence of shared input bits.
It builds the sequence for the first two distinct streams and checks
that every TAP can shift its complete stream in order. Several TAPs
can take the same bits. A successful first schedule keeps its original
clocks. The retry can still reach the work limit if another stream
does not fit the selected sequence.

Instruction setup may use one shared
opcode or separate scans before the common update. The generator
can open successive selectors before writing the hidden register when
each step reveals more of its serial path. The next selector must
still have a known selection after the preceding update. A visible
selector word can load a complete mux code in one scan. Two visible
controls feeding an AND can also change together. The final data
update can close the route again. The generator can reuse an active
instruction that permits the required selector change. A held gate
bit must still retain its value.
Selector setup rejects a known change to grouped data before the joint
update. Bypassed storage can still shift and update unknown bits during
setup. Use a reservation when a previous value must survive those clocks.

On two independently clocked TAPs, a joint logical write can also
pause clocks after selector setup. Both shift paths must be direct,
noninverted and stable for the scan. For example, open a two-bit gate
at `01` and jointly write 5 to a four-bit register and its three-bit
peer. The first TAP takes all six bits of `101010`. The peer takes
only the first three, `101`. Both update together.

When both paths are already open, the generator can check the two
input sequences directly. A partial write retains controlling fill
for omitted bits and X positions. For example, writing `0xa3` to the
low byte of a register with fill `0xa55a` requests `0xa5a3`. The final
word must be fully known. A write to the selector in the same group
can close the path at update after both words have shifted. Both clocks
pulse together when the shorter sequence matches the end of the longer
one. If only an unrequested selector bit disagrees, the solver can
look for a different gate value. If required bits disagree, the
generator can pause individual clocks and shorten an oversized scan.

If a bypassed register still shifts and updates, reserve the bits
that must survive the joint apply. To preserve all four bits, reserve
the whole register. With a partial reservation, an ordinary scan can
change unreserved bits. If coincident shifts fail, the independent
clock retry shifts the whole hidden register and preserves every
known bit. For unknown, unreserved data bits it drives the other TAP's
next bit so both clocks can advance. It drives zero if the other TAP
has finished or also has a free bit. This requires a complete overwrite
of the hidden data register. A selector must still be fully known.
Regenerated PDL keeps only the requested bits reserved.

For example, reserve bits `[3:1]` of the four-bit register, then
write 11 while closing the gate to `10`. Keep those bits reserved
while jointly loading zero into the gate and the three-bit peer.
The first TAP shifts `110100`. The peer takes
slots 3, 5 and 6. The hidden register needs no extra logical write.
Seed it with a real write for STIL export. A logical `iState`
assumption cannot supply timed vectors.

For a subset of the board, use fixed data paths on the active owners
with separate TMS, TCK and TDO pins. The participating clocks
must match. A parked clock can have its own timing. For example, on the
[three-TAP fixture](../../../tests/src/pattern/test_multiple_tap_scheduling.py),
the following group parks TAP 1 after reset.

```tcl
iReset
iWrite c0.value 9
iWrite c2.value 9
iApply -together
```

The shorter register retains the last shifts on TDI. For example,
to load 13 on a four-bit register and 3 on a two-bit register,
drive `1011` in time order. The short register retains `11`.
Its read uses the first two TDO samples. Inverting the scan input
of one four-bit register lets loads of 9 and 6 share `1001`.
An output inversion alone changes only the TDO comparison.

For several registers on a lane, compare complete lane streams.
For example, a four-bit register next to TDO loads 9 while a two-bit
register next to TDI loads 2. The stream is `100101`. Read the two-bit
register on the fifth and sixth shifts. The generator supplies fill
for unrequested registers on the path.

With ordinary `iApply`, the generator can combine compatible direct
writes automatically. It tries separate scans if the physical bits
or active clock timing conflict. Explicit `-together` still requires
the joint update.

Queue dependent reads and writes in the same apply when the reads
need the original values. If c1 captures c0 and c0 captures c2, the
generator can access c1, c0 and c2 in that order. It keeps members
of a whole-register `AccessTogether` alias together. Two registers
that capture each other can update on the same scan when their loads
agree on TDI. Otherwise a read with unchanged fill can precede the
writes. For example, reading a two-register alias together can leave
the registers free to load 9 and 6 separately. Writing that same alias
requires a common update, even if a third owner writes independently.

For several mutually dependent pairs, the generator can scan the
pairs loading 9 together, then scan those loading 6. It can retry
an earlier choice if an update blocks the remaining reads. Keep
those operations in one apply so the scheduler can reorder them.
An explicit apply boundary fixes the earlier update. If no ordinary
order or unchanged-fill read works, a fixed-path group can use
independent shifts to preserve the original captures.

An `iApplyEndState` bit on an isolated instrument ScanRegister must
match its reset value. An explicit write overrides the bit for that
apply. The next apply or final cleanup restores it, subject to
reservations. An already satisfied peer requires no restoration scan.
If a peer default conflicts with the requested TDI bits, the generator
can restore that peer separately before the whole group. Reads that
need the original peer value can precede restoration. For example,
two registers that capture a peer's 9 must both return 9 when the
same apply restores that peer to 8.

If an intervening apply would restore the default early, the generated
PDL leaves automatic IR setup implicit. STIL still includes its clocks
and capture comparisons. Generated PDL retains instruction reservations
that constrain the implicit opcode.
Shared primary-port combinations and targeted raw or physical scans
with end states remain unsupported.
[Fixture and independent comparison](pattern-retargeting-references.md#shared-tester-tdi-comparison)

### Share one TMS across independent TAPs

Connect both TAP interfaces to the same scalar root `TMSPort`. Keep separate
TCK and TDO pins. You can also share TDI. Apply the same scan-storage and reset
rules as on the shared-TDI board. Start with `iReset` and use one full-width
binary scan of a named interface per `iApply`.

The selected controller samples TMS on its TCK rising edges. Its peer remains
idle with its clock low. STIL declares the common TMS once and uses the selected
clock's timeplate. This supports per-clock overrides, such as 100 ns on CKA and
200 ns on CKB. When re-exporting PDL, verify that the other clock stays
low during each scan. On the shared-TMS fixture, Tessent 2026.2 pulsed
both clocks and changed the other TAP's instruction.
[Fixture and independent comparison](pattern-retargeting-references.md#shared-tester-tms-comparison)

### Export a serial TAP cascade

Load the bound TAPs and the board ICL, then run the same STIL command.
Use `--physical_pdl` for the exact-width `iScan` example below. Omit it
when retargeting ordinary register applies that need instruction preparation.
Begin with `iReset`. Each raw apply names an interface with an exposed tester
return. Include all selected registers upstream of that return in the scan
length. A midpoint scan uses the TAP prefix through that point.

On the two-chip midpoint fixture, these commands set TAP A to BYPASS and
TAP B to IDCODE. The 33-bit data scan compares the 32-bit IDCODE and the
upstream BYPASS bit. The later scan to `IFA` uses only TAP A and compares
its own exposed return.

```tcl
iPDLLevel 1
iReset
iScan -ir IFB 8 -si 0xf2 -so 0x11
iApply
iScan IFB 33 -si 0 -so 0x10000003
iApply
iScan IFA 1 -si 1 -so 0
iApply
```

STIL declares the tester TDI once and exposes only the root TDO pins. It
places each cared comparison on the selected return and masks the other
returns. Shared TMS is supported when the board replay can maintain the
required TAP states. With separate TCK pins, a parked peer's TCK stays low.
Use the same timeplate for simultaneous register applies and for
`iApply -together`. For an exact named `iScan` followed by plain `iApply`,
the active clocks can have different edges within one common period. For
example, add `--stil_clock_timing CKB 100 35 80 20` to a run that uses
`--stil_timing 100 25 75 20` for CKA. Each downstream TCK must rise before
its predecessor falls, and the selected return's strobe must precede
every active rise. Rising and falling edges must occupy separate instants
within the scan. The exporter splits the scan into level vectors at the
requested times when the active timeplates differ.

A clock that stays low can have a different period. Reset still uses the
default timeplate. [Fixture and Tessent comparison](pattern-retargeting-references.md#serial-tap-cascade-stil-comparison)


## Explicit DataRegister callback execution

A DataRegister with `ReadCallBack` or `WriteCallBack` can invoke a PDL
procedure at apply. The procedure queues ordinary endpoint accesses and its
pending tail is applied before return. It can also apply intermediate frames,
invoke eligible procedures, and use reservations or supported waits inside
the callback. Operations that depend on the abstract storage still follow
callback and readback restrictions.

In a callback declaration, `::M::api` selects module `M` in the root ICL
namespace and its PDL procedure namespace `api`. It keeps that meaning even
when another ancestor is module `api` in ICL namespace `M`. Without the
leading `::`, the generator prefers the longest matching ancestor module
name. A sibling cannot supply a callback.

`<D>` supplies a full declaration-order binary mask with X for uncared
bits. `<R>` supplies the register name relative to the bound ancestor
module. Quoted placeholders stay literal. Invocation-time lookup uses the
effective module, instance parameters, prefix and current procedure
definition. Requests coalesce once per register and access mode in each
group, using the last resolved value for repeated bits. An all-X read
still invokes the procedure.

Every callback binding and argument count is checked before the group runs.
A preflight error can be corrected and retried. After a procedure fails,
reset and requeue any remaining work. Completed frames retain their effects.
Reset also cancels requests that were never invoked. The runtime detects
recursive mode/register invocation and enforces its procedure depth limit.

The generator preserves callback metadata in flat ICL. Expanded PDL contains
endpoint operations and declared write postconditions, and replay of those
expanded operations needs no original procedure. A postcondition describes
logical storage for planning. The actual readback model keeps that storage
unknown. The endpoint can supply actual bits if its behavior is modeled.
For reset-only output the caller group remains intact and verified reset
releases account for the invoked endpoint operations.

Groups that require a callback inside a raw apply, `iApply -together`
or an AccessTogether obligation are outside the dispatch contract.
Physical callback output and ownership of logical callback storage are
unsupported. Ordinary endpoint ownership still applies.

### Read a modeled callback endpoint

The [IEEE callback example](../../../tests/cases/standard/data_register/callback.icl)
uses `R1[7:0]` for its eight-bit `ReadDataSource` and a scalar `W1` for the
write callback. The supplied ports loop `data` back to `observed`. Save
these procedures and commands as `callback.pdl`.

```tcl
iPDLLevel 1
iProcsForModule M3
iProc read_proc {data reg} {iRead observed $data}
iProc write_proc {data reg} {iWrite {data[0]} $data}
iWrite data 0xA5; iApply
iRead R1 0xA5; iApply
iNote [iGetReadData observed -hex]; iNote [iGetStatus]
iWrite data 0x3C; iApply
iWrite W1 1; iApply
iRead R1 0x3D; iApply
iNote [iGetReadData observed -hex]; iNote [iGetStatus]
```

```sh
build/icl-pattern-generation \
  --icl tests/cases/standard/data_register/callback.icl --top_module M3 \
  --pdl callback.pdl --model_readback --debug --output callback.out.pdl
```

The output records `0xa5` and `0x3d`, with zero miscompares after each
read. In the callback, `<D>` provides the expected read data, including
any don't-care bits, or the write payload. `<R>` provides the register
name relative to the callback's module. Query `observed` for modeled
history. The abstract callback register's history is unavailable.

An expanded logical read or write callback can wait for counted TCK
cycles on a bound standalone client or a modeled TAP before accessing
an endpoint. The same rule applies to
[elapsed waits](#elapsed-waits-on-a-standalone-scan-client) lowered to
cycles. At a 100 ns period, a 101 ns wait advances two root cycles.
A reset before the apply cancels the pending callback. An unused callback
declaration contributes no operations. Reads through the abstract storage
still produce unknown bits. Physical callback execution and unexpanded
scan prerequisites remain unsupported.
[Tessent comparison](pattern-retargeting-references.md#ieee-callback-register-comparison)


### Actual endpoint observations in write callbacks

A modeled write callback can issue real reads of PIO, selectable DataRegister
or ScanRegister endpoints on its supported route, and inspect their actual data
and miscompares inside the procedure. Actually invoked read callbacks can also
expose ordinary endpoint histories. Nested calls and resets retain their
runtime scopes. An expected read argument and a declared last-written
postcondition provide neither endpoint data nor a comparison result.
Even if ResetValue or an `iState` assigns the callback register, reads through
its abstract storage remain unknown. Explicit `iState -LastReadValue` and
`-LastMiscompareValue` are separate user-supplied assumptions.

### Mixed ordinary and callback caller groups

A plain apply can queue ordinary and explicit callback requests together.
Ordinary work stays queued when the callback begins and can execute at a body
apply or its implicit tail. A callback cannot silently change a conflicting
known caller write. Reset cancels unexecuted requests. For example, queue a
write of `3` to `spare` and `9` to `value` separately in the following model
to request the same values as its mixed alias.

### Mixed ordinary and callback alias bits

One alias request can combine ordinary data with explicit callback registers.
Ordinary bits retain their native access. Each selected callback register invokes
its procedure once with its own data and name. Inversion, partial ranges,
segmented ports and duplicate references keep their resolved bit identities.
Duplicates use the last specified bit. Unselected ordinary bits and prior read
histories stay untouched.

Save this complete model as `mixed-alias.icl`.

```icl
Module Chains {
 DataInPort spare[3:0]; DataOutPort spare_out[3:0] {Source spare;}
 DataInPort p[3:0]; DataOutPort q[3:0] {Source p;}
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;}
 Alias mixed[7:0]=spare,value;
}
```

Save this program as `mixed-alias.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Chains
iProc store {data reg} {iWrite p $data}
iReset
iWrite mixed 0x39
iApply
iRead spare_out 0; iRead q 0; iApply
iNote [iGetReadData spare_out -dec]
iNote [iGetReadData q -dec]
```

Run the source, flattened model and generated program.

```sh
build/icl-pattern-generation --icl mixed-alias.icl --pdl mixed-alias.pdl --top_module Chains --output mixed-source.pdl --model_readback --debug
build/icl-pattern-generation --icl debug/Chains.icl --pdl mixed-alias.pdl --top_module Chains --output mixed-flat.pdl --model_readback
build/icl-pattern-generation --icl mixed-alias.icl --pdl mixed-source.pdl --top_module Chains --output mixed-generated.pdl --model_readback
```

The source and flat runs evaluate the getters and record `iNote 3` and
`iNote 9`. The expanded pattern carries those literal notes.

The high alias bits write `spare=3` and the low bits invoke `store` with
`0b1001`. For a mixed read the ordinary members need actual observation
routes and the selected callback members need matching read procedures.

### Transparent downstream write callbacks

A write to a selectable DataRegister can require a WriteCallBack on its
WriteDataSource. The generator traces selected transparent Source/Alias and
selectable WriteDataSource paths, combines effective masks, invokes the necessary
procedures and then schedules the dependent ordinary requests. Callback
arguments retain ranges, inversions and instance-relative names.

Save this model as `downstream.icl`.

```icl
Module Chains {
 DataInPort en;
 DataInPort p[3:0];
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister dest[3:0] {WriteDataSource value; WriteEnSource en;}
}
```

Save this program as `downstream.pdl`.

```tcl
iPDLLevel 1
iProcsForModule Chains
iProc store {data reg} {
 iNote "$reg=$data"
 iWrite en 0
 iWrite p $data
}
iReset
iWrite dest 9
iApply
```

Generate from the source, flat model and expanded program.

```sh
build/icl-pattern-generation --icl downstream.icl --pdl downstream.pdl --top_module Chains --output source.pdl --debug
build/icl-pattern-generation --icl debug/Chains.icl --pdl downstream.pdl --top_module Chains --output flat.pdl
build/icl-pattern-generation --icl downstream.icl --pdl source.pdl --top_module Chains --output generated.pdl
```

The source and flat runs call `store` with `value` and `0b1001`. The callback
drives `p` while `en=0`. The generated PDL records the
logical callback postcondition, then drives `en=1` to update `dest`.
Compatible dependent writes share a callback invocation. Conflicting
effective masks reject before procedure effects. A matching established
controlling value can suppress an inferred callback. Explicit requests
continue to invoke the procedure. A callback reset cancels pending dependent
writes, and reset invalidates the private controlling history.

Supported sources include transparent wiring, selected alias bits and
single-input expressions effectively identifying a callback bit, such as
`value[0] ^ 1'b1` or comparison with a one-cared-bit word. For data muxes,
all compatible rows must collectively cover unresolved selector settings.
An inferred bit follows one effective source and polarity across those rows.
An unsupported bit follows ordinary scheduling, which may report that it
cannot establish the goal. General multi-input expressions on the write
data path, ambiguous mux routes, callback-dependent enables or addresses,
and general automatic serial prerequisites remain outside this inference.

### Route a write callback through a fixed data mux

Add the following mux inside the example `Chains` module and set `dest`'s
`WriteDataSource` to `selected`.

```icl
DataMux selected[3:0] SelectedBy 1'b1 {
  1'b0: 4'b0000;
  1'b1: value;
}
```

Run the same `iWrite dest 9` and `iApply` program. The literal selector
identifies one row, so the generator invokes `store` once with
`value` and `0b1001` before it enables the destination write. A selected
constant row needs no callback. The generator accepts binary literals
and selectors wired to them through child `DataInPort` connections and
aliases, including bit slices and inversion. Each bit on an inferred route
must have the same source in all compatible rows, and the codes must cover
every setting of the unresolved selector bits.

To move this mux into a child, add the following module.

```icl
Module Leaf {
  DataInPort mode[0:1];
  DataInPort data[3:0];
  DataInPort enable;
  DataMux selected[3:0] SelectedBy ~mode[1],mode[0] {
    2'b00: 4'b0000;
    2'b11: data;
  }
  DataRegister dest[3:0] { WriteDataSource selected; WriteEnSource enable; }
}
```

Replace the `selected` mux and `dest` declarations in `Chains` with
the instance below. The input tie and inversion select row `11`.

```icl
Instance child Of Leaf {
  InputPort mode = 2'b10;
  InputPort data = value;
  InputPort enable = en;
}
```

Run `iWrite child.dest 9` in the same program. The native generator
discovers the same callback and argument. [Wired-selector comparison](pattern-retargeting-references.md#wired-data-mux-selector-comparison)

In a modeled run, read an observable endpoint to verify the procedure's
actual writes. Add a four-bit `DataOutPort` sourced by `p`. It reads
`0b1001` after the apply. Reads through the callback's private storage
remain unknown. [Fixed-mux comparison](pattern-retargeting-references.md#fixed-data-mux-write-callback-comparison)

### Forward a fixed selector through child data outputs

A mux selector can receive its fixed value through an ungated `DataOutPort`.
In the fixed-mux `Chains` example above, define a child that supplies the selector.

```icl
Module TieSelect {
  DataOutPort mode[1:0] { Source 2'b11; }
}
```

Instantiate it inside `Chains` and replace the example mux with this
two-bit decode.

```icl
Instance tied Of TieSelect {}
DataMux selected[3:0] SelectedBy tied.mode {
  2'b00: 4'b0000;
  2'b11: value;
}
```

`iWrite dest 9; iApply` invokes `store` once with `0b1001`. The same route
can pass through several ungated outputs, child input connections, slices
and inversions. Outputs with an `Enable` property and paths that end at a
runtime input stay unresolved in the fixed-selector proof.
[IEEE selector test](pattern-retargeting-references.md#forwarded-child-selector-test)

### Decode a fixed callback selector with LogicSignal

In the fixed-mux example, add this child module and instantiate it inside
`Chains`. Replace `SelectedBy 1'b1` with `SelectedBy decode.mode`.

```icl
Module StrapDecode {
  DataInPort strap;
  LogicSignal active { !strap; }
  DataOutPort mode { Source active; }
}
// Inside Chains
Instance decode Of StrapDecode { InputPort strap = 1'b0; }
```

The tied-low input makes `active` high. `iWrite dest 9; iApply` selects the
callback source and invokes `store` once with `0b1001`. The fixed-selector
walk follows a single-bit identity or inversion, including a comparison with
exactly one cared bit. It can follow these expressions through ungated outputs.
To use a two-input decision, change the child port and expression to the
following and bind the instance's `strap` to `2'b11`.

```icl
DataInPort strap[0:1];
LogicSignal active { strap[0] && strap[1]; }
```

The generator proves both inputs fixed, evaluates the AND, and selects the
same callback row. For a partially known selector, change the expression
to `strap[0] || strap[1]` and bind `strap` to `1'b1,live`, where
`live` is a top-level `DataInPort`. The tied high input determines the
same row for either value of `live`, including when the callback writes it.
A tied low input similarly fixes an AND to zero. A known mismatch in a
cared comparison bit fixes equality to zero. When any unresolved operand
can change the result, mux routing still requires agreement across the
compatible rows.
During scheduling, destination muxes can reuse a shared decoder's fixed gate
results, including results proved from tied bits within a partly live word.
[IEEE and literal-selector check](pattern-retargeting-references.md#fixed-logic-selector-comparison) · [Shared decoder benchmark](pattern-retargeting-references.md#shared-multi-input-logic)

### Route a write callback through a partially decoded mux

Starting with the `Chains` model from
[Transparent downstream write callbacks](#transparent-downstream-write-callbacks),
add the port and mux below. Set `dest`'s `WriteDataSource` to `selected`.

```icl
DataInPort choose;
DataMux selected[3:0] SelectedBy 1'b1,choose {
  2'b0x: 4'b0000;
  2'b1x: value;
}
```

Run `iWrite dest 9; iApply`. The fixed high bit excludes row `0x`.
Row `1x` covers both settings of `choose`, so the generator invokes
`store` once with `0b1001`. The setting of `choose` can change during
the callback and the route still holds.
[Partially decoded selector comparison](pattern-retargeting-references.md#partially-decoded-data-mux-selector-comparison)

Several codes on the same row can supply that coverage. Replace the
`choose` and `selected` declarations above with the following.

```icl
DataInPort choose[1:0];
DataMux selected[3:0] SelectedBy 1'b1,choose {
  3'b0xx: 4'b0000;
  3'b10x | 3'b1x0 | 3'b111: value;
}
```

The three codes together cover all four settings of `choose`. The same
`iWrite dest 9; iApply` invokes `store` once.
[Multiple-code comparison](pattern-retargeting-references.md#multiple-codes-in-a-data-mux-row)

#### Route through several rows with the same source

The codes can also appear on separate rows that drive the same bits in
the same order and polarity. Keep `choose` and split the example's codes
as follows.

```icl
DataMux selected[3:0] SelectedBy 1'b1,choose {
  3'b10x: value;
  3'b0xx: 4'b0000;
  3'b1x0: value;
  3'b111: value;
}
```

DataMux uses the first matching row. The first and third rows both
match `3'b100`, so only the first supplies data for that selector.
Together with the last row, they cover every reachable selector value.
`iWrite dest 9; iApply` invokes `store` once with `0b1001`, even if
`choose` changes during the procedure. If a reachable selector value has
no matching code, the mux supplies no inferred route. When different
reachable settings select different sources for a bit, ordinary scheduling
handles that bit. A later code entirely covered by earlier rows cannot
change the route.
The scheduler can also use the shared payload when literal selector bits
leave a set of reachable rows that all drive the same ordered source bits.
Those rows must cover every remaining selector setting. In the example,
the leading `1'b1` excludes the zero row. The other rows cover every value
of `choose`, so the shared payload's known bits propagate while `choose`
remains free.
[Identical-source row comparison](pattern-retargeting-references.md#data-mux-rows-with-identical-sources)

#### Route a slice through shared callback bits

Use the same two-bit `choose` and replace the mux rows with the following.

```icl
DataMux selected[3:0] SelectedBy 1'b1,choose {
  3'b10x: value[3:2], 2'b00;
  3'b0xx: 4'b0000;
  3'b1x0: value[3:2], 2'b11;
  3'b111: value[3:2], 2'b11;
}
```

With the four-bit destination, use `iWrite dest[3:2] 2; iApply`. If the
destination declaration instead uses `DataRegister dest[1:0]` with
`WriteDataSource selected[3:2]`, use `iWrite dest 2; iApply`. Both write
routes use `value[3:2]`, and `store` receives `0b10xx` once. Initialize
`p` to `1` in a prior apply to verify that the modeled endpoint's low bits
keep their data. After the callback, the endpoint reads `0b1001`.

[Slice comparison](pattern-retargeting-references.md#data-mux-slices-with-shared-callback-bits)

#### Mask a write to shared callback bits

For the four-bit destination and the example `store` procedure, apply
`iWrite dest 0b10xx`. The procedure receives `0b10xx` once and queues its
endpoint writes for its implicit apply. The dependent register update
then supplies the fill for the uncared ordinary bits. The mask and the
explicit slice generate identical PDL for this example.

When a callback executes its own apply, observe the earlier frame as
usual. An independent all-X write still requests its own fill. To exclude
ordinary bits from a callback group with an earlier apply, target the
register slice explicitly.
[Mask comparison](pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)


### Callbacks within merge calls

A valid merged call can contain an explicit read or write callback or an
inferred downstream write callback. Each callback-containing call executes
serially through all its apply boundaries. Compatible ordinary siblings can
still batch. A call with no required invocation keeps its ordinary merge
behavior. Empty-queue, preflight and ownership rules apply at each call.
A reset to recover from a callback failure must be outside the merge block.

Using the `downstream.icl` example and its `store` procedure above, add
this source sequence.

```tcl
iProc access {data} {iWrite dest $data; iApply}
iReset
iMerge -begin
iCall access 9
iCall access 6
iMerge -end
```

The expanded pattern performs both endpoint writes in order. Modeled
observations, when supported by the callback route, follow the same call order.

### Automatic primary callback observations

With `--model_readback`, automatic write callbacks support primary-only
networks containing native DataRegister writes. The callback's last-written
value guides planning. Actual native input events determine observations,
and storage loaded from an unmodeled callback remains unknown.

Save this as `automatic-primary.icl`.

~~~icl
Module Chains {
 DataInPort en; DataInPort p[3:0];
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>; ResetValue 0;}
 DataRegister dest[3:0] {WriteDataSource value; WriteEnSource en; ResetValue 0;}
 DataOutPort endpoint[3:0] {Source p;}
 DataOutPort q[3:0] {Source dest;}
}
~~~

Save this as `automatic-primary.pdl`. Run with `--top_module Chains` and
`--model_readback`.

~~~tcl
iPDLLevel 1
iProcsForModule Chains
iProc store {data reg} {iWrite en 0; iWrite p $data}
iReset; iWrite dest 13; iApply
iRead endpoint 0; iRead q 0bx; iApply
iNote [iGetReadData endpoint -bin]
iNote [iGetMiscompares endpoint -bin]
iNote [iGetReadData q -bin]
iNote [iGetMiscompares q -bin]
iNote [iGetStatus]; iNote [iGetStatus -clear]; iNote [iGetStatus]
~~~

Actual endpoint data and mismatch bits are `0b1101`. Actual downstream data is
`0bxxxx`, with `0b0000` mismatch bits because that read has no cared bits.
Status returns 3, clears returning 3, then returns 0. A cared read of unknown
data keeps status unknown and prevents a successful clear. Generated PDL and
flattened ICL preserve these results. Unknown read-route selectors and
unprovable held-storage preservation still reject. This observation route
requires a primary-only model without scan, TAP, AccessLink or clock operations.

## Modeled observations

`--model_readback` supplies actual values from the elaborated behavioral model.
It works on qualified combinational primary outputs, selectable/addressed
DataRegisters, native standalone register captures, bound TAP captures and
supported logical raw interface routes. A ScanRegister with no defined capture
source can return X. An explicit `iRead` of a selected bit records only that
bit. Write-only preparation can physically capture storage while preserving its
previous logical read history. Raw and physical reads use their emitted
comparison masks. Implicit TAP instruction comparisons follow the modeled
BSDL capture pattern.

- Use `iGetReadData TARGET [-bin|-hex|-dec]` for actual read history and
  `iGetMiscompares TARGET [-bin|-hex|-dec]` for the corresponding mask.
  A known cared mismatch produces 1, an ignored bit produces 0, and a
  cared comparison of unknown data produces X. Inspect a raw lane with
  `-chain NAME`.
- `iGetStatus` counts failed cared bits. `iGetStatus -clear` returns and
  clears a known count. If a cared comparison leaves the count unknown,
  clearing it fails and preserves that unknown state.
- Prior read histories can survive resets and invariant waits. Implicit
  preparation, raw lane fills and clock edges do not create logical history.
  Issue a new applied read to observe an updated value. If a generated
  pattern carries internal history-scope metadata, retain it for native replay.
- A native application can use an actual readback provider. The CLI's modeled
  values and explicit history assumptions are software behavior.

The default CLI mode can query an explicitly supplied history using
`iState value 9 -LastReadValue` followed by `iGetReadData value -hex`.
For a four-bit value this returns `0x9`. Aliases preserve the polarity of
data history and the bit positions of miscompare history.

For a mirrored input, `iState` and the getters use the same observable
bits. For example, with an eight-bit input `p` and an output `q` driven
by `~p`, these commands report `0xa5` and `0x5a`.

```tcl
iState p 0xa5 -LastReadValue
iNote [iGetReadData p -hex]
iNote [iGetReadData q -hex]
```

The inversion applies only to data. Miscompare flags retain their values.
A later history assignment replaces only the named bits, even if a status
query subsequently processes an older read. A new applied read replaces
the assigned history on the observed bits.

For a quick combinational check, save the `Pins` model above and run the
following program with `--model_readback`.

```tcl
iPDLLevel 1
iProcsForModule Pins
iWrite value 0x96; iApply
iRead value 0; iApply
iNote [iGetReadData value -hex]
iNote [iGetMiscompares value -bin]
iNote [iGetStatus -clear]
iNote [iGetStatus]
```

The notes are `0x96`, `0b10010110`, `4` and `0`. The expected zero
requests a comparison of every bit. For generated-PDL validation, remove the
literal result notes at their original boundaries and insert the getters
there. Replaying the existing literal notes alone only checks serialization.
[Modeled readback tests](../../../tests/src/pattern/test_modeled_readback.py)

## Current verification

For a pattern you intend to reuse, generate from source with `--debug`,
rerun the authored PDL with the associated flat ICL, then replay the generated
PDL. Keep relevant timing and replay options the same. Compare the emitted
transactions and check the actual state or captures that matter to the design.
Check nontrivial fixtures against a separate implementation, runtime provider,
RTL model or tester evidence when needed.

```sh
make pattern-generation-check pattern-generation-static-check
make pattern-netlist-check pattern-scheduler-check pattern-readback-check
make model-corpus-check
make tessent-oracle-check tessent-golden-check
```

The netlist inventory and corpus audit distinguish canonical model round-trips,
explicit unsupported declarations, and elaboration failures. Follow the
[developer verification procedures](../development.md). Syntax acceptance
serves the editor corpus. It does not establish model eligibility.

### Vendor round-trip acceptance

The directional harness checks whether Tessent re-exports an acceptable native
pattern unchanged, or native replays an acceptable Tessent export unchanged.
It compares ordered apply groups and can allow independent writes within one
group to reorder. Separately scheduled logical source patterns can use different
prerequisites. For exact pin behavior, compare capture, update and reset edges
as well as cared returns. Keep the model, BSDL, clock definitions and tool
release with each result. [Tessent directional standards](../../tests/tessent-goldens.md) ·
[Oracle procedure](../../tests/tessent-oracle.md) ·
[Reference methods](pattern-retargeting-references.md)

### Scheduling limits and measurements

The bounded fallback searches up to 32 scan horizons or 32 primary events
in applicable modes. Serial control choice and total primary input widths
are bounded at 4096 bits, with at most 256 primary input vectors. Typical
solver limits are two seconds per query and 15 seconds across an attempt.
Data routing, feedback settlement, idle edges and physical replay have
additional work limits. A limit diagnostic describes the search or replay
performed. It gives no proof the target is unreachable on hardware.

For one or two scan frames across multiple TAPs, a preliminary solver
can bypass optimization when there are no parallel pin drives or grouped
read preferences. It may try the smallest concrete routing opcode per
TAP during setup. A second query drops the opcode assumptions and asks
whether any cycle, change or unsigned load objective can improve.
Only an unsatisfiable answer proves the candidate optimal for that horizon.
Both queries have a 500 ms limit each. An inconclusive result leaves the
joint optimizer in charge. Concrete replay still checks the full schedule.
[Contended runs](../../tests/tessent-ijtag-access.md#contended-multi-tap-runs)

#### A hidden register followed by an immediate read

On two parallel TAPs sharing TCK, a scan mux can shorten the return
path while the hidden register still shifts and updates. Closing the
path on the write can then destroy data during the scans that reopen it.
For a full write to a self-capturing register followed by a read of
the same register, the scheduler can keep the path open.
Both applies remain separate. The expected read value only controls
the comparison.

This search requires independent serial inputs and storage. It checks
that the initial data path hides the target while shift and update are
enabled. It skips physical access, grouped requests, reservations
(including an unassigned `iTake`) and reset feedback. All operations
must stay in the same call and scope.

Logical PDL without STIL recording can include one stationary counted
TCK wait between the applies. The scheduler accepts a bare count or
`-tck` before or after the count. For example, `iRunLoop -tck 0x11`
produces one `iRunLoop 17 -tck` in the same position. The count must
be known, positive and fit in 64 unsigned bits. Zero, invalid counts,
multiple waits, `-time` and `-sck` leave ordinary scheduling in charge.
A later invalid operand cannot mask an earlier write failure.

**Greedy scheduling.** For a fully specified logical write to a target
of up to 256 bits without STIL, the scheduler first looks for two
through six closed one-bit selectors in series between the scan input
and the target. They must belong to the
target TAP. Before each scan, it traces the current data path. The next
selector must be visible and the following stage hidden. Setting just
that selector to one must expose the following stage. This check prevents
the scheduler from treating an ordinary data bit as a selector.

The scheduler opens one selector per frame and reloads the open selectors
on every subsequent write frame, including the target write. With separate
TMS pins, it reloads the peer instruction for padding while the active
data path is shorter than the selector count. If the peer instruction is
too short or TMS is shared, it first selects IDCODE on the peer and
reloads the target TAP's instruction. Every instruction scan retains its
capture comparison. A chain of D selectors costs D + 1 write frames,
plus one if IDCODE is needed. Each frame is solved and replayed separately.
The scheduler does not prove a minimum cost for the sequence.

**Joint search.** If the greedy trial is ineligible or fails, targets
through 128 bits can use joint search from the original state. Wider
targets return to ordinary scheduling. With separate TMS pins, joint
search tries repeated peer instruction scans for padding as selectors
open on the other TAP. When a multi-bit target feeds another shift
stage, the trial shortens this prefix one scan at a time while it
saves clocks, keeping at least one instruction scan. Only the final
proposal goes to the cost proof.
Each mixed frame uses `iApply -together` and retains its instruction
comparison. The last two write frames use data scans. With shared TMS,
the trial starts with a common instruction scan and tries IDCODE on
the peer. All phases remain common.

**Shift history.** The scheduler follows every serial source, including
hidden mux branches. A register feeding another shift input supplies
its state from the preceding tick. For multi-bit stages, the trial
combines incoming bits and known masks,
including padding, with the retained part of the capture. Terminal
stages need this calculation only at possible stopping times. One-bit
stages stay live. Only the exact stop contributes to the update.
Zero clocks or a disabled shift leave the captured value intact.

For targets of 64 through 256 bits, the greedy read preview also uses
this history. A directly named access to the open register or a frame
that writes the first selector high can try the same encoding during
ordinary logical access and generated PDL replay. Every one-bit stage
before the target must control scan routing. An active reservation
disables this trial even before the first assignment. The scheduler
solves all operations in that frame on a copy. It publishes the state, fill and
read observations only after concrete replay succeeds. Failure leaves
the original solver available with the full request.

Early selector scans can be much shorter than the full path. For a
single frame with prepared history and a maximum path of at least
64 bits, the scheduler asks whether more than 16 shifts are possible.
Only a proof that they are impossible shortens the symbolic loop. A
possible longer path or an inconclusive 100 ms query keeps the full
loop. The work budget still charges the maximum path. Concrete replay
uses the actual clock count.

The trial needs a complete dependency check and at most 16 possible
lengths at each vertex and across all outputs. Its per-frame bound is
the larger of the register count and the maximum path length plus six
overhead clocks. Both methods require this bound to be at most 511.
The joint search tries up to six write frames through 341 and up to
four from 342 through 511. This keeps signed cycle and change counts
within 12 bits. Unsigned loads retain their full width.

For the joint search, the first feasible write must take at least three
frames. Every shorter horizon must be impossible even without the read
requirement. At the first feasible horizon, the write must leave the
target ready for the next data capture. The scheduler checks cycles,
changes and unsigned load ties without the greedy assumptions. It may
split the proof by the first peer instruction choice that differs,
including a final check where all tested choices match. Every branch
must rule out improvement.

After replaying the proposed write, the scheduler checks the wait and
read on a private copy. It checks rising and falling idle edges separately
so a change that reverses on the second edge still disqualifies the wait.
It replays the requested count and requires unchanged network state and
fill. The idle simulator stops when a cycle reproduces the complete state.
The read must then succeed in one frame. Only the write takes effect.
The caller executes the real wait once before the read. If neither method
produces a verified preview, ordinary scheduling starts from the original
state.
[Counted wait measurements](../../tests/tessent-ijtag-access.md#counted-tck-waits-between-a-write-and-read) ·
[Greedy selector measurements](../../tests/tessent-ijtag-access.md#greedy-selector-scheduling) ·
[Two-TAP measurements and limits](../../tests/tessent-ijtag-access.md#extended-two-tap-lookahead) ·
[Combined selectors and sparse groups](../../tests/tessent-ijtag-access.md#combined-selectors-and-sparse-groups)

#### Primary solver state in callback-heavy models

A conservative topology index lets primary-input solving omit irrelevant,
unreferenced held callback storage from symbolic snapshots. Referenced,
resettable or reserved storage and explicit goals remain in the solve.
Concrete state and callback observation behavior stay complete.
The maintained benchmark compares a current executable with a reference
executable built with equivalent toolchain and dependencies.

```sh
python3 tests/src/pattern/benchmark_primary_callback_state.py \
  --binary build/icl-pattern-generation --parent /path/to/reference/icl-pattern-generation \
  --output build/primary-callback-state-scale --repeats 3
```

This driver exercises 64, 256 and 1024 four-bit callback targets across four
apply groups, with plain and unused-declaration controls. It checks exact
output, flat/generated replay, elapsed time and peak RSS. Its 1024-target
acceptance limits are 10 s, 256 MiB and at least twice the matched source
reference speed.

The recorded 1,024-target comparison (commit `b7ea3dc`) produced identical
patterns. Median source execution took 26.21 s for the reference and
2.61 s for the optimized solver. Peak RSS for the optimized run was
106,920 KiB on x86-64 Linux/WSL2 with GCC 16.2.1 `-O2` and Z3 4.13.3.
Use the benchmark's captured environment and artifact hashes when comparing
another build.

#### Callback and scan workload checks

Use a fresh output directory for each run. A reference binary should implement
the control workload required by the driver. A sanitized run, where applicable,
needs an ASan/UBSan generator.

| Workload | Maintained driver |
| --- | --- |
| One alias spanning 4,096 or 16,384 one-bit callback targets | [benchmark_callback_alias.py](../../../tests/src/pattern/benchmark_callback_alias.py) |
| Explicit write callbacks with actual endpoint getters | [benchmark_callback_endpoint_readback.py](../../../tests/src/pattern/benchmark_callback_endpoint_readback.py) |
| Mixed ordinary/callback groups with known caller goals | [benchmark_mixed_callback_groups.py](../../../tests/src/pattern/benchmark_mixed_callback_groups.py) |
| Mixed ordinary/callback alias bits, including wide indexed slices | [benchmark_mixed_callback_aliases.py](../../../tests/src/pattern/benchmark_mixed_callback_aliases.py) |
| Automatic downstream writes and fixed/translated callback routes | [benchmark_downstream_write_callbacks.py](../../../tests/src/pattern/benchmark_downstream_write_callbacks.py) |
| Actual primary callback observations and wide PIO | [benchmark_automatic_primary_readback.py](../../../tests/src/pattern/benchmark_automatic_primary_readback.py) |
| Disjoint named raw chains and generated-prefix histories | [benchmark_modeled_parallel_raw.py](../../../tests/src/pattern/benchmark_modeled_parallel_raw.py), [benchmark_modeled_named_prefix.py](../../../tests/src/pattern/benchmark_modeled_named_prefix.py) |
| Fixed opaque leaves and automatic path preparation | [benchmark_multiple_opaque_children.py](../../../tests/src/pattern/benchmark_multiple_opaque_children.py), [benchmark_opaque_child_preparation.py](../../../tests/src/pattern/benchmark_opaque_child_preparation.py) |
| Intermediate reset pulses from DataRegister feedback | [benchmark_feedback_reset_pulses.py](../../../tests/src/pattern/benchmark_feedback_reset_pulses.py) |

```sh
python3 tests/src/pattern/benchmark_mixed_callback_groups.py \
  --binary build/icl-pattern-generation --parent /path/to/reference/icl-pattern-generation \
  --sanitized /path/to/sanitized/icl-pattern-generation --output build/callback-groups
python3 tests/src/pattern/benchmark_mixed_callback_aliases.py \
  --binary build/icl-pattern-generation --parent /path/to/reference/icl-pattern-generation \
  --sanitized /path/to/sanitized/icl-pattern-generation --output build/callback-aliases
python3 tests/src/pattern/benchmark_automatic_primary_readback.py \
  --binary build/icl-pattern-generation --static build/icl-pattern-generation-static \
  --parent /path/to/reference/icl-pattern-generation \
  --sanitized /path/to/sanitized/icl-pattern-generation --output build/primary-readback
```

The mixed caller-group benchmark exercises 64, 256 and 1024 targets and uses
live getters in generated replay. The mixed alias benchmark adds 4,096- and
16,384-bit operands and compares wide replay and actual histories. The
matched controls distinguish endpoint, caller and callback-postcondition work.
The modeled primary matrix covers up to 32 independent eight-bit lanes
and a single 1024-bit lane. Its per-process limits are 10 s and 512 MiB,
or 256 MiB for a single wide lane. It compares modeled source, flat and
generated captures and status against checked endpoint behavior and the
matched reference's hardware operations. These representative measurements
do not set a universal performance bound.
