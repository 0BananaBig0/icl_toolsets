# Vim and Neovim verification

## IEEE 1687 rule coverage

Use the [clause index](../../../tests/cases/ieee1687/rules.csv) with
[the validation examples](../../../tests/cases/ieee1687/validation.json).
Its 509 entries include 492 rules, 12 permissions and five recommendations.
The index describes the parser. A parser finding does not establish the
highlighting result. For each row, use its clause below for the visible
syntax and its example IDs for source text. An empty examples field has no
direct fixture. See [the compatibility review](../src/ieee1687-review.md#compatibility)
for the priority of the dialects.

| Clauses | What the editor checks | Outside highlighting |
|---|---|---|
| 6.3.2–7 | Case, tokens, keyword spellings, comments and gaps between names | Grammar validity and recommendations |
| 6.3.8–9 | Numeric bases, sizes, underscores, unknown digits, time units, strings and escapes | Value fitting and evaluation |
| 6.3.10–12 | Scalar, parameter, indexed and dotted names, inversion and concatenation | Reference binding and widths |
| 6.4.3–5 | Namespace and module declarations, scoped names | Namespace lookup and module completeness |
| 6.4.6.1–26 | All 26 port keywords, names, sources, enables and clock properties | Property cardinality and electrical behavior |
| 6.4.7–9 | Instances, input connections, registers, callbacks and placeholders | Connections, reset semantics and procedure execution |
| 6.4.10–15 | Logic operands, operators, mux selectors and arms, one-hot ports | Selection priority, widths and exclusivity |
| 6.4.16–17 | Interfaces, chains, access protocols, instructions and selected names | BSDL lookup and scan connectivity |
| 6.5.2–5 | Aliases, enum symbols, parameters and attributes | Cycles, uniqueness and value resolution |
| 6.7–8 | No additional tokens | Implicit hardware and active values |
| 7.1, 7.3.2 | No additional tokens | Purpose and read/write behavior |
| 7.6–8 | Command boundaries, comments, continuations, operands and numbers | Runtime state and significant overflow |
| 7.9.2–22 | Procedure names, 20 level-0 commands, options, scan data and times | Binding, arity, queues and command sequencing |
| 8.4.1–4 | Four level-1 commands, options and Tcl substitutions | Runtime results and dynamically constructed scripts |

The [editor assertions](../../../tests/vim-icl-pdl-modern/syntax/test_syntax.vim)
exercise the following context-sensitive cases in addition to the keyword inventory.

| Rule | Expected result in Vim and Neovim |
|---|---|
| 6.3.2–8 | Insert a carriage return inside a line between a declaration and a keyword-shaped name, around a comment, between a width and its base, and before a period unit. The name, number and comment groups must survive. |
| 6.3.3(b), 6.3.11 | `Source ~Module` and `Source a, Module` keep `Module` in `iclName`. In R05-keyword the instruction named `ScanInterface` leaves the nested `ActiveSignals` property intact. |
| LiU `PortGroup` | Start a new line with `Module Port ScanInPort` and check all three as `iclName`. Check a range, a comment containing a semicolon and the following declaration. An unfinished body should recover at `Instance u Of Target;`, a `ScanMux` with `SelectedBy` or a `Module` whose opening brace starts the next line. |
| 6.4.7, 6.4.11 and the LiU examples | In [Listing 8](../../../tests/cases/pass/published/liu_sib_and_chip_icl.icl), `sr` in `ScanMux mux1 sr` and the first port of `PortGroup tap_side` use `iclName`. IEEE `SelectedBy` remains a property. Check [keyword-shaped members](../../../tests/cases/ours/module/portgroup_keyword.icl) and all three [broadcast names](../../../tests/cases/ours/instance/broadcast_list.icl). |
| 6.4.17 | In [generic controller text](../../../tests/cases/ours/access_link/generic_raw.icl), `<D>` and `$var` stay literal. Apostrophes in separate generic payloads must leave any declaration between them visible. A double-quoted brace stays in `iclString`. The [following standard link](../../../tests/cases/ours/syntax_edges/access_link/generic_then_standard.icl) regains its ICL groups. |
| 6.4.17, incomplete input | A simple final `Module` at column one can restore highlighting after an unfinished generic link. The check allows one level of nested braces and excludes quotes, slashes and trailing declarations. A complete controller can contain a literal module. |
| 6.5.3 | A direct jump to a member after 200 entries still treats `Module = 201` as an assignment, including intervening comments. |
| 7.5.3 and 7.7–8 | In `iWrite u0xAA.reg0xBB[7:0] 0x12`, both suffixes belong to identifiers. The range and final value keep `tclNumber`. Check enum names, defaults, literal expansions, variables and mixed-radix indices. Compare `set reg0xFF 0x01` with the editor's Tcl syntax. |
| 7.9.3, Level 1 and P4 | In `iRead STD_1687_2014`, the target is a name. The version group requires a complete literal after `-version`. Check bare and braced values, procedure names and a longer word sharing the same prefix. Test continuations next to both list delimiters. A continued quoted value must keep its Tcl group and leave the next command visible. |
| 7.5.3, 7.8 | In M07, `a[0b1:0x1]` uses `pdlNumber` for the binary index and `tclNumber` for the hex index. Either endpoint can be a formal argument, as in `r[$hi:0b1]` or `bus[0b11:$lo]`. A separate `[$cmd]` remains a Tcl substitution. |
| 7.6(k), 7.9.21 | A nested or multiline braced note can include a semicolon, a literal quote, an escaped brace or a command spelling. Check the next switch and the next command after 24 nested pairs. An unfinished note followed by a command and another declaration must leave both visible. |
| 7.6(k), Level 1 and P4 | Check `{iRead} r 0b11`, `"iProc" run {iReset} {# body` and `set x ["iGetStatus" -clear]`. The same quoted words in Tcl expressions and loop data keep their string group. An unknown quoted command must leave the next line visible. |
| 7.9.3, 7.9.16–17 and Tessent | Check `-version {STD_1687_2014}`, `-time {1.0e-3s}` and `iClockOverride ck -period {400ns}`. Include literal list expansion and line continuations. In `iNote {400ns}` and `iNote {wait 2.0ps}`, the suffix stays plain. |
| 7.9.12, 8.4.3 and Tessent | The option must end at a word boundary. Check `-si.bad`, `-clear-pending` and `-after$delay` against their complete forms. Only the complete scan switch activates grouped vector highlighting. |
| K04 | In `{*}{{iGetStatus} -clear}` the switch retains its group inside a substitution. Check the body of an expanded `iProc` and reject false option colors after an unknown command. |
| 7.6(k)(2), 7.9.5 | Names and defaults in a braced procedure argument list remain data even if they spell `iApply`, `iCall` or `iTopProc`. Tcl variables and quoted Tessent defaults keep their own groups. The following body starts a new command. |
| 7.9.5, Tessent and Origen | Check `iProc $name`, `iTopProc run $args`, continued arguments and 24 braced levels inside a default. In the Origen form with no formal list, `iNote -comment {A}`, `iNote {before {nested} after}` and `if {$ok} { ... }` start body code. |
| 7.9.5, Q01 and Q03 | Quoted procedure names, `"$formals"` and `[list a b]` preserve Tcl groups and the initial body comment. Check 13 nested bracket pairs and a variable after an inner substitution. Only the outer closing bracket advances to the next field. A PDL command after a semicolon inside a substitution is still a command. |
| 7.9.5, S02 and T11 | In `iProc {*}{run {} {iApply;}}`, the expansion marker keeps its Tcl group, `run` uses the procedure group and `iApply` starts the body. Also check a continued default in the expanded formal list. |
| 7.9.8, S02 | In `iCall {*}[list read 0b1]`, `read` is a procedure even though Tcl has a command by that name. Test braced targets and continued calls too. A quoted target stays a Tcl string. |
| 7.6(k)(5) | The first `#` immediately inside a procedure body starts a comment, including after continued whitespace. [The comments fixture](../../../tests/cases/ours/pdl/golden/comments.pdl) also checks a literal `#` in quoted text. |
| 7.6(k)(2) | In P53, `iRead iWrite` treats `iWrite` as an operand. This also applies to Tessent spellings such as `iTopProc`. |
| 7.6(k)(6) | A backslash-newline after `iCall`, `iProc` or `iTopProc` carries procedure highlighting. A bare newline ends the command. |
| 7.6(k)(5–6) | H15-even-cr and H15-odd-cr distinguish escaped backslashes from comment continuations at the start of a line or after a semicolon. |

### Provisions without parser examples

The 155 entries with an empty examples field share 80 checks in
[the corpus probes](../../../tests/vim-icl-pdl-modern/syntax/corpus_probes.json).
Each link opens the source for a related token. The probes identify its line
and check the group in both editors. For example, the editor can color a
register's `ResetValue` property. It cannot establish what happens at reset.
Grouped letters refer to separate entries in the clause index.

| Clause and letters | Token in fixture | Expected group |
|---|---|---|
| 6.3.3(c) | [`PortGroup`](../../../tests/cases/ours/module/portgroup_keyword.icl) | `iclDeclaration` |
| 6.4.4(f) | [`UseNameSpace`](../../../tests/cases/standard/module/namespace_file1.icl) | `iclDeclaration` |
| 6.4.5(i) | [`ScanInPort`](../../../tests/cases/standard/scan_in_port/example.icl) | `iclPort` |
| 6.4.5(j) | [`ShiftEnPort`](../../../tests/cases/standard/shift_en_port/example.icl) | `iclPort` |
| 6.4.5(k, l) | [`Module`](../../../tests/cases/standard/scan_register/example.icl) | `iclTypeKeyword` |
| 6.4.6.3(a, b) | [`ShiftEnPort`](../../../tests/cases/standard/shift_en_port/example.icl) | `iclPort` |
| 6.4.6.6(d) | [`DefaultLoadValue`](../../../tests/cases/standard/data_in_port/examples.icl) | `iclProperty` |
| 6.4.6.7(e) | [`DataOutPort`](../../../tests/cases/standard/data_out_port/status.icl) | `iclPort` |
| 6.4.6.8(c) | [`ToShiftEnPort`](../../../tests/cases/standard/to_shift_en_port/example.icl) | `iclPort` |
| 6.4.6.11(b, c) | [`SelectPort`](../../../tests/cases/standard/select_port/example.icl) | `iclPort` |
| 6.4.6.13(a, b, c) | [`ResetPort`](../../../tests/cases/standard/reset_port/example.icl) | `iclPort` |
| 6.4.6.14(c, e, f) | [`ToResetPort`](../../../tests/cases/standard/to_reset_port/example.icl) | `iclPort` |
| 6.4.6.15(b) | [`TMSPort`](../../../tests/cases/standard/tms_port/example.icl) | `iclPort` |
| 6.4.6.16(c, f) | [`ToTMSPort`](../../../tests/cases/standard/to_tms_port/example.icl) | `iclPort` |
| 6.4.6.17(a) | [`TCKPort`](../../../tests/cases/standard/tck_port/example.icl) | `iclPort` |
| 6.4.6.18(b) | [`ToTCKPort`](../../../tests/cases/standard/to_tck_port/example.icl) | `iclPort` |
| 6.4.6.19(a) | [`ClockPort`](../../../tests/cases/standard/clock_port/example.icl) | `iclPort` |
| 6.4.6.20(f) | [`Period`](../../../tests/cases/standard/to_clock_port/example.icl) | `iclProperty` |
| 6.4.6.20(h) | [`FreqMultiplier`](../../../tests/cases/standard/to_clock_port/example.icl) | `iclProperty` |
| 6.4.6.20(i) | [`FreqDivider`](../../../tests/cases/standard/to_clock_port/example.icl) | `iclProperty` |
| 6.4.6.20(j) | [`3400ps`](../../../tests/cases/standard/to_clock_port/example.icl) | `iclNumber` |
| 6.4.6.21(a) | [`TRSTPort`](../../../tests/cases/standard/trst_port/example.icl) | `iclPort` |
| 6.4.6.22(a, d, f, g) | [`ToTRSTPort`](../../../tests/cases/standard/to_trst_port/example.icl) | `iclPort` |
| 6.4.6.23(c) | [`ToIRSelectPort`](../../../tests/cases/standard/to_ir_select_port/example.icl) | `iclPort` |
| 6.4.6.25(b) | [`WriteEnPort`](../../../tests/cases/standard/write_en_port/example.icl) | `iclPort` |
| 6.4.6.26(b, c) | [`ReadEnPort`](../../../tests/cases/standard/read_en_port/example.icl) | `iclPort` |
| 6.4.7(r, x) | [`AllowBroadcastOnScanInterface`](../../../tests/cases/standard/instance/ieee_examples.icl) | `iclProperty` |
| 6.4.7(t, u) | [`Instance`](../../../tests/cases/standard/instance/ieee_examples.icl) | `iclDeclaration` |
| 6.4.8(a, j, k, l, m, n, o, r) | [`ScanRegister`](../../../tests/cases/standard/scan_register/example.icl) | `iclDeclaration` |
| 6.4.8(h, q) | [`ResetValue`](../../../tests/cases/standard/alias/standard_examples.icl) | `iclProperty` |
| 6.4.9(f, g, h, i, o) | [`DataRegister`](../../../tests/cases/standard/data_register/selectable.icl) | `iclDeclaration` |
| 6.4.9(l) | [`AddressValue`](../../../tests/cases/standard/data_register/addressable.icl) | `iclProperty` |
| 6.4.9(n) | [`WriteDataSource`](../../../tests/cases/standard/data_register/selectable.icl) | `iclProperty` |
| 6.4.9(y) | [`<D>`](../../../tests/cases/standard/data_register/callback.icl) | `iclConstant` |
| 6.4.9(z) | [`<R>`](../../../tests/cases/standard/data_register/callback.icl) | `iclConstant` |
| 6.4.10(i) | [`LogicSignal`](../../../tests/cases/standard/logic_signal/examples.icl) | `iclDeclaration` |
| 6.4.11(c) | [`ScanMux`](../../../tests/cases/standard/scan_mux/compare.icl) | `iclDeclaration` |
| 6.4.13(c) | [`ClockMux`](../../../tests/cases/standard/clock_mux/clock_select.icl) | `iclDeclaration` |
| 6.4.14(c, d) | [`OneHotScanGroup`](../../../tests/cases/ours/one_hot_scan_group/repeat.icl) | `iclDeclaration` |
| 6.4.15(e) | [`OneHotDataGroup`](../../../tests/cases/standard/one_hot_data_group/addressed.icl) | `iclDeclaration` |
| 6.4.16(a, m) | [`ScanInterface`](../../../tests/cases/standard/scan_interface/interfaces.icl) | `iclDeclaration` |
| 6.4.16(c) | [`Chain`](../../../tests/cases/standard/scan_interface/interfaces.icl) | `iclProperty` |
| 6.5.2(i) | [`AccessTogether`](../../../tests/cases/standard/alias/standard_examples.icl) | `iclProperty` |
| 6.7(a) | [`ShiftEnPort`](../../../tests/cases/standard/shift_en_port/example.icl) | `iclPort` |
| 6.7(b) | [`AllowBroadcastOnScanInterface`](../../../tests/cases/standard/instance/ieee_examples.icl) | `iclProperty` |
| 6.7(c) | [`TMSPort`](../../../tests/cases/standard/tms_port/example.icl) | `iclPort` |
| 6.8(a, b) | [`ActivePolarity`](../../../tests/cases/standard/reset_port/example.icl) | `iclProperty` |
| 7.1(a) | [`iProcsForModule`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.3.2(a) | [`iRead`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.3.2(b) | [`iWrite`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(c) | [`iWrite`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(d) | [`iRead`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(e) | [`iState`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(f) | [`0Bxx01`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlNumber` |
| 7.6(g, h) | [`iApply`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(i) | [`iScan`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.6(l) | [`iReset`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.8(a) | [`0Bxx01`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlNumber` |
| 7.8(b) | [`0X1A`](../../../tests/cases/standard/pdl/commands.pdl) | `tclNumber` |
| 7.9.5(c) | [`iProc`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.8(j) | [`iCall`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.9(a, c) | [`iReset`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.9(e) | [`-sync`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.10(d, e, f) | [`iRead`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.11(d, e, f) | [`iWrite`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.12(d) | [`-si`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.12(e) | [`-so`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.12(f) | [`iScan`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.12(i) | [`-stable`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.13(c) | [`-capture`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.13(f) | [`-update`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.13(h, i, k, l, m, n) | [`-broadcast`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.13(o, p) | [`iOverrideScanInterface`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.14(a, b) | [`iApply`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.14(d) | [`-together`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.15(b) | [`iClock`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.16(e) | [`-source`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.17(f) | [`iRunLoop`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.18(b) | [`-begin`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.18(e, h, i, j) | [`iMerge`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.18(g) | [`-end`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.19(b, c, d, e, f) | [`iTake`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.20(b, c, d, e, f) | [`iRelease`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.21(b) | [`iNote`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.21(c) | [`-comment`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.21(d) | [`-status`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 7.9.22(d, i) | [`iState`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 7.9.22(e) | [`-LastWrittenValue`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 8.4.1(d, e, i, j, k, n) | [`iGetReadData`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 8.4.1(l, m) | [`-hex`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 8.4.2(a, e) | [`iGetMiscompares`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |
| 8.4.2(h) | [`-bin`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlOption` |
| 8.4.3(a, c) | [`iGetStatus`](../../../tests/cases/standard/pdl/commands.pdl) | `pdlCommand` |

### Tcl inheritance

For [requirement P4](../../requirements.md#product-behavior), pair each new
[PDL highlighting rule](../../vim-icl-pdl-modern/vim-icl-pdl-modern.md#pdl-syntax-highlighting)
with a PDL example and a Tcl example that must retain its native groups.
For example, check `-time` in both `iRunLoop -time 400ns` and `set flag -time`.

The same script is opened with native Tcl syntax and with PDL syntax. The
tests compare each character's syntax group, including in braced data,
nested substitutions, comments and ordinary Tcl options. They also check
that PDL options stop at the command boundary and survive line continuations.
The [literal data fixture](../../../tests/cases/ours/pdl/golden/literal_data.pdl)
contains a literal `iWrite` inside a Tcl assignment. The Origen `0x1` probe
checks native `tclNumber` while PDL binary and unknown digits use `pdlNumber`.

The [level-1 expansion cases](../src/pdl/pdl-block-review.md#literal-level-1-commands)
cover S02 and T11. In `iGetStatus {*}{-clear}`, Tcl highlights `{*}` and PDL
highlights `-clear`. K04 also checks braced words and `{*}[list ...]` in
`iPDLLevel`. A plain Tcl `list` outside the PDL command keeps its native
syntax. Check braced scan switches, multiline lists, and recovery on the
next command after an unfinished expansion.

For 7.9.3, 7.9.12, 7.9.17 and the Tessent period option, check literal
`"-version"`, `"-si"`, `"-so"`, `"-time"` and `"-period"`. The switches
keep `tclString`. When checking against the strict parser, start with
`iPDLLevel 1 -version STD_1687_2014`. It accepts a quoted version
switch in a subsequent Level 1 command and rejects it in the initial
declaration. Check the following braced version, vector or duration
against its unquoted switch. Only a complete grouped scan vector takes
precedence over Tcl string coloring. Include `"-si.bad"`, `"-si$mode"`,
`"0b11 $bits"` and ordinary Tcl lists as controls.

Repeat with the switch as the last list item, the value as the first
item of a second list, and a backslash continuation before the list.
In `iScan tap 4 {*}{-si} {*}{{0b11 00}} -stable`, check both halves of
the vector and the final switch. The expansion rules look back at most
32 bytes for the adjacent option. Check Tcl variables, commands after
semicolons and the line following the expansion.

K04 and T11 exercise empty and nonempty command expansions, quoted
commands and arguments split between expansions. With `puts {*}{iRead r}`,
the list supplies data. With `{*}{iRead r}`, the first word is a command.
For K04 and K05, keep vertical tabs and form feeds on the original physical
line. Strict level 0 rejects some of these inputs. Compatibility highlighting
still shows the command and options. Test both separators before a comment,
procedure target, formal list and scan value. Check that a dynamic quoted
vector keeps its Tcl string and variable groups, while a literal grouped
vector receives the PDL number group. D11 and K05 describe the stricter
level-0 separator rules. Repeat with a separator before `{*}`, between
`list` and its first word, and inside a grouped scan value.

The Tcl comparison includes nested braced data, list items separated by
plain words or variables and `puts -nonewline` with a channel. A quoted
word following a braced value keeps its Tcl string group. Comments and
strings in the list must leave the following command visible.

Compare `foreach` and `lmap` list values with native Tcl, including
multiline lists, nested data and a second variable and list pair.
The loop body can start with a PDL command. In
`foreach [iGetStatus] {1 2} {iApply}`, both commands must be visible.
A procedure named `foreach` still has a script body. Repeat with 24
nested braces, a second list and vertical tab or form feed separators.
The first statement after an unfinished `proc helper {arg` or
`foreach x {a b` must remain visible.

In `proc ns::helper {{iReset {iApply}}} {iRead pin}`, only the body
executes PDL. Compare quoted first elements in braced data with native
Tcl. The brackets in `set x {"[iGetStatus -clear]"}` must resolve to
the native Tcl embedded statement color. Repeat after another list item,
with a braced option, in a loop list, a procedure default and a note.
Check that the next command is visible. Remove the outer braces and
verify that the command and option receive their PDL colors, including
in a quoted argument list supplied to `iProc`. In
`set a [list [iGetStatus -clear] {iWrite}]`, the substitution runs
and the next list item remains literal.

In `eval [list iRead r]` and `{*}[list iRead r]`, the first literal item
receives command highlighting, including inside a Tcl substitution. In
`puts {*}[list iRead r]` it remains data. No test executes the commands.

### Tcl control flow and data in Level 1

Check the [PDL frontend](../../src/pdl/pdl-tools.md) for the distinction
between expression operands, literal lists and script bodies. Compare
these cases with Tcl syntax in each editor.

| Context | Expected result |
|---|---|
| `switch -- $op {iRead {iWrite pin 0b1} default {iReset}}` | The pattern stays literal, `default` retains `tclLabel` and both bodies start PDL commands. Repeat with quoted and braced patterns, a fall-through dash, multiline cases, `-glob` and `-regexp -matchvar`. |
| `switch [iGetStatus -clear] {iRead {iWrite r 0b1}}` | The subject has a command and an option. The pattern stays plain and the body has a command and a number. Repeat with a nested substitution. |
| Literal case patterns | Keep `[ab]*`, `a\ b` and `a;b` together. Check a following braced pattern such as `{iRead}`, a quoted body with leading whitespace and the next command. |
| `switch` comments | A leading comment belongs to its script. In `string length {#data}` inside a case, `#data` is an argument. Check the next case and subsequent lines. |
| `if {$name eq {iRead}} {iApply}` | Keep the comparison operand plain and highlight the body. Check leading comments after `if`, `elseif` and `while`. A word such as `if` inside `concat` must leave a subsequent `{#value}` literal. |
| `then` and `else` | Check a leading comment in each script. A semicolon inside a body preserves the branch. In `if {$x} {iApply}; concat {data} else {#value}; iRead r`, the first separator ends the conditional and the final command stays visible. |
| `dict set d op {iRead}` | Braced values are data. In `dict for {k v} $d {iApply}` the final word is a body. |
| `set a [list [list [iRead a]] {iApply}]` | The inner command remains executable. A nested substitution or intervening list item must leave the following braced value literal. |

For Level 1, repeat these checks with globally qualified Tcl commands.
The [frontend](../../../src/pdl/pdl_document.cc) recognizes global prefixes
on builtins such as `::set`, `::proc` and `::switch`. The editor also checks
the literal list constructors and data commands in the table below.

| Context | Expected result |
|---|---|
| `::set x [::list {iRead}]` and `::dict set d key {iRead}` | The value remains data. Keep the Tcl command groups. |
| `::foreach n {iRead} {iApply}` and `::proc f {iRead} {iApply}` | Only the body invokes a command. Repeat with `::lmap`, a computed `::switch` subject and comments in `::if` and `::while` bodies. |
| `::eval [::list iGetStatus -clear]` and `{*}[::list iGetStatus] -clear` | Color the verb and option. Repeat in a quoted substitution and with a braced `iCall` and literal procedure name. |
| `iScan tap 4 {*}[::list -si] {*}[::list {0b11 00}]` | Carry the option across the list boundary. Repeat with a continuation immediately after `list` and an empty list before a switch. |
| `iGetStatus {*}[list-other -clear]` | Keep the substitution in Tcl. Check `list::custom`, `ns::list` and a backslash escape inside the command word. A qualified `::iWrite` does not introduce a PDL command. |

Check list items and dictionary keys containing quoted and escaped
semicolons after a substitution. In
`dict create [set x [list 1]; set x] {iWrite}; iReset`, the nested
bracket must leave `iWrite` literal and `iReset` executable.
Compare `["iOther" 0b1]` with `["iGetStatus" -clear]` inside a list.
Only the known command gets PDL colors. Check the following line too.

Direct PDL commands and literal expansions share the `pdlWords` syntax
cluster. Check both paths for options, indices, constants and braced values.
Tcl substitutions and variables still depend on the enclosing command.

### Procedure declarations and expanded commands

The [procedure cases](../src/pdl/pdl-block-review.md#procedure-declarations-across-levels)
and [literal expansions](../src/pdl/pdl-block-review.md#literal-level-1-commands)
exercise several ways to supply the same field. The checks use the group
at the indicated word. Tcl substitutions remain unevaluated.

| Rule or control | Input | Expected groups |
|---|---|---|
| 7.6(k)(2) | `iRead-other`, `iReset::helper`, `iApply$mode` | Preserve native Tcl groups across the entire line, including switches. |
| 7.9.5, Q03 | `iProc {read} {iApply} {iRead r}` | `read` is a procedure, `iApply` is a formal and `iRead` is a command. Apply the same test to Tessent `iTopProc`. |
| 7.9.5, Q01 | `iProc f {iRead} $body` | `iRead` remains data with a variable, quoted or computed body. The Origen form with no formal list still starts a script. |
| 7.9.5, Q01 | `iProc f {*}$empty {iRead} {iApply}` | The two explicit fields supply formals and body. With only one remaining field the expansion can supply formals. |
| 7.9.5, P4 | `iProc f [getargs 0b1] {iApply}` | The number keeps its Tcl group. In `iProc f {{x 0b1}} {iApply}` it uses `pdlNumber`. Also check nested substitutions and initial body comments. |
| K04, S02 and T11 | `{*}{} "iGetStatus" -clear`, `{*}[list {iCall}] read 0b01` | A wrapped command keeps its next field even when the list ends before the field. An unknown quoted word stays a Tcl string. |
| 7.6(k), P4 | `set x "[eval [list {iGetStatus} -clear]]"` | Check the command and option inside the quoted substitution. An ordinary Tcl list keeps its data groups. |
| 7.9.5, Q03 | `iProc run$mode {iReset} {iApply}`, `iTopProc run[format "%s" $x] {iWrite} {iRead pin}` | Preserve the substitution, the formal list and the executable body when a computed name starts with a literal prefix. |
| 7.9.8 | `iCall u.top.ns::run 0b1`, `iCall u.run$mode 0b1` | Highlight the complete literal procedure path. Keep the computed prefix plain, the variable in its Tcl group and the argument in `pdlNumber`. |
| 7.9.8, S02 | `iCall {*}[list run-other 0b1]` | The prefix `run` must not receive a procedure color. |
| 7.9.8, S02 | `{*}[list iCall] read 0b1` | The literal target uses `pdlProcedure`. Quoted and braced expansions also retain the target and argument colors. |
| 7.9.3, K04 and T11 | `{*}{{iRunLoop} 4} -tck` | The switch belongs to the command. A continued list also retains its switches and version marker. |

The syntax suite checks each of the 32 command spellings in seven positions
and each of the 39 switches after three different prefixes. These inventory
tests deliberately combine tokens without checking command signatures.

### Extension checks

- [Tessent examples](../../../tests/cases/pdl_eda/README.md#compatibility-evidence)
  and the 2023.4 Shell reference add six commands, plus `iEvent` and
  `iGoToTapState` in generated files. The option tests cover `-end_in_pause`,
  `-persistent`, `-ignore_when_value_already_present`, `-skip_model_state_simulation`,
  `-period`, `-error_on_conflict`, `-after`, `-release` and `-not_persistent`.
  The following operand checks use the Shell reference command usage
  and examples, along with the generated TAP commands in the fixtures.
  - For [clock periods](../../src/pattern/pattern-generation.md#system-clock-override-snapshots),
    check all seven units from `as` to `s` in separate words. In
    `iClockOverride ck -period 1.25e-2 ps`, the amount retains `tclNumber`
    and the unit uses `pdlPeriodUnit`. Include braced words, a variable
    amount, a line continuation and literal lists. An attached `10ns`
    remains a single `pdlNumber`.
  - After `iWrite reg 1 -ignore_when_value_already_present`, check
    `auto`, `off` and `on` for `pdlWriteMode`. Repeat with quoted switches,
    braced modes and expansions. Quoted modes remain Tcl strings and
    ordinary `set` assignments keep the native boolean group.
  - Check `iForcePort` and `iComparePort` with `-after DRSHIFT:DREXIT1`
    and a braced list of transitions across lines. Each literal state uses
    `pdlTapState`. Check `IDLE`, `DRPAUSE` and `IRPAUSE` in generated
    `iGoToTapState` commands. Longer names, register operands and note
    text stay outside this group. These checks cover state spelling,
    leaving the legality of transitions to the tools.
  ICL tests distinguish the conditional colon from ranges and namespace scope.
- Synopsys SLM fixtures exercise `iRunLoop -tck 4` alongside IEEE count-first
  order. The corpus probes check `synopsys_access` as an attribute name.
- [Origen examples](../../../tests/cases/pass/origen/README.md) exercise
  `#include` and lowercase `of`. IEEE based numbers take precedence over
  ambiguous single quotes. The [Honza255 comparison](../src/icl/honza-icl-comparison.md)
  records grammar differences. A vendor or open-source subset never removes
  an IEEE spelling from the highlighting tests.

## Verification and packaging

```sh
make vim-plugin-check
make vim-plugin-dist
```

The test runner copies only the plugin into a temporary location and checks
syntax groups, cross-language separation, strings/comments, declaration names,
keyword coverage, filetype detection, user highlight overrides, local-option
undo and indentation preservation in Vim and Neovim. It also uses real installed
vim-plug with filetype lazy loading. Set `VIM_PLUG=/path/to/plug.vim` if needed;
missing editors or vim-plug are reported as skipped. No network is needed.
The tests are included in `make check-dynamic`.
The full check runs them after corpus-generating tests have finished, including
under parallel Make, so fixtures cannot be rewritten during the editor scan.

The corpus tests recursively discover **every `.icl` and `.pdl` file currently
under `tests/`**, including negative fixtures, golden outputs, and any generated
cases present at run time. They open each file read-only in both Vim and Neovim,
verify language detection and syntax loading, and query syntax at the first
nonblank and final byte of every line, with the long-line syntax limit disabled.
Files are batched into one editor process per language and buffers are wiped
between files. SHA-256 checks confirm that input contents remain unchanged.
Modelines are disabled; no corpus PDL is executed.

`tests/vim-icl-pdl-modern/syntax/corpus_probes.json` adds hand-checked token expectations
on existing IEEE, Tessent, and Synopsys examples. Each entry specifies a unique
line substring, a token substring, and its expected syntax group. These check
declarations, commands, numeric literals, comments, strings, Tcl variables and
command substitutions. The full-file scans detect loading and highlighting
engine errors; only these explicit probes and the separate constructed tests
assert particular colors/groups. They do not prove every token is highlighted
correctly, nor validate the input language's grammar.

Run just the collected-file checks with:

```sh
python3 tests/vim-icl-pdl-modern/test_plugin.py Corpus -v
```

The command prints file, line, probe and elapsed-time counts for each editor and
language. Generated cases are not prerequisites and are not recreated by this
test; a fresh checkout therefore has fewer inputs. No corpus copies or editor
reports are committed. Manifest files and reports live in temporary directories.

The archive `build/dist/vim-icl-pdl-modern.tar.gz` contains only the standalone
plugin. It can be unpacked into a native package directory. It is a generated
artifact and must not be committed.

## Syntax coverage

The checks open ICL and PDL with native packages and vim-plug, including PDL
first and different Tcl plugin loading orders. Both editors query maintained
and locally generated corpus files. The syntax suite includes 10,000-line inputs
and tests ICL keywords, PDL options and substitutions. It also times a
single line of 1,600 braced Tcl list items with `synmaxcol=0`. The final
`iApply` stays data and the next line starts a PDL command. Compare elapsed
times on the same host and editor because load affects the measurements.
The longer case has 20,000 braced identifiers followed by a nested item
and a command after the semicolon. Check the last identifier, nested
data and following command. The syntax rule groups at most 128 simple
items per match to bound the regex stack. Alternate plain and braced
words up to this boundary, then check a variable, a quoted value, another
braced word and a command after a semicolon.
A second list places 5,000 plain words before a braced value to exercise
the default pattern memory limit. Also check 5,000 leading spaces before
a verb, a list expansion and a line continuation.
A line with 400 copies of `set x [list iRead]` followed by
`eval [list iApply]` checks that the final `iRead` is data and `iApply`
is a command. To check scaling, compare this line with 200 copies using
the same editor and column settings.
The script timing covers two long lines
with 400 Tcl conditionals and 400 PDL notes respectively. Check the last
command and the data after it to catch incomplete highlighting.
