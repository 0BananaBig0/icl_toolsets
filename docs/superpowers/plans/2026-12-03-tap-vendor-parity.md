# TAP vendor parity implementation and verification

1. Reproduce the full-chip timeout and separate-lane simultaneous-write disagreement. Probe the read-only control, unequal clock timings, extended returns and legacy bindings.
2. Cover each accepted and rejected topology with public regressions before changing the corresponding binder, replay and scheduling paths. Verify Hierarchical and flat ICL, generated PDL, local resets and modeled observations.
3. Test named pattern-set boundaries, implicit apply, setup/end registration, reserved-state carry, reset cleanup and ordinary input files. Use real scheduler state and its reservation rules.
4. Run native reset-released PDL on Tessent and compare its remaining SIB/TDR configuration and observations. Qualify the full-chip and board outputs on Tessent. Preserve logs for genuine missing references.
5. Run the focused and broader dynamic/static regressions and independent reviews. Update the tracker with the tested scope and actual external limitations, then commit and push.

## Raw TAP scans in STIL

1. Extend the inserted-TAP board regression to export the archived six-scan raw program on shared and separate TCK. Match the equivalent register program's waveforms and check binary input, one scan per apply, cared TDO failure and output preservation.
2. Pass the existing physical TAP replay vectors through the raw apply result. Append them after the exact scan and route checks succeed. Keep ordinary apply handling and the existing raw PDL serialization.
3. Verify source, flat and generated replay and compare decoded pin sequences with the Tessent archive. Run the dynamic and static checks without coverage, review the patch independently and update the guide.
