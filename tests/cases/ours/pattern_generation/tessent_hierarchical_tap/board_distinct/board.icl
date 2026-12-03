Module Board {
TCKPort CKA;
ScanInPort DINA; ScanOutPort DOUTA { Source cA.TDOA; } TMSPort MSA; TRSTPort RSA;
TCKPort CKB;
ScanInPort DINB; ScanOutPort DOUTB { Source cB.TDOB; } TMSPort MSB; TRSTPort RSB;
Instance cA Of ChipA { InputPort TDIA = DINA; InputPort TMSA = MSA; InputPort TCKA = CKA; InputPort TRSTA = RSA; }
Instance cB Of ChipB { InputPort TDIB = DINB; InputPort TMSB = MSB; InputPort TCKB = CKB; InputPort TRSTB = RSB; }
ScanInterface IFA { Port DINA; Port DOUTA; Port MSA; Port CKA; Port RSA; }
ScanInterface IFB { Port DINB; Port DOUTB; Port MSB; Port CKB; Port RSB; }
}
