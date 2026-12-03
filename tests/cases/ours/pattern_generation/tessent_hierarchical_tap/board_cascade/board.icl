Module Board {
   ScanInPort DINA;
   TCKPort CKA; TMSPort MSA; TRSTPort RSA;
   TCKPort CKB; TMSPort MSB; TRSTPort RSB;
   TCKPort CKC; TMSPort MSC; TRSTPort RSC;
   ScanOutPort DOUTA { Source cA.TDOA; }
   ScanOutPort DOUTB { Source cB.TDOB; }
   ScanOutPort DOUTC { Source cC.TDOA; }
   Instance cA Of ChipA {
      InputPort TDIA = DINA; InputPort TCKA = CKA; InputPort TMSA = MSA; InputPort TRSTA = RSA;
   }
   Instance cB Of ChipB {
      InputPort TDIB = cA.TDOA; InputPort TCKB = CKB; InputPort TMSB = MSB; InputPort TRSTB = RSB;
   }
   Instance cC Of ChipA {
      InputPort TDIA = cB.TDOB; InputPort TCKA = CKC; InputPort TMSA = MSC; InputPort TRSTA = RSC;
   }
   ScanInterface IFA { Port DINA; Port DOUTA; Port MSA; Port CKA; Port RSA; }
   ScanInterface IFB { Port DINA; Port DOUTB; Port MSB; Port CKB; Port RSB; }
   ScanInterface IFC { Port DINA; Port DOUTC; Port MSC; Port CKC; Port RSC; }
}
