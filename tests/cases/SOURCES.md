# Where the test cases come from

Every file under `tests/cases/` sits in a directory naming where it came from. `pass/` files must format cleanly, idempotently and without losing a character; `fail/` files must be rejected with exit code 2. Both are run through stdin *and* through a real file.

## IEEE 1687-2014 parser audit

[The matrix](ieee1687/rules.csv) is a manual inventory of numbered provisions,
with printed page references and short implementation notes. The
[fixtures](ieee1687/validation.json) are locally authored minimal sources.
I01–I150 and P01–P100 preserve the original probes. Named controls isolate
specific errors and valid alternatives. A null result denotes acceptance,
a string selects the expected diagnostic and positions are zero-based UTF-16.
The original eight-bit spaced scan and four unsized block examples remain
negative controls. Their positive counterparts use sufficient widths. No
vendor input was rewritten for this audit.

## Public corpus

- [warptap wrapper chain](pass/warptap/README.md): one byte-identical ICL golden
  fixture, five new module definitions, Apache-2.0. The smaller block-only
  example was excluded because its modules occur in the chain.
- [Origen PDL](upstream/pdl/origen/README.md): the original incomplete upstream
  example is an expected negative; a separately completed version is positive.
  Both enter CLI/LSP procedure checks and the editor corpus, with MIT notice
  retained. The upstream ICL examples already exist here and were not copied.

## Verilator-inspired formatting contracts

[ours/pdl/golden](ours/pdl/golden/README.md) contains six handwritten PDL
source/expected pairs. Only the testing approach is inspired by Verilator;
the fixtures are original ICL Toolsets tests, not upstream Verilog examples.
They enter exact-byte CLI tests, PDL block/LSP checks and editor corpus discovery.

## PDL fixtures

The [PDL block manifest](pdl_blocks.json) additionally classifies maintained
`block_review/` inputs under `standard/pdl`, `ours/pdl`, `tessent/pdl` and
`upstream/pdl`. Each entry records its clause and expected acceptance. See the
[block review](../../docs/tests/src/pdl/pdl-block-review.md) for example completion/typography
repairs, vendor extensions and the pinned upstream comparison. The upstream
case is constructed from its PDL grammar keyword list; it is not an upstream
PDL test. Imported complete vendor streams retain their own
[provenance manifest](pdl_eda/sources.json).

- `standard/pdl/basic.pdl`: manually completed/adapted IEEE 1687-2014 clauses
  7.5.5 and 7.9.5 procedure examples, with declarations/default arguments added
  to form a complete PDL command stream. Assumed ICL objects are named in comments.
- `standard/pdl/commands.pdl`: completed command forms from clauses 7.9 and
  8.3, including module bindings and procedure bodies; assumed hardware context
  is explicit in comments.
- `ours/pdl/nested.pdl` and `control_flow.pdl`: handwritten level-1 nesting,
  data preservation, Tcl script-body roles and variable/substitution fixtures.
- `tests/src/pdl/test_pdl_tools.py`: constructed positive/negative CLI and real stdio
  LSP scenarios, including values from clauses 7.7–7.8; tests create their own
  temporary workspace ICL/PDL inputs and do not execute PDL.

## Constructed syntax edge fixtures

[`ours/syntax_edges/`](ours/syntax_edges/README.md) adds 72 handwritten cases
across 15 blocks: 33 accepted and 39 rejected inputs. The conformance manifest
records their IEEE clauses and expected outcomes. Numeric boundaries, lexical
separators and recursive combinations supplement the existing keyword/rule
coverage. `ours/diagnostics/parameter_width_overflow.icl` checks rejection of a
literal whose resolved local parameter width would truncate a set bit.

## EDA project snapshots

