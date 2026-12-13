# IEEE 1687-2014 parser review

**Both parsers have conformance gaps in `--strict-ieee` mode.** On 2026-12-13
at `85bf0f7`, the ICL tools rejected two permitted forms and accepted eight
counterexamples. The PDL tools accepted five counterexamples. Each language
server agreed with its formatter. The [15 reproductions](#reproducing-the-differences)
show the observed behavior and a control for each input.

Start with [project requirements L5–L8](../../requirements.md#ieee-1687-2014-parser-requirements)
for the intended behavior. Use the [rule-by-rule assessment](ieee1687-rules.md)
to look up a particular clause, including [ICL ports](ieee1687-rules.md#ports),
[registers](ieee1687-rules.md#registers), [PDL calls](ieee1687-rules.md#pdl-definitions-prefixes-and-calls)
and [level-1 results](ieee1687-rules.md#pdl-level-1).

## Scope and results

The reference is [IEEE Std 1687-2014](https://standards.ieee.org/ieee/1687/3931/),
Clauses 6–8, printed pp. 56–189 (PDF pp. 70–203). The detailed productions and
rules govern this review. Annexes A–C are informative. Page references below
use printed numbers. Add 14 for the PDF page.

The [inventory](../../../tests/cases/ieee1687/rules.csv) matches the
lettered blocks by clause, page, letter and provision type. It covers 492 rules,
12 permissions and 5 recommendations. Nested lists count under their parent
letter. **Eleven findings relate to lettered provisions**, including two
permissions. **Four more concern grammar productions** (D12–D15). The
production findings sit outside the row counts.

| Clause | Local | Partial | Gap | Binding | Model | Runtime | Hardware | Advisory | Open | Total |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 6 · ICL | 101 | 112 | 10 | 35 | 33 | 35 | 18 | 2 | 1 | 347 |
| 7 · PDL | 5 | 23 | 1 | 27 | 2 | 75 | 0 | 3 | 0 | 136 |
| 8 · PDL level 1 | 0 | 0 | 0 | 6 | 0 | 20 | 0 | 0 | 0 | 26 |
| **Total** | **106** | **135** | **11** | **68** | **35** | **130** | **18** | **5** | **1** | **509** |

- **Local** means the frontend implements the stated document check or
  permits the specified syntax. **Partial** identifies the part it checks
  and a boundary such as unresolved values or calls. **Gap** means a specific
  input demonstrates a difference. A gap takes precedence over partial support.
- **Binding** requires resolved objects, roles or connections. **Model** needs
  inferred values or network behavior. **Runtime** needs execution, scheduling
  or readback. **Hardware** needs an implementation or a simulation model.
  Parser acceptance leaves these obligations unverified.
- **Advisory** marks guidance. **Open** marks §6.4.10(j), whose ternary
  operator has no matching production on p. 123.

These counts describe the scope of the evidence. They cannot yield a
conformance percentage. For example, the PDL tools recognize the four
level-1 commands, while their 26 lettered provisions concern binding or
execution. The review covers the two shared editor frontends. See the
[generator model scope](../../src/pattern/pattern-model-coverage.md) for
separate execution support.

## ICL findings

| ID | Clause and page | Expected behavior and observed difference |
|---|---|---|
| D01 | 6.3.7(a), p. 62 | A line comment ends with LF or CRLF. The scanner accepts EOF and the formatter adds a newline. |
| D02 | 6.3.8(j), p. 64 | Reducing a child width from two bits to one discards a significant bit of an attribute literal. Strict mode misses the truncation. |
| D03 | 6.3.12(d), pp. 70–71 | A reset input may feed a data mux for reset distribution. The parser also accepts that mux driving an ordinary data output. |
| D04 | 6.4.8(e), p. 114 | A two-bit register instance retains a one-bit sized reset. The declaration fits only under the original parameter value. |
| D05 | 6.4.8(p), p. 115 | A scan register directly selects a scan mux. The missing known reset for that selector bit goes undiagnosed. |
| D06 | 6.4.8(u), p. 115 | A bare register name in `ScanInSource` selects its rightmost bit. Strict mode reports a rightmost-bit error. Explicit `r[0]` works for `r[3:0]`. |
| D07 | 6.4.9(u), p. 121 | Two registers in one group share the same address. Strict mode accepts the collision even with no parent offsets. |
| D08 | 6.4.9(v), p. 121 | A two-bit addressable register fits its output group but exceeds the one-bit logical data input. Strict mode accepts it. |
| D09 | 6.4.11(d), p. 125 and 6.4.6.23(d), p. 107 | A two-input `ScanMux` can use `ToIRSelectPort` as selector. Strict mode rejects the selector class. |
| D10 | 6.5.2(h)(4), p. 137 | An alias end state reaches a register without a reset via another alias. Strict mode catches the direct reference and misses the indirect one. |

The [lexer](../../../src/icl/icl_lexer.l) matches a line comment up to
the next newline or EOF. In the [ICL validator](../../../src/icl/icl_validation.cc),
`Run` revisits ports with instance parameters. Register properties and
attributes are checked in the module's original environment. `Source`
checks immediate source kinds, `Mux` uses a generic selector role, and
`Groups` compares member sizes against group width. `Aliases` tracks
cycles but tests register resets on immediate targets. These boundaries
explain why existing width and cycle tests can pass alongside D02–D10.

## PDL findings

| ID | Clause and page | Expected behavior and observed difference |
|---|---|---|
| D11 | 7.6(k)(3), p. 153 and 7.7, pp. 154–155 | Level 0 accepts form feed between a command and its operand. The grammar allows space, tab and line continuation there. |
| D12 | 7.9.5, p. 160 | Level 0 accepts a nested one-element formal `{{a}}`. The nested production requires a name and a default. A required argument uses `{a}`. |
| D13 | 7.7, p. 154 and 7.9.12, p. 169 | Level 0 accepts braced decimal scan data `{1}`. Use bare decimal or a braced binary or hexadecimal payload. |
| D14 | 8.4.1, p. 184 and 7.7, p. 155 | `iGetReadData` accepts an indexed object with `-chain`. The option belongs to the scan-interface alternative, which has no vector index. |
| D15 | 8.4.2, p. 187 and 7.7, p. 155 | `iGetMiscompares` accepts the same invalid combination. A scalar interface name with a chain is syntactically valid. |

In the [PDL frontend](../../../src/pdl/pdl_document.cc), Tcl parses the
word boundaries and splits the argument list before the level-0 checks.
`Analyze` permits quoting on scan data and validates the normalized number.
For readback, it checks the target and chain option independently. D14 and
D15 use literal object names, so the grammar choice is visible without
executing Tcl or looking up an ICL module.

## Reproducing the differences

Build the tools using the [verification commands](#verification). Run each
input separately on standard input, for example with
`build/icl-format --strict-ieee` or `build/pdl-format --strict-ieee`.
Omit the flag to compare compatibility mode. An accepted input returns 0.
A rejected input returns 2 with a diagnostic. Leave off `--check` here
because it can return 1 for a valid file that needs formatting.

The two strict rejections are D06 and D09. Both modes accept every control.
Compatibility mode accepts all 15 original inputs. Each control changes
only the indicated text and isolates a parsing decision. It need not
describe a functionally equivalent device.

### ICL inputs

For D01, send the exact bytes without a trailing line ending. Change
`'%s'` to `'%s\n'` for the control.

```sh
printf '%s' 'Module M { DataInPort d; } //tail' | build/icl-format --strict-ieee
```

Each of the following blocks is a separate input. For the control, make
the indicated replacement once.

**D02** Change `W = 1` to `W = 2`.

```icl
Module M {
  DataInPort d;
  Instance c Of C {
    Parameter W = 1;
  }
}
Module C {
  Parameter W = 2;
  DataOutPort q;
  Attribute a = $W'b11;
}
```

**D03** Change `DataOutPort` to `ToResetPort`.

```icl
Module M {
  DataInPort s;
  ResetPort r;
  DataMux m SelectedBy s {
    1'b0 : r;
    1'b1 : s;
  }
  DataOutPort q {
    Source m;
  }
}
```

**D04** Change `W = 2` to `W = 1`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source c.o;
  }
  Instance c Of C {
    Parameter W = 2;
    InputPort i = i;
  }
}
Module C {
  Parameter W = 1;
  ScanInPort i;
  ScanOutPort o {
    Source r[0];
  }
  ScanRegister r[$W - 1:0] {
    ScanInSource i;
    ResetValue 1'b0;
  }
}
```

**D05** Change `ScanInSource i;` to `ScanInSource i; ResetValue 1'b0;`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source m;
  }
  ScanRegister r {
    ScanInSource i;
  }
  ScanMux m SelectedBy r {
    1'b0 : i;
    1'b1 : r;
  }
}
```

**D06** Change `ScanInSource r;` to `ScanInSource r[0];`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source s;
  }
  ScanRegister r[3:0] {
    ScanInSource i;
  }
  ScanRegister s {
    ScanInSource r;
  }
}
```

**D07** Change the first `AddressValue 0;` to `AddressValue 1;`.

```icl
Module M {
  DataInPort d;
  AddressPort a;
  WriteEnPort we;
  ReadEnPort re;
  DataOutPort q {
    Source g;
  }
  OneHotDataGroup g {
    DataRegister r {
      AddressValue 0;
    }
    DataRegister s {
      AddressValue 0;
    }
  }
}
```

**D08** Change `DataInPort d;` to `DataInPort d[1:0];`.

```icl
Module M {
  DataInPort d;
  AddressPort a;
  WriteEnPort we;
  ReadEnPort re;
  DataOutPort q[1:0] {
    Source g;
  }
  OneHotDataGroup g[1:0] {
    DataRegister r[1:0] {
      AddressValue 0;
    }
  }
}
```

**D09** Change `SelectedBy ir` to `SelectedBy d`.

```icl
Module M {
  TMSPort t;
  ToIRSelectPort ir;
  DataInPort d;
  ScanInPort i;
  ScanOutPort o {
    Source m;
  }
  ScanRegister a {
    ScanInSource i;
  }
  ScanRegister b {
    ScanInSource i;
  }
  ScanMux m SelectedBy ir {
    1'b0 : a;
    1'b1 : b;
  }
}
```

**D10** Change `ScanInSource i;` to `ScanInSource i; ResetValue 1'b1;`.

```icl
Module M {
  ScanInPort i;
  ScanOutPort o {
    Source r;
  }
  ScanRegister r {
    ScanInSource i;
  }
  Alias a = r;
  Alias b = a {
    iApplyEndState 1'b1;
  }
}
```

### PDL inputs

D11 uses a literal form feed (byte 0x0C). Replace `\f` with one space
for the control.

```sh
printf 'iPDLLevel 0 -version STD_1687_2014\niProcsForModule M\niProc p {} { iRead\fr; }\n' | build/pdl-format --strict-ieee
```

**D12** Change `{{a}}` to `{a}`.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc p {{a}} { iApply; }
```

**D13** Change `{1}` to `{0b1}`.

```tcl
iPDLLevel 0 -version STD_1687_2014
iProcsForModule M
iProc p {} { iScan si 1 -si {1}; iApply; }
```

**D14** Change `r(0)` to `r`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iGetReadData r(0) -chain c
```

**D15** Change `r(0)` to `r`.

```tcl
iPDLLevel 1 -version STD_1687_2014
iGetMiscompares r(0) -chain c
```

## Compatibility

Use the default mode for the documented dialects. Use `--strict-ieee`
on the formatter or in the server launch arguments for a portability
check. The modes have distinct acceptance sets.

| Example | Default | Strict | Evidence |
|---|---|---|---|
| `ToTCKPort` with `Source`, parameterized clock divider | Accept | Reject | Tessent Shell Reference 2023.4, [ICL topics](../../src/icl/icl-conformance-review.md), I97 and I-factor |
| `iApply -end_in_pause`, `iTake r -persistent` | Accept | Reject | Tessent Shell Reference 2023.4, [PDL topics](../../../tests/cases/pdl_eda/README.md#compatibility-evidence), P17 and P27 |
| `iRunLoop -tck 10` | Accept | Reject | [Observed Synopsys SLM input](../../../tests/cases/pdl_eda/README.md#compatibility-evidence), P19. The count-first form is portable |
| Abbreviated `iPDLLevel 0` | Accept | Reject | Fragment support, P02. Use `iPDLLevel 0 -version STD_1687_2014` for a complete stream |
| Repeated `ToTMSPort` sources in I94 or repeated interface defaults in I136 | Reject | Accept | Default singleton checks and strict repeated-item grammar |
| Significant scan overflow or required formal after a default | Reject | Reject | P61 and P41. Preserve the original vendor diagnostic cases |

The [ICL corpus](../../../tests/cases/EDA_CORPUS.md) and
[PDL corpus](../../../tests/cases/pdl_eda/README.md) identify input
provenance. A vendor file can contain an extension or a genuine error.
These results establish offline parser behavior only. No live vendor
runtime or hardware was exercised.

## Verification

Run from the repository root with the [build prerequisites](../../src/development.md#first-build).
The corpus audit also builds model tools that require Z3.

```sh
make -j4 icl-dynamic pdl-dynamic BISON=/usr/bin/bison
python3 tests/src/test_ieee1687.py --build build
python3 tests/src/icl/test_icl_conformance.py --binary build/icl-format
python3 tests/block_review.py --binary build/icl-format
python3 tests/src/icl/test_icl_diagnostics.py --binary build/icl-lsp
make syntaxcheck keywordcheck pdlcheck corpuscheck BISON=/usr/bin/bison
```

The 2026-12-13 run used the dynamic binaries built with GCC 16.2.1 and
Bison 3.8. All commands above passed.

| Check | Evidence at the reviewed revision |
|---|---|
| [IEEE runner](../../../tests/src/test_ieee1687.py) | 248 ICL and 137 PDL sources × two modes = 770 checks, each comparing CLI and LSP |
| ICL | 2,180 conformance cases, 714 block cases, 29,956 syntax variants (263 seeds excluded), 5,568 keyword cases and 7 diagnostic tests |
| PDL | 212 block cases and 438 syntax properties. The 453 vendor paths map to 137 streams, with 115 accepted and 22 expected diagnostics |
| Additional review | D01–D15 plus a control each, in both modes. All 60 CLI/LSP comparisons agreed on the observed outcomes |

The [matrix](../../../tests/cases/ieee1687/rules.csv) links examples for
162 of 509 rows. Its 91 historical gaps each have at least one strict
acceptance and one strict rejection in the [fixture set](../../../tests/cases/ieee1687/validation.json).
The runner checks these expectations, formatting stability, rejection
without edits and diagnostic agreement. A shared example can exercise
several rules. The additional D inputs were checked separately with the
same CLI/LSP comparison helper. They are outside the 770 regression checks.
For a future fix, add the input and control under their clause and verify
both modes against the intended behavior.
