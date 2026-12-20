#!/usr/bin/env python3
"""Self-constructed standalone client interfaces retain real control events."""
import pathlib
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests'))
from tessent_oracle import origin_files

BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else ROOT / 'build/icl-pattern-generation'
PORTS = '''ScanInPort si; SelectPort sel; CaptureEnPort ce;
  ShiftEnPort se; UpdateEnPort ue; TCKPort ck;'''
INTERFACE = '''ScanInterface client {
    Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;
  }'''
NETWORK = f'''Module ClientTop {{
  {PORTS}
  ScanRegister value[3:0] {{ ScanInSource si; ResetValue 4'b0; }}
  ScanOutPort so {{ Source value[0]; }}
  {INTERFACE}
}}
'''
PDL = '''iPDLLevel 1
iProcsForModule ClientTop
iReset
iWrite value 9; iApply
iRead value 9; iWrite value 6; iApply
iRead value 6; iApply
'''


class ClientScanControls(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = pathlib.Path(temporary.name)

    def run_tool(self, icl, pdl, output='result.pdl', extra=(), ok=True, timeout=45,
                 top='ClientTop'):
        result = subprocess.run([str(BIN), '--icl', str(icl), '--pdl', str(pdl),
                                 '--top_module', top, '--output', str(self.root / output),
                                 '--debug', *map(str, extra)], text=True, capture_output=True, timeout=timeout)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return (self.root / output).read_bytes() if ok else result.stdout + result.stderr

    def replay(self, source, pdl=PDL, reset=False):
        icl, commands = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        commands.write_text(pdl)
        extra = ('--only_release_local_reset', self.root / 'reset.pdl') if reset else ()
        if 'iGetReadData' in pdl or 'iGetStatus' in pdl:
            extra += ('--model_readback',)
        original = self.run_tool(icl, commands, extra=extra)
        flat = self.root / 'debug/ClientTop.icl'
        mode = ('--model_readback',) if '--model_readback' in extra else ()
        self.assertEqual(original, self.run_tool(flat, commands, 'flat/result.pdl', extra=mode))
        self.assertEqual(original, self.run_tool(icl, self.root / 'result.pdl', 'replay/result.pdl', extra=mode))
        if reset:
            self.assertEqual(original, self.run_tool(icl, self.root / 'reset.pdl', 'reset/result.pdl'))
        return original

    def test_unrelated_tap_pins(self):
        expected = self.replay(NETWORK)
        for pins in ('TMSPort m;', 'TMSPort m; ToTMSPort o { Source m; }',
                     'TMSPort m; ToTMSPort o;',
                     'TRSTPort n; ToTRSTPort tr { Source n; }'):
            with self.subTest(pins=pins):
                model = NETWORK.replace(PORTS, pins + PORTS)
                self.assertEqual(expected, self.replay(model))
                strict = self.run_tool(self.root / 'source.icl', self.root / 'source.pdl',
                                       'strict.pdl', extra=('--strict-ieee',))
                self.assertEqual(expected.splitlines()[2:], strict.splitlines()[4:-1])

        # Retain the guard for vectors and signals consumed by another module.
        for pins in ('TMSPort m[1:0];', 'TMSPort m; Instance u Of Child {InputPort x=m;}',
                     'TRSTPort n; Instance u Of Child {InputPort x=n;}'):
            with self.subTest(pins=pins):
                model = NETWORK.replace(PORTS, pins + PORTS)
                if 'Instance' in pins:
                    model += 'Module Child { ' + pins.split()[0] + ' x; }'
                icl = self.root / 'used.icl'
                icl.write_text(model)
                self.assertIn('interface controls require event scheduling integration',
                              self.run_tool(icl, self.root / 'source.pdl', ok=False))
                self.assertEqual(expected, (self.root / 'result.pdl').read_bytes())

    def test_nested_host_branch_selection(self):
        # Every module of this ordered EDA input has one canonical source file.
        origin = 'test/tessent_ijtag/test_multi_from_so_sib/chip_top.icl'
        source = '\n'.join((ROOT / 'tests/cases' / module['path']).read_text()
                           for module in origin_files(ROOT, origin))
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        body = (ROOT / 'tests/cases/pdl_eda/tessent/patterns_ead355c089124c05.pdl').read_text()
        pdl.write_text('iPDLLevel 1\niReset\n' + body + '\niNote [iGetStatus]\n')
        mode = ('--model_readback',)
        original = self.run_tool(icl, pdl, top='chip', extra=mode)
        self.assertIn(b'iNote 0\n', original)
        generated = self.root / 'result.pdl'
        flat = self.root / 'debug/chip.icl'
        for design, pattern, directory in ((flat, pdl, 'flat'), (icl, generated, 'replay'),
                                            (flat, generated, 'flat-replay')):
            self.assertEqual(original, self.run_tool(design, pattern, directory + '/result.pdl',
                                                     top='chip', extra=mode))

        for unsupported in (
            source.replace('ToSelectPort ijtag_to_sel { Source enable; }',
                           'ToSelectPort ijtag_to_sel;'),
            source.replace('InputPort capture_sel = PMC.capture_to_sel;',
                           'InputPort capture_sel = PMC.counter_to_sel;'),
        ):
            icl.write_text(unsupported)
            error = self.run_tool(icl, pdl, top='chip', extra=mode, ok=False)
            self.assertIn('interface controls require event scheduling integration', error)
            self.assertEqual(original, generated.read_bytes())

    def test_nested_sib_client(self):
        origin = ('tessent_2026.2_usage_examples/tessent_example_hybrid_tk_lbist_flow_v2026.2/'
                  'tsdb_outdir/dft_inserted_designs/piccpu_gate1.dft_inserted_design/piccpu.icl')
        icl, pdl = self.root / 'network.icl', self.root / 'source.pdl'
        icl.write_bytes(b'\n'.join((ROOT / 'tests/cases' / item['path']).read_bytes()
                                   for item in origin_files(ROOT, origin)))
        target = 'piccpu_rtl2_tessent_lbist_inst.bist_setup'
        pdl.write_text(f'iPDLLevel 1\niReset\niWrite {target} LongSetup\niApply\n')
        result = self.run_tool(icl, pdl, top='piccpu')
        self.assertEqual(result.count(b'iApply\n'), 4)
        self.assertIn(f'iWrite {target} 0b001'.encode(), result)
        flat = self.root / 'debug/piccpu.icl'
        self.assertEqual(result, self.run_tool(flat, pdl, 'flat/result.pdl', top='piccpu'))
        self.assertEqual(flat.read_bytes(), (self.root / 'flat/debug/piccpu.icl').read_bytes())
        self.assertEqual(result, self.run_tool(icl, self.root / 'result.pdl',
                                               'replay/result.pdl', top='piccpu'))

    def test_host_shift_control_isolation(self):
        # The downstream client has shift enable, no select, and a shared active-low reset.
        reset = 'ResetPort rst { ActivePolarity 0; }'
        source = f'''Module Host {{ {PORTS} {reset}
          ScanInPort ret; ScanOutPort send {{ Source si; }} ToShiftEnPort hold;
          ScanMux branch SelectedBy opened {{ 1'b1: ret; 1'b0: si; }}
          ScanRegister opened {{ ScanInSource branch; CaptureSource opened; ResetValue 0; }}
          ScanOutPort so {{ Source opened; }} {INTERFACE}
          ScanInterface host {{ Port send; Port ret; Port hold; }}
        }}
        Module Side {{ ScanInPort si; ShiftEnPort se; TCKPort ck; {reset}
          ScanRegister value {{ ScanInSource si; CaptureSource value; ResetValue 1; }}
          ScanOutPort so {{ Source value; }}
          ScanInterface client {{ Port si; Port so; Port se; Port ck; Port rst; }}
        }}
        Module ClientTop {{ {PORTS} {reset}
          Instance h Of Host {{ InputPort si = si; InputPort sel = sel; InputPort ce = ce;
            InputPort se = se; InputPort ue = ue; InputPort ck = ck; InputPort rst = rst;
            InputPort ret = side.so; }}
          Instance side Of Side {{ InputPort si = h.send; InputPort se = h.hold;
            InputPort ck = ck; InputPort rst = rst; }}
          ScanOutPort so {{ Source h.so; }} {INTERFACE}
        }}'''
        first = 'iReset; iRead h.opened 0; iWrite h.opened 1; iApply; '
        plain = source[:source.index('Instance side')] + source[source.index('ScanOutPort so { Source h.so;'):]
        plain = plain.replace('InputPort ret = side.so;', '').replace('1\'b1: ret;', "1'b1: si;")
        plain = plain.replace('ScanInterface host { Port send; Port ret; Port hold; }', '')
        self.assertEqual(self.replay(plain, first), self.replay(source, first))
        body = first + ('iRead side.value 1; iWrite side.value 0; iApply; '
                        'iRead side.value 0; iWrite h.opened 0; iApply; '
                        'iReset; iWrite h.opened 1; iApply; iRead side.value 1; iApply; '
                        'iNote [iGetStatus];')
        result = self.replay(source, body)
        self.assertIn(b'iNote 0\n', result)
        flat = self.root / 'debug/ClientTop.icl'
        before = flat.read_bytes()
        for bad in (source.replace('se = h.hold', 'se = ~h.hold'),
                    source.replace('ret = side.so', 'ret = si'),
                    source.replace('hold;', "hold { Source 1'bx; }", 1)):
            icl = self.root / 'bad.icl'
            icl.write_text(bad)
            self.run_tool(icl, self.root / 'source.pdl', extra=('--model_readback',), ok=False)
            self.assertEqual(result, (self.root / 'result.pdl').read_bytes())
            self.assertEqual(before, flat.read_bytes())

    def test_nested_host_without_a_receiver(self):
        host = '''Module Host {
          ScanInPort ret; ScanOutPort send { Source value[0]; }
          ToSelectPort gate { Source 1'b0; }
          ScanRegister value[3:0] { ScanInSource ret; CaptureSource value; ResetValue 0; }
          ScanInterface fwd { Port ret; Port send; Port gate; }
        }'''
        top = NETWORK.replace('ScanRegister value[3:0] { ScanInSource si; ResetValue 4\'b0; }',
                              'Instance orphan Of Host { InputPort ret = si; }')
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(host + top.replace('Source value[0];', 'Source orphan.send;'))
        pdl.write_text('iReset; iWrite orphan.value 9; iApply;')
        self.assertIn('interface controls require event scheduling integration',
                      self.run_tool(icl, pdl, ok=False))

    def test_implicit_host_select_tracks_return_path(self):
        sib = f'''Module Sib {{ {PORTS}
          ScanInPort ret; ToSelectPort selected;
          ScanMux branch SelectedBy opened {{ 1'b0: si; 1'b1: ret; }}
          ScanRegister opened {{ ScanInSource branch; CaptureSource opened; ResetValue 0; }}
          ScanOutPort so {{ Source opened; }}
          {INTERFACE}
          ScanInterface host {{ Port ret; Port selected; }}
        }}'''
        controls = 'InputPort ck = ck; InputPort ce = ce; InputPort se = se; InputPort ue = ue;'
        source = (NETWORK.replace('ClientTop', 'Leaf').replace("ResetValue 4'b0;",
                                                               'CaptureSource value; ResetValue 0;')
                  + sib + f'''Module ClientTop {{ {PORTS}
                    Instance bridge Of Sib {{ InputPort si = si; InputPort ret = leaf.so;
                                              InputPort sel = sel; {controls} }}
                    Instance leaf Of Leaf {{ InputPort si = si; InputPort sel = bridge.selected;
                                             {controls} }}
                    ScanOutPort so {{ Source bridge.so; }} {INTERFACE}
                  }}''')
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        pdl.write_text('iPDLLevel 1; iReset; iWrite leaf.value 9; iApply; '
                       'iRead leaf.value 9; iApply; iNote [iGetReadData leaf.value -bin]; '
                       'iNote [iGetStatus];')
        mode = ('--model_readback',)
        result = self.run_tool(icl, pdl, extra=mode)
        self.assertIn(b'iNote 0b1001\niNote 0\n', result)
        flat = self.root / 'debug/ClientTop.icl'
        generated = self.root / 'result.pdl'
        for design, pattern, directory in ((flat, pdl, 'flat'), (icl, generated, 'replay'),
                                            (flat, generated, 'flat-replay')):
            self.assertEqual(result, self.run_tool(design, pattern, directory + '/result.pdl',
                                                   extra=mode))
        marker = r',\"broadcast_declarations_known\":true'
        self.assertIn(marker, flat.read_text())
        legacy = self.root / 'legacy.icl'
        legacy.write_text(flat.read_text().replace(marker, ''))
        self.assertIn('interface controls require event scheduling integration',
                      self.run_tool(legacy, pdl, extra=mode, ok=False))
        for unsupported in (
            source.replace('ToSelectPort selected;', "ToSelectPort selected { Source 1'bx; }"),
            source.replace('Instance leaf Of Leaf {', 'Instance leaf Of Leaf { '
                           'AllowBroadcastOnScanInterface client;'),
            source.replace('InputPort ret = leaf.so;', 'InputPort ret = si;'),
        ):
            icl.write_text(unsupported)
            self.assertIn('interface controls require event scheduling integration',
                          self.run_tool(icl, pdl, extra=mode, ok=False))
            self.assertEqual(result, generated.read_bytes())
        before, leaf = source.split('Instance leaf Of Leaf')
        icl.write_text(before + 'Instance leaf Of Leaf' +
                       leaf.replace('InputPort ce = ce;', "InputPort ce = 1'b1;"))
        pdl.write_text('iReset; iState bridge.opened 1; iState leaf.value 9; iRunLoop 1;')
        self.assertIn('idle implicit selection requires one proven route',
                      self.run_tool(icl, pdl, ok=False))
        self.assertEqual(result, generated.read_bytes())

    def nested(self, connection='sel'):
        child = NETWORK.replace('ClientTop', 'Child')
        parent = f'''Module ClientTop {{
  {PORTS}
  DataInPort enable;
  Instance child Of Child {{
    InputPort si = si; InputPort sel = {connection};
    InputPort ce = ce; InputPort se = se; InputPort ue = ue; InputPort ck = ck;
  }}
  ScanOutPort so {{ Source child.so; }}
  {INTERFACE}
}}
'''
        return child + parent

    def test_override_capture(self):
        source = self.override_model()
        self.replay(source, 'iPDLLevel 1\niReset; iOverrideScanInterface child.client -capture off -update on; '
                            'iWrite child.value 9; iApply; '
                            'iOverrideScanInterface child.client -capture on; '
                            'iRead child.value 9; iApply; iNote [iGetReadData child.value]\n')
        self.assertIn(b'iNote 0b1001', (self.root / 'result.pdl').read_bytes())
        self.override_error(source, 'iOverrideScanInterface child.client -capture off; '
                            'iRead child.value 0; iApply', 'capture disabled')
        self.override_error(source.replace('InputPort ce = cap;', 'InputPort ce = ce;'),
                            'iOverrideScanInterface child.client -capture off', 'data driver')

    def override_model(self):
        return (self.nested().replace('DataInPort enable;', 'DataInPort cap; DataInPort upd;')
                .replace('InputPort ce = ce;', 'InputPort ce = cap;')
                .replace('InputPort ue = ue;', 'InputPort ue = upd;')
                .replace("ResetValue 4'b0;", "CaptureSource value; ResetValue 4'b0;")
                .replace('ScanOutPort so { Source value[0]; }',
                         'ScanOutPort so { Source value[0]; } DataOutPort q[3:0] {Source value;}')
                .replace('ScanOutPort so { Source child.so; }',
                         'ScanOutPort so { Source child.so; } DataOutPort q[3:0] {Source child.q;}'))

    def override_error(self, source, body, diagnostic):
        icl, pdl = self.root / 'bad.icl', self.root / 'bad.pdl'
        icl.write_text(source)
        pdl.write_text('iPDLLevel 1\niReset; ' + body + '\n')
        output = self.root / 'result.pdl'
        output.write_bytes(b'keep')
        self.assertIn(diagnostic, self.run_tool(icl, pdl, ok=False))
        self.assertEqual(output.read_bytes(), b'keep')

    def test_override_update(self):
        source = self.override_model()
        body = """iPDLLevel 1
iReset
iOverrideScanInterface child.client -capture on -update on
iWrite child.value 10; iApply
iOverrideScanInterface child.client -update off
iRead child.value 10; iApply
iRead q 10; iApply; iNote [iGetReadData q]
iOverrideScanInterface child.client -update on
iWrite child.value 5; iApply
iRead q 5; iApply; iNote [iGetReadData q]
"""
        result = self.replay(source, body)
        self.assertIn(b'iNote 0b1010', result)
        self.assertIn(b'iNote 0b0101', result)
        self.override_error(source, 'iOverrideScanInterface child.client -update off; '
                            'iWrite child.value 1; iApply', 'update disabled')
        self.override_error(source.replace('InputPort ue = upd;', 'InputPort ue = ue;'),
                            'iOverrideScanInterface child.client -update on', 'data driver')

    def test_override_sticky(self):
        source = self.override_model()
        body = ('iOverrideScanInterface child.client -capture off -update on; '
                'iWrite child.value 3; iApply; iOverrideScanInterface child.client -update off; '
                'iRead child.value 3; iApply')
        self.override_error(source, body, 'capture disabled')
        result = self.replay(source, 'iPDLLevel 1\niPrefix child; iOverrideScanInterface client '
                             '-capture off; iPrefix -; iNote ready\n')
        self.assertNotIn(b'iApply', result)
        self.assertIn(b'child.client -capture off', result)

    def broadcast_model(self, width=4):
        return """Module Cell {
 Parameter W=4; ScanInPort si; SelectPort sel;
 ScanRegister value[$W-1:0] { ScanInSource si; CaptureSource value; ResetValue 0; }
 ScanOutPort so {Source value[0];} DataOutPort q[$W-1:0] {Source value;}
 ScanInterface client {Port si; Port so; Port sel;}
}
Module ClientTop {
 """ + PORTS + """
 DataInPort follow;
 Instance a Of Cell {AllowBroadcastOnScanInterface client; InputPort si=si; InputPort sel=sel;}
 Instance b Of Cell {AllowBroadcastOnScanInterface client; InputPort si=si; InputPort sel=follow;
 Parameter W=""" + str(width) + """;}
 ScanOutPort so {Source a.so;} DataOutPort mirror[""" + str(width-1) + """:0] {Source b.q;}
 """ + INTERFACE + "}"

    broadcast = 'iOverrideScanInterface a.client b.client -broadcast '

    def test_broadcast_loaded_bits(self):
        for width in (4, 2):
            with self.subTest(width=width):
                commands = "iPDLLevel 1\niReset; " + self.broadcast + "on; "
                for value in (9, 6):
                    expected = value >> (4 - width)
                    commands += (f'iWrite a.value 0b{value:04b}; iApply; iRead mirror {expected}; '
                                 'iApply; iNote [iGetReadData mirror]; ')
                commands += (self.broadcast + "off; iWrite a.value 0b1111; iApply; "
                             f"iRead mirror {expected}; iApply; iNote [iGetReadData mirror]\n")
                result = self.replay(self.broadcast_model(width), commands)
                samples = [line for line in result.decode().splitlines() if line.startswith('iNote 0b')]
                self.assertEqual(samples, [f'iNote 0b{v >> (4-width):0{width}b}' for v in (9, 6, 6)])
                self.assertNotIn(b'iWrite b.value', result)

    def test_broadcast_constraints(self):
        source = self.broadcast_model()
        start = self.broadcast + 'on; '
        self.override_error(source.replace('AllowBroadcastOnScanInterface client;', '', 1),
                            start, 'permission')
        self.override_error(self.broadcast_model(5), start + 'iWrite a.value 0b1111; iApply',
                            'longer')
        self.override_error(source.replace('DataInPort follow;', 'DataInPort follow; ScanInPort other;')
                            .replace('si=si; InputPort sel=follow', 'si=other; InputPort sel=follow'),
                            start, 'common')
        for request, error in [('iWrite b.value 0b1001', 'shadow'), ('iWrite a.value 0b01', 'width'),
                               ('iWrite follow 0', 'broadcast')]:
            with self.subTest(request=request):
                self.override_error(source, start + request + '; iApply', error)

    def test_broadcast_operand_width(self):
        source = self.broadcast_model()
        self.override_error(source, self.broadcast + 'on; iWrite a.value 1; iApply', 'width')
        self.replay(source, 'iPDLLevel 1\niReset; ' + self.broadcast + 'on; iWrite a.value 9; iApply\n')
        model = source.replace('Parameter W=4;', "Parameter W=4; Enum Values {Full=4'b0010;}", 1)
        model = model.replace('ScanInSource si;', 'ScanInSource si; RefEnum Values;')
        body = self.broadcast + 'on; iWrite a.value Full; iApply'
        commands = 'iPDLLevel 1\niReset; ' + body + '\n'
        expected = self.replay(model, commands)
        self.assertEqual(expected, self.replay(model.replace("4'b0010", "2"), commands))
        self.override_error(model.replace("4'b0010", "2'b10"), body, 'width')

    def multi_model(self):
        ports = """ScanInPort si[1:0]; SelectPort sel; CaptureEnPort ce;
 ShiftEnPort se; UpdateEnPort ue; TCKPort ck;"""
        interface = """ScanInterface client {
 Chain first { Port si[0]; Port so[0]; }
 Chain second { Port si[1]; Port so[1]; }
 Port sel; Port ce; Port se; Port ue; Port ck;
}"""
        return "Module Cell {" + ports + """
 ScanRegister high[3:0] {ScanInSource si[1]; CaptureSource high; ResetValue 4'b0;}
 ScanRegister low[1:0] {ScanInSource si[0]; CaptureSource low; ResetValue 2'b0;}
 ScanOutPort so[1:0] {Source high[0], low[0];}
 DataOutPort q[5:0] {Source high,low;}
 """ + interface + "} Module ClientTop {" + ports + """
 DataInPort follow; DataInPort cap;
 Instance a Of Cell {AllowBroadcastOnScanInterface client; InputPort si=si; InputPort sel=sel;
  InputPort ce=cap; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 Instance b Of Cell {AllowBroadcastOnScanInterface client; InputPort si=si; InputPort sel=follow;
  InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 ScanOutPort so[1:0] {Source a.so;} DataOutPort mirror[5:0] {Source b.q;}
 """ + interface + "}"

    def test_broadcast_multiple_chains(self):
        model = self.multi_model()
        body = ("iPDLLevel 1\niReset; iOverrideScanInterface a.client -capture on; "
                + self.broadcast + "on; iWrite a.high 0b1001; iWrite a.low 0b10; iApply -together; "
                "iRead mirror 38; iApply; iNote [iGetReadData mirror]\n")
        self.assertIn(b'iNote 0b100110', self.replay(model, body))

    def test_capture_multiple_chains(self):
        source = self.multi_model()
        prefix = self.broadcast + "off; iOverrideScanInterface a.client -capture off; "
        for name in ('high', 'low'):
            self.override_error(source, prefix + f'iRead a.{name} 0; iApply', 'capture disabled')
        result = self.replay(source, "iPDLLevel 1\niReset; " + prefix +
                             "iWrite a.high 9; iWrite a.low 2; iApply -together; "
                             "iOverrideScanInterface a.client -capture on; "
                             "iRead a.high 9; iRead a.low 2; iApply; iNote [iGetStatus]\n")
        self.assertIn(b'iNote 0', result)

    def test_broadcast_explicit_selection(self):
        commands = ('iPDLLevel 1\niReset; ' + self.broadcast +
                    'off; iWrite a.value 0b1010; iApply; iRead mirror 0; iApply; '
                    'iNote [iGetReadData mirror]; ' + self.broadcast +
                    'on; iWrite a.value 0b0101; iApply; iRead mirror 5; iApply; '
                    'iNote [iGetReadData mirror]\n')
        result = self.replay(self.broadcast_model(), commands)
        self.assertIn(b'iNote 0b0000', result)
        self.assertIn(b'iNote 0b0101', result)

    def test_conflicting_and_queued_overrides(self):
        source = self.override_model()
        self.override_error(source.replace('InputPort ue = upd;', 'InputPort ue = cap;'),
                            'iOverrideScanInterface child.client -capture off -update on; '
                            'iWrite child.value 9; iApply', 'conflicting')
        self.override_error(source, 'iWrite child.value 9; '
                            'iOverrideScanInterface child.client -update off; iApply',
                            'update disabled')
        self.override_error(self.broadcast_model(), 'iWrite b.value 0b0011; ' +
                            self.broadcast + 'on; iApply', 'shadow')

    def test_shared_driver_conflict(self):
        source = self.multi_model().replace('InputPort ce=ce;', 'InputPort ce=cap;')
        self.override_error(source, 'iOverrideScanInterface a.client -capture off; '
                            'iOverrideScanInterface b.client -capture on', 'conflicting')
        self.replay(source, 'iPDLLevel 1\niOverrideScanInterface a.client b.client -capture off; '
                    'iOverrideScanInterface a.client b.client -capture on; iNote ready\n')

    def test_disable_releases_selector(self):
        commands = ('iPDLLevel 1\niReset; ' + self.broadcast +
                    'on; iWrite a.value 0b1010; iApply; ' + self.broadcast +
                    'off; iWrite follow 0; iApply; iWrite a.value 0b0101; iApply; '
                    'iRead mirror 10; iApply; iNote [iGetReadData mirror]\n')
        self.assertIn(b'iNote 0b1010', self.replay(self.broadcast_model(), commands))

    def idle_network(self):
        source = self.nested("1'b1")
        source = source.replace('ScanInSource si; ResetValue',
                                'ScanInSource si; CaptureSource value[2:0], value[3]; ResetValue')
        source = source.replace('InputPort ce = ce;', "InputPort ce = 1'b1;")
        source = source.replace('InputPort se = se;', "InputPort se = 1'b0;")
        source = source.replace('InputPort ue = ue;', "InputPort ue = 1'b1;")
        source = source.replace('ScanOutPort so { Source value[0]; }',
                                'ScanOutPort so { Source value[0]; } DataOutPort q[3:0] { Source value; }')
        source = source.replace('ScanOutPort so { Source child.so; }',
                                'ScanOutPort so { Source child.so; } DataOutPort observed[3:0] { Source child.q; }')
        return source

    def test_idle_without_tap_or_implicit_reset(self):
        for source in (NETWORK, NETWORK.replace(INTERFACE, ''),
                       NETWORK.replace(INTERFACE, '').replace(PORTS, 'ScanInPort si;')):
            with self.subTest(source=source):
                body = ('iPDLLevel 1; iRunLoop 2; '
                        'iState value 9 -LastReadValue; iRunLoop 0x100000000 -tck; '
                        'iNote [iGetReadData value -dec];\n')
                output = self.replay(source, body)
                self.assertIn(b'iRunLoop 2 -tck', output)
                self.assertIn(b'iRunLoop 4294967296 -tck', output)
                self.assertIn(b'iNote 9', output)
                self.assertNotIn(b'iReset', output)
                self.assertNotIn(b'iApply', output)

    def test_elapsed_client_wait_counts_real_child_edges_and_keeps_history(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(self.idle_network().replace("ResetValue 4'b0", "ResetValue 4'b1000"))
        pdl.write_text("""iPDLLevel 1
iReset
iRead observed 0; iApply
iRunLoop -time 250ns
iNote [iGetReadData observed -dec]; iNote [iGetStatus -clear]
iRead observed 4; iApply
iNote [iGetReadData observed -dec]; iNote [iGetStatus]
iRunLoop -time 0ns
iRunLoop -time 0.2us
iRead observed 1; iApply
iNote [iGetReadData observed -dec]
iRunLoop -time 200.000000001ns
iRead observed 8; iApply
iNote [iGetReadData observed -dec]; iNote [iGetStatus]
""")
        active = ('--model_readback', '--active_tck_period', '100')
        reset = self.root/'reset.pdl'
        output = self.run_tool(icl, pdl, extra=(*active, '--only_release_local_reset', reset))
        self.assertEqual([line for line in output.splitlines() if line.startswith(b'iRunLoop')],
                         [b'iRunLoop %d -tck' % n for n in (3, 0, 2, 3)])
        self.assertEqual([line for line in output.splitlines() if line.startswith(b'iNote ')
                          and line[6:7].isdigit()],
                         [b'iNote %d' % n for n in (8, 1, 4, 0, 1, 8, 0)])
        self.assertEqual(reset.read_bytes(), pdl.read_bytes())
        for source in (icl, self.root/'debug/ClientTop.icl'):
            self.assertEqual(output, self.run_tool(source, reset, 'flat/result.pdl', extra=active))
            self.assertEqual(output, self.run_tool(source, self.root/'result.pdl', 'replay/result.pdl',
                                                   extra=('--model_readback',)))

    def test_elapsed_client_wait_rounds_once_and_handles_long_periodic_runs(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(self.idle_network())
        pdl.write_text("""iPDLLevel 1
iReset; iState child.value 8
iRunLoop -time 1844674407370955161500ns
iRead observed 4; iApply; iNote [iGetReadData observed -dec]
""")
        result = self.run_tool(icl, pdl, extra=('--model_readback', '--active_tck_period', '100'))
        self.assertIn(b'iRunLoop 18446744073709551615 -tck\n', result)
        self.assertIn(b'iNote 4\n', result)

    def gated_idle_network(self, invert=''):
        source = self.idle_network().replace('DataInPort enable;', """DataInPort enable;
  ClockMux gated SelectedBy enable { 1'b0: 1'b0; 1'b1: ck; }
  Instance gate Of Gate { InputPort incoming = gated; }""")
        source = source.replace('InputPort ck = ck;', 'InputPort ck = gate.out;')
        return ('Module Gate { ClockPort incoming; ToTCKPort out { Source '
                + invert + 'incoming; } } ' + source)

    def replay_elapsed(self, icl, pdl):
        mode = ('--model_readback', '--active_tck_period', '100')
        output = self.run_tool(icl, pdl, extra=mode)
        self.assertEqual(output, self.run_tool(self.root/'debug/ClientTop.icl', pdl, 'flat/result.pdl', extra=mode))
        self.assertEqual(output, self.run_tool(icl, self.root/'result.pdl', 'replay/result.pdl',
                                               extra=('--model_readback',)))
        return output

    def test_elapsed_client_wait_observes_callback_endpoint_once(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(self.idle_network().replace('DataInPort enable;', """DataInPort enable;
  DataRegister sample[3:0] {
    ReadCallBack ClientTop collect <D> <R>; ReadDataSource child.q; ResetValue 0;
  }
  DataOutPort shadow[3:0] { Source sample; }"""))
        pdl.write_text("""iPDLLevel 1
iProcsForModule ClientTop
iProc collect {expected reg} {
  if {$reg ne "sample"} {error callback_register}
  iRunLoop -time 101ns
  iRead observed $expected; iApply
  iNote actual=[iGetReadData observed -bin]
}
iProc sample_once {} {iRead sample[1] 0; iApply}
iReset; iRead sample 0; iReset
iState child.value 8
iMerge -begin; iCall sample_once; iMerge -end
iNote errors=[iGetStatus -clear]; iNote remaining=[iGetStatus]
iRead shadow 0bx; iApply; iNote shadow=[iGetReadData shadow -bin]
""")
        output = self.replay_elapsed(icl, pdl)
        self.assertEqual(output.count(b'iRunLoop 2 -tck'), 1)
        self.assertEqual([line for line in output.splitlines() if line.startswith(b'iNote ') and b'=' in line],
                         [b'iNote actual=0b0010', b'iNote errors=1', b'iNote remaining=0',
                          b'iNote shadow=0bxxxx'])

        # An unused write callback cannot affect the observed endpoint.
        icl.write_text(icl.read_text().replace('DataInPort enable;', '''DataInPort enable;
  DataRegister drive { WriteCallBack ClientTop store <D>; }'''))
        self.assertEqual(output, self.replay_elapsed(icl, pdl))
        pdl.write_text(pdl.read_text().replace("iState child.value 8",
                                               "iTake child.value; iState child.value 8"))
        before = (self.root/'debug/ClientTop.icl').read_bytes()
        message = self.run_tool(icl, pdl, extra=('--model_readback', '--active_tck_period', '100'), ok=False)
        self.assertIn('reserved resource child.value', message)
        self.assertEqual(output, (self.root/'result.pdl').read_bytes())
        self.assertEqual(before, (self.root/'debug/ClientTop.icl').read_bytes())

    def test_elapsed_client_wait_retains_partial_reads_across_release(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(self.gated_idle_network())
        pdl.write_text("""iPDLLevel 1
iReset; iState enable 0; iTake child.value; iState child.value 8
iRead observed[3] 0; iApply
iRunLoop -time 250ns
iNote previous=[iGetReadData observed -bin]
iRelease child.value; iState enable 1
iRunLoop -time 1ns
iRead observed[1:0] 0; iRead observed[0] 0bx; iApply
iNote history=[iGetReadData observed -bin]
iNote mismatch=[iGetMiscompares observed -bin]
iNote count=[iGetStatus -clear]; iNote remaining=[iGetStatus]
""")
        output = self.replay_elapsed(icl, pdl)
        self.assertEqual([line for line in output.splitlines() if line.startswith(b'iNote ') and b'=' in line],
                         [b'iNote previous=0b1xxx', b'iNote history=0b1x01', b'iNote mismatch=0b1x00',
                          b'iNote count=1', b'iNote remaining=0'])

    def test_elapsed_client_wait_replays_gated_and_inverted_clock_edges(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        # The inverted child updates from its unknown shift shadow before
        # the first capture. Subsequent rotations keep that value unknown.
        for invert, expected in (('', b'0b0010'), ('~', b'0bxxxx')):
            with self.subTest(invert=invert):
                icl.write_text(self.gated_idle_network(invert))
                pdl.write_text("""iPDLLevel 1
iReset; iState enable 0; iState child.value 8
iRunLoop -time 250ns
iRead observed; iApply; iNote [iGetReadData observed -bin]
iState enable 1; iRunLoop -time 101ns
iNote [iGetReadData observed -bin]
iRead observed; iApply; iNote [iGetReadData observed -bin]
""")
                output = self.replay_elapsed(icl, pdl)
                notes = [line.split()[1] for line in output.splitlines() if line.startswith(b'iNote 0b')]
                self.assertEqual(notes, [b'0b1000', b'0b1000', expected])
                self.assertIn(b'iRunLoop 3 -tck', output)
                self.assertIn(b'iRunLoop 2 -tck', output)

    def test_elapsed_client_wait_preserves_unwritten_data_register(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(NETWORK.replace('ScanInPort si;', """ScanInPort si;
  DataInPort data; DataInPort enable;
  DataRegister stored { WriteDataSource data; WriteEnSource enable; ResetValue 1'b0; }
  DataOutPort observed { Source stored; }"""))
        pdl.write_text("""iPDLLevel 1
iReset; iWrite stored 1; iApply
iRead observed 1; iApply; iRunLoop -time 101ns
iNote [iGetReadData observed -dec]
iRead observed 1; iApply; iNote [iGetStatus]
""")
        output = self.replay_elapsed(icl, pdl)
        self.assertIn(b'iRunLoop 2 -tck', output)
        self.assertIn(b'iNote 1', output)
        self.assertIn(b'iNote 0', output)

    def test_elapsed_client_wait_latches_updated_child_data(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        icl.write_text(self.idle_network().replace('DataInPort enable;', """DataInPort enable;
  DataRegister stored { WriteDataSource child.q[0]; WriteEnSource enable; ResetValue 1'b0; }
  DataOutPort saved { Source stored; }"""))
        pdl.write_text("""iPDLLevel 1
iReset; iState child.value 8; iState enable 1
iRead saved 0; iApply
iRunLoop -time 100ns
iNote [iGetReadData saved -dec]
iRead observed 1; iRead saved 1; iApply
iNote [iGetReadData saved -dec]; iNote [iGetStatus]
iState enable 0; iRunLoop -time 100ns
iRead observed 2; iRead saved 1; iApply; iNote [iGetStatus]
""")
        output = self.replay_elapsed(icl, pdl)
        self.assertEqual([line for line in output.splitlines() if line.startswith(b'iNote ')
                          and line[6:7].isdigit()],
                         [b'iNote 0', b'iNote 1', b'iNote 0', b'iNote 0'])
        self.assertEqual(output.count(b'iRunLoop 1 -tck'), 2)

    def test_elapsed_client_wait_rejects_ambiguous_timing_and_held_state(self):
        icl, pdl = self.root/'source.icl', self.root/'source.pdl'
        out, debug = self.root/'result.pdl', self.root/'debug/ClientTop.icl'
        debug.parent.mkdir()
        out.write_bytes(b'prior output')
        debug.write_bytes(b'prior debug')
        active = ('--active_tck_period', '100')
        for source, body, flags, message in (
            (NETWORK.replace('TCKPort ck;', '').replace('Port ck;', ''),
             'iRunLoop -time 1ns', active, 'TCK'),
            (NETWORK.replace('TCKPort ck;', 'TCKPort ck; TCKPort other;'),
             'iRunLoop -time 1ns', active, 'TCK'),
            (NETWORK.replace('TCKPort ck;', 'TCKPort ck; ClockPort other;'),
             'iRunLoop -time 1ns', active, 'clock'),
            (NETWORK.replace('TCKPort ck;', 'TCKPort ck; Alias tick = ck;'),
             'iRunLoop -time 1ns', active, 'free TCK level'),
            (NETWORK.replace('TCKPort ck;', 'TCKPort ck; ToClockPort slow { Source ck; FreqDivider 2; }'),
             'iRunLoop -time 1ns', active, 'frequency changes'),
            (NETWORK.replace('TCKPort ck;', 'TCKPort ck; ToTCKPort out { Source ck; } Alias tick = out;'),
             'iRunLoop -time 1ns', active, 'free TCK level'),
            (NETWORK.replace(INTERFACE, ''), 'iRunLoop -time 1ns', active, 'bound root'),
            (NETWORK, 'iRunLoop -time 1ns', (), 'absolute period'),
            (NETWORK, 'iRunLoop -time 1ns', (*active, '--physical_pdl'), 'TAP'),
            (NETWORK, 'iRunLoop -time 1844674407370955161501ns', active, 'exceeds 64 bits'),
            (NETWORK, 'iWrite value 3; iRunLoop -time 1ns', active, 'unapplied'),
            (self.idle_network(), 'iTake child.value; iState child.value 8; iRunLoop -time 400ns',
             active, 'reserved'),
        ):
            with self.subTest(body=body, flags=flags, message=message):
                icl.write_text(source)
                pdl.write_text('iReset; '+body+'\n')
                self.assertIn(message, self.run_tool(icl, pdl, extra=flags, ok=False))
                self.assertEqual(out.read_bytes(), b'prior output')
                self.assertEqual(debug.read_bytes(), b'prior debug')

    def test_idle_actual_child_capture_and_update(self):
        body = ('iReset; iState child.value 8; iRunLoop 1; '
                'iRead observed 1; iApply; iRunLoop 2; iRead observed 4; iApply;\n')
        output = self.replay(self.idle_network(), body)
        self.assertEqual(output.count(b'iRunLoop'), 2)
        self.assertIn(b'iRead observed 0b0001', output)
        self.assertIn(b'iRead observed 0b0100', output)

    def test_idle_known_and_unknown_clock_gates(self):
        # Explicit ToTCKPort Source is the existing lowered-model gate extension.
        source = self.gated_idle_network()
        body = ('iReset; iState enable 0; iState child.value 8; iRunLoop 2; '
                'iRead observed 8; iApply; iState enable 1; iRunLoop 1; '
                'iRead observed 1; iApply;\n')
        self.replay(source, body)
        self.replay(source, 'iReset; iState enable 0bX; iState child.value 8; '
                    'iRunLoop 1;\n')

    def test_inverted_forwarding_updates_before_first_capture(self):
        inverted = self.idle_network().replace(
            'DataInPort enable;',
            'DataInPort enable; Instance clock_forward Of ClockForward { InputPort incoming = ck; }')
        inverted = ('Module ClockForward { ClockPort incoming; ToTCKPort out { Source ~incoming; } } '
                    + inverted)
        inverted = inverted.replace('InputPort ck = ck;', 'InputPort ck = clock_forward.out;')
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(inverted)
        pdl.write_text('iPDLLevel 1; iReset; iState child.value 8; '
                       'iRead observed; iApply; iNote [iGetReadData observed -bin]; '
                       'iRunLoop 1; iRead observed; iApply; iNote [iGetReadData observed -bin]')
        modeled = ('--model_readback',)
        output = self.run_tool(icl, pdl, extra=modeled)
        self.assertIn(b'iNote 0b1000\n', output)
        self.assertIn(b'iNote 0bxxxx\n', output)
        self.assertEqual(output, self.run_tool(self.root / 'debug/ClientTop.icl', pdl,
                                              'flat/result.pdl', extra=modeled))
        self.assertEqual(output, self.run_tool(icl, self.root / 'result.pdl',
                                              'replay/result.pdl', extra=modeled))

    def test_idle_failures_preserve_pattern_and_debug(self):
        wide = (self.idle_network().replace('[3:0]', '[4096:0]')
                .replace("ResetValue 4'b0", 'ResetValue 0')
                .replace('value[2:0], value[3]', 'value[4095:0], value[4096]'))
        cases = (
            (self.idle_network(),
             'iReset; iTake child.value; iState child.value 8; iRunLoop 1;',
             'reserved'),
            (wide,
             'iReset; iState child.value 1; iRunLoop 18446744073709551615;',
             'resource limit'),
        )
        for source, body, message in cases:
            with self.subTest(message=message):
                icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                icl.write_text(source)
                pdl.write_text(body)
                output, debug = self.root / 'result.pdl', self.root / 'debug/ClientTop.icl'
                debug.parent.mkdir(exist_ok=True)
                output.write_bytes(b'previous pattern\n')
                debug.write_bytes(b'previous debug\n')
                error = self.run_tool(icl, pdl, ok=False)
                self.assertIn(message, error)
                self.assertEqual(output.read_bytes(), b'previous pattern\n')
                self.assertEqual(debug.read_bytes(), b'previous debug\n')

    def test_idle_implicit_selection_guard_and_masked_controls(self):
        source = self.idle_network().replace('SelectPort sel;', '', 1)
        source = source.replace('Port sel;', '', 1)
        source = source.replace("InputPort sel = 1'b1;", '')
        extra = (' SelectPort other;\n ScanInterface second { Port si; Port so; '
                 'Port other; Port ce; Port se; Port ue; Port ck; }\n')
        source = source[:source.rfind('}')] + extra + '}\n'
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        body = ('iReset; iState sel 1; iState other 0; iState child.value 8; '
                'iRunLoop 1;')
        pdl.write_text(body)
        (self.root / 'result.pdl').write_bytes(b'previous pattern\n')
        error = self.run_tool(icl, pdl, ok=False)
        self.assertIn('implicit selection', error)
        self.assertEqual((self.root / 'result.pdl').read_bytes(), b'previous pattern\n')
        masked = source.replace("InputPort ce = 1'b1;", "InputPort ce = 1'b0;")
        masked = masked.replace("InputPort ue = 1'b1;", "InputPort ue = 1'b0;")
        self.replay(masked, body + ' iRead observed 8; iApply;\n')

    def test_idle_reset_source_replay(self):
        self.replay(NETWORK, PDL.replace('iRead value 9;', 'iRunLoop 3; iRead value 9;'),
                    reset=True)

    def test_idle_vendor_fixture_replay(self):
        case = ROOT / 'tests/cases/ours/pattern_generation/client_controls'
        output = self.replay((case / 'network.icl').read_text(),
                             (case / 'idle_access.pdl').read_text())
        self.assertEqual(output.count(b'iRunLoop'), 2)
        self.assertEqual(output.count(b'iApply'), 3)

    def test_idle_stable_scale(self):
        source = NETWORK.replace('value[3:0]', 'value[65535:0]').replace("4'b0", "0")
        body = 'iRunLoop 18446744073709551615;\n'
        start = time.monotonic()
        out = self.replay(source, body)
        self.assertIn(b'iRunLoop 18446744073709551615 -tck', out)
        print(f'standalone idle: 65536 storage bits, UINT64_MAX cycles, '
              f'three replays {time.monotonic() - start:.3f}s')

    def test_explicit_and_inferred_clients(self):
        for source in (NETWORK, NETWORK.replace(INTERFACE, '')):
            output = self.replay(source, reset=True)
            self.assertIn(b'iWrite value 0b1001', output)
            self.assertIn(b'iRead value 0b0110', output)

    def test_nested_controls_and_primary_select(self):
        self.replay(self.nested(), PDL.replace(' value ', ' child.value '))
        body = PDL.replace(' value ', ' child.value ').replace('iReset', 'iReset\niWrite enable 1; iApply')
        self.replay(self.nested('enable'), body)

    def test_indexed_client_control_lanes(self):
        source = NETWORK
        for port in ('sel', 'ce', 'se', 'ue', 'ck'):
            source = source.replace(f' {port};', f' {port}[5:2];', 1)
            source = source.replace(f'Port {port};', f'Port {port}[3];')
        self.replay(source)

    def test_scan_select_dependency(self):
        source = self.nested('gate')
        source = source.replace('DataInPort enable;',
                                "ScanRegister gate { ScanInSource mux; ResetValue 1'b0; }")
        source = source.replace('ScanOutPort so { Source child.so; }', '''
  ScanMux mux SelectedBy gate { 1'b0: si; 1'b1: child.so; }
  ScanOutPort so { Source gate; }''')
        self.replay(source, PDL.replace(' value ', ' child.value '))

    def test_unlisted_nested_tck_source(self):
        # Omit only the child's clock from its interface. The root still lists ck.
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        pdl.write_text('iPDLLevel 1\niReset; iState child.value 8; iRunLoop 1; iRead observed 1; iApply\n')
        icl.write_text(self.idle_network().replace(' Port ck;', '', 1))
        self.run_tool(icl, pdl)
        icl.write_text(self.gated_idle_network().replace(' Port ck;', '', 1))
        error = self.run_tool(icl, pdl, ok=False)
        self.assertIn('unsuitable TCK source gated', error)
        self.assertNotIn('iApplyEndState', error)

    def test_inverted_select_and_gated_clock(self):
        # Explicit ToTCKPort Source is the existing lowered-model gate extension.
        body = PDL.replace(' value ', ' child.value ')
        source = self.nested('inverse').replace('DataInPort enable;',
                    'DataInPort enable; LogicSignal inverse { ~enable; }')
        self.replay(source, body.replace('iReset', 'iReset\niWrite enable 0; iApply'))
        source = self.nested().replace('DataInPort enable;', '''DataInPort enable;
  ClockMux gated SelectedBy enable { 1'b0: 1'b0; 1'b1: ck; }
  Instance clock_forward Of ClockForward { InputPort incoming = gated; }''')
        source = ('Module ClockForward { ClockPort incoming; ToTCKPort out { Source incoming; } } '
                  + source)
        source = source.replace('InputPort ck = ck;', 'InputPort ck = clock_forward.out;')
        self.replay(source, body.replace('iReset', 'iReset\niWrite enable 1; iApply'))

    def test_local_reset_release_with_explicit_controls(self):
        source = self.nested().replace('Module Child {', 'Module Child { ResetPort rst;')
        source = source.replace('DataInPort enable;',
                                "ResetPort global; ScanRegister reset { ScanInSource si; ResetValue 1'b1; } "
                                "DataMux reset_gate SelectedBy reset { 1'b0: global; 1'b1: 1'b1; }")
        source = source.replace('InputPort si = si;', 'InputPort si = reset; InputPort rst = reset_gate;')
        output = self.replay(source, PDL.replace(' value ', ' child.value '), reset=True)
        self.assertIn(b'iWrite reset 0b0', output)
        self.assertIn(b'iWrite reset 0b0', (self.root / 'reset.pdl').read_bytes())

    def test_parallel_frames_do_not_pulse_client_controls(self):
        # IEEE 6.3.12(d), 6.4.6.10: the mux also drives an update-control output.
        source = NETWORK.replace('Module ClientTop {', '''Module ClientTop {
  DataInPort data;
  DataMux write_enable SelectedBy 1'b0 { 1'b0: ue; 1'b1: 1'b0; }
  ToUpdateEnPort forwarded_update { Source write_enable; }
  DataRegister d { WriteDataSource data; WriteEnSource write_enable; ResetValue 1'b0; }
  DataOutPort observed { Source d; }''')
        self.replay(source, 'iPDLLevel 1\niProcsForModule ClientTop\niReset\n'
                    'iState data 0; iWrite value 9; iApply; iWrite data 1; iApply; '
                    'iRead observed 0; iApply\n')


    def capture_gate_network(self):
        source = self.nested()
        source = source.replace(
            'ScanInSource si; ResetValue',
            "ScanInSource si; CaptureSource 4'b1010; ResetValue", 1)
        source = source.replace(
            'DataInPort enable;',
            "DataInPort enable; DataInPort cap_enable; "
            "DataMux capture_gate SelectedBy cap_enable "
            "{ 1'b0: 1'b0; 1'b1: ce; }")
        return source.replace('InputPort ce = ce;',
                              'InputPort ce = capture_gate;')

    def test_capture_mux_selector_justification(self):
        for wanted in (10, 5):
            with self.subTest(wanted=wanted):
                output = self.replay(
                    self.capture_gate_network(),
                    'iReset; iState child.value 0; '
                    f'iRead child.value {wanted}; iApply;\n')
                self.assertIn(b'iWrite cap_enable 0b1', output)
                self.assertIn(f'iRead child.value 0b{wanted:04b}'.encode(),
                              output)

    def test_capture_mux_data_observation_requires_capture(self):
        source = self.capture_gate_network().replace(
            'Module Child {', 'Module Child { DataRegister status[3:0];', 1)
        source = source.replace("CaptureSource 4'b1010;",
                                'CaptureSource status;')
        output = self.replay(
            source,
            'iReset; iState child.status 10; '
            'iRead child.status 10; iApply;\n')
        self.assertIn(b'iWrite cap_enable 0b1', output)


    def test_scan_capture_selector_prerequisite(self):
        source = self.capture_gate_network().replace(
            'DataInPort cap_enable;',
            "ScanRegister cap_enable { ScanInSource si; ResetValue 1'b0; }")
        source = source.replace('InputPort si = si;',
                                'InputPort si = cap_enable;')
        output = self.replay(
            source, 'iReset; iRead child.value 10; iApply;\n')
        self.assertIn(b'iWrite cap_enable 0b1', output)
        self.assertGreaterEqual(output.count(b'iApply'), 2)

    def test_update_mux_selector_justification(self):
        source = self.nested().replace(
            'DataInPort enable;',
            "DataInPort enable; DataInPort update_enable; "
            "DataMux update_gate SelectedBy update_enable "
            "{ 1'b0: 1'b0; 1'b1: ue; }")
        source = source.replace('InputPort ue = ue;',
                                'InputPort ue = update_gate;')
        output = self.replay(
            source,
            'iReset; iState update_enable 0; iState child.value 0; '
            'iWrite child.value 9; iApply; iRead child.value 9; iApply;\n')
        self.assertIn(b'iWrite update_enable 0b1', output)

    def test_reserved_capture_suppression_retains_shift(self):
        source = self.capture_gate_network().replace("CaptureSource 4'b1010; ", "")
        for reset in (True, False):
            with self.subTest(reset=reset):
                model = source if reset else source.replace("ResetValue 4'b0;", "")
                output = self.replay(
                    model, 'iReset; iTake cap_enable; iState cap_enable 0; '
                    'iWrite child.value 5; iApply; iRead child.value 5; iApply;\n')
                self.assertNotIn(b'iWrite cap_enable 0b1', output)

    def test_reserved_control_mux_failures_preserve_artifacts(self):
        capture = self.capture_gate_network()
        update = self.nested().replace(
            'DataInPort enable;',
            "DataInPort enable; DataInPort update_enable; "
            "DataMux update_gate SelectedBy update_enable "
            "{ 1'b0: 1'b0; 1'b1: ue; }").replace(
                'InputPort ue = ue;', 'InputPort ue = update_gate;')
        for source, commands in (
                (capture, 'iReset; iTake cap_enable; iState cap_enable 0; '
                 'iState child.value 0; iRead child.value 10; iApply;\n'),
                (update, 'iReset; iTake update_enable; iState update_enable 0; '
                 'iState child.value 0; iWrite child.value 9; iApply;\n')):
            with self.subTest(commands=commands):
                icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                icl.write_text(source)
                pdl.write_text(commands)
                artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl',
                             self.root / 'debug/ClientTop.icl')
                artifacts[-1].parent.mkdir(exist_ok=True)
                for path in artifacts:
                    path.write_bytes(b'previous artifact\n')
                error = self.run_tool(
                    icl, pdl, extra=('--only_release_local_reset', self.root / 'reset.pdl'),
                    ok=False)
                self.assertTrue(error.strip())
                for path in artifacts:
                    self.assertEqual(path.read_bytes(), b'previous artifact\n')

    def test_controls_and_output_preservation(self):
        source = self.nested()
        for role in ('sel', 'ce', 'se', 'ue', 'ck'):
            for bit in ('0', 'x'):
                with self.subTest(role=role, bit=bit):
                    controlled = source.replace(f'InputPort {role} = {role};',
                                                f"InputPort {role} = 1'b{bit};")
                    if role == 'ce' and bit == '0':
                        self.replay(controlled, PDL.replace(' value ', ' child.value '))
                        continue
                    icl, commands = self.root / 'source.icl', self.root / 'source.pdl'
                    icl.write_text(controlled)
                    commands.write_text(PDL.replace(' value ', ' child.value '))
                    (self.root / 'result.pdl').write_bytes(b'previous result\n')
                    self.run_tool(icl, commands, ok=False)
                    self.assertEqual((self.root / 'result.pdl').read_bytes(), b'previous result\n')

    def test_reserved_primary_select_cannot_be_changed(self):
        source = self.nested('enable')
        icl, commands = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        commands.write_text('iPDLLevel 1\niProcsForModule ClientTop\niReset\n'
                            'iTake enable; iWrite enable 0; iApply; iWrite child.value 9; iApply\n')
        (self.root / 'result.pdl').write_bytes(b'previous result\n')
        self.run_tool(icl, commands, ok=False)
        self.assertEqual((self.root / 'result.pdl').read_bytes(), b'previous result\n')

    def test_capture_gated_read_scale(self):
        count = 32
        source = self.capture_gate_network().split('Module ClientTop {', 1)[0]
        source += f'Module ClientTop {{ {PORTS} DataInPort enables[{count - 1}:0]; '
        previous = 'si'
        for i in range(count):
            source += (f"DataMux gate{i} SelectedBy enables[{i}] "
                       "{ 1'b0: 1'b0; 1'b1: ce; } "
                       f'Instance child{i} Of Child {{ InputPort si = {previous}; '
                       f'InputPort sel = sel; InputPort ce = gate{i}; '
                       'InputPort se = se; InputPort ue = ue; InputPort ck = ck; } ')
            previous = f'child{i}.so'
        source += f'ScanOutPort so {{ Source {previous}; }} {INTERFACE} }}'
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(source)
        pdl.write_text('iReset;\n' + ''.join(
            f'iRead child{i}.value 10;\n' for i in range(count)) + 'iApply;\n')
        try:
            original = self.run_tool(icl, pdl, timeout=5)
        except subprocess.TimeoutExpired:
            self.fail('32 gated reads exceeded the five-second command budget')
        self.assertIn(('iWrite enables 0b' + '1' * count).encode(), original)
        for i in range(count):
            self.assertIn(f'iRead child{i}.value 0b1010'.encode(), original)
        self.assertEqual(original, self.run_tool(
            self.root / 'debug/ClientTop.icl', pdl, 'flat/result.pdl', timeout=5))
        self.assertEqual(original, self.run_tool(
            icl, self.root / 'result.pdl', 'replay/result.pdl'))

    def test_controlled_chain_scale(self):
        registers = []
        previous = 'si'
        for i in range(64):
            registers.append(f"ScanRegister r{i} {{ ScanInSource {previous}; ResetValue 1'b0; }}")
            previous = f'r{i}'
        source = f'Module ClientTop {{ {PORTS}\n' + '\n'.join(registers)
        source += f'\nScanOutPort so {{ Source {previous}; }}\n{INTERFACE}\n}}\n'
        pdl = 'iPDLLevel 0\niProcsForModule ClientTop\niReset\n'
        pdl += '\n'.join(f'iWrite r{i} {i % 2}' for i in range(64)) + '\niApply\n'
        start = time.monotonic()
        self.replay(source, pdl)
        print(f'client controls: 64 registers, {len(source)} bytes, three replays '
              f'{time.monotonic() - start:.3f}s')


if __name__ == '__main__':
    unittest.main()