`pass/tessent/eda/` contains 202 standalone module fixtures and
`pass/syn_slm/eda/` contains 39. Another 47 imported definitions share the four
existing original baselines instead of separate copies. See [EDA_CORPUS.md](EDA_CORPUS.md) for the
deduplication rules and [eda_sources.json](eda_sources.json) for all 230 original
paths, 31 historical revisions, hashes, source-to-module mappings and comments. This import is additional
to the earlier fixtures listed below. The subsequent
[whole-corpus audit](CORPUS_DEDUPLICATION.md) consolidates redundant copies while
preserving formatting variants and complete source examples.


## pass/standard — IEEE 1687-2014 — the standard itself

Clause and appendix text: the four Alias examples of §6.5.2, the spellings from Appendix E, the accessLink1149_def BNF with its two examples, the time units, and the 2013-revision AccessLink target.


| file | constructs it exercises |
|---|---|
| `accesslink_1149_bnf.icl` | Module, ScanInterface, AccessLink, Port, BSDL_Entity, BSDLEntity, ActiveSignals, STD_1149_1_2001, STD_1149_1_2013 |
| `allow_broadcast_on_scaninterface.icl` | Module, ScanInterface, Port, AllowBroadcastOnScanInterface |
| `standard_alias_examples.icl` | Module, Instance, InputPort, ScanInPort, DataInPort, DataOutPort, ScanRegister, DataRegister, Alias… |
| `standard_regex_samples.icl` | NameSpace, UseNameSpace, LocalParameter, Parameter, Attribute, Module, Instance, InputPort, DataInPort… |
| `std_tap_names_as_attribute_names.icl` | Module, Instance, AccessLink, STD_1149_1_2001, STD_1149_1_2013 |
| `time_units_and_2013_accesslink.icl` | Module, ToClockPort, AccessLink, Period, BSDL_Entity, STD_1149_1_2001, STD_1149_1_2013 |

6 files.

## pass/tessent — Tessent — Siemens EDA

Real tool output supplied by the user (Tessent Shell 2024.2, and two merged files), plus fragments from the Tessent IJTAG User's Manual completed into whole files.


