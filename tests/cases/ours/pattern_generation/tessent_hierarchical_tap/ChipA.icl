Module ChipA {
  ScanInPort TDIA; ScanOutPort TDOA; TMSPort TMSA; TCKPort TCKA; TRSTPort TRSTA;
  Instance a Of TapCell { InputPort reset = TRSTA; }
  AccessLink tapA Of STD_1149_1_2001 {
    BSDLEntity ProbeA;
    IJTAG_ON { ScanInterface { a.client; } }
    IJTAG_OFF { ScanInterface { a.client; } }
  }
}
