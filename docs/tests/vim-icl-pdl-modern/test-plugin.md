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
| 6.3.3(b), 6.3.11 | `Source ~Module` and `Source a, Module` keep `Module` in `iclName`. In R05-keyword the instruction named `ScanInterface` leaves the nested `ActiveSignals` property intact. |
| 6.4.7, 6.4.11 and the LiU examples | In [Listing 8](../../../tests/cases/pass/published/liu_sib_and_chip_icl.icl), `sr` in `ScanMux mux1 sr` and the first port of `PortGroup tap_side` use `iclName`. IEEE `SelectedBy` remains a property. Check [keyword-shaped members](../../../tests/cases/ours/module/portgroup_keyword.icl) and all three [broadcast names](../../../tests/cases/ours/instance/broadcast_list.icl). |
| 6.4.17 | In [generic controller text](../../../tests/cases/ours/access_link/generic_raw.icl), `<D>` and `$var` stay literal. The [following standard link](../../../tests/cases/ours/syntax_edges/access_link/generic_then_standard.icl) regains its ICL groups. |
| 6.4.17, incomplete input | A simple final `Module` at column one can restore highlighting after an unfinished generic link. The check allows one level of nested braces and excludes quotes, slashes and trailing declarations. A complete controller can contain a literal module. |
| 6.5.3 | A direct jump to a member after 200 entries still treats `Module = 201` as an assignment, including intervening comments. |
| 7.5.3, 7.8 | In M07, `a[0b1:0x1]` uses `pdlNumber` for the binary index and `tclNumber` for the hex index. Brackets containing a Tcl command still introduce a substitution. |
| 7.6(k)(2), 7.9.5 | Names and defaults in a braced procedure argument list remain data even if they spell `iApply`, `iCall` or `iTopProc`. Tcl variables and quoted Tessent defaults keep their own groups. The following body starts a new command. |
| 7.9.5, Tessent and Origen | Check `iProc $name`, `iTopProc run $args`, continued arguments and two braced levels inside a default. In the Origen form with no formal list, `iNote -comment {A}` and `if {$ok} { ... }` start body code. |
| 7.9.5, Q01 and Q03 | Quoted procedure names, `"$formals"` and `[list a b]` preserve Tcl groups and the initial body comment. A PDL command after a semicolon inside a substitution is still a command. |
| 7.9.5, S02 and T11 | In `iProc {*}{run {} {iApply;}}`, the expansion marker keeps its Tcl group, `run` uses the procedure group and `iApply` starts the body. Also check a continued default in the expanded formal list. |
| 7.9.8, S02 | In `iCall {*}[list read 0b1]`, `read` is a procedure even though Tcl has a command by that name. Test braced targets and continued calls too. A quoted target stays a Tcl string. |
| 7.6(k)(5) | The first `#` immediately inside a procedure body starts a comment, including after continued whitespace. [The comments fixture](../../../tests/cases/ours/pdl/golden/comments.pdl) also checks a literal `#` in quoted text. |
| 7.6(k)(2) | In P53, `iRead iWrite` treats `iWrite` as an operand. This also applies to Tessent spellings such as `iTopProc`. |
| 7.6(k)(6) | A backslash-newline after `iCall`, `iProc` or `iTopProc` carries procedure highlighting. A bare newline ends the command. |
| 7.6(k)(5–6) | H15-even-cr and H15-odd-cr distinguish escaped backslashes from comment continuations at the start of a line or after a semicolon. |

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

K04 and T11 exercise empty and nonempty command expansions, quoted
commands and arguments split between expansions. With `puts {*}{iRead r}`,
the list supplies data. With `{*}{iRead r}`, the first word is a command.
For K04 and K05, keep vertical tabs and form feeds on the original physical
line. Strict level 0 rejects some of these inputs. Compatibility highlighting
still shows the command and options.

The Tcl comparison includes nested braced data, list items separated by
plain words or variables and `puts -nonewline` with a channel. A quoted
word following a braced value keeps its Tcl string group. Comments and
strings in the list must leave the following command visible.

In `eval [list iRead r]` and `{*}[list iRead r]`, the first literal item
receives command highlighting, including inside a Tcl substitution. In
`puts {*}[list iRead r]` it remains data. No test executes the commands.

### Extension checks

- [Tessent examples](../../../tests/cases/pdl_eda/README.md#compatibility-evidence)
  and the 2023.4 Shell reference add six commands, plus `iEvent` and
  `iGoToTapState` in generated files. The option tests cover `-end_in_pause`,
  `-persistent`, `-ignore_when_value_already_present`, `-skip_model_state_simulation`,
  `-period`, `-error_on_conflict`, `-after`, `-release` and `-not_persistent`.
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