| file | constructs it exercises |
|---|---|
| `tessent_chip_top.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort… |
| `tessent_connection_rule_option.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ScanRegister… |
| `tessent_merged_icl.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort… |
| `tessent_merged_icl_1.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort… |
| `tessent_parameterized_module.icl` | Parameter, Module, Instance, InputPort, DataInPort, DataOutPort, ScanRegister, Source, ScanInSource |
| `tessent_style.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort… |
| `wrapped_pmm_ip.icl` | Attribute, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort… |

7 files.

## pass/benchmark — IJTAG-Ecosystem/Benchmarks — A Suite of IEEE 1687 Benchmark Networks

26 files, five categories (Basic, Classic, ITC02, Standard, Advanced) plus Instruments / NetworkStructs / ScanCell. Verified byte-identical to the upstream repository by content hash.


| file | constructs it exercises |
|---|---|
| `Advanced_FlexScan.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `Advanced_TrapOrFlap.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `Basic_BasicSCB.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `Basic_Mingle.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `Basic_TreeBalanced.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, ShiftEnPort… |
| `Basic_TreeFlat.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `Basic_TreeFlat_Ex.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, ShiftEnPort… |
| `Basic_TreeUnbalanced.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, ShiftEnPort… |
| `Classic_a586710.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Classic_p22810.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Classic_p34392.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Classic_p93791.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Classic_q12710.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Classic_t512505.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `ITC02_A586710.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `ITC02_EmptyModule.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `ITC02_G1023.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `ITC02_H953.icl` | NameSpace, UseNameSpace, Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort… |
| `Instruments.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort… |
| `NetworkStructs.icl` | Parameter, Attribute, Module, ScanInPort, ScanOutPort, DataOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `ScanCell.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `Standard_CAD.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort… |
| `Standard_Kernel.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort… |
| `Standard_MultiCoreAccessLink.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, ShiftEnPort, CaptureEnPort… |
| `Standard_MultiTAP.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort… |
| `Standard_SOC_DAP.icl` | Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |

26 files.

## pass/upstream — Honza255/icl_parser — an ICL parser built on an ANTLR grammar

Its eight test ICL files (byte-identical, verified by hash) and the number literal spellings its test_icl_number.py feeds to IclNumber, transcribed into how they look in a file. Instruments.icl carries code from IEEE 1687-2014 Appendix E. Also matching_ability_gaps.icl: two constructs reachable through the reference grammar that this formatter could not match at all.


| file | constructs it exercises |
|---|---|
| `ijtag_Instruments.icl` | NameSpace, UseNameSpace, LocalParameter, Parameter, Attribute, Module, Instance, InputPort, ScanInPort… |
| `ijtag_scan_mux_001.icl` | Module, ScanInPort, ScanOutPort, DataInPort, ScanMux, SelectedBy, Source |
| `ijtag_scan_mux_002.icl` | Parameter, Attribute, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort… |
| `ijtag_test_icl_instance.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, TCKPort, ScanRegister, Source… |
| `ijtag_test_icl_scan_register.icl` | Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort, TCKPort… |
| `ijtag_test_icl_syntax_5.icl` | Parameter, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort… |
| `ijtag_test_icl_syntax_6.icl` | Parameter, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort… |
| `ijtag_test_icl_syntax_7.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, TCKPort, ToShiftEnPort, ToCaptureEnPort, ToUpdateEnPort… |
| `matching_ability_gaps.icl` | Module, Instance, InputPort, ScanOutPort, DataRegister, OneHotDataGroup, Port, Source, AddressValue |
| `number_literals_from_upstream.icl` | Attribute, Module, ScanRegister, ScanInSource, CaptureSource, ResetValue, DefaultLoadValue |

10 files.

## pass/treesitter — dtrodr/tree-sitter-icl

20 test cases extracted from `corpus/{basics,declarations,ports}.txt` of an
independent ICL grammar written for tree-sitter. Its test format is a name, an
input, `---`, then the expected parse tree as an S-expression; the inputs are
whole `source_file`s, so each is a complete input for this formatter too.
Extracted mechanically, not retyped. See `pass/treesitter/README.md`.

`regex_boundaries.icl` is written by us but derived from that grammar's
regular expressions, one construct per regex — both escape sequences, `Period`
with and without a unit, a parameter as a size, an index that is itself an
index, `|` in a mux selection, `~` on any element of a concatenation,
three-segment iProc namespaces.

One case was not carried over — `Attribute foo;` at top level. That grammar's
own comment calls it "Illegal by the spec but makes the testing much simpler",
so it is a `fail/` case instead (`fail/treesitter/top_level_attribute.icl`).

## pass/origen — Origen-SDK/ijtag — the Origen interface/driver for IEEE 1687

21 files from examples/, byte-identical to the upstream repository. 17 of them were rejected before this directory existed: 16 use `#include` and 3 use a lowercase `of`. Both are Origen extensions, spelled out in its treetop grammar. See origen/README.md.


| file | constructs it exercises |
|---|---|
| `e1.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e10.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort… |
| `e11.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e13.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e14.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e15.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e16.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `e17.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e18.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `e19.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `e2.icl` | Module, DataInPort, DataOutPort, Alias, Enum, RefEnum |
| `e20.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `e21.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, TCKPort, ToShiftEnPort, ToCaptureEnPort… |
| `e22.icl` | Module, DataInPort, DataOutPort |
| `e3.icl` | Parameter, Module, Instance, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort, CaptureEnPort… |
| `e4.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `e5.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e6.icl` | Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort, TCKPort… |
| `e7.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e8.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `e9.icl` | Parameter, Module, Instance, InputPort, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `include_semicolon_and_of_as_name.icl` | Module, Instance, ScanInPort, ScanOutPort, Source |

22 files.

## pass/p2654 — bradfordvt/P2654Simulations — IEEE P2654 modelling work

Three files under icl/standards/s1687: SReg.icl, sib_mux_pre.icl and sib_mux_post.icl were verified byte-identical to upstream. The two SIB files use lowercase `port`, contrary to IEEE 1687-2014. Their original bytes now live under fail/p2654; corrected derived inputs live under pass/ours. No documented dialect extension for lowercase `port` was found.


