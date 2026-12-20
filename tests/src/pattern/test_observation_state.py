#!/usr/bin/env python3
"""History-only iState survives generation without changing device planning."""
import subprocess
import time
import unittest

import test_simultaneous_scan_chains as helpers
from test_data_register_state import BASE as DATA

SCAN = """Module Chains {
 ScanInPort si;
 ScanRegister value[3:0] { ScanInSource si; CaptureSource value; ResetValue 0; }
 ScanOutPort so { Source value[0]; }
 Alias inverted[3:0] = ~value;
}
"""
FLAGS = ('-LastReadValue', '-LastMiscompareValue')


class ObservationState(unittest.TestCase):
    setUp = helpers.SimultaneousChains.setUp
    run_tool = helpers.SimultaneousChains.run_tool
    replay = helpers.SimultaneousChains.replay

    def test_never_read_bits_and_initial_status(self):
        out = self.replay(SCAN, 'iPDLLevel 1; '
            'iNote "[iGetReadData value] [iGetMiscompares value] [iGetStatus]"; '
            'iNote [iGetStatus -clear]; '
            'iState value[1:0] 1 -LastReadValue; '
            'iNote "[iGetReadData value] [iGetReadData inverted]"; '
            'iNote "[iGetMiscompares value -hex] [iGetReadData value -dec]"; '
            'iRead value 0; iReset; iApply; iNote [iGetStatus];\n')
        self.assertIn(b'0bxxxx 0bxxxx 0', out)
        self.assertIn(b'0bxx01 0bxx10', out)
        self.assertIn(b'0xX X', out)
        self.assertNotIn(b'iRead ', out)

    def test_initial_status_does_not_supply_applied_observations(self):
        for command in ('iRead value', 'iRead value 0bxxxx', 'iRead value 0'):
            with self.subTest(command=command):
                icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                icl.write_text(SCAN)
                pdl.write_text('iPDLLevel 1; iReset; ' + command +
                               '; iApply; iGetReadData value\n')
                error = self.run_tool(icl, pdl, ok=False)
                self.assertIn('hardware readback', error)
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; '
            'iRead value; iApply; iNote [iGetStatus]; '
            'iRead value 0bxxxx; iApply; iNote [iGetStatus -clear];\n')
        self.assertEqual(out.count(b'iNote 0'), 2)
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(SCAN)
        for suffix in ('iGetStatus', 'iGetStatus -clear', 'iReset; iGetStatus'):
            pdl.write_text('iPDLLevel 1; iReset; iRead value 0; iApply; ' + suffix + '\n')
            error = self.run_tool(icl, pdl, ok=False)
            self.assertIn('hardware readback', error)

    def test_raw_status_without_comparisons_and_unknown_cared_results(self):
        model = (helpers.ROOT / 'tests/cases/ours/pattern_generation/static_child_scans/model.icl').read_text().replace('Module Top {', 'Module Chains {')
        out = self.replay(model, 'iPDLLevel 1; iReset; '
            'iScan client 16 -si 0 -so 0bxxxxxxxxxxxxxxxx; iApply; '
            'iNote [iGetStatus -clear]; iScan client 16 -si 0; iApply; '
            'iNote [iGetStatus];\n')
        self.assertEqual(out.count(b'iNote 0'), 2)
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(model)
        pdl.write_text('iPDLLevel 1; iReset; iScan client 16 -si 0 -so 0; '
                       'iApply; iGetStatus\n')
        self.assertIn('hardware readback', self.run_tool(icl, pdl, ok=False))

    def test_failed_apply_preserves_history_and_status(self):
        for unknown_status in (False, True):
            for first in ('iRead value 0bxxxx', 'iRead value 0'):
                for invalid in ('iRead value 0x10', 'iRead missing 0'):
                    with self.subTest(unknown_status=unknown_status,
                                      first=first, invalid=invalid):
                        setup = ('iRead value 0; iApply; '
                                 if unknown_status else '')
                        status = ('if {![catch {iGetStatus}]} '
                                  '{error {failed apply cleared unknown status}}; '
                                  if unknown_status else 'iNote [iGetStatus]; ')
                        body = 'iPDLLevel 1; iReset; ' + setup + (
                            'iState value 9 -LastReadValue; '
                            'iState value 6 -LastMiscompareValue; ' + first + '; ' +
                            invalid + '; if {![catch {iApply} message]} '
                            '{error {invalid apply was accepted}}; iReset; '
                            'iNote "[iGetReadData value] [iGetMiscompares value]"; ' +
                            status + '\n')
                        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                        icl.write_text(SCAN)
                        pdl.write_text(body)
                        output = self.root / 'result.pdl'
                        output.write_bytes(b'preserve old output\n')
                        error = self.run_tool(icl, pdl, ok=False)
                        expected = ('truncates significant bits' if '0x10' in invalid
                                    else 'unknown PDL target missing')
                        self.assertIn(expected, error)
                        self.assertNotIn('hardware readback', error)
                        self.assertEqual(output.read_bytes(), b'preserve old output\n')

    def test_supplied_getters_expand_without_changing_hardware(self):
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; '
                          'iState value 9 -LastReadValue; '
                          'iState value 6 -LastMiscompareValue; '
                          'iNote "[iGetReadData inverted -hex] [iGetMiscompares inverted -hex]"; '
                          'iWrite value [iGetReadData value -dec]; iApply;\n')
        self.assertIn(b'0x6 0x6', out)
        self.assertIn(b'iWrite value 0b1001', out)
        self.assertNotIn(b'iGet', out)
        self.assertEqual(out.count(b'iApply'), 1)

    def test_status_uses_controlling_state_on_queued_reads(self):
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(SCAN)
        for state in ('iState value 5', 'iState inverted[1:0] 0',
                      'iState value 5 -LastWrittenValue'):
            with self.subTest(state=state):
                pdl.write_text('iPDLLevel 1; iReset; iRead value; ' + state +
                               '; iApply; iGetStatus\n')
                self.assertIn('hardware readback', self.run_tool(icl, pdl, ok=False))
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; iRead value 5; '
            'iState value 0bxxxx; iApply; iNote [iGetStatus];\n')
        self.assertIn(b'iNote 0', out)
        for flag in FLAGS:
            self.replay(SCAN, 'iPDLLevel 1; iReset; iRead value; '
                'iState value 5 ' + flag + '; iApply; iNote [iGetStatus];\n')

    def test_status_uses_latest_overlapping_read_bits(self):
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; iRead value 0; '
            'iRead inverted 0bxxxx; iApply; iNote [iGetStatus];\n')
        self.assertIn(b'iNote 0', out)
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(SCAN)
        for reads in ('iRead value 0; iRead inverted[1:0] 0bxx',
                      'iRead inverted 0bxxxx; iRead value[0] 0'):
            pdl.write_text('iPDLLevel 1; iReset; ' + reads +
                           '; iApply; iGetStatus\n')
            self.assertIn('hardware readback', self.run_tool(icl, pdl, ok=False))

    def test_status_uses_surviving_normalized_raw_scans(self):
        model = (helpers.ROOT / 'tests/cases/ours/pattern_generation/static_child_scans/model.icl').read_text().replace('Module Top {', 'Module Chains {')
        out = self.replay(model, 'iPDLLevel 1; iReset; '
            'iScan client 16 -so 0; iScan client -chain default 16 -si 0; '
            'iApply; iNote [iGetStatus];\n')
        self.assertIn(b'iNote 0', out)
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(model)
        for scans in (
            'iScan client 16 -si 0; iScan client -chain default 16 -so 0',
            'iScan child.local 8 -so 0; iScan client 16 -si 0'):
            pdl.write_text('iPDLLevel 1; iReset; ' + scans +
                           '; iApply; iGetStatus\n')
            self.assertIn('hardware readback', self.run_tool(icl, pdl, ok=False))

    def test_status_normalizes_grouped_raw_masks(self):
        model = (helpers.ROOT / 'tests/cases/ours/pattern_generation/static_child_scans/model.icl').read_text().replace('Module Top {', 'Module Chains {')
        for literal in ('{0bxxxx xxxx xxxx xxxx}', '{0bxxxx\nxxxx xxxx xxxx}',
                        '{0xX X\nX X}'):
            with self.subTest(literal=literal):
                out = self.replay(model, 'iPDLLevel 1; iReset; '
                    'iScan client 16 -si 0 -so ' + literal +
                    '; iApply; iNote [iGetStatus];\n')
                self.assertIn(b'iNote 0', out)

    def test_apply_validates_all_queued_operands_before_history(self):
        model = SCAN.replace(' ScanInPort si;', ' ScanInPort si; SelectPort sel; '
            'CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort tck; ResetPort reset;')
        model = model.replace(' Alias inverted', " Alias combo[1:0] = value[1], si;\n"
            ' ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; '
            'Port ue; Port tck; Port reset;}\n Alias inverted')
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(model)
        for invalid, diagnostic in (
            ('iRead si 0', 'observable storage or outputs'),
            ('iRead combo 0', 'observable storage or outputs'),
            ('iWrite missing 0', 'unknown PDL target missing'),
            ('iWrite value 0x10', 'truncates significant bits'),
            ('iScan client 4 -si 0x10', 'scan data exceeds scan length')):
            with self.subTest(invalid=invalid):
                pdl.write_text('iPDLLevel 1; iState value 3 -LastReadValue; '
                    'iState value 6 -LastMiscompareValue; iRead value; ' +
                    invalid + '; catch {iApply}; iReset; '
                    'iNote "[iGetReadData value] [iGetMiscompares value]";\n')
                output = self.root / 'result.pdl'
                output.write_bytes(b'preserve old output\n')
                error = self.run_tool(icl, pdl, ok=False)
                self.assertIn(diagnostic, error)
                self.assertNotIn('hardware readback', error)
                self.assertEqual(output.read_bytes(), b'preserve old output\n')

    def test_rejected_apply_mode_keeps_history_and_status(self):
        out = self.replay(SCAN, 'iPDLLevel 1; '
            'iState value 3 -LastReadValue; iState value 6 -LastMiscompareValue; '
            'iRead value; if {![catch {iApply -end_in_pause} message]} '
            '{error {unsupported apply was accepted}}; iReset; '
            'iNote $message; iNote "[iGetReadData value] [iGetMiscompares value]"; '
            'iNote [iGetStatus];\n')
        self.assertIn(b'unsupported iApply option', out)
        self.assertIn(b'0b0011 0b0110', out)
        self.assertIn(b'iNote 0', out)

    def test_pending_and_reset_discarded_reads_keep_supplied_history(self):
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; '
                          'iState value 9 -LastReadValue; iRead value 0; '
                          'iNote [iGetReadData value -dec]; '
                          'iState value 6 -LastReadValue; '
                          'iNote [iGetReadData value -dec]; '
                          'iReset; iApply; iNote [iGetReadData value -dec];\n')
        self.assertIn(b'iNote 9', out)
        self.assertEqual(out.count(b'iNote 6'), 2)
        self.assertNotIn(b'iRead ', out)

    def test_partial_read_invalidation_and_explicit_restoration(self):
        out = self.replay(SCAN, 'iPDLLevel 1; iReset; '
                          'iState value 9 -LastReadValue; '
                          'iRead inverted[0] 1; iApply; '
                          'iNote [iGetReadData value[3:1] -dec]; '
                          'iState value[0] 1 -LastReadValue; '
                          'iNote [iGetReadData value -dec];\n')
        self.assertIn(b'iNote 4', out)
        self.assertIn(b'iNote 9', out)
        self.assertEqual(out.count(b'iApply'), 1)

    def test_live_or_unsupplied_history_preserves_outputs(self):
        bodies = (
            'iState value 3 -LastReadValue; iRead value; iApply; iGetReadData value',
            'iState value 3 -LastReadValue; iRead value 0bxxxx; iApply; iGetReadData value',
            'iRead value 0; iState value 3 -LastReadValue; iApply; iGetReadData value',
            'iState value 3 -LastMiscompareValue; iRead value 0; iApply; iGetMiscompares value',
            'iState value 3 -LastReadValue; iGetReadData value -chain lane',
            'iState value 3 -LastReadValue; iGetReadData value -hex -chain lane',
        )
        for body in bodies:
            with self.subTest(body=body):
                icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
                icl.write_text(SCAN)
                pdl.write_text('iPDLLevel 1; iReset; ' + body + '\n')
                output, debug = self.root / 'result.pdl', self.root / 'debug/Chains.icl'
                debug.parent.mkdir(exist_ok=True)
                output.write_bytes(b'old output\n')
                debug.write_bytes(b'old debug\n')
                error = self.run_tool(icl, pdl, ok=False)
                self.assertIn('hardware readback', error)
                self.assertIn('source.pdl:', error)
                self.assertEqual(output.read_bytes(), b'old output\n')
                self.assertEqual(debug.read_bytes(), b'old debug\n')

    def test_explicit_unknown_history_formats(self):
        out = self.replay(SCAN, 'iPDLLevel 1; '
                          'iState value 0bxxxx -LastReadValue; '
                          'iState value 0b1xx1 -LastMiscompareValue; '
                          'iNote "[iGetReadData value] [iGetReadData value -hex] '
                          '[iGetReadData value -dec] [iGetMiscompares value -hex]";\n')
        self.assertIn(b'0bxxxx 0xX X 0xx', out)
        self.assertNotIn(b'iApply', out)

    def test_explicit_getters_survive_reset_source_replay(self):
        icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
        icl.write_text(SCAN)
        body = ('iPDLLevel 1; iReset; iState value 9 -LastReadValue; '
                'iWrite value [iGetReadData value -dec]; iApply;\n')
        pdl.write_text(body)
        result = subprocess.run(
            [str(helpers.BIN), '--icl', str(icl), '--pdl', str(pdl),
             '--top_module', 'Chains', '--output', str(self.root / 'result.pdl'),
             '--only_release_local_reset', str(self.root / 'reset.pdl'), '--debug'],
            capture_output=True, text=True, timeout=45)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual((self.root / 'reset.pdl').read_text(), body)
        self.assertEqual((self.root / 'result.pdl').read_bytes(),
                         self.run_tool(icl, self.root / 'reset.pdl', 'reset-replay.pdl'))

    def test_explicit_getter_scale(self):
        count = 1024
        body = ('iPDLLevel 1; iState value 9 -LastReadValue;\n' +
                'iNote [iGetReadData value -dec];\n' * count)
        start = time.monotonic()
        out = self.replay(SCAN, body)
        self.assertEqual(out.count(b'iNote 9'), count)
        print(f'explicit history: {count} getters, {len(body)} PDL bytes, '
              f'three replays {time.monotonic() - start:.3f}s')
        source = ('Module Chains {\n' + ''.join(
            f'DataRegister value{i}[3:0];\n' for i in range(count)) + '}\n')
        body = 'iPDLLevel 1;\n' + ''.join(
            f'iState value{i} 9 -LastReadValue; iNote [iGetReadData value{i} -dec];\n'
            for i in range(count))
        start = time.monotonic()
        out = self.replay(source, body)
        self.assertEqual(out.count(b'iNote 9'), count)
        print(f'sparse history: {count} targets, {len(body)} PDL bytes, '
              f'three replays {time.monotonic() - start:.3f}s')
        width = 65536
        source = f'Module Chains {{ DataRegister value[{width - 1}:0]; }}\n'
        body = ('iPDLLevel 1; iState value 0x' + 'f' * (width // 4) +
                ' -LastReadValue;\n'
                'iNote [string length [iGetReadData value -hex]];\n'
                'iNote [string length [iGetReadData value -dec]];\n')
        start = time.monotonic()
        out = self.replay(source, body)
        self.assertIn(b'iNote 16386', out)
        self.assertIn(b'iNote 19729', out)
        print(f'wide history: {width} bits, {len(body)} PDL bytes, '
              f'three replays {time.monotonic() - start:.3f}s')

    def test_history_does_not_change_scan_state_or_fill(self):
        for flag in FLAGS:
            out = self.replay(SCAN, f'iReset; iState value 9 {flag}; '
                              'iRead value 0; iApply;\n')
            self.assertIn(f'iState value 0b1001 {flag}'.encode(), out)
            self.assertIn(b'iRead value 0b0000', out)
            self.assertNotIn(b'iWrite value 0b1001', out)

    def test_history_does_not_replace_pending_values(self):
        for flag in FLAGS:
            out = self.replay(SCAN, 'iReset; iWrite value 5; iRead value 0; '
                              f'iState value 9 {flag}; iApply;\n')
            self.assertIn(b'iWrite value 0b0101', out)
            self.assertIn(b'iRead value 0b0000', out)
            self.assertEqual(out.count(b'iApply'), 1)

    def test_history_only_has_no_device_transaction(self):
        for flag in FLAGS:
            out = self.replay(DATA, f'iState value 0b1x01 {flag};\n')
            self.assertNotIn(b'iApply', out)
            self.assertNotIn(b'iWrite', out)
            self.assertIn(f'iState value 0b1x01 {flag}'.encode(), out)

    def test_data_and_primary_history_do_not_change_snapshot(self):
        for flag in FLAGS:
            out = self.replay(DATA, 'iState enable 0; iState value 6; '
                              f'iState enable 1 {flag}; iState value 9 {flag}; '
                              'iRead q 6; iApply;\n')
            self.assertNotIn(b'iWrite', out)
            self.assertIn(b'iRead q 0b0110', out)

    def test_history_does_not_lock_taken_unwritten_resources(self):
        for flag in FLAGS:
            out = self.replay(DATA, 'iReset; iState enable 1; iTake value; '
                              f'iState value 9 {flag}; iWrite value 6; iApply; '
                              'iRead q 6; iApply;\n')
            self.assertIn(b'iRead q 0b0110', out)

    def test_taken_unwritten_gate_remains_automatically_writable(self):
        source = SCAN.replace(' ScanRegister value',
                              ' ScanRegister gate { ScanInSource si; ResetValue 0; }\n ScanRegister value')
        source = source.replace('ScanInSource si; CaptureSource value',
                                'ScanInSource gate; CaptureSource value')
        source = source.replace(' ScanOutPort so { Source value[0]; }',
                                " ScanMux route SelectedBy gate { 1'b0: gate; 1'b1: value[0]; }\n"
                                ' ScanOutPort so { Source route; }')
        for flag in FLAGS:
            out = self.replay(source, f'iReset; iTake gate; iState gate 0 {flag}; '
                              'iWrite value 9; iApply;\n')
            self.assertIn(b'iWrite gate 0b1', out)

    def test_state_only_does_not_restore_end_state(self):
        source = """Module Chains {
 DataInPort pin;
 Alias idle = pin { iApplyEndState 1'b0; }
}
"""
        for flag in FLAGS + ('-LastWrittenValue',):
            out = self.replay(source, f'iState pin 1 {flag};\n')
            self.assertNotIn(b'iApply', out)
            self.assertNotIn(b'iWrite', out)

    def test_reset_control_history_still_requires_real_release(self):
        source = """Module Child {
 ScanInPort si; ResetPort rst { ActivePolarity 0; }
 ScanRegister value[3:0] { ScanInSource si; CaptureSource value; ResetValue 0; }
 ScanOutPort so { Source value[0]; }
}
Module Chains {
 ScanInPort si;
 ScanRegister gate { ScanInSource si; CaptureSource gate; ResetValue 0; }
 ResetPort global { ActivePolarity 0; }
 DataMux gate_reset SelectedBy gate { 1'b0: 1'b0; 1'b1: global; }
 Instance c Of Child { InputPort si=gate; InputPort rst=gate_reset; }
 ScanOutPort so { Source c.so; }
}
"""
        for flag in FLAGS:
            icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
            icl.write_text(source)
            pdl.write_text(f'iReset; iState gate 1 {flag}; iWrite c.value 9; iApply;\n')
            output, reset = self.root / 'result.pdl', self.root / 'reset.pdl'
            result = subprocess.run([str(helpers.BIN), '--icl', str(icl), '--pdl', str(pdl),
                                     '--top_module', 'Chains', '--output', str(output),
                                     '--only_release_local_reset', str(reset)], capture_output=True, text=True, timeout=45)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('iWrite gate 0b1', reset.read_text())
            self.assertIn(flag, reset.read_text())
            self.assertEqual(output.read_bytes(), self.run_tool(icl, reset, 'again.pdl'))

    def test_instruction_history_does_not_assume_controller_state(self):
        fixture = helpers.ROOT / 'tests/cases/ours/pattern_generation/access_link'
        pdl, output = self.root / 'source.pdl', self.root / 'result.pdl'
        args = [str(helpers.BIN), '--icl', str(fixture / 'simple.icl'),
                '--bsdl', 'AccessProbe', str(fixture / 'simple.bsdl'),
                '--pdl', str(pdl), '--output', str(output), '--debug']
        for flag in FLAGS:
            pdl.write_text(f'iState tap.INSTRUCTION 0 {flag};\n')
            result = subprocess.run(args, capture_output=True, text=True, timeout=45)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn(flag, output.read_text())
            self.assertNotIn('iApply', output.read_text())
            pdl.write_bytes(output.read_bytes())
            again = subprocess.run(args, capture_output=True, text=True, timeout=45)
            self.assertEqual(again.returncode, 0, again.stdout + again.stderr)
        pdl.write_text('iState tap.INSTRUCTION 0;\n')
        result = subprocess.run(args, capture_output=True, text=True, timeout=45)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('controller-owned', result.stdout + result.stderr)

    def test_alias_slice_and_hierarchical_prefix(self):
        child = SCAN.replace('Module Chains', 'Module Child')
        source = child + '''Module Chains {
 ScanInPort si; Instance c Of Child { InputPort si=si; }
 ScanOutPort so { Source c.so; }
}'''
        for flag in FLAGS:
            out = self.replay(source, 'iPDLLevel 1; iProcsForModule Child; '
                              f'iProc history {{}} {{iState inverted[2:1] 0b1x {flag}}}; '
                              'iProcsForModule Chains; iReset; iCall c.history; '
                              'iRead c.value 0; iApply;\n')
            self.assertIn(f'iState {{c.inverted[2:1]}} 0b1x {flag}'.encode(), out)

    def test_history_retains_merge_order(self):
        body = ('iPDLLevel 1; iProcsForModule Chains; '
                'iProc first {} {iState value 9 -LastReadValue; iRead value 0; iApply}; '
                'iProc second {} {iState value 6 -LastMiscompareValue; iRead value 0; iApply}; '
                'iReset; iMerge -begin; iCall first; iCall second; iMerge -end;\n')
        out = self.replay(SCAN, body)
        self.assertEqual(out.count(b'iApply'), 2)
        self.assertLess(out.index(b'-LastReadValue'), out.index(b'-LastMiscompareValue'))

    def test_invalid_targets_values_and_readback_stay_diagnosed(self):
        source = SCAN.replace(' Alias', ' DataOutPort q[3:0] { Source value; }\n Alias')
        for body in ('iState q 0 -LastReadValue',
                     'iState value 16 -LastReadValue',
                     'iState value 0 -unknown',
                     'iState absent 0 -LastMiscompareValue',
                     'iReset; iState value 9 -LastReadValue; iRead value 0; '
                     'iApply; set v [iGetReadData value]'):
            icl, pdl = self.root / 'source.icl', self.root / 'source.pdl'
            icl.write_text(source)
            pdl.write_text(body + '\n')
            output = self.root / 'result.pdl'
            output.write_bytes(b'old output\n')
            self.run_tool(icl, pdl, ok=False)
            self.assertEqual(output.read_bytes(), b'old output\n')

    def test_history_stream_scale(self):
        count = 4096
        body = ''.join(f'iState value {i % 16} {FLAGS[i % 2]};\n'
                       for i in range(count))
        start = time.monotonic()
        out = self.replay(DATA, body)
        self.assertEqual(out.count(b'iState'), count)
        self.assertNotIn(b'iApply', out)
        print(f'observation history: {count} statements, {len(body)} PDL bytes, '
              f'three replays {time.monotonic() - start:.3f}s')


if __name__ == '__main__':
    unittest.main()
