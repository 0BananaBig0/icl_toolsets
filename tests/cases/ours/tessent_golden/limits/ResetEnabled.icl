Module Chains { ResetPort rst;
 DataInPort en; DataInPort sel; DataInPort data;
 DataRegister pair[1:0] {WriteDataSource data, data; WriteEnSource en; ResetValue 2'b01;}
 LogicSignal choose { (pair[1] ^ pair[0]) & sel; }
 DataRegister target { WriteDataSource data; WriteEnSource choose; ResetValue 1'b0; }
 DataOutPort q { Source target; }
}
