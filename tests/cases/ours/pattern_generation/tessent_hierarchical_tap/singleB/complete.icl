//-------------------------------------------------
//  File created by: Tessent Shell
//          Version: 2026.2
//       Created on: Thu Dec  3 10:32:22 CST 2026
//-------------------------------------------------


Module ChipB {
   // ICL module read from source on or near line 1 of file '../ChipB.icl'
   ScanInPort TDIB;
   ScanOutPort TDOB {
      Source tapA.tdo;
   }
   TMSPort TMSB;
   TCKPort TCKB;
   TRSTPort TRSTB;
   /*
   AccessLink tapA Of STD_1149_1_2001 {
      BSDLEntity ProbeB;
      IJTAG_ON {
         ScanInterface {
            a.client;
         }
      }
      IJTAG_OFF {
         ScanInterface {
            a.client;
         }
      }
   }
   */
   Attribute bsdl_file = "../ProbeB.bsdl";
   ScanMux tessent_access_link_mux0 SelectedBy tapA.IJTAG_ON_select,
       tapA.IJTAG_OFF_select {
      2'bx1 : tapA.IJTAG_OFF_to_scan_in;
      2'b1x : tapA.IJTAG_ON_to_scan_in;
   }
   Instance a Of TapCell {
      InputPort reset = TRSTB;
      InputPort si = tessent_access_link_mux0;
   }
   Instance tapA Of ProbeB_bsdl_tap {
      InputPort tdi = TDIB;
      InputPort tms = TMSB;
      InputPort tck = TCKB;
      InputPort trst = TRSTB;
      InputPort IJTAG_ON_from_scan_out = a.so;
      InputPort IJTAG_OFF_from_scan_out = a.so;
   }
}

// instanced as ChipB.a
Module TapCell {
   // ICL module read from source on or near line 2 of file '../leaf.icl'
   ScanInPort si;
   ScanOutPort so {
      Source value[0];
   }
   SelectPort select;
   CaptureEnPort capture;
   ShiftEnPort shift;
   UpdateEnPort update;
   TCKPort clock;
   ResetPort reset {
      ActivePolarity 0;
   }
   ScanInterface client {
      Port si;
      Port so;
      Port select;
      Port capture;
      Port shift;
      Port update;
      Port clock;
   }
   ScanRegister value[3:0] {
      ScanInSource si;
      ResetValue 4'b0000;
   }
}

// instanced as ChipB.tapA
Module ProbeB_bsdl_tap {
   TCKPort tck;
   TMSPort tms;
   TRSTPort trst;
   ScanInPort tdi;
   ScanOutPort tdo {
      Source IRMux;
   }
   ToResetPort testLogicReset {
      ActivePolarity 1;
      Source fsm.tlr;
   }
   ToResetPort testLogicResetInv {
      ActivePolarity 0;
      Source ~fsm.tlr;
   }
   ToCaptureEnPort IJTAG_ON_capture_en;
   ToShiftEnPort IJTAG_ON_shift_en;
   ToUpdateEnPort IJTAG_ON_update_en;
   ToSelectPort IJTAG_ON_select {
      Source IJTAG_ON_logic_signal;
   }
   ToResetPort IJTAG_ON_reset_inv {
      ActivePolarity 0;
   }
   ScanInPort IJTAG_ON_from_scan_out;
   ScanOutPort IJTAG_ON_to_scan_in {
      Source tdi;
   }
   ToCaptureEnPort IJTAG_OFF_capture_en;
   ToShiftEnPort IJTAG_OFF_shift_en;
   ToUpdateEnPort IJTAG_OFF_update_en;
   ToSelectPort IJTAG_OFF_select {
      Source IJTAG_OFF_logic_signal;
   }
   ToResetPort IJTAG_OFF_reset_inv {
      ActivePolarity 0;
   }
   ScanInPort IJTAG_OFF_from_scan_out;
   ScanOutPort IJTAG_OFF_to_scan_in {
      Source tdi;
   }
   ScanInterface Client {
      Port tdi;
      Port tdo;
      Port trst;
      Port tms;
      Port tck;
   }
   ScanInterface IJTAG_ON {
      Port IJTAG_ON_capture_en;
      Port IJTAG_ON_shift_en;
      Port IJTAG_ON_update_en;
      Port IJTAG_ON_select;
      Port IJTAG_ON_from_scan_out;
      Port IJTAG_ON_to_scan_in;
      Port IJTAG_ON_reset_inv;
   }
   ScanInterface IJTAG_OFF {
      Port IJTAG_OFF_capture_en;
      Port IJTAG_OFF_shift_en;
      Port IJTAG_OFF_update_en;
      Port IJTAG_OFF_select;
      Port IJTAG_OFF_from_scan_out;
      Port IJTAG_OFF_to_scan_in;
      Port IJTAG_OFF_reset_inv;
   }
   Attribute tessent_instruction_reg = "INSTRUCTION";
   Attribute tessent_bypass_reg = "BYPASS";
   Attribute tessent_boundary_scan_reg = "BOUNDARY";
   Attribute tessent_device_id_reg = "DEVICE_ID";
   Attribute tessent_instrument_type = "mentor::jtag_bscan";
   Attribute tessent_instrument_subtype = "tap";
   Attribute tessent_signature = "0ac82c6ad94978cc8b0c3989fe9ff662";
   Enum INSTRUCTION_OPCODES {
      BYPASS = 4'b1111;
      IJTAG_OFF = 4'b0100;
      IDCODE = 4'b0010;
      SAMPLE = 4'b0001;
      IJTAG_ON = 4'b0011;
      EXTEST = 4'b0000;
   }
   ScanRegister INSTRUCTION[3:0] {
      ScanInSource tdi;
      CaptureSource 4'b0001;
      ResetValue 4'b0010;
      RefEnum INSTRUCTION_OPCODES;
   }
   ScanRegister DEVICE_ID[31:0] {
      ScanInSource tdi;
      CaptureSource 32'b00010000000000000000000000000011;
   }
   ScanRegister BOUNDARY {
      ScanInSource tdi;
   }
   ScanRegister BYPASS {
      ScanInSource tdi;
      CaptureSource 1'b0;
   }
   ScanMux IRMux SelectedBy fsm.irSel {
      1'b1 : INSTRUCTION[0];
      1'b0 : DRMux;
   }
   ScanMux DRMux SelectedBy INSTRUCTION[3:0] {
      4'b0010 : DEVICE_ID[0];
      4'b0001 : BOUNDARY;
      4'b0000 : BOUNDARY;
      4'b1111 : BYPASS;
      4'b0100 : IJTAG_OFF_from_scan_out;
      4'b0011 : IJTAG_ON_from_scan_out;
   }
   LogicSignal IJTAG_ON_logic_signal {
      INSTRUCTION == IJTAG_ON;
   }
   LogicSignal IJTAG_OFF_logic_signal {
      INSTRUCTION == IJTAG_OFF;
   }
   Instance fsm Of ProbeB_bsdl_tap_fsm {
      InputPort tck = tck;
      InputPort tms = tms;
      InputPort trst = trst;
   }
}

// instanced as ProbeB_bsdl_tap.fsm
Module ProbeB_bsdl_tap_fsm {
   TCKPort tck;
   TMSPort tms;
   TRSTPort trst;
   ToIRSelectPort irSel;
   ToResetPort tlr;
}
