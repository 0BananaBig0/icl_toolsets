#!/usr/bin/env python3
"""Raw IR/DR scans address individual tester interfaces on a two-chip board."""
import unittest

import test_tap_pdl_replay as tap
from test_multiple_tap_scheduling import network

FIXTURE = tap.FIXTURE.parent / 'tessent_hierarchical_tap'


class RawBoardTap(unittest.TestCase):
    setUp = tap.TapPdlReplay.setUp
    run_tool = tap.TapPdlReplay.run_tool

    def board(self, wiring, shared_tms=False):
        board = FIXTURE / wiring / 'board.icl'
        if shared_tms:
            text = board.read_text().replace('TMSPort MSB;', '').replace(' MSB;', ' MSA;')
            board = self.root / 'test_board.icl'
            board.write_text(text)
        self.inputs = ['--top_module', 'Board', '--icl',
                       FIXTURE / 'singleA/complete.icl', FIXTURE / 'singleB/complete.icl', board]
        for lane in 'AB':
            self.inputs += ['--bsdl', 'Probe' + lane, FIXTURE / ('Probe' + lane + '.bsdl')]

    def source(self, body):
        path = self.root / 'source.pdl'
        path.write_text('iPDLLevel 1\niProcsForModule Board\niReset\n' + body)
        return path

    def test_tessent_two_chip_raw_procedure(self):
        oracle = FIXTURE / 'board_shared/raw.pdl'
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule Board\niCall test\n')
        for wiring in ('board_distinct', 'board_shared'):
            self.board(wiring)
            for readback in ((), ('--model_readback',)):
                with self.subTest(wiring=wiring, readback=readback):
                    mode = ('--physical_pdl', *readback)
                    text = self.run_tool(call, inputs=self.inputs + ['--pdl', oracle],
                                         extra=('--debug', *mode))
                    scans = [line for line in text.splitlines() if line.startswith('iScan ')]
                    self.assertEqual(scans, ['iScan -ir IFA 4 -si 0b0011 -so 0b0001',
                                             'iScan -ir IFB 4 -si 0b1111 -so 0b0001',
                                             'iScan IFB 1 -si 0b1 -so 0b0'])
                    flat = ['--icl', 'debug/Board.icl']
                    self.assertEqual(text, self.run_tool(call, 'flat.pdl',
                                                         inputs=flat + ['--pdl', oracle], extra=mode))
                    generated = self.root / 'result.pdl'
                    self.assertEqual(text, self.run_tool(generated, 'again.pdl', extra=mode))
                    self.assertEqual(text, self.run_tool(generated, 'flat-again.pdl',
                                                         inputs=flat, extra=mode))

    def test_targeted_ir_dr_leave_other_device_in_its_instruction(self):
        source = self.source('''
iScan -ir IFB 4 -si 15 -so 1; iApply
iScan IFB 1 -si 1 -so 0; iApply
iScan IFA 32 -si 0 -so 0x10000003; iApply
iScan -ir IFA 4 -si 3 -so 1; iApply
iScan IFA 4 -si 5; iApply
iScan IFB 1 -si 0 -so 0; iApply
''')
        for wiring, shared_tms in [('board_distinct', False), ('board_shared', False),
                                   ('board_distinct', True)]:
            self.board(wiring, shared_tms)
            with self.subTest(wiring=wiring, shared_tms=shared_tms):
                mode = ('--physical_pdl',)
                text = self.run_tool(source, extra=mode + ('--debug',))
                self.assertEqual(text.count('iScan '), 6)
                self.assertIn('iScan -ir IFB 4 -si 0b1111 -so 0b0001', text)
                generated = self.root / 'result.pdl'
                self.assertEqual(text, self.run_tool(generated, 'again.pdl', extra=mode))
                flat = ['--icl', 'debug/Board.icl']
                self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat, extra=mode))
                self.assertEqual(text, self.run_tool(generated, 'flat-again.pdl', inputs=flat, extra=mode))

    def test_modeled_returns_belong_to_the_addressed_lane(self):
        self.board('board_distinct')
        source = self.source('''
iScan -ir IFB 4 -si 15 -so 0; iApply
iScan IFA 32 -si 0 -so 0; iApply
iNote [iGetReadData IFB -bin]; iNote [iGetReadData IFA -hex]
iNote [iGetMiscompares IFB -dec]; iNote [iGetStatus]
''')
        mode = ('--physical_pdl', '--model_readback')
        text = self.run_tool(source, extra=mode + ('--debug',))
        notes = [line for line in text.splitlines() if line.startswith('iNote ')
                 and line[6:7].isdigit()]
        self.assertEqual(notes, ['iNote 0b0001', 'iNote 0x10000003', 'iNote 1', 'iNote 4'])
        flat = ['--icl', 'debug/Board.icl']
        self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat, extra=mode))

    def test_invalid_request_preserves_existing_output(self):
        self.board('board_shared')
        existing = self.root / 'result.pdl'
        existing.write_text('previous pattern')
        for setup, diagnostic in (
                ('iScan -ir IFA 4 -si 3; iScan -ir IFB 4 -si 3', 'one scan per apply'),
                ('iScan -ir IFA 4 -si 0bxxx1', 'binary'),
                ('iScan -ir IFB 4 -si 15 -so 0', 'expected 0, observed 1'),
                ('iScan IFB 31 -si 0', 'length differs')):
            with self.subTest(setup=setup):
                source = self.source(setup + '; iApply')
                error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
                self.assertIn(diagnostic, error)
                self.assertEqual(existing.read_text(), 'previous pattern')

    def test_data_register_requires_domain_qualified_update(self):
        self.board('board_distinct')
        board = self.root / 'data_board.icl'
        board.write_text((FIXTURE / 'board_distinct/board.icl').read_text().replace(
            'Module Board {', "Module Board { DataRegister side { WriteDataSource 1'b1; }"))
        self.inputs[self.inputs.index(FIXTURE / 'board_distinct/board.icl')] = board
        source = self.source('iScan IFB 32 -si 0; iApply')
        error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
        self.assertIn('scan-only storage', error)

    def test_other_tap_register_clock_must_belong_to_its_domain(self):
        source, bsdl = network(separate_clocks=True)
        interfaces = ''.join(
            f'ScanInterface lane{i} {{ Port TDI{i}; Port TDO{i}; Port TMS{i}; '
            f'Port TCK{i}; Port TRST{i}; }}' for i in range(2))
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop {' + interfaces)
        source = source.replace('InputPort reset = TRST1;',
                                "InputPort reset = TRST1; InputPort clock = TCK0;")
        model, bindings, program = (self.root / name for name in ('mixed.icl', 'board.bsdl', 'scan.pdl'))
        model.write_text(source)
        bindings.write_text(bsdl)
        program.write_text('iProcsForModule MultiTapTop\niReset; iScan -ir lane0 4 -si 3; iApply')
        self.inputs = ['--icl', model, '--bsdl', 'Probe0', bindings, '--bsdl', 'Probe1', bindings]
        error = self.run_tool(program, extra=('--physical_pdl',), ok=False)
        self.assertIn('peer controls', error)

    def test_shared_tms_and_clock_rejects_targeted_csu(self):
        self.board('board_shared', True)
        source = self.source('iScan -ir IFB 4 -si 15 -so 1; iApply')
        error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
        self.assertIn('shared TCK and TMS', error)


if __name__ == '__main__':
    unittest.main()
