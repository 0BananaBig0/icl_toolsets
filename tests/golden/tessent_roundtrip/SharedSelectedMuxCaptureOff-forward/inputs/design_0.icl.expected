Module Chains {
 ScanInPort si; SelectPort sel; SelectPort second; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister a[3:0] {ScanInSource si; CaptureSource a; ResetValue 0;}
 ScanRegister b[3:0] {ScanInSource a[0]; CaptureSource b; ResetValue 0;}
 ScanOutPort oa {Source a[0];}
 ScanMux route SelectedBy a[0] {1'b0: a[0]; 1'b1: b[0];}
 ScanOutPort ob {Source route;}
 ScanInterface longPath {Port si; Port ob; Port sel; Port ce; Port se; Port ue; Port ck;}
 ScanInterface shortPath {Port si; Port oa; Port second; Port ce; Port se; Port ue; Port ck;}
}
