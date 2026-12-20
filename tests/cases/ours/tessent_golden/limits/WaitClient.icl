Module Chains {
 ScanInPort si; ScanOutPort so { Source r[0]; }
 ScanRegister r[3:0] {ScanInSource si; CaptureSource r; ResetValue 0;}
 SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanInterface client { Port si; Port so; Port ck; Port sel; Port ce; Port se; Port ue; }
 DataInPort p[3:0]; DataOutPort q[3:0] {Source p;}
}