| file | constructs it exercises |
|---|---|
| `SReg.icl` | Attribute, Module, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `sib_mux_post.icl` | Attribute, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort… |
| `sib_mux_pre.icl` | Attribute, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, ResetPort… |

3 files.

## pass/published — Papers, application notes and articles

ICL printed in a publication: the ASSET InterTech ICL/PDL article, Keysight's "Silicon Test to Board Test" application note, ScanWorks AccessLink examples, the LiU P1687 paper Listing 8, and a Chinese ICL/PDL tutorial.


| file | constructs it exercises |
|---|---|
| `asset_ijtag_demo_network.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ScanRegister, ScanMux… |
| `connection_instrument_module.icl` | Attribute, Module, DataInPort, DataOutPort, Reg, ScanInterface, Connection, Port |
| `keysight_datamux_module.icl` | Module, DataInPort, DataOutPort, DataMux, SelectedBy, Source |
| `keysight_gpio.icl` | Attribute, Module, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort… |
| `liu_sib_and_chip_icl.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, SelectPort, ToSelectPort, ScanRegister, ScanMux… |
| `published_sib_and_chip.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, SelectPort, ToSelectPort, ScanRegister, ScanMux… |
| `real.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, SelectPort, ToSelectPort, ScanRegister, ScanMux… |
| `scanworks_accesslink_nested.icl` | Module, Instance, InputPort, ScanInPort, ScanOutPort, DataOutPort, ScanInterface, AccessLink, Port… |
| `semiwiki_tdr_module.icl` | Attribute, Module, ScanInPort, ScanOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort, TCKPort… |

9 files.

## pass/ours — Written here

Hand-written to pin a specific behaviour: a construct, a comment position, a recursion depth, a literal spelling. Most were added alongside a fix, so the commit that introduced them names the bug.


