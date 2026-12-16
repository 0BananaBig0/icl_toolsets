#!/usr/bin/env python3
"""Generator-only IEEE checks, compatibility controls and artifact replay."""
import unittest

import test_simultaneous_scan_chains as cli

OPAQUE = (cli.ROOT / 'tests/cases/ours/pattern_generation/opaque_root_scan/model.icl'
          ).read_text().replace('Module Opaque', 'Module Chains')
CLIENT = """Module Chains {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister value[3:0] {ScanInSource si; CaptureSource value; ResetValue 4'b0;}
 ScanOutPort so {Source value[0];}
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}
}"""
LEAF = CLIENT.replace('Module Chains', 'Module Leaf')
CHILD = LEAF + """
Module Chains {DataInPort p; DataInPort spare; ScanInPort si;
 SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 Instance child Of Leaf {InputPort sel=p; InputPort si=si;}
 ScanOutPort so {Source child.so;}
}"""
DATA = """Module Chains {
 DataInPort p[3:0]; DataInPort en; DataInPort en2;
 DataRegister other {WriteDataSource p[0]; WriteEnSource en2; ResetValue 0;}
 DataRegister r[3:0] {WriteDataSource p; WriteEnSource en; ResetValue 0;}
 DataOutPort q {Source other;}
}"""
BANK = """Module Chains {
 ScanInPort si; ShiftEnPort se; CaptureEnPort ce; UpdateEnPort ue; SelectPort sel; TCKPort tck;
 ScanRegister bus[6:0] {ScanInSource si; ResetValue 7'b0;}
 Instance bank Of Bank {
   InputPort address=bus[4]; InputPort we=bus[5];
   InputPort re=bus[6]; InputPort data=bus[3:0];
 }
 ScanRegister obs[3:0] {ScanInSource bus[0]; CaptureSource bank.out; ResetValue 4'b0;}
 ScanOutPort so {Source obs[0];}
}
Module Bank {
 AddressPort address; WriteEnPort we; ReadEnPort re; DataInPort data[3:0];
 OneHotDataGroup group[3:0] {
   DataRegister a[3:0] {AddressValue 1'b0; ResetValue 4'b0;}
   DataRegister b[3:0] {AddressValue 1'b1; ResetValue 4'b0;}
 }
 DataOutPort out[3:0] {Source group;}
}"""
NOTE = 'iPDLLevel 1\niNote done\n'


