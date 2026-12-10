// IEEE 1687-2014 section 6.4.9, with the omitted ports supplied as a loopback.
Module Producer {
 DataInPort din[7:0];
 DataOutPort dout[7:0] { Source din; }
}
Module M3 {
 Parameter callback_namespace = "M3";
 DataInPort data[7:0];
 Instance u1 Of Producer { InputPort din = data; }
 DataOutPort observed[7:0] { Source u1.dout; }
 DataRegister R1[7:0] {
  ReadDataSource u1.dout[7:0];
  ReadCallBack $callback_namespace read_proc <D> <R>;
 }
 DataRegister W1 { WriteCallBack $callback_namespace write_proc <D> <R>; }
}
