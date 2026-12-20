#!/usr/bin/env python3
"""Generator-only IEEE checks, compatibility controls and artifact replay."""
import json
import subprocess
import unittest

import test_simultaneous_scan_chains as cli
from test_multiple_client_interfaces import network

OPAQUE = (cli.ROOT / 'tests/cases/ours/pattern_generation/opaque_root_scan/model.icl'
          ).read_text().replace('Module Opaque', 'Module Chains')
CLIENT = """Module Chains {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister value[3:0] {ScanInSource si; CaptureSource value; ResetValue 4'b0;}
 ScanOutPort so {Source value[0];}
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}
}"""
LEAF = CLIENT.replace('Module Chains', 'Module Leaf')
RESET_CHAIN = LEAF.replace('ScanInPort si;', 'ScanInPort si; ResetPort rst;') + """
Module Chains {
 ScanInPort si; ResetPort rst;
 SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister release {ScanInSource si; CaptureSource release; ResetValue 1'b0;}
 DataMux local_rst SelectedBy release {1'b0: 1'b1; 1'b1: rst;}
 Instance a Of Leaf {InputPort si=release; InputPort rst=local_rst; InputPort sel=sel;
    InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 ScanOutPort so {Source a.so;}
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}
}"""
HEADER = 'iPDLLevel 1 -version STD_1687_2014\niProcsForModule Chains\n'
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


def forwarding_case(kind, child, width, explicit, local=True):
    inbound = kind + 'Port main' + width + '; ' if local else ''
    signal = 'main' if local else ('~' if child != kind else '') + 'x.alt'
    body = '{ Source ' + signal + '; }' if explicit else ';'
    return (f'Module Other {{To{child}Port alt{width};}} '
            f'Module Chains {{{inbound}Instance x Of Other; To{kind}Port out{width} {body} DataInPort p;}}')


