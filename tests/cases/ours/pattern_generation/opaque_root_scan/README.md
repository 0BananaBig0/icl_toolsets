# Opaque root scan-interface probes

These fixtures exercise IEEE 1687-2014 §6.4.5, 6.4.6.2, 6.4.16 and 7.9.12.
In `model.icl` the unsourced `ScanOutPort` hides the storage. Its captured
data stays unknown. `DefaultLoadValue` establishes an eight-bit reset fill.
The cases cover stable payloads, explicit lengths after a non-stable scan,
grouped binary values and scans without an implicit reset.

Use `cases.json` for the opaque inputs and `visible_cases.json` for the
control with an explicit `ScanRegister`. Tessent 2026.2 exports
`visible_stable.pdl` and reports an unconfigured scan path on all three
opaque cases. It ignores `-stable` in this context. Compare the
[counted TCK waits](../../../../../docs/src/pattern/pattern-retargeting-references.md#counted-waits-on-opaque-roots)
separately using the visible export and the native readback checks.
