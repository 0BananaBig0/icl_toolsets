Module ThreeWayLeaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister value[7:0] { ScanInSource si; CaptureSource value; ResetValue 8'b0; }
 ScanOutPort so { Source value[0]; Enable sel; }
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }
}
Module Top {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 Instance a Of ThreeWayLeaf {
  InputPort si = si; InputPort sel = mode[1]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance b Of ThreeWayLeaf {
  InputPort si = si; InputPort sel = mode[2]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance bypass Of ThreeWayBypass { InputPort si = si; InputPort sel = mode[0]; }
 OneHotScanGroup route { Port a.so; Port bypass.so; Port b.so; }
 ScanRegister mode[2:0] { ScanInSource route; CaptureSource mode; ResetValue 3'b001; }
 ScanOutPort so { Source mode[0]; }
 ScanInterface client {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
  DefaultLoadValue 1'b0;
 }
}

Module ThreeWayBypass { ScanInPort si; SelectPort sel; ScanOutPort so { Source si; Enable sel; } }
