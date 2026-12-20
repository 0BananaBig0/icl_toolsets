#!/usr/bin/env python3
"""Known-binary raw IR transactions through a bound root client-TAP."""
import pathlib
import subprocess
import tempfile
import unittest

import test_tap_pdl_replay as tap

FIXTURE = tap.ROOT / 'tests/cases/ours/pattern_generation/raw_tap_ir'


class RawTapIrScan(unittest.TestCase):
    run_tool = tap.TapPdlReplay.run_tool

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.inputs = ['--icl', str(FIXTURE / 'model.icl'), '--bsdl',
                       'RawIrProbe', str(FIXTURE / 'model.bsdl')]

    def source(self, body):
        path = self.root / 'source.pdl'
        path.write_text('iPDLLevel 1\niProcsForModule RawIrTop\n' + body)
        return path

    def test_ir_register_separation(self):
        design = """Module Top {
          TMSPort t; ToIRSelectPort ir; ShiftEnPort se;
          ScanInPort i; ScanOutPort o {Source m;}
          ScanInterface tap {Port i; Port o; Port t;}
          ScanRegister a {ScanInSource i;}
          ScanRegister b {ScanInSource i;}
          ScanMux m SelectedBy ir {1'b0: a; 1'b1: b;}
        }"""
        source = self.root / 'top.icl'
        target = self.root / 'reset.json'
        command = [tap.BIN, '--icl', source, '--local_reset_structure', target]
        overlap = design.replace("1'b1: b", "1'b1: a")

        def indirect(arm, rows, select='d'):
            mux = f'DataInPort d[1:0]; ScanMux n SelectedBy {select} {{ {rows} }} '
            return overlap.replace("1'b" + arm + ": a", "1'b" + arm + ": n").replace(
                'ScanMux m', mux + 'ScanMux m')

        aliased = indirect('1', "1'b0: a; 1'b1: aa;", 'd[0]').replace(
            'ScanMux n', 'Alias aa = a; ScanMux n')
        other = design.replace('ScanRegister a', '''
          ScanOutPort z {Source n;}
          ScanInterface second {Port i; Port z; Port t;}
          ScanMux n SelectedBy ir {1'b0: b; 1'b1: a;}
          ScanRegister a''')
        # A child IR selector can switch two registers without implementing
        # the instruction decoder or BYPASS path of a complete controller.
        child = 'Module Mode { TMSPort t; ToIRSelectPort ir; } ' + design.replace(
            'ToIRSelectPort ir;', 'Instance fsm Of Mode { InputPort t = t; }').replace(
                'SelectedBy ir', 'SelectedBy fsm.ir')
        # An enumerated mode register can also select ordinary data paths.
        modes = """Module Mode { TCKPort clk; TMSPort t; ToIRSelectPort ir; }
        Module Top {
          TCKPort clk; TMSPort t; ShiftEnPort se; UpdateEnPort ue;
          Instance fsm Of Mode { InputPort clk = clk; InputPort t = t; }
          ScanInPort i; ScanOutPort o { Source m; }
          ScanInterface tap { Port i; Port o; Port t; Port clk; }
          Enum Modes { A = 1'b0; B = 1'b1; }
          ScanRegister a { ScanInSource i; }
          ScanRegister c { ScanInSource i; }
          ScanRegister b { ScanInSource i; RefEnum Modes; ResetValue 1'b0; }
          ScanMux d SelectedBy b { 1'b0: a; 1'b1: c; }
          ScanMux m SelectedBy fsm.ir { 1'b0: d; 1'b1: b; }
        }"""
        for good in (design, child, modes, other, overlap.replace('Source m;', 'Source a;'),
                     indirect('1', "2'bxx: b; 2'b00: a;"),
                     indirect('0', "2'b00: a; 2'b01: b;", "2'b01"),
                     indirect('1', "2'b00: b;"),
                     overlap.replace("1'b1: a", "1'b0: a"),
                     design.replace("1'b1: b", "1'bx: b")):
            source.write_text(good)
            subprocess.run([*command, '--strict-ieee'], check=True, capture_output=True)
        for bad in (overlap, design.replace('b {ScanInSource i;', 'b {ScanInSource a;'),
                    indirect('1', "1'b0: a; 1'b1: a;", 'd[0]'),
                    indirect('0', "1'bx: a;", 'd[0]'),
                    indirect('1', "1'b0: a; 1'b1: ~a;", 'd[0]'),
                    aliased, aliased.replace('aa = a;', 'aa = ~a;'),
                    indirect('1', "2'b0x: a; 2'b1x: a;"),
                    indirect('0', "2'b00: a; 2'b01: b;", "2'b00")):
            with self.subTest(model=bad):
                source.write_text(bad)
                subprocess.run(command, check=True, capture_output=True)
                target.write_text('keep')
                result = subprocess.run([*command, '--strict-ieee'], capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('a on both IR and DR', result.stdout + result.stderr)
                self.assertEqual(target.read_text(), 'keep')

    def replay(self, body, inputs=None):
        source = self.source(body)
        text = self.run_tool(source, inputs=inputs, extra=('--debug', '--only_release_local_reset', 'reset.pdl'))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'generated.pdl', inputs=inputs))
        flat = ['--icl', 'debug/RawIrTop.icl']
        self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'flat-generated.pdl', inputs=flat))
        self.assertEqual(text, self.run_tool(self.root / 'reset.pdl', 'reset-replay.pdl', inputs=inputs))
        return text

    def rejected(self, body, diagnostic):
        target = self.root / 'result.pdl'
        target.write_text('retained pattern\n')
        message = self.run_tool(self.source(body), ok=False)
        self.assertIn(diagnostic, message)
        self.assertEqual(target.read_text(), 'retained pattern\n')

    def test_stil_notes_follow_their_actions(self):
        scan = 'iReset; iScan -ir jtag 4 -si 3 -so 0bxx01; iApply; '
        wait = 'iRunLoop 5 -tck; '
        flags = ('--stil', 'vectors.stil', '--stil_timing', '100', '20', '70', '10')
        stil = self.root / 'vectors.stil'
        self.run_tool(self.source(scan + wait), extra=flags)
        plain = stil.read_text()
        source = self.source(scan + 'iNote "after apply"; ' + wait +
                             'iNote -comment "modeled readback status clear 77"; '
                             'iNote -comment "after run\\nStop;\\rV { }"; iNote -status "done"\n')
        out = self.run_tool(source, extra=(*flags, '--debug'))
        annotated = stil.read_text()
        lines = annotated.splitlines(keepends=True)
        self.assertEqual([line.strip() for line in lines if line.startswith('  // ')],
                         ['// after apply', '// informational modeled readback status clear 77',
                          '// after run', '// Stop;', '// V { }', '// done'])
        self.assertEqual(''.join(line for line in lines if not line.startswith('  // ')), plain)
        first = annotated.index('// after apply')
        last = annotated.index('// after run')
        self.assertIn('V {', annotated[:first])
        self.assertIn('V {', annotated[first:last])
        self.assertNotIn('  V {', annotated[last:])
        flat = self.root / 'debug/RawIrTop.icl'
        original = flat.read_bytes()
        for inputs, pdl in ((['--icl', str(flat)], source),
                            (self.inputs, self.root / 'result.pdl')):
            self.assertEqual(out, self.run_tool(pdl, 'replayed/out.pdl', inputs=inputs,
                                                extra=(*flags, '--debug')))
            self.assertEqual(stil.read_text(), annotated)
            self.assertEqual((self.root / 'replayed/debug/RawIrTop.icl').read_bytes(), original)

    def test_explicit_raw_ir_and_following_data_replay(self):
        result = self.replay('iReset\n' + (FIXTURE / 'source.pdl').read_text().split('iReset\n', 1)[1])
        self.assertIn('iScan -ir jtag 4 -si 0b0011 -so 0bxx01', result)
        self.assertIn('iScan -ir jtag 4 -si 0b0100 -so 0bxx01', result)
        self.assertIn('iRead core.r 0b10100101', result)

    def test_inferred_interface_and_default_chain(self):
        model = self.root / 'implicit.icl'
        model.write_text((FIXTURE / 'model.icl').read_text().replace(
            '  ScanInterface jtag {Port TDI; Port TDO; Port TMS; Port TCK; Port TRST;}\n', ''))
        inputs = self.inputs.copy()
        inputs[1] = str(model)
        result = self.replay('iReset; iScan -ir unnamed -chain default 4 -si 3 -so 0bxx01 -stable; iApply\n', inputs)
        self.assertIn('iScan -ir unnamed 4 -si 0b0011 -so 0bxx01 -stable', result)
        self.assertNotIn('-chain', result)

    def test_raw_ir_queue_overwrite_ordinary_order_and_cancel(self):
        prepare = 'iWrite core.r 5; iRead core.r 0; '
        raw = 'iScan -ir jtag 4 -si 4 -so 0bxx01; '
        reference = self.replay('iReset; ' + prepare + 'iApply; ' + raw + 'iApply\n')
        for body in [prepare + raw, raw + prepare,
                     'iScan -ir jtag 5; ' + raw + prepare]:
            with self.subTest(body=body):
                self.assertEqual(self.replay('iReset; ' + body + 'iApply\n'), reference)
        self.replay('iScan -ir jtag 5; iReset; iApply\n')
        self.rejected('iReset; iScan -ir jtag 5; iApply\n', 'length')
        self.rejected('iScan -ir jtag 4; iApply\n', 'iReset')

    def test_raw_ir_observer_and_owned_partial_history(self):
        result = self.replay('iReset; iTake tap.INSTRUCTION; iWrite tap.INSTRUCTION 3; iApply; '
                             'iScan -ir jtag 4 -si 4 -so 0b1011; iApply; '
                             'iWrite tap.INSTRUCTION[0] 1; iApply\n')
        self.assertIn('-si 0b0100 -so 0b1011', result)
        self.assertIn('iWrite tap.INSTRUCTION 0b0101', result)

    def test_raw_ir_scope_binding_and_calls(self):
        self.rejected('iScan -ir core.client 4; iReset\n', 'client-TAP')
        implicit = self.root / 'unbound.icl'
        implicit.write_text((FIXTURE / 'model.icl').read_text())
        self.inputs = ['--icl', str(implicit)]
        self.rejected('iScan -ir jtag 4; iReset\n', 'BSDL')
        self.inputs = ['--icl', str(FIXTURE / 'model.icl'), '--bsdl',
                       'RawIrProbe', str(FIXTURE / 'model.bsdl')]
        self.replay('iProc load {} {iScan -ir jtag 4 -si 3 -so 1}\n'
                    'iReset; iCall load; iApply; iRunLoop 1 -tck; '
                    'iRead tap.INSTRUCTION 1; iApply\n')

    def test_raw_ir_rejects_multiple_bound_taps(self):
        from test_multiple_tap_scheduling import network
        model, bsdl = network()
        icl = self.root / 'multiple.icl'
        models = self.root / 'multiple.bsdl'
        icl.write_text(model)
        models.write_text(bsdl)
        source = self.root / 'multiple.pdl'
        source.write_text('iProcsForModule MultiTapTop\niScan -ir unnamed 4; iReset\n')
        message = self.run_tool(source, ok=False, inputs=[
            '--icl', str(icl), '--bsdl', 'Probe0', str(models),
            '--bsdl', 'Probe1', str(models)])
        self.assertIn('one bound scalar root client-TAP', message)

    def test_raw_ir_malformed_and_scope_remain_early(self):
        for command, diagnostic in [
                ('iScan -ir missing 4', 'client'),
                ('iScan -ir jtag 4 -si 16', 'scan'),
                ('iScan -ir jtag -chain other 4', 'chain'),
                ('iScan -ir jtag 0', 'length'),
                ('iScan -ir jtag 1048577', 'length'),
                ('iScan jtag 4 -ir', 'invalid or incomplete option')]:
            with self.subTest(command=command):
                self.rejected(command + '; iReset\n', diagnostic)
        self.rejected('iReset; iScan jtag 4; iApply\n', 'length')
        self.replay('iScan -ir jtag 4 -si 0bx001; iReset; iApply\n')
        self.rejected('iReset; iScan -ir jtag 4; iWrite core.r 1; iApply -together\n', 'together')


if __name__ == '__main__':
    unittest.main()
