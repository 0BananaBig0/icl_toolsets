Module NestedRawLeaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister value[7:0] { ScanInSource si; CaptureSource value; ResetValue 8'b0; }
 ScanOutPort so { Source value[0]; Enable sel; }
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }
}
Module NestedRawReturns {
 ScanInPort a_in;
 ScanInPort b_in;
 OneHotScanGroup leaves { Port a_in; Port b_in; }
 ScanOutPort so { Source leaves; }
}
Module Top {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 Instance a Of NestedRawLeaf {
  InputPort si = si; InputPort sel = mode[1]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance b Of NestedRawLeaf {
  InputPort si = si; InputPort sel = mode[2]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance bypass Of NestedRawBypass { InputPort si = si; InputPort sel = mode[0]; }
 Instance branches Of NestedRawReturns { InputPort a_in = a.so; InputPort b_in = b.so; }
 OneHotScanGroup route { Port branches.so; Port bypass.so; }
 ScanRegister mode[2:0] { ScanInSource route; CaptureSource mode; ResetValue 3'b001; }
 ScanOutPort so { Source mode[0]; }
 ScanInterface client {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
  DefaultLoadValue 1'b0;
 }
}

Module NestedRawBypass { ScanInPort si; SelectPort sel; ScanOutPort so { Source si; Enable sel; } }