| file | constructs it exercises |
|---|---|
| `accesslink_nested.icl` | Module, AccessLink, BSDL_Entity, ActiveSignals |
| `alias_bit_range.icl` | Module, Alias |
| `alias_concat_list.icl` | Module, Alias, RefEnum, AccessTogether, iApplyEndState |
| `alias_nested_block.icl` | Attribute, Module, Alias |
| `alias_without_block.icl` | Module, Alias |
| `all_13_port_kinds.icl` | Module, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `all_port_functions.icl` | Module, ScanInPort, ScanOutPort, DataInPort, DataOutPort, ShiftEnPort, CaptureEnPort, UpdateEnPort, SelectPort… |
| `arithmetic_expression.icl` | Attribute, Module |
| `attr_with_bit_range.icl` | Module, Instance, InputPort, OutputPort |
| `attribute_comma_value_list.icl` | Attribute, Module, ScanRegister |
| `attribute_hierarchical.icl` | Attribute, Module |
| `attribute_numeric_value.icl` | Attribute, Module |
| `bare_hierarchical_name_statement.icl` | Module, ScanRegister, Source |
| `bare_use_namespace.icl` | NameSpace, UseNameSpace, Module |
| `benchmark_derived_spellings.icl` | Parameter, Module, ScanInPort, ScanOutPort, DataInPort, DataOutPort, DataRegister, ScanMux, DataMux… |
| `block_review_shapes.icl` | Parameter, Attribute, Module, Instance, InputPort, OutputPort, DataOutPort, ShiftEnPort, CaptureEnPort… |
| `bodies_with_comments_and_assignments.icl` | Module, ScanMux, LogicSignal, Connection, SelectedBy |
| `bom_stripped_not_kept.icl` | Module, ScanInPort |
| `client_tap_ports.icl` | Module, TCKPort |
| `clock_and_callback.icl` | Module, Instance, ClockPort, ToClockPort, DataRegister, ReadDataSource, AddressValue, ReadCallBack, WriteCallBack… |
| `clockmux.icl` | Module, ClockMux, SelectedBy |
| `clockmux_multiple_sources.icl` | Module, ClockMux, SelectedBy |
| `clockport.icl` | Module, ClockPort |
| `comment_nesting.icl` | Module, ScanRegister |
| `comment_opens_with_star.icl` | Module, ScanInPort |
| `comment_tab_indented.icl` | Module, ScanInPort |
| `comment_with_blank_line.icl` | Module, ScanInPort |
| `comparison_expression.icl` | Attribute, Module |
| `computed_range_bound_negative.icl` | Attribute, Module |
| `computed_range_bounds.icl` | Attribute, Module, ScanRegister, ScanInSource |
| `connection_arrows.icl` | Module, Connection |
| `crlf_line_endings.icl` | Module, ScanInPort, ScanRegister, ScanInSource |
| `datamux.icl` | Module, DataMux, SelectedBy |
| `dataregister_block.icl` | Module, DataRegister |
| `dataregister_statement.icl` | Module, DataRegister |
| `deep_recursion.icl` | Module, ScanRegister, Reg, Field, LogicSignal, Source, CaptureSource, ResetValue |
| `empty_file.icl` | — |
| `empty_module.icl` | Module |
| `enum.icl` | Module, Enum |
| `extra_ports.icl` | Module, ToIRSelectPort, AddressPort, WriteEnPort, ReadEnPort |
| `host_side_ports.icl` | Module, ToTCKPort, ToTMSPort, ToTRSTPort, ToShiftEnPort, ToCaptureEnPort, ToUpdateEnPort, ToResetPort |
| `indexed_expressions.icl` | Module, ScanRegister, ScanInSource, CaptureSource |
| `instance_of_no_body.icl` | Module, Instance, AccessLink, STD_1149_1_2001 |
| `instance_port_mapping.icl` | Module, Instance, InputPort |
| `instrument_with_refenum.icl` | Module, DataInPort, DataOutPort, ClockPort, Alias, Enum, RefEnum |
| `integer_expr_in_range.icl` | Parameter, Module, DataInPort, Reg, RefEnum, Source, ResetValue, DefaultLoadValue |
| `inverted_signals_in_concat.icl` | Module, DataOutPort, ScanRegister, Alias, Source, Enable, ScanInSource, CaptureSource, ResetValue |
| `iproc_namespace_leading_colons.icl` | Module, Instance, InputPort, DataRegister, ReadCallBack, WriteCallBack |
| `keyword_as_attribute_name.icl` | NameSpace, UseNameSpace, LocalParameter, Attribute, Module, Instance, PortGroup, LogicSignal, Alias… |
| `keyword_attr_clockport.icl` | Module, Instance, ClockPort |
| `keyword_attr_datamux.icl` | Module, Instance, DataMux |
| `keyword_attr_dataregister.icl` | Module, Instance, DataRegister |
| `keyword_attr_onehotscangroup.icl` | Module, Instance, OneHotScanGroup |
| `keyword_block_inside_register.icl` | Module, Reg, Field, LogicSignal, ResetValue |
| `literal_sized_by_parameter.icl` | Parameter, Module, DataInPort, Reg, CaptureSource, ResetValue, DefaultLoadValue |
| `logicsignal.icl` | Module, LogicSignal, Source |
| `logicsignal_boolean_expressions.icl` | Module, LogicSignal |
| `logicsignal_nested.icl` | Module, LogicSignal |
| `logicsignal_paren_list.icl` | Module, LogicSignal |
| `module_ref_global_namespace.icl` | Module, Instance, InputPort |
| `module_ref_three_segments.icl` | Module, Instance, InputPort, Source |
| `multi_instance_netlist.icl` | Module, Instance, InputPort, DataInPort, DataOutPort, Source |
| `multiple_blank_lines.icl` | Module, ScanInPort, ScanOutPort |
| `mux_comma_selectors.icl` | Attribute, Module, ScanMux, SelectedBy |
| `mux_selection_bar_and_scanout_enable.icl` | Module, ScanOutPort, ScanMux, DataMux, ClockMux, SelectedBy, Source, Enable |
| `mux_with_range.icl` | Module, ScanMux, SelectedBy |
| `namespace_and_localparam.icl` | NameSpace, UseNameSpace, LocalParameter, Parameter, Attribute, Module, Instance, InputPort, DataInPort |
| `nested_named_block_with_range.icl` | Module, Reg, Field, ScanInterface, Chain, Port, DefaultLoadValue |
| `onehotdatagroup.icl` | Module, OneHotDataGroup, Port |
| `onehotdatagroup_instance.icl` | Module, Instance, InputPort, OneHotDataGroup, Port |
| `onehotscangroup.icl` | Module, OneHotScanGroup, Port |
| `onehotscaninterface.icl` | Module, Port |
| `only_a_comment.icl` | — |
| `param_bus_ranged_assign.icl` | Parameter, Module, Instance, InputPort, DataInPort |
| `parameter_declared.icl` | Parameter, Module |
| `parameter_in_index.icl` | Module, DataOutPort, Source |
| `parameter_in_range.icl` | Module, DataInPort |
| `parameter_overridden.icl` | Parameter, Module, Instance |
| `parameterised_bus.icl` | Parameter, Module, Instance, InputPort, DataInPort, DataOutPort, Source |
| `parenthesised.icl` | Attribute, Module |
| `portgroup_comma_list.icl` | Module, PortGroup |
| `portgroup_with_comments.icl` | Module, PortGroup |
| `ports_with_bit_ranges.icl` | Module, DataInPort, DataOutPort |
| `ragged_star_comment.icl` | Module, ScanInPort |
| `ranged_names.icl` | Module, ScanMux, DataMux, ClockMux, LogicSignal, OneHotScanGroup, OneHotDataGroup, SelectedBy, Port |
| `reg_and_field.icl` | Attribute, Module, Reg, Field, WriteEnSource |
| `scaninterface.icl` | Module, ScanInterface, Port |
| `scaninterface_chain.icl` | Module, ScanInterface, Chain, Port, DefaultLoadValue |
| `scanmux_hierarchical_sel.icl` | Module, ScanMux, SelectedBy |
| `scanmux_table.icl` | Module, ScanMux, SelectedBy |
| `scanregister_range.icl` | Module, ScanRegister, ScanInSource |
| `separated_decimal.icl` | Attribute, Module |
| `several_modules.icl` | Module |
| `shift_and_logic.icl` | Attribute, Module |
| `single_port.icl` | Module, ScanInPort |
| `sized_literals.icl` | Module, ScanRegister, ResetValue |
| `toclockport.icl` | Module, ToClockPort |
| `unary_attribute_value.icl` | Module, Reg, Source, CaptureSource, ResetValue |
| `unary_complement.icl` | Attribute, Module |
| `unsized_binary_literal.icl` | Module, Instance, InputPort |
| `unsized_hex_literal.icl` | Attribute, Module |
| `wrapped_statement_no_blank_line.icl` | Module, ScanRegister, ScanInSource, CaptureSource |

