Module Board {
   ScanInPort DINA;
   TCKPort CKA; TMSPort MSA; TRSTPort RSA;
   ScanOutPort DOUTC { Source cC.TDOA; }
   Instance cA Of ChipA {
      InputPort TDIA = DINA; InputPort TCKA = CKA; InputPort TMSA = MSA; InputPort TRSTA = RSA;
   }
   Instance cB Of ChipB {
      InputPort TDIB = cA.TDOA; InputPort TCKB = CKA; InputPort TMSB = MSA; InputPort TRSTB = RSA;
   }
   Instance cC Of ChipA {
      InputPort TDIA = cB.TDOB; InputPort TCKA = CKA; InputPort TMSA = MSA; InputPort TRSTA = RSA;
   }
   ScanInterface IFC { Port DINA; Port DOUTC; Port MSA; Port CKA; Port RSA; }
}
