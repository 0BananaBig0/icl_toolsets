# IEEE 1687-2014 rule-by-rule parser assessment

Updated 2026-12-14 through the [shared ICL width checks](ieee1687-review.md#shared-widths-across-statements).
See the [verdict, status definitions and tests](ieee1687-review.md),
the [remaining checks and reasons](ieee1687-remaining.md)
and the [requirements](../../requirements.md#ieee-1687-2014-parser-requirements).
Read each result as the scope established for **strict mode** at this revision.
Local and Partial describe evidence for the stated behavior. Neither establishes
general compliance. The remaining labels identify the evidence still needed, guidance, or an open interpretation.

[ICL](#icl-tokens-and-values) · [Ports](#ports) · [Instances](#instances) ·
[Registers](#registers) · [PDL](#pdl-general-rules-and-values) · [Level 1](#pdl-level-1)

Each row corresponds to one letter in the printed Rules, Permissions or
Recommendations blocks. A plain clause number denotes a rule. Permissions and
recommendations are marked explicitly. Add 14 to the printed page for the PDF
page. Subparts stay under their parent letter.

**Cases** lists the IDs linked by the [rule matrix](../../../tests/cases/ieee1687/rules.csv).
Look up their complete inputs and mode expectations in
[validation.json](../../../tests/cases/ieee1687/validation.json). A dash means
no linked case in that matrix. Cases may exercise only part of a provision.
D01–D15 are [regression inputs](ieee1687-review.md#reproducing-the-differences).
W01–W06 cover [wide values and indices](ieee1687-review.md#wide-values-and-indices).
V01–V03 cover [integer parameters and expressions](ieee1687-review.md#integers-after-sizing-and-arithmetic).
A01–A08 cover [alias sources](ieee1687-review.md#alias-sources).
B01–B10 cover [parameter overrides and procedure arguments](ieee1687-review.md#parameter-overrides-and-procedure-arguments).
G01–G12 cover [groups and clocks](ieee1687-review.md#groups-and-clocks).
F01–F08 cover [one-hot group forwarding](ieee1687-review.md#one-hot-group-forwarding).
H01–H07 and H09–H17 cover [direct sources and PDL syntax](ieee1687-review.md#direct-sources-and-pdl-syntax)
and complete the fixture links for every Local and Partial row.
This dated assessment takes precedence over historical audit notes for the
reviewed revision. Keep future regression expectations in the test fixtures.

## ICL tokens and values

[Scanner](../../../src/icl/icl_lexer.l), [grammar](../../../src/icl/icl_parser.yy), [numeric checks](../../../src/icl/icl_integer.cc) and [constant and signal resolution](../../../src/icl/icl_validation.cc).

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.3.2(a) | 59 | ICL lexical tokens | Local | Nonempty lexer matches | H16-tokens I-allports |
| 6.3.2(b) | 59 | ICL lexical tokens | Local | Statement terminators and block endings in the grammar | H16-tokens H16-missing-end |
| 6.3.3(a) | 60 | ICL keywords | Local | Case-sensitive keywords, including Instance Of | I142 I-of I-utf I48 |
| 6.3.3(b) permission | 60 | ICL keywords | Local | Keywords allowed in name positions, also covered by keywordcheck | I48 |
| 6.3.3(c) recommendation | 60 | ICL keywords | Advisory | Avoid confusing keyword reuse | — |
| 6.3.4(a) | 61 | ICL grammar syntax convention | Partial | Detailed grammar drives parsing. See the production differences in the review | D06 D09 D09-one H16-missing-end |
| 6.3.5(a) | 61 | Generic ICL tokens | Partial | Check positive parameter widths after forwarding and arithmetic | I15 I-width N01-zero-exp N01-adjusted N10-zero-prefix N10-zero-only N10-shift-fit N10-high-bit N10-unknown-bit N10-zero-one N12-width N12-width-ok V01-width V01-string V02-width V03-width V03-width-large V03-width-zero V03-as-width |
| 6.3.6(a) | 61 | ICL white space | Local | Whitespace between tokens, subject to adjacency rules | I103 |
| 6.3.6(b) | 61 | ICL white space | Local | Spaces and tabs within strings retained | I55 |
| 6.3.7(a) | 62 | ICL comments | Local | Require LF or CRLF after a line comment. Default formatting still accepts EOF | D01 D01-control |
| 6.3.7(b) | 62 | ICL comments | Local | Delimited multiline comments | H16-tokens I49 |
| 6.3.7(c) | 62 | ICL comments | Local | Reject nested block openers | I49 |
| 6.3.7(d) | 62 | ICL comments | Local | Line markers inside block comments have no effect | H16-tokens |
| 6.3.8(a) | 64 | ICL numbers | Local | Size and base adjacency for checked literals | I52 R02-spaced |
| 6.3.8(b) | 64 | ICL numbers | Partial | Require a positive width through 2^63−1 after evaluating local parameter expressions | I53 I15 R02-zero R02-wide N01-zero N01-one V01-zero V02-zero-width V03-width-large V03-width-zero |
| 6.3.8(c) | 64 | ICL numbers | Local | No whitespace between apostrophe and radix | I100 |
| 6.3.8(d) | 64 | ICL numbers | Local | Radix-specific digit sets | I54 |
| 6.3.8(e) | 64 | ICL numbers | Local | Uppercase and lowercase hex digits and X | I50 |
| 6.3.8(f) | 64 | ICL numbers | Local | Uppercase and lowercase binary X | I52 |
| 6.3.8(g) | 64 | ICL numbers | Partial | Track single unknown bits and recover the known magnitude when sizing discards every X | W01-binary-x W01-scan-x W02-concat-x W02-concat V01-binary V01-binary-x V02-x |
| 6.3.8(h) | 64 | ICL numbers | Partial | Preserve partial unknown nibbles and recover the magnitude when no unknown bits survive sizing | W01-hex-x W02-aligned W02-adjacent W03-hex-cut W03-partial-hex-x V01-hex V01-hex-part V02-override-x |
| 6.3.8(i) | 64 | ICL numbers | Partial | Pad resolved constants on the left with zero or X according to the leading digit | W01-hex-pad W01-sparse W01-sparse-x W02-known V01-pad V02-padding V02-padded-high |
| 6.3.8(j) | 64 | ICL numbers | Partial | Check significant truncation in sized values under nested overrides, including unused enums and attributes | I17 I16 I-truncate I-big-truncate I-big-param I-big-fit I-big-x D02 D02-control W03-truncate-x W03-sized-by-param W03-sized-by-param-x B03-truncate B03-unused-fit R02-literal R02-trim R02-parameter R02-parameter-ok R02-chain-width R02-repeat R02-repeat-ok R02-nested R02-nested-ok N03-wide-size N03-wide-size-ok N01-deep N01-deep-ok N01-large N01-direct N01-direct-ok N06-sized N06-sized-ok N07-below N07-below-ok N07-power N07-power-ok N07-above N07-above-ok N07-decimal N07-decimal-ok N07-hex N07-hex-ok N12-fit N12-fit-ok V01-loss V01-loss-hex V01-too-small V01-binary V01-hex V01-alias V01-nibble V02-loss V03-width-loss V03-size-loss V03-size V03-full E01-unsized-short E01-unsized-fit |
| 6.3.8(k) | 64 | ICL numbers | Local | Skip separators in digit conversion | I52 V01-alias |
| 6.3.8(l) | 64 | ICL numbers | Partial | Size an unsized term from its known target, including enum peers and references | W01-enum W01-enum-ok W03-sized-by-alias W03-sized-by-alias-x B03-unsized B03-child B03-child-ok B03-multiple B03-multiple-fit N02-unsized N02-unsized-ok N05-mixed N05-mixed-ok N06-between N06-between-ok V01-target V01-unsized-x V03-size V03-full E01-unsized-parameter E01-unsized-fit L06-compare L06-compare-ok L06-code L06-code-ok L06-output L06-output-ok L07-slack L07-slack-ok L07-unsized L07-unsized-ok |
| 6.3.8(m) permission | 64 | ICL numbers | Local | Based numbers may omit size | I91 |
| 6.3.8(n) permission | 64 | ICL numbers | Local | Plain decimal numbers | I03 |
| 6.3.8(o) permission | 64 | ICL numbers | Local | Parameter references as sizes | I17 |
| 6.3.8(p) permission | 64 | ICL numbers | Local | Gap after base before digits | I52 |
| 6.3.8(q) permission | 64 | ICL numbers | Local | Different explicit sizes subject to significant-bit checks | I50 I51 |
| 6.3.8(r) permission | 64 | ICL numbers | Local | Digit separators after the first digit of a digit sequence | I52 |
| 6.3.9(a) | 65 | ICL strings | Local | Escaped quote and backslash. Strict follows the production on p. 140 | I55 I150 I-escape |
| 6.3.10.1(a) | 65 | Types of ICL identifiers | Local | Case-sensitive symbol keys | H16-tokens R05-case |
| 6.3.10.1(b) | 65 | Types of ICL identifiers | Local | No language-specific identifier length cap in the scanner | H16-tokens |
| 6.3.10.2(a) | 65 | ICL scalar identifier | Local | Scalar width of one | I-slices I70 |
| 6.3.10.2(b) | 65 | ICL scalar identifier | Local | Letter first, then letters, digits or underscores | I101 |
| 6.3.10.3(a) | 66 | ICL parameter identifiers | Local | Dollar sign immediately before scalar identifier | I17 |
| 6.3.10.4.1(a) | 66 | ICL single-indexed vector identifier | Local | Single index has width one | I-slices H11-bit R05-bit R05-bit-low R05-parameter R05-large R05-max N05-bit N05-bit-ok |
| 6.3.10.4.1(b) | 66 | ICL single-indexed vector identifier | Local | Bracketed index production | I06 |
| 6.3.10.4.1(c) | 66 | ICL single-indexed vector identifier | Partial | Use checked signed 128-bit arithmetic and require a nonnegative index through 2^63−1 | I109 I110 I-val R05-parameter-missing R05-unused-index R05-negative N01-bit N01-bit-ok N04-port N04-port-ok N04-mux N04-mux-ok N04-group N04-group-ok N04-nested N04-nested-ok N04-missing N04-div N04-logic N04-logic-ok V01-as-zero V02-exact V03-literal V03-sum V03-product V03-unsigned V03-deep |
| 6.3.10.4.2(a) | 67 | ICL range-indexed vector identifier | Local | Inclusive width for representable endpoints | D10-slice W01-sparse W01-sparse-x R05-slice R05-range-high N05-range N05-range-ok N05-sum N05-sum-ok N05-max N05-max-ok |
| 6.3.10.4.2(b) | 67 | ICL range-indexed vector identifier | Local | Two endpoints separated by a colon | I30 |
| 6.3.10.4.2(c) | 67 | ICL range-indexed vector identifier | Partial | Evaluate both endpoints with checked signed 128-bit arithmetic and require each to fit in 0 through 2^63−1 | I89 I133 I-huge I-overflow N01-range N01-range-ok N01-desc N01-inner N01-inner-ok N04-alias N04-alias-ok N04-input N04-input-ok N04-register N04-register-ok N04-string N04-indexed N04-whole V01-nibble V02-shift V03-quotient V03-mod V03-underscores V03-chain V03-precedence V03-right V03-parentheses V03-negative V03-mixed V03-min-rem V03-max V03-literal-over V03-add-over V03-mul-over V03-sub-over V03-div-over V03-rem-over V03-divide-zero V03-rem-zero V03-final V03-inverted-order V03-bound V03-forward V03-raw-decimal V03-raw-hex V03-raw-binary V03-unsized-over V03-near-miss V03-nested V03-bad-child |
| 6.3.10.4.2(d) | 67 | ICL range-indexed vector identifier | Local | Contiguous interval without per-bit expansion | D10-slice W01-sparse W01-sparse-x |
| 6.3.10.4.2(e) | 67 | ICL range-indexed vector identifier | Partial | Preserve endpoint order. Full bit routing needs a model | D10-slice D10-slice-wrong I-up I-down |
| 6.3.10.5(a) | 67 | ICL hierarchical port identifiers | Local | Reject internal whitespace in hierarchical references | I114 I45 I-signal I-gap I-index I-index-space |
| 6.3.10.5(b) | 67 | ICL hierarchical port identifiers | Local | Dotted references include an instance | D04-control D10-bound |
| 6.3.10.5(c) | 67 | ICL hierarchical port identifiers | Local | Dot after each instance component | I45 |
| 6.3.10.5(d) | 68 | ICL hierarchical port identifiers | Partial | Check known instance paths. Stop at unresolved modules | I46 I-signal I-unknown |
| 6.3.10.5(e) | 68 | ICL hierarchical port identifiers | Partial | Check terminal ports when the target module is available | I113 I-signal |
| 6.3.11(a) | 69 | Inversion and concatenation | Partial | Complement sized parameters and concatenations before recovering a known integer. Live signals need a value model | W01-inverse H04-capture-out-inverted V01-inverted V02-invert V02-decimal V02-prefix V02-zero V02-twice V02-join V02-join-invert V02-padding V02-padded-high V02-exact V02-shift V02-width V02-loss V02-override V02-override-x V02-mismatch V02-same V03-wide-inversion V03-inverted |
| 6.3.11(b) | 69 | Inversion and concatenation | Local | Check string and numeric categories before concatenation | I90 R02-mixed N12-string N12-string-ok |
| 6.3.11(c) | 69 | Inversion and concatenation | Partial | Check unsized count and infer the remaining width from a known target or a sized enum peer | I12 I147 I-sized I-enum-legacy I-block-2 B03-concat-ref B03-concat-peer B03-concat-over B06-concat B06-sized R02-unsized R02-defer N06-before N06-before-ok N12-concat N12-concat-ok E04-last-address-0 E04-innerleft-data-0 E04-outer-scan-0 E07-capture-0-pair E07-update-1-last E07-update-1-free E09-left-data-up E09-right-scan-down E09-both-data-up E09-both-fit-scan-up E10-0-data-up E10-2-scan-down E10-3-data-up E10-4-fit-scan-up |
| 6.3.12(a) | 70 | Generic ICL identifiers | Partial | Respect vector direction and descending singleton splits. Check widths and selection spans of shared external paths within each binding | D06 D06-ascending D06-output R05-range R05-overlap R05-sparse F05-data-normal-whole-0 F05-data-normal-whole-1 F05-data-normal-ascending-0 F05-data-normal-ascending-1 F05-data-reverse-whole-0 F05-data-reverse-whole-1 F05-data-reverse-ascending-0 F05-data-reverse-ascending-1 F05-scan-normal-whole-0 F05-scan-normal-whole-1 F05-scan-normal-ascending-0 F05-scan-normal-ascending-1 F05-scan-reverse-whole-0 F05-scan-reverse-whole-1 F05-scan-reverse-ascending-0 F05-scan-reverse-ascending-1 F05-input-reverse-asc-0 F05-input-reverse-asc-1 F05-input-reverse-whole-0 F05-input-reverse-whole-1 F05-input-normal-asc-0 F05-input-normal-asc-1 F05-input-normal-whole-0 F05-input-normal-whole-1 F05-select-high F05-select-low F05-select-low-loaded F05-clock-aligned F05-broadcast-high F05-broadcast-low F05-broadcast-low-loaded F05-select-high-loaded F05-clock-aligned-loaded F05-broadcast-high-loaded E01-data-repeat E01-deep-same E01-deep-paths E01-instances E01-different E01-multi E01-multi-fit E01-joint E01-joint-fit E01-wide E01-wide-ok E02-scan-repeat E02-clock-multi E02-data-multi-fit E02-data-span E02-clock-span-fit E03-repeat-alias-0 E03-repeat-address-1 E03-span-data-0 E03-nested-selection-0 E03-suffix-scan-0 E03-free-alias-0 E03-move-address-0 E04-half-alias-0 E04-third-address-1 E04-split-data-0 E04-round-selection-0 E04-floor-scan-0 E04-skew-alias-0 E04-shift-address-0 E05-single-alias-0 E05-pair-selection-0 E05-coprime-address-1 E05-odd-scan-0 E05-multiple-data-0 E05-variable-alias-0 E05-duplicate-data-0 E06-only-alias-0 E06-onlylow-address-1 E06-inactive-data-0 E06-active-scan-0 E06-movable-selection-0 E06-ascending-0 E08-pair-alias-0 E08-reverse-data-1 E08-mixed-data-0 E08-apart-scan-0 E08-open-address-0 E11-nine-alias-0 E11-mirror-selection-0 E11-side-scan-0 E11-boundary-data-0 E11-large-alias-0 L01-repeat L01-even L01-span L01-span-ok L01-instance L01-case L02-indexed L02-high L02-separate L02-separate-ok L02-binding-2 L03-indices L03-indices-fit L03-literal L03-literal-fit L03-reduce L03-separated L05-distinct-indices L05-lower L05-same L05-chain-fit L05-chain L05-known L05-minimum L05-independent L05-larger L07-other-instance L07-other-depth L07-whole L07-index L07-sparse L07-span L07-cross L07-cross-ok L08-shifted L08-shifted-ok L08-odd L08-odd-ok L08-cycle L08-cycle-ok L08-prefix L08-prefix-fit L09-slices L09-slices-ok L09-extents L09-extents-ok L09-triangle L09-triangle-ok L09-offset L09-too-small L09-square L09-square-ok L09-mirror L09-mirror-ok L09-both L09-both-ok L09-chain-right L09-chain-right-ok L09-chain-offset L09-chain-offset-ok |
| 6.3.12(b) | 70 | Generic ICL identifiers | Partial | Check direct reset classes including a child ToTRSTPort and local reset muxes. Defer aliases and full topology | H03-reset-in H03-reset-out H03-reset-out-mux H03-trst-reset H14-Reset H14-Reset-mux |
| 6.3.12(c) | 70 | Generic ICL identifiers | Partial | Check direct scan sources and follow selected local alias bits to the underlying scan register | I145 I-register I29 A02-data A02-data-reg A02-data-out A02-mixed A02-mixed-ok A02-dual A02-input A02-input-ok A02-chain A02-chain-ok A02-reversed A02-reversed-ok A02-override A02-override-ok |
| 6.3.12(d) | 70 | Generic ICL identifiers | Partial | Check DataMux consumers per binding, split logic operands and local data source aliases. Reject local output bits as data sources | I-type D03 D03-control B02-mixed B02-mixed-slice B02-data-slice B02-all-data H12-swapped H12-lost H12-mixed H12-split H14-data A08-out-direct A08-out-alias A08-out-input A08-scan-direct A08-scan-alias A08-scan-input A08-logic-direct A08-logic-alias A08-logic-input A08-declaration A08-full A08-child-0 A08-capture-0 A08-mux-0 A08-selector-0 A08-enable-0 A08-binding-0 A08-child-1 A08-capture-1 A08-mux-1 A08-selector-1 A08-enable-1 A08-binding-1 A08-whole-register A08-child-output |
| 6.3.12(e) | 71 | Generic ICL identifiers | Partial | Recognize direct clock sources, including inversion, and differential restrictions | H14-clock |
| 6.3.12(f) | 71 | Generic ICL identifiers | Partial | Check direct TCK sources and reject inversion in a plain control position | H14-TCK |
| 6.3.12(g) | 72 | Generic ICL identifiers | Partial | Check direct capture-enable sources and reject inversion in a plain control position | H14-CaptureEn H14-CaptureEn-mux |
| 6.3.12(h) | 72 | Generic ICL identifiers | Partial | Check direct shift-enable sources and reject inversion in a plain control position | H14-ShiftEn |
| 6.3.12(i) | 72 | Generic ICL identifiers | Partial | Check direct update-enable sources and reject inversion in a plain control position | H14-UpdateEn H14-UpdateEn-mux |
| 6.3.12(j) | 72 | Generic ICL identifiers | Partial | Check direct TMS sources and reject inversion in a plain control position | H14-TMS H14-TMS-mux |
| 6.3.12(k) | 72 | Generic ICL identifiers | Partial | Check direct TRST sources and reject inversion in a plain control position | H14-TRST H14-TRST-mux |
| 6.3.12(l) | 72 | Generic ICL identifiers | Partial | Reserve the full span implied by external selections and a positive width for each unsized term | I12 I14 I-sized I-resize N05-mixed N05-mixed-ok N06-zero N06-zero-ok N06-before N06-before-ok N06-wide N06-wide-ok E01-unsized E01-unsized-span E01-unsized-fit E02-scan-unsized-selector E02-data-unsized-span E02-clock-unsized-span-fit E04-last-scan-0 E04-innerleft-address-0 E04-innerright-data-0 E07-capture-0-triple E07-update-1-pair E09-left-data-down E09-right-scan-up E09-edges-scan-up E10-5-data-down E10-6-scan-up E10-3-scan-up |
| 6.3.12(m) | 72 | Generic ICL identifiers | Local | Reject inversion of an unsized term | I13 I47 I91 I148 I149 I-block-0 I-block-1 I-block-3 N12-invert N12-invert-ok |

## Namespaces and modules

[ParsedDocument::Build](../../../src/icl/icl_semantics.cc) and the validator’s Module, Split and Hierarchy methods.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.3(a) | 74 | NameSpace | Local | Empty definition namespace selects the root | H16-namespace H16-file |
| 6.4.3(b) | 74 | NameSpace | Local | Track active definition namespace in document order | H16-namespace H16-file |
| 6.4.4(a) | 74 | UseNameSpace | Local | File use directive replaces the previous one | H16-file H16-module-default |
| 6.4.4(b) | 74 | UseNameSpace | Local | File default applies within the current document | H16-file H16-module-default |
| 6.4.4(c) | 74 | UseNameSpace | Local | Module use directive overrides the file default | H16-module-default H16-module-error |
| 6.4.4(d) | 74 | UseNameSpace | Local | Restore file default at module entry | H16-module-default H16-module-error |
| 6.4.4(e) | 74 | UseNameSpace | Local | Empty use directive selects the root | H16-namespace H16-module-default |
| 6.4.4(f) recommendation | 74 | UseNameSpace | Advisory | Namespace guidance for IP providers | — |
| 6.4.5(a) | 78 | Module | Partial | Last local definition per namespace. External load order unresolved | I-replace |
| 6.4.5(b) | 78 | Module | Partial | Require a port or top-level AccessLink in known hierarchy | I03 I-generic I-portless-child I-link-child |
| 6.4.5(c) | 79 | Module | Local | Unique signal names subject to vector sharing | I04 I-split |
| 6.4.5(d) | 79 | Module | Local | Instance and interface names share one uniqueness check | I141 I-parent |
| 6.4.5(e) | 79 | Module | Local | Classify input port functions | I-allports |
| 6.4.5(f) | 79 | Module | Local | Classify output port functions | I-allports |
| 6.4.5(g) | 80 | Module | Local | Check contiguous input slices and range direction. Resolve each function in an interface or connection | I06 I-split I-dir I-split-overridden I-split-type I-split-tck I-split-mixed G01-client-controls-loaded G03-mixed-reverse F05-input-reverse-asc-0 F05-input-reverse-asc-1 F05-input-reverse-whole-0 F05-input-reverse-whole-1 F05-input-normal-asc-0 F05-input-normal-asc-1 F05-input-normal-whole-0 F05-input-normal-whole-1 F05-select-low F05-select-high F05-select-high-loaded F05-select-low-loaded F05-clock-aligned F05-clock-aligned-loaded |
| 6.4.5(h) | 80 | Module | Local | Check contiguous output slices and range direction. Match selected functions to destination ranges | I121 I-split I-split-gap G01-host-ok G03-mixed-loaded N03-split N03-split-ok F05-data-normal-whole-0 F05-data-normal-whole-1 F05-data-normal-ascending-0 F05-data-normal-ascending-1 F05-data-reverse-whole-0 F05-data-reverse-whole-1 F05-data-reverse-ascending-0 F05-data-reverse-ascending-1 F05-scan-normal-whole-0 F05-scan-normal-whole-1 F05-scan-normal-ascending-0 F05-scan-normal-ascending-1 F05-scan-reverse-whole-0 F05-scan-reverse-whole-1 F05-scan-reverse-ascending-0 F05-scan-reverse-ascending-1 F05-broadcast-high F05-broadcast-low F05-broadcast-low-loaded F05-broadcast-high-loaded |
| 6.4.5(i) | 80 | Module | Binding | Need scan-path reachability and knowledge of PDL targets | — |
| 6.4.5(j) | 80 | Module | Binding | Handoff scan input requires shift enable | — |
| 6.4.5(k) | 80 | Module | Hardware | Handoff port inventory and simulation correspondence | — |
| 6.4.5(l) | 80 | Module | Binding | Target classification as handoff | — |

## Ports

[Property checks](../../../src/icl/icl_driver.cc) and [Module, Ports, Signals and Source](../../../src/icl/icl_validation.cc).

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.6.1(a) | 82 | ScanInPort | Local | Scan output requires scan input | I08 I29 |
| 6.4.6.2(a) | 83 | ScanOutPort | Local | Scan input requires scan output | I07 I29 |
| 6.4.6.2(b) | 83 | ScanOutPort | Partial | Require the rightmost register bit on direct and locally aliased scan outputs, preserving data alternatives | I30 I-up I-down A02-output A02-output-ok A02-slice A02-slice-ok A02-multi A02-joined A02-joined-ok A02-override-out A02-override-out-ok A02-data-out |
| 6.4.6.2(c) | 83 | ScanOutPort | Local | At most one Source and one Enable | H16-ScanOut D04-control |
| 6.4.6.2(d) | 83 | ScanOutPort | Partial | Compare resolved scan output and source widths | I80 I-up E01-scan-repeat E01-scan-fit E01-scan-span E01-scan-span-fit L03-scan-2 L03-scan-3 |
| 6.4.6.3(a) | 84 | ShiftEnPort | Hardware | Hold when shifting is paused | — |
| 6.4.6.3(b) | 84 | ShiftEnPort | Hardware | Arbitrary pause duration | — |
| 6.4.6.3(c) permission | 84 | ShiftEnPort | Local | Internal omission allowed | H16-internal |
| 6.4.6.4(a) | 84 | CaptureEnPort | Partial | Check two-arm CaptureEnPort suppression muxes for a constant zero alternative under known overrides | H04-capture-in H04-capture-in-low H04-capture-in-signal H04-capture-in-inverted |
| 6.4.6.4(b) | 84 | CaptureEnPort | Runtime | Sensitize capture path for observation | — |
| 6.4.6.4(c) permission | 84 | CaptureEnPort | Local | Internal omission allowed | H16-internal |
| 6.4.6.5(a) | 86 | UpdateEnPort | Partial | Check two-arm UpdateEnPort suppression muxes for a constant zero alternative under known overrides | H04-update-in H04-update-in-low H04-update-in-signal H04-update-in-inverted |
| 6.4.6.5(b) | 86 | UpdateEnPort | Runtime | Sensitize update path | — |
| 6.4.6.5(c) permission | 86 | UpdateEnPort | Local | Internal omission allowed | H16-internal |
| 6.4.6.6(a) | 87 | DataInPort | Local | Single enumeration reference | I120 |
| 6.4.6.6(b) | 87 | DataInPort | Local | Match each specialized DataInPort to its local enum, including unsized members | I70 I-enums N02-pin N02-pin-ok |
| 6.4.6.6(c) | 87 | DataInPort | Model | Build logical input bus in declaration order | — |
| 6.4.6.6(d) | 87 | DataInPort | Runtime | Fill unspecified bits using history and defaults | — |
| 6.4.6.7(a) | 88 | DataOutPort | Local | Source, Enable and RefEnum cardinality | I33 I56 |
| 6.4.6.7(b) | 88 | DataOutPort | Partial | Check output width against known terms, repeated external paths and explicit selections in each source list | I10 I107 I137 I-bound-source N02-source N02-source-ok N05-port N05-port-ok N05-width-unknown N06-port N06-port-ok N06-multi N06-multi-ok E01-data-repeat E01-data-fit E01-data-span E01-data-span-fit E01-different E01-instances E01-invert E01-invert-ok E01-fixed E01-fixed-ok E01-multi E01-multi-fit E01-joint E01-joint-fit E01-ascending E01-ascending-ok E01-mirror E01-mirror-ok E01-wide E01-wide-ok E01-limit E01-parameter E01-parameter-ok E01-unsized E01-unsized-span E01-unsized-short E01-unsized-fit E01-unsized-parameter E01-literal E01-literal-ok E01-override-3 E01-override-6 L03-data-2 L03-data-3 L03-literal L03-literal-fit L05-minimum-unsized L06-output L06-output-ok |
| 6.4.6.7(c) | 88 | DataOutPort | Partial | Check resolved one-bit Enable | I11 I-enums N02-enable N02-enable-ok N05-enable N05-enable-ok |
| 6.4.6.7(d) | 88 | DataOutPort | Local | Match each specialized DataOutPort to its local enum, including unsized members | I71 I-enums N02-pout N02-pout-ok |
| 6.4.6.7(e) | 89 | DataOutPort | Runtime | Enable output when read | — |
| 6.4.6.7(f) | 89 | DataOutPort | Model | Assemble addressed output bus in declaration order | — |
| 6.4.6.8(a) | 90 | ToShiftEnPort | Local | Source cardinality | H16-ToShiftEn I-allports |
| 6.4.6.8(b) | 90 | ToShiftEnPort | Partial | Known shift output source width | I62 I-controls I-inverted-control E01-shift-repeat E01-shift-fit E01-shift-span E01-shift-span-fit L03-shift-2 L03-shift-3 |
| 6.4.6.8(c) | 90 | ToShiftEnPort | Model | Tied low excludes interface | — |
| 6.4.6.8(d) | 90 | ToShiftEnPort | Partial | Check tied-high bits across direct literal and parameter terms including inversion and mixed concatenations | I61 I-controls I-inverted-high H02-mixed H02-mixed-ok H02-unsized H02-unsized-ok H02-bits H02-unknown H02-known-low H02-invert H02-invert-high H02-wide H02-override H13-one H13-zero H13-unknown H13-first |
| 6.4.6.9(a) | 91 | ToCaptureEnPort | Local | Source cardinality | H16-ToCaptureEn H04-capture-out-low |
| 6.4.6.9(b) | 91 | ToCaptureEnPort | Partial | Known capture output source width | I63 I-controls E01-capture-repeat E01-capture-fit E01-capture-span E01-capture-span-fit L03-capture-2 L03-capture-3 |
| 6.4.6.9(c) | 91 | ToCaptureEnPort | Partial | Check two-arm ToCaptureEnPort suppression muxes for a constant zero alternative under known overrides | H04-capture-out H04-capture-out-low H04-capture-out-signal H04-capture-out-inverted H04-overridden H04-overridden-zero H04-unknown H12-opposite H12-opposite-high H12-right H12-two E07-capture-0-pair E07-capture-0-zero E07-capture-0-high E07-capture-0-padding E07-capture-0-triple E07-capture-0-triple-low E07-capture-0-last E07-capture-0-last-zero E07-capture-0-suffix E07-capture-0-above E07-capture-0-multiple E07-capture-0-free E07-capture-0-floating E07-capture-0-parameter E07-capture-0-literal E07-capture-1-pair E07-capture-1-zero E07-capture-1-high E07-capture-1-padding E07-capture-1-triple E07-capture-1-triple-low E07-capture-1-last E07-capture-1-last-zero E07-capture-1-suffix E07-capture-1-above E07-capture-1-multiple E07-capture-1-free E07-capture-1-floating E07-capture-1-parameter E07-capture-1-literal |
| 6.4.6.9(d) | 91 | ToCaptureEnPort | Runtime | Sensitize capture path | — |
| 6.4.6.10(a) | 92 | ToUpdateEnPort | Local | Source cardinality | H16-ToUpdateEn H04-update-out-low |
| 6.4.6.10(b) | 92 | ToUpdateEnPort | Partial | Known update output source width | I64 I-controls E01-update-repeat E01-update-fit E01-update-span E01-update-span-fit L03-update-2 L03-update-3 |
| 6.4.6.10(c) | 92 | ToUpdateEnPort | Partial | Check two-arm ToUpdateEnPort suppression muxes for a constant zero alternative under known overrides | H04-update-out H04-update-out-low H04-update-out-signal H04-update-out-inverted E07-update-0-pair E07-update-0-zero E07-update-0-high E07-update-0-padding E07-update-0-triple E07-update-0-triple-low E07-update-0-last E07-update-0-last-zero E07-update-0-suffix E07-update-0-above E07-update-0-multiple E07-update-0-free E07-update-0-floating E07-update-0-parameter E07-update-0-literal E07-update-1-pair E07-update-1-zero E07-update-1-high E07-update-1-padding E07-update-1-triple E07-update-1-triple-low E07-update-1-last E07-update-1-last-zero E07-update-1-suffix E07-update-1-above E07-update-1-multiple E07-update-1-free E07-update-1-floating E07-update-1-parameter E07-update-1-literal |
| 6.4.6.10(d) | 92 | ToUpdateEnPort | Runtime | Sensitize update path | — |
| 6.4.6.11(a) | 93 | SelectPort | Partial | Identify the SelectPort bits named in each resolved interface. Network selection remains external | G01-client-controls-loaded G02-slice-loaded G02-split |
| 6.4.6.11(b) | 93 | SelectPort | Runtime | Active interface select requirements | — |
| 6.4.6.11(c) | 94 | SelectPort | Runtime | Inactive interface deselection requirements | — |
| 6.4.6.11(d) | 94 | SelectPort | Local | ToSelectPort source cardinality as printed here | I106 |
| 6.4.6.12(a) | 95 | ToSelectPort | Partial | Associate ToSelectPort ranges with the interfaces that list them. Defer external hierarchy | G01-host G01-host-ok G01-host-tap |
| 6.4.6.12(b) | 95 | ToSelectPort | Partial | Known select output source width | I65 I-controls E01-select-repeat E01-select-fit E01-select-span E01-select-span-fit L03-select-2 L03-select-3 |
| 6.4.6.12(c) | 95 | ToSelectPort | Partial | Require Source on ToSelectPort bits known to drive broadcast selects. Defer indirect fanout and ambiguous positions | G03-undriven G03-driven-loaded G03-normal-loaded G03-mixed-sourced-loaded G03-mixed-hit G03-split-hit G03-split-miss-loaded G03-reverse-hit G03-reverse-miss-loaded G03-tail G03-head-loaded G09-first G09-last G09-first-hit G09-last-miss-loaded G09-first-miss-loaded G09-last-hit G09-middle G09-partial-loaded G09-sourced-loaded F05-broadcast-high F05-broadcast-low F05-broadcast-low-loaded F05-broadcast-high-loaded |
| 6.4.6.13(a) | 96 | ResetPort | Model | Inherit reset polarity from driver | — |
| 6.4.6.13(b) | 96 | ResetPort | Model | Default active high | — |
| 6.4.6.13(c) | 96 | ResetPort | Hardware | Response to driving ToTRST | — |
| 6.4.6.13(d) | 96 | ResetPort | Partial | Require the two-input DataMux for data driving ResetPort, including local aliases | H03-reset-in H03-reset-in-direct H03-reset-in-mux H03-reset-in-data A04-reset-in A04-reset-in-join A04-reset-in-mux A04-reset-in-direct A04-reset-in-bad-arm |
| 6.4.6.13(e) | 96 | ResetPort | Runtime | Normal-operation reset mux selection | — |
| 6.4.6.13(f) | 96 | ResetPort | Runtime | Reset selection during TRST | — |
| 6.4.6.14(a) | 97 | ToResetPort | Local | Source and ActivePolarity cardinality | H16-ToReset H03-reset-out-direct |
| 6.4.6.14(b) | 97 | ToResetPort | Partial | Known reset output source width | I66 I-controls E01-reset-repeat E01-reset-fit E01-reset-span E01-reset-span-fit L03-reset-2 L03-reset-3 |
| 6.4.6.14(c) | 97 | ToResetPort | Model | Implicit reset source association | — |
| 6.4.6.14(d) | 97 | ToResetPort | Local | Explicit source with multiple reset inputs | I115 I-explicit |
| 6.4.6.14(e) | 97 | ToResetPort | Hardware | Propagate active reset | — |
| 6.4.6.14(f) | 97 | ToResetPort | Model | Default active high | — |
| 6.4.6.14(g) | 97 | ToResetPort | Partial | Require the two-input DataMux for data driving ToResetPort, including local aliases | H03-reset-out H03-reset-out-direct H03-reset-out-mux H03-reset-out-data H03-both H03-one H03-three H03-external H12-swapped H12-lost H12-missing H12-crossed H12-mixed H12-split A04-reset-out A04-reset-out-join A04-reset-out-mux A04-reset-out-direct A04-reset-out-bad-arm |
| 6.4.6.14(h) | 98 | ToResetPort | Runtime | Normal reset path selection | — |
| 6.4.6.14(i) | 98 | ToResetPort | Runtime | Reset selection during TRST | — |
| 6.4.6.15(a) | 99 | TMSPort | Local | Exactly one TMS input with ToIRSelectPort | I26 I-allports |
| 6.4.6.15(b) | 99 | TMSPort | Hardware | Declare actual TMS even for internal modules | — |
| 6.4.6.15(c) | 99 | TMSPort | Partial | Require the two-input DataMux for data driving TMSPort, including local aliases | H03-tms-in H03-tms-in-direct H03-tms-in-mux H03-tms-in-data A04-tms-in A04-tms-in-join A04-tms-in-mux A04-tms-in-direct A04-tms-in-bad-arm |
| 6.4.6.15(d) | 99 | TMSPort | Runtime | TMS path during normal TAP operation | — |
| 6.4.6.16(a) | 100 | ToTMSPort | Local | ToTMSPort requires TMSPort | I28 I94 R01-tms-control R01-tms-repeat R01-tms-conflict |
| 6.4.6.16(b) | 100 | ToTMSPort | Local | Explicit source with multiple TMS inputs | I93 I-explicit |
| 6.4.6.16(c) | 100 | ToTMSPort | Model | Implicit single TMS association | — |
| 6.4.6.16(d) | 100 | ToTMSPort | Partial | Require the two-input DataMux for data driving ToTMSPort, including local aliases | H03-tms-out H03-tms-out-direct H03-tms-out-mux H03-tms-out-data A04-tms-out A04-tms-out-join A04-tms-out-mux A04-tms-out-direct A04-tms-out-bad-arm |
| 6.4.6.16(e) | 100 | ToTMSPort | Runtime | Sensitize TMS path | — |
| 6.4.6.16(f) | 100 | ToTMSPort | Hardware | Declare actual ToTMS port | — |
| 6.4.6.17(a) | 101 | TCKPort | Model | Equivalent input TCKs | — |
| 6.4.6.18(a) | 102 | ToTCKPort | Local | ToTCKPort requires TCKPort | I27 I-allports |
| 6.4.6.18(b) | 102 | ToTCKPort | Model | Output TCK equivalence | — |
| 6.4.6.19(a) | 102 | ClockPort | Hardware | Declare actual clock port | — |
| 6.4.6.19(b) | 103 | ClockPort | Partial | Differential mate lookup. Actual polarity and pairing need design context | H16-clock |
| 6.4.6.20(a) | 104 | ToClockPort | Local | Clock property cardinality | I135 |
| 6.4.6.20(b) | 104 | ToClockPort | Partial | Known clock source width | I67 I-diff E01-clock-repeat E01-clock-fit E01-clock-span E01-clock-span-fit L03-clock-2 L03-clock-3 |
| 6.4.6.20(c) | 104 | ToClockPort | Partial | Known differential mate width | I68 I-diff |
| 6.4.6.20(d) | 104 | ToClockPort | Local | Period excludes source, differential and ratio properties | I57 |
| 6.4.6.20(e) | 104 | ToClockPort | Local | Differential link excludes period, source and ratios | H16-differential I-diff |
| 6.4.6.20(f) | 104 | ToClockPort | Model | Implicit nanoseconds | — |
| 6.4.6.20(g) | 104 | ToClockPort | Local | Ratios require a source | I58 |
| 6.4.6.20(h) | 104 | ToClockPort | Model | Multiply source frequency | — |
| 6.4.6.20(i) | 104 | ToClockPort | Model | Divide source frequency | — |
| 6.4.6.20(j) | 104 | ToClockPort | Model | Period denotes internal oscillator | — |
| 6.4.6.21(a) | 105 | TRSTPort | Model | Active low TRST | — |
| 6.4.6.21(b) | 105 | TRSTPort | Partial | Require the two-input DataMux for data driving TRSTPort, including local aliases | H03-trst-in H03-trst-in-direct H03-trst-in-mux H03-trst-in-data A04-trst-in A04-trst-in-join A04-trst-in-mux A04-trst-in-direct A04-trst-in-bad-arm |
| 6.4.6.21(c) | 105 | TRSTPort | Runtime | Normal TRST path | — |
| 6.4.6.21(d) | 105 | TRSTPort | Runtime | TRST assertion path | — |
| 6.4.6.22(a) | 106 | ToTRSTPort | Hardware | Power-up circuit when no TRST input | — |
| 6.4.6.22(b) | 106 | ToTRSTPort | Local | Source cardinality | H16-ToTRST H03-trst-out-direct |
| 6.4.6.22(c) | 106 | ToTRSTPort | Partial | Known TRST output source width | I69 I-controls E01-trst-repeat E01-trst-fit E01-trst-span E01-trst-span-fit L03-trst-2 L03-trst-3 |
| 6.4.6.22(d) | 106 | ToTRSTPort | Model | Implicit TRST or global reset | — |
| 6.4.6.22(e) | 106 | ToTRSTPort | Local | Explicit source with multiple TRST inputs | I116 I-explicit |
| 6.4.6.22(f) | 106 | ToTRSTPort | Hardware | Propagate TRST assertion | — |
| 6.4.6.22(g) | 106 | ToTRSTPort | Model | Active low TRST output | — |
| 6.4.6.22(h) | 106 | ToTRSTPort | Partial | Require the two-input DataMux for data driving ToTRSTPort, including local aliases | H03-trst-out H03-trst-out-direct H03-trst-out-mux H03-trst-out-data A04-trst-out A04-trst-out-join A04-trst-out-mux A04-trst-out-direct A04-trst-out-bad-arm |
| 6.4.6.22(i) | 106 | ToTRSTPort | Runtime | Normal TRST path | — |
| 6.4.6.22(j) | 106 | ToTRSTPort | Runtime | TRST assertion path | — |
| 6.4.6.23(a) | 107 | ToIRSelectPort | Local | Exactly one TMS input | I26 I-allports |
| 6.4.6.23(b) | 107 | ToIRSelectPort | Local | At most one TRST input | I117 I-allports |
| 6.4.6.23(c) | 107 | ToIRSelectPort | Binding | IR and non-IR chain separation | — |
| 6.4.6.23(d) | 107 | ToIRSelectPort | Partial | Check the mux type and number of selections. See D09 | D09 D09-one D09-data |
| 6.4.6.24(a) | 108 | AddressPort | Model | Logical address concatenation order | — |
| 6.4.6.24(b) | 108 | AddressPort | Partial | Check explicit address connections from matching parent ports or ScanRegister bits including selected local aliases | H01-bits H01-address H01-data H01-literal H01-inverted H01-split-literal H01-split-ok H01-external H11-bit H11-invert H11-data H11-chain H11-chain-bad H11-split H17-address-high H17-address-low H17-known-suffix H17-unresolved H17-middle H17-data-low H17-data-high H17-after-data H17-before-address N06-tight-split N06-tight-split-ok N08-address-middle N08-address-middle-ok N08-address-prefix N08-address-prefix-ok N08-address-suffix N08-address-suffix-ok N08-address-reverse N08-address-reverse-ok N08-address-free N08-address-forced N08-address-param N08-address-param-ok E03-repeat-address-0 E03-repeat-address-1 E03-thrice-address-0 E03-thrice-address-1 E03-span-address-0 E03-span-address-1 E03-nested-address-0 E03-nested-address-1 E03-suffix-address-0 E03-suffix-address-1 E03-free-address-0 E03-free-address-1 E03-move-address-0 E03-move-address-1 E04-half-address-0 E04-half-address-1 E04-third-address-0 E04-third-address-1 E04-twice-address-0 E04-twice-address-1 E04-round-address-0 E04-round-address-1 E04-floor-address-0 E04-floor-address-1 E04-split-address-0 E04-split-address-1 E04-skew-address-0 E04-skew-address-1 E04-shift-address-0 E04-shift-address-1 E04-other-address-0 E04-other-address-1 E04-last-address-0 E04-last-address-1 E04-innerleft-address-0 E04-innerleft-address-1 E04-innerright-address-0 E04-outer-address-0 E04-outer-address-1 E05-single-address-0 E05-single-address-1 E05-pair-address-0 E05-pair-address-1 E05-coprime-address-0 E05-coprime-address-1 E05-multiple-address-0 E05-multiple-address-1 E05-over-address-0 E05-over-address-1 E05-odd-address-0 E05-odd-address-1 E05-variable-address-0 E05-variable-address-1 E05-duplicate-address-0 E05-duplicate-address-1 E06-only-address-0 E06-only-address-1 E06-onlylow-address-0 E06-onlylow-address-1 E06-inactive-address-0 E06-inactive-address-1 E06-active-address-0 E06-active-address-1 E06-movable-address-0 E06-movable-address-1 E08-pair-address-0 E08-pair-address-1 E08-reverse-address-0 E08-reverse-address-1 E08-either-address-0 E08-either-address-1 E08-open-address-0 E08-open-address-1 E08-mixed-address-0 E08-mixed-address-1 E08-apart-address-0 E08-apart-address-1 E11-nine-address-0 E11-nine-address-1 E11-mirror-address-0 E11-mirror-address-1 E11-side-address-0 E11-side-address-1 E11-eleven-address-0 E11-eleven-address-1 E11-boundary-address-0 E11-boundary-address-1 E11-large-address-0 E11-large-address-1 |
| 6.4.6.25(a) | 109 | WriteEnPort | Local | At most one WriteEnPort | I24 I-allports |
| 6.4.6.25(b) | 109 | WriteEnPort | Binding | Writable addressed objects require write enable | — |
| 6.4.6.25(c) | 109 | WriteEnPort | Partial | Check direct write enables from parent WriteEnPort or ScanRegister bits including selected local aliases | H01-write H01-logic H11-write H17-write-high N08-write-middle N08-write-middle-ok N08-write-prefix N08-write-prefix-ok N08-write-suffix N08-write-suffix-ok N08-write-reverse N08-write-reverse-ok N08-write-free N08-write-forced N08-write-param N08-write-param-ok |
| 6.4.6.26(a) | 109 | ReadEnPort | Local | At most one ReadEnPort | I25 I-allports |
| 6.4.6.26(b) | 109 | ReadEnPort | Binding | Readable addressed objects require read enable | — |
| 6.4.6.26(c) | 110 | ReadEnPort | Model | Implicit zero end state | — |
| 6.4.6.26(d) | 110 | ReadEnPort | Partial | Check direct read enables from parent ReadEnPort or ScanRegister bits including selected local aliases | H01-read H01-read-register H01-mismatch H01-read-zero H11-read H17-read-low N08-read-middle N08-read-middle-ok N08-read-prefix N08-read-prefix-ok N08-read-suffix N08-read-suffix-ok N08-read-reverse N08-read-reverse-ok N08-read-free N08-read-forced N08-read-param N08-read-param-ok |

## Instances

[Hierarchy, Bind and Connect](../../../src/icl/icl_validation.cc) use definitions in this document.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.7(a) | 111 | Instance | Partial | Resolve known module names and namespaces within this file | H16-namespace H16-module-default H16-module-error |
| 6.4.7(b) | 111 | Instance | Local | Instance inside OneHotDataGroup requires AddressValue | I144 I-address |
| 6.4.7(c) | 111 | Instance | Local | Reject AddressValue outside the group | I22 |
| 6.4.7(d) | 111 | Instance | Partial | Check known scan and data inputs including addressed data and scan ranges supplied by a standard AccessLink | I111 I-slices I-split-required I-split-required-gap R04-unselected R04-other R04-data R04-data-ok R04-partial R04-complement R04-override R04-split R04-split-ok R04-generic |
| 6.4.7(e) | 111 | Instance | Partial | Resolve named broadcast interfaces and require every associated SelectPort bit on known children. Defer missing modules | G02-missing G02-connected-loaded G02-unknown G02-external G02-not-listed-loaded G02-partial G02-parts-loaded G02-override G02-override-ok-loaded G02-split G02-split-ok-loaded G02-chain G02-chain-ok-loaded G02-two R04-broadcast R04-broadcast-ok |
| 6.4.7(f) | 111 | Instance | Partial | Known child scan input type and width | D04-control H16-internal E01-child-scanin E01-child-scanin-ok L03-child-scanin-2 L03-child-scanin-3 |
| 6.4.7(g) | 111 | Instance | Partial | Check source widths and known types. Combine an unresolved child input connection or its selected span with references to that same instance port | I-child G03-mixed-sourced-loaded G03-mixed-loaded G09-type G09-split G09-split-ok-loaded H01-split-literal H01-split-ok H01-split H17-no-room R05-source-invert R05-two-links R05-range-over R05-range-under N02-chain N02-chain-ok N05-instance N05-instance-ok N06-input N06-input-ok E01-input-repeat E01-input-fit E01-input-span E01-input-span-fit E01-child-datain E01-child-datain-ok E03-repeat-address-0 E03-repeat-address-1 E03-span-address-0 E03-span-address-1 E04-half-address-0 E04-half-address-1 E04-round-address-0 E04-round-address-1 E05-coprime-address-0 E05-coprime-address-1 E05-odd-address-0 E05-odd-address-1 E06-only-address-0 E06-only-address-1 E06-active-address-0 E06-active-address-1 E08-pair-address-0 E08-pair-address-1 E08-mixed-address-0 E08-mixed-address-1 E11-nine-address-0 E11-nine-address-1 E11-boundary-address-0 E11-boundary-address-1 L03-child-datain-2 L03-child-datain-3 L07-whole L07-whole-ok L07-index L07-index-ok L07-sparse L07-sparse-ok L07-unsized L07-unsized-ok L07-slack L07-slack-ok L07-cross L07-cross-ok L07-span L07-span-ok L07-offset L07-offset-ok L07-chain L07-chain-ok L07-local |
| 6.4.7(h) | 111 | Instance | Partial | Known child clock connection type and width | H16-clock H16-clock-width E01-child-clock E01-child-clock-ok L03-child-clock-2 L03-child-clock-3 |
| 6.4.7(i) | 112 | Instance | Partial | Check known child TCK types and widths, including split connections | G03-mixed-loaded G03-mixed-reverse F05-clock-aligned F05-clock-aligned-loaded E01-child-tck E01-child-tck-ok L03-child-tck-2 L03-child-tck-3 |
| 6.4.7(j) | 112 | Instance | Partial | Known child shift connection type and width | H16-shift E01-child-shiften E01-child-shiften-ok L03-child-shiften-2 L03-child-shiften-3 |
| 6.4.7(k) | 112 | Instance | Partial | Known child capture connection type and width | H04-capture-in-low H04-capture-in E01-child-captureen E01-child-captureen-ok L03-child-captureen-2 L03-child-captureen-3 |
| 6.4.7(l) | 112 | Instance | Partial | Known child update connection type and width | H04-update-in-low H04-update-in E01-child-updateen E01-child-updateen-ok L03-child-updateen-2 L03-child-updateen-3 |
| 6.4.7(m) | 112 | Instance | Partial | Known child reset connection type and width | H03-reset-in-direct H03-reset-in E01-child-reset E01-child-reset-ok L03-child-reset-2 L03-child-reset-3 |
| 6.4.7(n) | 112 | Instance | Partial | Known child TMS connection type and width | H03-tms-in-direct H03-tms-in E01-child-tms E01-child-tms-ok L03-child-tms-2 L03-child-tms-3 |
| 6.4.7(o) | 112 | Instance | Partial | Known child TRST connection type and width | H03-trst-in-direct H03-trst-in E01-child-trst E01-child-trst-ok L03-child-trst-2 L03-child-trst-3 |
| 6.4.7(p) | 112 | Instance | Local | Disallow overlapping InputPort connections | I23 I-slices |
| 6.4.7(q) | 112 | Instance | Partial | Resolve overrides in the parent scope even with a missing child. Match names and types on known children | I112 I-parent I-nested-env I-nested-width N03-branch N03-branch-ok N03-rebinding N03-rebinding-ok N01-sibling N01-sibling-ok N01-constant N01-default N01-type N01-upstream N12-constant N12-external-constant N12-parent N12-external-parent N12-sibling N12-external-sibling N12-sibling-default N12-external-sibling-default N12-shadow-parent N12-external-shadow-parent N12-shadow-sibling N12-external-shadow-sibling N12-undefined N12-external-undefined N12-literal N12-external-literal N12-string-parent N12-external-string-parent N12-string-sibling N12-external-string-sibling V03-nested V03-bad-child |
| 6.4.7(r) | 112 | Instance | Runtime | Controls follow active and broadcast chains | — |
| 6.4.7(s) | 112 | Instance | Model | Implicit parent address bus | — |
| 6.4.7(t) | 112 | Instance | Model | Implicit parent write enable | — |
| 6.4.7(u) | 112 | Instance | Model | Implicit parent read enable | — |
| 6.4.7(v) | 112 | Instance | Model | Implicit parent input bus | — |
| 6.4.7(w) | 112 | Instance | Partial | Cycles in the local module graph | I20 I-parent I-cycle |
| 6.4.7(x) | 112 | Instance | Runtime | Broadcast extends across all chains | — |

## Registers

[Register grammar](../../../src/icl/icl_parser.yy), [property checks](../../../src/icl/icl_driver.cc) and [Ports, Primitives and Choice](../../../src/icl/icl_validation.cc).

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.8(a) | 114 | ScanRegister | Hardware | Shift along declaration from left to right | — |
| 6.4.8(b) | 114 | ScanRegister | Local | Require ScanInSource | I09 I143 I-register |
| 6.4.8(c) | 114 | ScanRegister | Partial | Check register taps through local aliases, direction changes and parameter overrides. See D06 for the bare register permission | I122 I-register N03-right N03-right-ok A02-input A02-input-ok A02-up A02-up-ok A02-bare A02-direct A02-chain A02-chain-ok A02-reversed A02-reversed-ok A02-override A02-override-ok A02-large A02-large-ok A02-data A02-data-reg A02-mixed A02-mixed-ok |
| 6.4.8(d) | 114 | ScanRegister | Local | Non-attribute property cardinality | I118 |
| 6.4.8(e) | 114 | ScanRegister | Partial | Check loads, resets and capture widths per nested binding. External capture sources may remain unresolved | I31 I-register D04 D04-control N02-reset N02-reset-ok N02-capture N02-capture-ok N02-default N02-default-ok E01-reg-repeat E01-reg-fit E01-reg-span E01-reg-span-fit L03-reg-2 L03-reg-3 |
| 6.4.8(f) | 114 | ScanRegister | Local | Match the enum width to the ScanRegister for each local binding | H16-enum H16-enum-width N02-reg-enum N02-reg-enum-ok |
| 6.4.8(g) | 114 | ScanRegister | Local | Resolve scan register load, capture and reset symbols in the specialized local enumeration | I124 I-reset-member N14-scan-reset N14-scan-reset-ok N14-scan-load N14-scan-load-ok N14-scan-capture N14-scan-capture-ok N14-other N14-scan-indirect N14-scan-indirect-ok N14-collapse |
| 6.4.8(h) | 114 | ScanRegister | Hardware | Describe reset-responsive storage | — |
| 6.4.8(i) | 114 | ScanRegister | Partial | Reject multiple declared reset inputs when reset data is present | I123 I-register |
| 6.4.8(j) | 114 | ScanRegister | Binding | Identify capture source for predictable reads | — |
| 6.4.8(k) | 114 | ScanRegister | Hardware | Pause hold on active and shadow paths | — |
| 6.4.8(l) | 115 | ScanRegister | Hardware | Shift latency and data preservation | — |
| 6.4.8(m) | 115 | ScanRegister | Runtime | First activation fill order | — |
| 6.4.8(n) | 115 | ScanRegister | Runtime | Post-reset fill order | — |
| 6.4.8(o) | 115 | ScanRegister | Runtime | Previously loaded bit preservation | — |
| 6.4.8(p) | 115 | ScanRegister | Partial | Check direct scan mux and interface select resets, including overlapping selections and fixed ends of partial connections. Defer indirect fanout | D05 D05-control W02-scan W02-asc W02-known W02-interface-64 W02-interface-0 W02-sparse W02-binding-0 W02-binding-64 W02-outer-source W02-outer-index G01-selected-x G01-selected-known-loaded G09-reset-hit G09-reset-miss-loaded G11-nested G11-reverse G11-outside-loaded G11-known-loaded N03-mux-reset N03-mux-reset-ok F05-select-high F05-select-low F05-select-low-loaded F05-select-high-loaded E03-repeat-selection-0 E03-repeat-selection-1 E03-thrice-selection-0 E03-thrice-selection-1 E03-span-selection-0 E03-span-selection-1 E03-nested-selection-0 E03-nested-selection-1 E03-suffix-selection-0 E03-suffix-selection-1 E03-free-selection-0 E03-free-selection-1 E03-move-selection-0 E03-move-selection-1 E04-half-selection-0 E04-half-selection-1 E04-third-selection-0 E04-third-selection-1 E04-twice-selection-0 E04-twice-selection-1 E04-round-selection-0 E04-round-selection-1 E04-floor-selection-0 E04-floor-selection-1 E04-split-selection-0 E04-split-selection-1 E04-skew-selection-0 E04-skew-selection-1 E04-shift-selection-0 E04-shift-selection-1 E04-other-selection-0 E04-other-selection-1 E05-single-selection-0 E05-single-selection-1 E05-pair-selection-0 E05-pair-selection-1 E05-coprime-selection-0 E05-coprime-selection-1 E05-multiple-selection-0 E05-multiple-selection-1 E05-over-selection-0 E05-over-selection-1 E05-odd-selection-0 E05-odd-selection-1 E05-variable-selection-0 E05-variable-selection-1 E05-duplicate-selection-0 E05-duplicate-selection-1 E06-only-selection-0 E06-only-selection-1 E06-onlylow-selection-0 E06-onlylow-selection-1 E06-inactive-selection-0 E06-inactive-selection-1 E06-active-selection-0 E06-active-selection-1 E06-movable-selection-0 E06-movable-selection-1 E08-pair-selection-0 E08-pair-selection-1 E08-reverse-selection-0 E08-reverse-selection-1 E08-either-selection-0 E08-either-selection-1 E08-open-selection-0 E08-open-selection-1 E08-mixed-selection-0 E08-mixed-selection-1 E08-apart-selection-0 E08-apart-selection-1 E11-nine-selection-0 E11-nine-selection-1 E11-mirror-selection-0 E11-mirror-selection-1 E11-side-selection-0 E11-side-selection-1 E11-eleven-selection-0 E11-eleven-selection-1 E11-boundary-selection-0 E11-boundary-selection-1 E11-large-selection-0 E11-large-selection-1 |
| 6.4.8(q) | 115 | ScanRegister | Hardware | Reset affects update stage | — |
| 6.4.8(r) | 115 | ScanRegister | Hardware | Data outputs need qualified update behavior | — |
| 6.4.8(s) | 115 | ScanRegister | Local | Check every known bit pair in the specialized scan register load and reset, including enum values | I32 I-mask W01-scan W01-scan-x N02-conflict N02-conflict-ok N14-scan-indirect N14-scan-indirect-ok N14-scan-match N14-scan-conflict N14-scan-load-x N14-scan-reset-x N14-scan-both-x N14-scan-mixed |
| 6.4.8(t) | 115 | ScanRegister | Local | Prefer enum symbol during capture lookup | H16-enum N14-collapse N14-signal |
| 6.4.8(u) permission | 115 | ScanRegister | Local | Allow the bare ScanRegister name in ScanInSource and resolve the rightmost bit in either direction | D06 D06-control |
| 6.4.9(a) | 120 | DataRegister | Local | Non-attribute property cardinality | I119 |
| 6.4.9(b) | 120 | DataRegister | Partial | Check known register, data, load, reset and enum widths after nested overrides | I125 I-wr N02-data N02-data-ok N02-write N02-write-ok E01-write-repeat E01-write-fit E01-write-span E01-write-span-fit L03-write-2 L03-write-3 |
| 6.4.9(c) | 120 | DataRegister | Partial | Check resolved one-bit write enable | I76 I-wr |
| 6.4.9(d) | 120 | DataRegister | Local | Reject conflicting access categories | I77 |
| 6.4.9(e) | 120 | DataRegister | Local | Check placement and require AddressValue in the group | I79 I78 |
| 6.4.9(f) | 120 | DataRegister | Runtime | First selection fill order | — |
| 6.4.9(g) | 120 | DataRegister | Runtime | First post-reset fill order | — |
| 6.4.9(h) | 120 | DataRegister | Runtime | Later selection fill order | — |
| 6.4.9(i) | 120 | DataRegister | Hardware | Reset response | — |
| 6.4.9(j) | 120 | DataRegister | Local | Compare all known reset and default bits across the specialized data register width | I105 I-wr I-mask-conflict I-xconcat I-mask-bit W01-decimal W01-agree W01-inverse W01-param W01-concat-bad W01-concat W01-shared W01-partial-x W01-period W01-period-bad W01-unequal W01-unequal-bad W01-unequal-x W01-unequal-xbad N14-data-indirect N14-data-indirect-ok N14-data-match N14-data-conflict N14-data-load-x N14-data-reset-x N14-data-both-x N14-data-mixed |
| 6.4.9(k) | 120 | DataRegister | Partial | Require module data inputs or one register across direct terms and selected local alias slices. Top-level connectivity remains external | H05-same-register H05-two-registers H05-data-registers H05-register H05-ports H05-mixed H05-literal H05-select H05-logic H05-external A05-ports A05-same A05-regs A05-mix A05-reverse A05-with-lhs A05-with-rhs A05-with-same A05-with-both A05-with-repeat A05-high A05-low A05-mid A05-slice A05-reversed A05-scan-full A05-scan-valid A05-scan-bad A05-scan-mix A05-shared-invalid A05-shared-direct A05-shared-equal A05-shared-nested A05-shared-alias-only A05-split A05-out A05-external A05-wide A05-binding-0 A05-binding-1 A05-selected-regs A05-selected-mix |
| 6.4.9(l) | 120 | DataRegister | Binding | Address and enable source grouping | — |
| 6.4.9(m) | 120 | DataRegister | Partial | Check direct address drivers on known child ports including register slices | H01-address H01-inverted H01-data H01-bits |
| 6.4.9(n) | 120 | DataRegister | Binding | Direct write data driver | — |
| 6.4.9(o) | 120 | DataRegister | Binding | Independent selection | — |
| 6.4.9(p) | 121 | DataRegister | Local | Resolve named data register load and reset values in the specialized local enumeration | H16-data-enum H16-data-enum-bad N14-data-reset N14-data-reset-ok N14-data-load N14-data-load-ok N14-data-indirect N14-data-indirect-ok |
| 6.4.9(q) | 121 | DataRegister | Partial | Multiple declared reset inputs with reset data | I-wr H16-data-reset |
| 6.4.9(r) | 121 | DataRegister | Runtime | Matched write loads low data bits | — |
| 6.4.9(s) | 121 | DataRegister | Runtime | Matched read selects group contributor | — |
| 6.4.9(t) | 121 | DataRegister | Partial | Check direct consumers and local alias slices of addressed data inputs. Allow addressed instances and unrelated register bits | H09-logic H09-out H09-selectable H09-addressed H09-ordinary H09-address-instance H09-split H09-split-ok H09-child-data H09-address-child A07-logic A07-logic-select A07-out A07-enable A07-write A07-instance A07-select A07-mux A07-decl A07-indirect A07-child A07-addr-child A07-addr-extra A07-group A07-slice A07-other A07-both A07-scan A07-port A07-override-0 A07-override-1 |
| 6.4.9(u) | 121 | DataRegister | Partial | Check direct group address values at the combined AddressPort width. Parent address sums remain deferred | D07 D07-control W06-trim W06-distinct W06-high W06-parameter W06-parameter-ok W06-inverse W06-pad N03-addr N03-addr-ok |
| 6.4.9(v) | 121 | DataRegister | Partial | Compare direct addressable registers with total DataInPort width. An absent bus has zero capacity | D08 D08-control |
| 6.4.9(w) | 121 | DataRegister | Binding | Bind callback module and namespace | — |
| 6.4.9(x) | 121 | DataRegister | Runtime | Read callback data substitution | — |
| 6.4.9(y) | 121 | DataRegister | Runtime | Write callback data substitution | — |
| 6.4.9(z) | 121 | DataRegister | Runtime | Callback register substitution | — |

## Logic and multiplexers

[Logic, Mux and Source](../../../src/icl/icl_validation.cc) check operand classes and widths.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.10(a) | 123 | LogicSignal | Local | Require one result bit under defaults and nested overrides | I19 I-reduce I-logic-result B01-result B01-indexed N02-result N02-result-ok N07-output N07-output-ok L02-result |
| 6.4.10(b) | 123 | LogicSignal | Partial | Check shared widths from comparisons and bitwise operands, including repeated paths and fixed differences between two widths | I39 I-logic B01-sized B01-widths N02-cmp N02-cmp-ok N05-logic N05-logic-ok N07-comparison N07-comparison-ok N07-between N07-between-ok N07-wide N07-wide-ok N07-nested N07-nested-ok L01-repeat L01-even L01-inversion L01-invert-even L01-instance L01-case L01-span L01-span-ok L01-hole L01-hole-ok L02-nested L02-nested-ok L02-outer L02-opposite L02-cancel L02-permute L02-gcd L02-gcd-ok L02-separate L02-separate-ok L05-same L05-same-fit L05-later L05-chain L05-chain-fit L05-same-term L05-bound L05-separate L05-minimum-unsized L06-reversed L06-reversed-ok L06-scaled L06-scaled-ok L08-odd L08-odd-ok L08-reverse L08-reverse-ok L08-scaled L08-scaled-ok L08-cycle L08-cycle-ok L08-two-chains L08-two-chains-ok L08-limit-0 L08-limit-1 L09-both L09-both-ok L09-difference L09-difference-ok L09-chain-right L09-chain-right-ok L09-chain-offset L09-chain-offset-ok |
| 6.4.10(c) | 123 | LogicSignal | Partial | Check the member in the single resolved RefEnum table | I108 I-eq B02-ambiguous B02-single N05-enum-unknown |
| 6.4.10(d) | 123 | LogicSignal | Local | Substitute nested parameters into numeric operands and indices, including selections on external signals | B01-inferred B01-index B01-indexed B01-widths N02-logic N02-logic-ok N04-logic N04-logic-ok L02-binding-1 L02-binding-2 |
| 6.4.10(e) | 123 | LogicSignal | Partial | One-bit result type. Truth values need evaluation | I-logic I-reduce B10-result |
| 6.4.10(f) | 123 | LogicSignal | Partial | Require a single consistent bit for each external Boolean operand in its binding. The Tessent selector requires one bit in compatibility mode | I-bit I-reduce B01-boolean B01-boolean-ok J01-condition J01-compare J04-range-condition J04-range-bit N05-bool N05-bool-ok N07-boolean N07-boolean-ok N07-right N07-right-ok N07-not N07-not-ok L02-boolean L02-boolean-ok L02-logic-not L02-reverse L02-reduction L02-indexed L02-high L03-logic-first L03-logic-last L03-reduce L09-fixed L09-fixed-ok |
| 6.4.10(g) | 123 | LogicSignal | Local | Restrict X digits to the comparison argument, including through nested parameter overrides | I59 I60 B01-unknown B01-compare-x J01-unknown J01-compare N13-alone N13-alone-ok N13-and N13-and-ok N13-or N13-or-ok N13-equal N13-equal-ok N13-bitwise N13-bitwise-ok N13-reduce N13-reduce-ok N13-concat N13-concat-ok N13-hex N13-hex-ok N13-unsized N13-unsized-ok N13-subexpr N13-subexpr-ok N13-unknown-width N13-unknown-width-ok |
| 6.4.10(h) | 123 | LogicSignal | Partial | Propagate equality and significant-bit requirements through bitwise operands, allowing each unsized number its own remainder | I92 I-logic I-logic-infer I-logic-infer-ok I-logic-fit B01-inferred B01-widths B06-parameter B06-parameter-ok B06-inferred B06-ambiguous B06-parenthesized B06-nested B09-and B09-or B09-grouped B09-nested B10-left B10-right B10-result B10-result-over B10-reduce B10-reduce-over B10-unconstrained B10-concat B10-concat-over N05-unsized N05-unsized-ok N07-below N07-below-ok N07-power N07-power-ok N07-above N07-above-ok N07-decimal N07-decimal-ok N07-zeros N07-zeros-ok N07-hex N07-hex-ok N07-zero-x-ok N07-complement N07-complement-ok N07-join N07-join-ok N07-small N07-small-ok N07-multi N07-multi-ok N07-before N07-before-ok N07-bitwise N07-bitwise-ok N07-bitwise-right N07-bitwise-right-ok N07-bitwise-external N07-bitwise-external-ok N07-bitwise-literal N07-bitwise-literal-ok N07-bitwise-anchor N07-bitwise-anchor-ok N07-bitwise-reduction N07-bitwise-reduction-ok N07-deferred N07-deferred-ok N07-shift N07-shift-ok N07-concat-both N07-concat-both-ok N07-sum N07-sum-ok N07-minwide N07-minwide-ok N07-reduction N07-reduction-ok N07-notbit N07-notbit-ok N07-unknown N07-unknown-ok N07-bare N07-bare-ok L01-literal L01-fixed-left L01-fixed-right L02-unsized L02-zeros L02-infer L02-slack L02-slack-ok L05-minimum-unsized L06-compare L06-compare-ok L06-bitwise L06-bitwise-ok L06-reversed L06-reversed-ok L06-scaled L06-scaled-ok L06-fraction L06-fraction-ok L06-different L06-unbounded L06-small L08-prefix L08-prefix-fit |
| 6.4.10(i) | 123 | LogicSignal | Model | Zero or X extension | — |
| 6.4.10(j) | 124 | LogicSignal | Open | Strict grammar omits the operator. [Tessent scalar conditionals](ieee1687-review.md#conditional-expressions) warn in compatibility mode | J01-compact J01-left J01-right J01-true J01-comments J01-compare J01-sized J01-unsized J01-wide J01-inverted J01-concat J01-unsized-value J01-missing J01-control J04-range-true J04-range-reversed J04-range-math J04-both-bitwise J04-bitwise-one J04-unsized-bitwise J05-unsized-invert J05-sized-invert J05-double-invert J05-boolean-not J05-bitand-invert J05-reverse |
| 6.4.10(k) | 124 | LogicSignal | Partial | Require a single unranged enum owner. A whole split port spans several declarations | I108 I-eq I-badlogic B02-ambiguous B02-single |
| 6.4.11(a) | 124 | ScanMux | Partial | Check all codes against the selector and each other. Enforce shared widths, repetition and the largest unsized code even without a sized code | I129 I-mux129 I-code129 N02-scan-code N02-scan-code-ok N09-scan-width N09-scan-width-ok N09-scan-range N09-scan-range-ok N09-scan-codes N09-scan-codes-ok N09-scan-before N09-scan-before-ok N09-scan-after N09-scan-after-ok N09-scan-free N09-scan-multi N09-scan-multi-ok N09-scan-literal N09-scan-literal-ok N09-scan-concat N09-scan-concat-ok E02-scan-repeat E02-scan-fit E02-scan-inverted E02-scan-split E02-scan-split-fit E02-scan-early E02-scan-early-fit E02-scan-late E02-scan-multi E02-scan-multi-fit E02-scan-span E02-scan-span-fit E02-scan-span-free E02-scan-sibling E02-scan-unsized-code E02-scan-unsized-selector E02-scan-unsized-span E02-scan-unsized-span-fit E02-scan-concat-code E02-scan-concat-ok E02-scan-wide E02-scan-wide-fit E02-scan-limit L03-scan-code-2 L03-scan-code-3 L04-scan-small L04-scan-need L04-scan-fit L04-scan-union L04-scan-join L04-scan-join-fit L04-scan-late |
| 6.4.11(b) | 124 | ScanMux | Partial | Check each scan arm against the output width, including repeated external paths | I129 I-mux129 I-in129 E01-scanmux-repeat E01-scanmux-fit E01-scanmux-span E01-scanmux-span-fit L03-scanmux-2 L03-scanmux-3 |
| 6.4.11(c) | 124 | ScanMux | Model | Preserve source order. Priority evaluation requires a model | — |
| 6.4.11(d) permission | 125 | ScanMux | Local | Allow ToIRSelectPort as the selector of a two-input ScanMux | D09 D09-control |
| 6.4.12(a) | 126 | DataMux | Partial | Check all codes against the selector and each other. Enforce shared widths, repetition and the largest unsized code even without a sized code | I40 I-goodmux N02-data-code N02-data-code-ok N05-code N05-code-ok N09-data-width N09-data-width-ok N09-data-range N09-data-range-ok N09-data-codes N09-data-codes-ok N09-data-before N09-data-before-ok N09-data-after N09-data-after-ok N09-data-free N09-data-multi N09-data-multi-ok N09-data-literal N09-data-literal-ok N09-data-concat N09-data-concat-ok E02-data-repeat E02-data-fit E02-data-inverted E02-data-split E02-data-split-fit E02-data-early E02-data-early-fit E02-data-late E02-data-multi E02-data-multi-fit E02-data-span E02-data-span-fit E02-data-span-free E02-data-sibling E02-data-unsized-code E02-data-unsized-selector E02-data-unsized-span E02-data-unsized-span-fit E02-data-concat-code E02-data-concat-ok E02-data-wide E02-data-wide-fit E02-data-limit L03-data-code-2 L03-data-code-3 L03-selector L03-selector-fit L04-data-small L04-data-need L04-data-fit L04-data-union L04-data-join L04-data-join-fit L04-data-late L04-aliased L04-aliased-ok L04-selector-room L04-unbound L06-code L06-code-ok L06-competing L06-competing-ok L06-unbounded |
| 6.4.12(b) | 126 | DataMux | Partial | Check each data arm against the output width, including repeated external paths | I128 I-goodmux N02-arm N02-arm-ok N05-arm N05-arm-ok N06-mux N06-mux-ok E01-datamux-repeat E01-datamux-fit E01-datamux-span E01-datamux-span-fit E07-capture-0-parameter E07-capture-0-padding E07-update-1-high E07-update-1-multiple L03-datamux-2 L03-datamux-3 |
| 6.4.12(c) | 126 | DataMux | Model | Preserve source order. Priority evaluation requires a model | — |
| 6.4.13(a) | 127 | ClockMux | Partial | Check all codes against the selector and each other. Enforce shared widths, repetition and the largest unsized code even without a sized code | I130 I-mux130 I-code130 N02-clock-code N02-clock-code-ok N09-clock-width N09-clock-width-ok N09-clock-range N09-clock-range-ok N09-clock-codes N09-clock-codes-ok N09-clock-before N09-clock-before-ok N09-clock-after N09-clock-after-ok N09-clock-free N09-clock-multi N09-clock-multi-ok N09-clock-literal N09-clock-literal-ok N09-clock-concat N09-clock-concat-ok E02-clock-repeat E02-clock-fit E02-clock-inverted E02-clock-split E02-clock-split-fit E02-clock-early E02-clock-early-fit E02-clock-late E02-clock-multi E02-clock-multi-fit E02-clock-span E02-clock-span-fit E02-clock-span-free E02-clock-sibling E02-clock-unsized-code E02-clock-unsized-selector E02-clock-unsized-span E02-clock-unsized-span-fit E02-clock-concat-code E02-clock-concat-ok E02-clock-wide E02-clock-wide-fit E02-clock-limit L03-clock-code-2 L03-clock-code-3 L04-clock-small L04-clock-need L04-clock-fit L04-clock-union L04-clock-join L04-clock-join-fit L04-clock-late |
| 6.4.13(b) | 127 | ClockMux | Partial | Check each clock arm against the output width, including repeated external paths | I130 I-mux130 I-in130 E01-clockmux-repeat E01-clockmux-fit E01-clockmux-span E01-clockmux-span-fit L03-clockmux-2 L03-clockmux-3 |
| 6.4.13(c) | 127 | ClockMux | Model | Preserve source order. Priority evaluation requires a model | — |

## Groups, interfaces and access links

[Groups, Interface and Link](../../../src/icl/icl_validation.cc) operate on declared objects.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.4.14(a) | 128 | OneHotScanGroup | Partial | Check exact scan list widths including shared whole paths and selection spans. Defer unresolved declarations and coupled assignments | I132 I-sgroup G04-scan-short G04-scan-exact N02-scan-group N02-scan-group-ok N05-scan N05-scan-ok N06-scan N06-scan-ok F01-pair F01-pair-fit F01-inverted F01-triple F01-triple-fit F01-two-buses F01-two-fit F01-separate F01-other-name F01-spare F01-fixed F01-fixed-fit F01-term F01-term-fit F01-wide F01-wide-fit F01-override F01-override-fit F02-scan-range F02-scan-reverse F02-scan-range-fit F02-scan-offset F02-scan-offset-fit F02-scan-singleton F02-scan-pair F02-scan-pair-small F02-scan-other F02-scan-instance F02-scan-unrelated F02-scan-overlap F02-scan-overflow F02-scan-large F02-scan-override F02-scan-override-fit F06-unit-gap F06-min F06-even-fill F06-odd-fill F06-gap F06-sum F06-nonunit F06-three-fit F06-three-gap F06-repeated-count F06-repeat-ok F06-large F06-same-residue L03-scan-group L03-scan-group-fit |
| 6.4.14(b) | 128 | OneHotScanGroup | Partial | Trace selected scan drivers, including movable runs of disabled bits. Defer external, mux and parent fan-in | I-sgroup G05-scan-split G05-scan-forward G05-scan-forward-enabled G05-scan-group G10-through-input G10-inverted G10-disconnected G10-split-input G10-split-reversed R05-scan-group-direct R05-scan-group-forward R05-scan-group-enabled F04-split F04-enabled F04-disabled F04-again F04-both F04-ordered F04-whole F04-whole-fit F04-inverted F04-output-up F04-output-good F04-concat F04-concat-slice F04-concat-bad F04-pair F04-pair-good F04-inline F04-prefix F04-suffix F04-gap F04-gaps-whole F04-gaps-first F04-gaps-middle F04-gaps-fixed F04-literal F04-literal-good F04-unsized F04-unsized-good F04-param-0 F04-param-1 F04-nested-0 F04-nested-1 F04-cache-0 F04-cache-1 F04-wide-0 F04-wide-1 F04-inherited F04-through-group F04-other-bit F04-left F04-right F04-move-fit F04-move-bad F04-moving-unsized F04-unsized-edge F04-unsized-gap F04-moving-tail F05-scan-normal-whole-0 F05-scan-normal-whole-1 F05-scan-normal-ascending-0 F05-scan-normal-ascending-1 F05-scan-reverse-whole-0 F05-scan-reverse-whole-1 F05-scan-reverse-ascending-0 F05-scan-reverse-ascending-1 F05-input-reverse-asc-0 F05-input-reverse-asc-1 F05-input-reverse-whole-0 F05-input-reverse-whole-1 F05-input-normal-asc-0 F05-input-normal-asc-1 F05-input-normal-whole-0 F05-input-normal-whole-1 F07-scan-disabled F07-scan-constant F07-scan-constant-tail F07-scan-unsized F07-scan-unsized-omit F07-scan-unsized-wide F07-scan-forward F07-scan-flipped F07-scan-partial F07-scan-partial-rev F07-scan-partial-low F07-scan-partial-low-rev F07-scan-joined F07-scan-mixed-joined F07-scan-split F07-scan-split-other F07-scan-split-bound F07-scan-two-gaps F07-scan-unsized-all F07-scan-unsized-facing F08-scan-term F08-scan-term-ok F08-scan-term-missing F08-scan-link F08-scan-link-fit F08-scan-link-selected F08-scan-link-free F08-scan-gap-too-small F08-scan-gap-fits F08-scan-gap-barrier F08-scan-gap-terms F08-scan-gap-reverse F08-scan-four F08-scan-four-fit F08-scan-one F08-scan-three F08-scan-trailing F08-scan-more E03-repeat-scan-0 E03-repeat-scan-1 E03-thrice-scan-0 E03-thrice-scan-1 E03-span-scan-0 E03-span-scan-1 E03-nested-scan-0 E03-nested-scan-1 E03-suffix-scan-0 E03-suffix-scan-1 E03-free-scan-0 E03-free-scan-1 E03-move-scan-0 E03-move-scan-1 E04-half-scan-0 E04-half-scan-1 E04-third-scan-0 E04-third-scan-1 E04-twice-scan-0 E04-twice-scan-1 E04-round-scan-0 E04-round-scan-1 E04-floor-scan-0 E04-floor-scan-1 E04-split-scan-0 E04-split-scan-1 E04-skew-scan-0 E04-skew-scan-1 E04-shift-scan-0 E04-shift-scan-1 E04-other-scan-0 E04-other-scan-1 E04-last-scan-0 E04-last-scan-1 E04-innerleft-scan-0 E04-innerleft-scan-1 E04-innerright-scan-0 E04-outer-scan-0 E04-outer-scan-1 E05-single-scan-0 E05-single-scan-1 E05-pair-scan-0 E05-pair-scan-1 E05-coprime-scan-0 E05-coprime-scan-1 E05-multiple-scan-0 E05-multiple-scan-1 E05-over-scan-0 E05-over-scan-1 E05-odd-scan-0 E05-odd-scan-1 E05-variable-scan-0 E05-variable-scan-1 E05-duplicate-scan-0 E05-duplicate-scan-1 E06-only-scan-0 E06-only-scan-1 E06-onlylow-scan-0 E06-onlylow-scan-1 E06-inactive-scan-0 E06-inactive-scan-1 E06-active-scan-0 E06-active-scan-1 E06-movable-scan-0 E06-movable-scan-1 E08-pair-scan-0 E08-pair-scan-1 E08-reverse-scan-0 E08-reverse-scan-1 E08-either-scan-0 E08-either-scan-1 E08-open-scan-0 E08-open-scan-1 E08-mixed-scan-0 E08-mixed-scan-1 E08-apart-scan-0 E08-apart-scan-1 E09-left-scan-up E09-left-scan-down E09-left-fit-scan-up E09-left-fit-scan-down E09-right-scan-up E09-right-scan-down E09-right-fit-scan-up E09-right-fit-scan-down E09-edges-scan-up E09-edges-scan-down E09-edges-fit-scan-up E09-edges-fit-scan-down E09-both-scan-up E09-both-scan-down E09-both-fit-scan-up E09-both-fit-scan-down E09-space-scan-up E09-space-scan-down E09-gap-scan-up E09-gap-scan-down E09-last-scan-up E09-last-scan-down E09-last-fit-scan-up E09-last-fit-scan-down E09-both-edge-scan-up E09-both-edge-scan-down E10-0-scan-up E10-0-scan-down E10-0-fit-scan-up E10-0-fit-scan-down E10-1-scan-up E10-1-scan-down E10-1-fit-scan-up E10-1-fit-scan-down E10-2-scan-up E10-2-scan-down E10-2-fit-scan-up E10-2-fit-scan-down E10-3-scan-up E10-3-scan-down E10-3-fit-scan-up E10-3-fit-scan-down E10-4-scan-up E10-4-scan-down E10-4-fit-scan-up E10-4-fit-scan-down E10-5-scan-up E10-5-scan-down E10-5-fit-scan-up E10-5-fit-scan-down E10-6-scan-up E10-6-scan-down E10-6-fit-scan-up E10-6-fit-scan-down E11-nine-scan-0 E11-nine-scan-1 E11-mirror-scan-0 E11-mirror-scan-1 E11-side-scan-0 E11-side-scan-1 E11-eleven-scan-0 E11-eleven-scan-1 E11-boundary-scan-0 E11-boundary-scan-1 E11-large-scan-0 E11-large-scan-1 |
| 6.4.14(c) | 128 | OneHotScanGroup | Runtime | Exactly one active scan source | — |
| 6.4.14(d) | 128 | OneHotScanGroup | Model | Undefined on competing scan sources | — |
| 6.4.15(a) | 130 | OneHotDataGroup | Partial | Bound each list by the group width, including shared whole paths and selection spans | I131 I-group G04-data-wide G04-data-fit G04-data-narrow G04-data-slice N02-data-group N02-data-group-ok N05-data N05-data-ok N06-data N06-data-ok F02-data-range F02-data-reverse F02-data-range-fit F02-data-offset F02-data-offset-fit F02-data-singleton F02-data-pair F02-data-pair-small F02-data-other F02-data-instance F02-data-unrelated F02-data-overlap F02-data-overflow F02-data-large F02-data-override F02-data-override-fit L03-data-group L03-data-group-short L05-group-bound L06-group L06-group-ok L06-competing L06-competing-ok L06-fraction L06-fraction-ok |
| 6.4.15(b) | 130 | OneHotDataGroup | Partial | Sum known child data output widths under group and forwarded child overrides. Defer external modules | G04-output-wide G04-output-fit N03-nested-child N03-nested-child-ok |
| 6.4.15(c) | 130 | OneHotDataGroup | Local | Check member register widths against the group under defaults and nested overrides | I126 I-addressable G04-register-wide G04-register-fit N03-nested-reg N03-nested-reg-ok |
| 6.4.15(d) | 130 | OneHotDataGroup | Partial | Trace selected data drivers and movable runs of disabled bits. Recognize addressed instances and groups. Defer external drivers | I-group G05-split-disabled G05-split-enabled G05-split-slice G05-split-kind G05-forward G05-forward-enabled G05-inverted G05-external G05-data-group G05-address G05-data-concat R05-data-group-direct R05-data-group-forward R05-data-group-enabled F03-split F03-enabled F03-disabled F03-again F03-both F03-ordered F03-whole F03-whole-fit F03-inverted F03-output-up F03-output-good F03-concat F03-concat-slice F03-concat-bad F03-pair F03-pair-good F03-inline F03-prefix F03-suffix F03-gap F03-gaps-whole F03-gaps-first F03-gaps-middle F03-gaps-fixed F03-literal F03-literal-good F03-unsized F03-unsized-good F03-param-0 F03-param-1 F03-nested-0 F03-nested-1 F03-cache-0 F03-cache-1 F03-wide-0 F03-wide-1 F03-address F03-address-mix F03-wrong-kind F03-left F03-right F03-move-fit F03-move-bad F03-moving-unsized F03-unsized-edge F03-unsized-gap F03-moving-tail F05-data-normal-whole-0 F05-data-normal-whole-1 F05-data-normal-ascending-0 F05-data-normal-ascending-1 F05-data-reverse-whole-0 F05-data-reverse-whole-1 F05-data-reverse-ascending-0 F05-data-reverse-ascending-1 F07-data-disabled F07-data-constant F07-data-constant-tail F07-data-unsized F07-data-unsized-omit F07-data-unsized-wide F07-data-forward F07-data-flipped F07-data-partial F07-data-partial-rev F07-data-partial-low F07-data-partial-low-rev F07-data-joined F07-data-mixed-joined F07-data-split F07-data-split-other F07-data-split-bound F07-data-two-gaps F07-data-unsized-all F07-data-unsized-facing F08-data-term F08-data-term-ok F08-data-term-missing F08-data-link F08-data-link-fit F08-data-link-selected F08-data-link-free F08-data-gap-too-small F08-data-gap-fits F08-data-gap-barrier F08-data-gap-terms F08-data-gap-reverse F08-data-four F08-data-four-fit F08-data-one F08-data-three F08-data-trailing F08-data-more E03-repeat-data-0 E03-repeat-data-1 E03-thrice-data-0 E03-thrice-data-1 E03-span-data-0 E03-span-data-1 E03-nested-data-0 E03-nested-data-1 E03-suffix-data-0 E03-suffix-data-1 E03-free-data-0 E03-free-data-1 E03-move-data-0 E03-move-data-1 E04-half-data-0 E04-half-data-1 E04-third-data-0 E04-third-data-1 E04-twice-data-0 E04-twice-data-1 E04-round-data-0 E04-round-data-1 E04-floor-data-0 E04-floor-data-1 E04-split-data-0 E04-split-data-1 E04-skew-data-0 E04-skew-data-1 E04-shift-data-0 E04-shift-data-1 E04-other-data-0 E04-other-data-1 E04-last-data-0 E04-last-data-1 E04-innerleft-data-0 E04-innerleft-data-1 E04-innerright-data-0 E04-outer-data-0 E04-outer-data-1 E05-single-data-0 E05-single-data-1 E05-pair-data-0 E05-pair-data-1 E05-coprime-data-0 E05-coprime-data-1 E05-multiple-data-0 E05-multiple-data-1 E05-over-data-0 E05-over-data-1 E05-odd-data-0 E05-odd-data-1 E05-variable-data-0 E05-variable-data-1 E05-duplicate-data-0 E05-duplicate-data-1 E06-only-data-0 E06-only-data-1 E06-onlylow-data-0 E06-onlylow-data-1 E06-inactive-data-0 E06-inactive-data-1 E06-active-data-0 E06-active-data-1 E06-movable-data-0 E06-movable-data-1 E06-ascending-0 E06-ascending-1 E08-pair-data-0 E08-pair-data-1 E08-reverse-data-0 E08-reverse-data-1 E08-either-data-0 E08-either-data-1 E08-open-data-0 E08-open-data-1 E08-mixed-data-0 E08-mixed-data-1 E08-apart-data-0 E08-apart-data-1 E09-left-data-up E09-left-data-down E09-left-fit-data-up E09-left-fit-data-down E09-right-data-up E09-right-data-down E09-right-fit-data-up E09-right-fit-data-down E09-edges-data-up E09-edges-data-down E09-edges-fit-data-up E09-edges-fit-data-down E09-both-data-up E09-both-data-down E09-both-fit-data-up E09-both-fit-data-down E09-space-data-up E09-space-data-down E09-gap-data-up E09-gap-data-down E09-last-data-up E09-last-data-down E09-last-fit-data-up E09-last-fit-data-down E09-both-edge-data-up E09-both-edge-data-down E10-0-data-up E10-0-data-down E10-0-fit-data-up E10-0-fit-data-down E10-1-data-up E10-1-data-down E10-1-fit-data-up E10-1-fit-data-down E10-2-data-up E10-2-data-down E10-2-fit-data-up E10-2-fit-data-down E10-3-data-up E10-3-data-down E10-3-fit-data-up E10-3-fit-data-down E10-4-data-up E10-4-data-down E10-4-fit-data-up E10-4-fit-data-down E10-5-data-up E10-5-data-down E10-5-fit-data-up E10-5-fit-data-down E10-6-data-up E10-6-data-down E10-6-fit-data-up E10-6-fit-data-down E11-nine-data-0 E11-nine-data-1 E11-mirror-data-0 E11-mirror-data-1 E11-side-data-0 E11-side-data-1 E11-eleven-data-0 E11-eleven-data-1 E11-boundary-data-0 E11-boundary-data-1 E11-large-data-0 E11-large-data-1 |
| 6.4.15(e) | 130 | OneHotDataGroup | Model | Unique contributor or unknown | — |
| 6.4.16(a) | 132 | ScanInterface | Binding | Handoff multiple-interface requirements | — |
| 6.4.16(b) | 132 | ScanInterface | Partial | Require defaults on identified black-box clients or each chain. Check supplied numbers under known parameters. Defer reset length | R02-missing R02-literal R02-string R02-number R02-defer R02-parameter R02-parameter-ok R02-zero R02-first R02-last R02-nested R02-nested-ok R01-interface-control R01-chain-control R03-missing R03-chain-missing R03-both R03-wired R03-no-interface R03-second-missing R03-tap-missing R03-tap R03-first-missing R03-second-interface R03-host R03-metadata R03-wired-chain R03-registered R03-enable R03-precedence R03-selected R03-implicit-shift R03-shift-pair R03-shift-explicit-in R03-shift-explicit-out R03-shift-chain R03-shift-chain-loaded R03-shift-pair-loaded R03-shift-neutral R03-shift-reversed R03-shift-out-only R03-shift-host-name |
| 6.4.16(c) | 132 | ScanInterface | Binding | Black-box path inversion | — |
| 6.4.16(d) | 132 | ScanInterface | Partial | Infer a type from the selected controls, scan pairs and available implicit shifts | I41 I-chain-loaded G01-client-controls-loaded G01-host G01-tap G01-host-tap G12-mixed |
| 6.4.16(e) | 132 | ScanInterface | Partial | Check client membership and counts across split ports | G01-client G01-client-slice-loaded G01-client-controls-loaded G12-client-one-end |
| 6.4.16(f) | 132 | ScanInterface | Partial | Check host membership and counts across split ports | G01-host G01-host-ok G12-host G12-host-clock |
| 6.4.16(g) | 132 | ScanInterface | Partial | Check client TAP membership and counts across split ports | G01-tap G01-tap-ok |
| 6.4.16(h) | 132 | ScanInterface | Partial | Check host TAP membership and counts across split ports | G01-host-tap G01-host-tap-ok |
| 6.4.16(i) | 133 | ScanInterface | Partial | Use an implicit shift input with client controls. Other implicit associations need binding | I-implicit-loaded G12-client-pair-loaded |
| 6.4.16(j) | 133 | ScanInterface | Partial | Infer an implicit outgoing shift control from host members or a single endpoint. Other implicit associations need binding | G12-host-pair G12-one-end |
| 6.4.16(k) | 133 | ScanInterface | Local | Multiple scan pairs require chains | H16-pairs G07-explicit-many |
| 6.4.16(l) | 133 | ScanInterface | Local | Reject outer scan ports and outer default when chains exist | I82 I-default-chain R01-outer-default R01-separate |
| 6.4.16(m) | 133 | ScanInterface | Binding | Unique selectability | — |
| 6.4.16(n) | 133 | ScanInterface | Local | Unique chain names within interface | I83 |
| 6.4.16(o) | 133 | ScanInterface | Local | Require every part named in a chain to have a scan function | I84 I-chain-loaded G01-chain-ok-loaded G01-chain |
| 6.4.16(p) | 133 | ScanInterface | Partial | Reject chains on inferred host interfaces | H16-host-chain G01-host-ok |
| 6.4.16(q) | 133 | ScanInterface | Local | Require one scan pair per chain, account for split references and reject reuse | I81 I-chain-loaded G01-chain G01-chain-ok-loaded R01-chain-control R01-chain-repeat R01-chain-conflict R01-separate |
| 6.4.17(a) | 135 | AccessLink | Partial | Standard AccessLink placement within the local instance graph | R04-I-link H16-link-child |
| 6.4.17(b) | 135 | AccessLink | Partial | Duplicate instructions checked. BSDL opcode lookup deferred | R04-I-link H16-link-instruction |
| 6.4.17(c) | 135 | AccessLink | Partial | Single entity per declaration. Device-wide counts deferred | R04-I-link H16-link-entity |
| 6.4.17(d) | 135 | AccessLink | Local | Unique link names | I85 |
| 6.4.17(e) | 135 | AccessLink | Partial | Require one selected scan pair on known named or implicit interfaces. Defer unloaded children | R04-I-link I-link-missing G07-implicit-many G07-explicit-many R04-G07-implicit-one-loaded R04-G07-explicit-one-loaded G07-external R04-implicit R04-named-missing R04-no-scan R04-no-interface-many R04-chain R04-output-only R04-input-only R04-ambiguous R04-keyword R04-keyword-missing R04-unbound R04-order R04-G07-implicit-one R04-G07-explicit-one R05-probe-ambiguous |
| 6.4.17(f) | 135 | AccessLink | Partial | Bind selected scan inputs and reject overlapping drivers. Ordering under each opcode requires execution | R04-named R04-sole R04-two R04-repeated R04-duplicate R04-shared R04-override-overlap I-link R04-I-link R04-chain R04-override R04-implicit |
| 6.4.17(g) | 135 | AccessLink | Runtime | Check qualified outputs and warn on different index expressions for one output. Activation and deactivation depend on the selected BSDL instruction | R05-alias-path R05-multi-items R05-unused-mixed R05-same-name R05-scalar R05-missing R05-unknown R05-scope R05-deeper R05-scalar-index R05-shared R05-mixed R05-mixed-reverse R05-keyword R05-before R05-logic R05-mux-required R05-generic R05-generic-opaque R05-empty R05-namespaces R05-probe-baseline R05-probe-implicit R05-probe-no-decl R05-probe-chain R05-probe-repeated R05-probe-single-bit R05-probe-typo R05-probe-explicit R06-adjacent R06-same R06-different R06-case R06-parameter R06-within R06-links R06-both |

## Aliases, enums, parameters and attributes

[CheckNamedValues](../../../src/icl/icl_driver.cc) and [Aliases, Values, Resolve and Constant](../../../src/icl/icl_validation.cc).

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.5.2(a) | 136 | Alias | Partial | Match alias widths against resolved targets and shared external widths, including cycles of sums of two ports and explicit selections | I34 I-alias N02-alias N02-alias-ok N05-alias N05-alias-ok N05-nested N05-nested-ok N05-mixed-unknown N05-unknown-first N06-alias N06-alias-ok N06-alias-mixed N06-alias-mixed-ok E01-alias-repeat E01-alias-fit E01-alias-span E01-alias-span-fit E01-deep-same E01-deep-paths E01-deep-depth E01-deep-short E01-deep-fit E01-deep-scope L03-alias-2 L03-alias-3 L03-separated L03-indices L03-indices-fit L03-selector L03-selector-fit L05-residual L05-residual-ok L05-scaled L05-scaled-fit L05-known L05-independent L05-minimum L05-minimum-fit L05-cascade L05-larger L06-private L06-private-ok L06-extra L06-extra-ok L07-whole L07-whole-ok L07-index L07-index-ok L07-other-depth L07-other-instance L09-triangle L09-triangle-ok L09-span L09-offset L09-too-small L09-small-ok L09-square L09-square-ok L09-five L09-five-ok L09-large L09-large-ok L09-mirror L09-mirror-ok L09-fixed L09-fixed-ok L09-slices L09-slices-ok L09-extents L09-extents-ok |
| 6.5.2(b) | 136 | Alias | Local | At most one RefEnum | I75 |
| 6.5.2(c) | 136 | Alias | Local | Match each alias width to the referenced enum after nested parameter substitution | I127 I-alias-enum N02-alias-enum N02-alias-enum-ok |
| 6.5.2(d) | 136 | Alias | Local | Fit each end-state constant to the specialized alias width | I72 I-end N02-alias-state N02-alias-state-ok |
| 6.5.2(e) | 136 | Alias | Partial | Check each selected port function or register in a resolved alias, including split child ports and overridden slices | D10 D10-control D10-bound A01-input A01-select A01-output A01-permuted A01-middle A01-slices A01-equal A01-reversed A01-low A01-high A01-child A01-child-ok A01-override A01-override-ok A01-partial A01-large |
| 6.5.2(f) | 137 | Alias | Partial | Allow one-level port aliases in other aliases. Reject signal uses even at unresolved instance inputs | I-deep D10-bound N03-alias-chain A03-external A03-inverted A03-local A03-indexed A03-chain A03-chain-local A03-source A03-source-local A03-mix A03-deferred A03-deferred-local A03-alias-only A06-local-base A06-local-chain A06-local-drive A06-one-base A06-one-chain A06-one-drive A06-1-parent A06-1-sliced A06-1-forward |
| 6.5.2(g) | 137 | Alias | Partial | Reject any resolved ICL reference to an alias containing a path of at least two instances, including another alias declaration | I-deep A03-nested A03-nested-index A03-deep-only A03-known A03-direct A06-two-base A06-two-chain A06-two-drive A06-2-parent A06-2-sliced A06-2-forward A06-deep-index A06-joined A06-separate A06-later A06-multi A06-multi-alone A06-chain A06-local |
| 6.5.2(h) | 137 | Alias | Partial | Check local end-state assignments at fixed offsets, including positions on either side of external alias terms | I73 I74 I75 I-end I-conflict I-reset D10 D10-control W03-bit W03-bit-ok W03-bit-x W03-wide W03-wide-ok W03-mirror W03-mirror-ok W03-overlap W03-overlap-ok W03-intermediate W03-intermediate-ok W03-split-0 W03-split-1 W03-child-0 W03-child-1 W03-nested-a-0 W03-nested-a-1 W03-repeated W03-repeated-conflict W03-shared-binding W03-enable-0 W03-enable-64 N03-alias-reset N03-alias-reset-ok N03-wide N03-wide-ok N03-wide-concat N03-wide-concat-ok N03-siblings-ok N03-siblings-bad N05-end N05-end-ok N06-alias-suffix N06-alias-suffix-ok N06-alias-many N06-alias-many-ok N06-alias-slice N06-alias-slice-ok N06-alias-prefix N06-alias-prefix-ok N06-alias-tight N06-alias-tight-ok N06-alias-middle N06-alias-inner E03-repeat-alias-0 E03-repeat-alias-1 E03-thrice-alias-0 E03-thrice-alias-1 E03-span-alias-0 E03-span-alias-1 E03-nested-alias-0 E03-nested-alias-1 E03-suffix-alias-0 E03-suffix-alias-1 E03-free-alias-0 E03-free-alias-1 E03-move-alias-0 E03-move-alias-1 E04-half-alias-0 E04-half-alias-1 E04-third-alias-0 E04-third-alias-1 E04-twice-alias-0 E04-twice-alias-1 E04-round-alias-0 E04-round-alias-1 E04-floor-alias-0 E04-floor-alias-1 E04-split-alias-0 E04-split-alias-1 E04-skew-alias-0 E04-skew-alias-1 E04-shift-alias-0 E04-shift-alias-1 E04-other-alias-0 E04-other-alias-1 E05-single-alias-0 E05-single-alias-1 E05-pair-alias-0 E05-pair-alias-1 E05-coprime-alias-0 E05-coprime-alias-1 E05-multiple-alias-0 E05-multiple-alias-1 E05-over-alias-0 E05-over-alias-1 E05-odd-alias-0 E05-odd-alias-1 E05-variable-alias-0 E05-variable-alias-1 E05-duplicate-alias-0 E05-duplicate-alias-1 E06-only-alias-0 E06-only-alias-1 E06-onlylow-alias-0 E06-onlylow-alias-1 E06-inactive-alias-0 E06-inactive-alias-1 E06-active-alias-0 E06-active-alias-1 E06-movable-alias-0 E06-movable-alias-1 E08-pair-alias-0 E08-pair-alias-1 E08-reverse-alias-0 E08-reverse-alias-1 E08-either-alias-0 E08-either-alias-1 E08-open-alias-0 E08-open-alias-1 E08-mixed-alias-0 E08-mixed-alias-1 E08-apart-alias-0 E08-apart-alias-1 E11-nine-alias-0 E11-nine-alias-1 E11-mirror-alias-0 E11-mirror-alias-1 E11-side-alias-0 E11-side-alias-1 E11-eleven-alias-0 E11-eleven-alias-1 E11-boundary-alias-0 E11-boundary-alias-1 E11-large-alias-0 E11-large-alias-1 |
| 6.5.2(i) | 137 | Alias | Runtime | Simultaneous access feasibility | — |
| 6.5.2(j) | 137 | Alias | Partial | Detect cycles among local aliases | I18 I-alias |
| 6.5.3(a) | 138 | Enum (enumeration) | Partial | Compare widths per nested binding even for unused tables. Infer unsized members from peers or known users | I35 I-param-enum B03-unused B03-unused-fit B03-mixed B03-mixed-fit B03-concat-peer N03-enum-bits N03-enum-bits-ok N02-enum N02-enum-ok |
| 6.5.3(b) | 138 | Enum (enumeration) | Local | Unique enum names within a module | I86 |
| 6.5.3(c) | 138 | Enum (enumeration) | Local | Unique symbols within an enum | I36 |
| 6.5.4(a) | 140 | Parameter and LocalParameter statements | Local | Unique names across parameters and local parameters | I87 |
| 6.5.4(b) | 140 | Parameter and LocalParameter statements | Partial | Grammar limits parameter reference positions | I-width B06-parameter-ok D04-control R02-missing R02-first N12-negative N12-negative-ok N12-division N12-division-ok N12-unknown N12-unknown-ok |
| 6.5.4(c) | 140 | Parameter and LocalParameter statements | Partial | Enforce known unsized parameter uses | I138 R02-invert R02-invert-ok |
| 6.5.4(d) | 140 | Parameter and LocalParameter statements | Partial | Use a known sized magnitude in an integer expression subject to the operand and result limits | I133 N01-sized-index N01-sized-index-ok V01-override V01-override-x V01-as-zero V01-binary V01-hex V01-width V02-override V02-override-x V02-high V02-same V02-mismatch V02-exact V02-shift V03-sized V03-subtract V03-rejected-x V03-as-width V03-joined V03-inverted V03-wide-inversion V03-pattern-over |
| 6.5.4(e) | 140 | Parameter and LocalParameter statements | Partial | Reject strings in numeric positions for resolved parameters | I89 I133 R02-string R02-number R02-string-override R02-last N01-string N01-string-bad N12-number N12-number-ok N12-string-parent N12-string-sibling |
| 6.5.4(f) | 140 | Parameter and LocalParameter statements | Local | Reject parameter cycles | I37 |
| 6.5.5(a) | 140 | Attribute | Local | Attribute name uniqueness within an owner | I38 |
| 6.5.5(b) | 140 | Attribute | Local | Resolve numeric and string attribute parameters through known instance paths, including local parameters | I88 I-val N01-attribute N01-attribute-ok N01-local N01-local-ok |

## Implicit connections and active values

These provisions concern interpretation of the network and its physical ports.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 6.7(a) | 142 | Inferring information in implicit ICL | Model | Infer missing nonbroadcast controls | — |
| 6.7(b) | 142 | Inferring information in implicit ICL | Model | Infer broadcast controls with explicit selection | — |
| 6.7(c) | 142 | Inferring information in implicit ICL | Hardware | Actual TMS must be declared | — |
| 6.8(a) | 142 | Active values for control signals | Model | Table 5 active values and overrides | — |
| 6.8(b) | 142 | Active values for control signals | Model | No prescribed polarity for other signals | — |

## PDL general rules and values

[Parse, Analyze, DataFits and SliceWidth](../../../src/pdl/pdl_document.cc) implement the static checks.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 7.1(a) | 143 | Purpose | Binding | Retarget only to handoff module | — |
| 7.3.2(a) | 145 | Read-write with capture-shift-update sequence | Runtime | Earliest read observation | — |
| 7.3.2(b) | 145 | Read-write with capture-shift-update sequence | Runtime | Writes valid by final update | — |
| 7.6(a) | 152 | PDL general rules | Local | Reject non-level-0 commands in level 0 | P14 P15 |
| 7.6(b) | 152 | PDL general rules | Partial | Check bound level-0 operands, widths and clock paths. Follow operand types through repeated local self-call substitutions | B07-length B07-scan B07-state B07-object B07-read B07-vector B07-interface B07-chain B07-loop B07-forward B07-enum B07-good B07-parameter B07-range-default B07-clock B07-index-pair B07-index-call B07-default-param G06-forward G06-forward-index G06-default H07-argument U01-read-supplied U01-write-forward-default U01-state-mixed U02-index U02-loop U02-clock U02-numeric U02-enum U02-source U02-divider U02-type-swap U03-forward-decl-bad U03-forward-loop-ok U04-read-literal U04-state-default U04-write-reverse M01-cycles M01-cycles-ok M01-source M01-source-ok M01-divider M01-divider-ok M01-signal M01-signal-ok M01-length M01-length-ok M01-index M01-index-ok M01-scan-data M01-scan-data-ok |
| 7.6(c) | 153 | PDL general rules | Runtime | Maintain control state for writable objects | — |
| 7.6(d) | 153 | PDL general rules | Runtime | Model output and register expected state | — |
| 7.6(e) | 153 | PDL general rules | Runtime | Binary initial control and fallback | — |
| 7.6(f) | 153 | PDL general rules | Runtime | Expected state starts unknown | — |
| 7.6(g) | 153 | PDL general rules | Runtime | Apply commits and clears expected state | — |
| 7.6(h) | 153 | PDL general rules | Runtime | Asynchronous port assumptions | — |
| 7.6(i) | 153 | PDL general rules | Runtime | Required stimulation, measurement and scan actions | — |
| 7.6(j) | 153 | PDL general rules | Binding | Reset confined to target procedure | — |
| 7.6(k) | 153 | PDL general rules | Partial | Check level-0 separators before and between comments and unescaped terminators. Fold continuations in bodies | P29 P30 P52 P53 P90 P66 D11 D11-control H06-body H06-newline H06-carriage H06-crlf H06-multi H06-hash H06-only H06-continued H06-eof H06-level-one H06-adjacent H10-lf H10-crlf H10-escaped H10-even H10-escaped-cr H15-even-cr H15-odd-cr K02-literal K02-braces K02-quotes K02-both K03-lf K03-crlf K03-line K03-semicolon K03-body K03-body-crlf K03-empty-line K03-empty-command K03-top K03-top-end K03-escaped K03-even K03-even-crlf K03-odd-crlf K03-level-one K05-comment K05-empty K05-text K05-continued K05-tclLF K05-cont K05-emptyCR K05-blank K05-levelone K05-inside K05-firstNormal K05-vt K05-ff K05-start K05-afterEmpty K05-mult K05-form K05-returns K05-post K05-double K05-slashes K05-late K05-body K05-emptyComment K05-emptyvt K05-preNoComment K05-cr K05-utf16 K05-tcl-between K05-space-body K05-cont-body K05-cont-gap K05-cont-gap-ff |
| 7.6(l) recommendation | 153 | PDL general rules | Advisory | Avoid unrequested boundary resets | — |
| 7.8(a) | 156 | PDL numbers | Binding | Implicit full vector and bit order | — |
| 7.8(b) | 156 | PDL numbers | Model | Low-bit alignment and padding | — |
| 7.8(c) | 156 | PDL numbers | Partial | Check significant truncation in known ranges and scan lengths, keeping values paired with their targets during repeated substitutions | P61 P-oversized P-oversized-read P-sliced P-oversized-state W04-borrow W04-wide W04-dynamic W04-unknown W04-binary W04-binary-ok B04-range B04-range-ok B05-input B05-trim B08-minimum B08-minimum-ok H07-read H07-write H07-state H07-small H07-unknown-pad N11-read-bin N11-read-bin-ok N11-write-below N11-write-below-ok N11-state-hex N11-state-hex-ok N11-scan-in-power N11-scan-in-power-ok N11-scan-out-zero N11-scan-out-unknown U01-read-defaults U01-state-supplied U01-write-forward-data U01-write-fit U02-state U02-scan-in U02-scan-out U02-swap U02-write U02-read U04-write-same-name U04-read-alias U04-state-fits U04-state-data M02-write M02-write-ok M02-read M02-read-ok M02-si M02-si-ok M02-so M02-so-ok M02-state M02-state-ok M02-tighter M02-tighter-ok M03-write-index M03-write-index-ok M03-read-target M03-read-target-ok M03-state-pair M03-state-pair-ok M03-si-pair M03-so-pair M03-wide M03-wide-ok |

## PDL definitions, prefixes and calls

[Analyze and ValidateLevelZero](../../../src/pdl/pdl_document.cc) track local definitions, namespaces and calls.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 7.9.2(a) | 158 | Prefixes | Partial | Record static prefixes. Dynamic caller context deferred | P44 G06-prefix G06-prefix-bad |
| 7.9.3(a) | 159 | iPDLLevel | Partial | Enforce declared level for known commands. Tcl control flow unresolved | P14 P15 P40 |
| 7.9.3(b) | 159 | iPDLLevel | Local | Require a literal initial declaration. Match expanded Tcl arguments against the level and version. Apply each known switch after evaluating its argument syntax | P01 P02 P03 P73 P69 P-utf P-header P-switch P-short K04-start K04-empty K04-level K04-flag K04-bad K04-drop K04-cmd K04-escape K04-one K04-dollar K04-known K04-two K04-normal0 K04-normal1 K04-late K04-note K04-var K04-tcl K04-hidden-action K04-bad-version K04-bad-level K04-after-zero K04-body K04-action K04-switch-empty K04-resume-invalid K04-resume-zero K04-resume-one K04-resume-body K04-resume-normal K04-resume-unknown K04-resume-version K04-braced K04-quoted K04-quoted-word K04-list-space K04-list-action K04-list-version K04-unknown-list K04-list-short K04-initial-quoted K04-initial-braced K04-zero-quoted K04-zero-braced K04-zero-list K04-tcl-eof K04-tcl-quotes K04-list-name K04-list-version-var K04-list-level-var K04-dynamic-options K04-dynamic-options-ok K04-dynamic-level K04-dynamic-bad-level K04-dynamic-bad-version K04-dynamic-extra K04-dynamic-empty K04-dynamic-many K04-dynamic-middle K04-dynamic-tails K04-known-effects K04-unknown-effects K04-tcl-form K04-command-version K04-command-options K04-command-after K04-command-invalid |
| 7.9.4(a) | 160 | iProcsForModule | Binding | Resolve ICL module in namespace | — |
| 7.9.5(a) | 161 | iProc | Local | Require valid names and trailing defaults in literal formal lists. Reject expanded declarations if every placement fails | P41 Q01-variable-name Q01-variable-name-ok Q01-empty-caller Q01-named-required Q01-dynamic-body-default Q01-dynamic-suffix Q01-bound-single Q01-legal-pair Q01-formals-control Q07-impossible Q07-impossible-list Q07-impossible-required Q07-impossible-name Q07-impossible-empty Q07-impossible-long Q07-impossible-order Q07-bad-name Q07-bad-list Q07-bad-required Q07-bad-first Q07-valid-duplicate-body Q07-valid-formals Q07-defaults Q07-empty-formals Q07-valid-both Q07-valid-either Q07-valid-one Q07-adjacent Q07-scalar Q07-fixed Q07-dynamic Q07-too-many Q07-fixed-ok |
| 7.9.5(b) | 161 | iProc | Local | Require a prior module binding even if Tcl supplies the name or other arguments | P42 Q01-variable-name-unbound Q01-expanded-unbound Q01-expanded-dynamic-unbound Q01-bound-folded Q03-expanded-left Q03-expanded-right Q03-expanded-middle Q03-option-expanded Q03-option-empty Q03-bad-module Q03-bad-option Q03-bad-namespace Q03-too-many Q03-bad-middle |
| 7.9.5(c) | 161 | iProc | Binding | Compare formals with module parameters | — |
| 7.9.5(d) | 161 | iProc | Partial | Use the latest definite local definition unless a subsequent Tcl declaration could replace it | P-redefine B04-redefine Q01-invalid-name Q01-invalid-proc Q01-name-control Q01-redefine Q01-redefine-literal Q01-redefine-zero Q01-expand-static-none Q01-expand-static-too-many Q01-expand-too-many Q03-replace Q03-replace-arity Q03-restore Q03-restore-ok Q03-restore-zero Q03-replace-other Q03-replace-other-ns Q03-replace-twice Q03-module-override Q03-module-restore Q03-namespace-replace Q03-namespace-global-remains Q04-possible-root Q04-possible-module Q04-other-root Q04-restored Q04-width-restored Q04-reset-restored Q05-definite Q05-override-module Q05-override-ns Q05-restore Q06-replace-module Q06-replace-ns Q06-replace-pair Q06-replace-pair-ns Q06-replace-pair-module Q06-later-need Q07-call-missing Q07-call-too-few Q07-call-valid Q07-valid-formals Q09-new Q09-required-again M02-redefined |
| 7.9.6(a) | 161 | iUseProcNameSpace | Partial | Resolve local procedure namespace selections for the current module and defer external instances | Q02-entry-missing Q02-entry-explicit Q02-local Q02-wrong-module Q02-right-module Q02-local-unknown Q02-prefix-unknown Q02-prefix-cleared Q02-external Q02-qualified-module Q02-qualified-local Q02-vendor-local Q02-vendor-clear Q02-vendor-qualified Q02-vendor-top-named Q02-vendor-top-global |
| 7.9.7(a) | 162 | iPrefix | Binding | Bind prefix to relative ICL instance | — |
| 7.9.7(b) | 162 | iPrefix | Partial | Apply a literal prefix to subsequent paths including clock arguments until replaced or the procedure ends | P44 G06-prefix G06-prefix-bad G06-prefix-use |
| 7.9.7(c) | 162 | iPrefix | Partial | Dash clears local prefix. Caller path needs binding | P44 |
| 7.9.8(a) | 163 | iCall | Partial | Resolve local procedures in the current module and namespace. Keep valid module and namespace pairs together across Tcl expansions | P-ns G06-forward-ok Q01-tcl-proc Q02-right-module Q02-wrong-module Q02-prefix-cleared Q03-name Q03-name-subst Q03-name-list Q03-name-prefix Q03-name-folded Q03-name-module Q03-module Q03-module-other Q03-module-again Q03-module-local-unknown Q03-hidden-name Q03-too-many Q03-bad-option Q03-bad-module Q03-bad-namespace Q03-bad-middle Q05-disjoint Q05-same-module Q05-same-ns Q05-global-missing Q05-global Q05-qualified Q05-qualified-matches Q05-kw Q05-kw-global Q05-adjacent Q05-adjacent-global Q05-adjacent-name Q05-left-only Q05-right-only Q05-variable Q06-caller-namespace Q06-caller-named Q06-caller-explicit Q06-caller-wrong-name Q07-call-missing |
| 7.9.8(b) | 163 | iCall | Partial | Check preceding definitions in file order, including possible Tcl declarations | P11 P70 Q03-name-same Q03-name-after Q03-too-late |
| 7.9.8(c) | 163 | iCall | Partial | Start each procedure in the global call namespace. Keep shared namespaces across list placements and respect local selections and explicit qualifiers | P-ns Q02-entry Q02-entry-count Q02-declaration Q02-declaration-explicit Q02-reset-count Q02-reset-ok Q02-explicit-other Q02-other-proc Q02-other-proc-count Q02-keep-caller Q02-keep-caller-count Q02-root-before Q02-root-before-count Q02-root-no-such Q02-root-unknown Q02-vendor-plain Q02-vendor-top Q02-vendor-local Q02-vendor-clear Q02-vendor-qualified Q02-vendor-top-global Q02-vendor-top-named Q02-vendor-local-global Q02-vendor-local-named Q02-vendor-top-after Q03-name-namespace Q03-name-qualified Q03-name-other Q03-name-use Q03-module-ns Q03-module-named Q03-namespace Q03-namespace-global Q03-namespace-other Q03-namespace-module Q03-namespace-name Q03-module-namespace Q03-any-named Q03-any-global Q03-option-other Q03-option-empty Q03-option-expanded Q03-option-module Q03-option-named Q03-expanded-suffix Q03-expanded-other Q03-expanded-both Q03-expanded-global Q03-expanded-any Q03-expanded-ns Q05-middle-other Q05-use Q05-dynamic Q08-local Q08-select-after-loop Q08-self-A Q08-self-B Q09-shared-local Q09-different Q09-global Q09-later |
| 7.9.8(d) | 163 | iCall | Partial | Enforce the minimum count for known formal lists, including after a level change | P12 P70 Q01-scalar-none Q01-literal-one Q01-literal-ok Q01-default-none Q01-expand-body Q01-expand-body-ok Q01-expand-static Q01-expand-static-ok Q02-local-count Q02-explicit-other-count Q03-module-local-ok Q03-module-later Q03-option Q03-expanded-option Q03-expanded-left Q03-expanded-right Q03-expanded-middle Q03-expanded-folded Q03-replace Q03-restore Q03-restore-zero Q03-module-restore Q05-middle Q07-call-valid Q07-call-too-few Q07-call-unknown Q09-shared Q09-shared-ok Q09-literal-module Q09-literal-option Q09-no-left Q09-no-right Q09-both |
| 7.9.8(e) | 163 | iCall | Partial | Enforce the maximum for a known list. A Tcl-supplied list can be nonempty | P13 P70 Q01-scalar Q01-scalar-many Q01-quoted Q01-list Q01-script Q01-literal-empty Q01-default-many Q01-body Q01-other Q01-expand Q01-expand-all Q01-expand-pair Q01-expand-padded Q01-expand-suffix Q01-expand-double Q01-root Q01-name-literal Q01-substitute Q03-module-local Q03-name-same Q03-replace-arity Q05-unrelated Q09-shared-extra |
| 7.9.8(f) | 163 | iCall | Partial | Resolve omitted level-0 defaults in widths and clocks, including repeated parameter names across slice endpoints | B04-default B04-override H07-default Q01-default Q01-expand-default Q09-default U01-read-defaults U01-write-distinct U01-state-fit U01-write-overridden U01-read-direct U01-write-forward-default U01-state-same-shadow U02-scan-default U02-scan-default-ok U03-default-decl-bad U03-default-decl-ok U03-default-loop-bad U03-default-loop-ok U04-read-default U04-write-default-outer U04-state-default-other M01-default M01-default-ok M01-override M01-param M02-default M02-default-ok M03-length-default M03-length-default-ok M03-same-default M03-distinct-default |
| 7.9.8(g) | 163 | iCall | Partial | Map actuals to formal slots through local calls. Propagate operand types and tighter width limits through repeated substitutions | B04-forward B04-forward-ok U01-write-supplied U01-state-explicit U01-read-forward-data U02-swap U02-swap-ok U02-type-swap U02-named U02-different U02-prefix U02-helper U02-param U02-multiple U02-identity U02-level-one M01-move M01-move-ok M01-identity M01-multiple M01-separate M01-cycles M01-cycles-ok M01-helper M01-namespace M01-index M01-index-ok M02-tighter M02-merge M02-write-rotation M02-write-rotation-ok M02-read-rotation M02-read-rotation-ok M02-si-rotation M02-si-rotation-ok M02-so-rotation M02-so-rotation-ok M02-state-rotation M02-state-rotation-ok M03-write-pair M03-write-pair-ok M03-read-pair M03-read-pair-ok M03-state-pair M03-state-pair-ok M03-si-rotate M03-si-rotate-ok M03-so-rotate M03-so-rotate-ok |
| 7.9.8(h) | 163 | iCall | Partial | Bind related endpoints, targets and data together through local calls. Keep caller arguments separate from module parameters. Warn if recursive operand checks reach the work limit | B04-default B04-override B04-unresolved B04-external B05-forward B07-index-default B07-index-ok G06-forward-index G06-default-index G06-formal-pair G06-formal-mismatch H07-forwarded K02-default K02-forward K02-argument Q04-width Q04-width-other Q04-width-restored Q04-width-shared U01-write-mixed U01-read-forward U01-state-shadow U01-state-shadow-later U01-write-shadow-default U02-clock U02-clock-ok U02-loop U02-loop-ok U02-index U02-index-ok U02-instance U02-instance-ok U02-numeric U02-numeric-ok U02-enum U02-enum-ok U02-source U02-source-ok U02-divider U02-divider-ok U02-scan-default U02-swap U02-helper U02-prefix U03-default-loop-bad U03-parameter-decl-bad U03-forward-loop-bad U03-forward-decl-ok U03-pair-loop-ok U03-call-decl-bad U04-write-alias U04-read-data U04-state-same-name U04-write-different U04-read-reverse M01-param M01-prefix M01-namespace M01-qualified M01-helper M01-level1 M02-tighter-ok M02-merge-ok M02-alias M02-enum M02-unknown M02-forwarded M02-unrelated M03-wide M03-wide-ok M03-aliasing M03-mixed M03-tighten M03-tighten-ok |
| 7.9.8(i) | 163 | iCall | Runtime | Flatten call with effective prefix | — |
| 7.9.8(j) | 164 | iCall | Runtime | Initialize entry context | — |

## Reset, read, write and scan

[Command validation](../../../src/pdl/pdl_document.cc) can check explicit widths without loading an ICL design.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 7.9.9(a) | 164 | iReset | Runtime | Reset both state models | — |
| 7.9.9(b) | 164 | iReset | Binding | Restrict reset to targeted module | — |
| 7.9.9(c) | 164 | iReset | Runtime | Drive reset sources | — |
| 7.9.9(d) | 164 | iReset | Runtime | Synchronous reset sequence | — |
| 7.9.9(e) | 164 | iReset | Runtime | Synchronous fallback without TMS | — |
| 7.9.10(a) | 166 | iRead | Binding | Resolve readable targets and exceptions | — |
| 7.9.10(b) | 166 | iRead | Partial | Check explicit read slices including wide indices and equal level-0 argument endpoints. Whole objects need ICL | W04-read W04-read-ok B04-read B04-read-ok H07-read H07-different N11-read-power N11-read-power-ok N11-read-below N11-read-below-ok N11-read-hex N11-read-hex-ok N11-read-bin N11-read-bin-ok N11-read-unknown N11-read-zero N11-read-long N11-read-long-ok U01-read-defaults U01-read-fit U01-read-distinct U01-read-supplied U01-read-explicit U01-read-overridden U01-read-mixed U01-read-direct U01-read-forward U01-read-forward-default U01-read-forward-data U01-read-shadow U01-read-shadow-default U01-read-shadow-later U01-read-same-shadow U01-read-level-one U02-read U02-read-ok U04-read-alias U04-read-same-name U04-read-different U04-read-literal U04-read-reverse U04-read-default U04-read-default-other U04-read-default-outer U04-read-data U04-read-fits M02-read M02-read-rotation M02-read-ok M02-read-rotation-ok M03-read-index M03-read-target M03-read-pair M03-read-same M03-read-index-ok M03-read-target-ok M03-read-pair-ok M03-read-same-ok M03-wide M03-wide-ok |
| 7.9.10(c) | 166 | iRead | Binding | Validate enum member | — |
| 7.9.10(d) | 166 | iRead | Runtime | Update expected state and masks | — |
| 7.9.10(e) | 166 | iRead | Runtime | Schedule observation at apply | — |
| 7.9.10(f) | 166 | iRead | Runtime | Use first observation | — |
| 7.9.11(a) | 167 | iWrite | Binding | Resolve writable targets and selection restrictions | — |
| 7.9.11(b) | 167 | iWrite | Partial | Check explicit write slices including wide indices and equal level-0 argument endpoints. Whole objects need ICL | W04-write W04-write-ok B04-write B04-arg-index B04-arg-index-ok B04-enum H07-write N11-write-power N11-write-power-ok N11-write-below N11-write-below-ok N11-write-hex N11-write-hex-ok N11-write-bin N11-write-bin-ok N11-write-unknown N11-write-zero N11-write-long N11-write-long-ok U01-write-defaults U01-write-fit U01-write-distinct U01-write-supplied U01-write-explicit U01-write-overridden U01-write-mixed U01-write-direct U01-write-forward U01-write-forward-default U01-write-forward-data U01-write-shadow U01-write-shadow-default U01-write-shadow-later U01-write-same-shadow U01-write-level-one U02-write U02-write-ok U04-write-alias U04-write-same-name U04-write-different U04-write-literal U04-write-reverse U04-write-default U04-write-default-other U04-write-default-outer U04-write-data U04-write-fits M02-write M02-write-rotation M02-write-ok M02-write-rotation-ok M02-tighter M02-tighter-ok M02-enum M02-unknown M02-forwarded M02-unrelated M03-write-index M03-write-target M03-write-pair M03-write-same M03-write-index-ok M03-write-target-ok M03-write-pair-ok M03-write-same-ok M03-same-default M03-distinct-default M03-aliasing M03-mixed |
| 7.9.11(c) | 167 | iWrite | Binding | Validate enum member | — |
| 7.9.11(d) | 167 | iWrite | Runtime | Preserve state on X and apply new values | — |
| 7.9.11(e) | 168 | iWrite | Runtime | Control by end of apply group | — |
| 7.9.11(f) | 168 | iWrite | Runtime | Write only active broadcast path | — |
| 7.9.12(a) | 170 | iScan | Binding | Client interface binding | — |
| 7.9.12(b) | 170 | iScan | Binding | Parallel subchain lookup | — |
| 7.9.12(c) | 170 | iScan | Partial | Check both payloads against literal or statically bound lengths after folding continuations. Active chain length needs execution | P61 P62 P92 P93 P63 P91 P07 P-chain P-dec P-huge P-dynamic P-spaced P-utf16 B05-input B05-output B05-length B05-default B05-forward B05-tight B05-trim B05-length-ok B05-defer B05-no-data B08-maximum B08-maximum-ok B08-wide B08-wide-ok K02-braces K02-overflow K02-quotes K02-default K02-forward K02-argument K02-both N11-scan-in-power N11-scan-in-power-ok N11-scan-in-below N11-scan-in-below-ok N11-scan-in-hex N11-scan-in-hex-ok N11-scan-in-bin N11-scan-in-bin-ok N11-scan-in-unknown N11-scan-in-zero N11-scan-in-long N11-scan-in-long-ok N11-scan-out-power N11-scan-out-power-ok N11-scan-out-below N11-scan-out-below-ok N11-scan-out-hex N11-scan-out-hex-ok N11-scan-out-bin N11-scan-out-bin-ok N11-scan-out-unknown N11-scan-out-zero N11-scan-out-long N11-scan-out-long-ok U02-scan-in U02-scan-in-ok U02-scan-out U02-scan-out-ok U02-scan-default U02-named M02-si M02-si-rotation M02-si-ok M02-si-rotation-ok M02-so M02-so-rotation M02-so-ok M02-so-rotation-ok M03-si-length M03-si-pair M03-si-rotate M03-si-length-ok M03-si-pair-ok M03-si-rotate-ok M03-so-length M03-so-pair M03-so-rotate M03-so-length-ok M03-so-pair-ok M03-so-rotate-ok M03-length-default M03-length-default-ok M03-tighten M03-tighten-ok |
| 7.9.12(d) | 170 | iScan | Model | Scan orientation and bit ordering | — |
| 7.9.12(e) | 170 | iScan | Runtime | Maintain separate scan input and expectation state | — |
| 7.9.12(f) | 170 | iScan | Runtime | Nonstable shift and next access | — |
| 7.9.12(g) | 170 | iScan | Runtime | Stable repeatability | — |
| 7.9.12(h) | 170 | iScan | Runtime | IR path and client TAP eligibility | — |
| 7.9.12(i) | 170 | iScan | Runtime | Stable post-reset length | — |

## Overrides, apply and clocks

[Option validation](../../../src/pdl/pdl_document.cc) covers command forms.
The [K01 comparison](pdl/pdl-block-review.md#scan-interface-override-options)
checks §7.9.13 spelling and order against Tessent. The lettered rules
below require additional context.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 7.9.13(a) | 171 | iOverrideScanInterface | Binding | Controllable capture source | — |
| 7.9.13(b) | 171 | iOverrideScanInterface | Runtime | Force capture control | — |
| 7.9.13(c) | 171 | iOverrideScanInterface | Runtime | Exclude reads through disabled capture | — |
| 7.9.13(d) | 172 | iOverrideScanInterface | Binding | Controllable update source | — |
| 7.9.13(e) | 172 | iOverrideScanInterface | Runtime | Force update control | — |
| 7.9.13(f) | 172 | iOverrideScanInterface | Runtime | Exclude writes through disabled update | — |
| 7.9.13(g) | 172 | iOverrideScanInterface | Binding | Broadcast authorization in ICL | — |
| 7.9.13(h) | 172 | iOverrideScanInterface | Runtime | Broadcast copy and activation | — |
| 7.9.13(i) | 172 | iOverrideScanInterface | Runtime | Target chain at least as long as followers | — |
| 7.9.13(j) | 172 | iOverrideScanInterface | Runtime | Override persistence | — |
| 7.9.13(k) | 172 | iOverrideScanInterface | Binding | Shared scan input fanout | — |
| 7.9.13(l) | 172 | iOverrideScanInterface | Binding | Broadcast write width | — |
| 7.9.13(m) | 172 | iOverrideScanInterface | Runtime | Explicit user activation of broadcast | — |
| 7.9.13(n) | 172 | iOverrideScanInterface | Runtime | Preserve requested broadcast loading | — |
| 7.9.13(o) | 172 | iOverrideScanInterface | Runtime | Persistence until disabled and conflict handling | — |
| 7.9.13(p) | 172 | iOverrideScanInterface | Runtime | Override covers all chains | — |
| 7.9.14(a) | 173 | iApply | Runtime | Update directly and indirectly written scan registers | — |
| 7.9.14(b) | 173 | iApply | Runtime | Isolate callback access in group | — |
| 7.9.14(c) | 173 | iApply | Runtime | Same-cycle updates with together option | — |
| 7.9.14(d) | 173 | iApply | Runtime | Preserve together during merge | — |
| 7.9.15(a) | 174 | iClock | Binding | Resolve clock port class | — |
| 7.9.15(b) | 174 | iClock | Runtime | Check sensitized clock source | — |
| 7.9.16(a) | 175 | iClockOverride | Binding | Resolve outgoing clock | — |
| 7.9.16(b) | 175 | iClockOverride | Binding | Validate replacement source | — |
| 7.9.16(c) | 175 | iClockOverride | Runtime | Override multiplier | — |
| 7.9.16(d) | 175 | iClockOverride | Runtime | Override divider | — |
| 7.9.16(e) | 175 | iClockOverride | Runtime | Replace or retain source | — |

## Loops, merge, resources, notes and state

[ValidateLevelZero and ClockEffects](../../../src/pdl/pdl_document.cc) track known queue and clock effects.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 7.9.17(a) | 176 | iRunLoop | Binding | Resolve system clock port | — |
| 7.9.17(b) | 176 | iRunLoop | Runtime | Minimum system cycles | — |
| 7.9.17(c) | 176 | iRunLoop | Runtime | Minimum TCK cycles | — |
| 7.9.17(d) | 176 | iRunLoop | Runtime | Minimum elapsed time | — |
| 7.9.17(e) | 176 | iRunLoop | Partial | Strict level 0 checks pending reads and writes at local call entry, including direct recursion. Scans alone may remain queued | P97 P100 P65 P08 P64 Q04-pending Q04-pending-other Q04-restored-pending Q04-pending-later Q04-pending-earlier Q04-apply-between Q04-caller-pending Q04-caller-other Q04-direct-pending Q04-shared-pending Q04-shared-apply Q09-queue Q09-queue-clear M04-loop-write M04-loop-read M04-loop-scan M04-loop-apply M04-loop-reset M04-loop-first-apply M04-loop-helper M04-loop-pending-helper M04-loop-remote M04-loop-qualified M04-loop-path M04-loop-later |
| 7.9.17(f) | 176 | iRunLoop | Runtime | Wait before continuing | — |
| 7.9.17(g) | 176 | iRunLoop | Partial | Require an earlier compatible clock in call order, including direct re-entry. Preserve known prefixes and ports through unresolved indices, arguments and defaults. Account for possible callers and replacements | P09 P45 P-clock-index P-clock-call P-clock-other P-clock-late P-clock-both P-clock-order P-clock-join W05-missing W05-equivalent W05-distinct W05-alias-low W05-same-range W05-different-range W05-unknown G06-need G06-prior G06-wrong G06-supplied G06-missing G06-local G06-local-ok G06-order G06-formal-pair G06-formal-mismatch G06-reused G06-index G06-index-use G06-index-use-bad G06-range G06-range-bad G06-prefix G06-prefix-bad G06-prefix-use G06-forward G06-forward-decl G06-forward-ok G06-default G06-default-ok G06-external G06-unbound G06-defer G06-unknown-late G06-root G06-root-decl G06-forward-index G06-forward-index-ok G06-default-index G06-static-around G06-unknown-index G06-repeated-ok G06-repeated-bad G08-absent G08-present Q04-possible-call Q04-possible-replacement Q04-possible-root Q04-possible-namespace Q04-possible-module Q04-other Q04-other-root Q04-other-namespace Q04-other-proc Q04-other-clock Q04-prior Q04-late Q04-before-restore Q04-restored Q04-direct Q04-direct-ok Q04-shared-call Q04-shared-clock Q06-replace-module Q06-replace-ns Q06-replace-global Q06-replace-named Q06-replace-any Q06-replace-twice Q06-replace-ns-only Q06-replace-other-ns Q06-replace-other-module Q06-replace-other-name Q06-replace-pair Q06-replace-pair-ns Q06-replace-pair-module Q06-replace-literal Q06-replace-same Q06-later-need Q06-later-need-ns Q06-caller Q06-caller-dynamic Q06-caller-unknowns Q06-caller-related Q06-caller-explicit Q06-caller-global Q06-caller-named Q06-caller-namespace Q06-caller-wrong-name Q06-caller-literal Q06-caller-no-clock Q06-caller-replace Q06-caller-restore Q06-caller-clock Q06-caller-same Q08-self Q08-self-A Q08-self-B Q08-before Q08-after Q08-wrong Q08-local Q08-select-after-loop Q08-option Q08-all Q08-later-caller Q08-later-other Q08-other-module Q08-restored Q09-clock Q09-no-clock U03-index U03-index-ok U03-index-use U03-index-use-ok U03-index-late U03-index-static U03-range U03-range-ok U03-range-use U03-range-use-ok U03-range-late U03-range-static U03-param U03-param-ok U03-param-use U03-param-use-ok U03-param-late U03-param-static U03-unknown U03-unknown-ok U03-unknown-use U03-unknown-use-ok U03-unknown-late U03-unknown-static U03-other U03-other-ok U03-other-use U03-other-use-ok U03-other-late U03-other-static U03-symbol U03-symbol-ok U03-symbol-late U03-symbol-both U03-both U03-both-disjoint U03-prefix U03-prefix-ok U03-prefix-sibling U03-prefix-parent U03-prefix-use U03-prefix-use-ok U03-prefix-both U03-prefix-common U03-prefix-reverse U03-prefix-index U03-prefix-index-ok U03-prefix-bound U03-prior U03-prior-mismatch U03-first U03-first-decl U03-multiple U03-unknown-call U03-maybe-replaced U03-level-one U03-default-loop-bad U03-default-loop-ok U03-default-decl-bad U03-default-decl-ok U03-parameter-loop-bad U03-parameter-loop-ok U03-parameter-decl-bad U03-parameter-decl-ok U03-call-loop-bad U03-call-loop-ok U03-call-decl-bad U03-call-decl-ok U03-external-loop-bad U03-external-loop-ok U03-external-decl-bad U03-external-decl-ok U03-forward-loop-bad U03-forward-loop-ok U03-forward-decl-bad U03-forward-decl-ok U03-pair-loop-bad U03-pair-loop-ok U03-pair-decl-bad U03-pair-decl-ok U03-x-digit-loop-bad U03-x-digit-loop-ok U03-x-digit-decl-bad U03-x-digit-decl-ok U05-declare-twice U05-declare-switch U05-declare-recover U05-declare-mix U05-declare-triple U05-declare-unrelated U05-declare-empty U05-loop-twice U05-loop-switch U05-loop-recover U05-loop-mix U05-loop-triple U05-loop-unrelated U05-loop-empty M06-literal-bad M06-entry-bad M06-default-bad M06-rotate-bad M06-declare-bad M06-helper-bad M06-prefix-bad M06-index-bad M06-range-bad M06-name-bad M06-before-bad M06-after-bad M06-param-bad M06-nested-bad M06-literal-ok M06-entry-ok M06-default-ok M06-rotate-ok M06-declare-ok M06-helper-ok M06-prefix-ok M06-index-ok M06-range-ok M06-name-ok M06-before-ok M06-after-ok M06-param-ok M06-nested-ok M06-identity M06-unknown M06-path M06-late |
| 7.9.18(a) | 177 | iMerge | Partial | Restrict literal merge bodies to calls and notes | P32 P54 |
| 7.9.18(b) | 177 | iMerge | Runtime | Notes before calls | — |
| 7.9.18(c) | 177 | iMerge | Runtime | Independent call expansion | — |
| 7.9.18(d) | 177 | iMerge | Partial | Strict level 0 checks pending scans, reads and writes on entry to a merge, including direct recursive calls | P56 P95 P-merge P10 Q04-queue-entry Q04-queue-entry-other Q04-queue-entry-later Q04-queue-clear M04-merge-write M04-merge-read M04-merge-scan M04-merge-apply M04-merge-reset M04-merge-first-apply M04-merge-helper M04-merge-pending-helper M04-merge-remote M04-merge-qualified M04-merge-path M04-merge-later |
| 7.9.18(e) | 177 | iMerge | Runtime | Shared state models | — |
| 7.9.18(f) | 177 | iMerge | Partial | Reject known merged calls returning pending work | P72 P-merge P-badscan Q04-queue-return Q04-queue-return-other Q04-queue-return-restored |
| 7.9.18(g) | 178 | iMerge | Runtime | Combined post-merge model | — |
| 7.9.18(h) | 178 | iMerge | Runtime | Respect reservations during interleaving | — |
| 7.9.18(i) | 178 | iMerge | Runtime | Preserve order per call | — |
| 7.9.18(j) | 178 | iMerge | Runtime | Preserve loop minima | — |
| 7.9.18(k) | 178 | iMerge | Partial | Strict level 0 checks for resets throughout a merged local procedure and its known helpers, including a merged self-call | P71 P-merge Q04-reset Q04-reset-other Q04-reset-restored Q04-reset-shared M05-before M05-after M05-both M05-apply M05-helper M05-helper-late M05-helper-apply M05-qualified M05-sibling M05-namespace M05-outside M05-path M05-remote M05-nested |
| 7.9.19(a) | 178 | iTake | Partial | Require a resource argument. Object class needs binding | P98 P99 P06 P27 |
| 7.9.19(b) | 178 | iTake | Runtime | Reserve instance contents | — |
| 7.9.19(c) | 178 | iTake | Runtime | Protect against merged changes | — |
| 7.9.19(d) | 179 | iTake | Runtime | Protect applied writes from retargeting | — |
| 7.9.19(e) | 179 | iTake | Runtime | Ownership across calls | — |
| 7.9.19(f) | 179 | iTake | Runtime | Persist through flattening | — |
| 7.9.20(a) | 179 | iRelease | Binding | Resolve resource type | — |
| 7.9.20(b) | 179 | iRelease | Runtime | Release nested resources | — |
| 7.9.20(c) | 179 | iRelease | Runtime | Permit merged changes after release | — |
| 7.9.20(d) | 179 | iRelease | Runtime | Permit retargeter changes | — |
| 7.9.20(e) | 179 | iRelease | Runtime | Release visible to caller | — |
| 7.9.20(f) | 179 | iRelease | Runtime | Enforce ownership | — |
| 7.9.21(a) | 180 | iNote | Local | Tolerate malformed note arguments. Accept Tcl substitution and list expansion in level-0 notes in the default parser only | P31 K06-probe-plain K06-probe-literal K06-probe-unknown K06-probe-expr K06-probe-escaped K06-probe-tag K06-probe-braced K06-probe-expand K06-probe-readback K06-multi K06-variable K06-logic K06-nested K06-defer K06-merge K06-follow K06-level-one K06-expr-error K06-malformed K06-outside K06-after K06-list K06-other-list K06-whole-list K06-no-list K06-ordinary K06-vector K06-scope K06-bad-nested K06-keywords K06-mixed-level |
| 7.9.21(b) | 180 | iNote | Runtime | Carry note text to pattern in order | — |
| 7.9.21(c) recommendation | 180 | iNote | Advisory | Detailed comments | — |
| 7.9.21(d) recommendation | 180 | iNote | Advisory | Status milestones | — |
| 7.9.22(a) | 182 | iState | Binding | Restrict state objects to registers and appropriate top ports | — |
| 7.9.22(b) | 182 | iState | Partial | Check explicit state slices including wide indices and equal level-0 argument endpoints. Whole objects need ICL | W04-state W04-state-ok B04-state B04-state-ok H07-state H07-data N11-state-power N11-state-power-ok N11-state-below N11-state-below-ok N11-state-hex N11-state-hex-ok N11-state-bin N11-state-bin-ok N11-state-unknown N11-state-zero N11-state-long N11-state-long-ok U01-state-defaults U01-state-fit U01-state-distinct U01-state-supplied U01-state-explicit U01-state-overridden U01-state-mixed U01-state-direct U01-state-forward U01-state-forward-default U01-state-forward-data U01-state-shadow U01-state-shadow-default U01-state-shadow-later U01-state-same-shadow U01-state-level-one U02-state U02-state-ok U04-state-alias U04-state-same-name U04-state-different U04-state-literal U04-state-reverse U04-state-default U04-state-default-other U04-state-default-outer U04-state-data U04-state-fits M02-state M02-state-rotation M02-state-ok M02-state-rotation-ok M02-alias M02-merge M02-merge-ok M03-state-index M03-state-target M03-state-pair M03-state-same M03-state-index-ok M03-state-target-ok M03-state-pair-ok M03-state-same-ok |
| 7.9.22(c) | 182 | iState | Partial | Accept X digits. State history requires execution | P35 |
| 7.9.22(d) | 182 | iState | Runtime | Default updates both models | — |
| 7.9.22(e) | 182 | iState | Runtime | Last assignment wins | — |
| 7.9.22(f) | 182 | iState | Runtime | Written-value history | — |
| 7.9.22(g) | 182 | iState | Runtime | Read-value history | — |
| 7.9.22(h) | 182 | iState | Runtime | Miscompare history | — |
| 7.9.22(i) | 182 | iState | Runtime | No queued or physical operation | — |

## PDL level 1

[Command specifications and static analysis](../../../src/pdl/pdl_document.cc) check syntax only. See [D14 and D15](ieee1687-review.md#pdl-findings) for the scan-interface grammar required with `-chain`.

| Clause | Page | Subject | Result | Scope or evidence needed | Cases |
|---|---:|---|---|---|---|
| 8.4.1(a) | 185 | iGetReadData | Runtime | Binary result formatting | — |
| 8.4.1(b) | 185 | iGetReadData | Runtime | Hex result formatting | — |
| 8.4.1(c) | 185 | iGetReadData | Runtime | Decimal result formatting | — |
| 8.4.1(d) | 185 | iGetReadData | Runtime | Default binary output | — |
| 8.4.1(e) | 185 | iGetReadData | Runtime | Object-dependent result length | — |
| 8.4.1(f) | 186 | iGetReadData | Binding | Restrict to readable objects | — |
| 8.4.1(g) | 186 | iGetReadData | Binding | Client interface class | — |
| 8.4.1(h) | 186 | iGetReadData | Binding | Validate parallel subchain | — |
| 8.4.1(i) | 186 | iGetReadData | Runtime | First sample within operation | — |
| 8.4.1(j) | 186 | iGetReadData | Runtime | Most recent read per bit | — |
| 8.4.1(k) | 186 | iGetReadData | Runtime | Unread binary bit | — |
| 8.4.1(l) | 186 | iGetReadData | Runtime | Fully unread hex digit | — |
| 8.4.1(m) | 186 | iGetReadData | Runtime | Partially unread hex digit | — |
| 8.4.1(n) | 186 | iGetReadData | Runtime | Decimal with unread bits | — |
| 8.4.2(a) | 187 | iGetMiscompares | Runtime | Miscompare result length | — |
| 8.4.2(b) | 187 | iGetMiscompares | Binding | Restrict to readable objects | — |
| 8.4.2(c) | 187 | iGetMiscompares | Binding | Client interface class | — |
| 8.4.2(d) | 187 | iGetMiscompares | Binding | Validate parallel subchain | — |
| 8.4.2(e) | 187 | iGetMiscompares | Runtime | Latest per-bit comparison and unknowns | — |
| 8.4.2(f) | 187 | iGetMiscompares | Runtime | Binary prefix | — |
| 8.4.2(g) | 187 | iGetMiscompares | Runtime | Hex prefix | — |
| 8.4.2(h) | 187 | iGetMiscompares | Runtime | Default prefixed binary representation | — |
| 8.4.3(a) | 188 | iGetStatus | Runtime | Return per-bit failure count | — |
| 8.4.3(b) | 188 | iGetStatus | Runtime | Read then clear | — |
| 8.4.3(c) | 188 | iGetStatus | Runtime | Increment for failing bits | — |
| 8.4.4(a) | 188 | iSetFail | Runtime | Abort procedure on quit | — |
