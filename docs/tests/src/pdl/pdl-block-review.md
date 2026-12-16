# PDL block conformance — IEEE 1687-2014

PDL's static frontend follows IEEE 1687-2014 Clauses 7–8. Use the
[independent syntax checks](pdl-syntax-oracles.md) alongside the block cases.
Hardware retargeting and runtime PDL execution are covered by the
[pattern-generator guide](../../../src/pattern/pattern-generation.md).

## Literal level-1 commands

S02 covers the argument lists Tcl can expand during parsing. For example,
after a level-1 header, `iWrite {*}{r(0) 2}` supplies the same one-bit
target and oversized value as `iWrite r(0) 2`. Strict mode checks both and
keeps the original source positions. The formatter preserves the expanded
spelling. A real expansion such as `{*}$args` still has an unknown length.
This does not allow argument expansion in the initial header or in level 0.

T11 covers literal expansions with line continuations inside braces or
double quotes. After a level-1 header, the following command supplies
the three arguments `0`, `-version` and `STD_1687_2014`, so the next command
must obey level 0 (§§7.6(k) and 7.9.3, pp. 153 and 159).

```tcl
iPDLLevel {*}{0\
  -version STD_1687_2014}
```

Strict mode asks Tcl to parse the grouped list again with whitespace in
the continuation spans. The original source supplies the element values
and diagnostic positions. Substitutions such as `{*}"$args"` remain dynamic.

S03 applies the existing procedure checks to a level-1 stream consisting
of literal declarations and straight-line basic actions. For example,
a helper containing `iWrite r 0` leaves work pending when it returns.
A caller must apply it before `iRunLoop` under §7.9.17(e), p. 176.
A merged call cannot return with that pending write under §7.9.18(f),
p. 177. A top-level `iReset` lacks the required procedure context
under §7.9.9(b), p. 164, even with a dynamic argument list.

In a stream of declarations, a level-1 caller can name a helper declared
later. The last definition determines the argument count (§7.9.5, pp.
160–161). The parser checks the count after reading a forward definition
and defers the queue and clock effects of those calls. A hierarchical call
such as `iCall u.h` may supply clocks to `h` through instance `u`. Until
ICL identifies that instance's module, a matching procedure in the same
PDL namespace may inherit its clock. Unrelated names remain independent.

