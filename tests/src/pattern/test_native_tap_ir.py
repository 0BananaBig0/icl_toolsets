#!/usr/bin/env python3
"""Ordinary instruction replay preserves masks, fill and fallback behavior."""
import unittest

import test_raw_tap_ir_scan as ir


class NativeTapIr(unittest.TestCase):
    run_tool = ir.RawTapIrScan.run_tool
    source = ir.RawTapIrScan.source
    replay = ir.RawTapIrScan.replay
    rejected = ir.RawTapIrScan.rejected

    def setUp(self):
        ir.RawTapIrScan.setUp(self)

    def test_already_equal_readonly_and_partial_fill(self):
        result = self.replay('iReset; '
            'iWrite tap.INSTRUCTION 3; iRead tap.INSTRUCTION 1; iApply; '
            'iWrite tap.INSTRUCTION 3; iRead tap.INSTRUCTION 1; iApply; '
            'iRead tap.INSTRUCTION 0bxx01; iApply -together; '
            'iWrite tap.INSTRUCTION[0] 0; iRead tap.INSTRUCTION 1; iApply; '
            'iScan -ir jtag 4 -si 3 -so 0bxx01; iApply; '
            'iWrite core.r 0xa5; iRead core.r 0; iApply\n')
        self.assertIn('iWrite tap.INSTRUCTION 0b0010', result)
        self.assertIn('iRead tap.INSTRUCTION 0bxx01', result)
        self.assertIn('iWrite core.r 0b10100101', result)

    def test_authored_comparison_and_owned_instruction(self):
        result = self.replay('iReset; iTake tap.INSTRUCTION; '
            'iWrite tap.INSTRUCTION 3; iRead tap.INSTRUCTION 15; iApply; '
            'iRunLoop 1 -tck; '
            'iWrite tap.INSTRUCTION[0] 0; iApply; '
            'iRead tap.INSTRUCTION 0bxx01; iApply\n')
        self.assertIn('iRead tap.INSTRUCTION 0b1111', result)
        self.assertIn('iWrite tap.INSTRUCTION 0b0010', result)

    def test_held_instruction_excludes_every_serial_opcode(self):
        fixtures = ir.FIXTURE.parent
        model = fixtures / 'resources/slices.icl'
        bsdl = fixtures / 'access_link/simple.bsdl'
        self.inputs = ['--icl', str(model), '--bsdl', 'AccessProbe', str(bsdl)]
        source = self.root / 'held.pdl'

        def program(bits):
            source.write_text('iPDLLevel 1\niProcsForModule SliceTop\niReset\n'
                              f'iTake tap.INSTRUCTION{bits}\niWrite tap.INSTRUCTION 15\niApply\n'
                              'iWrite core.target 5\niApply\n')

        # The two instruction names are alternate routes to the same instrument.
        program('[2]')
        output = self.run_tool(source, extra=('--debug',))
        self.assertIn('iWrite tap.INSTRUCTION 0b0100', output)
        flat = ['--icl', 'debug/SliceTop.icl']
        self.assertEqual(output, self.run_tool(source, 'flat.pdl', inputs=flat))
        for inputs, bits, mask in ((self.inputs, '', '1111'), (flat, '[3]', '1xxx')):
            program(bits)
            error = self.run_tool(source, inputs=inputs, ok=False)
            self.assertIn(f'reserved tap.INSTRUCTION = {mask} excludes every serial route to core.target',
                          error)
            self.assertEqual((self.root / 'result.pdl').read_text(), output)

        # A wildcard alternate opcode also remains eligible for a partial take.
        alternatives = self.root / 'alternatives.bsdl'
        alternatives.write_text(bsdl.read_text().replace('IJTAG_OFF (0100)', 'IJTAG_OFF (0100, 1X01)'))
        program('[3]')
        result = self.run_tool(source, inputs=[*self.inputs[:-1], str(alternatives)])
        self.assertRegex(result, r'iWrite tap.INSTRUCTION 0b1[01]01')

    def test_unknown_instruction_recovers_without_extra_comparisons(self):
        result = self.replay('iReset; '
            'iScan -ir jtag 4 -si 0bx011 -so 0bxx01; iApply; '
            'iWrite tap.INSTRUCTION 3; iApply; iWrite core.r 5; iApply\n')
        self.assertNotIn('iRead tap.INSTRUCTION', result)
        self.assertIn('iWrite tap.INSTRUCTION 0b0011', result)

    def test_noncanonical_capture_and_direct_reset_keep_fallback(self):
        original = (ir.FIXTURE / 'model.icl').read_text()
        disabled = original.replace('InputPort mode = tap.long_setup;',
            "InputPort mode = tap.long_setup; InputPort capture = 1'b0;")
        reset = original.replace('DataInPort mode;', 'DataInPort mode; ResetPort rst;')
        reset = reset.replace('  ScanInPort TDI;', '  ResetPort reset; ScanInPort TDI;')
        reset = reset.replace('InputPort mode = tap.long_setup;',
                              'InputPort mode = tap.long_setup; InputPort rst = reset;')
        for text in [disabled, reset]:
            with self.subTest(model=text):
                model = self.root / 'custom.icl'
                model.write_text(text)
                self.inputs[1] = str(model)
                self.replay('iReset; iWrite tap.INSTRUCTION 3; '
                            'iRead tap.INSTRUCTION 1; iApply; '
                            'iRead tap.INSTRUCTION 0bxx01; iApply\n')

    def test_primary_goal_and_end_state_are_not_dropped(self):
        for default in (0, 1):
            for initial in ('', f'iState marker {1 - default}; '):
                with self.subTest(default=default, initial=initial):
                    model = self.root / 'primary.icl'
                    model.write_text((ir.FIXTURE / 'model.icl').read_text().replace(
                        'Module RawIrTop {',
                        f"Module RawIrTop {{\n DataInPort marker; Alias idle = marker {{iApplyEndState 1'b{default};}}"))
                    self.inputs[1] = str(model)
                    result = self.replay('iReset; ' + initial + 'iWrite tap.INSTRUCTION 3; '
                        f'iRead tap.INSTRUCTION 1; iWrite marker {1 - default}; iApply; '
                        'iRead tap.INSTRUCTION 0bxx01; iApply\n')
                    self.assertIn('iWrite marker 0b1', result)
                    self.assertIn('iWrite marker 0b0', result)


if __name__ == '__main__':
    unittest.main()
