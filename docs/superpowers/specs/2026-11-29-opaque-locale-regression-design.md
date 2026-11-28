# Opaque history custom-locale regression (Task229)

Close Task228's missing custom-facet test. Production parsing already uses the
current locale correctly; preserve every production byte and dependency. Extend
the existing native opaque suite with a temporary ctype<char> table that marks
@ as whitespace. A note containing @ separators must parse client/child.local
and the literal0b10xx0011 mask. Keep the table alive through locale use and
restore both the C++ global locale and the independently saved C locale on
every exit,including assertion failure.

Approaches: another ASCII whitespace case cannot detect the reported gap;
changing correct production logic or adding a public test hook is unnecessary.
Use the native parser API and a temporary test-only locale with scoped cleanup.
Use existing ordinary model construction and exact hand-derived IDs/mask.

Prove the test matters with one private producer copy pinned to classic locale:
old native harness must pass, strengthened harness must fail on the new custom
whitespace assertion. Current real producer with strengthened harness must pass
full normal/default-leak SAN opaque suites. Do not describe this as an existing
production failure. Archive private controls and remove their sources before
packaging. One native test file and tracker/spec/plan only;4package members,
4,136inputs/4,135unchanged,48products with only two test binaries rebuilt.

Retain Task228's fresh full/SAN CLI/native/source-build and reference evidence
by exact4,135unchanged inputs/46unchanged products; no fresh full-project or
source-build claim. Run affected C++ quality and source packaging. Parent master
864b32bdd1292a50bdcf80b48ceee6c2fde7f858; branch codex/opaque-locale-regression.
Standing question opt-out,inline and integration authorization apply. One fresh
whole-branch review,one blocking repair wave if needed,no rereview. Two inherited
notes minus one candidate leaves one before review. Preserve117stashes,sibling
state and detached reusable worktree; merge/push/retire the completed branch.
Broader original inventory stays open; coverage item1 remains excluded.
