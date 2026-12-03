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
    InputPort host_1_from_so = 1'b0;
    InputPort host_bscan_from_so = 1'b0;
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
    InputPort host_1_from_so = 1'b0;
    InputPort host_bscan_from_so = 1'b0;
  }
  ScanInterface ifB { Port ckB; Port msB; Port rsB; Port diB; Port soB; }
}
