Module TimedTaps {
  TCKPort ckA;
  TMSPort msA;
  TRSTPort rsA;
  ScanInPort diA;
  ScanOutPort soA { Source tapA.tdo; }
  Instance tapA Of chip_top_rtl1_tessent_tap_main {
    InputPort tck = ckA;
    InputPort tms = msA;
    InputPort trst = rsA;
    InputPort tdi = diA;
    InputPort host_1_from_so = tdrA.so;
    InputPort host_bscan_from_so = 1'b0;
  }
  Instance tdrA Of TimedTdr {
    InputPort si = diA;
    InputPort ck = ckA;
    InputPort reset = rsA;
    InputPort sel = tapA.host_1_to_sel;
    InputPort capture = tapA.capture_dr_en;
    InputPort shift = tapA.shift_dr_en;
    InputPort update = tapA.update_dr_en;
  }
  ScanInterface ifA { Port ckA; Port msA; Port rsA; Port diA; Port soA; }
  TCKPort ckB;
  TMSPort msB;
  TRSTPort rsB;
  ScanInPort diB;
  ScanOutPort soB { Source tapB.tdo; }
  Instance tapB Of chip_top_rtl1_tessent_tap_main {
    InputPort tck = ckB;
    InputPort tms = msB;
    InputPort trst = rsB;
    InputPort tdi = diB;
    InputPort host_1_from_so = tdrB.so;
    InputPort host_bscan_from_so = 1'b0;
  }
  Instance tdrB Of TimedTdr {
    InputPort si = diB;
    InputPort ck = ckB;
    InputPort reset = rsB;
    InputPort sel = tapB.host_1_to_sel;
    InputPort capture = tapB.capture_dr_en;
    InputPort shift = tapB.shift_dr_en;
    InputPort update = tapB.update_dr_en;
  }
  ScanInterface ifB { Port ckB; Port msB; Port rsB; Port diB; Port soB; }
}
Module TimedTdr {
  ScanInPort si;
  TCKPort ck;
  ResetPort reset { ActivePolarity 0; }
  SelectPort sel;
  CaptureEnPort capture;
  ShiftEnPort shift;
  UpdateEnPort update;
  ScanRegister value[3:0] { ScanInSource si; CaptureSource value; ResetValue 4'b0000; }
  ScanOutPort so { Source value[0]; }
  ScanInterface client {
    Port si; Port so; Port ck; Port reset; Port sel;
    Port capture; Port shift; Port update;
  }
}