103 files.

## fail/standard — rules stated by the standard or the published grammar

| file | what it must reject |
|---|---|
| `chain_outside_scaninterface.icl` | Module | Chain | Port |
| `module_level_bare_attribute.icl` | Attribute | Module |

## fail/ours — written here

| file | what it must reject |
|---|---|
| `accesslink_block_incomplete.icl` | Module | AccessLink | BSDL_Entity |
| `connection_without_semicolon.icl` | Module | Connection |
| `extra_closing_brace.icl` | Module | ScanInPort |
| `illegal_character.icl` | Module | ScanInPort |
| `instance_without_of.icl` | Module | Instance |
| `misspelled_keyword_modul.icl` | ScanInPort |
| `module_level_identifier_attribute.icl` | Module |
| `module_without_a_name.icl` | Module | ScanInPort |
| `parameter_without.icl` | Parameter | Module |
| `port_at_top_level.icl` | ScanInPort |
| `portgroup_without_list.icl` | Module | PortGroup |
| `scanmux_without_select_reg.icl` | Module | ScanMux |
| `statement_without_semicolon.icl` | Module | ScanInPort |
| `unclosed_brace.icl` | Module | ScanInPort |
| `unknown_construct_foobar.icl` | Module |

## Adding a case

Drop a `.icl` file into the directory matching its origin. Nothing else needs editing: the runner walks subdirectories.