class GeneratorProfile(unittest.TestCase):
    setUp = cli.SimultaneousChains.setUp
    replay = cli.SimultaneousChains.replay
    flags = ('--strict-ieee',)

    def run_tool(self, *args, **kwargs):
        return cli.SimultaneousChains.run_tool(self, *args, **kwargs, extra=self.flags)

    def reject(self, source, reason, commands=NOTE):
        icl, pdl = self.root / 'bad.icl', self.root / 'bad.pdl'
        icl.write_text(source)
        pdl.write_text(commands)
        cli.SimultaneousChains.run_tool(self, icl, pdl)
        files = [self.root / 'result.pdl', self.root / 'debug/Chains.icl']
        for path in files:
            path.write_text('keep')
        message = self.run_tool(icl, pdl, ok=False)
        self.assertIn(reason, message)
        for path in files:
            self.assertEqual(path.read_text(), 'keep')

    def test_reset_length(self):
        scan = "iPDLLevel 1\niReset; iScan client {} -stable; iApply\n"
        self.replay(OPAQUE, scan.format(8))
        for width in (7, 9):
            with self.subTest(width=width):
                self.reject(OPAQUE, 'known length', scan.format(width))

    def test_stable_length(self):
        prefix = 'iPDLLevel 1\niReset; iScan client 8; iApply; iScan client 7 -stable; iApply; '
        self.replay(OPAQUE, prefix + 'iScan client 7 -stable; iApply\n')
        self.reject(OPAQUE, 'known length', prefix + 'iScan client 9; iApply\n')

    def test_select_driver(self):
        commands = 'iPDLLevel 1\niWrite spare 1; iApply\n'
        self.replay(CHILD, commands)
        self.reject(CHILD, 'interface select', commands.replace('spare', 'p'))

    def test_module_port(self):
        self.replay('Module Chains {DataInPort d;}', NOTE)
        self.reject('Module Chains {}', 'requires a port')

    def test_handoff_shift(self):
        commands = 'iPDLLevel 1\niWrite value 2; iApply\n'
        self.replay(CLIENT, commands)
        self.reject(CLIENT.replace('ShiftEnPort se;', '').replace('Port se;', ''),
                    'ShiftEnPort', commands)

    def test_broadcast_select(self):
        model = CHILD.replace('InputPort si=si;', 'AllowBroadcastOnScanInterface client; InputPort si=si;')
        self.replay(model, NOTE)
        self.reject(model.replace('InputPort sel=p;', ''), 'sel')

    def test_child_input(self):
        model = 'Module Leaf {DataInPort d; DataOutPort q {Source d;}}' + """
Module Chains {DataInPort p; Instance c Of Leaf {InputPort d=p;} DataOutPort q {Source c.q;}}"""
        self.replay(model, NOTE)
        self.reject(model.replace('InputPort d=p;', ''), 'InputPort')

    def test_alias_terminal(self):
        model = CLIENT.replace('ScanInPort si;', 'ScanInPort si; Alias a=value[0];')
        self.replay(model, NOTE)
        self.reject(model.replace('a=value[0]', 'a=si'), 'alias')

    def test_child_alias_consumer(self):
        model = """Module Leaf {DataOutPort q {Source 1'b1;}}
Module Chains {Instance c Of Leaf {} Alias a = c.q; DataOutPort r {Source c.q;}}"""
        self.replay(model, NOTE)
        self.reject(model.replace('Source c.q', 'Source a'), 'alias')

    def test_mixed_data(self):
        self.replay(DATA, NOTE)
        self.reject(DATA.replace('WriteDataSource p;', 'WriteDataSource p[3:1],other;'),
                    'WriteDataSource')

    def test_shared_enable(self):
        commands = 'iPDLLevel 1\niReset; iWrite r 9; iApply; iRead q 0; iApply\n'
        self.replay(DATA, commands)
        self.reject(DATA.replace('WriteEnSource en2;', 'WriteEnSource en;'),
                    'independently', commands)

    def test_reset_parameter(self):
        model = CLIENT.replace('ScanInPort si;', "Parameter W=4'b0; ScanInPort si;").replace(
            "ResetValue 4'b0;", "ResetValue $W;")
        self.replay(model, NOTE)
        self.replay(model.replace("W=4'b0", 'W=0'), NOTE)

    def test_load_parameter(self):
        model = OPAQUE.replace('ScanInPort si;', "Parameter N=8'b0; ScanInPort si;").replace(
            "DefaultLoadValue 8'b00000000;", 'DefaultLoadValue $N;')
        self.replay(model, NOTE)
        self.reject(model.replace("N=8'b0", 'N=0'), 'sized')

    def test_address_data_path(self):
        self.replay(BANK, NOTE)
        self.reject(BANK.replace('Instance bank', 'LogicSignal x {bus[0];} Instance bank')
                    .replace('data=bus[3:0]', 'data=bus[3:1],x'), 'direct')

    def test_address_data_fanout(self):
        self.replay(BANK, NOTE)
        self.reject(BANK.replace('DataOutPort out', 'DataOutPort copy[3:0] {Source data;} DataOutPort out'),
                    'addressable')

    def test_clock_polarity(self):
        model = 'Module Chains {TCKPort a; TCKPort b; ToTCKPort t {Source a;}}'
        self.replay(model, NOTE)
        self.reject(model.replace('Source a', 'Source ~a'), 'TCK')

    def test_selector_reset(self):
        model = CLIENT.replace('ScanOutPort so {Source value[0];}', """
 Alias bit=value[0]; ScanMux path SelectedBy bit {1'b1: value[0]; 1'b0: si;}
 ScanOutPort so {Source path;}""")
        self.replay(model, NOTE)
        self.reject(model.replace("ResetValue 4'b0;", "ResetValue 4'b000x;"), 'reset')

    def test_callback_group(self):
        model = """Module Leaf {DataInPort d; DataRegister r[3:0] {
 WriteCallBack ::Chains::api store <D> <R>;}}
Module Chains {DataInPort p; Instance x0 Of Leaf {InputPort d=p;}
 Instance x1 Of Leaf {InputPort d=p;}}"""
        prefix = """iPDLLevel 1
iProcsForModule Chains -iProcNameSpace api
iProc store {d r} {iNote "$r=$d"}
iWrite x0.r 9; """
        self.replay(model, prefix + 'iApply; iWrite x1.r 5; iApply\n')
        self.reject(model, 'callback register', prefix + 'iWrite x1.r 5; iApply\n')

    def test_segmented_mirror(self):
        model = """Module Chains {DataInPort p[3:2]; DataInPort p[1:0];
 DataOutPort q[3:0] {Source p;}}"""
        self.assertIn(b'iRead q 0b1101', self.replay(
            model, 'iPDLLevel 1\niWrite p 13; iApply; iRead p 13; iApply\n'))

    def test_index_parameter(self):
        model = 'Module Chains {Parameter W=3; DataInPort p[$W:0];}'
        self.replay(model, NOTE)
        self.reject(model.replace('W=3', "W=2'b11"), 'unsized parameter')


if __name__ == '__main__':
    unittest.main()
