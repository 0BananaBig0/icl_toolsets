# Local-reset rewrite fixtures

Self-constructed from the user's transitive-reset requirement. `root` releases
`branch.release`, which releases both leaf registers. `gate` controls access
only and must not be inserted into the reset-only PDL artifact. Original
procedure text and ordered multi-file execution must survive rewriting.

`parallel.icl` shares `Leaf` and checks independent reset signals of opposite
polarity grouped under one apply. `vendor.icl` shares `Leaf`/`ResetStage` and
adds an explicit AccessLink/BSDL interface and a TRST reset binding. The
reset sources use DataMux gating and ToResetPort forwarding across hierarchy.
`vendor.pdl` exercises a preserved procedure call through that interface.

`parallel.icl` retains its initially blocked selectors and uses real global-reset
mux inputs. Both branches assert reset during global assertion. Normal operations
select the global branch after releasing the selectors. This standalone fixture
has no TRST function; the separate TRST assertion selection rule is not exercised.

The separate `oracle_cases.json` runs through `tests/tessent_oracle.py` in
comparison mode: our generator consumes the source PDL, while Tessent consumes
the generated `local_reset.pdl`. Tessent 2026.2 accepted the explicit TAP case
on 2026-10-27. Those independent-source traces differed under the historical
strict policy. On 2026-10-28, the flat generator output was re-exported by Tessent
with matching ordered apply groups and certified as
`tests/golden/tessent_roundtrip/transitive_releases-forward`. The Tessent 2026.2 rerun with the explicit reset releases exported
`tessent-released.pdl`. The original PDL failed with local reset asserted.
The CLI regression checks the exact source rewrite, source and flat output
idempotency, and physical replay of the Tessent export on both ICL forms.

`alternatives.icl` reuses `Leaf` from `nested.icl` and has two OR-combined reset
release paths. Resource regressions take one path (with/without a prior applied
write or state assumption), require the other path, verify release/blocked
behavior and replay the rewrite. A self-constructed 40-control variant in the
same test script leaves exactly one unreserved release path. These are local
regression fixtures; no new Tessent qualification is claimed.