## benchmark/ — IJTAG-Ecosystem/Benchmarks, and what the upstream tests load

26 files, byte-identical to the official repository (verified by md5), filed
as `Category_Name.icl` matching its `Category/Name.icl`.

The upstream parser's `tests/config.py` names 34 benchmark paths across its
test suite; 26 of them are these files. `test_icl_syntax_1`, `_3` and `_4` have
no `.icl` of their own — they load `COMMON_ICL_BLOCKS` plus a network from the
submodule, which is empty here. The eight paths we do not have are the six
large Advanced networks (N17D3, N32D6, N73D14, N132D4, NE600P150, NE1200P430)
plus `Standard/E30.icl` and `Standard/A586710.icl`.

Note that the two repositories file three files differently: the upstream paths
put `H953.icl` under `Basic/TreeBalanced/`, `G1023.icl` under
`Basic/TreeFlat_Ex/` and `A586710.icl` under `Basic/TreeUnbalanced/`, while the
official set puts all three under `ITC02/`. ITC02 is the source of the
circuits; the Basic directory is what each is used for.

## warptap/ — ranaumarnadeem/warptap

3 files from `tests/fixtures/golden_icl/`. Found via the second contributor
named in the upstream README, whose other DFT repository (OpenTestability)
has no ICL. These are golden fixtures — input plus expected output — and are
hand-written. The upstream test suite compares each input with its expected
formatted output. Its `scan_mux.icl` fixture exercises a bit range in `SelectedBy`.

## published2/ — found by searching, not by following links

4 files: 3 from `sklp-eda-lab/ieee_jtag_ijtag_reference` (a picorv32 TAP
controller and SIB — hand-written, and notably containing no Enum, Alias,
Attribute or AccessLink), 1 from `du2693742095/IJTAG_extension` (mostly
commented-out modules in `test/featureTest.icl`, which the formatter must
reproduce byte for byte).

## ICL and PDL separation

The pinned Honza reference ships `pdl.g4` alongside `icl.g4`. The ICL corpus
checks language boundaries with `fail/upstream/pdl_hash_comment.icl` and
`pass/upstream/pdl_shared_lexer.icl`. The local comparison uses the two grammars
separately. [Comparison procedure](../../docs/tests/src/icl/icl-verification.md) ·
[PDL test sources](pdl_eda/README.md)

## published — papers, application notes, tutorials

- `thermal_sensor_blueprint.icl` — from `BoulosMansour/ijtag-sensor-tool`
  (`sensors/`). Written by hand for a VHDL thermal-sensor entity, and its
  own header says it follows the Origen-SDK/ijtag examples. It is the only
  file that names a `client` ScanInterface and uses `SelectPort` for TMS.

## Unsupported declarations and legacy forms

Original synthetic positives containing invalid Alias parameters, Attribute signal
expressions, unsized concatenations, module-level broadcast directives, nested
NameSpace, and generic Reg/Field/Connection constructs are preserved as negatives.
Derived positives keep the intended legal feature under ours. The tutorial-derived
connection_instrument_module now lives under fail/published: its alleged tutorial
source has no retrievable citation, and its syntax is absent from IEEE 1687 and the
complete Tessent Module inventory. This is not vendor syntax evidence.

PortGroup is retained as a legacy LiU P1687 Listing8 form (alongside the existing
ScanMux and LaunchEdge compatibility), not attributed to Tessent or IEEE2014.
The real merged user files remain byte-identical. New source-specific fixtures and
precise decisions are indexed by cases/conformance.json.

