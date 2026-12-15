# Honza ICL comparison

Reference: https://github.com/Honza255/icl_parser at `333f8bc7a54964138ac14a34fde9e942c496436d`.
The grammar comparison below uses `src/icl_parser/icl.g4`; the separate PDL
grammar supplies no ICL tokens. The retargeting review is recorded separately
in [pattern generation references](../../../src/pattern/pattern-retargeting-references.md).

## Keywords and productions

75 multi-character ICL keyword/fixed-word spellings have explicit Flex rules. The six multi-character time-unit literals are handled by TIME/clock_period; the seventh unit `s` is also covered. No missing ICL keyword was found.

`AccessLink`, `AccessTogether`, `ActivePolarity`, `ActiveSignals`, `AddressPort`, `AddressValue`, `Alias`, `AllowBroadcastOnScanInterface`, `Attribute`, `BSDLEntity`, `CaptureEnPort`, `CaptureSource`, `Chain`, `ClockMux`, `ClockPort`, `DataInPort`, `DataMux`, `DataOutPort`, `DataRegister`, `DefaultLoadValue`, `DifferentialInvOf`, `Enable`, `Enum`, `FreqDivider`, `FreqMultiplier`, `InputPort`, `Instance`, `LocalParameter`, `LogicSignal`, `Module`, `NameSpace`, `Of`, `OneHotDataGroup`, `OneHotScanGroup`, `Parameter`, `Period`, `Port`, `ReadCallBack`, `ReadDataSource`, `ReadEnPort`, `RefEnum`, `ResetPort`, `ResetValue`, `STD_1149_1_2001`, `STD_1149_1_2013`, `ScanInPort`, `ScanInSource`, `ScanInterface`, `ScanMux`, `ScanOutPort`, `ScanRegister`, `SelectPort`, `SelectedBy`, `ShiftEnPort`, `Source`, `TCKPort`, `TMSPort`, `TRSTPort`, `ToCaptureEnPort`, `ToClockPort`, `ToIRSelectPort`, `ToResetPort`, `ToSelectPort`, `ToShiftEnPort`, `ToTCKPort`, `ToTMSPort`, `ToTRSTPort`, `ToUpdateEnPort`, `UpdateEnPort`, `UseNameSpace`, `WriteCallBack`, `WriteDataSource`, `WriteEnPort`, `WriteEnSource`, `iApplyEndState`

The table inventories all 268 named productions/fragments, including the two unused Generic fragments. Entries name shared implementation rules, not a second parser. Cardinality, context and recursive dependencies are covered in the per-block review and classified manifest.

