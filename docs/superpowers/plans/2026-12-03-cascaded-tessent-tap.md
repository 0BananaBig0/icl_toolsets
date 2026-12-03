# Cascaded Tessent TAP implementation plan

1. Reproduce the rejected midpoint board, vendor procedure and held-instruction case. Use the archived Tessent PDL and STIL to establish scan order, capture values and independent clock behavior.
2. Bind the verified predecessor connection, limit local ownership at each TAP ingress, and sample the predecessor TDO on the same pre-edge snapshot for both IR and DR.
3. Construct a joined route for the downstream return. Reuse the existing concrete cycle replay for named raw operations and for logical scan preparation. Preserve upstream values and apply goals and validate the selected route on each participating device.
4. Diagnose a reserved instruction only when its fixed bits demonstrably exclude the requested access. Test an available alternative opcode and reservation release.
5. Run original, flattened and generated replay, dynamic and static checks, a vendor reverse comparison, and independent review. Record supported and unresolved cases in the existing tracker.