## Upstream and lexical fixtures

See `docs/tests/src/icl/honza-icl-comparison.md` for the pinned revision, all268 production/fragment
mappings, keyword inventory, original input hashes and all30 distinct numeric API
constructor inputs. The original `ijtag_Instruments.icl` is now a negative under
`fail/upstream`: eight values overflow their declared widths under IEEE6.3.8(j).
`pass/ours/honza_instruments_corrected.icl` changes only those widths. Upstream
license is retained in `upstream/LICENSE_Honza255`.

Standard lexical fixtures complete §§6.3.8–10 examples with declarations and Module
wrappers. Constructed byte, delimiter, overflow and hierarchical adjacency cases
cover boundaries. Dot-adjacent comments and multi-instance paths outside Alias are
invalid under §6.3.10.5; prior synthetic positives are preserved as negatives.

## Shared semantic/LSP fixtures

`ours/lsp/` contains constructed multi-module files for scopes, namespaces, instance
members, enum contexts, keyword identifiers, deep Alias paths and AccessLink
ScanInterface references. `tests/src/icl/test_icl_lsp.py` sends them over real framed
LSP transport, including incomplete edits, Unicode and disk lifecycle cases.
`ours/editor/` persists the diagnostic/formatting inputs used by the live coc test.

## Independent syntax and diagnostic checks

`ours/diagnostics/` contains constructed syntax, lexical and Enum-width failures,
a valid repair buffer, Unicode text, CRLF and an intentional NUL byte. These
fixtures test LSP positions and lifecycle behavior; they are not vendor examples.
`tests/src/icl/test_icl_diagnostics.py` also sends every classified conformance input
through the real LSP transport.

`tests/src/icl/test_icl_metamorphic.py` derives ignored inputs below
`tests/generated/ours/metamorphic/` from eligible positive conformance seeds.
`results.json` retains each seed's manifest entry and source attribution. The
transformations follow IEEE 1687-2014 §§6.3.2, 6.3.4(11–12), 6.3.6–8; they are
constructed tests, not additional verbatim standard examples. See
[the method and exclusions](../../docs/tests/src/icl/icl-syntax-properties.md).

## Keyword/context matrix

`ours/keyword_contexts/` contains 58 constructed ICL context templates and an
independent scalar-name inventory. IEEE 1687-2014 §6.3.3(b), printed60/PDF74,
permits keywords as identifiers; §§6.3.10.2–5 define name/reference forms. The
matrix uses those permissions, not the implementation's token list. Provenance,
invalid-name rules and the callback token-boundary exception are recorded in
[its README](ours/keyword_contexts/README.md). Generated combinations remain under
ignored `tests/generated/ours/keyword_contexts/`.

## PDL from EDA projects

[pdl_eda/](pdl_eda/README.md) preserves 137 complete byte-unique PDL streams from
453 source paths and 12 historical revisions below `~/remote_eda/lianghuaxiao`, with full hashes and source
mappings. Canonical categories are Synopsys SLM (47) and Tessent (90). 22
nonportable argument lists are explicit negative cases; the other 115 are positive
formatter/LSP cases. These fixtures retain their original notices and ownership.

## Independent PDL syntax checks

`standard/pdl/syntax_properties.json` contains independently constructed IEEE
1687-2014 clauses 7–8 command and lexical instances, including invalid variants.
They are completed test inputs, not verbatim excerpts or tool output.
`ours/pdl/tcl_syntax_oracle.json` contains bounded, harmless Tcl examples and
retained independent-review probes. Only these maintained Tcl examples are
executed in safe interpreters; imported/vendor PDL is never executed.
`tests/src/pdl/test_pdl_syntax_properties.py` materializes whitespace and nesting
variants under ignored `tests/generated/pdl_syntax/`. Seeds and the generator
are maintained source; generated inputs and reports do not enter Git. See
[methods and limitations](../../docs/tests/src/pdl/pdl-syntax-oracles.md).
