# Cascaded Tessent TAP replay

The reference board exposes A.TDO at the tester and forwards it directly to B.TDI. Selecting the return after A shifts one device. Selecting the return after B shifts both devices, from the common tester input through A and B. Each device samples its ingress before either device advances on the rising edge. Its stored register ownership ends at its own ingress.

Use the board's declared scalar pins, TAP interfaces and two BSDL-derived controllers to establish this topology. Reconstruct it when loading the debug flat ICL. Generate logical writes using an accessible instruction at each participating device, preserve an upstream instrument's stored value when scanning through it, and accept the explicit upstream BOUNDARY word in the Tessent procedure. Execute raw scans with the full shift length for the named return. Check actual TDO, final writes, reset and reservations before publishing results.

The held-instruction diagnostic requires proof that the fixed IR bits exclude every opcode that could expose a required instrument access. Retain the solver path when the proof is incomplete. The comparison for this work uses PDL and the existing native pin interface.
