Module TapCell {
 Parameter W = 4;
 ScanInPort si; ScanOutPort so { Source value[0]; }
 SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
 UpdateEnPort update; TCKPort clock;
 ResetPort reset { ActivePolarity 0; }
 ScanRegister value[$W-1:0] { ScanInSource si; ResetValue 0; }
 DataOutPort q[$W-1:0] { Source value; }
 ScanInterface client {
  Port si; Port so; Port select; Port capture; Port shift; Port update;
  Port clock;
 }
}
Module MultiTapTop {
 TRSTPort TRST0;
 Instance c0 Of TapCell { Parameter W = 4; InputPort reset = TRST0; }
 AccessLink tap0 Of STD_1149_1_2001 {
  BSDLEntity Probe0;
  IJTAG_ON { ScanInterface { c0.client; } }
  IJTAG_OFF { ScanInterface { c0.client; } }
 }
}
