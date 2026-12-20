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

## Vimscript settings and syntax groups

Follow the [repository compatibility policy](../requirements.md#repository-compatibility-policy).
When changing settings or syntax groups, update the plugin help,
[group names](../../vim-icl-pdl-modern/README.md#vimscript-syntax-groups)
and tests together.

Test the exact names returned by `synID()` in each supported mode.
A highlight link can preserve a color while changing the group name.
Reloading filetype detection must preserve custom autocommands and
register each detector only once.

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
