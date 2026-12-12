Module MidLeaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister value[2:0] { ScanInSource si; CaptureSource value; ResetValue 3'b0; }
 ScanOutPort so { Source value[0]; Enable sel; }
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }
}
Module EndLeaf {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister value[3:0] { ScanInSource si; CaptureSource value; ResetValue 4'b0; }
 ScanOutPort so { Source value[0]; Enable sel; }
 ScanInterface local { Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset; }
}
Module ReturnTap {
 ScanInPort si; SelectPort sel;
 ScanOutPort so { Source si; Enable sel; }
}
Module Top {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se;
 UpdateEnPort ue; TCKPort tck; ResetPort reset;
 ScanRegister head[1:0] { ScanInSource si; CaptureSource head; ResetValue 2'b0; }
 Instance a Of MidLeaf {
  InputPort si = head[0]; InputPort sel = ~mode[0]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance b Of EndLeaf {
  InputPort si = a.so; InputPort sel = mode[2]; InputPort ce = ce;
  InputPort se = se; InputPort ue = ue; InputPort tck = tck; InputPort reset = reset;
 }
 Instance bypass Of ReturnTap { InputPort si = head[0]; InputPort sel = mode[0]; }
 Instance mid Of ReturnTap { InputPort si = a.so; InputPort sel = mode[1]; }
 OneHotScanGroup leaves { Port mid.so; Port b.so; }
 OneHotScanGroup route { Port leaves; Port bypass.so; }
 ScanRegister mode[2:0] { ScanInSource route; CaptureSource mode; ResetValue 3'b001; }
 ScanOutPort so { Source mode[0]; }
 ScanInterface client {
  Port si; Port so; Port sel; Port ce; Port se; Port ue; Port tck; Port reset;
 }
}
