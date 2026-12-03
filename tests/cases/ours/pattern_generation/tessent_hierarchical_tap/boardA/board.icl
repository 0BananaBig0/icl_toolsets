Module Board {
TCKPort CKA;
ScanInPort DINA; ScanOutPort DOUTA { Source cA.TDOA; } TMSPort MSA; TRSTPort RSA;
Instance cA Of ChipA { InputPort TDIA = DINA; InputPort TMSA = MSA; InputPort TCKA = CKA; InputPort TRSTA = RSA; }
ScanInterface IFA { Port DINA; Port DOUTA; Port MSA; Port CKA; Port RSA; }
}
