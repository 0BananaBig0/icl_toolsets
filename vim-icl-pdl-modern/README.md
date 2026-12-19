# vim-icl-pdl-modern

ICL and PDL syntax highlighting for Vim and Neovim, inspired by
[bfrg/vim-c-cpp-modern](https://github.com/bfrg/vim-c-cpp-modern).

- ICL modules, enums, ports, declarations, properties and referenced type names.
- ICL parameters, based numbers, clock periods, strings and C-style comments.
- Global and qualified module references, names after comments, and callback
  placeholders such as `<D>` and `<R>`.
- Keyword-like ICL names in paths, concatenations, logic, enum values and
  AccessLink selections. PDL command names can also appear as operands.
- Generic ICL AccessLink bodies preserve controller text, including nested
  braces. Inside a controller, double quotes protect braces and single
  quotes are ordinary text. Standard TAP links highlight their instructions
  and selections.
- Published LiU examples with `PortGroup` and a `ScanMux` selector written
  without `SelectedBy`. The standard form keeps its property highlighting.
  A `PortGroup` can list several members per line without commas, even
  when a port name matches an ICL keyword.
- All 24 IEEE 1687 PDL commands, procedure names, options, times and binary/hex
  values, including quoted and braced scan data split across lines.
  A single braced version or duration keeps its color, as in
  `iPDLLevel 1 -version {STD_1687_2014}` and `iRunLoop -time {1.0ns}`.
  Level 1 can quote a switch or supply it through a literal list.
  In `iScan tap 4 "-si" {0b11 00}`, the switch keeps its Tcl string
  color and the full vector has PDL number coloring. In
  `iRunLoop {*}[list "-time"] {400ns}`, the duration keeps its number
  color outside the expansion. Quoted durations and versions stay Tcl
  strings. Dynamic lists and widely separated words can fall back to Tcl.
- Tessent clock overrides with separate units such as
  `iClockOverride ck -period 20 ns`. The amount keeps Tcl highlighting
  and the unit gets the PDL number color. Literal write modes
  `auto`, `off` and `on` after `-ignore_when_value_already_present`
  use the constant color. This also applies to TAP states in
  `iGoToTapState IDLE` and transition lists such as
  `iForcePort pin 1 -after {DRSHIFT:DREXIT1 DREXIT1:DRUPDATE}`.
  Quoted modes and transitions keep their Tcl string colors.
- Names such as `u0xAA.reg0xBB` stay intact in PDL arguments. The
  version marker `STD_1687_2014` can also name a register or enum member.
  It gets the constant color when used as a literal `-version` value.
- PDL vector ranges with numeric or argument endpoints, including
  `r[$hi:0b1]`. A separate `[$cmd]` keeps Tcl substitution highlighting.
  Braced values and multiline notes keep nested text such as
  `{outer {iRead r; iReset}}` together. Escaped braces stay literal.
- Options supplied through literal Tcl list expansion, such as
  `iGetStatus {*}{-clear}`. In `eval [list iRead r]` and
  `{*}[list iRead r]`, the first list item is a command. In
  `set words [list iRead r]`, it stays a Tcl value. A list can also
  supply part of a command. In `{*}[list iCall] read 0b1`, `read` is
  the procedure and `0b1` is its argument. Quoted or braced commands
  work in this position too, as in `{*}[list {iCall}] read 0b1`.
- Continued procedure calls and declarations, including Tessent `iTopProc`.
  A braced procedure name such as `{read}` uses the procedure group.
  Tcl variables and bracket substitutions can supply names and argument
  lists. Nested substitutions on a logical line and nested braced
  defaults use recursive syntax regions. The tests cover 13 bracket
  pairs and 24 levels of braced data inside a default.
  Quoted names keep their Tcl groups. In `iCall {*}[list u.proc 0b1]`, the
  literal target uses procedure colors. The same rule covers paths such as
  `u.top.ns::run`. For `iCall run$mode 0b1`, Tcl highlights the variable
  and PDL highlights the argument. An odd number of trailing backslashes
  continues a PDL comment.
- PDL loads the editor's `syntax/tcl.vim` for control flow, variables, strings,
  comments, substitutions and ordinary numbers. In `set flag -time`, Tcl
  controls the colors. In `iRunLoop -time 400ns`, PDL highlights the option
  and duration. Longer Tcl command names such as `iRead-other` retain
  their Tcl groups. A longer word such as `-clear-pending` does not
  activate `-clear`. ICL uses a separate syntax definition.
- Tcl Level 1 allows a literal command word such as `"iWrite"` or
  `{iRead}`. The following arguments still use PDL highlighting.
  In `if {"iRead" eq $cmd} {iApply}`, the comparison uses a Tcl string
  and the body invokes a PDL command. In
  `foreach name {iRead iWrite} {iCall $name}`, both names are list data
  and only `iCall` is a PDL command. This also applies to `lmap`.
  Nested list data and ordinary Tcl `proc` arguments can contain PDL
  command names. In `set data {one "[iGetStatus -clear]"}`, the brackets
  hold literal text. In `set data "[iGetStatus -clear]"`, the command and
  option get PDL colors. The tests cover 24 nested braces and 20,000 list items.
- In `switch -- $op {iRead {iWrite r 0b1} default {iReset}}`, the first
  `iRead` is a pattern. The bodies run `iWrite` and `iReset`. Braced names
  in comparisons and dictionary values also stay literal. In
  `set x [list [iGetStatus -clear] tail {iWrite}]`, the substitution is
  executable and the final list item is data. The same distinction holds
  for a computed switch subject such as `switch [iGetStatus -clear]`.
  Glob classes, escaped spaces and semicolons can occur in literal
  patterns. Leading comments in braced `then` and `else` bodies retain
  Tcl comment colors.
- Global Tcl commands such as `::set`, `::proc`, `::foreach` and `::switch`
  keep the same distinction between data and scripts. In
  `::set x [::list {iRead}]`, the name is data. In
  `::eval [::list iGetStatus -clear]`, it is a PDL command with an option.
  A custom command such as `ns::list` or `list-other` does not supply
  literal PDL options through expansion.
- Automatic `.icl`/`.pdl` detection, including overriding Vim's `.icl` → Clean
  association. Ordinary `.tcl` files are unaffected.
- Colors follow your colorscheme; indentation preferences are preserved.

No other plugin, compiler, executable or language server is required. This is a
keyword/regex highlighter, not a parser or a syntax checker. ICL keywords may
also be names, so keyword-like references can retain keyword colors. Computed
PDL/Tcl scripts and opaque braced data inherit the builtin Tcl highlighter's
heuristics. The `switch` rules cover common literal pattern and body
lists. Deeply nested scripts, generated patterns and complex escapes
can fall back to ordinary Tcl highlighting. In an unfinished multiline
note, a line starting with a PDL command before another opening brace
can restart command highlighting.
Origen procedures without a formal list can also look like declarations
with defaults. If a generic AccessLink is missing a closing brace, the highlighter
can recover at a simple final `Module` starting in column one. More complex
declarations may stay hidden because controller text can contain `Module`.
Use `icl-lsp`/`pdl-lsp` separately if you also want diagnostics,
formatting and navigation.

## Compatibility

IEEE 1687-2014 takes priority, followed by Tessent, Synopsys and open-source
extensions. A tool's restrictions do not remove standard highlighting.

- Tessent Shell 2023.4 additions include `iTopProc`, `iForcePort`, `iComparePort`,
  `iPulseClock`, `iSuspendPdlRetargeting`, `iResumePdlRetargeting` and switches
  such as `-error_on_conflict`. Generated Tessent files also use `iEvent` and
  `iGoToTapState`. ICL conditional expressions follow the Tessent 2026.2 examples.
- Synopsys SLM examples use `iRunLoop -tck 4`. The standard count-first form
  also works. Attribute names such as `synopsys_access` use ICL name colors.
- Origen compatibility covers `#include`, lowercase `of` in instances and
  unambiguous single-line, single-quoted strings. IEEE based numbers win when
  spellings overlap. Highlighting an extension does not imply parser support.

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
