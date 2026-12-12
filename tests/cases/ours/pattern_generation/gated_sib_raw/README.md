# Gated SIB and one-hot root scans

In `model.icl`, the held SIB update bit selects an eight-bit child. The
closed route shifts one bit and the open route shifts nine. Opening and
closing use the selection before update. The bypassed child must retain
its storage.

Use `source.pdl` to test `-stable`. Tessent Shell 2026.2 drops the flag and
adds a comparison of `open` in the export. The strict forward comparison
fails and the reverse passes. Use `roundtrip.pdl` to request the comparison
of `open` and the retained child value explicitly without `-stable`.

The one-hot fixtures exercise a [single child](../../../../../docs/src/pattern/pattern-retargeting-references.md#raw-scans-through-a-one-hot-return),
[three alternatives](../../../../../docs/src/pattern/pattern-retargeting-references.md#three-way-one-hot-return)
and [nested returns](../../../../../docs/src/pattern/pattern-retargeting-references.md#nested-one-hot-returns).
The project-authored `midpoint.icl` and `midpoint.pdl` use the repository's
[MIT license](../../../../../LICENSE). They exercise the nested selection
rule of IEEE 1687-2014 §6.4.14 with shared serial storage and unequal lengths.
See the [midpoint comparison](../../../../../docs/src/pattern/pattern-retargeting-references.md#shared-midpoint-comparison)
for native and Tessent replay.
