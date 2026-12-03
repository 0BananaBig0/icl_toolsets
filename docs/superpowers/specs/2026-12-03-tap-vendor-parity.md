# TAP scheduling against Tessent 2026.2

Use the reference board's results for cross-interface simultaneous writes, joined physical routes and sampled TDO. Derive paths and controls from the ICL so both original and debug-flat models qualify. For chip_top, replay the instruction and the selected SRI route on its actual controls. Verify every requested update, all path lengths, and isolation of functional receivers. Keep symbolic planning available when a concrete proof fails.

Use native CLI pattern sets to group successive PDL files, apply pending operations on close and reset at the next open unless explicitly suppressed. Provide registered setup/end calls for scan-procedure expansion. Implement network cleanup through ordinary selective scan writes with reservations and explicit configuration protected. Keep one ordered generated PDL file that executes all phases. Existing PDL file boundaries retain their meaning.

When a local-reset TDR controls the requested register, use the native source-preserving local-reset artifact as the Tessent workload. Keep the original control/data operations, requested values, comparisons and grouping intact. Store the reference inputs and results. Treat legacy elaboration or missing BSDL as a reference limitation until the actual device description or a matching successful run is found.
