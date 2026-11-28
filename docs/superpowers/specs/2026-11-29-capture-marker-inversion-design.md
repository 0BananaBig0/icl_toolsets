# Preserve capture markers during inversion (Task231)

Close Task152's missing-capture sentinel finding. The current private
InvertBits maps every non-x character other than 1 to 1 under inversion, so an
internal missing-bit marker ? can become data before the existing raw-TAP
completeness check. Current supported capture routes supply all bits; do not
claim a new supported PDL failure or accept ? as a PDL numeric literal.

Move the existing helper into pattern_values.h as a small inline value utility
used by the same 22 production call sites. Preserve its old body first and run
the existing native scheduler suite to establish a behavior-preserving move.
Then add a direct native value test with hand-written input/output pairs:
01x? -> 10x?, ?x -> ?x and empty -> empty under inversion; disabled inversion is
identity. Observe the marker case fail against the old body. Change inversion
to complement only 0/1, preserving unknown and missing markers. The actual
production caller and the unit test use the same helper; no test hook, copied
production fragment or malformed Netlist is needed. Existing completeness
checks then retain the ? needed to reject incomplete observations.

Approaches: a local pre-inversion check is small but requires artificial private
capture corruption to exercise an otherwise unreachable current state. Reusing
the existing helper as an inline value utility permits a direct regression and
also preserves markers in the other native raw-return paths. Keep it inline
to retain the existing hot-path shape. Time is O(word width); owned-string
storage and all widths/limits remain unchanged. Input words can reach the
existing limit of 1,048,576 bits. No new API options, dependency, clock/edge behavior or
topology support is introduced. TAP capture data and missing data remain
distinct; existing BSDL fixtures determine actual widths and serial order.

Change only pattern_values.h, the helper removal from pattern_scheduler.cc,
the existing pattern_symbolic_test.cc and tracker/spec/plan (six package
members). Preserve 4,136 input identities with 4,133 unaffected inputs. Rebuild
affected normal/static/SAN products and record all 48 product identities.
Run full make check with the already pinned reference/runtime configured,
15 default-leak SAN native suites and affected full SAN CLI modules, relevant
C++ quality, source build/install and packaging. Run two three-repeat existing
raw-history benchmark grids (normal/static current, real old parent control):
114 actual processes, unchanged 180s driver timeout and 10s/512MiB qualification
bounds. Retain outputs and metrics; claim no global speedup. Original benchmark
omits the opaque parent row; do not present that case as a matched old/new pair.

Parent master 19760be42e023d8bf8637fedc5820ed3dbd8ff90; branch
codex/capture-marker-inversion. Standing question opt-out, inline and merge/push
authorization apply. One fresh whole-branch review, one blocking test-first
repair wave if needed, no rereview. One inherited finding is a candidate
closure; zero remain before new review findings. Preserve 117 stashes and sibling
state, archive only owned state, and retire the completed branch. Broader
original inventory stays open; coverage item1 remains excluded.
