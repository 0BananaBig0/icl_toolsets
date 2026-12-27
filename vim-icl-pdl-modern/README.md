# vim-icl-pdl-modern

ICL and PDL syntax highlighting for Vim and Neovim, inspired by
[bfrg/vim-c-cpp-modern](https://github.com/bfrg/vim-c-cpp-modern).

- ICL modules, enums, ports, declarations, properties and referenced type names.
- ICL parameters, based numbers, clock periods, strings and C-style comments.
- Global and qualified module references, names after comments, and callback
  placeholders such as `<D>` and `<R>`.
- LiU `ScanMux` selectors without `SelectedBy` and legacy LiU and ScanWorks
  `AccessLink` blocks with `STD_1149_1` and a `BSDL_Entity` header.
- All 24 IEEE 1687 PDL commands, procedure names, static targets, options, times
  and binary/hex values, including quoted and braced scan data split across lines.
- PDL builds on the editor's builtin Tcl highlighting for control flow, variables,
  strings, comments and substitutions. ICL uses a separate syntax definition.
- Automatic `.icl`/`.pdl` detection, including overriding Vim's `.icl` → Clean
  association. Ordinary `.tcl` files are unaffected.
- Colors follow your colorscheme. The plugin preserves your indentation and
  `iskeyword` settings. Custom word motions do not change syntax boundaries.

No other plugin, compiler, executable or language server is required. This is a
keyword/regex highlighter, not a parser or a syntax checker. In `Port Module;`,
`Module` uses `iclName`. In `iWrite iApply 1`, `iApply` uses `pdlName`.
An enum value keeps its name color after `reg[7:0]`, `reg(7:0)` or the
Tcl spelling `reg\[7:0\]`. Switches match whole words, so a suffix
such as the one in `-hex-extra` prevents option highlighting.
The highlighter recognizes comments at the start of procedure bodies,
common Tcl control blocks and bracketed commands. Braced call arguments
and simple Tcl `set` assignments keep their literal text.
In level-1 scripts, Tcl whitespace before a comment can include a vertical
tab, form feed or carriage return. A semicolon after `global message` or
`variable r` starts a new command, so a following `iApply` stays visible.
The plugin disables the editor's Tk widget and command regions in PDL buffers.
Level-1 variable references include `$_target`, `$2` and `$::_scope::_value`.
An escaped semicolon in `set text data\;#tail` keeps the hash in the value.
Dictionary keys such as `iRead` in `[dict get $regs iRead]` stay data.
Nested commands and the body of `dict for` retain their PDL colors.
In `switch`, patterns such as `iRead` are data and braced actions are
scripts. The highlighter also distinguishes the inputs to `foreach` and
`lmap` from the script that runs for each item.
In generated Tessent PDL, it distinguishes static path text in
`blk${b}_sib_i.sib` and the radix in `0x[format %X $value]` from Tcl substitutions.
Outside recognized name positions, keywords can retain keyword colors. Computed
PDL/Tcl scripts inherit the builtin Tcl highlighter's heuristics.
Use `icl-lsp`/`pdl-lsp` separately if you also want diagnostics,
formatting and navigation.

Both editors cache syntax state from the start of the file. This preserves
highlighting deep inside multiline constructs. The first jump far into a
large file may take longer. For wide generated scan vectors, use
`:setlocal synmaxcol=0` to highlight the entire line. The plugin leaves
that limit unchanged. See `:help icl-pdl-modern-limits` for tuning.

## Compatibility

IEEE 1687-2014 takes priority, followed by Tessent, Synopsys and open-source
extensions. A tool's restrictions do not remove standard highlighting.

- Tessent Shell 2023.4 adds the ICL port functions `DataInOutPort` and
  `IRSelectPort`. Both use `iclPort`, alongside the IEEE `ToIRSelectPort`.
  In PDL, the highlighter recognizes signed exponents in times such as
  `4.56E+2ns` and `5.67E-1us`. The `on` and `off` values for scan interface
  overrides and write modes retain Tcl boolean colors inside substitutions.
  Tessent commands include `iTopProc`, `iForcePort`, `iComparePort`,
  `iPulseClock`, `iSuspendPdlRetargeting`, `iResumePdlRetargeting` and switches
  such as `-error_on_conflict`. Generated Tessent files also use `iEvent` and
  `iGoToTapState`. The latter highlights `IDLE`, `IRPAUSE` and `DRPAUSE`.
  The plugin also recognizes state transitions such as `-after DRSHIFT:DREXIT1`,
  separate clock units in `-period 10 ns` and the `iWrite` mode `auto`.
  The `get_icl_scope` query highlights `-iCall`, `-iPrefix` and the generated
  spelling `-icall`. Generated PDL also uses Tcl helpers such as
  `get_icl_instances`, `get_iclock_option` and `display_message`. Their
  switches use option colors inside the Shell command. In
  `catch_output {iRead r; iApply} -output log -tee`, the script keeps its
  PDL highlighting. The switches after it use `pdlShellOption`.
  Generated scripts also use `getenv` with `-default` or `-boolean_default`.
  Common Tcl switches such as `return -code` and `regexp -nocase` use
  `tcltkSwitch` in their command context.
  Binary port vectors can contain `z`. In `iForcePort X Z`, the first argument
  is a port name and the second is a scalar value. Tessent also permits
  grouped decimal scan data such as `-si {12 34}`. Bare and braced `iNote`
  and `iSetFail` messages use string colors. In generated paths such as
  `[dict get $units m1].STATUS` and `${inst}.STATUS`, `STATUS` uses `pdlName`
  and the prefix retains its Tcl highlighting. ICL conditional expressions
  follow the Tessent 2026.2 examples.
- Synopsys SLM examples use `iRunLoop -tck 4`. The standard count-first form
  also works. Attribute names such as `synopsys_access` use ICL name colors.
  The plugin highlights `-level` after `iPDLLevel` as shown in Synopsys
  TestMAX diagnostic PDL-1008. IEEE 1687-2014 uses a positional level.
- Origen compatibility covers `#include`, lowercase `of` in instances and
  single-quoted strings across lines. Comments and newlines can separate
  `#include` from the path. Outside include paths, IEEE based numbers win
  when spellings overlap. For example, `'b01` is a number and `'b01'`
  is a string. Legacy LiU `PortGroup` lists also
  support keyword-like names.

## vim-plug installation

Assuming `icl_toolsets` is published under the GitHub account `0BananaBig0`,
add this between your existing `plug#begin()` and `plug#end()` calls:

```vim
Plug '0BananaBig0/icl_toolsets', {'rtp': 'vim-icl-pdl-modern', 'for': ['icl', 'pdl']}
```

Reload your vimrc or Neovim configuration, run `:PlugInstall`, then reopen the
editor and an `.icl` or `.pdl` file. Vim-plug resolves the repository to
https://github.com/0BananaBig0/icl_toolsets.

Only `vim-icl-pdl-modern/` is loaded as the plugin runtime. The repository is
downloaded, but no formatters, language servers, or compiler dependencies are
built or installed. Avoiding the download of unrelated source requires a
separately published plugin-only repository or a local directory.

For an existing local checkout, use this alternative (adjust the absolute path):

```vim
Plug '/absolute/path/to/icl_toolsets/vim-icl-pdl-modern', {'for': ['icl', 'pdl']}
```

The local alternative downloads nothing. Keep that directory available and
reopen the editor after adding the line.

If your vimrc previously had this line, remove it:

```vim
" Remove this old fallback when using the plugin:
" autocmd FileType pdl setlocal syntax=tcl
```

It would override PDL-specific highlighting. Ensure `syntax enable` and
`filetype plugin on` are enabled (vim-plug normally enables them).

## Native Vim/Neovim packages

Copy this directory alone into a `pack/plugins/start/` directory on your
`packpath`, for example `~/.vim/pack/plugins/start/vim-icl-pdl-modern` for Vim or
`~/.local/share/nvim/site/pack/plugins/start/vim-icl-pdl-modern` for Neovim.
Enable `syntax enable` and `filetype plugin on` in your editor configuration.

## Vimscript syntax groups

Settings and syntax group names can change between releases. If your
scripts check exact names with `synID()`, review these groups when
upgrading. A colorscheme can give different groups the same color.

| Token | Default group | Opt-in group |
| --- | --- | --- |
| `Of` in `AccessLink` | `iclTypeReference` | `iclLinkOf` |
| Static PDL targets, enum operands and procedure parameters | `pdlName` | `pdlName` |
| ICL enum members and logic operands | `iclName` | `iclName` |
| Quoted binary, hex or decimal scan data after `-si` or `-so` | `tclString` | `pdlNumber` |
| Bare message text in `iNote` and `iSetFail` | `pdlBareMessage` | `pdlBareMessage` |
| Scalar `X` and `Z` values in `iForcePort` and `iComparePort` | `pdlPortValue` | `pdlPortValue` |

To use the opt-in groups, add this to your vimrc before opening files.

```vim
let g:icl_pdl_modern_syntax_groups = 1
```

Braced scan data uses `pdlNumber` in either mode. Reloading the detection
script preserves custom autocommands in the `vim_icl_pdl_modern` group.

## Customize colors

Groups use `highlight default link`, so your colorscheme or overrides win:

```vim
augroup my_icl_pdl_colors
  autocmd!
  autocmd ColorScheme * highlight link iclTypeName Type
  autocmd ColorScheme * highlight link pdlCommand Statement
  autocmd ColorScheme * highlight link pdlProcedure Function
augroup END
```

See `:help vim-icl-pdl-modern` for the groups. Vim-plug generates help tags;
manual installations can run `:helptags /path/to/vim-icl-pdl-modern/doc`.

## License

MIT; see [LICENSE](LICENSE). The syntax definitions are original code. The
reference plugin's implementation is not copied. Tcl syntax is loaded from your
editor's existing runtime, not bundled here.
