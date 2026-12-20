# vim-icl-pdl-modern

ICL and PDL syntax highlighting for Vim and Neovim, inspired by
[bfrg/vim-c-cpp-modern](https://github.com/bfrg/vim-c-cpp-modern).

- ICL modules, enums, ports, declarations, properties and referenced type names.
- ICL parameters, based numbers, clock periods, strings and C-style comments.
- Global and qualified module references, names after comments, and callback
  placeholders such as `<D>` and `<R>`.
- All 24 IEEE 1687 PDL commands, procedure names, options, times and binary/hex
  values, including quoted and braced scan data split across lines.
- PDL builds on the editor's builtin Tcl highlighting for control flow, variables,
  strings, comments and substitutions. ICL uses a separate syntax definition.
- Automatic `.icl`/`.pdl` detection, including overriding Vim's `.icl` → Clean
  association. Ordinary `.tcl` files are unaffected.
- Colors follow your colorscheme; indentation preferences are preserved.

No other plugin, compiler, executable or language server is required. This is a
keyword/regex highlighter, not a parser or a syntax checker. ICL keywords may
also be names, so keyword-like references can retain keyword colors. Computed
PDL/Tcl scripts and opaque braced data inherit the builtin Tcl highlighter's
heuristics. Use `icl-lsp`/`pdl-lsp` separately if you also want diagnostics,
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

## Vimscript syntax groups

Settings and syntax group names can change between releases. If your
scripts check exact names with `synID()`, review these groups when
upgrading. A colorscheme can give different groups the same color.

| Token | Default group | Opt-in group |
| --- | --- | --- |
| `Of` in `AccessLink` | `iclTypeReference` | `iclLinkOf` |
| Quoted binary or hex scan data after `-si` or `-so` | `tclString` | `pdlNumber` |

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
