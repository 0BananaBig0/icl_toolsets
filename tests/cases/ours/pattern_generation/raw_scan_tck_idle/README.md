# TCK idle between modeled raw scans

A nested static root chain retains controlling fill and register values across
explicit TCK waits. Raw scans and ordinary accesses use the same idle
engine. For the reset and clock requirements of fixed opaque children, see
[the idle wait example](../../../../../docs/src/pattern/pattern-generation.md#wait-between-scans-of-fixed-opaque-children).