| Honza production | Local matching path |
|---|---|
| `SCALAR_ID` | Flex ID; scalar_name |
| `pos_int` | Flex DECIMAL; integer_arg |
| `POS_INT` | Flex DECIMAL; integer_arg |
| `size` | Flex WIDTH; NumberLiteral |
| `UNKNOWN_DIGIT` | Flex BASED; NumberLiteral |
| `DEC_DIGIT` | Flex DECIMAL |
| `BIN_DIGIT` | Flex BASED |
| `HEX_DIGIT` | Flex BASED |
| `DEC_BASE` | Flex BASED |
| `BIN_BASE` | Flex BASED |
| `HEX_BASE` | Flex BASED |
| `UNSIZED_DEC_NUM` | Flex BASED; number; NumberLiteral |
| `UNSIZED_BIN_NUM` | Flex BASED; number; NumberLiteral |
| `UNSIZED_HEX_NUM` | Flex BASED; number; NumberLiteral |
| `sized_dec_num` | Flex BASED; number; NumberLiteral |
| `sized_bin_num` | Flex BASED; number; NumberLiteral |
| `sized_hex_num` | Flex BASED; number; NumberLiteral |
| `vector_id` | scalar_name strict_range |
| `index` | integer_expr |
| `rangex` | strict_range |
| `number` | number |
| `integer_expr` | integer_expr integer_arg and strict expression evaluation |
| `integer_expr_lvl1` | integer_expr integer_arg for addition and subtraction |
| `integer_expr_lvl2` | integer_expr integer_arg for multiplication, division and remainder |
| `integer_expr_paren` | integer_expr integer_arg with explicit grouping |
| `integer_expr_arg` | integer_arg for decimals, parameters and parenthesized expressions |
| `parameter_ref` | Flex PARAMREF; integer_arg |
| `unsized_number` | Flex BASED; number; NumberLiteral |
| `sized_number` | Flex BASED; number; NumberLiteral |
| `concat_number` | concat_number |
| `concat_number_list` | mux_codes |
| `hier_port` | signal_path signal_reference |
| `port_name` | scalar_name strict_range |
| `register_name` | scalar_name strict_range |
| `instance_name` | scalar_name |
| `namespace_name` | scalar_name |
| `module_name` | scalar_name |
| `reg_port_signal_id` | signal_reference |
| `signal` | signal |
| `unknown_signal` | data_signal |
| `reset_signal` | data_signal |
| `scan_signal` | data_signal |
| `data_signal` | data_signal |
| `clock_signal` | data_signal |
| `tck_signal` | data_signal |
| `tms_signal` | data_signal |
| `trst_signal` | data_signal |
| `shiftEn_signal` | data_signal |
| `captureEn_signal` | data_signal |
| `updateEn_signal` | data_signal |
| `concat_unknown_signal` | concat_data_signal |
| `concat_reset_signal` | concat_data_signal |
| `concat_scan_signal` | concat_data_signal |
| `concat_data_signal` | concat_data_signal |
| `concat_clock_signal` | concat_data_signal |
| `concat_tck_signal` | concat_data_signal |
| `concat_shiftEn_signal` | concat_data_signal |
| `concat_captureEn_signal` | concat_data_signal |
| `concat_updateEn_signal` | concat_data_signal |
| `concat_tms_signal` | concat_data_signal |
| `concat_trst_signal` | concat_data_signal |
| `icl_source` | file |
| `iclSource_items` | file |
| `nameSpace_def` | ns_stmt |
| `useNameSpace_def` | use_ns_stmt |
| `module_def` | module_def |
| `module_item` | module_item |
| `port_def` | checked_declaration |
| `scanInPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanInPort_name` | scalar_name strict_range |
| `scanOutPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanOutPort_name` | scalar_name strict_range |
| `scanOutPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanOutPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanOutPort_enable` | checked_declaration checked_declaration_item; CheckBlockItems |
| `shiftEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `shiftEnPort_name` | scalar_name strict_range |
| `captureEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `captureEnPort_name` | scalar_name strict_range |
| `updateEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `updateEnPort_name` | scalar_name strict_range |
| `dataInPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataInPort_name` | scalar_name strict_range |
| `dataInPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataInPort_refEnum` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataInPort_defaultLoadValue` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataOutPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataOutPort_name` | scalar_name strict_range |
| `dataOutPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataOutPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataOutPort_enable` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataOutPort_refEnum` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toShiftEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toShiftEnPort_name` | scalar_name strict_range |
| `toShiftEnPort_items` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toShiftEnPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toCaptureEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toCaptureEnPort_name` | scalar_name strict_range |
| `toCaptureEnPort_items` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toCaptureEnPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toUpdateEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toUpdateEnPort_name` | scalar_name strict_range |
| `toUpdateEnPort_items` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toUpdateEnPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `selectPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `selectPort_name` | scalar_name strict_range |
| `toSelectPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toSelectPort_name` | scalar_name strict_range |
| `toSelectPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toSelectPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `resetPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `resetPort_name` | scalar_name strict_range |
| `resetPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `resetPort_polarity` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toResetPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toResetPort_name` | scalar_name strict_range |
| `toResetPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toResetPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toResetPort_polarity` | checked_declaration checked_declaration_item; CheckBlockItems |
| `tmsPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `tmsPort_name` | scalar_name strict_range |
| `toTmsPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toTmsPort_name` | scalar_name strict_range |
| `toTmsPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toTmsPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toIRSelectPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toIRSelectPort_name` | scalar_name strict_range |
| `tckPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `tckPort_name` | scalar_name strict_range |
| `toTckPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toTckPort_name` | scalar_name strict_range |
| `clockPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `clockPort_name` | scalar_name strict_range |
| `clockPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `clockPort_diffPort` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toClockPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toClockPort_name` | scalar_name strict_range |
| `toClockPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toClockPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `freqMultiplier_def` | frequency_keyword clock_factor |
| `freqDivider_def` | frequency_keyword clock_factor |
| `differentialInvOf_def` | checked_declaration_item |
| `period_def` | clock_period |
| `trstPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `trstPort_name` | scalar_name strict_range |
| `toTrstPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toTrstPort_name` | scalar_name strict_range |
| `toTrstPort_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `toTrstPort_source` | checked_declaration checked_declaration_item; CheckBlockItems |
| `addressPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `addressPort_name` | scalar_name strict_range |
| `writeEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `writeEnPort_name` | scalar_name strict_range |
| `readEnPort_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `readEnPort_name` | scalar_name strict_range |
| `instance_def` | instance_declaration instance_property address_value |
| `instance_item` | instance_declaration instance_property address_value |
| `inputPort_connection` | instance_property |
| `allowBroadcast_def` | broadcast_names instance_property |
| `inputPort_name` | scalar_name strict_range |
| `inputPort_source` | concat_data_signal |
| `parameter_override` | parameter_override |
| `instance_addressValue` | instance_declaration instance_property address_value |
| `scanRegister_def` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_name` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_item` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_scanInSource` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_defaultLoadValue` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_captureSource` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_resetValue` | checked_declaration checked_declaration_item; CheckBlockItems |
| `scanRegister_refEnum` | checked_declaration checked_declaration_item; CheckBlockItems |
| `dataRegister_def` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_name` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_item` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_type` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_common` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_resetValue` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_defaultLoadValue` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_refEnum` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_selectable` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_writeEnSource` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_writeDataSource` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_addressable` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_addressValue` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_readCallBack` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_readCallBack_proc` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_readDataSource` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `dataRegister_writeCallBack` | data_register data_register_item callback_namespace callback_args; CheckBlockItems/CheckAddressContext |
| `iProc_namespace` | callback_namespace |
| `iProc_name` | callback_id |
| `iProc_args` | callback_arg |
| `sub_namespace` | callback_id |
| `ref_module_name` | callback_id |
| `logicSignal_def` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logicSignal_name` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_lvl1` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_lvl2` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_lvl3` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_lvl4` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_unary_expr` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_paren` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_arg` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `logic_expr_num_arg` | logic_body logic_expr/bit/compare/concat/unary/integer/atom |
| `scanMux_def` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `scanMux_name` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `scanMux_select` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `scanMux_selection` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `dataMux_def` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `dataMux_name` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `dataMux_select` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `dataMux_selection` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `clockMux_def` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `clockMux_name` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `clockMux_select` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `clockMux_selection` | strict_mux_keyword strict_mux_body mux_codes concat_data_signal |
| `oneHotScanGroup_def` | one_hot_scan_body group_port |
| `oneHotScanGroup_name` | one_hot_scan_body group_port |
| `oneHotScanGroup_item` | one_hot_scan_body group_port |
| `oneHotDataGroup_def` | one_hot_data_body one_hot_data_item group_port |
| `oneHotDataGroup_name` | one_hot_data_body one_hot_data_item group_port |
| `oneHotDataGroup_item` | one_hot_data_body one_hot_data_item group_port |
| `oneHotDataGroup_portSource` | one_hot_data_body one_hot_data_item group_port |
| `scanInterface_def` | interface_body interface_item interface_property |
| `scanInterface_name` | interface_body interface_item interface_property |
| `scanInterface_item` | interface_body interface_item interface_property |
| `scanInterfacePort_def` | interface_body interface_item interface_property |
| `scanInterfaceChain_def` | chain chain_body interface_property; CheckChainName |
| `scanInterfaceChain_name` | chain chain_body interface_property; CheckChainName |
| `scanInterfaceChain_item` | chain chain_body interface_property; CheckChainName |
| `defaultLoad_def` | interface_property |
| `accessLink_def` | access_link |
| `AccessLinkGeneric_def` | access_link generic_link_type |
| `AccessLinkGeneric_block` | Flex GENERIC_LINK; generic_open |
| `AccessLinkGeneric_text` | Flex GENERIC_LINK |
| `accessLink_genericID` | generic_link_type |
| `accessLink1149_def` | access_link link_body |
| `accessLink_name` | scalar_name |
| `bsdlEntity_name` | scalar_name |
| `bsdl_instr_ref` | link_instruction |
| `bsdl_instr_name` | scalar_name |
| `bsdl_instr_selected_item` | link_selected_item |
| `accessLink1149_ActiveSignal_name` | link_active_item |
| `accessLink1149_ScanInterface_name` | link_interface_ref |
| `alias_def` | alias_signals alias_body alias_item; CheckBlockItems |
| `alias_name` | alias_signals alias_body alias_item; CheckBlockItems |
| `alias_item` | alias_signals alias_body alias_item; CheckBlockItems |
| `alias_iApplyEndState` | alias_signals alias_body alias_item; CheckBlockItems |
| `alias_refEnum` | alias_signals alias_body alias_item; CheckBlockItems |
| `concat_hier_data_signal` | alias_signals |
| `hier_data_signal` | alias_signal |
| `enum_def` | enum_body enum_item; CheckEnum/CheckEnumMember |
| `enum_name` | enum_body enum_item; CheckEnum/CheckEnumMember |
| `enum_item` | enum_body enum_item; CheckEnum/CheckEnumMember |
| `enum_symbol` | enum_body enum_item; CheckEnum/CheckEnumMember |
| `enum_value` | enum_body enum_item; CheckEnum/CheckEnumMember |
| `parameter_def` | parameter_override |
| `localParameter_def` | module_item |
| `parameter_name` | scalar_name |
| `parameter_value` | attribute_values |
| `concat_string` | attribute_values |
| `attribute_def` | strict_attribute |
| `attribute_name` | scalar_name |
| `attribute_value` | attribute_values |
| `STRING` | Flex STRING rule |
| `SPACE` | Flex whitespace rules |
| `ML_COMMENT` | Flex block comment rule |
| `SL_COMMENT` | Flex line comment rule |

