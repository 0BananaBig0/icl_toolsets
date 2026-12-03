Module ChipB {
  ScanInPort TDIB; ScanOutPort TDOB; TMSPort TMSB; TCKPort TCKB; TRSTPort TRSTB;
  Instance a Of TapCell { InputPort reset = TRSTB; }
  AccessLink tapA Of STD_1149_1_2001 {
    BSDLEntity ProbeB;
    IJTAG_ON { ScanInterface { a.client; } }
    IJTAG_OFF { ScanInterface { a.client; } }
  }
}
