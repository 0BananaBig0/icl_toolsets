#!/usr/bin/env python3
"""Known-binary raw DR through one selected modeled TAP register."""
import pathlib
import test_raw_tap_ir_scan as ir
import unittest

FIXTURE = ir.tap.ROOT / 'tests/cases/ours/pattern_generation/raw_tap_dr'

class RawTapDrScan(unittest.TestCase):
    run_tool = ir.RawTapIrScan.run_tool
    rejected = ir.RawTapIrScan.rejected
    def setUp(self):
        ir.RawTapIrScan.setUp(self)
        self.inputs = ['--icl', str(FIXTURE / 'model.icl'), '--bsdl',
                       'RawDrProbe', str(FIXTURE / 'model.bsdl')]

    def source(self, body):
        path = self.root / 'source.pdl'
        path.write_text('iPDLLevel 1\niProcsForModule RawDrTop\n' + body)
        return path

    def replay(self, body, inputs=None):
        source = self.source(body)
        text = self.run_tool(source, inputs=inputs, extra=('--debug', '--only_release_local_reset', 'reset.pdl'))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'generated.pdl', inputs=inputs))
        flat = ['--icl', 'debug/RawDrTop.icl']
        self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'flat-generated.pdl', inputs=flat))
        self.assertEqual(text, self.run_tool(self.root / 'reset.pdl', 'reset-replay.pdl', inputs=inputs))
        return text

    def test_data_and_instruction_transitions_replay(self):
        result = self.replay('iReset\n' + (FIXTURE / 'source.pdl').read_text().split('iReset\n',1)[1])
        self.assertIn('iScan jtag 8 -si 0b10010110 -so 0b00000000', result)
        self.assertIn('iScan jtag 8 -si 0b00111100 -so 0b10010110', result)

    def test_ordinary_preparation_queue_orders_overwrite_and_cancel(self):
        prepare = 'iWrite core.r 0x55; iRead core.r 0; '
        raw = 'iScan jtag 8 -si 0x96 -so 0x55; '
        reference = self.replay('iReset; '+prepare+'iApply; '+raw+'iApply\n')
        for body in [prepare+raw, raw+prepare, 'iScan jtag 9; '+raw+prepare]:
            self.assertEqual(self.replay('iReset; '+body+'iApply\n'), reference)
        self.replay('iScan jtag 9; iReset; iApply\n')
        self.rejected('iReset; iScan jtag 8; iApply\n','length')
        self.rejected('iScan jtag 8; iApply\n','iReset')

    def test_physical_instruction_preparation_matches_split_apply(self):
        prepare = 'iWrite tap.INSTRUCTION 3\niRead tap.INSTRUCTION 1\n'
        raw = 'iScan jtag 8 -si 0x96 -so 0\n'
        tail = 'iRead core.r 0x96\niApply\n'
        split = 'iReset\n' + prepare + 'iApply\n' + raw + 'iApply\n' + tail
        grouped = 'iReset\n' + prepare + raw + 'iApply\n' + tail
        sliced = prepare.replace('iWrite tap.INSTRUCTION 3\n',
                                 'iWrite tap.INSTRUCTION[1:0] 3\n'
                                 'iWrite tap.INSTRUCTION[3:2] 0\n')
        raw_first = 'iReset\n' + raw + sliced + 'iApply\n' + tail
        split_file = self.root / 'split.pdl'
        split_file.write_text(self.source(split).read_text())
        stil = self.root / 'scan.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        physical = ('--physical_pdl',)
        reference = self.run_tool(split_file, extra=(*physical, *timing, '--debug'))
        reference_stil = stil.read_bytes()
        self.assertIn('iWrite tap.INSTRUCTION 0b0011\niRead tap.INSTRUCTION 0b0001\niApply\n'
                      'iScan jtag 8 -si 0b10010110 -so 0b00000000\niApply\n', reference)
        grouped_file = self.source(grouped)
        flat = ['--icl', 'debug/RawDrTop.icl']
        for inputs in (self.inputs, flat):
            for mode in ((), physical):
                with self.subTest(inputs=inputs, mode=mode):
                    self.assertEqual(reference, self.run_tool(
                        grouped_file, inputs=inputs, extra=(*mode, *timing)))
                    self.assertEqual(reference_stil, stil.read_bytes())
            self.assertEqual(reference, self.run_tool(
                self.root / 'result.pdl', 'replayed.pdl', inputs=inputs,
                extra=(*physical, *timing)))
            self.assertEqual(reference_stil, stil.read_bytes())
        self.assertEqual(reference, self.run_tool(
            self.source(raw_first), extra=(*physical, *timing)))
        self.assertEqual(reference_stil, stil.read_bytes())

        for bad, diagnostic in (
                (grouped.replace('-so 0\n', '-so 1\n'), 'expected 1, observed 0'),
                (grouped.replace('jtag 8', 'jtag 7').replace('0x96', '0x16'), 'length'),
                (grouped.replace('iApply\n', 'iApply -together\n', 1), 'mixed raw preparation'),
                (grouped.replace('iWrite tap.INSTRUCTION 3\n', ''), 'separate iApply'),
                (grouped.replace('tap.INSTRUCTION 3', 'tap.INSTRUCTION[1:0] 3'), 'separate iApply'),
                (grouped.replace('tap.INSTRUCTION 3', 'tap.INSTRUCTION 0b00x1'), 'separate iApply'),
                (grouped.replace('iRead tap.INSTRUCTION 1', 'iRead core.r 0'), 'separate iApply'),
                (grouped.replace(raw, raw + 'iScan -ir jtag 4 -si 3\n'), 'mixed raw IR and data scans'),
                (grouped.replace('iScan jtag 8 -si 0x96', 'iScan -ir jtag 4 -si 3'), 'separate iApply')):
            with self.subTest(diagnostic=diagnostic, source=bad):
                self.assertIn(diagnostic, self.run_tool(
                    self.source(bad), ok=False, extra=(*physical, *timing)))
                self.assertEqual(reference, (self.root / 'result.pdl').read_text())
                self.assertEqual(reference_stil, stil.read_bytes())

    def test_physical_mixed_apply_keeps_separate_observations(self):
        setup = ('iReset\niTake tap.INSTRUCTION -persistent\n'
                 'iWrite tap.INSTRUCTION 3\niRead tap.INSTRUCTION 1\n')
        scan = 'iScan jtag 8 -si 0x96 -so 0\niApply\n'
        observations = (
            'iNote ir=[iGetReadData tap.INSTRUCTION -bin]\n'
            'iNote ir_mask=[iGetMiscompares tap.INSTRUCTION -bin]\n'
            'iNote raw=[iGetReadData jtag -bin]\n'
            'iNote raw_mask=[iGetMiscompares jtag -bin]\n'
            'iRead core.r 0x96\niApply\n'
            'iNote data=[iGetReadData core.r -bin]\niNote status=[iGetStatus]\n')
        options = ('--physical_pdl', '--model_readback')
        for mismatch in (0, 1):
            with self.subTest(mismatch=mismatch):
                prepare = setup.replace('INSTRUCTION 1\n', f'INSTRUCTION {1 - mismatch}\n')
                data = scan.replace('-so 0', f'-so {mismatch}')
                reference = self.run_tool(self.source(
                    prepare + 'iApply\n' + data + observations), extra=(*options, '--debug'))
                for inputs in (self.inputs, ['--icl', 'debug/RawDrTop.icl']):
                    self.assertEqual(reference, self.run_tool(
                        self.source(prepare + data + observations), inputs=inputs, extra=options))
                for note in ('ir=0b0001', f'ir_mask=0b{mismatch:04b}', 'raw=0b00000000',
                             f'raw_mask=0b{mismatch:08b}', 'data=0b10010110',
                             f'status={2 * mismatch}'):
                    self.assertIn('iNote ' + note + '\n', reference)

    def test_stil_mixed_apply_uses_effective_binary_instruction(self):
        setup = ('iReset\niWrite tap.INSTRUCTION 0b00x1\n'
                 'iWrite tap.INSTRUCTION[1] 1\n')
        scan = 'iScan jtag 8 -si 0x96 -so 0\niApply\n'
        stil = self.root / 'scan.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        reference = self.run_tool(self.source(setup + 'iApply\n' + scan), extra=timing)
        wave = stil.read_bytes()
        self.assertIn('iWrite tap.INSTRUCTION 0b0011\niApply\n', reference)
        self.assertEqual(reference, self.run_tool(self.source(setup + scan), extra=timing))
        self.assertEqual(wave, stil.read_bytes())
        for boundary in ('', 'iApply\n'):
            self.assertIn('physical PDL requires binary scan loads', self.run_tool(
                self.source(setup + boundary + scan), ok=False, extra=('--physical_pdl',)))
        self.assertEqual(reference, (self.root / 'result.pdl').read_text())

    def test_owner_partial_and_observer_history(self):
        result=self.replay('iReset; iTake core.r; iWrite core.r 0x55; iApply; '
            'iScan jtag 8 -si 0x96 -so 0xbf -stable; iApply; '
            'iWrite core.r[0] 1; iApply; iRead core.r 0x97; iApply\n')
        self.assertIn('-si 0b10010110 -so 0b10111111 -stable',result)
        self.assertIn('iWrite core.r 0b10010111',result)

    def test_implicit_default_chain_calls_and_mixed_kinds(self):
        model=self.root/'implicit.icl'
        model.write_text((FIXTURE/'model.icl').read_text().replace(
          '  ScanInterface jtag {Port TDI; Port TDO; Port TMS; Port TCK; Port TRST;}\n',''))
        inputs=self.inputs.copy();inputs[1]=str(model)
        self.replay('iProc load {} {iScan unnamed -chain default 8 -si 0x96 -so 0}\n'
                    'iReset; iWrite tap.INSTRUCTION 3; iApply; iCall load; iApply\n',inputs)
        for a,b in [('iScan -ir jtag 4 -si 3','iScan jtag 8 -si 0x96'),
                    ('iScan jtag 8 -si 0x96','iScan -ir jtag 4 -si 3')]:
            self.rejected('iReset; iWrite tap.INSTRUCTION 3; iApply; '+a+'; '+b+'; iApply\n','mixed raw IR and data')

    def test_multiple_unknown_and_stable_post_route_reject_atomically(self):
        model=self.root/'multiple.icl'
        original=(FIXTURE/'model.icl').read_text()
        model.write_text(original.replace('  ScanMux mux',
            "  ScanRegister tail[3:0] {ScanInSource r[0]; ResetValue 4'b0;}\n  ScanMux mux").replace("1'b1: r[0]", "1'b1: tail[0]"))
        previous=self.inputs.copy();self.inputs[1]=str(model)
        self.replay('iReset; iWrite tap.INSTRUCTION 3; iApply; iScan jtag 12 -si 1; iApply\n')
        self.inputs=previous
        model.write_text(original.replace('ScanInPort TDI;', 'DataInPort route; ScanInPort TDI;').replace(
            'InputPort mode = tap.long_setup;', 'InputPort mode = route;'))
        self.inputs[1]=str(model)
        self.rejected('iReset; iWrite tap.INSTRUCTION 3; iApply; iScan jtag 8; iApply\n',
                      'raw TAP data')
        dynamic=original.replace('ScanInSource si; CaptureSource r; ResetValue 8', 'ScanInSource feedback; CaptureSource r; ResetValue 8')
        dynamic=dynamic.replace("  ScanMux mux SelectedBy mode { 1'b1: r[0]; 1'b0: si; }",
            "  ScanRegister extra {ScanInSource si; ResetValue 1'b0;}\n"
            "  ScanMux feedback SelectedBy r[0] {1'b0: si; 1'b1: extra;}\n"
            "  ScanMux mux SelectedBy mode {1'b1: r[0]; 1'b0: si;}")
        model.write_text(dynamic);self.inputs[1]=str(model)
        self.rejected('iReset; iWrite tap.INSTRUCTION 3; iApply; '
                      'iScan jtag 8 -si 0x97 -stable; iApply\n', 'stable')
        self.replay('iReset; iWrite tap.INSTRUCTION 3; iApply; '
                    'iScan jtag 8 -si 0x97; iApply; iRead core.extra 0; iApply\n')

    def test_stable_rejects_disconnected_and_alternate_post_input(self):
        original=(FIXTURE/'model.icl').read_text()
        for endpoint in ["1'b0", 'ALT']:
            with self.subTest(endpoint=endpoint):
                model=self.root/'post-route.icl'
                text=original.replace('ScanInSource si; CaptureSource r;',
                                      'ScanInSource feedback; CaptureSource r;')
                text=text.replace('  ScanMux mux',
                    "  ScanMux feedback SelectedBy r[0] {1'b0: si; 1'b1: "+endpoint+";}\n  ScanMux mux")
                if endpoint=='ALT':
                    text=text.replace('  ScanInPort si;', '  ScanInPort si; ScanInPort ALT;')
                    # A second child input is driven by a distinct physical input.
                    text=text.replace('ScanInPort TDI;', 'ScanInPort OTHER; ScanInPort TDI;')
                    text=text.replace('InputPort mode = tap.long_setup;',
                                      'InputPort mode = tap.long_setup; InputPort ALT = OTHER;')
                model.write_text(text)
                self.inputs[1]=str(model)
                self.rejected('iReset; iWrite tap.INSTRUCTION 3; iApply; '
                              'iScan jtag 8 -si 0x97 -stable; iApply\n', 'stable')

    def test_builtin_registers_keep_exact_current_width(self):
        self.rejected('iReset; iScan jtag 31; iApply\n', 'length')
        self.rejected('iReset; iScan -ir jtag 4 -si 15; iApply; iScan jtag 2; iApply\n', 'length')

    def test_malformed_data_remains_early(self):
        for command,diagnostic in [('iScan core.client 8','client-TAP'),
                ('iScan jtag -chain other 8','chain'),
                ('iScan jtag 0','length'),('iScan jtag 8 -si 256','scan')]:
            self.rejected(command+'; iReset\n',diagnostic)
        self.replay('iScan jtag 8 -si 0bx001; iReset; iApply\n')

if __name__ == '__main__':
    unittest.main()