## Adjudication of non-identical grammar

- IEEE normative clauses govern over this ANTLR rendition: keywords are valid scalar names; comments and strings follow §§6.3.4–9, including arbitrary escaped characters under the string prose.
- Formatting preserves operator spellings and parentheses. Strict validation checks known integer operands with right grouping within each precedence level. It checks LogicSignal types and widths where the document supplies them.
- The [pinned ANTLR grammar](https://github.com/Honza255/icl_parser/blob/333f8bc7a54964138ac14a34fde9e942c496436d/src/icl_parser/icl.g4#L330-L343) omits `?:`. The [58-case comparison](../ieee1687-review.md#conditional-expressions) found all 51 conditional inputs rejected and all seven controls accepted. The project supports the Tessent spelling in compatibility mode.
- Generic AccessLink requires its balanced raw body in IEEE; Honza leaves its block fragment unused and its generic lexer rule overlaps the standard form. The local scanner preserves raw payload and parses the standard form separately.
- Module redefinition is legal (§6.4.5(a)); empty Module bodies appear in normative examples (§6.4.4). Empty documents are formatter/editor compatibility.
- Instance broadcast lists follow normative examples despite single-name BNF. Tessent address concatenation, mux Attributes, parameter clock factors and ToTCKPort Source are separately documented extensions.
- PortGroup, omitted ScanMux SelectedBy and ScanOutPort LaunchEdge are legacy LiU P1687 forms. Empty Alias bodies are user-corpus compatibility. Neither is claimed as new IEEE syntax.
- Reference acceptance alone does not check unique names, required context, exclusive properties, significant-bit truncation, parameter cycles/types or forbidden unknown end states. The per-case manifest cites why each reference-only negative remains rejected.

## Test-source inventory

All eight upstream `.icl` files have exact SHA256 matches locally, including the original Instruments file now retained as a negative. Its eight fixed-width overflows are corrected only in a derived `pass/ours/honza_instruments_corrected.icl`.

| Original input | Byte-identical local file | SHA256 |
|---|---|---|
| `tests/test_icls/Instruments.icl` | `tests/cases/fail/upstream/ijtag_Instruments.icl` | `738601f245f5572374896dcf5ba1110d0285219d497f45ab196a5d2d1b218bf6` |
| `tests/test_icls/benchmarks_conv/ICL/test_icl_syntax_5.icl` | `tests/cases/pass/upstream/ijtag_test_icl_syntax_5.icl` | `a0543c1dfcc98a237768920b2ec8bdc03ab8f3d4f8a0fc32b0ab5048cc1debec` |
| `tests/test_icls/benchmarks_conv/ICL/test_icl_syntax_6.icl` | `tests/cases/pass/upstream/ijtag_test_icl_syntax_6.icl` | `886c0c2e7160290bfdbde50aac9557bab3122466cdbca7220bd809b961272c2b` |
| `tests/test_icls/benchmarks_conv/ICL/test_icl_syntax_7.icl` | `tests/cases/pass/upstream/ijtag_test_icl_syntax_7.icl` | `03f906804d53ec6deb116f951aa4a3983f421d4f8975b17a13385e75898d26f4` |
| `tests/test_icls/scan_mux_001.icl` | `tests/cases/pass/upstream/ijtag_scan_mux_001.icl` | `b6a6c4dd6a2e6158deefee80d70a8477b4c43fae1c6e728bdbdac42e60fb47c6` |
| `tests/test_icls/scan_mux_002.icl` | `tests/cases/pass/upstream/ijtag_scan_mux_002.icl` | `4118abcb327ca079edc7208a475b7f93acc8b67734711a4b95878e964f59bb0f` |
| `tests/test_icls/test_icl_instance.icl` | `tests/cases/pass/upstream/ijtag_test_icl_instance.icl` | `44a29294b213fb12ea77049ee35536bbc5cbf3e0d370f90a23fe395af68d6435` |
| `tests/test_icls/test_icl_scan_register.icl` | `tests/cases/pass/upstream/ijtag_test_icl_scan_register.icl` | `434c7d3ce74ed834bdcf8b308da31c2b6da6ff9340e3adc032488e1469197048` |

All nine `tests/test_*.py` modules were inspected through their AST. None contains an embedded Module/ScanRegister source string; they load the ICL files/configured benchmark library. Their simulation, retargeting and numeric-object evaluation assertions are outside the formatter/LSP responsibility. `test_icl_number.py` has 33 literal constructor calls,30 distinct argument tuples: all30 are now separately represented under `tests/cases/upstream/lexical`, with source line and API-to-ICL normalization recorded. The original partial15-literal fixture remains as a representative aggregate. The upstream MIT notice is preserved at `tests/cases/upstream/LICENSE_Honza255`.

## Differential procedure

Run the [pinned ANTLR comparison](icl-verification.md#honza-antlr-comparison)
with the production version above. The adapter loads the generated parser with
an import alias for `typing.io.TextIO` where needed. Grammar tables stay intact.

After the [repeated property correction](../ieee1687-review.md#repeated-icl-properties),
the 2,566 files give 2,094 agreements, 308 formatter-only acceptances
and 164 reference-only acceptances. All 164 match the updated rejection
manifest. Both parsers now accept `to_tms_port/duplicate_Source.icl`.
The reference rejects `duplicate_default.icl` and `chain_repeat_default.icl`
at the interface name `s`, before reaching either default. Its grammar
permits repeated defaults. The earlier measurements below predate this change.

For the IEEE parser audit, the default formatter and pinned reference agreed on
2,096 of 2,565 files. Only the formatter accepted 304 and only the reference
accepted 165. The comparison exited 1 as specified below. These counts compare
acceptance including local checks and compatibility syntax. For strict mode
use the separate [rule cases](../../../../tests/cases/ieee1687/validation.json).

The [L10–L11 cases](../ieee1687-review.md#paired-widths-and-bit-positions)
add 112 inputs. The pinned Honza grammar at `333f8bc` parses 106.
It stops at the comma for both `L10-capture` and `L10-update` and
their controls, and at identifier `s` for `L11-selection-bit` and
its control. These are grammar restrictions in the reference.
Default mode accepts all six. Strict mode rejects the three semantic
errors and accepts the controls. This comparison covers parsing only.

The [L01–L09 shared width cases](../ieee1687-review.md#shared-widths-across-statements)
at `a5f2480` add 245 sources. Honza parses 241 of them. The four
exceptions are the two capture and two update source lists in L03.
As in E01 below, the reference grammar stops at a comma. Each pair
contains one valid width and one contradiction. Only the latter fails
in strict mode. The 2,566-file comparison still reports 2,095 agreements,
306 formatter-only acceptances and 165 reference-only acceptances.

The [E01–E11 repeated port cases](../ieee1687-review.md#repeated-external-ports)
at `6d1634d` preserve both profiles on all 2,566 corpus files compared
with `3f4e03a`. The comparison still exits 1 with 2,095 agreements, 306
formatter-only acceptances and 165 reference-only acceptances. All 165
match the rejection manifest.

Honza accepted 698 of 788 new inputs. Renaming the identifier `s` to
`select_bus` in temporary copies raised that to 780. The other eight
stop at a comma in a `ToCaptureEnPort` or `ToUpdateEnPort` source.
IEEE 1687-2014 §§6.4.6.9–10 (printed pages 90–92) allow concatenation
for both. The width check distinguishes the four errors from the four
valid examples. The reference grammar alone cannot make that distinction.

The [F01–F08 one-hot group cases](../ieee1687-review.md#one-hot-group-forwarding)
at `753c958` preserve the 2,566 corpus results in each profile compared
with `90c2539`. The same 2,095 agreements, 306 formatter-only acceptances
and 165 reference-only acceptances remain. All 165 match the rejection
manifest. The reference grammar accepts 259 of 267 cases. Renaming the
identifier `s` to `select_bus` in temporary copies makes the remaining
eight parse. The default formatter accepts all 267 original inputs and
strict mode rejects 142. The grammar alone cannot resolve output enables
or the direction of a whole split port.

The [A01–A08 alias checks](../ieee1687-review.md#alias-sources) at
`3eb4e54` preserve all 2,566 existing ICL results in both profiles compared
with `0a78a61`. The differential command still exits 1 with 2,095 agreements,
306 formatter-only acceptances and 165 reference-only acceptances. The last
set exactly matches the rejection manifest.

The reference grammar accepted 171 of the 193 new examples. It tokenized
`s` in 20 inputs and the module name `Source` in two inputs as reserved
tokens. Substituting `ival` and `UnitSrc` for those identifiers in temporary
copies made all 193 parse. The original examples use legal identifiers
in context. The default parser accepts all 193. Strict mode accepts 81
and rejects 112 during validation. The grammar comparison alone cannot
check which register bit an alias selects.

The [V01–V03 review](../ieee1687-review.md#integers-after-sizing-and-arithmetic)
at `1b92cb6` compared 2,566 ICL files. Both parsers agreed on 2,095.
Only the formatter accepted 306 and only the reference accepted 165.
The command exited 1. All 165 paths match the existing rejection
manifest. In both profiles the formatter produced the same exit status,
output and diagnostics as `b2ed2c0` for each of the 2,566 files.

Of the 89 new ICL inputs, Honza accepts the syntax of 88. The default
profile accepts 87. It rejects `V01-loss` and `V01-loss-hex` because sizing
discards a set bit (§6.3.8(j)). Strict validation accepts 53 and
diagnoses the 36 invalid or out-of-range inputs.

In `V01-nibble`, the number
`2'h/* hi */X_3` has a comment between the base and digits. The reference
accepts a space or no separator there and rejects both line and block
comments. IEEE 1687-2014 §6.3.8(p) permits whitespace at that position
and §6.3.4 item 11 includes comments in whitespace. Both local profiles
accept the spelling. Strict validation also checks that sizing leaves
the two known bits of 3.

The adapter fills the token stream, counts lexer and parser errors and requires
EOF. Missing reference dependencies return 77. Reference-only acceptances
return 1. Consult
the maintained [case adjudications](../../../../tests/cases/upstream/differential-adjudication.json)
for reference-only negatives and compare new differences against the standard.
Examples include hierarchy whitespace and depth, unknown operands and end
states, literal width overflow, parameter alias/cycle checks and an addressable
DataRegister with a selectable body. Local-only acceptance also includes
nonreserved keyword identifiers, IEEE examples and documented extensions.
