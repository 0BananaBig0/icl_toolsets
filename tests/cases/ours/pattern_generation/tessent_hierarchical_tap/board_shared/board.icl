Module Board {
TCKPort CK;
ScanInPort DINA; ScanOutPort DOUTA { Source cA.TDOA; } TMSPort MSA; TRSTPort RSA;
ScanInPort DINB; ScanOutPort DOUTB { Source cB.TDOB; } TMSPort MSB; TRSTPort RSB;
Instance cA Of ChipA { InputPort TDIA = DINA; InputPort TMSA = MSA; InputPort TCKA = CK; InputPort TRSTA = RSA; }
Instance cB Of ChipB { InputPort TDIB = DINB; InputPort TMSB = MSB; InputPort TCKB = CK; InputPort TRSTB = RSB; }
ScanInterface IFA { Port DINA; Port DOUTA; Port MSA; Port CK; Port RSA; }
ScanInterface IFB { Port DINB; Port DOUTB; Port MSB; Port CK; Port RSB; }
}
