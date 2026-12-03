# Per-file Tessent Child-Block Skipping Implementation Plan

> **For agentic workers:** Use superpowers:executing-plans to implement inline and obtain independent final review. Steps use checkboxes for progress.

**Goal**  Add `--skip_child_blocks FILE...`, `--skip_child_block FILE...` and `--skip FILE...` to `icl-pattern-generation`.

**Architecture**  The CLI resolves selected paths against the ordered `--icl` list and passes the per-file choice to `pattern::Design::AddIcl`. An opt-in shared parser setting recognizes the Tessent boundary at the existing top-level comment action.

**Tech stack**  C++17, Flex/Bison, the existing native design test and Python generator CLI suite.

**Spec**  [Per-file Tessent child-block skipping](../specs/2026-12-02-skip-child-block-design.md).

## Implementation and verification

- [x] Extend `tests/src/pattern_design_test.cc` and `tests/src/test_icl_pattern_generation_main.py`. Verify that the five-file read order controls overrides even when the selection is reversed. Check that the retained parent binds an independently supplied child, unselected files still load their child section, and marked files without a marker load normally. Cover a top-level marker on a CRLF line, marker lookalikes, a malformed omitted suffix, a malformed retained prefix, both option spellings, repeated selections and invalid selections. Run the focused tests before product edits and confirm the feature-specific failures.
- [x] In `src/pattern/icl_pattern_generation_main.cc`, parse both option spellings into one selection set, validate membership and use existing input order for calls to `Design::AddIcl`. In `src/pattern/pattern_design.{h,cc}` and `src/icl/icl_semantics.{h,cc}`, pass the opt-in mode into the ICL driver using a default that preserves existing callers. In `src/icl/icl_driver.{h,cc}` and `src/icl/icl_parser.yy`, recognize the exact pragma in the existing top-level comment action. Update CLI help and the README options table.
- [x] Rebuild and run native design tests and the focused CLI tests for both generator variants. Run shared ICL grammar, formatter and LSP checks, and the dynamic/static generator regression. Verify format, C++17 and the source archive build with generated parser sources. Use a representative marked Tessent fixture to verify the retained definition boundary. Summarize checks and any environment limits.
- [x] Request one independent review of the implementation and tests. Resolve findings within the approved scope and rerun affected checks before reporting.

## Verification record

- The new CLI cases fail against the baseline with an unknown option and pass with both rebuilt variants.
- Native design, formatter CLI, LSP, syntax metamorphic, identifier-context, golden and grammar checks pass. The grammar check reached 334/334 parser productions and 119/119 scanner rules.
- Each generator variant ran 98 suite commands and 1,657 unittest methods. The dynamic 1,024-bit ordinary-read timing subcase exceeded its 10-second limit during the concurrent run. The complete 18-method suite passed in isolation, with the two timed producers at 4.306 and 3.880 seconds.
- The extracted source archive builds with Bison and Flex disabled and passes the native design and focused CLI tests. A 13,495-byte Tessent-produced corpus fixture contributes one module on an ordinary read and zero with skip enabled.
- Independent review reported zero findings and passed 22 additional CLI probes across the two generator builds.
