# Vim and Neovim verification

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

The [Vimscript checks](../../vim-icl-pdl-modern/vim-icl-pdl-modern.md#vimscript-settings-and-syntax-groups)
compare exact syntax group names with the default settings and with
`g:icl_pdl_modern_syntax_groups = 1`. They also reload filetype detection
twice and check that custom hooks and filetype detection each run once
per new ICL or PDL buffer.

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
engine errors. The probes, validation inputs and constructed tests check
particular groups. These checks leave some tokens untested and do not
validate the input language's grammar.

The same editor sessions also load the 5,555 [IEEE validation inputs](../../../tests/cases/ieee1687/validation.json)
as text in a scratch buffer. The runner derives statement and command names
from [rules.csv](../../../tests/cases/ieee1687/rules.csv) and also checks
ICL properties and `RefEnum`. Each editor checks the first and last bytes
of 38,293 ICL words and 43,886 PDL commands or lookalikes. These 164,358
checks include ten words used as names, opaque generic link text or
quoted data. Review new ambiguous examples in their source context.
The report counts these checks under `rule_probes` separately from file
probes. The suite checks rendering for positive and negative fixtures.

The rule-link test checks that each linked provision has at least one
probed declaration or command in the correct language. When the subject
names a statement or command, the test looks for that spelling among
the checked words. Clauses 6.4.6.3(c), 6.4.6.4(c) and 6.4.6.5(c) permit
omitted ports in internal modules, so the test looks for an example with
a scan register and the port absent. Clause 6.4.6.11(d) on page 94 refers
to `ToSelectPort` under the `SelectPort` heading.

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
and tests ICL keywords, PDL options and substitutions. Use the verification
commands above for the standalone archive and plugin-only installation.

### IEEE 1687-2014 highlighting checklist

These checks use the syntax groups returned by each editor. The two languages
are tested independently. The page numbers below refer to the printed edition.

| Clause | What the tests check |
| --- | --- |
| 6.3.3, 6.3.10, pp. 60, 65–68 | Substitute 92 fixture names plus two Tessent port spellings into 58 [ICL templates](../../../tests/cases/ours/keyword_contexts/README.md) and check all 6,674 declaration and reference positions. |
| 6.3.5–6.3.9, pp. 61–65 | Check decimal, binary and hex literals, parameter widths, whitespace, embedded comments and strings. Check the module name in the [mixed line ending fixture](../../../tests/cases/ours/lexical/crlf.icl) and retained carriage returns in expressions and callback names. |
| 6.3.11–6.3.12, pp. 68–72 | Preserve identifier colors through inversion, hierarchy dots and comments. |
| 6.4.2–6.4.7, pp. 73–112 | Check namespace and module names, all 26 port forms, clock units, instance types, input connections and broadcast references. |
| 6.4.8–6.4.9, pp. 113–121 | Distinguish source and reset names, callback module paths, procedures, parameters and placeholders. |
| 6.4.10–6.4.15, pp. 122–129 | Check logic operands, mux selectors, branch values and group declarations. |
| 6.4.16–6.4.17, pp. 130–135 | Check port, chain, BSDL entity and instruction names. Distinguish named interfaces from AccessLink lists and generic free text. Check both group settings for `Of`. |
| 6.5.2–6.5.5, pp. 135–141 | Check alias paths, enum definitions and member names, parameters and attributes. Query the last member first in both a 16-state enum and a 257-member enum. |
| 7.6(k), p. 153 | Check all 24 command spellings plus `on` and `off` as [write targets](../../../tests/cases/upstream/pdl/block_review/keyword_names.pdl). Check semicolons, [comments at procedure entry](../../../tests/cases/ours/pdl/golden/comments.pdl), newlines and explicit continuations. |
| 7.7–7.8, pp. 154–156 | Check [vector names](../../../tests/cases/standard/pdl/syntax_properties.json), bracket and parenthesis pairs, Tcl-escaped brackets, malformed ranges, radix prefixes, grouped scan data, argument references and fractional times. Query the tail of a 1,028-bit scan vector first in both syntax modes. |
| 7.9.3–7.9.8, pp. 158–163 | Check the version constant, namespace options, procedure parameters with defaults, continued declarations and qualified calls. Check names following numbers or simple variables in call arguments. Check the reset marker in `iPrefix -` and `iUseProcNameSpace -`, including continuations. |
| 7.9.9–7.9.14, pp. 164–174 | Check read and write operands, scan options and data, reset, override and apply switches. Use the override production on p. 171. |
| 7.9.15–7.9.22, pp. 174–182 | Check clock, loop, merge, resource, note and state vocabulary. Preserve quoted note text. |
| 8.1–8.4, pp. 182–188 | Check the four level-1 commands, output formats, status and failure switches. Exercise [literal Tcl data](../../../tests/cases/ours/pdl/golden/literal_data.pdl), continued quotes and command-like arguments after substitutions, including `${arg}` and `reg[${hi}:${lo}]`. |

For 8.2, use the K05 cases in the [validation corpus](../../../tests/cases/ieee1687/validation.json)
to check Tcl separators before comments. Check that `global message` and
`variable r` leave commands following a semicolon visible. Exercise braced
argument expansions separately from expansions that supply a command.
K04 and T11 cover quoted and expanded level declarations.
In both syntax modes, vary the separator before quoted scan data, a
Tcl list item and a Tessent port target. Use space, tab, vertical tab,
form feed and carriage return. Check substitutions inside the quotes
and the first option, value or command after the closing quote.
Check [Tcl variable and backslash substitution](https://www.tcl-lang.org/man/tcl8.6/TclCmd/Tcl.htm)
with numeric and underscore-leading names and one through four backslashes
before a semicolon. Exercise empty array keys, spaces, semicolons, hashes,
escaped punctuation, nested variables and bracketed commands. Check the
operand and command after each key, including an array in a vector range.
An unfinished reference must leave later lines visible.
Check [regexp](https://www.tcl-lang.org/man/tcl8.6/TclCmd/regexp.htm),
[regsub](https://www.tcl-lang.org/man/tcl8.6/TclCmd/regsub.htm) and
[string](https://www.tcl-lang.org/man/tcl8.6/TclCmd/string.htm) with braced
patterns containing a command name, a semicolon and a hash. Check a real
substitution and a command following the pattern. Include variable names
in [info exists](https://www.tcl-lang.org/man/tcl8.6/TclCmd/info.htm)
and literal lists after [in and ni](https://www.tcl-lang.org/man/tcl8.6/TclCmd/expr.htm).
The Tessent cases check a regular expression and two adjacent list tests.
Keep the body of a procedure named after a Tcl command visible. Query long
array keys, namespace paths and gaps with `synmaxcol=0`.
For [dictionary operations](https://www.tcl-lang.org/man/tcl8.6/TclCmd/dict.htm),
check command spellings in keys, grouped data, embedded queries and loop
bodies. The Tessent processor fixture uses braced binary dictionary values.
Its `foreach` loop also pairs braced variable names with a computed input.
Use the [control-flow fixture](../../../tests/cases/ours/pdl/control_flow.pdl)
to check [lmap](https://www.tcl-lang.org/man/tcl8.6/TclCmd/lmap.htm) inputs
and [switch](https://www.tcl-lang.org/man/tcl8.6/TclCmd/switch.htm) actions.
Check a quote in a leading body comment, a pattern with a command spelling,
fall-through, a nested scan and the following command. A newline ends
an inline switch unless continued. A braced list can span lines.
Include quoted arguments containing spaces, escaped spaces and braces
in bare words, and a nested command such as `[lsort [array names missing_registers]]`
from the Tessent CPU example. Check the first comment in the script,
the following command and the next command outside the script.

For 6.3.3–6.3.5, 6.3.10 and 7.6–7.7, add punctuation to the editor's
`iskeyword` option and check namespace, hierarchy, index, arithmetic,
command and number boundaries. For 8.4.4 (p. 188), check that `iSetFail iApply -quit`
colors the message as `pdlBareMessage` and preserves the option. Check
substitutions, escaped spaces, literal brackets and the command after the message.
Check that a leading hash is text in a message and starts a comment after
a semicolon. Only the initial `iNote` argument accepts a tag, even after a
continuation. In `iNote -status -comment`, check `-comment` as message text.

For 7.6–7.7, exercise [CRLF continuations](../../../tests/cases/ours/pdl/block_review/crlf.pdl)
and construct mixed LF and CRLF buffers in both syntax modes. Check names,
procedure declarations, Tcl comments, braced data, grouped scan vectors and
the command after a blank line. In level-1 substitutions, split after
`[` and between `dict` and `get`. A quote in a computed procedure's opening
comment must leave the following commands visible.

The [nested control](../../../tests/cases/ours/pdl/golden/nested_control.pdl)
and [handler](../../../tests/cases/ours/pdl/golden/handlers.pdl) examples
inform level-1 checks for comments immediately inside a script. The tests
place quotes and closing brackets in comments, check the following commands,
and exercise a condition with 3,000 variable references. They also distinguish
a continued `#value` argument from a comment after a semicolon.

For long lines the tests set `synmaxcol=0` locally. They query the last bit
of the [4,096-bit state fixture](../../../tests/cases/ours/tessent_golden/limits/Mirror4096.pdl),
then check a 16,384-bit braced vector and 65,536-bit quoted vector with
`regexpengine=1` in both group modes. Long procedure and argument names,
deep Tcl namespace references, long gaps before procedure bodies, ICL
comments inside and outside based literals, and an Origen include path
exercise the same pattern memory limit. The tests check the next option
or command and verify that syntax loading preserves the editor's engine and
memory settings. Level-1 defaults containing `#` or `;` must leave the
following procedure body and its opening comment visible.

For 7.6(k), cross the 26 [upstream operand names](../../../tests/cases/upstream/pdl/block_review/keyword_names.pdl)
and 16 tool, Tcl and constant spellings with 44 PDL argument forms.
Check the command, both ends of the substituted word and the command on the
next line. This covers 1,848 combinations and 7,392 assertions per editor.

The [command stream](../../../tests/cases/standard/pdl/commands.pdl) plus
count-first `-tck` and readback `-dec` examples exercise all 24 commands and
30 IEEE switches in context. Check all 39 IEEE and Tessent PDL switches with
an added suffix to catch partial matches. Highlighting a switch does not
validate its placement. Network
connectivity, widths, procedure binding and execution require other tools.

### Extension evidence

- Tessent Shell Reference Manual v2023.4, ICL Statement Descriptions,
  lists `DataInOutPort` and `IRSelectPort` in addition to the 26 IEEE port
  functions. Check both declarations, intervening comments, keyword-like
  names and the distinct IEEE `ToIRSelectPort`. The `DataInOutPort` topic
  describes a two-pin serial interface. Highlighting does not check its use.
- The same manual's `iRunLoop` example 3 uses uppercase E with positive
  and negative exponents. Check the mantissa, exponent and unit separately,
  alongside the IEEE 7.7 lowercase form (p. 154). For IEEE 7.9.13 (p. 171)
  and 8.2 (p. 182), check `on` and `off` after all three override switches
  inside Tcl substitutions. Exercise the same values in Tessent `iWrite`
  modes and as ordinary names. The Synopsys SLM corpus also checks both
  ends of a hierarchical procedure name and the argument after it.
- The Tessent Shell Reference Manual v2023.4 `iNote` topic allows an optional
  tag and a string. Check bare message words separately from IEEE 7.9.21
  quoted notes. The `iForcePort` and `iComparePort` value arguments include
  scalar `X` and `Z`. Check `pdlPortValue` after static and computed port
  names, lists and continuations, with port and enum names as controls.
  Distinguish the closing bracket in `[list TDO].pin` from an index in
  `arr[0].pin`. Adjacent indices and bare suffixes exercise editor recovery.
  The `iScan` topic permits spaces and newlines in decimal scan data.
  Check braced and quoted data under both settings, incomplete groups,
  nondecimal characters, substitutions and the following switch or command.
  Check that a suffix, procedure default, Tcl list or dictionary prevents
  scan grouping. Include a nested command substitution and a second command
  on the same line as an `iScan`.
- [Tessent Shell 2023.4 and Synopsys SLM fixtures](../../../tests/cases/pdl_eda/README.md#compatibility-evidence)
  cover additional commands and options, generated PDL, and option-first
  `iRunLoop -tck 4`. The count-first IEEE form remains covered. The corpus also
  checks the ICL attribute `synopsys_access`.
- Synopsys TestMAX Command Reference Y-2026.03-SP1, message PDL-1008,
  shows `iPDLLevel -level` with an invalid value. Check the spelling in
  the first argument, including across a continuation. Preserve the
  positional level from IEEE 7.9.3 and exclude Tcl `return -level`,
  procedure names, suffixes, comments and strings. The diagnostic
  establishes the spelling only. No TestMAX execution is assumed.
- Generated Tessent `JtagBscanPatterns` exercise high-impedance binary vectors
  and TAP state names. The [braced note cases](../src/pdl/pdl-block-review.md)
  inform checks for literal Tcl messages, nested braces and escaped delimiters.
- The Tessent Shell Reference Manual v2023.4 topics `iForcePort` and
  `iComparePort` supply the 16 SVF state names for `-after`. Check individual
  pairs and braced lists, quoted text, continuations and invalid suffixes.
  Highlighting a pair does not verify reachability. The `iClockOverride`
  and `iWrite` topics supply the seven separate period units and the
  `auto` mode. Check units following numeric values and Tcl substitutions.
- The `iProc` and `iTopProc` topics describe a Tcl list of variable names
  and name-value pairs. Exercise empty and braced defaults, escaped braces
  and continuations. Query the body first after defaults nested 3, 16 and
  64 levels deep. Split values and pairs across lines. Check that brackets and dollar signs
  stay literal in a quoted list default. A quote inside a bare word or the
  opening comment must leave later commands visible. Keep the Origen cases
  with omitted argument lists in the same regression, including a braced
  call argument and a Tcl condition.
- The [generated processor example](../../../tests/cases/pdl_eda/tessent/processor_core_d0e37c65772ca608.pdl)
  supplies mixed Tcl and PDL paths and `0b$valuei` operands. Check the same
  computed binary data in both `iWrite` and `dict set`. The radix uses
  `pdlNumber`, and the variable and command substitutions retain their Tcl
  groups. Quoted and braced strings and regular expressions such as
  `{^0x[A-F]+$}` must not acquire a numeric prefix. Probes distinguish
  a static suffix in `${inst}.iRead` or `[dict get $units m1].iRead` from a
  command. Check `get_icl_scope -iCall` and `get_icl_scope -iPrefix` from
  the Tessent Shell Reference Manual v2023.4, topic `get_icl_scope`, plus
  the generated `-icall` spelling, including inside a quoted message.
  In `iCall [get_icl_scope -icall].iApply iRead`, check the procedure and
  argument separately from the query, including after a continuation.
  Array keys, literal messages and comments have separate checks.
- Check 18 more Tcl helpers in generated Tessent PDL. The Shell reference
  usage sections supply query and message options. The corpus also supplies
  `get_logic_bist_pattern_data` and the short forms `-of_module` and `-in`.
  The generated processor example supplies `getenv` with `-default` and
  `-boolean_default`. The tests check 122 command and option combinations
  with 95 distinct switches. Check Tcl `-code`, `-nocase` and `-strict`
  separately, including command names used as PDL operands.
  The Shell reference topic `catch_output` places `-output`,
  `-result` and `-tee` after a Tcl script. Check nested scripts starting
  with comments, escaped braces and literal `{# ok}` data separately.
  Use the same helper names as PDL targets, dictionary keys and procedure
  names. Check globally qualified queries such as `[::get_icl_scope -iCall]`.
  Check nested queries, braced filters, quotes, Tcl script comments and the
  next command after one through four backslashes with LF and CRLF.
  The chip and CPU corpus probes check `display_message -error` and
  `get_logic_bist_pattern_data -design_name` in generated scripts.
- The [Tessent CPU example](../../../tests/cases/pdl_eda/tessent/cpu_top_0a445f16d2586cd1.pdl)
  checks names assembled inside a word, such as `blk${b}_sib_i.sib`. In
  `0x[format ...]` and the processor example's `0b[dict get ...]`, check
  the radix and the embedded Tcl command separately. Constructed tests
  also check computed `iScan` arguments and procedure names. A quote in
  the opening comment of `iProc ${name}_run` must leave later commands visible.
- The [legacy LiU PortGroup fixture](../../../tests/cases/ours/module/portgroup_keyword.icl)
  checks all list entries, including the first member.
- The [LiU SIB listing](../../../tests/cases/pass/published/liu_sib_and_chip_icl.icl)
  checks a bare `ScanMux` selector and legacy `ScanPath` lists. The
  [ScanWorks example](../../../tests/cases/pass/published/scanworks_accesslink_nested.icl)
  checks qualified interface names. Both use `STD_1149_1` with an initial
  `BSDL_Entity name;` declaration. Check that either spelling alone preserves
  generic text and that the next module still gets its usual colors.
- [Tessent 2026.2 conditional expressions](../src/ieee1687-review.md#conditional-expressions)
  use operator colors for the conditional while range colons stay uncolored.
- [Origen examples](../../../tests/cases/pass/origen/README.md) cover includes
  and lowercase instance `of`. The [Origen ICL grammar](https://github.com/Origen-SDK/ijtag/blob/134a5e084b7929342bc77a707a438329c3dbf3c3/grammars/icl.treetop)
  supplies `include_def`, `S` and `single_quoted_string`. Check comments
  and newlines before a path, escaped apostrophes in multiline strings and
  IEEE based numbers outside include paths. Check that a quoted label
  such as `'hA5.icl // Module'` keeps the slashes inside the string and
  that `'b01/* note */` retains the comment. Under 6.4.17 (p. 134), a lone
  apostrophe in generic text must leave the next declaration visible.
  The [original and completed PDL examples](../../../tests/cases/upstream/pdl/origen/README.md)
  check that omitting a formal argument list leaves body commands visible.