Tcl control flow, substitutions, additional level changes and Tcl-only
argument forms such as lists keep the level-1 effects unresolved. The
parser never evaluates Tcl or checks the actual hardware state. See
[the paired examples](../ieee1687-review.md#additional-parser-checks)
and [the clause inventory](../ieee1687-rules.md).

## Strict checks

The table below describes the compatibility baseline. See the
[clause inventory](../../../../tests/cases/ieee1687/rules.csv) for both
modes. Strict checks cover all 24 command forms. They require a versioned
header, portable options and a resource for `iTake`. Static level-0 checks
cover prior definitions and formal counts (§7.9.8), call effects at
`iRunLoop` (§7.9.17) and pending operations and resets at `iMerge` (§7.9.18).
An ordinary helper may return pending work for its caller to apply.
Uppercase prefixes remain legal under §7.8. The special treatment of malformed
`iNote` arguments also applies in strict mode. Tessent Shell Reference
2023.4 topics `iPDLLevel` and `iTake` inform the compatibility choices.
A fixture accepted by either mode supplies no evidence of execution on a tool.

Both modes derive the width of an explicit numeric slice from the difference
between its literal endpoints. Decimal, binary and hexadecimal endpoints can
exceed 64 bits. Significant overflow in `iRead`, `iWrite` or `iState` is an
error. Strict level 0 also compares static clock indices by value across
radices and delimiter styles. See [W04 and W05](../ieee1687-review.md#wide-values-and-indices).
The [B04, B05, B07 and B08 cases](../ieee1687-review.md#parameter-overrides-and-procedure-arguments)
extend these checks across local level-0 calls. The parser checks known
operand types, resolves literal defaults and forwards positional arguments.
It rejects a value that drops a set bit after substitution. One index always
selects one bit. Dynamic range widths and object widths requiring ICL binding
remain unresolved.

The [H06, H07, H10 and H15 cases](../ieee1687-review.md#direct-sources-and-pdl-syntax)
cover level-0 comment line endings and equal index arguments. Strict
mode requires an unescaped LF or CRLF even for the final comment in a
procedure. A continued comment can end on the next empty line. Formatting
must preserve the command after that line in both modes. An even number
of backslashes leaves the line ending intact. The range `r[$i:$i]`
selects one bit even when the value of the index is still unknown.
See [remaining PDL checks](../ieee1687-remaining.md#pdl) for dynamic calls,
object binding and runtime state.

The [G06 and G08 cases](../ieee1687-review.md#groups-and-clocks) cover
clock arguments in strict level 0. When a procedure declares `iClock $c`,
a call with `clk[1]` can supply a later `iRunLoop 1 -sck clk(0x1)`. Reversing
the commands leaves the use unsatisfied. The parser retains the order of
symbolic clock operands and the literal declarations and uses between them.
It resolves operands at each known call, keeping the prefix at the point of
use. A default containing an external parameter cannot capture a caller's
formal. An unknown index leaves open only matches on the same port.

Each clock has a distinct path ID. The parser shares unchanged parts of
the clock tree across calls. It tracks distinct paths, which can outnumber
source bytes when many arguments are combined with many prefixes.

### Level-0 operands and clocks

Run `python3 tests/src/test_ieee1687.py --build build --group U01`,
substituting U02 through U05 for the other groups. The
[rule summary](../ieee1687-review.md#level-0-operands-and-clocks)
lists the clauses and the number of strict errors in each group.

**U01 and U04** check whether both ends of a range refer to the same
module parameter. In this example the two defaults select a single bit
for every possible value of `P`. The call would discard a set bit.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc load {{high $P} {low $P}} { iWrite r($high:$low) 2; }
iProc main {} { iCall load; }
```

Calling `iCall load 1 0` instead selects two bits. If the defaults use
different parameters, the checker needs their values to decide the
width. A module parameter keeps its identity through a helper with a
same-named argument. Verifying the separate name restriction in §7.9.5(c)
requires the parameter declarations in the bound ICL module.

**U02** tests the first substitution in a direct self-call against the complete
procedure's operand requirements. For example, `iProc f {n} { iScan S $n -si 2; iCall f 1; }`
supplies a length of one for a two-bit payload. This also works when
the operand appears later in the body. [M01–M06](#direct-self-calls)
extend these checks to repeated substitutions and procedure entry.

**U03 and U05** check §7.9.17(g) in command order. An earlier
`iClock u.clk($i)` could supply `u.clk(1)`. It cannot supply
`v.clk(1)`. Likewise, after `iPrefix u`, the declaration `iClock $c`
can select a clock under `u`. A subsequent `iPrefix -` does not widen the
scope of that declaration. Even a symbolic `-sck` operand requires a
possible earlier declaration. The parser defers matches that depend on
the actual index or a dynamic call.

For repeated setups, run
`python3 tests/src/pdl/benchmark_pdl.py --shared-clocks --sizes 300 600 1200 2400 --repeat 3`.
At size N, two procedures each declare N indexed clocks. N entry points
call the first procedure, declare a symbolic selection of the other port
and use that port's bit zero. The parser reuses the most recent match or
combined set per scope only while the incoming clock tree is unchanged.

### Distinct clock paths

IEEE Std 1687-2014 §7.9.17(g), p. 176, requires an earlier `iClock`
for the port used by `iRunLoop -sck`. One substituted argument names
one path in a given invocation (§§7.6(b), 7.7 and 7.9.8(h), pp. 152,
155 and 163). In this example no value of `c` covers both loops.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc f {c} {
  iClock $c
  iRunLoop 1 -sck a
  iRunLoop 1 -sck b
}
```

**M07** counts distinct literal paths still needing declarations at
each step of the call sequence. Reusing `a` in the second loop works.
A caller can also declare `a` and then call `f` with `b`. Declaring
`a` after the loops leaves the earlier use unresolved.

**M08** checks which paths fall outside every earlier scoped declaration.
Adding `iClock u.clk($i)` to the example with an additional argument
`i` cannot cover either `a` or `b`. Changing the second loop to use
`u.clk(0)` leaves a possible match when `i` is zero and `c` is `a`.

**M09** checks the last component of each path, including the index.
Declaring `iClock $c` both at the root and under `iPrefix u` can supply
`a` and `u.a` when `c` is `a`. It cannot supply `a` and `u.b` together.
Equivalent index spellings such as `a(1)` and `u.a[0b1]` share the same
terminal name.

**M10** checks the reported position. When `iClock u.a($i)` precedes
loops on `u.a(0)` and `b`, strict mode points to `b`. The first loop
has a possible declaration, while the second has none.

**M11** checks what a loop implies about a clock argument. In this
example the first loop requires `y` to be `a`. The declaration of
`$x` under `u` cannot supply the root clock `b`, so the second loop
fails in strict mode.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc f {x y} {
  iPrefix u
  iClock $y
  iRunLoop 1 -sck a
  iClock $x
  iPrefix -
  iClock $y
  iRunLoop 1 -sck b
}
```

Moving `iClock $x` ahead of the first loop allows `x = a` and
`y = b`. An earlier literal declaration of `u.a` also leaves `y`
free. A later declaration cannot change the first loop's requirement.
Forwarding an argument through a helper preserves the requirement
within that call chain. Separate entry points can choose different values.

The order of the loops matters. With `$x` declared at the root and
`$y` under `u`, a loop on `a` requires `x = a`. A subsequent loop on
`u.b` must then use `y = b`. This holds when the second loop is in a
helper defined before its caller. Adding a declaration for an unrelated
clock leaves the result unchanged.

**M12** checks whether the alternatives available at first use can
cover enough paths. Declare `$x` at the root and under `u`, and
`$y` only under `v`. A loop on `u.b` needs `x = u.b` or `x = b`.
Neither value can supply `u.a`. Moving the declaration of `$y` to
the root before the second loop allows `y = u.a`.

For each distinct path, the parser keeps up to 16 pairs of argument
and relative path. If a use has more choices, the parser leaves that
use out of this calculation and still applies M07–M11. A later loop
can fix an argument's value. The parser removes incompatible choices
and counts paths already covered by a fixed value only once.

For each remaining argument, count how many paths its most useful
single value could cover. For example, `x = a` can supply both `a`
and `u.a` if both declarations precede the uses. Add these counts
across arguments. If the sum falls short, some loop lacks a clock.
Two arguments can cover the same path, so a sufficient sum alone
does not establish that all the loops can run.

**M13** checks how much coverage each choice would give up. Declare
both `$x` and `$y` at the root and under `u`. Consider loops on
`a`, `u.a`, `u.u.a` and `v.a`. Each argument can cover two paths.
For instance, the value `a` covers the first two. But supplying
`v.a` requires one argument to cover only that path. The other
argument cannot cover the three remaining paths. Strict mode points
to `v.a`. Removing the loop on `u.u.a` allows `x = a` and `y = v.a`.

For each choice, compare the number of paths it covers with the
best count for that argument. The difference must fit within the
spare coverage from M12. A choice that uses all the spare coverage
is still possible. If only one choice survives, its argument cannot
also take a different required value. If several surviving choices
all need the same relative path, at least one argument must take
that value. Count distinct required values across the loops.

**M14** checks whether the choices work together. Declare `$x`, `$y`
and `$z` at the root and under `u`. Loops on `a`, `u.a`, `u.u.a` and
`b` can use the values `a`, `u.a` and `b`. A fifth loop on `v.a`
forces the three root values to be `a`, `b` and `v.a`. None can supply
`u.u.a`, so strict mode points to `v.a`. Changing the fifth loop to
`u.b` works with the original values.

M14 originally considered the first 12 unresolved paths in call
order. If each can use a different argument, they can all be
supplied. Otherwise, for each argument, group the
paths it could supply at first use by relative value. Combine each
group only with path sets from earlier arguments. This keeps one
value per argument and at most 4,096 distinct sets. If no set covers
all the paths, report the first use after the longest prefix that
one set covers.

**M15** keeps unrelated loops from using up those 12 places. In
`M15-thirteenth`, declare `$h` and `$k` under each of `p0` through
`p7`. Eight loops on `p0.a` through `p7.a` precede the five M14
loops. The only candidate value for `h` is `a`. It can supply all
eight paths without affecting the other loops. Set those paths
aside and the five remaining loops reveal the conflict at `v.a`.
Only choices available at first use count. A later declaration
cannot cover an earlier loop.

In `M15-tail`, the eighth loop uses `p7.b`. Both `h` and `k` now
have two possible values. After the earlier checks, M15
checks the first 12 remaining paths together. If that succeeds and
more paths remain, it checks the last 12 together in call order.
The second set includes all five M14 loops and exposes the error.
Both checks reuse the same storage limit of 4,096 path sets.

**M16** checks which arguments can supply the same paths. In
`M16-cross`, eight loops under `p0` through `p7` precede the five
M14 loops. Another eight under `q0` through `q7` follow them.
The first 12 paths omit `v.a` and the last 12 omit `a`. Neither
set alone reveals the conflict.

At each of the 16 surrounding loops, both `h` and `k` can supply
the same relative value. They need only `a` and `b` between them.
Assigning one value to each covers all 16 paths, so the parser
can check the five middle loops together and report `v.a`.

For more than 12 unresolved paths, group arguments by the choices
they offer at each first use. An argument missing from one use
stays separate from the arguments available there, even if later
choices match. Each group needs enough arguments to supply all its
distinct candidate values before its paths can be set aside. This
test uses the existing choice counts and keeps the same joint
check limits.

**M17** checks paths that depend on a single group of arguments.
In `M17-subset`, the declaration of `$k` under `p0` is missing.
That separates `h` and `k` into different groups. Each surrounding
loop has choices from more than one group, including the root
arguments. Only the group containing `x`, `y` and `z` can supply
the five middle loops. Those loops alone prove the conflict at
`v.a`, regardless of which choices the surrounding loops use.
Changing the last middle loop to `u.b` makes the example valid.

When more than 12 contested paths remain and the first and last
checks pass, select up to 12 paths in call order. Each selected
path must have all its available arguments in one group. Different
paths may depend on different groups. Check the selected paths
together using the same storage as the earlier checks. If only
one group exists, the first check already covered this set.

**M18** handles paths with choices from several groups. In
`M18-split`, an extra `iClock $x` under `p0` gives `x` a choice
that `y` and `z` lack. The five middle loops still depend on the
same three root arguments, but those arguments now form two groups.
The surrounding loops can each use at least three groups. Checking
the paths with the fewest groups together reveals the conflict
at `v.a`.

Count each available group once per path, even when a prefix lets
the group supply several different values. Retain at most 12 paths.
Earlier uses win ties. Check the paths limited to one group first
to preserve earlier diagnostics. Then check the enlarged set in
call order, with all original choices still available. In
`M18-order`, this puts `v.c` before the paths with only one group
and identifies `a` as the first impossible use.

**M19** uses repeated choices to find required values beyond the
12 selected paths. In `M19-moved`, eight loops on `t0.b` through
`t7.b` precede the five middle loops. Each of the eight can use
`x = b`. Every other choice for those loops supplies just one path.
Even allowing all five arguments to help, five single uses cannot
cover eight paths. This forces `x = b`. The two remaining root
arguments cannot supply `a`, `u.a`, `u.u.a` and `v.a` together.
Strict mode points to `v.a`. Changing that loop to `u.b` works.

Count only distinct unresolved paths and the choices available at
their first use. If two or more argument and value pairs can each
cover another path, that use cannot establish which pair is required.
For each pair, count the paths where it is the only reusable choice.
The count must exceed the number of unbound arguments still offering
choices. Check for conflicting values before applying any of them.
Repeat the existing coverage checks once with the proven values.
Earlier errors retain priority.

**M20** allows several ways to supply the same paths. In
`M20-moved`, each of the eight prefixes also declares `iClock $y`.
Either `x = b` or `y = b` supplies all eight loops. Without either
choice, every argument could cover at most one of those loops.
Five arguments cannot cover eight loops that way.

Keep both choices together at the sixth distinct use, where the
count first exceeds five. Replace all eight paths with this one
requirement and repeat the bounded checks once. The middle loops
still fail at `v.a`. In `M20-either`, even omitting the loop on
`b` leaves a conflict. Supplying `a`, `u.a`, `u.u.a` and `v.a`
needs at least three relative values, none of which can cover the
loops under the twelve `t` prefixes. Replacing `v.a` with `u.b`
works with `x = a`, `y = b` and `z = u.a`.

In `M20-equal`, all three arguments have identical declarations.
Ranking the paths would repeat the first check, but the shared
choices still matter. The `p` and `q` paths together require `a`,
and the four `t` paths require `b`. Only one argument remains for
`w.a` and `v.a`. Changing `v.a` to `a` makes the procedure valid.

**M21** counts the arguments that can actually help with a set
of paths. In `M21-cycle`, the clock declarations under `t0` through
`t11` cycle through `x y`, `x z` and `y z`. Each pair occurs four
times. If neither member has value `b`, the four paths need four
distinct root arguments. Only `x`, `y` and `z` have root declarations.
The other two arguments, `h` and `k`, can help only under the `p`
and `q` prefixes.

Each pair therefore needs a member with value `b`. Meeting all
three requirements takes at least two of the three root arguments.
The last one can supply `a` and `u.a` together, but it cannot also
supply `u.u.a`. Strict mode points to that loop. In
`M21-two-values-ok`, the pairs all contain `x`. Choosing `x = b`
leaves `y = a` and `z = u.a` available.

Check the M19 and M20 requirements first. In `M21-position`, eight
paths can share `b` and four can share `c`. After combining the eight,
the first three uses of `c` already make the loop on `a` impossible.
Combining both sets at once would move the diagnostic to the fourth
use of `c`, two lines later.

For smaller sets with identical reusable pairs, accumulate the distinct
unbound arguments offering a single-use alternative at each first
use. When the path count exceeds that total, retain the shared pairs
at that use and check them together with the other requirements.
In `M21-different`, six separate arguments can each supply one path.
Counting the alternatives at only one use would miss this valid
assignment.

**M22** checks the first and last 12 remaining paths together
after the earlier checks and reductions. In `M22-thirteen`, declare
each clock argument with `iClock` at the prefixes shown.

| Prefix | Clock arguments |
|---|---|
| Root | `x y z` |
| `u`, `t0` | `x y` |
| `v` | `y z` |
| `v.u` | `y` |
| `u.v`, `t2`, `t3`, `t4` | `z` |
| `t1` | `x z` |

Restore the root prefix and run `iRunLoop 1 -sck` once per path in
this order.

```text
t0.b t1.b t2.b t3.b t4.b u.v.b v.u.a u.a a b v.b v.a u.v.a
```

The first 12 paths work with `x = b`, `y = a` and `z = b`.
The last 12 work with `x = u.v.a`, `y = a` and `z = b`.
Without `z = b`, the paths under `t2`, `t3` and `t4` consume all
three arguments. With `z = b`, one of `x` or `y` must supply `t0.b`.
The other cannot cover both `a` and `u.v.a`. Strict mode points to
`u.v.a`, the first use that rules out every assignment.

Combine the paths in first-use order and include each shared path
once. A coverage mask records which paths an assignment can supply.
Process the arguments in declaration order. Combine each value only
with masks from earlier arguments. The last argument only needs to
extend the longest prefix, so its results need no storage. If the
check needs more than 4,096 stored masks, defer the decision.
The valid `M22-budget`, `M22-budget-reverse` and `M22-budget-wide`
procedures must still pass.
To verify the assignment separately, append
`iProc caller {} { iCall f a b c d e f g h i j k l; }` to a copy of
`M22-budget-wide`. The caller supplies `b` through `g` under
`p0` through `p5` respectively. Keep the original procedure uncalled
to exercise the unresolved choices.

**M23** reduces the number of masks needed for the combined check.
To reproduce `M23-fifteen`, add arguments `s` and `d` to
`M22-thirteen` and declare both at the root after `iClock $z`.
Insert loops on `w0.d` and `w1.d` just before the loop on `t3.b`.
Each new path needs its own argument. The other three still cannot
supply all the original paths. Strict mode reports `u.v.a`.
Remove the loop on `w1.d` and a valid assignment is `x = b`,
`y = a`, `z = b`, `s = w0.d` and `d = u.v.a`.

An argument can fill any one gap from a given first use onward if it
offers a choice at every use from that point and no value supplies
two paths. Count how many such arguments are available at each use.
For each assignment of the remaining arguments, scan the paths in
order. A gap consumes one available argument. Any choice works
because each available argument can also supply every later path.
Keep one argument in the search to score the final assignment.

In `M23-stagger`, the declarations start after different loops.
In `M23-hole`, `s` can supply only `t2.b`. In `M23-reuse`, one
value of `s` supplies both `w0.d` and `w1.d`. The latter two cases
keep `s` in the search. The valid `M23-dense` now fits within the
budget and `M23-dense-caller` checks its assignment separately.

**M24** uses the result of the first 12-path check. The combined
selection starts with those same 12 paths, so only assignments
covering at least the first 13 can improve the known result.
For each remaining argument, count the most paths among those 13
that one value can supply. Add the single-use arguments available
by the thirteenth path. This sum can overestimate the number of
gaps the arguments can fill because their choices may overlap.
If the sum is smaller than the number of gaps, skip that partial
assignment before storing its mask. Keep the first 12 paths as
the known prefix when reporting the first conflict.

In `M24-reuse`, both `s` and `d` can supply `b` and `t2.b` together.
After committing `x`, `y` and `z`, the two remaining arguments can
cover at most four of the first 13 paths. A mask covering fewer
than nine of those paths can therefore be skipped. Strict mode
reports `u.v.a`. In `M24-spare`, removing the loop on `w1.d`
allows the same valid assignment as in the M23 example.
In `M24-five`, five extra arguments can each supply two paths with
one value. The five paths from `w0.d` through `w4.d` still need five
distinct arguments, leaving the original conflict.

**M25** defers one-path choices when an argument can supply any
selected path. In `M25-five`, the first five arguments declared
at the root can each fill any one gap. For example, assigning
`s = b` supplies both `b` and `t2.b` and leaves four of those
arguments free. Leaving `s` unassigned keeps all five available.
Count free arguments when checking capacity and when locating
the first gap that no assignment can fill.

For each set of covered paths, keep the smallest number of these
arguments committed to values. The remaining ones can fill any
gaps, so only their count matters. When evaluating an argument,
use the counts from before it was considered. Otherwise two of its
values could contribute to the same assignment. `M25-snapshot`
checks this case. The last argument still tries each value directly.

In `M25-cost`, keeping only the first assignment for a repeated
mask would reject a valid procedure. `M25-cost-caller` supplies
`x = w0.d`, `y = a`, `z = b`, `s = u.v.a` and `d = t0.b`.
The valid `M25-dense` reaches the storage limit and
`M25-dense-caller` verifies the assignment separately.

**M26** retries once when the M25 search exceeds its storage limit
and some reusable arguments miss only the first path. Release all
masks before retrying. The order matters because explicit first-use
choices can double the number of masks. In `M26-budget-last`,
the original search finds the first conflict at `pc.c0` on line 51.
In `M26-budget-early`, it finds `pb.c1` on line 58. Both prefixes
ending just before these loops have valid assignments.

The retry keeps a single count of unused arguments if they can each
supply any one path from the second selected use onward. When an
argument misses only the first use, try every first-use choice explicitly,
including choices from earlier arguments. Also try every value that
supplies several paths. Only the later single-path choices can wait.
Both the capacity check and the final score exclude the first path from
that pool. A hole later in the sequence keeps that argument in the search.

In `M26-first`, only the earlier arguments can supply `first.d`.
Moving the root declaration of `s` one line earlier makes the assignment
possible. In `M26-late`, delaying eight declarations prevents the earlier
optimization from applying. The common suffix now exposes the conflict
on `u.v.a`. See the [remaining two-loop delay](../ieee1687-review.md#distinct-clock-paths).

Run `python3 tests/src/pdl/benchmark_pdl.py --split-clocks --sizes 400 800 1600`
to measure callers with a symbolic declaration between two shared
procedures. The last procedure declares many clocks but uses only
two. The parser skips subtrees that only declare clocks when there
are no later uses.

Run `python3 tests/src/pdl/benchmark_pdl.py --clock-alternatives --sizes 1000 2000 4000 8000`
to test reuse of a long argument name. The name and the number of
loops grow together. Each loop can use either the root argument or
the declaration under its own prefix. The parser looks up the name
when it reads the declaration and reuses that binding at each loop.

Run `python3 tests/src/test_ieee1687.py --build build --group M07`
and repeat with `M08` through `M26`. Strict mode can still miss
conflicts that span the selected sets, uses with
more than 16 choices or conflicts involving correlated indices.
When forwarding loses the identity of several arguments, the parser
defers counts that would depend on distinguishing them. Default mode
continues to accept these examples.

### Direct self-calls

Run `python3 tests/src/test_ieee1687.py --build build --group M03` or
select another [group from M01 through M06](../ieee1687-review.md#direct-self-calls).
The parser checks a level-0 procedure in the same module and resolved
procedure namespace. It does not execute these examples.

**M01–M03** follow operand types and width requirements through positional
arguments and defaults. In `M03-write-pair`, both the high index and the
value change from one invocation to the next.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc f {a b c d e g} { iWrite r($a:0) $d; iCall f $b $c $a $e $g $d; }
iProc root {} { iCall f 2 1 0 4 2 2; }
```

The first two writes fit. They put 4 in three bits and 2 in two bits.
The third would put 2 in one bit. Changing the last argument to 1
makes all three pairs fit. Combining the narrowest slice with the largest
value across calls would wrongly reject that control.

**M04** checks the queue at re-entry. For example,
`iProc f {} {iRunLoop 1; iWrite r 1; iCall f;}` reaches the loop again
with a pending write. Inserting `iApply` before the call clears it.
A queued scan alone is allowed at the loop but prevents `iMerge -begin`.
**M05** checks the whole procedure for `iReset` when it calls itself
inside a merge, including resets in known helpers after the merge block.

**M06** follows clock operands in execution order up to the first call
whose return state is unknown. When `iRunLoop 1 -sck $c` precedes
`iCall f b` in `f`, an initial call with `a` needs a declaration for
`a` on entry. Declaring `b` between the loop and the self-call supplies
the next use. A declaration later in that second call would be too late.
The checker keeps port names, indices and prefixes separate.

The parser processes only new or tighter requirements on each subsequent
pass. Independent rotations of both endpoints and a data argument can
produce many distinct combinations. The per-document work limit is the
larger of 4,194,304 units and 32 times the source byte count. A recursive
substitution costs 128 units plus the operand bytes it processes. This
includes substitutions by callers that inherit recursive checks. If the
limit is reached, the strict CLI and language server report
`recursive iCall operand checks incomplete` at the affected call. Formatting
can still succeed. This implementation limit is independent of IEEE 1687.

Run `python3 tests/src/pdl/test_pdl_tools.py Formatter.test_recursive_operand_budget`
to check the warning, short callers with default arguments, and removal
of the warning after an edit. The [remaining checks](../ieee1687-remaining.md#pdl)
include termination, queues on actual return, external calls and Tcl execution.

### PDL level declarations

K04 checks §7.9.3(b), pp. 158–159. The first command must supply the
level and version literally in strict mode. A Tcl `{*}` expansion cannot
establish the initial level, even if it supplies an empty list. Otherwise
Tcl can remove the expansion or turn it into four ordinary words before
the parser checks the declaration.

After a level-1 declaration, Tcl syntax applies (§8.2). For example, the
second command below switches to level 0. A subsequent top-level `set`
would fail the level-0 placement check.

```tcl
iPDLLevel 1 -version STD_1687_2014
iPDLLevel {*}{0 -version STD_1687_2014}
iProcsForModule M
iProc p {} { iApply; }
```

Tcl can also supply quoted or braced list elements. The strict parser
checks whether the arguments can supply `0` or `1`, then `-version`, then
`STD_1687_2014`. A scalar occupies one position. An unresolved `{*}`
list can occupy zero or more. The parser tests both levels against
those three positions in linear time and constant extra space.

* `iPDLLevel {*}$args WRONG` fails because no possible list can give
  the required last word.
* `iPDLLevel 0 {*}$options` establishes level 0 for every valid
  expansion. The parser checks substitutions in the preceding Tcl
  context and applies level 0 to the following commands and local calls.
* `iPDLLevel $n -version STD_1687_2014` leaves the level unknown.
  The next fully specified declaration establishes the level again,
  including when Tcl supplies its words from a constant list.

The parser never runs Tcl to infer values. Each unknown expansion is
considered independently. Only execution can establish the actual values
or dependencies between repeated references. Compatibility
mode still accepts fragments and defers expanded commands. The Tessent
Shell Reference Manual v2023.4 topic `iPDLLevel` permits omission of the
version and documents that Tessent does not enforce the declared level
on later commands. Use `python3 tests/src/test_ieee1687.py --build build --group K04`
to check the 67 examples in both modes.

### Procedure declarations across levels

Q01 checks §§7.9.5 and 7.9.8(d–f), printed pp. 160–163. A level-0
call can target a procedure declared at level 1. For example, the call
below can be valid if Tcl supplies a list with one formal.

```tcl
iPDLLevel 1 -version STD_1687_2014
iProcsForModule M
iProc f $formals {iApply;}
iPDLLevel 0 -version STD_1687_2014
iProc entry {} {iCall f 3;}
```

Strict mode defers the count check for `$formals`. Replacing it with
`{}` makes the call invalid. Replacing it with `{x}` makes the count
valid. The same checks apply when Tcl supplies the procedure body.

The Tcl parser folds constant list expansions. For other `{*}` words
the validator uses the three required positions of `iProc`. In
`iProc f {*}$extra {x} $body` any valid expansion of `$extra` is empty,
so `x` is required. In `iProc f {*}$fields` the formal list is unknown.
Known lists still require legal, distinct names and trailing defaults.
The preceding module declaration remains mandatory. No Tcl code runs
during these checks.

Run `python3 tests/src/test_ieee1687.py --build build --group Q01`.
The 51 inputs compare the CLI and live server in both modes.

Q07 tests the placement of an `iProc` name and formal list together.
For `iProc {*}$l {x x} {y y} {*}$r` every three-argument expansion
either makes `{x x}` an invalid procedure name or uses it as a list
with duplicate formals. Replacing the first pair with `{x z}` leaves
one valid placement. The parser keeps the fields shared by all valid
placements and never evaluates a list variable. Run
`python3 tests/src/test_ieee1687.py --build build --group Q07`
for 28 inputs including argument counts after a level change.

### Procedure call namespaces

Q02 checks §§7.9.6(a) and 7.9.8(a,c), printed pp. 161 and 163.
The command table on p. 155 permits a top-level `iUseProcNameSpace`.
Its selection does not carry into an `iProc`. Each procedure starts
with unqualified calls in the global procedure namespace. A selection
inside the procedure lasts until changed or cleared with `-`. A call
such as `iCall A::f` selects A explicitly. The namespace in
`iProcsForModule` determines where a procedure is defined.

The Tessent Shell Reference Manual v2023.4 entry for `iUseProcNameSpace`
describes the same scope and reset. On 2026-12-14, Tessent Shell 2026.2
loaded the ten `Q02-vendor-*` sources separately against `OverrideProbe`
in IJTAG pattern mode. Each run called `Root::entry` in an open pattern
set. The input SHA-256 hashes matched the checked-in fixtures.

| Probe | Observed result |
|---|---|
| plain, clear, top, top_after, top_global | The export contains `CHOSE_GLOBAL` and writes 0 to `u.value`. |
| local, qualified, local_named | The export contains `CHOSE_A` and writes 1 to `u.value`. |
| local_global, top_named | The call lacks an argument required by A's procedure and the global procedure respectively. |

The EDA host retains the runs under
`/data/workspaces/lianghuaxiao/test/tessent_ijtag/test_icl_toolsets/test_pdl_namespace/run_20261214_calls`.
Each `test_<probe>` has `probe.pdl`, `logs/tessent/tessent.log` and,
on success, `out/tessent/result.pdl`. Run
`python3 tests/src/test_ieee1687.py --build build --group Q02`
for all 38 local cases in both profiles. Instance and external library
resolution still require the target design and loaded procedure set.

### Procedure bindings supplied by Tcl

Q03 checks §§7.9.4–5 and 7.9.8(a–e), printed pp. 159–163.
Suppose level 1 declares `iProc f {x} {iApply;}` and then
`iProc $name {} {iApply;}` for module M. A later level-0 `iCall f`
can be valid if the second definition replaced the first. In strict
mode the parser defers the argument count until the target is known.
Moving the second declaration to module N or placing it before the
literal definition leaves the required argument in force.

A substituted `-iProcNameSpace $ns` can select a named namespace only.
In contrast, `iProcsForModule M {*}$options` can also select the global
namespace when the list is empty. The parser checks both command forms
and rejects an expansion if neither can be valid. Declarations under
one `iProcsForModule $module` share a module until the binding changes.
Separate substitutions may yield different values.

Run `python3 tests/src/test_ieee1687.py --build build --group Q03`.
Of 65 cases, 24 formerly rejected inputs now pass strict validation,
ten newly fail and three receive a more specific diagnostic. The other
28 strict results and all default results match `dc09af5`. Passing a
dynamic case says only that its known fields are consistent. The ICL
module lookup in §7.9.4(a) requires the loaded design.

Q05 adds 24 cases for list expansions on both sides of a literal.
For example, in `iProcsForModule {*}$left N {*}$right`, the word N can
be the module or the procedure namespace. The resulting definition
could match M and namespace N, or N and namespace A. It cannot define
a procedure in M and namespace A. The 24 cases test those combinations
and ensure an unrelated definition retains its argument checks.
Run `python3 tests/src/test_ieee1687.py --build build --group Q05`.

Q09 checks a namespace shared by multiple legal argument placements.
In `iProcsForModule {*}$l $m {*}$r A`, any valid expansion uses A as
the procedure namespace. Calls to `A::f` under the same module binding
still have known argument counts and effects if the definition is
otherwise literal. Run
`python3 tests/src/test_ieee1687.py --build build --group Q09` for
19 cases covering counts, defaults, pending writes and clocks.

### Clock and queue checks after redefinition

Q04 covers §§7.9.5(d), 7.9.8(h), 7.9.17(e,g) and 7.9.18(d,f,k).
For example, let `f` run a loop on clock `c`. The caller declares
`iClock c` before `iCall f`. If a Tcl declaration could have replaced
`f` before the call, the old procedure cannot be assumed to run on its
own. The final check for a missing clock in an entry point skips that
uncertain definition. It still checks definite callers and procedures
in other modules and namespaces.

The same call lookup controls which writes, reads, scans and resets
can reach a loop or merge. A call to a possible replacement can apply
pending operations. A write after that call still needs an `iApply`
before `iRunLoop`. A later definite definition restores checks on
the callee, including slice widths and resets inside merged calls.

Run `python3 tests/src/test_ieee1687.py --build build --group Q04`
for 44 inputs in both profiles. Nine strict rejections are removed
and six new errors are diagnosed compared with `dc09af5`.

Q06 covers the opposite declaration order. A procedure bound with
`iProcsForModule $module` can be called or replaced later in a known
module. A caller whose module comes from Tcl can likewise supply a
clock to a procedure in M. The entry check considers only compatible
names, modules and namespaces in order. A possible caller cannot make
an earlier missing definition valid. Run
`python3 tests/src/test_ieee1687.py --build build --group Q06`
for 32 cases including controls in unrelated scopes.

Q08 adds 14 tests for a possible recursive call. If `f` is defined in
a namespace supplied by Tcl, `iCall A::f` inside its body might refer to
itself. The call cannot supply a clock to an earlier loop in that body.
A separate caller can still supply the clock. Run
`python3 tests/src/test_ieee1687.py --build build --group Q08`.

### Leading level-0 comments

K05 checks §7.6(k)(3–6) and the source grammar on p. 155. The same
separator rules apply before the initial level-0 declaration, between
consecutive comments and inside procedure bodies. The Tcl parser can
return consecutive comments as one span. Strict mode checks the space
between those comments even when Tcl groups them.

For example, a vertical tab before the next `#` fails. Inside the comment
itself a vertical tab is text. A continued newline keeps it inside the
comment. Two backslashes before a newline leave the newline unescaped.
The check also rejects an isolated carriage return and accepts CRLF.

Run `python3 tests/src/test_ieee1687.py --build build --group K05` for
33 examples covering these distinctions, the default profile, level-1
Tcl and diagnostic positions after a supplementary Unicode character.

### Note arguments

K06 checks §7.9.21(a), p. 180. Both modes tolerate a malformed tag or
argument list passed to `iNote`. Tcl parses the words first. An unmatched
bracket or invalid expression can fail at that stage. Strict level 0
also prohibits command substitution and argument expansion under §§7.6(a)
and 7.9.3(a). Use braces or escaped brackets for literal command text.

On 2026-12-14, Tessent Shell 2026.2 loaded the
[K01 model and nine K06 probe streams](../../../../tests/cases/ieee1687/validation.json)
in separate `patterns -ijtag` sessions. Each stream declared level 0 and
placed one note in `iProc probe` between the first `iApply` and a child
register write. All nine definitions succeeded. In analysis mode, each
session opened a pattern set with `-no_initial_ireset` and ran `iCall probe`.
Seven calls completed and produced PDL via `write_patterns`.

| Probe suffix | Tessent result | Default parser | Strict parser |
|---|---|---|---|
| `plain`, `literal` | Preserved the control text and the numeric vector `bus[7:0]` | Accept | Accept |
| `escaped`, `braced` | Preserved literal `[NotADefinedCommand]` | Accept | Accept |
| `tag` | Included `-other` in the note text | Accept | Accept |
| `expr` | Evaluated `[expr {1 + 2}]` and exported `payload 3` | Accept | Reject |
| `expand` | Expanded `{*}{-comment marker}` and exported `iNote -comment "marker"` | Accept | Reject |
| `unknown`, `readback` | Failed during the call on unknown commands `NotADefinedCommand` and `iGetStatus`, respectively | Accept | Reject |

The default formatter and server analyze Tcl arguments without running
them. The extension applies only to arguments of a named `iNote`. The
next command still follows level-0 rules. The generator retains its
level-0 checks when registering a procedure, including for a nested
`[iWrite reg 1]`. Use level 1 for executable Tcl. Checking exported text
and ordering for §7.9.21(b) still requires [runtime evidence](../ieee1687-remaining.md#7921-inote).

The Tessent Shell Reference Manual v2023.4 topics `iNote` and `iPDLLevel`
describe the optional tag and permissive level handling. TestMAX
`read_pdl(2)` Y-2026.03-SP1 gives no specific note substitution policy.
The [Honza255 grammar](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/pdl_parser/pdl.g4#L197)
describes quoted input. The Tessent exports establish the compatibility
behavior directly, so these cases need no fallback warning.

Run `python3 tests/src/test_ieee1687.py --build build --group K06` for
31 paired inputs and `make pattern-runtime-check` for the execution checks.
The EDA workspace retains `test_icl_toolsets/test_pdl_notes/run_20261214_text`.
Each `test_<suffix>` contains `probe.pdl`, `run.tcl`, `logs/tessent/console.log`
and, on success, `out/tessent/result.pdl`.

### Level-0 command terminators

Under §7.6(k)(4–6) and the §7.9.5 production, a continued line cannot end
a command. Strict mode requires an unescaped semicolon, LF or CRLF, even
immediately before the closing brace of an `iProc` or at the end of a file.
An odd number of backslashes escapes the delimiter. An even number leaves it
intact. A body containing only spaces and continuations still needs at least
one empty command, such as a blank line.

Run `python3 tests/src/test_ieee1687.py --build build --group K03` to
check the body and file boundaries. The default profile accepts fragments.
Level-1 procedure bodies continue to use Tcl syntax.

### Continued scan data

K02 covers §§7.6(k)(6), 7.9.8(h) and 7.9.12(c). A backslash followed by
LF or CRLF acts as whitespace. Grouped scan data permits that space before
the radix prefix. For example, this call fits one bit.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc p {n} {
    iScan s $n -si {\
        0b1}
    iApply
}
iProc q {} { iCall p 1; }
```

Previously the strict level-0 call check read the raw continuation again
and aborted. It now uses the same literal as the initial command check.
Change `0b1` to `0b10` and strict mode reports overflow at the call.
Default mode defers the argument-dependent width check. The
[K02 cases](../../../../tests/cases/ieee1687/validation.json) cover both
`-si` and `-so`, braces and quotes, omitted defaults and forwarded arguments.
Run `python3 tests/src/test_ieee1687.py --build build --group K02`.

### Branching call benchmark

Run `python3 tests/src/pdl/benchmark_pdl.py --argument-chain --sizes 24 48 72 144 288 576 --repeat 3`
after building `build/pdl-format`. Each additional procedure calls its
predecessor three times with overlapping arguments. The parser keeps the
tightest width for a data argument, combines literal width requirements
for each target and releases argument summaries after their last use.

The following runs used the strict dynamic CLI on x86-64 Linux under WSL2
with GCC 16.2.1. Times are medians of three runs. Memory is the largest
peak RSS reported by GNU time. The baseline is `4caf136`, before B08.

| Levels | Bytes | Before ms / KiB | After ms / KiB |
|---:|---:|---:|---:|
| 24 | 2,048 | 11.6 / 9,296 | 6.3 / 8,700 |
| 48 | 4,016 | 55.9 / 14,488 | 8.7 / 9,048 |
| 72 | 5,984 | 176.9 / 27,436 | 11.6 / 9,360 |
| 144 | 12,156 | — | 30.1 / 10,056 |
| 288 | 24,828 | — | 106.2 / 11,816 |
| 576 | 50,172 | — | 397.1 / 15,276 |

Distinct unresolved ranges still require separate checks. In this example
the number of such ranges grows with depth, so total work can grow
quadratically. The largest measured depth was 576. Revisit range sharing
if deeper branching inputs make validation a bottleneck.

### Significant bits in calls

N11 exercises §7.8(c) in local level-0 calls. The 60 cases divide
equally among `iRead`, `iWrite`, `iState`, `iScan -si` and `iScan -so`.
The called procedure contains a literal and the caller supplies the slice
endpoint or scan length. The tests compare exact fits and one-bit overflows
for large decimals and based numbers, including leading zero and X digits.

The ICL and PDL parsers recognize their own syntax before passing digits
and a radix to the [integer routines](../../../../src/icl/icl_integer.cc).
The highest set bit determines the significant width. A PDL value of all
zeros or unknowns has no set bit. An unsized ICL term still occupies at
least one bit. For a long decimal, the routine tracks lower and upper
bounds using integers. If the bounds imply different bit counts, it
computes the full magnitude to resolve the boundary exactly.

Run `python3 tests/src/test_ieee1687.py --build build --group N11`
to compare both modes in the CLI and language server.

## Sources and reproducibility

Normative source: *IEEE Standard for Access and Control of Instrumentation
Embedded within a Semiconductor Device*, IEEE Std 1687-2014. Page references
below are printed page / PDF page. Normative command productions and rules take
precedence over the informative grammar summaries and third-party parsers.

The maintained [case manifest](../../../../tests/cases/pdl_blocks.json) maps each input to
its block, source and clause. Cases live under `tests/cases/standard/pdl/`,
`ours/pdl/`, `tessent/pdl/` and `upstream/pdl/`, each in `block_review/`.
Standard examples are adapted/completed, rather than represented as original
tool output. They add stream declarations, module bindings, procedure bodies
and comments identifying assumed ICL objects where necessary.

```sh
make pdlcheck BISON=/usr/bin/bison
python3 tests/src/pdl/test_pdl_blocks.py --block lexical
python3 tests/src/pdl/test_pdl_blocks.py --block iScan
python3 tests/src/pdl/test_pdl_blocks.py \
  --formatter build/pdl-format-static --server build/pdl-lsp-static
```

Check each block against its detailed IEEE production and independent positive
and negative cases. The runner checks acceptance, refusal to format invalid
input, idempotence, real stdio LSP diagnostics and CLI/LSP formatting parity.
It reads subprocess bytes so CRLF changes are visible.

## Sequential block findings

| Block | IEEE clause; page | Review and maintained cases |
|---|---|---|
| Tcl compatibility, level-0, generic identifiers | 7.5.3, 7.6–7.7; 152–154 / 166–168 | Keywords as names, comments, separators, hierarchical identifiers, both vector delimiters, argument references, incomplete input, LF/CRLF continuations and NUL. Reject malformed literal identifiers and vectors. |
| Numbers | 7.8; 155 / 169 | Decimal, binary/hex prefixes including uppercase, unknown digits, ranges, argument references; reject empty/bad prefixes, signed and ICL-sized literals. Multiline scan data follows its separate production. |
| iPDLLevel | 7.9.3; 158 / 172 | Levels, version, level-0 restrictions and runtime level-1 values. Missing/abbreviated level declarations remain documented fragment compatibility. |
| iProcsForModule | 7.9.4; 159 / 173 | Qualified module and optional procedure namespace, invalid literal names, binding and runtime context. |
| iProc | 7.9.5; 160 / 174 | Valid/default arguments, duplicate/invalid names, required-after-default rejection, nested declarations in level-0, dynamic argument lists. Required-before-default is rule **a**. |
| iUseProcNameSpace, iPrefix | 7.9.6–7; 161 / 175 | Namespace/instance path validation, reset marker, known versus runtime contexts; preserve separate Tcl and PDL namespaces. |
| iCall | 7.9.8; 162 / 176 | Local, qualified and hierarchical procedure calls; reject malformed literal path/namespace components. |
| iReset | 7.9.9; 164 / 178 | Default/recognized forms, unknown option and excess arguments. |
| iRead | 7.9.10; 165 / 179 | Numeric, enum and argument values, missing target/value forms and malformed values. |
| iWrite | 7.9.11; 166 / 180 | Numeric/enum/argument values, invalid enum vectors and object suffixes, missing operands. |
| iScan | 7.9.12; 168 / 182 | Completed examples, named chain/length, input/output data, multiline binary/hex, omitted optional forms, duplicate options, malformed interface/chain, empty data and decimal whitespace. |
| iOverrideScanInterface | 7.9.13; 171 / 185 | Multiple interfaces; capture/update/broadcast on/off, missing interface/value and malformed paths. |
| iApply | 7.9.14; 173 / 187 | Default and end-state options; invalid option. Vendor end-in-pause remains separately documented. |
| iClock | 7.9.15; 174 / 188 | Clock object, malformed path and missing argument. Hardware clock sensitization remains a runtime check. |
| iClockOverride | 7.9.16; 174 / 188 | Source object and PDL-number frequency multiplier/divider, default form; invalid source, numbers and missing operands. |
| iRunLoop | 7.9.17; 175 / 189 | Counts, tck/sck and time forms, all seven units, fractional/exponent boundaries, missing port and malformed unit/clock. Integer-unit times are retained as observed vendor compatibility. |
| iMerge | 7.9.18; 176 / 190 | Level-0 begin/end balancing and permitted iCall/iNote contents; unmatched begin/end and illegal command rejection. Runtime flattening/scheduling is not simulated. |
| iTake | 7.9.19; 178 / 192 | Resource/default forms, invalid flags and documented vendor persistent form. |
| iRelease | 7.9.20; 179 / 193 | Resource and missing argument. |
| iNote | 7.9.21; 180 / 194 | Notes, optional/malformed parameters. The standard explicitly prohibits errors for malformed parameters: no command-parameter error is emitted. Tcl lexical errors remain errors. |
| iState | 7.9.22; 180 / 194 | Target/value and allowed modifiers, invalid data and multiple modifiers. |
| iGetReadData | 8.4.1; 183 / 197 | Register/interface forms, chain and bin/hex/dec, missing operands, malformed chain and mutually exclusive formats. |
| iGetMiscompares | 8.4.2; 186 / 200 | Readback formats/chains, incomplete arguments and conflicting formats. |
| iGetStatus | 8.4.3; 187 / 201 | Allowed status flag, malformed flag, forbidden level-0 use. |
| iSetFail | 8.4.4; 188 / 202 | Message/options, missing message and invalid option. |
| Level-1 Tcl recursion | 8.1–8.5; 181–189 / 195–203 | Nested control/scripts/expressions, known quoted bodies, dynamic bodies/lists and expanded arguments; deep scripts hit the 128-level bound while equally nested opaque data is preserved. Switch list vertical whitespace and escaped-newline cases exercise body-span handling. |

The clause 8.5 program is completed as a standalone stream. PDF typography
(smart quotes and en dashes) is converted to executable ASCII spelling,
`elseif` is joined to its `if` command, and the status expression uses
`[iGetStatus]`. These editorial repairs are not alternate PDL productions.

See the [scan interface override comparison](#scan-interface-override-options)
for the spelling discrepancy in Table 6. `iClockOverride` multiplier and
divider arguments follow the normative `pdl_number` production.
Normative times have a decimal fraction and optional `e-` exponent. Integer
times such as `400ns`, `160000ps` and `1500ns` occur in the collected vendor
corpus; their acceptance is a compatibility extension.

Tessent references are the 2023.4 *Tessent Shell Reference Manual* topics
`iNote`, `iApply`, `iTake`, `iWrite`, and `iRunLoop`, available in the local
`tessent_2023_doc/htmldocs/tshell_ref/topics` tree. The corpus README separates
documented extensions from forms only observed in Synopsys SLM source. No
imported vendor PDL was evaluated.

The Tessent IJTAG User's Manual v2023.4, “ICL and PDL Limitations”,
lists `iApply -together`, `iScan -stable` and the read and miscompare
options of `iState` as unsupported. These are tool restrictions. Both
parser modes accept the standard forms (P49, P33 and P35). In contrast,
the Tessent `iApply -end_in_pause` option extends §7.9.14 and is available
only in compatibility mode (P17). The observed Synopsys SLM option-first
`iRunLoop` establishes a source spelling. It gives no evidence that the
tool rejects the IEEE count-first form.

### Scan interface override options

**K01 · IEEE 1687-2014 §7.9.13, pp. 171–172.** Use `-capture` and
`-update` with `iOverrideScanInterface`. The detailed production and examples
use these names. Table 6 on p. 149 adds an `En` suffix to both. The Tessent
Shell Reference Manual v2023.4 topic `iOverrideScanInterface` and the
[Honza255 PDL production](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/pdl_parser/pdl.g4#L166-L171)
agree with the detailed production. The open-source comparison used the
grammar source.

On 2026-12-14, Tessent Shell 2026.2 ran each case in a fresh session.
The [K01 fixtures](../../../../tests/cases/ieee1687/validation.json)
include the ICL model and seven PDL streams. In `patterns -ijtag` setup
mode, `read_icl` and `set_current_design OverrideProbe` loaded the model.
In analysis mode, each test opened a pattern set with `-no_initial_ireset`
and ran the body of the corresponding procedure. Two data muxes gated
capture and update on `u.client`. The control drove both enables high,
applied them and wrote the child register. The other cases inserted one
override just before that write.

| Options on `u.client` | Tessent | Default | Strict |
|---|---|---|---|
| No override command | PDL exported | Accept | Accept |
| `-capture on` or `-update on` separately | PDL exported for each | Accept | Accept |
| `-capture on -update on` | PDL exported | Accept | Accept |
| `-update on -capture on` | PDL exported | Accept | Reject at `-capture` |
| `-captureEn on` or `-updateEn on` separately | Unknown argument for each | Reject | Reject |

Both suffix cases reached the override command after the initial `iApply`.
The agreement on spelling resolves the discrepancy, so these inputs need
no fallback warning. Strict mode also enforces the production order.

Run `python3 tests/src/test_ieee1687.py --build build --group K01` to
compare both frontends in both modes. The [remaining rules](../ieee1687-remaining.md#7913-ioverridescaninterface)
cover binding and runtime behavior. In a separate local execution with
`iCall write`, the generator reported unsupported override scheduling for
all four accepted override forms. Its control could not find a schedule
within 32 scans. These results leave local retargeting unverified.

The EDA workspace retains `test_scan_interface_options/run_20261214_driven`
under `test_icl_toolsets`. It contains `probe.icl` and per-case `run.tcl`,
`logs/tessent/` and `out/tessent/`. Two earlier setups were excluded.
Direct data-port connections failed ICL elaboration in `run_20261214_spelling`.
In `run_20261214_gated` the control left the mux selectors undriven and
failed at `iApply`.

## Honza255 comparison

Reviewed [Honza255/icl_parser](https://github.com/Honza255/icl_parser) at commit
`333f8bc7a54964138ac14a34fde9e942c496436d`, specifically the separate
`src/pdl_parser/pdl.g4`. Its **24 PDL command names are all present** in our
independent PDL command table; `on` and `off` are value words. The upstream
keyword-name fixture is constructed from that list, not copied from an upstream
test. No runnable PDL test suite or PDL fixture files were found at that revision;
its ICL tests do not establish PDL command coverage.

The matching comparison covers identifiers, vector spellings, number prefixes,
scan strings, times, command forms, procedure binding and level-1 names.
Our added cases address literal paths, scan options/data, clock ratios, time
forms, merge balance and readback modifiers. Upstream is useful as a checklist,
but its grammar cannot serve as an independent PDL acceptance oracle as written:

- `scanInterface_name` lacks a terminating semicolon; `text_message` references
  an undefined `string` rule.
- Level-1 command productions are not connected to the source/procedure rules.
- One `-chain` spelling contains a typographic en dash.
- Source-interface argument references and uppercase binary/hex prefixes are
  missing relative to IEEE productions.
- Scan length and clock ratios are restricted to `POS_INT`, where IEEE permits
  `pdl_number`.

These upstream restrictions were not copied into this implementation. No
claim of a successful upstream PDL parser run is made.

## Shared frontend and static boundaries

The [PDL tools guide](../../../src/pdl/pdl-tools.md) covers installation and
the shared `pdl::Document` parser and analysis. Level-0 positions with a
fixed literal production reject argument substitutions. This includes the
`iPDLLevel` fields, the `iProcsForModule` flag, fixed reset/apply/merge options
and `iOverrideScanInterface` on/off values. Level-1 dynamic arguments defer
checks that depend on their values. Independently known literals are checked.

Level-0 formal lists and procedure bodies require braces. In level-1, known
quoted or bare script bodies are analyzed while preserving their words.
`iProc` rejects duplicate formals. Tcl `proc` accepts them and navigation uses
the first binding. Formal ranges identify the declaration, even when an
earlier argument has a same-spelled default. Escaped names without a reliable
source range stay unresolved.

The CRLF parser shadow preserves byte count, so formatting and diagnostics
use original byte offsets. Tests also check `if` body roles, literal `switch`
bodies, and preservation of constant and empty Tcl argument expansions.
Escaped switch-list bodies requiring decoded-to-source mapping and script
bodies created at runtime remain conservative.

## Testing practices adopted

- [Flex tests/Makefile.am](https://github.com/westes/flex/blob/master/tests/Makefile.am)
  builds scanner/parser fixtures and runs separate input-driven wrappers. Here
  maintained input fixtures exercise authored PDL behavior through real tools.
- [clang FormatTest.cpp](https://github.com/llvm/llvm-project/blob/main/clang/unittests/Format/FormatTest.cpp)
  compares canonical output and whitespace/nesting variants. Our cases check
  idempotence, preserved words, CLI/LSP parity and harmless Tcl equivalence.
- [clangd DiagnosticsTests.cpp](https://github.com/llvm/llvm-project/blob/main/clang-tools-extra/clangd/unittests/DiagnosticsTests.cpp)
  checks diagnostic messages and ranges. Our functional/corpus suites check
  correction, expected messages/lines and actual stdio diagnostics, in addition
  to positive/negative block acceptance.
- Existing [parser testing practices](../icl/icl-verification.md#test-design) describe GNU
  Bison harnesses, authored action coverage and the separate ICL rule-reach gate.

## Verification entry points

Run `make pdlcheck` for the functional, block, corpus and syntax property
checks. `tests/cases/ours/pdl/review_probes.json` supplies harmless Tcl
execution-equivalence cases, exact diagnostic cases and navigation examples.
Collected vendor PDL is parsed and formatted without evaluation.
