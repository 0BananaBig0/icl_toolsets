// SPDX-License-Identifier: MIT
// Self-constructed TAP with a three-bit IR and the ProbeA example ID word.
Module StateMachine {
  TCKPort ck;
  TMSPort ms;
  ToIRSelectPort mode;
  ToResetPort reset;
}

Module Plain {
  TCKPort ck;
  TMSPort ms;
  ScanInPort si;
  ScanOutPort so { Source route; }
  ScanInterface client { Port ck; Port ms; Port si; Port so; }
  ToResetPort reset_out;
  ToCaptureEnPort capture;
  ToShiftEnPort shift;
  ToUpdateEnPort update;
  Instance control Of StateMachine {
    InputPort ck = ck;
    InputPort ms = ms;
  }
  Enum Commands {
    IDCODE = 3'b010;
    BYPASS = 3'b111;
  }
  ScanRegister command[2:0] {
    ScanInSource si;
    CaptureSource 3'b001;
    ResetValue 3'b010;
    RefEnum Commands;
  }
  ScanRegister identity[31:0] { ScanInSource si; CaptureSource 32'h10000003; }
  ScanRegister short_path { ScanInSource si; CaptureSource 1'b0; }
  ScanMux route SelectedBy control.mode {
    1'b1 : command[0];
    1'b0 : data;
  }
  ScanMux data SelectedBy command {
    3'b010 : identity[0];
    3'b111 : short_path;
    3'bxxx : short_path;
  }
}
