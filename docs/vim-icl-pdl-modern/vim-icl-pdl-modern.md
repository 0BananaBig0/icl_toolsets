# Maintaining the standalone Vim plugin

User installation and feature documentation lives in
[vim-icl-pdl-modern/README.md](../../vim-icl-pdl-modern/README.md).

## Requirements and architecture

- Maintain all installable files in `vim-icl-pdl-modern/`. Runtime files must not
  read the parent repository, invoke compiled tools, or need other plugins.
- Keep ICL and PDL syntax groups and lexical rules separate. Reuse the editor's
  builtin Tcl syntax only for PDL. No Tcl syntax implementation is vendored.
- Support Vim and Neovim, native packages and vim-plug's `for` lazy loading.
- Correct the builtin *.icl/Clean association; do not alter ordinary Tcl files.
- Preserve indentation and colorscheme preferences; buffer-local comment options
  must have undo commands. Highlighting is heuristic, not parser validation.
- Tests live under `tests/vim-icl-pdl-modern/`, outside the installable directory.
  Generated tags, archives, test outputs and benchmark inputs stay untracked.
- A remote vim-plug installation must use a plugin-only repository if unrelated
  source must not be downloaded. Its Git history must also be plugin-only.

The design follows the keyword/regex and default-highlight-link approach of
bfrg/vim-c-cpp-modern, inspected locally at commit
`b194a25209ed99ae73175cc5cbc94b2d5684f657`. No code was copied from its Vim-licensed
implementation. Online retrieval failed; the installed copy supplied the actual
README and syntax files. The ICL lexical inventory follows IEEE 1687 clause 6
and `src/icl/icl_lexer.l`; PDL follows clauses 7–8 and its separate command table.

## PDL syntax highlighting

[Requirement P4](../requirements.md#product-behavior) applies to both Vim and
Neovim. Before adding a rule, check how the editor highlights the same text
in a Tcl buffer. [PDL syntax](../../vim-icl-pdl-modern/syntax/pdl.vim) must
load `runtime! syntax/tcl.vim` first. Reuse Tcl's groups for control flow,
strings, variables, substitutions, comments and ordinary numbers.

Add a PDL rule only where the Tcl runtime lacks the required context. Match
commands at command boundaries, distinguish procedure names from arguments
and restrict options and literals to PDL contexts. Keep any extra handling
of comments and continuations local to PDL buffers.

| Input | Expected highlighting |
|---|---|
| `set flag -time` | Preserve the editor's Tcl groups. |
| `iClockOverride ck -period 20 ns` | Keep `20` in `tclNumber` and use `pdlPeriodUnit` for the separate unit. |
| `iWrite r 1 -ignore_when_value_already_present auto` | Use `pdlWriteMode` for the literal mode. |
| `iForcePort pin 1 -after DRSHIFT:DREXIT1` | Both state names use `pdlTapState`, as does the target in `iGoToTapState IDLE`. |
| `iRunLoop -time 400ns` | Use `pdlOption` for `-time` and `pdlNumber` for `400ns`. |
| `iWrite reg0xFF 0xFF` | Only the value gets `tclNumber`. Keep Tcl's native groups for `set reg0xFF 0xFF`. |
| `iRead STD_1687_2014` | Keep the register name plain. In `iPDLLevel 1 -version STD_1687_2014`, use `pdlConstant` for the version. |
| `iRead bus[7:0] 0xFF` | Keep `0xFF` in `tclNumber`. |
| `iWrite r 0xAX` | Use `pdlNumber` for the value with an unknown digit. |
| `set result [iGetReadData reg -hex]` | Recognize the PDL command and option inside the Tcl substitution. |

Follow IEEE 1687-2014 first, then Tessent, Synopsys and open-source extensions.
A tool's subset must never disable a standard spelling. Highlighting cannot
resolve commands built at runtime.

## Verification and packaging

See the [editor test procedures](../tests/vim-icl-pdl-modern/test-plugin.md) for
corpus checks, native package and vim-plug testing, and the standalone archive.

## Publish without the toolset sources

A subdirectory `rtp` setting only changes Vim's runtime path. The installed
vim-plug invokes shallow clone with `--no-single-branch`; selecting a plugin-only
branch can still fetch other branches' Git objects. A dedicated plugin-only
repository avoids this problem.

After reviewing and committing the plugin on the main branch, create a subtree
history containing only that directory, then push it to an empty plugin-only
remote (replace the placeholder URL):

```sh
git subtree split --prefix=vim-icl-pdl-modern --branch=vim-icl-pdl-modern
git push https://YOUR-HOST/YOUR-ACCOUNT/vim-icl-pdl-modern.git \
  vim-icl-pdl-modern:main
```

Use the same commands to publish later updates; do not force-push. This does not
switch the working checkout or copy generated files into Git. The split branch
contains the plugin's files at its root; tests and developer docs remain here.
Verify that exported history contains no `src/`, `tests/` or parent build files
before publishing. Update the plugin README with the real installation URL only
when that remote exists.
