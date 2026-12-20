Module Leaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister payload[2:0] { ScanInSource si; CaptureSource payload; }
 ScanOutPort so { Source payload[0]; }
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }
}
Module Branch {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 LogicSignal leaf_select { sel & inner; }
 Instance leaf Of Leaf {
  InputPort si = si; InputPort sel = leaf_select; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 ScanMux b SelectedBy inner { 1'b0: si; 1'b1: leaf.so; }
 ScanRegister inner { ScanInSource b; CaptureSource inner; ResetValue 1'b0; }
 ScanOutPort so { Source inner; }
 ScanInterface local {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
  DefaultLoadValue 1'b0;
 }
}
Module Chain {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 Instance child Of Branch {
  InputPort si = si; InputPort sel = outer; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 ScanMux a SelectedBy outer { 1'b0: si; 1'b1: child.so; }
 ScanRegister outer { ScanInSource a; CaptureSource outer; ResetValue 1'b0; }
 ScanOutPort so { Source outer; }
 ScanInterface client {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
  DefaultLoadValue 1'b0;
 }
}