def vector_resets():
    # kind, source range, output range, input/output active-low polarities.
    for clause, kind, pin, bus, low_in, low_out in (
            ('6.3.10.4.2(d)', 'Reset', '[1:3]', '[4:2]', False, False),
            ('6.4.6.13(a)', 'Reset', '[0:1]', '[3:2]', True, True),
            ('6.4.6.13(b)', 'Reset', '[1:0]', '[2:3]', False, False),
            ('6.4.6.14(c)', 'Reset', '[4:5]', '[2:3]', False, True),
            ('6.4.6.14(d)', 'Reset', '[6:5]', '[3:2]', False, False),
            ('6.4.6.14(f)', 'Reset', '[5:6]', '[3:2]', True, False),
            ('6.4.6.21(a)', 'TRST', '[2:3]', '[2:3]', True, True),
            ('6.4.6.22(d)', 'TRST', '[7:5]', '[2:4]', True, True),
            ('6.4.6.22(e)', 'TRST', '[1:0]', '[3:2]', True, True),
            ('6.4.6.22(g)', 'TRST', '[0:1]', '[3:2]', True, True),
            ('6.8(a)', 'Reset', '[3:0]', '[2:5]', False, True)):
        polarity = '{ ActivePolarity 0; }' if low_in and kind == 'Reset' else ';'
        prop = 'ActivePolarity 0;' if low_out and kind == 'Reset' else ''
        sign = '~' if low_in != low_out else ''
        bridge = (f'Module Bridge {{ {kind}Port pin{pin} {polarity} To{kind}Port bus{bus} ')
        top = (f'Module Chains {{ {kind}Port pad{pin} {polarity} '
               'Instance b Of Bridge { InputPort pin=pad; } ')
        if kind == 'Reset':
            leaf = ('Module Leaf { ResetPort rst; ScanInPort si; ShiftEnPort se; '
                    'ScanRegister r {ScanInSource si; CaptureSource r; ResetValue 0;} '
                    'ScanOutPort so {Source r;} DataOutPort q {Source r;} }')
            top += ('ScanInPort si; ShiftEnPort se; CaptureEnPort ce; UpdateEnPort ue; '
                    'TCKPort ck; SelectPort sel; Instance u Of Leaf {InputPort rst=b.bus[2]; '
                    'InputPort si=si; InputPort se=se;} ScanOutPort so {Source u.so;} '
                    'DataOutPort q {Source u.q;} }')
            action = ('iProc start {} {iState u.r 1; iReset; iRead q 0; iApply; '
                      'iNote [iGetReadData q -bin]}\niCall start')
        else:
            leaf = 'Module Leaf {ResetPort rst;}'
            top += 'Instance u Of Leaf {InputPort rst=b.bus[2];} DataInPort d;}'
            action = 'iWrite d 1; iApply'
        source = bridge + ('{ ' + prop + ' }' if prop else ';') + ' }\n' + leaf + '\n' + top
        control = bridge + '{ Source ' + sign + 'pin; ' + prop + ' } }\n' + leaf + '\n' + top
        yield clause, source, control, action, kind, pin, sign, low_in, low_out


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
        cli.SimultaneousChains.run_tool(self, icl, pdl, extra=tuple(
            flag for flag in self.flags if flag != '--strict-ieee'))
        files = [self.root / 'result.pdl', self.root / 'debug/Chains.icl']
        for path in files:
            path.write_text('keep')
        message = self.run_tool(icl, pdl, ok=False)
        self.assertIn(reason, message)
        for path in files:
            self.assertEqual(path.read_text(), 'keep')

    def test_strict_companions_on_flat_replay(self):
        # Each existing strict fixture has an accepted sibling and a distinct
        # Clause 6 obligation. Only the selected top changes on flat replay.
        cases = """
        S06-width S04-reset S04-differential S04-tck S04-captureen S04-shiften S04-updateen
        S04-tms S04-trst A02-output L10-scan S07-CaptureEn-in-suppression
        S07-UpdateEn-in-suppression N05-port N05-enable L10-shift L10-capture L11-capture-bit
        L10-update L11-update-bit L10-select L10-reset L10-clock N08-address-prefix
        N08-write-prefix N08-read-prefix S04-override A02-input L10-reg L10-write
        L10-write-enable W06-parameter N09-scan-width L10-scanmux N05-code N05-arm
        N09-clock-width L10-clockmux N05-scan L11-scan-bit N05-data N03-nested-child
        L11-data-bit G01-host G01-tap G01-host-tap N05-alias N02-enum W03-bit
        """.split()
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        self.assertEqual(len({fixtures[key]['clause'] for key in cases}), len(cases))
        root, library = self.root / 'top.icl', self.root / 'library.icl'
        root.write_text('Module Chains {DataInPort p; DataOutPort q {Source p;}}')
        commands = self.root / 'actions.pdl'
        commands.write_text('iPDLLevel 1\niWrite p 1; iApply; iRead q 1; iApply\n')
        output, flat = self.root / 'result.pdl', self.root / 'debug/Chains.icl'
        expected = self.run_tool(root, commands)
        self.assertIn(b'iRead q 0b1', expected)
        self.flags += ('--icl', library)
        for key in cases:
            bad, good = fixtures[key], fixtures[key + '-ok']
            with self.subTest(case=key, clause=bad['clause']):
                library.write_text(good['source'])
                self.assertEqual(expected, self.run_tool(root, commands))
                original = flat.read_bytes()
                self.assertEqual(expected, self.run_tool(flat, commands, 'flat/result.pdl'))
                self.assertEqual(original, (self.root / 'flat/debug/Chains.icl').read_bytes())
                self.assertEqual(expected, self.run_tool(root, output, 'replay/result.pdl'))
                library.write_text(bad['source'])
                compat = cli.SimultaneousChains.run_tool(self, flat, commands, 'compat/result.pdl',
                                                         extra=('--icl', library))
                self.assertEqual(expected, cli.strict_pattern(compat))
                sentinels = (self.root / 'compat/result.pdl', self.root / 'compat/debug/Chains.icl')
                for artifact in sentinels:
                    artifact.write_bytes(b'keep')
                for design in (root, flat):
                    message = self.run_tool(design, commands, 'compat/result.pdl', ok=False)
                    self.assertIn('library.icl:', message)
                    self.assertIn(bad['strict'], message)
                    for artifact in sentinels:
                        self.assertEqual(artifact.read_bytes(), b'keep')

    def check_flat_binding(self, bad, good, reason):
        self.replay(good, NOTE)
        source, commands = self.root / 'source.icl', self.root / 'source.pdl'
        source.write_text(bad)
        cli.SimultaneousChains.run_tool(self, source, commands)
        flat = self.root / 'debug/Chains.icl'
        output = self.root / 'flat/result.pdl'
        output.write_bytes(b'keep')
        for design in (source, flat):
            with self.subTest(design=design.name):
                self.assertIn(reason, self.run_tool(design, commands, 'flat/result.pdl', ok=False))
                self.assertEqual(output.read_bytes(), b'keep')

    def test_flat_control_inputs(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        changes = {'H03-both': ('1:r;', '1:d;'), 'H03-one': ('0:r;', '0:r; 1:d;'),
                   'H03-three': ('2:d;', ''), 'H12-two': ('1:c,d;', '1:0,d;'),
                   'D03-mixed': ('Source m; } ToReset', 'Source s; } ToReset'),
                   'D03-split-wrong': ('=m,m;', '=s,m;')}
        cases = [k for k, v in fixtures.items() if v['group'] == 'S07' and v['strict']]
        for key in cases + list(changes):
            case = fixtures[key]
            with self.subTest(case=key, rule=case['clause']):
                bad = case['source']
                good = (bad.replace(*changes[key]) if key in changes else
                        fixtures[key + '-ok']['source'])
                self.check_flat_binding(bad.replace('Module M ', 'Module Chains '),
                                        good.replace('Module M ', 'Module Chains '), 'DataMux')

    def test_flat_shift_mux(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        for name in ('priority', 'hex-x', 'binary-x', 'pad-x', 'unsized', 'list'):
            with self.subTest(name=name):
                key = 'S01-' + name
                bad = fixtures[key]['source'].replace('Module M ', 'Module Chains ')
                good = fixtures[key + '-ok']['source'].replace('Module M ', 'Module Chains ')
                self.check_flat_binding(bad, good, 'ToShiftEnPort tied high')

    def test_single_scope_flat_declarations(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        for rule, key, change in (
                ('6.4.5(b)', 'I03', ('Parameter W', 'DataInPort d; Parameter W')),
                ('6.4.6.8(d)', 'S01-one', None),
                ('6.3.11(a)', 'S01-forward', None),
                ('6.4.10(d)', 'S01-reference', None),
                ('6.4.10(e)', 'S01-boolean', None),
                ('6.4.9(k)', 'A05-regs', ('=u,v', '=d,e')),
                ('6.4.9(t)', 'A07-logic', ('q { z', 'q { 0')),
                ('6.4.9(u)', 'O02-later-bad', ("3'h1", "3'h2")),
                ('6.4.9(x)', 'S06-read-data', None),
                ('6.4.16(b)', 'I-implicit', ('Port so; }', "Port so; DefaultLoadValue 1'b0; }")),
                ('6.5.3(a)', 'B03-mixed', ('A=2', 'A=1'))):
            with self.subTest(rule=rule, key=key):
                case = fixtures[key]
                bad = case['source']
                if key == 'A05-regs':
                    # Isolate the data-source restriction from §6.4.9(o).
                    bad = bad.replace('DataInPort d;', 'DataInPort d; DataInPort en[2:0];')
                    for bit, name in enumerate(('u', 'v', 'r[1:0]')):
                        bad = bad.replace(name + ' { WriteDataSource',
                                          name + ' { WriteEnSource en[%d]; WriteDataSource' % bit)
                good = bad.replace(*change) if change else fixtures[key + '-ok']['source']
                self.check_flat_binding(bad.replace('Module M ', 'Module Chains '),
                                        good.replace('Module M ', 'Module Chains '), case['strict'])

    def test_flat_port_bindings(self):
        scan = 'Module Chains { ScanInPort si; ScanOutPort so; ShiftEnPort se; }'
        for rule, missing in [('6.4.6.1(a)', 'ScanInPort'), ('6.4.6.2(a)', 'ScanOutPort')]:
            with self.subTest(rule=rule):
                port = missing + (' si;' if missing == 'ScanInPort' else ' so;')
                bad = scan.replace(port, '')
                if missing == 'ScanInPort':
                    bad = bad.replace('ShiftEnPort se;', '')
                self.check_flat_binding(bad, scan, 'requires ' + missing)
        tms = "Module Chains { TMSPort t; ToTMSPort q { Source 1'b0; } }"
        self.check_flat_binding(tms.replace('TMSPort t;', ''), tms, 'requires TMSPort')
        for rule, kind in [('6.4.6.25(a)', 'WriteEnPort'), ('6.4.6.26(a)', 'ReadEnPort')]:
            with self.subTest(rule=rule):
                good = 'Module Chains { ' + kind + ' w; }'
                self.check_flat_binding(good.replace('}', kind + ' v; }'), good, 'duplicate ' + kind)
        for rule, kind in [('6.4.6.24(b)', 'AddressPort'), ('6.4.6.25(c)', 'WriteEnPort'),
                           ('6.4.6.26(d)', 'ReadEnPort')]:
            good = ('Module Chains { ' + kind + ' d; Instance u Of C { InputPort x=d; } } '
                    'Module C { ' + kind + ' x; }')
            for bad in (good.replace(kind, 'DataInPort', 1), good.replace('x=d', 'x=~d')):
                with self.subTest(rule=rule, source=bad):
                    self.check_flat_binding(bad, good, 'direct parent port or ScanRegister')

    def test_flat_enum_widths(self):
        fixtures = json.loads((cli.ROOT / 'tests/cases/ieee1687/validation.json').read_text())
        for key in ('N02-pin', 'N02-pout', 'N02-alias-enum'):
            with self.subTest(case=key, rule=fixtures[key]['clause']):
                bad = fixtures[key]['source'].replace('Module Root ', 'Module Chains ')
                good = fixtures[key + '-ok']['source'].replace('Module Root ', 'Module Chains ')
                self.check_flat_binding(bad, good, 'RefEnum width')
        shared = """Module Chains {
            Enum E { A = 1; } DataInPort a { RefEnum E; }
            DataInPort b[1:0] { RefEnum E; }
        }"""
        self.check_flat_binding(shared.replace('A = 1', 'A = 2'), shared, 'truncates')

    def test_unsized_register_enums(self):
        scan = """ScanInPort si; ShiftEnPort se; CaptureEnPort ce; UpdateEnPort ue;
            SelectPort sel; TCKPort t; DataInPort V[3:0];
            ScanRegister r[3:0] { ScanInSource si; RefEnum E; PROPERTIES }
            ScanOutPort so { Source r[0]; }"""
        data = """DataInPort d[3:0]; DataInPort en;
            DataRegister r[3:0] { WriteDataSource d; WriteEnSource en; RefEnum E; PROPERTIES }
            DataOutPort q[3:0] { Source r; }"""
        read = 'iPDLLevel 1\niReset; iRead r V; iApply\n'
        write = 'iPDLLevel 1\niWrite r V; iApply\n'
        partial = 'iPDLLevel 1\niWrite r(1) 1; iApply\n'
        for rule, model, props, value, bits, command in (
                ('6.3.8(i)', scan, 'ResetValue V;', "'bX1", 'xxx1', NOTE),
                ('6.3.8(j)', scan, 'ResetValue V;', "'hX1", '0001', read),
                ('6.3.8(l)', data, 'DefaultLoadValue V;', '1', '0001', write),
                ('6.4.8(e)', scan, 'DefaultLoadValue V;', '1', '0001', write),
                ('6.4.8(f)', scan, '', '1', '0001', write),
                ('6.4.8(g)', scan, 'ResetValue V; CaptureSource r;', '1', '0001', read),
                ('6.4.8(m)', scan, 'DefaultLoadValue V;', '1', '0001', partial),
                ('6.4.8(t)', scan, 'CaptureSource V;', '1', '0001', read),
                ('6.4.9(b)', data, '', '1', '0001', write),
                ('6.4.9(f)', data, 'DefaultLoadValue V;', '1', '0001', partial),
                ('6.4.9(p)', data, 'ResetValue V;', '1', '0001', read),
                ('6.3.8(i)', scan, 'ResetValue V;', "1'b0,'bX1", '0xx1', NOTE),
                ('6.3.8(l)', data, 'DefaultLoadValue V;', "0,1'b1", '0001', partial),
                ('6.3.12(l)', data, '', "3'b000,1", '0001', write),
                ('6.4.8(e)', scan, 'DefaultLoadValue V;', "1'b0,0,1'b1", '0001', partial),
                ('6.4.8(f)', scan, '', "0,~1'b0", '0001', write),
                ('6.4.8(t)', scan, 'CaptureSource V;', "0,1'b1", '0001', read),
                ('6.4.9(b)', data, '', "1'b0,1", '0001', write),
                ('6.4.9(p)', data, 'ResetValue V;', "1'b0,1", '0001', read)):
            with self.subTest(rule=rule, value=value):
                source = ('Module Chains { Enum E { V = VALUE; } ' +
                          model.replace('PROPERTIES', props) + ' }')
                expected = self.replay(source.replace('VALUE', "4'b" + bits), command)
                self.assertEqual(expected, self.replay(source.replace('VALUE', value), command))
                flat = (self.root / 'debug/Chains.icl').read_text()
                if props.startswith('CaptureSource'):
                    self.assertIn("CaptureSource 1'b0, 1'b0, 1'b0, 1'b1;", flat)
                elif props:
                    self.assertIn(props.split()[0] + " 4'b" + bits + ";", flat)
                if command == partial:
                    port = 'r' if model == scan else 'd'
                    self.assertIn(f'iWrite {port} 0b0011\n'.encode(), expected)
                elif command != NOTE:
                    self.assertIn(b'0b0001', expected)

    def test_tessent_full_range_enum(self):
        # Tessent LBIST uses the explicit range. IEEE §6.4.10(k) omits it.
        source = CLIENT.replace('ScanInSource si;', 'RefEnum Mode; ScanInSource si;')
        source = source.replace('ScanOutPort so {Source value[0];}', """
            Enum Mode { LongSetup = 4'b1010; }
            LogicSignal enabled { valueRANGE == LongSetup; }
            ScanRegister leaf { ScanInSource value[0]; CaptureSource leaf; ResetValue 0; }
            ScanMux path SelectedBy enabled { 1'b0: value[0]; 1'b1: leaf; }
            ScanOutPort so { Source path; }""")
        commands = 'iPDLLevel 1\niProcsForModule Chains\niReset\niWrite leaf 1\niApply\n'
        self.reject(source.replace('RANGE', '[3:0]'), 'single unranged signal', commands)
        self.flags = ()
        for select, bits in (('', '1010'), ('[3:0]', '1010'), ('[0:3]', '0101')):
            with self.subTest(select=select):
                result = self.replay(source.replace('RANGE', select), commands)
                self.assertIn(f'iWrite value 0b{bits}\niApply\niWrite leaf 0b1'.encode(), result)
        for select, member, reason in (('[2:0]', 'LongSetup', 'subrange'),
                                       ('[3:0]', 'Missing', 'matching RefEnum')):
            bad = source.replace('RANGE', select).replace('== LongSetup', '== ' + member)
            icl = self.root / 'source.icl'
            icl.write_text(bad)
            self.assertIn(reason, self.run_tool(icl, self.root / 'source.pdl', ok=False))
            self.assertEqual(result, (self.root / 'result.pdl').read_bytes())

    def test_register_enum_observations(self):
        self.flags += ('--model_readback',)
        source = """Module Chains {
            DataInPort d[3:0]; DataInPort en;
            Enum E { V = VALUE; }
            DataRegister r[3:0] { RefEnum E; WriteDataSource d; WriteEnSource en; ResetValue V; }
            DataOutPort q[3:0] { Source r; }
            LogicSignal hit { r == V; }
            DataOutPort out { Source hit; }
        }"""
        for rule, value, action, port, result in (
                ('6.4.9(i)', '1', 'iState r 15; iReset', 'q', '0001'),
                ('6.4.10(b)', '1', 'iState r 3', 'out', '0'),
                ('6.4.10(i)', "'bX1", 'iState r 3', 'out', '1'),
                ('6.4.10(b)', "1'b1,0", 'iState r 8', 'out', '1')):
            with self.subTest(rule=rule, value=value):
                commands = (f'iPDLLevel 1\n{action}; iRead {port} 0; iApply; '
                            f'iNote [iGetReadData {port} -bin]\n')
                output = self.replay(source.replace('VALUE', value), commands)
                self.assertTrue(output.endswith(f'iNote 0b{result}\n}}\n'.encode()), output)

    def test_concatenated_port_enums(self):
        for rule, ports, command, expected in (
                ('6.4.6.6(b)', 'DataInPort d[3:0] { RefEnum E; }', 'iWrite d V', 'iWrite d'),
                ('6.4.6.7(d)', 'DataInPort d[3:0]; DataOutPort q[3:0] { Source d; RefEnum E; }',
                 'iRead q V', 'iRead q'),
                ('6.5.2(c)', 'DataInPort d[3:0]; Alias a[3:0] = d { RefEnum E; }',
                 'iWrite a V', 'iWrite d')):
            with self.subTest(rule=rule):
                source = ("Module Chains { Parameter A = 0; Enum E { V = 1'b1,$A; Z = 4'b0; } "
                          + ports + ' }')
                commands = f'iPDLLevel 1\n{command}; iApply\n'
                control = self.replay(source.replace("1'b1,$A", "4'b1000"), commands)
                self.assertIn((expected + ' 0b1000\n').encode(), control)
                self.assertEqual(control, self.replay(source, commands))
                for bad in ("4'b0000,$A", "1'b1,8", "0,$A", "1'b1,~$A", "3'b000"):
                    path = self.root / 'source.icl'
                    path.write_text(source.replace("1'b1,$A", bad))
                    self.run_tool(path, self.root / 'source.pdl', ok=False)
                    self.assertEqual(control, (self.root / 'result.pdl').read_bytes())

    def test_shared_register_enum(self):
        source = """Module Chains {
            Enum E { V = 1; }
            DataInPort d[3:0]; DataInPort ea; DataInPort eb;
            DataRegister a[1:0] { RefEnum E; WriteDataSource d[1:0]; WriteEnSource ea; DefaultLoadValue V; }
            DataRegister b[3:0] { RefEnum E; WriteDataSource d; WriteEnSource eb; DefaultLoadValue V; }
        }"""
        self.replay(source, NOTE)
        flat = (self.root / 'debug/Chains.icl').read_text()
        for bits in ('01', '0001'):
            self.assertIn(f"DefaultLoadValue {len(bits)}'b{bits};", flat)
        for bad in ('4', "4'b0001", "1'b1"):
            with self.subTest(bad=bad):
                path = self.root / 'source.icl'
                path.write_text(source.replace('V = 1', 'V = ' + bad))
                self.run_tool(path, self.root / 'source.pdl', ok=False)
                self.assertEqual(flat, (self.root / 'debug/Chains.icl').read_text())
        # The same unsized element occupies one bit in a and three in b.
        self.replay(source.replace('V = 1', "V = 1'b1,0"), NOTE)
        flat = (self.root / 'debug/Chains.icl').read_text()
        for bits in ('10', '1000'):
            self.assertIn(f"DefaultLoadValue {len(bits)}'b{bits};", flat)

    def test_child_reset_sources(self):
        commands = 'iPDLLevel 1\niWrite p 1; iApply\n'
        flat = self.root / 'debug/Chains.icl'
        for kind, child in [('Reset', 'Reset'), ('Reset', 'TRST'), ('TRST', 'TRST')]:
            for width in ('', '[1:0]'):
                with self.subTest(kind=kind, child=child, width=width, local=True):
                    args = kind, child, width
                    self.replay(forwarding_case(*args, True), commands)
                    original = flat.read_bytes()
                    bad = self.root / 'bad.icl'
                    bad.write_text(forwarding_case(*args, False))
                    message = self.run_tool(bad, self.root / 'source.pdl', ok=False)
                    self.assertIn('explicit Source required', message)
                    self.assertEqual(original, flat.read_bytes())
                with self.subTest(kind=kind, child=child, width=width, local=False):
                    expected = self.replay(forwarding_case(*args, True, False), commands)
                    original = flat.read_bytes()
                    self.assertEqual(expected, self.replay(forwarding_case(*args, False, False), commands))
                    self.assertEqual(original, flat.read_bytes())

    def test_vector_reset_forwarding(self):
        self.flags += ('--model_readback',)
        icl, pdl = self.root / 'bad.icl', self.root / 'source.pdl'
        flat = self.root / 'debug/Chains.icl'
        for clause, source, control, action, kind, pin, sign, low_in, low_out in vector_resets():
            with self.subTest(clause=clause):
                commands = 'iPDLLevel 1 -version STD_1687_2014\niProcsForModule Chains\n' + action + '\n'
                expected = self.replay(control, commands)
                original = flat.read_text()
                self.assertIn('Source ' + sign + 'n622e70696e' + pin + ';', original)
                metadata = json.loads(json.loads(original.split(' = ', 1)[1].split(';\n', 1)[0]))
                polarities = {node[1]: node[7] for node in metadata['nodes']}
                self.assertEqual([polarities[k] for k in ('pad', 'b.pin', 'b.bus', 'u.rst')],
                                 [low_in, low_in, low_out, low_out])
                if kind == 'Reset':
                    self.assertIn(b'iState u.r 0b1\niReset\niRead q 0b0\niApply\niNote 0b0', expected)
                for malformed in (source.replace('Module Bridge {', f'Module Bridge {{ {kind}Port other;'),
                                  source.replace('pin' + pin, 'pin[20:12]').replace('pad' + pin, 'pad[20:12]')):
                    icl.write_text(malformed)
                    self.run_tool(icl, pdl, ok=False)
                    self.assertEqual(original, flat.read_text())
                icl.write_text(source)
                self.assertIn('ambiguous source', cli.SimultaneousChains.run_tool(self, icl, pdl, ok=False))
                self.assertEqual(expected, self.replay(source, commands))
                self.assertEqual(original, flat.read_text())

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

    def test_tied_off_host(self):
        commands = 'iPDLLevel 1\niReset\niWrite value 9; iApply\niRead value 9; iApply\n'
        host = """Module Host {
          ScanInPort i; ScanOutPort o {Source i;}
          ToShiftEnPort t {Source 1'b0;}
          ScanInterface off {Port i; Port o; Port t;}
        }"""
        source = host + CLIENT.replace('Module Chains {',
                                       'Module Chains { Instance h Of Host {InputPort i=si;}')
        inherited = source.replace("ToShiftEnPort t {Source 1'b0;",
                                   "ShiftEnPort en; ToShiftEnPort t {Source en;").replace(
                                       'InputPort i=si;', "InputPort i=si; InputPort en=1'b0;")
        routed = source.replace('ScanInSource si;', 'ScanInSource m;').replace(
            'ScanRegister value', "DataInPort d; ScanMux m SelectedBy CODE { 1'b0: si; 1'b1: h.o; } ScanRegister value")
        bad = self.root / 'bad.icl'
        for flags in ((), ('--strict-ieee',)):
            with self.subTest(flags=flags):
                self.flags = flags
                expected = self.replay(CLIENT, commands)
                for model in (source, inherited, routed.replace('CODE', "1'b0")):
                    self.assertEqual(expected, self.replay(model, commands))
                for model in (source.replace('ScanInSource si;', 'ScanInSource h.o;'),
                              inherited.replace('ScanInSource si;', 'ScanInSource h.o;'),
                              routed.replace('CODE', "1'b1"), routed.replace('CODE', 'd')):
                    bad.write_text(model)
                    self.assertIn('tied off', self.run_tool(bad, self.root / 'source.pdl', ok=False))
                    self.assertEqual(expected, (self.root / 'result.pdl').read_bytes())

    def test_handoff_scan_ports(self):
        # §6.4.16(a) applies to the selected handoff, including vector lanes.
        self.replay(cli.NETWORK, cli.PDL)
        self.replay(network(), NOTE)
        for source in (
                CLIENT.replace('ScanInPort si;', 'ScanInPort extra; ScanInPort si;'),
                CLIENT.replace('ScanOutPort so', 'ScanOutPort extra {Source value[0];} ScanOutPort so'),
                CLIENT.replace('ScanInPort si;', 'ScanInPort si[1:0];').replace(
                    'Port si;', 'Port si[0];').replace('ScanInSource si;', 'ScanInSource si[0];'),
                cli.NETWORK.replace('si[3:2]', 'si[3:1]')):
            with self.subTest(source=source):
                self.reject(source, 'ScanInterface')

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

    def test_set_fail(self):
        body = HEADER + """iProc init {} { iReset }
iProc configure {} { iSetFail "alert"; iWrite a.value 7; iApply }
iCall init
iCall configure
"""
        pattern = self.replay(RESET_CHAIN, body)
        self.assertNotIn(b'iSetFail', pattern)
        self.assertIn(b'iReset\niWrite release 0b1\niApply\niWrite a.value 0b0111', pattern)
        log, reset = self.root / 'log', self.root / 'reset.pdl'
        command = [cli.BIN, '--strict-ieee', '--icl', 'source.icl', '--pdl', 'source.pdl',
                   '--debug', '--output', 'result.pdl', '--log', log, '--only_release_local_reset', reset]
        source = self.root / 'source.pdl'
        for extra in ([], ['--model_readback']):
            result = subprocess.run(command + extra, cwd=self.root, capture_output=True,
                                    text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(result.stdout.count('iSetFail: alert'), 1)
            self.assertEqual(log.read_text(), result.stdout)
            self.assertIn('iWrite release 0b1\niApply\niCall configure', reset.read_text())
        source.write_text(body.replace('iSetFail "alert"', 'iSetFail "first"; iSetFail "alert" -quit'))
        paths = (self.root / 'result.pdl', self.root / 'debug/Chains.icl', reset)
        for path in paths:
            path.write_bytes(b'keep')
        result = subprocess.run(command, cwd=self.root, capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 2)
        self.assertIn('iSetFail: alert', result.stdout)
        self.assertEqual(result.stdout.count('iSetFail: first'), 1)
        self.assertIn('while iCall configure at source.pdl:6:', result.stdout)
        for path in paths:
            self.assertEqual(path.read_bytes(), b'keep')

        source.write_text(HEADER + """iProc test {} {
 iReset; iRead value 3; iApply
 iSetFail "same"; iSetFail "same"
 if {[iGetStatus] != 2} {error "wrong comparison count"}
}
iCall test
""")
        (self.root / 'source.icl').write_text(CLIENT)
        result = subprocess.run(command + ['--model_readback'], cwd=self.root,
                                capture_output=True, text=True, timeout=30)
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(result.stdout.count('iSetFail: same'), 2)

    def test_reset_inside_call(self):
        body = HEADER + 'iProc start {} { iReset; iWrite a.value 7; iApply }\niCall start\n'
        pattern = self.replay(RESET_CHAIN, body)
        self.assertIn(b'iReset\niWrite release 0b1\niApply\n'
                      b'iWrite a.value 0b0111\niApply\n', pattern)
        self.assertEqual(pattern.count(b'iWrite release 0b1\n'), 1)
        reset = self.root / 'reset.pdl'
        self.flags += ('--only_release_local_reset', reset)
        icl, source = self.root / 'source.icl', self.root / 'source.pdl'
        paths = (self.root / 'result.pdl', self.root / 'debug/Chains.icl', reset)
        init = 'iProc init {} { iReset; iWrite release 1; iApply }\niCall init\n'
        for extra in ('', init):
            with self.subTest(prior=extra):
                source.write_text(body.replace('iCall start', extra + 'iCall start'))
                for path in paths:
                    path.write_bytes(b'keep')
                message = self.run_tool(icl, source, ok=False)
                self.assertIn('iReset', message)
                self.assertIn('a.value', message)
                self.assertIn('while iCall start at', message)
                self.assertIn('source.pdl:3:', message)
                for path in paths:
                    self.assertEqual(path.read_bytes(), b'keep')
        released = body.replace('iReset;', 'iReset; iWrite release 1; iApply;')
        source.write_text(released)
        self.assertEqual(pattern, self.run_tool(icl, source))
        self.assertEqual(released, reset.read_text())
        split = body.replace('iReset; ', '').replace('iCall start',
                                                    'iProc init {} { iReset }\niCall init\niCall start')
        source.write_text(split)
        self.assertEqual(pattern, self.run_tool(icl, source))
        self.assertEqual(reset.read_text(), split.replace(
            'iCall start', 'iWrite release 0b1\niApply\niCall start'))

    def test_last_reset_inside_call(self):
        source = HEADER + """iProc start {} {
 iReset
 iWrite release 1; iApply
 iReset
 iWrite a.value 7; iApply
}
iCall start
"""
        self.replay(RESET_CHAIN, source)
        self.flags += ('--only_release_local_reset', self.root / 'reset.pdl')
        message = self.run_tool(self.root / 'source.icl', self.root / 'source.pdl', ok=False)
        self.assertIn('source.pdl:6:', message)
        self.assertIn('a.value', message)

    def test_strict_nested_release_and_route(self):
        source = LEAF.replace('ScanInPort si;', 'ScanInPort si; ResetPort rst;') + """
Module Stage {
 ScanInPort si; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck; ResetPort rst;
 ScanRegister release {ScanInSource si; CaptureSource release; ResetValue 1'b0;}
 ScanOutPort so {Source release;}
 DataOutPort enabled {Source release;}
}
Module Chains {
 ScanInPort si; ResetPort rst; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanRegister gate {ScanInSource si; CaptureSource gate; ResetValue 1'b0;}
 ScanRegister release {ScanInSource gate; CaptureSource release; ResetValue 1'b0;}
 DataMux local_rst SelectedBy release {1'b0: 1'b1; 1'b1: rst;}
 Instance branch Of Stage {InputPort si=release; InputPort rst=local_rst;
    InputPort sel=sel; InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 LogicSignal ready {release & branch.enabled;}
 DataMux leaf_rst SelectedBy ready {1'b0: 1'b1; 1'b1: rst;}
 Instance a Of Leaf {InputPort si=branch.so; InputPort rst=leaf_rst;
    InputPort sel=sel; InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 ScanMux route SelectedBy gate {1'b0: branch.so; 1'b1: a.so;}
 ScanOutPort so {Source route;}
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}
}"""
        commands = """iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iProc init {} { iReset }
iProc configure {} { iWrite a.value 7; iApply }
iCall init
iCall configure
"""
        pattern = self.replay(source, commands)
        before, opened, target, end = pattern.split(b'iApply\n')
        self.assertIn(b'iProc generated_pattern {} {\niReset\n', before)
        self.assertIn(b'iWrite release 0b1', before)
        self.assertIn(b'iWrite branch.release 0b1', opened)
        self.assertIn(b'iWrite gate 0b1', opened)
        self.assertIn(b'iWrite a.value 0b0111', target)
        self.assertEqual(end, b'}\n')
        reset = self.root / 'reset.pdl'
        self.flags += ('--only_release_local_reset', reset)
        self.assertEqual(pattern, self.run_tool(self.root / 'source.icl', self.root / 'source.pdl'))
        self.assertEqual(reset.read_text(), commands.replace(
            'iCall configure', 'iWrite release 0b1\niApply\niWrite branch.release 0b1\niApply\niCall configure'))

    def test_selection_after_reset(self):
        model = """Module Chains {
 DataInPort en; DataInPort data;
 DataRegister ctrl {WriteDataSource en; WriteEnSource en; ResetValue 1'b1;}
 DataRegister target {WriteDataSource data; WriteEnSource ~ctrl; ResetValue 1'b0;}
 DataOutPort q {Source target;}
}"""
        probe = HEADER + 'iProc start {} { iReset; iNote -comment "probe" }\niCall start\n'
        write = probe.replace('iNote -comment "probe"', 'iWrite target 1; iApply')
        reachable = model.replace('WriteDataSource en;', 'WriteDataSource data;')
        pattern = self.replay(reachable, write)
        self.assertIn(b'iReset\niWrite data 0b0\niWrite en 0b1\niApply\n'
                      b'iWrite data 0b1\niWrite en 0b0\niApply\n', pattern)
        self.replay(model.replace("1'b1", "1'b0"), probe)
        self.replay(model.replace("1'b1", "1'bx"), probe)
        # An unknown gate can mask reset, leaving ctrl unconstrained.
        child = model.replace('Module Chains {', 'Module Lower { ResetPort rst;')
        self.replay(child + """
Module Chains {
 ResetPort rst; DataInPort en; DataInPort data; DataInPort gate;
 DataMux reset SelectedBy gate {1'b0: rst; 1'b1: 1'b0;}
 Instance u Of Lower {InputPort rst=reset; InputPort en=en; InputPort data=data;}
 DataOutPort q {Source u.q;}
}""", probe)
        for source in (model, model.replace("1'b1", "1'b0").replace('~ctrl', 'ctrl')
                                  .replace('WriteEnSource en;', 'WriteEnSource ~en;')):
            with self.subTest(model=source):
                self.reject_selection_after_reset(source, probe)

    def test_correlated_selection(self):
        probe = HEADER + 'iProc start {} { iReset; iNote -comment "probe" }\niCall start\n'
        for reset in range(4):
            for source in ('data', '~data', 'second'):
                # Each write samples both bits together. A hold adds no state.
                states = {reset}
                for data in (0, 1):
                    for second in (0, 1):
                        other = {'data': data, '~data': 1 - data, 'second': second}[source]
                        states.add(2 * data + other)
                for invert in ('', '~'):
                    with self.subTest(reset=reset, source=source, invert=invert):
                        model = """Module Chains {
 DataInPort en; DataInPort sel; DataInPort data; DataInPort second;
 DataRegister pair[1:0] {WriteDataSource data, %s; WriteEnSource en; ResetValue 2'b%s;}
 LogicSignal choose { %s(pair[1] ^ pair[0]) & sel; }
 DataRegister target { WriteDataSource data; WriteEnSource choose; ResetValue 1'b0; }
 DataOutPort q { Source target; }
}""" % (source, format(reset, '02b'), invert)
                        if any((word in (1, 2)) != bool(invert) for word in states):
                            self.replay(model, probe)
                        else:
                            self.reject_selection_after_reset(model, probe)
        self.replay(model.replace('data, second;', 'data, ~data;')
                    .replace("2'b11", "2'bx1"), probe)

    def test_dependent_selection(self):
        a = "DataRegister a {WriteDataSource en; WriteEnSource en; ResetValue 1'b1;}"
        b = "DataRegister b {WriteDataSource a; WriteEnSource wr; ResetValue 1'b1;}"
        probe = HEADER + 'iProc start {} { iReset; iNote -comment "probe" }\niCall start\n'
        write = probe.replace('iNote -comment "probe"', 'iWrite target 1; iApply')
        for registers in (a + b, b + a):
            with self.subTest(registers=registers):
                model = """Module Chains {
 DataInPort en; DataInPort wr; DataInPort data; DataInPort sel;
 %s
 LogicSignal choose { ~b & sel; }
 DataRegister target { WriteDataSource data; WriteEnSource choose; ResetValue 1'b0; }
 DataOutPort q { Source target; }
}""" % registers
                reachable = model.replace('WriteDataSource en;', 'WriteDataSource data;')
                pattern = self.replay(reachable, write)
                self.assertEqual(pattern.count(b'iApply\n'), 2)
                self.assertIn(b'iWrite data 0b1\n', pattern)
                self.reject_selection_after_reset(model, probe)

                # A and B can only copy one another. With different reset
                # values the target is already selectable at reset.
                ring = model.replace('WriteDataSource en;', 'WriteDataSource b;')
                open_ring = ring.replace("wr; ResetValue 1'b1", "wr; ResetValue 1'b0")
                self.replay(open_ring, probe)
                self.assertEqual(self.replay(open_ring, write).count(b'iApply\n'), 1)
                held = write.replace('iReset;', 'iReset; iState en 0; iState wr 0;')
                self.assertEqual(self.replay(open_ring, held).count(b'iApply\n'), 1)
                self.reject_selection_after_reset(ring, probe)

    def reject_selection_after_reset(self, source, probe):
        icl, pdl = self.root / 'ctrl.icl', self.root / 'probe.pdl'
        icl.write_text(source)
        pdl.write_text(probe)
        cli.SimultaneousChains.run_tool(self, icl, pdl)
        for design in (icl, self.root / 'debug/Chains.icl'):
            output = self.root / 'strict/result.pdl'
            debug = self.root / 'strict/debug/Chains.icl'
            for path in (output, debug):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'keep')
            message = self.run_tool(design, pdl, 'strict/result.pdl', ok=False)
            self.assertIn('target cannot be independently selected after reset', message)
            for path in (output, debug):
                self.assertEqual(path.read_bytes(), b'keep')

    def test_independent_selections(self):
        # §6.4.9(o) requires one assignment isolating each register from
        # every other register, including the addressed write decoder.
        def decoded(expr):
            return DATA.replace('DataRegister other',
                                'LogicSignal decoded { ' + expr + '; } DataRegister other'
                                ).replace('WriteEnSource en2;', 'WriteEnSource decoded;')

        self.replay(decoded('~en & en2'), NOTE)
        self.replay(decoded('~en'), NOTE)
        third = DATA.replace('DataRegister other', """
 LogicSignal parity { en ^ en2; }
 DataRegister third {WriteDataSource p[1]; WriteEnSource parity;}
 DataRegister other""")
        for label, source in [('and', decoded('en & en2')), ('or', decoded('en | en2')),
                              ('collective', third), ('disabled', decoded('en & ~en')),
                              ('address', BANK.replace('we=bus[5]', 'we=bus[4]')),
                              ('always', DATA.replace('WriteEnSource en;', ''))]:
            with self.subTest(label=label):
                self.reject(source, 'independently')

    def test_shared_enable(self):
        commands = 'iPDLLevel 1\niReset; iWrite r 9; iApply; iRead q 0; iApply\n'
        self.replay(DATA, commands)
        self.reject(DATA.replace('WriteEnSource en2;', 'WriteEnSource en;'),
                    'independently', commands)

    def test_register_reset_sources(self):
        for rule, model in [('6.4.8(i)', CLIENT), ('6.4.9(q)', DATA)]:
            for kind in ('ToResetPort', 'ToTRSTPort'):
                with self.subTest(rule=rule, kind=kind):
                    provider = 'Module Provider { ' + kind + ' rst; }\n'
                    source = provider + model.replace(
                        'Module Chains {', 'Module Chains { Instance u Of Provider;')
                    self.replay(source, NOTE)
                    flat = self.root / 'debug/Chains.icl'
                    expected = flat.read_bytes()
                    icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                    cli.SimultaneousChains.run_tool(self, icl, pdl)
                    self.run_tool(flat, pdl, 'rebound/result.pdl')
                    with self.subTest(binding='restored'):
                        self.assertEqual(expected, (self.root / 'rebound/debug/Chains.icl').read_bytes())
                    candidates = ['ResetPort pin;']
                    if kind == 'ToTRSTPort':
                        candidates.append('Instance v Of Provider;')
                    for second in candidates:
                        with self.subTest(second=second):
                            ambiguous = source.replace('Instance u', second + ' Instance u')
                            self.check_flat_binding(ambiguous, source, 'ambiguous')
                            self.replay(ambiguous.replace("ResetValue 4'b0;", '').replace(
                                'ResetValue 0;', ''), NOTE)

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

    def test_address_write_enable(self):
        commands = 'iPDLLevel 1\niReset\niWrite bank.a 9; iApply\n'
        self.assertIn(b'iWrite bus 0b0101001', self.replay(BANK, commands))
        disconnected = BANK.replace('InputPort we=bus[5];', '')
        self.check_flat_binding(disconnected, BANK, 'disconnected WriteEnPort')
        self.check_flat_binding(disconnected.replace('WriteEnPort we;', ''), BANK,
                                'expected one WriteEnPort')

    def test_address_enable_domain(self):
        for control in ('re=bus[6]', 'we=bus[5]'):
            with self.subTest(control=control):
                bad = BANK.replace(control, control[:3] + 'obs[2]')
                self.assertNotEqual(bad, BANK)
                self.check_flat_binding(bad, BANK, 'address and enable must share')

    def test_unused_read_enable_domain(self):
        unused = BANK.replace('DataOutPort out[3:0] {Source group;}', '').replace(
            'CaptureSource bank.out;', '')
        self.check_flat_binding(unused.replace('re=bus[6]', 're=obs[2]'), unused,
                                'address and enable must share')

    def test_explicit_enable_requires_parent_declaration(self):
        for kind, data in [('ReadEnPort', ''), ('WriteEnPort', 'DataInPort d;')]:
            with self.subTest(kind=kind):
                source = f"""Module Leaf {{AddressPort a; {kind} en; {data} DataOutPort q;}}
                  Module Chains {{AddressPort a; {data} {kind} parent;
                    ShiftEnPort se; ScanInPort i; ScanRegister bus {{ScanInSource i;}}
                    ScanOutPort o {{Source bus;}}
                    OneHotDataGroup g {{Instance u Of Leaf {{AddressValue 0; InputPort en=bus;}}}}
                    DataOutPort q {{Source g;}}}}"""
                self.check_flat_binding(source.replace(f'{kind} parent;', ''), source,
                                        f'expected one {kind}')

    def test_parent_address_order(self):
        folder = cli.ROOT / 'tests/cases/ours/pattern_generation/address_domains'
        source = (folder / 'leaf.icl').read_text() + (folder / 'explicit_parent.icl').read_text()
        source = source.replace('Module ExplicitParentAddress', 'Module Chains')
        commands = 'iPDLLevel 1\niReset\niWrite child.r 9; iApply\n'
        expected = self.replay(source, commands)
        self.assertIn(b'iWrite address 0b00000101', expected)
        inherited = source.replace('InputPort a = address;', '')
        self.assertEqual(expected, self.replay(inherited, commands))
        for bits in ('address[0:7]', 'address[6:0],address[0]'):
            bad = source.replace('a = address;', f'a = {bits};')
            self.check_flat_binding(bad, source, 'partial or reordered parent')

    def test_address_instance_enables(self):
        read_only = """Module Leaf {AddressPort a; ReadEnPort re; DataOutPort q;}
          Module Chains {AddressPort a; ReadEnPort re;
            OneHotDataGroup g {Instance u Of Leaf {AddressValue 0;}}
            DataOutPort q {Source g;}}"""
        self.check_flat_binding(read_only.replace('ReadEnPort re;\n', ''), read_only,
                                'expected one ReadEnPort')
        writable = read_only.replace('ReadEnPort re;', 'DataInPort d; WriteEnPort we;')
        self.check_flat_binding(writable.replace('WriteEnPort we;\n', ''), writable,
                                'expected one WriteEnPort')

    def test_addressed_instance_requires_address(self):
        source = """Module C {DataOutPort q {Source 1'b0; Enable 1'b1;}}
          Module Chains {DataInPort d; OneHotDataGroup g {Instance u Of C;}}"""
        self.check_flat_binding(source, source.replace('Of C;', 'Of C {AddressValue 0;}'),
                                'nested Instance requires AddressValue')

    def test_address_read_enable(self):
        commands = 'iPDLLevel 1\niReset\niRead bank.a 0; iApply\n'
        self.assertIn(b'iRead bank.a 0b0000', self.replay(BANK, commands))
        disconnected = BANK.replace('InputPort re=bus[6];', '')
        self.check_flat_binding(disconnected, BANK, 'disconnected ReadEnPort')
        missing = disconnected.replace('ReadEnPort re;', '')
        self.check_flat_binding(missing, BANK, 'expected one ReadEnPort')
        write_only = missing.replace('DataOutPort out[3:0] {Source group;}', '').replace(
            'CaptureSource bank.out;', '')
        self.assertIn(b'iWrite bus 0b0101001', self.replay(
            write_only, 'iPDLLevel 1\niReset\niWrite bank.a 9; iApply\n'))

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

    def test_mux_fanin_bit_precision(self):
        model = CHILD.replace('DataInPort p;', """DataInPort p[1:0]; DataInPort r[1:0];
 DataInPort mode; DataMux m[1:0] SelectedBy mode {1'b0:p; 1'b1:r;}
 DataOutPort observed {Source p[1];}""").replace('InputPort sel=p;', 'InputPort sel=m[0];')
        body = 'iPDLLevel 1\niWrite p[1] 1; iApply; iRead p[1] 1; iApply\n'
        self.replay(model, body)
        self.reject(model, 'interface select', 'iPDLLevel 1\niWrite p[0] 1; iApply\n')

    def test_bound_enable(self):
        model = """Module Leaf {DataInPort p; DataInPort en;
 DataRegister r {WriteDataSource p; WriteEnSource en; ResetValue 0;}}
Module Chains {DataInPort a; DataInPort b; DataInPort p;
 Instance first Of Leaf {InputPort p=p; InputPort en=a;}
 Instance second Of Leaf {InputPort p=p; InputPort en=b;}}"""
        self.replay(model, NOTE)
        self.reject(model.replace('InputPort en=b;', 'InputPort en=a;'), 'independently')

    def test_one_hot_select_fanin(self):
        model = """Module Driver {DataInPort d; DataInPort en;
 DataOutPort q {Source d; Enable en;}}""" + CHILD.replace(
            'Instance child', """Instance a Of Driver {InputPort d=p; InputPort en=spare;}
 OneHotDataGroup pick {Port a.q;} Instance child""").replace('InputPort sel=p;', 'InputPort sel=pick;')
        self.replay(model, NOTE)
        for name in ('p', 'spare'):
            with self.subTest(name=name):
                self.reject(model, 'interface select', f'iPDLLevel 1\niWrite {name} 1; iApply\n')

    def test_segmented_select_write(self):
        model = CHILD.replace('DataInPort p;', 'DataInPort p[3:2]; DataInPort p[1:0];').replace(
            'InputPort sel=p;', 'InputPort sel=p[2];')
        result = self.replay(model, 'iPDLLevel 1\niWrite p[3] 1; iApply\n')
        self.assertIn(b'iWrite p(3) 0b1', result)

    def test_indirect_select_write(self):
        model = CHILD.replace('DataInPort p;', 'DataInPort p; DataOutPort q {Source p;}')
        self.reject(model, 'interface select', 'iPDLLevel 1\niWrite q 1; iApply\n')

    def test_merged_input(self):
        model = """Module Chains {DataInPort p; DataOutPort q {Source p;}
 DataInPort d; DataOutPort o {Source d;}}"""
        body = """iPDLLevel 1
iProcsForModule Chains
iProc load {} {iWrite o 1; iApply}
iProc check {} {iRead p 0; iApply}
iMerge -begin
iCall load
iCall check
iMerge -end
"""
        self.assertIn(b'iRead q 0b0', self.replay(model, body))

    def test_client_unique(self):
        model = network()
        self.replay(model, NOTE)
        self.reject(model.replace('sel[1]', 'sel[0]'), 'uniquely selectable')

    def test_inactive_client(self):
        model = network()
        body = 'iPDLLevel 1\niReset; iWrite c0.value 9; iApply; iRead c0.value 9; iApply\n'
        self.replay(model.replace('InputPort sel = sel[1]', "InputPort sel = 1'b0"), body)
        self.reject(model.replace('InputPort sel = sel[1]', "InputPort sel = 1'b1"),
                    'inactive client', body)

    def test_target_capture(self):
        body = 'iPDLLevel 1\niReset; iRead value 0; iApply\n'
        self.replay(CLIENT, body)
        self.reject(CLIENT.replace('CaptureEnPort ce;', '').replace('Port ce;', ''),
                    'CaptureEnPort', body)

    def test_broadcast_forwarding(self):
        bridge = """Module Bridge {DataInPort d; ToSelectPort s {Source d;}}"""
        model = bridge + CHILD.replace('Instance child', """
 Instance b Of Bridge {InputPort d=p;}
 Instance child""").replace('InputPort sel=p;', 'AllowBroadcastOnScanInterface client; InputPort sel=b.s;')
        self.replay(model, NOTE)
        self.reject(model.replace('ToSelectPort s {Source d;}', 'ToSelectPort s;'), 'ToSelectPort')

    def reset_mux(self, forwarded, vector=False):
        fixture = cli.ROOT / 'tests/cases/ours/pattern_generation/access_link'
        self.flags += ('--bsdl', 'AccessProbe', str(fixture / 'simple.bsdl'), '--model_readback')
        model = (fixture / 'simple.icl').read_text().replace(
            'DataInPort mode;', 'DataInPort mode; ResetPort rst {ActivePolarity 0;} '
            'DataOutPort q[7:0] {Source r;}').replace('ScanInSource si;', 'ScanInSource si; ResetValue 0;')
        gate = "DataMux gate SelectedBy en {1'b0:1'b1;1'b1:global;}"
        bridge = ('Module Bridge {ResetPort global {ActivePolarity 0;} DataInPort en; ' +
                  gate + ' ToResetPort f {Source gate; ActivePolarity 0;}}')
        if forwarded:
            setup = "Instance b Of Bridge {InputPort global=pin; InputPort en=1'b1;}"
        else:
            setup = "LogicSignal en {1'b1;} " + gate.replace('global', 'pin')
        model = model.replace('Module AccessTop {', (bridge if forwarded else '') +
                              'Module Chains {ResetPort pin {ActivePolarity 0;} DataOutPort q[7:0] {Source core.q;} ' + setup)
        model = model.replace('InputPort mode', 'InputPort rst=' + ('b.f' if forwarded else 'gate') +
                              '; InputPort mode')
        if vector:
            model = model.replace('DataMux gate SelectedBy', 'DataMux gate[1:0] SelectedBy').replace(
                "1'b0:1'b1;1'b1:pin;", "1'b0:1'b1,1'b1;1'b1:pin,1'b1;").replace('rst=gate;', 'rst=gate[1];')
        commands = 'iPDLLevel 1\niState core.r 90; iReset; iRead q 0; iApply; iNote [iGetReadData q]\n'
        self.assertIn(b'iNote 0b00000000', self.replay(model, commands))
        invalid = model.replace("en=1'b1", "en=1'b0").replace("en {1'b1;", "en {1'b0;")
        self.reject(invalid, 'TRST', commands)

    def test_reset_mux(self):
        self.reset_mux(False)

    def test_vector_reset_mux(self):
        self.reset_mux(False, vector=True)

    def test_forwarded_reset_mux(self):
        self.reset_mux(True)

    def test_index_parameter(self):
        model = 'Module Chains {Parameter W=3; DataInPort p[$W:0];}'
        self.replay(model, NOTE)
        self.reject(model.replace('W=3', "W=2'b11"), 'unsized parameter')


if __name__ == '__main__':
    unittest.main()
