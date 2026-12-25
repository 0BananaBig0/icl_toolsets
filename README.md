# icl_toolsets

Format, inspect, and navigate IEEE 1687-2014 ICL and PDL in the terminal,
Vim, or Neovim. Generate flattened PDL for supported serial, single-TAP and
primary-input DataRegister access networks.

| Tool | Purpose |
|---|---|
| `icl-format` | Format ICL files or standard input; check formatting in CI. |
| `icl-lsp` | ICL diagnostics, completion, navigation, symbols, and editor formatting. |
| `pdl-format` | Format PDL while respecting Tcl scripts, data, and substitutions. |
| `pdl-lsp` | PDL diagnostics, completion, navigation, symbols, and editor formatting. |
| `icl-pattern-generation` | Experimental PDL expansion and prerequisite scheduling for serial, single-TAP and primary-input DataRegister networks. |
| `vim-icl-pdl-modern` | Standalone ICL/PDL highlighting and filetype detection. |

ICL (**Instrument Connectivity Language**) and PDL (**Procedural Description
Language**) are separate languages. Each language's formatter and language server
share a frontend and formatting engine. The editor tools parse source without
executing PDL/Tcl or generating patterns.

Install the executables for formatting and language services. For highlighting
alone, [install the Vim plugin](#highlighting-only) without building anything.
The generator is available with a [serial and single-TAP backend](#generate-pdl-patterns); full retargeting remains under development.

## Build and install

On Linux, the build requires:

- A C++17 compiler with 128-bit integer support and a standard library
  with `std::filesystem` support.
- Boost.Multiprecision headers (`boost-devel` on Rocky Linux or `libboost-dev` on Debian).
- GNU Make 4.3+, Bison 3.8+, and Flex 2.6+.
- For PDL: `pkg-config` and Tcl development headers/libraries, version 8.6 or
  newer. A Tcl stub library alone is insufficient.
- For pattern generation: Z3 development headers/libraries. Install the system
  package or run the explicit `make z3-deps` bootstrap before `make dynamic`.

```sh
git clone https://gitee.com/banana33/icl_toolsets.git
cd icl_toolsets
make dynamic
make install-dynamic
export PATH="$HOME/.local/bin:$PATH"

icl-format --version
icl-lsp --version
pdl-format --version
pdl-lsp --version
icl-pattern-generation --version
```

`make dynamic` builds all five commands in `build/`. Installation puts them in
`~/.local/bin` and prints coc.nvim configuration instructions; it does not modify
editor settings or install the highlighting plugin. All five commands support
`--help`, `-h`, and `--version`, which print information and exit.

Keep the installation directory on your editor's `PATH`, or use absolute server
paths. To install elsewhere:

```sh
make install-dynamic prefix="$HOME/opt/icl_toolsets"
```

Dynamic binaries require compatible C/C++ runtime libraries and, for PDL,
the matching Tcl shared library on the target machine. Use
`BISON=/path/to/bison` when selecting a newer Bison installation.

### Build variants

| Command | Result |
|---|---|
| `make dynamic` | All five dynamic binaries. |
| `make static` | All five static binaries, named with a `-static` suffix. |
| `make icl-dynamic` / `make icl-static` | Only the ICL pair; no Tcl dependency. |
| `make pdl-dynamic` / `make pdl-static` | Only the PDL pair. |
| `make` | Both variants of all five tools. |

Static builds also need static C/C++ runtime libraries, a real Tcl archive
compatible with the selected Tcl headers, and a static Z3 archive for the
generator:

```sh
make static TCL_STATIC_LIB=/path/to/libtcl9.0.a
make install-static TCL_STATIC_LIB=/path/to/libtcl9.0.a
```

Both install variants use the normal five command names. Installing a different
variant into the same prefix replaces the previous installation. `make install`
selects the dynamic variant. See the [PDL build guide](docs/src/pdl/pdl-tools.md) for Tcl
build instructions and static Tcl/glibc portability limits; verify binaries on
the intended target host.

Use `make uninstall` with the same `prefix` to remove installed tools. Retain
`build/install_manifest.txt` so uninstall can identify installed files.

### C++ safety checks

Normal builds reject selected compiler diagnostics, including missing return
values, returning a local address and ignoring a checked file operation.
For deeper checks, run the following from the repository root.

```sh
make -j4 safetycheck
```

This runs static memory analysis, sanitizer tests and Valgrind. It requires
Clang with compiler-rt, clang-tidy, Cppcheck, Valgrind and Python 3 in addition
to the dynamic build prerequisites. See the [developer guide](docs/src/development.md#c-safety-checks)
for individual targets, examples and limits.

### Source archives

Archives created by `make dist` include generated parser/scanner sources and can
build without Bison or Flex. Automatic source downloads from GitHub/Gitee contain
tracked sources and require those generators. Generated build artifacts are not
committed to the repository.

The archive package name remains `icl-format`, despite the repository name:

```sh
tar xzf icl-format-1.0.0.tar.gz
cd icl-format-1.0.0
make dynamic
make install-dynamic
```

Compiler, Make, Tcl and Z3 requirements apply to both archive types.

## Format files

Both formatters accept the same options:

```sh
icl-format top.icl                   # print formatted source
icl-format -w top.icl                # rewrite in place
icl-format -w block_a.icl block_b.icl # format several files
icl-format --check *.icl             # check without rewriting
icl-format --indent 4 top.icl        # four-space indentation
icl-format -o formatted.icl top.icl  # write a separate file
icl-format < top.icl                 # read standard input

pdl-format procedures.pdl
pdl-format -w procedures.pdl
pdl-format --check *.pdl
pdl-format --indent 4 < procedures.pdl
```

Both parsers accept source fragments and documented extensions from Tessent,
Synopsys and open-source tools by default. For a portability check, pass
`--strict-ieee` to a formatter or add it to the language server's launch
arguments. The current tools offer these two modes.

Across all tools, [external evidence](docs/requirements.md#l3-reference-authority)
comes only from **IEEE 1687-2014 first and Tessent second**. Preserve other
dialects for interoperability. Use Tessent to investigate behavior the
standard leaves open, including TAP operation.
Both modes keep IEEE syntax that a tool supports only in part. For example,
repeated `Source` items in a `ToTMSPort` and repeated `DefaultLoadValue` items
in a `ScanInterface` or `Chain` produce a Tessent portability warning.
The formatter keeps their order. Pattern generation stops if the selected
hierarchy needs a single value for one of these repeated properties.
See the [compatibility examples](docs/tests/src/ieee1687-review.md#compatibility)
for differences between modes. Before removing or refactoring parser behavior,
[test the behavior to retain](docs/requirements.md#shared-architecture-and-code-quality)
and rerun those tests after the change.

For example, the default ICL tools accept the Tessent expression
`LogicSignal gate { a ? b : c; }`. The formatter, language servers and
pattern generator warn once per ICL file. Strict mode rejects `?` because
the printed IEEE grammar omits this operator. Use parentheses for nested
[conditional expressions](docs/tests/src/ieee1687-review.md#conditional-expressions).

```sh
icl-format --strict-ieee --check top.icl
pdl-format --strict-ieee --check procedures.pdl
icl-lsp --strict-ieee
pdl-lsp --strict-ieee
```

Strict mode checks each file or buffer independently against IEEE 1687-2014.
Supply complete modules and a versioned PDL stream. It checks local declarations,
connections, widths and statically known level-0 calls. It cannot certify external
bindings, runtime behavior or hardware. Strict ICL checks
[shared widths across statements](docs/tests/src/ieee1687-review.md#shared-widths-across-statements)
within a module and its parameter binding. For example, if an alias fixes
`u.x,u.y` at four bits, a mux using that pair as its selector can use
code `15` but cannot use `16`. In a [single list](docs/tests/src/ieee1687-review.md#repeated-external-ports),
`u.x,d,u.x` can fill seven bits with a scalar `d` at bit 3. It cannot fill six.
For [one-hot groups](docs/tests/src/ieee1687-review.md#one-hot-group-forwarding),
strict ICL follows selected bits
through split and concatenated outputs to their enables. A whole split port
with only single-bit declarations defaults to descending index order.
Strict ICL follows [local alias slices](docs/tests/src/ieee1687-review.md#alias-sources)
when checking scan taps and register write sources. It also checks split
alias targets and data paths into reset, TMS and TRST. Comparisons include
register and alias bits above bit 63. Strict ICL retries overflowing expressions with up to
1024 magnitude bits for [parameter expressions and indices](docs/tests/src/ieee1687-review.md#integers-after-sizing-and-arithmetic).
Final indices and explicit widths are limited to 2^63−1. Pattern generation
still uses checked signed 64-bit integer expressions. Both modes reject significant PDL
overflow for literal scan lengths and explicit slices, including
[large indices](docs/tests/src/ieee1687-review.md#wide-values-and-indices).
Strict mode also checks [parameter overrides and procedure arguments](docs/tests/src/ieee1687-review.md#parameter-overrides-and-procedure-arguments).
ICL overrides propagate through [nested instances](docs/tests/src/ieee1687-review.md#nested-icl-parameters)
in the same input. If a hierarchy produces too many distinct parameter
combinations, a warning identifies the first module with incomplete checks.
If a comparison of repeating register values containing X reaches its own
limit, a warning identifies the first affected `DefaultLoadValue`.
For [addressable data groups](docs/tests/src/ieee1687-review.md#addressable-data-groups),
strict ICL adds known instance offsets to register addresses. For example,
a child register at 1 under an instance at 2 conflicts with a different
register at 3 in the same read group. Strict mode also checks the data
bits each parent must supply. If the work limit interrupts these checks,
the formatter and language server report the first affected `OneHotDataGroup`.

For example, a local level-0 call that passes 2 to a one-bit write gets
a diagnostic even when the procedure receives the value through a default.
If both range endpoints default to the same module parameter, the range
selects one bit. For [direct self-calls](docs/tests/src/pdl/pdl-block-review.md#direct-self-calls),
strict mode follows arguments through repeated substitutions and checks
queued operations, merged resets and clock declarations. If the number or
size of substitutions exceeds the work limit, the CLI and language server
warn that some operand checks are incomplete.
Each PDL procedure starts with unqualified calls in the
[global procedure namespace](docs/tests/src/pdl/pdl-block-review.md#procedure-call-namespaces).
If Tcl supplies a procedure name or argument list, strict mode checks
[what is known at the call](docs/tests/src/pdl/pdl-block-review.md#procedure-bindings-supplied-by-tcl)
without executing Tcl.
The [groups and clocks checks](docs/tests/src/ieee1687-review.md#groups-and-clocks)
cover broadcast select wiring, split interface ports, one-hot group widths
and clock arguments. A level-0 call that declares clock `a` cannot satisfy
a later `iRunLoop 1 -sck b` without a matching declaration for `b`.
The same holds for `iClock a($i)` even when the index is unknown.
The [direct source and PDL checks](docs/tests/src/ieee1687-review.md#direct-sources-and-pdl-syntax)
cover address and enable drivers, control muxes, continued comments and
one-bit ranges such as `r[$i:$i]`. The [remaining rules](docs/tests/src/ieee1687-remaining.md)
explain what still needs parser work, linked definitions, execution or design evidence.

An invalid file gets a diagnostic and exit 2 and stays unchanged
under `-w`. Valid input with `--check` returns 1 if it needs formatting and 0
otherwise. The servers decline formatting invalid buffers and clear diagnostics
on correction. See the [rule matrix](tests/cases/ieee1687/rules.csv) and
[scope and examples](docs/src/icl/icl-conformance-review.md#rule-by-rule-validation).

With either formatter, use `--stdin` (or `-i`) by itself to select standard
input explicitly. Combining it with a file operand exits with status 2 before
reading input or writing output.

CLI indentation defaults to two spaces, with a maximum of 16. The CLI does not
read vimrc or `.clang-format`. Use [LSP formatting](#vimneovim-with-cocnvim) to
reuse editor indentation settings without specifying `--indent`.

ICL formatting preserves comments and strings, normalizes spacing and
indentation, and retains at most one consecutive blank line. PDL formatting
indents recognized braced script bodies, including `iProc`, `proc`, and Tcl
control flow. It preserves the spelling of data words and substitutions; quoted
or dynamic script bodies are not reflowed. Most PDL blank lines are removed.

Invalid inputs receive diagnostics and are not rewritten. With several inputs,
valid files can still be processed if another fails. A second formatting pass
leaves the first pass's output unchanged; `-w` also preserves the modification
time of an unchanged file.

| Exit code | Meaning |
|---|---|
| `0` | Success; with `--check`, all files are already formatted. |
| `1` | `--check` found formatting changes. |
| `2` | Invalid source, a detected local semantic error, an I/O error, or invalid arguments. |

File writes use a sibling temporary file, so the destination directory must be
writable. Existing symlink targets, ownership, and permission bits are preserved;
dangling symlink outputs are rejected. Other hard links retain their original
contents. Replacement does not preserve extended attributes or ACLs.

## Vim/Neovim with coc.nvim

Install [coc.nvim](https://github.com/neoclide/coc.nvim) and its editor/Node.js
requirements. Make the language servers available on the editor's `PATH`.

Open `:CocConfig` and merge these entries into the existing `languageserver`
object, alongside any other servers such as `verilog`:

```json
{
  "languageserver": {
    "icl": {
      "command": "icl-lsp",
      "filetypes": ["icl"],
      "rootPatterns": [".git"]
    },
    "pdl": {
      "command": "pdl-lsp",
      "filetypes": ["pdl"],
      "rootPatterns": [".git"]
    }
  }
}
```

Each entry supplies both language services and formatting. A separate formatter
plugin is unnecessary. The same configuration is provided in
[docs/vim-icl-pdl-modern/doc/coc-lsp.json](docs/vim-icl-pdl-modern/doc/coc-lsp.json).

The highlighting plugin supplies filetype detection. Without it, add this to
vimrc or your Neovim Vimscript configuration:

```vim
augroup icl_toolsets
  autocmd!
  autocmd BufNewFile,BufRead *.icl setlocal filetype=icl
  autocmd BufNewFile,BufRead *.pdl setlocal filetype=pdl
  autocmd FileType pdl if empty(globpath(&runtimepath, 'syntax/pdl.vim')) | setlocal syntax=tcl | endif
augroup END
```

Setting `icl` explicitly overrides Vim's built-in `.icl` association with the
Clean language. Remove older unconditional `setlocal syntax=tcl` PDL autocmds
when using the highlighting plugin.

Reuse your coc.nvim mappings or add:

```vim
nmap <silent> gd <Plug>(coc-definition)
nmap <silent> gi <Plug>(coc-implementation)
nmap <silent> gr <Plug>(coc-references)
```

Run `:CocRestart`, reopen the file, and format the buffer with:

```vim
:call CocAction('format')
```

Formatting uses coc.nvim's `tabSize`, normally derived from `shiftwidth`, or
`tabstop` when `shiftwidth` is zero. No `--indent` server argument is needed.
Output uses spaces even with `noexpandtab`; indentation is capped at 16.
Invalid buffers receive diagnostics and no formatting edits.

For optional format-on-save:

```vim
augroup icl_pdl_format_on_save
  autocmd!
  autocmd BufWritePre *.icl,*.pdl call CocAction('format')
augroup END
```

An optional [coc-diagnostic CLI adapter](docs/vim-icl-pdl-modern/doc/coc-cli.json) invokes
`icl-format` with explicit indentation. It has not been tested end to end.

### Language services

Both servers provide diagnostics, completion, definition/declaration,
implementation, references, hover, document/workspace symbols, and whole-document
formatting.

- **ICL:** keyword and scoped-name completion, instance members, module types,
  and local semantic checks. Implementation navigation finds ICL module definitions.
- **PDL:** Tcl/PDL syntax checks, recognized command options and literal values,
  level-0 restrictions, and static procedure/variable navigation. Tcl and PDL
  namespaces and procedure-local variables are distinguished.
- **PDL references to ICL:** module bindings and statically resolvable objects,
  including paths through `iPrefix`.

Workspace navigation includes unopened `.icl` files for ICL, and `.pdl`, `.tcl`,
and `.icl` files for PDL. Hidden directories, `build/`, and symlinked directories
are skipped. Open buffers take precedence over disk files. Ambiguous definitions
remain unresolved.

### Troubleshooting

- Check `:setlocal filetype?`: it should be `icl` or `pdl`.
- Check `:echo executable('icl-lsp')` or `:echo executable('pdl-lsp')`.
  Configure absolute command paths if the editor has a different `PATH`.
- Inspect `:CocInfo` and `:CocCommand workspace.showOutput`.
- A server started without arguments in a terminal waits for LSP messages.
  Use `--help` or `--version` for an immediate response.
- Diagnostics report the first error per document. Correct it to reveal later errors.

## Highlighting only

[vim-icl-pdl-modern](vim-icl-pdl-modern/README.md) provides colors and filetype
detection without coc.nvim, a compiler, or the executables. It follows your
colorscheme and leaves indentation preferences to you.

If your Vimscript checks exact syntax group names, review the
[syntax group settings](vim-icl-pdl-modern/README.md#vimscript-syntax-groups)
when upgrading.

With [vim-plug](https://github.com/junegunn/vim-plug), add this between your
existing `plug#begin()` and `plug#end()` calls:

```vim
Plug '0BananaBig0/icl_toolsets', {'rtp': 'vim-icl-pdl-modern', 'for': ['icl', 'pdl']}
```

This assumes publication at https://github.com/0BananaBig0/icl_toolsets. Reload
your configuration, run `:PlugInstall`, and reopen the editor and a source file.

`rtp` loads only the `vim-icl-pdl-modern/` directory as a plugin. Vim-plug downloads
the repository but does not build or install the executables or their
dependencies. To avoid downloading the rest of the repository, install a local
copy of that directory using the [plugin guide](vim-icl-pdl-modern/README.md).

The plugin has separate ICL highlighting and extends Vim's Tcl syntax for PDL,
including all 24 IEEE PDL command names and recognized options. Ordinary `.tcl`
filetypes are unchanged. Highlighting does not validate syntax; use a language
server for diagnostics and navigation.

## Scope and limitations

The tools target IEEE 1687-2014 and retain documented compatibility cases
from Tessent, Synopsys and open-source projects. We check language conformance
and Tessent compatibility separately. Neither requires physical silicon.
Verifying that a particular chip matches its ICL needs independent design
evidence. See the [acceptance requirements](docs/requirements.md#software-acceptance-and-hardware-verification).

- ICL editor analysis does not fully elaborate connectivity, arithmetic-derived
  widths, or child-module parameter overrides. Generic AccessLink payloads are opaque.
- PDL editor analysis does not execute Tcl or resolve runtime-generated names
  and scripts. Escaped `switch` list bodies and scripts assembled from multiple
  `namespace eval` arguments have limited static analysis. NUL input and nesting
  above 128 levels are rejected. See [PDL syntax limits](docs/tests/src/pdl/pdl-syntax-oracles.md).
- Symbol rename, range formatting, inferred HDL implementation targets, and
  assignment-column alignment are not provided.

Regression covers standard examples, vendor/public fixtures, malformed input,
CLI/LSP consistency, and Vim/Neovim integration. Formatter tests compare reviewed
expected output and check that formatting it again makes no changes. See
[formatter self-tests](docs/tests/golden/formatter-self-tests.md).

Tessent-qualified regression standards are also available:

```sh
make tessent-golden-check BISON=/usr/bin/bison
```

This check is included in `make check` and needs no Tessent license. It compares
local flat patterns and formatted ICL/PDL against explicitly certified standards,
including a second-pass stability check. Tessent runs only when deliberately
creating new standards. Formatter certification compares both exported PDL and
the complete Tessent Verilog testbench bundle before and after formatting; only
the leading generation-date comment is normalized. Generator qualification checks
both round-trip directions separately: our flat PDL through Tessent, or Tessent's
source-PDL export through our generator. Either passing direction qualifies the
case; independent source schedules need not match. `iApply` order is preserved,
while independent writes within one group may reorder. Fifteen directional standards
cover scalar/vector operations, reserved SIBs, same-update SIB closure/reopening
and transitive local-reset release, alongside the seven legacy standards
(including six formatter cases with testbench evidence).
This comparison does not run RTL simulation.
See [qualification, limitations and refresh commands](docs/tests/tessent-goldens.md).

Passing regression does not establish complete language conformance. The strict
handwritten-code coverage target remains unmet. ICL and PDL have been tested in
live Vim/coc.nvim sessions. See the
[PDL editor check](docs/src/pdl/pdl-tools.md#live-pdl-editor-check) and the
[verification and requirements index](docs/README.md).

## Generate PDL patterns

`icl-pattern-generation` expands procedures and Tcl computations, then emits
level-0 PDL with explicit prerequisite writes and applies. It currently handles
supported standalone/simultaneous scan chains and common-phase TAP networks
with disjoint lanes, ScanRegisters, muxes, logic-controlled paths and acyclic
local-reset dependencies. Hardware starts
unknown: use explicit `iState` declarations where appropriate, and `iReset`
before TAP transactions.

Contiguous vector-port functions can share a base name while preserving their
individual types, attributes and enums. Whole/sliced references and child bindings
replay through associated flat models. See [typed port functions and bounds](docs/src/pattern/pattern-generation.md#typed-vector-port-functions).

Flat TAP output includes instruction-register writes, capture comparisons and
their `iApply` boundaries. Explicit `tap.INSTRUCTION` reads/writes can be replayed
using the same BSDL model. If reset permits several instruction encodings, a
read or partial write must first supply the unknown instruction bits explicitly.

For write-only batches in larger networks, a dependency-guided planner groups
reachable reset/selector controls before accessing their targets. It can handle
deep SIB chains beyond the bounded solver's 32-scan horizon and retain open
paths for reuse. Each scan still passes concrete replay; explicit user writes,
including partial writes, retain their requested values. Protected resource bits
remain fixed unless that apply explicitly requests a new value. Cases the heuristic
cannot plan use the existing bounded solver. It does not guarantee globally
shortest patterns. See [scheduling behavior and limits](docs/src/pattern/pattern-generation.md#dependency-guided-scheduling).

`iMerge` blocks are flattened into the same output stream. Compatible calls
containing reads/writes of disjoint ScanRegisters or DataRegisters and writes to unconnected
primary data/control inputs (including slices, aliases and X masks) can
share applies by apply depth, preserving each call's order. Other supported calls
retain serial order, including AccessTogether aliases, waits and resource commands; nested merges are supported. The tool validates each result
through the existing scheduler and concrete replay, and retries serial execution
if a combined schedule fails. `iTake`/`iRelease` protect individual ScanRegister,
DataRegister, DataInPort/DataOutPort and parallel address/read-enable/write-enable
port bits assigned by an applied write or
supported `iState` assumptions, including indexed and alias resources, instance storage ownership and nested-call lifetime handling.
A partial release leaves other taken bits protected. Tessent's default-instance
`iTake` and `-persistent` option are supported within the ordered input stream.
An explicit `iReset` or `iReset -sync` clears existing resource ownership after
the hardware reset and discards queued reads/writes without applying them;
use a new `iTake` to reserve resources again. Malformed queued targets and values
still fail validation. Calls containing
reservations remain serialized. Named pattern sets can carry outstanding
reservations with `--no_initial_ireset`. See the [pattern-set and setup/end
procedure examples](docs/src/pattern/pattern-generation.md#named-pattern-sets-and-scan-setupend-procedures)
and [resource limits](docs/src/pattern/pattern-generation.md#resource-reservations).

For an ordinary scan network:

```sh
icl-pattern-generation --icl design.icl overrides.icl \
  --pdl setup.pdl test.pdl --top_module Top \
  --output result/Top.pdl --debug --log result/run.log
```

For an AccessLink with a BSDL model:

```sh
icl-pattern-generation --icl design.icl --bsdl DEVICE device.bsdl \
  --pdl setup.pdl test.pdl --output result/Top.pdl --debug
```

Vendor-exported physical patterns can contain scan loads discarded by local reset.
Use `--physical_pdl` to replay those loads literally, with one CSU per nonempty
`iApply` and comparisons before update. Each register apply can target a single
bound TAP or one Tessent TAP on a board with independent scan paths. Board
replay supports BSDL-exported and DFT-inserted Tessent controllers.
Generated output retains the shifted bits and must be replayed with the same option.
Ordinary mode continues treating `iWrite` as a final register-value objective.
Physical mode requires binary loads, direct common TAP controls and explicit
`iReset`. A full-width `iScan -ir` or `iScan` on the root TAP can occupy its
own apply. On a scan-only board with independently controllable TAP lanes,
name the root TAP interface in each raw scan. A shared TCK requires separate
TMS pins so the other TAPs can stay in idle. Mixed data access, AccessTogether
aliases, end-state defaults and `--only_release_local_reset` remain unsupported.

For controller-driven patterns, the generator assumes each controller is
an IEEE 1149.1 TAP. The same state machine applies to every TAP on a board.
Standalone scan paths remain supported. The generator needs the actual
instruction encodings and register connections for each device.

The generator also accepts Tessent's hierarchical TAP exports on a chip or
board. Supply the BSDL entity for each BSDL-derived export. For a standalone
controller with a typed child state machine and explicit IR and BYPASS
routes, the generator can build its own model from ICL without vendor
attributes. The
[ICL-only example](docs/src/pattern/pattern-generation.md#operating-a-tap-from-icl-alone)
resets a TAP, loads BYPASS and checks the captured bit without BSDL.
When the TAP declares IDCODE, reset selects its 32-bit identification
register. Try the [IDCODE example](docs/src/pattern/pattern-generation.md#reading-idcode-after-reset).
The [worked two-chip example](docs/src/pattern/pattern-generation.md#tessent-generated-tap-controllers)
replays a Tessent procedure on two separate TCK pins.

The PDL must contain `iReset` before the first TAP transaction. `iReset -sync`
uses five TMS-high cycles even when TRST exists. The scheduler selects IR/DR
transactions and checks each result through concrete controller/event replay.
`iApply -together` requires all queued writes to update on one TCK cycle;
prerequisite scans may precede that cycle. It does not require reads to occur
together. An ICL alias marked `AccessTogether` requires its supported members
to share one scan or parallel-port operation. This includes direct primary-input
writes and primary-output observations. Nested aliases and slices retain the
whole-group constraint; unrelated accesses can use separate operations. Alias `iApplyEndState` supplies
a default for supported ScanRegister, DataRegister or primary-input bits. Explicit writes
override it for one apply; the next apply or end of the input sequence restores
the default. A SIB can close in the update that writes its selected TDR. See the
[runnable alias example](docs/src/pattern/pattern-generation.md#alias-access-group-example)
for generation and replay commands.

`iRead` and `iWrite` accept numeric values or names from the target's `RefEnum`.
An alias uses its own `RefEnum`; generated PDL spells the resolved values as
binary numbers, including X masks.
See the [command support table](docs/src/pattern/pattern-generation.md#command-support)
before choosing a PDL sequence; parsing a command does not imply that the
experimental generator can execute it.

For purely combinational networks, `iWrite` can drive primary DataInPort pins
through data ports and aliases, including OneHotDataGroup Port contributors
with uniform explicit enables. Output X writes retain the target's controlling
value; fixed OneHot width padding follows the measured Tessent behavior.
Networks driven by primary pins also support selectable and addressed
DataRegister writes, cascades, and reads routed to DataOutPorts through forwarding,
DataMuxes and OneHotDataGroups. Shared address buses use separate applies as needed.
Read comparisons do not set register contents. Reads preserve the storage they
observe, including while resolving output enables. Generated PDL and flattened
ICL are checked by replay; see the [DataRegister example and limits](docs/src/pattern/pattern-generation.md#dataregister-access).
The serial and single-TAP backends also support scan-driven selectable/addressed
DataRegister writes and reads captured through ScanRegisters. Capture uses the
value before the same scan's Update; a read and write can share that scan.
Shared-address write banks use address groups to avoid searching write-order
permutations; already-satisfied values share the required controller update.

Explicit DataRegister `ReadCallBack` and `WriteCallBack` requests execute
their PDL procedures at `iApply`. Reset cancels queued requests.
[Mixed caller groups](docs/src/pattern/pattern-generation.md#mixed-ordinary-and-callback-caller-groups)
protect known caller write goals across procedure frames, including indirect
effects. [Mixed aliases](docs/src/pattern/pattern-generation.md#mixed-ordinary-and-callback-alias-bits)
preserve inversion, sparse ranges, segmented ports and procedure identity
during local-reset rewriting.

With `--model_readback`, an invoked callback can expose
[ordinary endpoint observations](docs/src/pattern/pattern-generation.md#actual-endpoint-observations-in-write-callbacks).
Abstract callback storage stays unknown. See the
[callback example and limits](docs/src/pattern/pattern-generation.md#explicit-dataregister-callback-execution),
[transparent downstream write prerequisites](docs/src/pattern/pattern-generation.md#transparent-downstream-write-callbacks)
and [serial fallback inside merges](docs/src/pattern/pattern-generation.md#callbacks-within-merge-calls).
Physical callback output remains unsupported. The
[callback benchmark](docs/src/pattern/pattern-generation.md#primary-solver-state-in-callback-heavy-models)
covers models with unused storage.

Scalar `OneHotScanGroup` returns also work on standalone and single-TAP scan
networks, including nested groups and inverted returns. Scheduling requires one
known-enabled contributor and holds the other contributors disabled; inactive
nested groups may be zero-hot. These one-hot paths have local replay/regression
coverage; they are not new Tessent certificates.

A single physical scan path may be observed by several direct, inverted or
hierarchically forwarded `ScanOutPort` bits. Equivalent observations reuse one
scan transaction. Independently enabled observations of that same path retain
their enable conditions; the scheduler chooses a known-enabled observation.
A standalone client with named `Chain` pairs can also clock disjoint chains
simultaneously, including unequal lengths. Shared storage or scan inputs still
require additional event scheduling. Interface-free networks also infer disjoint
lanes, including vector one-hot returns, when every possible route from an
output reaches the same distinct input bit and no lane shares graph vertices.
This uses the existing common virtual clock; TAPs and declared interfaces still
require their supported event/chain models.

A single scan chain can use indexed bits of a vector `ScanInPort`, including
mux-selected or inverted inputs and one lane of a vector `OneHotScanGroup`.
Replay preserves the other input bits. Declared scan controls require supported
event handling. Explicit or inferred standalone clients now drive capture, shift,
update and clock phases through their bound controls, with concrete replay.
Bounded event planning also tracks hidden storage clocked by those controls.
Disjoint named chains may use separate vector input/output lanes.

`iState` can record numeric assumptions for ScanRegister/DataRegister storage and top-level
DataInPort/SelectPort pins without generating a hardware transaction. Internal
ports and controller-owned instruction state cannot be overwritten this way.
Use --model_readback for concrete PIO and serial-register observations,
including bound TAPs and existing scalar raw interface scans. Named opaque
parallel chains return unknown data with separate variable-width histories.
The mode returns bitwise miscompares and failure counts during generation.
It is opt-in and uses modeled data. Absolute and relative system-clock waits
on clock-independent models preserve the observation history and failure count.
Reads after a TCK wait reflect the replayed idle clock edges for modeled standalone
networks with an explicit root client, including fixed named chains, and for
reset, bound TAPs.
Other clock-driven histories and broader raw topologies remain open.
See the [runnable readback examples](docs/src/pattern/pattern-generation.md#raw-interface-and-chain-readback).

Declared-width opaque children can be scanned through qualified scalar routes
with modeled parent registers. A held selector can pass through a modeled
instance's `DataOutPort` to open an opaque child. The returned opaque bits stay
unknown. See the [opaque-child examples](docs/src/pattern/pattern-generation.md#one-fixed-width-opaque-child-on-a-scalar-scan-route)
and the [selector wiring](docs/src/pattern/pattern-generation.md#forward-an-opaque-child-selector-through-a-modeled-output).

The generator's [verification record](docs/src/pattern/pattern-generation.md#current-verification)
lists regression and replay checks, along with the strict coverage gate that
remains unmet.

For qualified common-phase TAPs after explicit reset, `iRunLoop COUNT` (or `COUNT -tck`)
adds idle TCK cycles and retains the full count in generated PDL. Counts must
be known unsigned 64-bit integers, with no unapplied reads or writes.
Checked system-clock waits (`iClock` followed by `iRunLoop COUNT -sck PORT`)
support relative clock routes that do not drive modeled data or events.
Absolute-time waits (`iRunLoop -time VALUE`) preserve the exact requested
minimum delay on storage-free models and clock-independent DataRegister
networks. A wait does not invoke register callbacks. Logical PDL also accepts
initialized TAPs sharing one TCK in Run-Test/Idle when both clock edges
preserve the complete scan state. Use `--active_tck_period` to replay a
state-changing elapsed wait on one bound TAP or a group of separately clocked
TAPs. The wait rounds up to a shared cycle boundary. With explicit per-pin
timeplates, scan-register capture data may cross between TAPs when the
declared edges have a unique modeled result. Replay the elapsed PDL with
the same active timing options.
For [one standalone client TCK with gated or inverted child clocks](docs/src/pattern/pattern-generation.md#elapsed-waits-on-a-standalone-scan-client),
`--active_tck_period 100` converts a 250 ns wait to `iRunLoop 3 -tck` in
logical PDL. Replay the counted output without the period option.
Counted standalone TCK waits can advance independently gated registers on
opposite phases of the same root clock. See the
[clock and time limits](docs/src/pattern/pattern-generation.md#absolute-time-waits-without-clock-driven-state).

| Option | Behavior |
|---|---|
| `--icl FILE...` | Load ICL in order; later module definitions override earlier ones with warnings. |
| `--skip_child_blocks FILE...`, `--skip_child_block FILE...`, `--skip FILE...` | For these paths from `--icl`, stop at the first top-level `//tessent_pragma child_block_beginning` comment. A file without the pragma loads in full. |
| `--pdl FILE...` | Execute PDL in source order; procedure replacements affect subsequent calls. |
| `--bsdl ENTITY FILE` | Load the BSDL model for an AccessLink or a Tessent BSDL-derived TAP. Repeat for additional entities. |
| `--top_module NAME` | Select the top; otherwise infer a unique root and print a warning. |
| `--output PATH` | Write generated PDL; defaults to `out/<top>.pdl`. |
| `--physical_pdl` | Replay one physical capture/shift/update per nonempty apply. Register operations can target one isolated TAP per apply, including [BSDL-bound AccessLinks](docs/src/pattern/pattern-generation.md#physical-reset-pattern-replay) and Tessent controllers. Full-width binary raw scans can use [one shared tester TDI](docs/src/pattern/pattern-generation.md#share-one-tdi-across-independent-taps) on qualified boards. Use the same option for generated-output replay. |
| `--stil PATH` | Also write STIL vectors from concrete replay of register PDL and binary raw scans on supported independent TAPs and serial TAP cascades. Targeted raw scans can use [shared TMS](docs/src/pattern/pattern-generation.md#share-one-tms-across-independent-taps) with separate clocks. See [TAP STIL export](docs/src/pattern/pattern-generation.md#exporting-tap-vectors-as-stil). |
| `--stil_timing PERIOD RISE FALL STROBE` | Set the STIL vector period, TCK edge offsets, and TDO compare offset in whole nanoseconds. |
| `--stil_clock_timing TCK PERIOD RISE FALL STROBE` | Override the timeplate for a named root TCK pin. Repeat for additional pins. |
| `--active_tck_period NS` | Set the whole-nanosecond period for elapsed waits on [one standalone client TCK](docs/src/pattern/pattern-generation.md#elapsed-waits-on-a-standalone-scan-client) or [bound TAPs](docs/src/pattern/pattern-generation.md#pulse-tck-during-an-elapsed-wait). Use per-pin timeplates for unequal TAP rates. |
| `--debug` | Also write `debug/<top>.icl` beside the output, including TAP/BSDL metadata for replay. |
| `--log PATH` | Copy stdout diagnostics to a file. |
| `--local_reset_structure PATH` | Write a [JSON map of instances to local reset controls](docs/src/pattern/pattern-generation.md#local-reset-structure). Each value names an `iWrite` pin or register bit. Works with ICL alone or alongside PDL generation. |
| `--local_reset_commands PATH` | Write a [PDL fragment](docs/src/pattern/pattern-generation.md#local-reset-commands) with the first occurrence of each local reset release write and the required applies. |
| `--only_release_local_reset PATH` | Write source PDL with required reset releases at caller sites. Preserve procedure definitions. |

When a PDL operation reasserts a released local reset, the generator
writes a [report](docs/src/pattern/pattern-generation.md#local-reset-reassertion-report)
beside the main pattern. For example, `--output run/main.pdl` yields
`run/main.rpt` with the affected instances, controls and PDL call sites.

To skip child blocks in three selected files, list all five ICL files in their
read order and use the same path spellings for the selection.

```sh
icl-pattern-generation --icl aaa.icl yyy.icl zzz.icl xxx.icl cccc.icl \
  --skip xxx.icl yyy.icl zzz.icl --pdl test.pdl
```

For a single bound TAP, `iRunLoop 3 -tck` adds three idle pulses to
the STIL output at the selected TCK period. See the
[STIL guide](docs/src/pattern/pattern-generation.md#exporting-tap-vectors-as-stil).

Repeated caller sites can use recorded invocation order when identical arguments
need different releases; procedure text remains unchanged.

The reset-only output releases prerequisite TDRs in dependency order and groups
independent releases under one `iApply`. It chooses release paths that respect
resource reservations, including taken-but-unwritten bits of a control register.
Inserted partial writes avoid acquiring new reservations. It does not insert
SIB-opening commands.
Before publishing it, the tool re-executes the rewritten PDL and verifies the
operation sequence. Whole-loop prerequisites preserve repeated pending writes
and entry prefixes; literal-site fallback retains repairable internal-reset loops.
Repeated literal write/call sites can dispatch different releases from recorded
invocations, including supported cases with identical evaluated arguments.
Arguments are evaluated once, and caller scope and procedure bytes are preserved.
Repairs that require procedure-body edits or unsafe queue changes retain
diagnostics. See
[local-reset behavior and limits](docs/src/pattern/pattern-generation.md#local-reset-output).

Mixed DataRegister access can alternate primary-input and scan frames, including
single-TAP networks and primary-output reads. The shared scheduler preserves
pending observations and reservations, verifies concrete state transitions, and
retains required scan-controller updates. Forwarded, inverted and computed data-port
writes use the same scheduler, including mux/logic/one-hot sources and supported
`AccessTogether` groups; see [data-port writes](docs/src/pattern/pattern-generation.md#computed-data-port-writes). Two mixed-I/O cases have forward
Tessent fixed-point certificates; see [support and limits](docs/src/pattern/pattern-generation.md#mixed-parallel-and-serial-frames).

Independent register accesses and direct primary-input writes, including slices,
aliases and X masks, inside an
`iMerge` can share apply groups, including multi-apply procedures. Each procedure's
apply order is preserved; conflicts and stateful commands retain serial handling.
See [merge behavior](docs/src/pattern/pattern-generation.md#merge-scheduling).

Three further TAP cases covering computed-port writes, child-enable ownership,
and merged observations are certified in both directions with Tessent 2026.2.
The offline suite contains 114 directional certificates across 78 cases
(58 forward and 56 reverse), plus seven legacy certificates.
[Run the comparisons](docs/tests/tessent-goldens.md#commands).

The experimental retargeter supports qualified multi-TAP, system-clock waits,
feedback reset handling and shared serial routes. The
[model coverage matrix](docs/src/pattern/pattern-model-coverage.md) describes
the supported combinations. [Open requirements](docs/src/pattern/remaining-work.md)
cover additional overlapping routes, gated events, resource lifecycles,
stateful elapsed waits and vendor qualification.

Single-TAP shadow registers with phase-qualified capture, shift and
update controls now use event scheduling and full concrete replay, including
bypassed storage. Four slice-reservation probes have fresh Tessent 2026.2
certificates in both directions. See [shadow-register support and bounds](docs/src/pattern/pattern-generation.md#hidden-serial-storage-events).
Earlier Tessent 2026.2 runs qualify the three reservation probes and
the SIB-close/reopen probe in both directions, and the transitive-reset probe
in the forward direction. The latter feeds our flat output to Tessent; Tessent
does not automatically release the local resets in the original source PDL.
These certified cases run offline in ordinary regression; see
[evidence and remaining limits](docs/tests/tessent-goldens.md#tap-and-reset-qualification).
Unsupported cases report errors. Search limits are reported as limits, not proof
that a target is unreachable. Generated PDL describes register operations, not
ATE pin-vector files. Input files are protected from output-path aliasing.

Start with the [complete input example](docs/src/pattern/pattern-generation.md#complete-serial-example).
For BSDL-backed access and idle cycles, use the
[runnable TAP example](docs/src/pattern/pattern-generation.md#single-tap-idle-example).
See the [generator guide](docs/src/pattern/pattern-generation.md) for commands, limits,
round-trip checks and validation evidence. The four editor tools remain
independent of PDL execution and pattern generation.

Fixed disjoint modeled root parallel raw chains now retain actual per-chain
readback under one common capture/shift/update group. See the
[parallel raw example and limits](docs/src/pattern/pattern-generation.md#modeled-parallel-raw-scans).

Use `make model-corpus-check` to audit per-file default models against an explicit
canonical/unsupported registry, with current source and tool evidence. See the
[model audit commands and limits](docs/src/pattern/pattern-generation.md#current-verification).

## Documentation and license

The [developer handbook](docs/README.md) links features to their implementation
and tests. Start with the [first build](docs/src/development.md#first-build)
or use the [source map](docs/src/architecture.md) to find a class or function.

The project uses the [MIT License](LICENSE). Third-party components and fixtures
retain their notices; see [third-party notices](docs/third-party-notices.md) and
[test sources](tests/cases/SOURCES.md).
