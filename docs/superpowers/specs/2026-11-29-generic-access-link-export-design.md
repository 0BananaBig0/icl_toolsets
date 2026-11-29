# Generic AccessLink source round-trip (Task232)

Advance original items 11 and 12 by preserving opaque generic controller
declarations through native flat ICL export. Standard IEEE 1149.1 AccessLinks
retain their existing serialization boundary. No controller behavior, device
transport, observation data or new PDL capability is inferred from opaque text.

IEEE 1687-2014 clause 6.4.17, printed pages 133–135 / PDF pages 147–149,
defines generic payloads without assigning their controller semantics. The
checked standard identity and extracted pages are retained in
`build/generic-access-link-export-20261129/`. The current parser represents a
generic link as an AstStatement and standard TAP links as AstBlocks. The native
binder already rejects generic controllers at every hierarchy level; retain
that behavior for both original and flat input.

Approaches: interpreting generic contents would invent semantics; copying each
payload into every elaborated instance would multiply large source bodies.
Instead, retain an index from each generic AST node to its shared parsed
document. Reuse existing source spans and token positions, replacing only the
declaration's name with its flat name. Preserve every opaque payload byte,
controller identifier and header comment. Repeated instances share the source
document, and the index survives logical-scope restoration without searching
all scopes or retaining an incorrect synthetic module document.

The index belongs to Netlist and uses existing shared ParsedDocument ownership.
It is rebuilt when flat ICL is parsed; no origin-metadata version or payload
encoding is added. Export costs O(output bytes) plus logarithmic document-token
and index lookups. Retained payload storage follows unique source documents,
not instance count. Existing object, depth, width and metadata limits remain.

Use the existing native flatten suite for hand-written empty/comment/quoted/
nested/keyword payloads, separate source documents, repeated instance names,
copy/lifetime checks and three chained canonical rounds. Confirm original and
flat generic controllers still reject native binding. Add exact payload checks
for 1 MiB and 4 MiB single links and 128 instances with a 4 KiB payload. Measure
the full normal and sanitizer native suites three times each; no new test CLI
mode or benchmark executable is needed. Six additional full-corpus normal/SAN
processes provide bounded default-model measurements, using the existing
500 ms allocator-release profile for sanitizer corpus runs while preserving
default quarantines, redzones, leak detection and UBSAN. The default-profile
597,344 KiB miss is retained separately. All 12 qualified processes must
meet 10 seconds and 512 MiB; this is not a global speedup claim.

Update the existing audit unit fixture to require generic canonical success
while retaining a separate unsupported standard TAP declaration. Move only
actually qualified generic-only corpus keys from unsupported to required.
Unchanged canonical models, standard boundaries and original elaboration
failures remain visible. Do not close the entire broad inventory item.

Selected files: pattern_netlist.h/.cc, pattern_flatten.cc, the existing native
flatten test, existing audit unit test and acceptance registry, current audit guide and tracker/spec/
plan: ten package members. Record 4,136 inputs, six changed inputs and 4,130
unaffected inputs, and all 48 existing products. Run full make check with the
pinned ANTLR reference, 15 default-leak SAN native suites, relevant audit tests,
12 C++ quality checks, source archive build/install and exact packaging.

Parent master: de5d862e9e70df5d2ebb24011088ea677f36bd76. Standing question
opt-out and implementation/integration authorization apply. Execute inline,
with one fresh whole-branch review and one blocking RED-to-GREEN repair wave
if required. Preserve all 117 stashes, foreign worktree files and sibling state;
merge, push and retire this task branch. No inherited review findings remain;
the broader original items stay open and coverage item 1 remains excluded.
