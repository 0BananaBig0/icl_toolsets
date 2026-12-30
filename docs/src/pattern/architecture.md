# Pattern generation internals

Use the [source map](../architecture.md#pattern-generator) to locate an implementation. For command syntax and supported inputs, see the [generator manual](pattern-generation.md) and [model limits](pattern-model-coverage.md).

Follow the [generator entry point](../../../src/pattern/icl_pattern_generation_main.cc)
to see how the two input languages meet. `Design` retains ordered ICL inputs.
The runtime uses the elaborated model to resolve PDL operations. The scheduler
checks candidate scans against concrete state before generation publishes output.

```text
ICL → ParsedDocument → Design ──┐
BSDL (when supplied) ───────────┴→ ElaborateTapNetwork → Netlist
                                                            ↓
PDL → pdl::Document → Runtime → Operation records → ScanScheduler
                                                            ↓
                                      NetworkState and TapExecution
                                                            ↓
                                      Generated PDL and optional STIL
```

The optional flat ICL comes from `SerializeIcl` on the bound netlist.
The [model audit](../../tests/src/pattern/model-verification.md#audit-the-default-model-corpus)
checks what survives serialization and reload.

| Changing | Invariants and tests |
|---|---|
| Input loading, widths and aliases | [Elaboration](#elaboration) |
| Automatic writes and observations | [Callback routing](#callback-routing) |
| Unknown bits, holds and apply boundaries | [Planning and replay](#planning-and-replay) |
| Controller edges and STIL | [Clocks and timing](#clocks-and-timing) |
| Opaque intervals and shared pins | [Raw scans](#raw-scans) |

## Elaboration

The `--skip_child_blocks` selection is matched against the CLI's ordered
`--icl` inputs. `Design::AddIcl` passes the selected read mode to the shared
parser. The top-level comment action accepts the prefix at the first Tessent
`child_block_beginning` pragma. Independently loaded modules can supply an
instance referenced by the retained prefix. The mode preserves input order,
namespace and replacement rules. Nested comments and strings stay on the
ordinary parse path, and malformed syntax in the retained prefix still fails.

### DataMux width resolution

The elaborator finalizes omitted DataMux widths after registering instance
declarations and before connecting input bindings or consumers. A shared
operand reader supplies declared widths, slice spans and sized literals.
A whole reference to another omitted-width DataMux is a dependency. The
width pass visits those dependencies iteratively and requires every fully
sized row to agree. An explicit slice supplies its span immediately, and
connection resolution still checks the indices. This allows an acyclic
bit slice of the mux itself.

The prepass charges fixed widths and a minimum of one bit per unresolved
operand before retaining dependencies. The usual aggregate expansion and
connectivity checks run on the resolved widths. Inferred vectors serialize
with explicit ranges so archived models retain their dimensions.
[Native elaboration tests](../../../tests/src/pattern/pattern_netlist_test.cc) ·
[Reference comparison](pattern-retargeting-references.md#ieee-datamux-with-omitted-width)

### Alias consumers

Alias hardware-use validation runs after resolving connections and before
restoring flattened origins. `CheckAliasConsumers` propagates immediate-child
internal-object restrictions through local wrappers with a reverse dependency
queue. PDL can use these aliases. Hardware can use aliases of child output
ports. The queue visits each alias and resolved dependency at most once.

## Callback routing

`PdlDataValue` resolves read/write enum operands from `NetlistNode::enumeration`
on the original target declaration before alias-bit mapping. It uses the shared
elaborated constants and PDL bit-sizing helper; no second enum parser or global
member-name lookup is involved. Numeric-only commands continue using `PdlNumber`.

`Runtime::Impl::WriteCallbackSource` builds automatic callback prerequisites from
resolved bit references. A `DataMux` contributes a route for each output bit
whose source reference agrees across compatible rows. The comparison covers
node, index, literal, inversion, and virtual signal. Selector resolution follows
aliases, sourced child `DataInPort` bits, and ungated `DataOutPort` bits.
For a `LogicSignal`, the bounded walk evaluates resolved operands with
`EvaluateLogic`, using X for unresolved operands. A controlling value or
known mismatch can yield a binary result despite unknown inputs. The walk
caches each wire bit before caller inversion. The runtime treats unresolved
selector bits as independently variable and caches the representative
source and the agreed bit positions per mux. A single covering code proves
coverage.
Otherwise, the bounded check subtracts compatible row codes from the
possible selector region.
A coverage hole or exhausted mux coverage budget leaves every bit to ordinary
scheduling. A source disagreement leaves the affected bit to ordinary scheduling.
The dependency walk reports a resource-limit error if it exhausts its budget.
[Downstream callback tests](../../../tests/src/pattern/test_downstream_write_callbacks.py)

When a masked write has a cared automatic bit and only Xs in the ordinary
portion of the same data register, keep the ordinary projection pending
through effect resolution. At a single inferred callback's implicit apply,
the dependent write can supply the register's fill. Both native generation
and incremental readback use the same suppression decision. An explicit
apply, read, reset or controlling state change leaves the original fill in
the ordinary queue. Held and superseded requests also preserve that fill.
[Masked callback comparison](pattern-retargeting-references.md#masked-downstream-writes-with-a-callback)

When a queued fill becomes redundant before a state assumption,
`QueuedAccesses::Assume` updates the latest surviving read and write
references for each affected bit. The readback suite checks overlapping slices,
inverted aliases, and the reference indexes after fill removal. Run
`make pattern-readback-check`. [Readback tests](../../../tests/src/pattern/pattern_readback_test.cc)

Modeled readback replays expanded ordinary writes from the callback body and
keeps abstract callback storage unknown. Verify endpoint observations with
`test_callback_endpoint_readback.py` and repeat with `--only_release_local_reset` when changing
callback replay or reset settlement. [Endpoint readback](pattern-generation.md#actual-endpoint-observations-in-write-callbacks)

For primary-write solver changes, use the callback-state benchmark to compare
source, flat, and generated PDL with the preceding executable. It exercises
callback-heavy and unused-declaration controls and records actual emitted
operations. [Primary solver benchmark](pattern-generation.md#primary-solver-state-in-callback-heavy-models)

For mixed-alias projections, run `benchmark_mixed_callback_aliases.py` with
`--binary`, `--parent`, `--sanitized`, and `--output`. The control queues
ordinary and callback accesses separately and compares emitted operations and
fresh readback getters. [Mixed-alias benchmark](../../../tests/src/pattern/benchmark_mixed_callback_aliases.py) · [Mixed-alias usage](pattern-generation.md#mixed-ordinary-and-callback-alias-bits)

## Planning and replay

### Symbolic logic and muxes

`SymbolicNetwork::Logic` represents each gate with a one-bit value and a
one-bit known mask. Gates with operands and terms up to 64 bits can use the
shared three-valued `EvaluateLogic` routine. The evaluator reads numeral bits
and masks from the current data-view cache, including numeral parts of
bit-vector concatenations, and represents unresolved bits as X. A fully
concrete evaluation or a binary result proved from partial information enters
the cache as a numeral pair. This keeps fixed gate chains compact downstream.
Unresolved results, wider expressions and virtual reset references use the
Z3 expression path. Assigning inputs invalidates derived results in both cases.
[Symbolic regression](../../../tests/src/pattern/pattern_symbolic_test.cc) · [Shared decoder benchmark](pattern-retargeting-references.md#shared-multi-input-logic)

DataMux elaboration uses direct literal selector bits to identify reachable
rows. It records a shared row when the existing bounded coverage check proves
that the reachable codes cover the selector region and all those rows use the
same ordered source references. Live and virtual reset bits remain variable.
One coverage-work allowance bounds the proofs for an elaboration. Muxes with
unproved coverage or competing sources use the ordinary selection rules.

`SymbolicNetwork::Value` uses the proved source in its dependency walk and
passes that payload to `Compute`. It checks the saved selector region and
opcodes against the current node and verifies that compatible sources still
agree. This keeps edited netlists correct without repeating coverage
subtraction. The caller's scan or data view and enable checks apply to the
payload. Elaboration and TAP assembly validate the full declared graph,
including selector and row connections. Source equality uses the same index,
polarity, literal and virtual-signal rules as callback routing.
[Identical-row comparison](pattern-retargeting-references.md#data-mux-rows-with-identical-sources)

### State and selector costs

`NetworkState::Assume` handles supported `iState` snapshots. The scheduler checks
every alias target through shared validation before committing any changes;
the TAP executor delegates to the same state method. Port assumptions use no
clock/reset processing. The scheduler reads each affected object's previous
vector once, then edits its selected bits, avoiding repeated whole-vector copies.

For wide write-only networks, `ScanScheduler::Impl::TryGreedy` first
minimizes the number of controls to drive. It passes each control's
load XOR fill to `MinimizeBits` in name order. Packing these unsigned
values most significant bit first into 32-bit objectives preserves the
lexicographic order, including when a selector spans two objectives.

During a trial scan without TAP or event scheduling, the planner can keep
a visible selector at its fill when every bit is known and the current
value matches. If the targets are already on the active path, it tries
this shortcut only for a single path with independent ScanRegister holds,
inactive constant or absent resets, and no client controls or shared input
paths. A held output or a derived reset can couple selector choices.
Explicit final writes remain free to change selectors. If the trial hits a
schedule limit, the planner retries without fixing the selectors. Raw
preparation keeps its own route checks. A failed trial leaves live state
untouched and a missing schedule can fall back to joint solving.
[Dependency tests](../../../tests/src/pattern/test_dependency_scheduling.py) ·
[Measurement procedure](pattern-retargeting-references.md#sparse-writes-to-a-wide-scan-network)

### Reservation and capture conflicts

In [`ScanScheduler::Impl::Solve`](../../../src/pattern/pattern_scheduler.cc),
`DesiredPreserved` accounts for explicit assignments and end goals. The
outer solve then checks two conditions before bounded search. Keeping
these checks outside instruction preparation lets a failed preparation
attempt fall back to joint planning.

- `CheckReservedGoals` compares the normalized write goals with the
  remaining holds bit by bit. Two different known values on the same
  bit give a conflict. A masked goal or an unprotected bit leaves a
  choice. A same-value write still requires its update.
- `CheckCaptureReset` checks a pending TAP read whose capture source is
  the same register. If the original source bit and its reset value are
  known and differ, it asks whether any bound interface can select the
  register without definitely asserting reset. Storage and external
  inputs remain free. Rejection requires proof that selection is possible
  and that every selection asserts reset. Each solver check has a 100 ms
  timeout. An inconclusive check allows planning to continue.

`ScanScheduler::Apply` buffers observations until commit. A rejected
request leaves the previous observation available for a retry.

### Extended scans for hidden registers

`SelectScan` normally uses the longest selected output path. `SerialPins`
pads shorter lanes with leading zeros. A bypass mux can hide a register
that still shifts and updates. Adding another transaction cannot prevent
a destructive first update.

For [eligible logical applies](pattern-generation.md#hidden-serial-storage-events),
`MaximumScanLength` computes the event-work bound and the largest input
depth through each protected, unrequested ScanRegister in one graph
traversal. A long inactive IDCODE path need not set the shift count.
After an unsatisfiable ordinary frame, `Solve` can try up to four distinct
depths, deepest first. The longest selected peer route can
raise this minimum, including a route through several registers.
The one-frame attempt in `TryGreedy` uses the same candidates before
spending its budget on prerequisites.

When an opaque child makes the structural history too large, a scalar
parent can still use one frame. The current route bounds an ordinary
scan. A projected length can extend it to protect hidden parent bits.
The solver bounds the clocks and excludes child selection, capture,
shift and update throughout that frame. The work estimate still counts
all storage. A mux that bypasses the child cannot by itself prove that
the child's clocked storage is idle.

Before trying full depths, `CandidateLengths` projects multiple masks
onto a candidate shift count. After `k` shifts, the last `N-k` stages
of an `N`-bit chain contain its captured prefix. Each cared bit must
match a surviving known value or agree with all other demands on the
same input and tick, accounting for inversions. The first promising
length goes to `ScanEvents`, which checks the actual enables, routing,
resets and updates. The heuristic has a work bound. A miss leaves the
existing depth alternatives available. For a mixed apply, the extended
attempt can also include one parallel frame in either order.

On a direct TAP the scheduler charges the selected path after tracing
it. A closed instrument may need an IR write followed by a selector
update. `ReplayPrerequisites` rechecks visibility on the trial state
after each batch. The 32-frame horizon bounds each solver call. The
greedy batches share the scheduling time budget and must make progress.

`FixedShiftChain` recognizes a single noninverted data chain with
invariant clocks, phase controls and selection. A visible prefix can
bypass a suffix that still shifts. `ExtendFixedShift` indexes the cared
positions once and drops overwritten positions as the candidate length
increases. A surviving bit must match a known capture. A single held
bit behind a fully loaded prefix takes linear work in the chain width.
For long runs of successful comparisons, `FixedOverlap` switches to
two packed mismatch masks over the reversed capture. A cared bit at
position j tests 64 consecutive shift counts k against capture[j − k].
Padding permits k > j because the input overwrites that bit. Unknown
capture bits reject both binary values. The first surviving length is
the shortest for this chain. Index construction and word comparisons
share the existing work limit.

For eligible wide writes, the first
and last shift clocks run through the normal TAP controller.
`TapExecution::ShiftData` replaces the intervening Shift-DR loops by
slicing the reversed SI stream followed by the old shift bits. No
intermediate comparison is allowed. STIL still records each clock.
The guard charges the boundary clocks, materialized bits and vectors.
An intermediate output with an enable requires per-tick replay. Cached
plans also replay each edge, so the scheduler stores a plan only if
each step fits the per-tick work limit.

`Frame::extended_inputs` contains one symbolic stream per physical input,
with bit zero shifted first. At least one hidden protected register must
shift and update. The longest visible lane can already provide enough
clocks if the shorter lane uses its leading ticks for hidden data.
`Replay` checks visible suffixes and replays the entire stream on trial
state. Capture comparisons start at their actual outgoing positions.
Additional outgoing ticks are masked.

[`ScanStep::extended_holds`](../../../src/pattern/pattern_scheduler.h)
carries the masks used to choose the scan length to the
[generator](../../../src/pattern/icl_pattern_generation_main.cc).
An idle peer can affect the choice of length, so replay keeps its hold.
`Generate` tracks output positions per assigned physical bit. Indexed
and aliased assumptions can establish different bits at different points.
A raw refresh keeps the original assignment position. Adjacent bits
with the same origin and last use share a take and release. When one
interval ends where another starts, the release precedes the next take.
See the [replay checks](../../tests/src/pattern/model-verification.md#reserved-scan-scheduling).

### Apply boundaries

The primary and mixed scan/parallel schedulers serialize `iApplyEndState`
overrides from concrete replay state. A parallel comparison-only frame in a plain
`iApply` carries the logical write for a known held DataRegister value when
its controllers require no scan update and any local reset is inactive.
This preserves the boundary before restoration on replay.

For a scan-driven DataRegister, an explicit held-value write requires a
controller update under IEEE 1687-2014 §7.9.14(a). When a parallel comparison
holds an override immediately before the final update of the same apply,
the scheduler marks the comparison with `ScanStep::defer_apply`. The PDL
writer emits the apply after the update. An existing `-together` group can
include the comparison when it adds no writes. If a pin restores the default
before a separate scan, group the pin drive with the comparison and keep
the scan separate. A single intervening drive
of pins independent of the DataRegister network can share the group with
a final plain scan. Preserve the pin values and omit intermediate override
writes in that case. Concrete replay still samples the comparison before
the update and retains each step's TAP vectors.
Check byte-identical source, flat and generated replay, modeled comparison
status, explicit repeated writes and reset releases with the
[end-state tests](../../../tests/src/pattern/test_apply_end_state.py).

## Clocks and timing

### Idle cycles and reset history

Registers model ports, state, behavior and connections to other components;
they are not expanded into internal flip-flop/gate netlists. The scheduler uses
runtime interface membership and must replay candidate scans before committing
state. `iApply -together` adds a shared update-cycle constraint; replay must
confirm actual updates, not merely matching final values (a held reset may
already provide those values). Prerequisite scans and read observations retain
their own ordering. TCK idle replay uses the same native event engine and
commits state only after successful completion. Fixed-point detection compares
all network storage, driven inputs and reset state at complete cycles in known
Run-Test/Idle; the output count is never shortened.
Native state records known reset assertions through each propagation pass, so
idle replay clears fill even when a reset pulse ends within the same cycle.
For single-TAP STIL output, idle replay records the first cycle's pin values
after driving TMS and TDI and before the rising edge. The same external pulse
repeats while the scheduler checks internal state and reservations. The exporter
selects the TCK timeplate before the `Loop`. For counts above the signed
32-bit STIL reader guarantee, nested loops and a remainder preserve the full
PDL count. The file size stays bounded by a few copies of the captured vector
even at the maximum 64-bit count. [IEEE 1450-1999 §§6.12 and 22.6](https://roos.com/roos/documentation.nsf/7c1245d5147b542c88257ead000c5462/92102f712ce51df48825783800832332/%24FILE/ieee1450.pdf#page=68)
The CLI appends the vector after replay succeeds and stages both outputs only
after the whole program validates. The board-TAP regression checks the pulse
count, overrides, flat replay and output preservation. The modeled raw-scan
regression also exercises ordinary counted waits between fully modeled scans.

On standalone scan chains, `IdleRegisterClocks` admits a derived edge
only for receivers with fixed scan controls and stable capture sources.
The held-register proof resolves ordinary data connections to reset-free
update storage with one interface and literal-zero update enable. It
caches eligibility by register while qualifying the topology. The generated
clock still captures on its rising edge and commits on its falling edge.
The same plan records scalar root reset sources by traversing reset-port
connections and accumulating their polarity. `Idle` checks their normalized
levels before the wait. Only the root TCK drivers change during the wait, so
these reset inputs stay inactive across the entire replay.
[Standalone replay tests](../../../tests/src/pattern/test_modeled_scan_readback.py)

### Stationary and active clock waits

For STIL elapsed waits, `SystemClocks::CheckTimeWait` checks clock fanout,
reservations, and both phases of the stationary TAP model. The scheduler
then snapshots the current driven pins. The exporter uses the default
tester timeplate with all TCKs low and TDO comparisons masked. Decimal time
conversion rounds up exactly before using the same bounded loop serializer
as counted waits. The raw-scan regression checks a cared read after the wait
and replays the generated PDL on flat ICL. [Board-TAP tests](../../../tests/src/pattern/test_raw_board_tap.py)

Physical PDL replay also accepts stationary elapsed waits without STIL.
`CheckTimeWait` proves that the wait leaves the modeled TAP state invariant
before execution continues. The modeled readback path retains prior
observations and counts through the same check.
[Physical readback regression](../../../tests/src/pattern/test_modeled_raw_readback.py)

On a standalone client, `Runtime` checks the supplied period's clock
topology once with `SystemClocks::CheckStandaloneTck`. The check reuses
the clock fanout analysis and checks every scalar forwarding path. A mux
may gate or invert a child clock. The counted idle replay samples each
child clock before and after both root edges. After Tcl argument
expansion and pending-access validation, `ElapsedWaitCycles` rounds each
duration up using decimal arithmetic. Record the counted operation before
merged scheduling, modeled readback and generation consume it. This also
lets opaque queues apply the same length and fill checks as for a counted
wait. Source positions still identify the original command. Pass the same
period into the verification runtime when rewriting local reset sources.
[Standalone client regression](../../../tests/src/pattern/test_client_scan_controls.py) ·
[Comparison and scale test](pattern-retargeting-references.md#standalone-client-elapsed-waits)

On a bound TAP with `--active_tck_period`, `SystemClocks::WaitActiveTck` checks the
initialized root route and clock fanout, rounds the duration up to an
exact count, and replays it through `ScanScheduler::Idle`. Pattern
generation and modeled readback share this method. Physical mode commits
the updated scan fill and STIL records the same pulses using the matched
timeplate. The logical, physical and local-reset tests exercise the
recorded counts, register state and output rollback.
[Modeled TAP regression](../../../tests/src/pattern/test_modeled_tap_readback.py)

Independent TAP groups with separate root TCKs use the same counted-idle
path. `TapExecution::CheckClockIsolation` checks for cross-clock data, control
and reset dependencies using the proof shared with STIL retiming. The
scheduler verifies a distinct return and clock per member, storage ownership,
clock levels, and idle state. When the clock profiles differ only within
the common period, `TapStil` writes one waveform table with the configured
edges per clock. Only qualified idle vectors select it. The isolation proof
lets the counted state replay preserve exact results at any such edge offsets.
[TAP group rotation and reservation tests](../../../tests/src/pattern/test_multiple_tap_scheduling.py)

### STIL and cascaded TAPs

STIL lifecycle checkpoints use the same TAP scheduler and timeplates as final
generation. They track routing bits, explicit writes, and held resources to
build the cleanup operations. Final replay appends the vectors once, in source
order across sets and registered procedures. Physical cleanup groups writes
by the owning TAP, with data applies before instruction applies.
[Pattern-set tests](../../../tests/src/pattern/test_pattern_sets.py)

For a serial TAP cascade, the bound topology identifies the upstream
prefix for each exposed return. `ReplayTapStep` captures vectors from that
prefix. `TapStil` declares shared tester inputs once by role and skips
internal TDO links. Timeplate selection checks only the clocks each vector
pulses, so a parked peer can have a different period. For a named raw scan
with distinct active timeplates, `TapStil::CascadeTiming` builds one
common-period schedule. It checks each serial sampling window and the
selected return strobe. `ReplayTapStep` runs the schedule beside the
simultaneous baseline. It checks reservations independently and requires
the complete `TapExecution` states, including latches and event histories,
to agree after each cycle. The existing event-work budget bounds the
additional phases. Grouped applies retain simultaneous Update timing.
[Board-TAP tests](../../../tests/src/pattern/test_raw_board_tap.py)

## Raw scans

The raw-history backlog regression applies two equal-width scans before any
getter. It checks the latest return and mask, the accumulated status, and
status clearing on source and flat ICL. Replaying the generated PDL must
reproduce the output byte for byte.
[Raw readback tests](../../../tests/src/pattern/test_modeled_raw_readback.py)

### Opaque roots and children

`ExpandOpaqueChild` can follow a modeled scalar `DataOutPort` on an opaque
child's `SelectPort` path. It traces the `Source` connections to the held
selector and checks the matching bypass conditions. Unrelated data outputs
continue through the ordinary PIO path. The return-use check keeps the opaque
serial bits on the scan route and private storage out of exported ICL.

For scalar one-hot returns, `ExpandOpaqueChild` follows each port arm in
both the reverse scan walk and the forward check for uses of private data.
It treats a traversed scan output's `Enable` as a required high value,
resolving inversion and forwarding to the held selector. Check selection
on the edge from the opaque output to its input. This includes the leaf's
own enable before a bypass that shares the input can join the path.
The proof handles 64 selectors per pass and keeps only conditions
common to all paths at a join. `RawRoute` still checks the actual enables
on each apply. Exercise direct, nested and inverted outputs, unequal
widths in serial calls, reservations and ambiguous selections with the
[opaque route regressions](../../../tests/src/pattern/test_dynamic_opaque_routes.py).
The [opaque unit test](../../../tests/src/pattern/pattern_opaque_test.cc)
also connects a one-hot return directly to a capture input in the
elaborated netlist to check that private shift data cannot leak.

`LowerOpaqueScans` handles standalone opaque root programs containing
`iScan`. Programs without a scan use the general wait path.
`DescribeOpaqueScans` records whether the common client interface
has a direct TCK. `LowerOpaqueScans` and modeled
readback both use `OpaqueScanQueue::IdleCycles` to reject pending scans
and validate the count with `PdlCycleCount`. Emit one logical wait
per command. The queue has no modeled clock-driven storage, so the wait
cost is independent of the cycle count. It leaves every chain's fill,
length and requested history unchanged. The readback path returns before
accessing the native scheduler, which is absent for these roots.
Check [per-chain fills](../../../tests/src/pattern/test_opaque_parallel_scan.py)
and [serial call histories](../../../tests/src/pattern/test_opaque_root_serial_merges.py).

Counted `iRunLoop` commands use `TckIdleCount` in generation and modeled
readback. For an opaque child, `ScanScheduler::Idle` requires a logical
client clock, validates public reservations and checks `CheckRawResets`
and `RawChain` before replay. `RawTemplate` traces the clock and scan
enables to their root pins. With capture, shift and update low, no
interval consumes a fill. Keep the opaque queues untouched while
`ClientIdleCycle` checks the held resources on both edges. The existing
fixed-point check stops replay once the network state repeats.
Exercise [stable and unknown lengths](../../../tests/src/pattern/test_multiple_opaque_children.py),
[serial waits](../../../tests/src/pattern/test_opaque_serial_merges.py) and
[readback across long waits](../../../tests/src/pattern/test_opaque_child_raw.py).

### One-hot returns and shared inputs

The modeled root raw path qualifies scalar `OneHotScanGroup` returns with
two or more distinct scan output ports with explicit Enables. `RawTemplate`
traces the Enables to held terminals. `RawRoute` checks the contributors for
one known active output and records its original branch index and enabled
outputs. It reads each held register once per route, even when Enables share
the register or its forwarding path.
`RawSegmentFor` uses those selections to locate child offsets and checks
that an enabled child return belongs to the active root path. Scan controls and
point-in-time raw history checks then run on the same concrete state.
`Port ~child.so` carries inversion in the selected bit reference. The root
walk accumulates that inversion, and `RawSegmentFor` translates the child
payload and comparison into the physical root coordinates. The stored child
history applies the same projection to recover the local return polarity.
For nested groups, `RawTemplate` resolves each contributor through scan
ports and aliases to a subgroup or an enabled output. It stops at an
explicit Enable. `RawRoute` memoizes activity per subgroup in the current
snapshot and distinguishes a zero-hot subgroup from an unresolved group
on the traversal stack. Only groups on the selected serial path enter
the metadata used by `RawSegmentFor`. This keeps inactive subgroup choices
out of child replay and history.
[Root raw regressions](../../../tests/src/pattern/test_modeled_root_scan.py)

Independent TAPs with a shared root TDI use the same targeted raw replay.
`CheckIndependentChains` checks the declared input of each lane before
letting their paths converge at the tester pin. The isolation check
validates exclusive storage ownership, peer TCK and scan controls, and
direct reset ancestry with the bound reset polarity. It also qualifies
shared TMS for STIL. Copies of the scheduler retain the exporter when
validating this topology. Both raw apply APIs enforce a single request
on the qualified shared-input paths. The STIL exporter records each shared
drive once and uses the active controller's timeplate.

For logical accesses, `SharedApply` separates restoration on idle owners
from explicit targets. It tries a compatible common update first. If a
default conflicts on TDI, a trial can restore the idle owner and then
recompute the entire explicit group. `SharedAccess` filters
opcodes against held bits and compares the final shifts retained by
each IR. If the encodings differ, the trial can prepare each TAP
separately. For a hidden write, a visible selector can expose the target
or extend the visible path along the target's input chain. Opcode
preview and setup both try single visible bits in path order, literal
mux codes and pairs of control bits. A permitted active opcode that
can expose a hidden target can save an implicit IR scan. Explicit IR
requests and cheaper common preparation still take precedence.
The scheduler retraces after every
real update. A repeated gate, unknown selection or
premature known change to grouped data blocks that trial.

Equal-timeplate groups use the common input constraints. For a subset
of direct registers, `ReplayTapStep` pulses only the participating
clocks. The scheduler checks the sampled update events and compares
the idle owners' shift and update storage with their earlier values.
For fixed paths, `SharedPathLoads` fills every register on an active
lane. `SharedPathStream` concatenates the loads from TDO toward TDI,
accounting for each register's input polarity. For coincident shifts,
each shorter lane must match the suffix of the longest stream.
`SharedSubset` compares each register at its offset from TDO with its
own output polarity. It masks unrequested and trailing samples.

If a required group fails this suffix check on isolated fixed paths,
`PlanSharedShifts` chooses the next bit of the longest remaining
stream. Ties favor the bit that advances more lanes, then lane order.
Every matching lane shifts. For L lanes and S slots the planner uses
O(L × S) time and space. The shared work counter covers unsuccessful
trials too. Replay checks the event budget against the expanded frame.

When the greedy frame exceeds that budget, a fixed write group can
try `ShortestSharedDrive`. It selects the first lane and the first
lane with a different stream in physical order. For streams of lengths
m and n the table gives the shortest common supersequence length for
each pair of suffixes. Equal heads advance both lanes. Different heads
advance the lane with the shorter continuation, with ties going to the
first lane.

Each lane takes the earliest available slot matching its next bit.
If all streams finish, the drive is shortest for the group because
every valid drive must also contain both selected streams. If any
stream falls short, the retry stops at the work limit. Another drive
could still fit. For L lanes and S retry slots, the table and clock
masks take O(m × n + L × S) time and space. All cells and mask bits
must fit the remaining shared work allowance. The original deadline
and replay event limit still apply. Reads and retries after a solver
miss skip this search.

For two TAPs with the same timing, `SharedAccess` can check an
already-open selector before calling the solver. Both paths must be
direct and noninverted, with known selectors and direct writes to all
data registers on the paths. `ResolveScanTargets` starts each targeted
word with controlling fill and overlays the binary bits from successive
writes. `SharedPathLoads` requires the resulting word to be binary.
As in `Solve`, the entire resolved word must match at the joint update.
The check excludes reservations, overrides and end states.

The current selector controls capture and shift. An explicitly written
selector can change at the common update. A compatible suffix allows
both clocks to pulse throughout. Otherwise `RequiredSuffixConflict`
compares the required bits at equal distances from the end of each
stream. It ignores unrequested selector positions. A conflict between
two required bits proves that coincident clocks cannot load both
words, so the fixed-path planners can schedule the pulses. Replay
checks the sampled updates and resulting values against each load,
rejects resets and checks the scan deadline before committing state.

If the check is inconclusive or setup is needed, the scheduler retains
the coincident solver. Only a conclusive one-frame failure
(`CoincidentMiss`) permits a subsequent retry with independent shift
clocks. A solver timeout, an inconclusive extension or a failed setup
cannot authorize that retry. The scheduler retraces
both paths and requires direct, noninverted shift connections and
known instructions. It loads explicit goals, retains other known
selector values and uses ordinary fill for transit data.

`SharedHiddenHold` traces from a partially or fully reserved register to the input.
The path must match the visible chain with exactly that register
added at the TDO end. `SharedSubset` checks every reserved bit against
storage and prepends the entire hidden word to the visible loads.
Only unreserved data bits may be unknown. For each such position,
`PlanSharedShifts` takes the next bit from the other TAP, or zero if
that TAP has finished or also has a free bit. A register that controls
selection still requires a fully known word. Replay checks both the
sampled update and final storage against the completed word.
Only the original mask goes into `extended_holds`, so regenerated PDL
keeps the requested bits reserved. The hidden update leaves controlling
fill alone.
Path traversal, stream widths and expanded slots share the 1,048,576
work limit, and the retry uses the original scan deadline.

Each `ScanLane` records the shared drive and a `shift_enable` mask.
An empty mask clocks every slot. Only a local pulse advances the
read cursor. A waiting lane has TCK low and its TDO compare masked.
TMS goes high on that lane's final shift. The lane waits in Exit1-DR
until all participants can enter Update-DR together.

One joint data scan saves a frame per
additional participant with the same instruction setup. Independent
writes can also run as targeted scans in lane order or its reverse.

`ScheduleSharedGroups` handles dependent accesses on fixed data paths.
`TrySharedOrder` merges overlapping capture groups separately from
update groups. It keeps requests on each physical path together and
projects all loads, including transit fill. It chooses the first group
that preserves every unsampled capture bit outside the group. After
replay it checks the actual state before scheduling the next group.
When no group qualifies, it tries compatible batches in descending
order of membership. A whole capture group can also shift unchanged
fill before the writes.

If a later dependency blocks that order, the scheduler retries an
earlier choice from the original state. It records decision indices
and the number of steps before a blocked group. Rebuilding that prefix
bounds memory at the cost of repeated work. The retries share a deadline
and work counter. Once all requested bits have been sampled, the search
skips permutations of disjoint writes. After ordinary orders and
unchanged fill fail, the scheduler can replay a blocked order. It keeps
the earlier reads and writes intact and enables independent shifts
starting at the conflicting group.
Explicit simultaneous writes and protected reads stay indivisible.
The scheduler buffers observations until the whole trial succeeds.
It can postpone idle owners' defaults until all readers finish. In
that case the last visible data step emits the original logical targets
and resolved bits in one apply. This retains alias membership and keeps
an independent reader's physical fill out of a required joint write.

For an isolated read, instruction setup must preserve the capture source
on each requested bit. The trial retains setup and read observations
until the complete transaction succeeds. When a peer default would
change the requested capture, the scheduler tries the read first.
When cleanup follows a read or would restore a second pending default
too early, it stays implicit in generated PDL. The logical access
regenerates those clocks exactly once. The read also infers fill for
other registers along the path, keeping them out of the request.

An explicit instruction apply can trigger an instrument's pending
`iApplyEndState` restoration. In that case `ScanStep::implicit_setup`
keeps the instruction clocks and capture checks in the physical scan,
and the PDL writer lets the following access infer that setup on replay.
For independent data writes, `defer_apply` keeps a pending override
inside its original transaction until the other owner has updated.
[Board-TAP tests](../../../tests/src/pattern/test_raw_board_tap.py)

See [model verification](../../tests/src/pattern/model-verification.md) for the corpus audit and independent replay procedures.
