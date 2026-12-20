#!/usr/bin/env python3
"""IEEE 1687-2014 6.5.2(h): default loads and temporary overrides."""
import pathlib
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else ROOT / 'build/icl-pattern-generation'
MODEL = '''Module EndState {
  ScanInPort si;
  ScanRegister trigger[1:0] { ScanInSource si; ResetValue 2'b00; }
  ScanOutPort so { Source trigger[0]; }
  Alias idle_trigger = trigger[0] { iApplyEndState 1'b0; }
}'''


class ApplyEndState(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        (self.root / 'source.icl').write_text(MODEL)

    def run_tool(self, body=None, source='source.pdl', output='result.pdl',
                 icl='source.icl', ok=True, extra=()):
        if body is not None:
            (self.root / source).write_text('iProcsForModule EndState\n' + body)
        result = subprocess.run([str(BIN), '--icl', icl, '--pdl', source,
                                 '--output', output, *extra], cwd=self.root,
                                capture_output=True, text=True, timeout=40)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return (self.root / output).read_text() if ok else result.stdout

    def replay(self, text, extra=()):
        self.assertEqual(text, self.run_tool(source='result.pdl', output='replay.pdl', extra=extra))
        self.assertEqual(text, self.run_tool(icl='debug/EndState.icl', output='flat.pdl', extra=extra))
        self.assertEqual(text, self.run_tool(icl='debug/EndState.icl', source='result.pdl', output='both.pdl',
                                             extra=extra))

    def test_final_override_restored_and_unrelated_bits_preserved(self):
        text = self.run_tool('iReset\niWrite trigger 3\niApply\n', extra=('--debug',))
        self.assertEqual(text.count('iApply\n'), 2)
        self.assertIn('iWrite trigger 0b11\niApply\niWrite trigger 0b10\niApply\n', text)
        self.replay(text)

    def test_override_expires_on_following_read_or_empty_apply(self):
        for next_group in ('iRead trigger 3\niApply\n', 'iApply\n'):
            with self.subTest(next_group=next_group):
                text = self.run_tool('iReset\niWrite idle_trigger 1\niApply\n' + next_group,
                                     extra=('--debug',))
                self.assertEqual(text.count('iApply\n'), 2)
                self.assertEqual(text.count('iWrite trigger 0b00\n'), 1)
                if next_group.startswith('iRead'):
                    self.assertIn('iRead trigger 0b11', text)
                self.replay(text)

    def test_repeated_override_lasts_each_apply(self):
        text = self.run_tool('iReset\niWrite idle_trigger 1\niApply\n'
                             'iWrite trigger[0] 1\niApply\n', extra=('--debug',))
        self.assertEqual(text.count('iApply\n'), 3)
        self.assertEqual(text.count('iWrite trigger 0b01\n'), 2)
        self.replay(text)

    def test_inverted_alias_default_and_x_write(self):
        (self.root / 'source.icl').write_text(MODEL.replace(
            '= trigger[0] { iApplyEndState 1\'b0;', '= ~trigger[0] { iApplyEndState 1\'b1;'))
        text = self.run_tool('iReset\niWrite idle_trigger 0\niApply\n'
                             'iWrite trigger 0b1x\niApply\n', extra=('--debug',))
        self.assertIn('iWrite trigger 0b01\niApply\niWrite trigger 0b10\niApply\n', text)
        self.assertEqual(text.count('iApply\n'), 2)
        self.replay(text)

    def test_primary_input_default(self):
        (self.root / 'source.icl').write_text('''Module EndState {
          DataInPort pin;
          Alias idle = pin { iApplyEndState 1'b0; }
        }''')
        text = self.run_tool('iWrite pin 1\niApply\n', extra=('--debug',))
        self.assertIn('iWrite pin 0b1\niApply\niWrite pin 0b0\niApply\n', text)
        self.replay(text)

    def test_forwarded_primary_x_uses_source_default(self):
        for source, value, initial, final in (('pin', "1'b0", '1', '0'),
                                             ('~pin', "1'b1", '0', '0')):
            with self.subTest(source=source):
                (self.root / 'source.icl').write_text(f"""Module EndState {{
                  DataInPort pin;
                  DataOutPort out {{ Source {source}; }}
                  Alias idle = out {{ iApplyEndState {value}; }}
                }}""")
                text = self.run_tool(f'iWrite out {initial}\niApply\n'
                                     'iWrite out 0bx\niApply\n', extra=('--debug',))
                self.assertEqual(text.count('iApply\n'), 2)
                self.assertTrue(text.endswith(f'iWrite pin 0b{final}\niApply\n'))
                self.replay(text)

    def test_sib_default_closes_with_target_update(self):
        (self.root / 'source.icl').write_text("""Module EndState {
          ScanInPort si;
          ScanRegister gate { ScanInSource si; ResetValue 1'b0; }
          ScanRegister target[3:0] { ScanInSource gate; ResetValue 4'b0000; }
          ScanMux route SelectedBy gate { 1'b0: gate; 1'b1: target[0]; }
          ScanOutPort so { Source route; }
          Alias idle = gate { iApplyEndState 1'b0; }
        }""")
        text = self.run_tool('iReset\niWrite target 9\niApply\n', extra=('--debug',))
        self.assertEqual(text.count('iApply\n'), 2)
        self.assertIn('iWrite gate 0b0\niWrite target 0b1001\niApply\n', text)
        self.replay(text)

    def test_reserved_override_cannot_be_restored_implicitly(self):
        error = self.run_tool('iReset\niTake trigger\niWrite trigger 1\niApply\n'
                              'iApply\n', ok=False)
        self.assertIn('reserved trigger', error)
        self.assertFalse((self.root / 'result.pdl').exists())

    def test_final_restoration_failure_reports_source(self):
        error = self.run_tool('iReset\niTake trigger\niWrite trigger 1\niApply\n', ok=False)
        self.assertIn('source.pdl:5:', error)
        self.assertIn('final iApplyEndState restoration', error)
        self.assertIn('iApplyEndState conflicts with reserved', error)
        self.assertFalse((self.root / 'result.pdl').exists())

    def test_wide_primary_default_round_trip(self):
        width = 1024
        (self.root / 'source.icl').write_text(f"""Module EndState {{
          DataInPort pins[{width - 1}:0];
          Alias idle[{width - 1}:0] = pins {{ iApplyEndState {width}'b0; }}
        }}""")
        start = time.monotonic()
        text = self.run_tool('iWrite pins 0b' + '1' * width + '\niApply\n',
                             extra=('--debug',))
        self.assertEqual(text.count('iApply\n'), 2)
        self.assertTrue(text.endswith('iWrite pins 0b' + '0' * width + '\niApply\n'))
        elapsed = time.monotonic() - start
        self.replay(text)
        print(f'end-state primary bits={width} source_seconds={elapsed:.3f}')

    def test_unknown_primary_before_intermediate_scan_is_replayable(self):
        for default in (0, 1):
            for initial in ('', f'iState marker {1 - default}; '):
                with self.subTest(default=default, initial=initial):
                    model = MODEL.replace('  ScanInPort si;', f"""  DataInPort marker;
  DataInPort untouched;
  Alias marker_idle = marker {{ iApplyEndState 1'b{default}; }}
  ScanInPort si;""")
                    (self.root / 'source.icl').write_text(model)
                    text = self.run_tool('iReset; ' + initial +
                        f'iWrite trigger 3; iRead trigger 0; iWrite marker {1 - default}; iApply; '
                        'iRead trigger 3; iApply\n', extra=('--debug',))
                    self.assertNotIn('iWrite untouched', text)
                    self.assertIn(f'iWrite marker 0b{1 - default}', text)
                    self.assertTrue(text.endswith('iApply\n'))
                    self.replay(text)

    def test_indexed_inverted_primary_default_replays(self):
        model = MODEL.replace('  ScanInPort si;', """  DataInPort pins[5:4];
  Alias idle = ~pins[5] { iApplyEndState 1'b1; }
  ScanInPort si;""")
        (self.root / 'source.icl').write_text(model)
        text = self.run_tool('iReset; iWrite trigger 3; iWrite idle 0; iApply; '
                             'iRead trigger 3; iApply\n', extra=('--debug',))
        self.replay(text)

    def test_unknown_primary_before_multiple_data_writes_replays(self):
        model = (ROOT / 'tests/cases/ours/pattern_generation/data_registers/addressed.icl').read_text()
        model = model.replace('Module AddressedData {', """Module EndState {
          DataInPort marker;
          Alias marker_idle = marker { iApplyEndState 1'b0; }""")
        (self.root / 'source.icl').write_text(model)
        text = self.run_tool('iReset; iWrite a 3; iWrite b 5; iWrite marker 1; iApply\n',
                             extra=('--debug',))
        self.replay(text)

    def test_known_primary_override_with_initial_comparison_replays(self):
        model = (ROOT / 'tests/cases/ours/pattern_generation/data_registers/addressed.icl').read_text()
        model = model.replace('Module AddressedData {', """Module EndState {
          DataInPort marker;
          Alias marker_idle = marker { iApplyEndState 1'b0; }""")
        (self.root / 'source.icl').write_text(model)
        text = self.run_tool('iReset; iWrite address 1; iWrite we 0; iWrite re 1; '
            'iWrite data 0; iApply; iState marker 1; '
            'iRead a 0; iWrite b 5; iWrite marker 1; iApply\n', extra=('--debug',))
        self.replay(text)

    def test_data_register_override_through_read_and_restoration(self):
        data_path = """  DataInPort data;
  DataInPort en;
  DataRegister value { WriteDataSource data; WriteEnSource en; ResetValue 1'b0; }
  DataOutPort observed { Source value; }
  Alias idle_value = value { iApplyEndState 1'b0; }
"""
        for mixed in (False, True):
            with self.subTest(mixed=mixed):
                model = MODEL.replace('  ScanInPort si;', data_path + '  ScanInPort si;')
                if mixed:
                    model = model.replace('ScanInSource si;', 'ScanInSource si; CaptureSource trigger;')
                else:
                    model = 'Module EndState {\n' + data_path + '}'
                (self.root / 'source.icl').write_text(model)
                scan_write = 'iWrite trigger 3; ' if mixed else ''
                scan_read = 'iRead trigger 3; ' if mixed else ''
                text = self.run_tool('iPDLLevel 1\niReset; iWrite value 1; ' + scan_write + 'iApply\n'
                                     'iRead observed 1; ' + scan_read + 'iApply\n'
                                     'iNote [iGetReadData observed -bin]\n'
                                     'iRead observed 0; iApply\n'
                                     'iNote [iGetReadData observed -bin]; iNote [iGetStatus]\n',
                                     extra=('--debug', '--model_readback'))
                self.assertEqual(text.count('iWrite data 0b0\niApply\n'), 1)
                self.assertIn('iRead observed 0b1\niApply\niWrite data 0b0\niApply\niNote 0b1\n', text)
                self.assertTrue(text.endswith('iRead observed 0b0\niApply\niNote 0b0\niNote 0\n'))
                self.replay(text, extra=('--model_readback',))

    def test_scan_driven_end_state_reads_leave_scan_update_to_restoration(self):
        model = """Module EndState {
  ScanInPort si;
  ScanRegister bus[1:0] { ScanInSource si; ResetValue 2'b00; }
  DataRegister value { WriteDataSource bus[0]; WriteEnSource bus[1]; ResetValue 1'b0; }
  ScanOutPort so { Source bus[0]; }
  DataOutPort observed { Source value; }
  Alias idle_value = value { iApplyEndState 1'b0; }
}"""
        interface = """  SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
  UpdateEnPort update; TCKPort clock;
  ScanInterface client {
    Port si; Port so; Port select; Port capture; Port shift; Port update; Port clock;
  }
"""
        (self.root / 'source.icl').write_text(model.replace(
            '  ScanRegister bus', interface + '  ScanRegister bus'))
        text = self.run_tool('iReset; iWrite value 1; iApply; iRead observed 1; iApply; '
                             'iRead observed 0; iApply\n', extra=('--debug',))
        self.replay(text)
        self.assertEqual(text.count('iApply\n'), 3)

        (self.root / 'source.icl').write_text(model.replace(
            'ScanInSource si;', 'ScanInSource si; CaptureSource bus;'))
        for target, expected, access, held, repeat in [
                ('observed', 1, '', 0, ''),
                ('value', 0, '', 0, 'iWrite value 0; iApply; '),
                ('observed', 1, 'iRead bus 3;', 0, ''),
                ('observed', 1, 'iWrite value 0;', 0, ''),
                ('observed', 1, 'iWrite value 1;', 1, '')]:
            with self.subTest(target=target, access=access):
                text = self.run_tool(
                    'iPDLLevel 1\niReset; iWrite value 1; iApply\n'
                    f'iRead {target} {expected}; {access} iApply; iNote [iGetReadData {target} -bin]\n'
                    f'{repeat}iRead {target} {held}; iApply; '
                    f'iNote [iGetReadData {target} -bin]\n'
                    'iNote [iGetStatus]\n', extra=('--debug', '--model_readback'))
                self.replay(text, extra=('--model_readback',))
                self.assertEqual(text.count('iWrite bus 0b11\n'), 1 + held)
                self.assertEqual(text.count('iWrite bus 0b10\n'), 2 if repeat else 1)
                self.assertIn(f'iRead {target} 0b{expected}\niWrite bus 0b1{held}\n', text)
                self.assertIn('iApply\niNote 0b1\n', text)
                self.assertTrue(text.endswith(f'iNote 0b{held}\niNote {1 - expected}\n'))

        for ports, access in [
                ('', 'iWrite value 0; iApply -together'),
                ('DataInPort marker;', 'iWrite marker 1; iApply'),
                ('DataInPort pin;', 'iApply'),
                ('DataInPort pin;', 'iWrite value 0; iApply'),
                ('DataInPort pin;', 'iWrite value 0; iApply -together'),
                ('DataInPort pin;', 'iRead bus 2; iApply')]:
            with self.subTest(access=access):
                source = model.replace('ScanInPort si;', 'ScanInPort si; ' + ports)
                if ports == 'DataInPort pin;':
                    source = source.replace('WriteDataSource bus[0]', 'WriteDataSource pin')
                    source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource bus;')
                (self.root / 'source.icl').write_text(source)
                text = self.run_tool('iReset; iWrite value 1; iApply; '
                                     f'iRead observed 1; {access}; iRead observed 0; iApply\n',
                                     extra=('--debug',))
                self.replay(text)
                if not ports:
                    self.assertIn('iRead observed 0b1\niWrite bus 0b10\niApply -together\n', text)
                elif 'marker' in access:
                    self.assertIn('iRead observed 0b1\niWrite marker 0b1\niWrite bus 0b10\niApply\n', text)
                else:
                    apply = 'iApply -together' if '-together' in access else 'iApply'
                    self.assertIn(f'iRead observed 0b1\niWrite pin 0b0\n{apply}\n', text)
                    self.assertEqual(text.count('iWrite pin 0b0\n'), 1)
                    self.assertEqual(text.count('iWrite bus 0b10\n'), 1 if access == 'iApply' else 2)

    def test_end_state_read_under_local_reset_preserves_reset_release_replay(self):
        (self.root / 'source.icl').write_text("""Module Cell {
  ResetPort rst;
  DataInPort data;
  DataInPort en;
  DataRegister value { WriteDataSource data; WriteEnSource en; ResetValue 0; }
  DataOutPort q { Source value; }
  Alias idle = value { iApplyEndState 1'b0; }
}
Module EndState {
  ResetPort rst;
  DataInPort data;
  DataInPort en;
  DataInPort reset_data;
  DataRegister reset_hold { WriteDataSource reset_data; WriteEnSource 0; ResetValue 0; }
  DataMux reset_gate SelectedBy reset_hold { 1'b0: rst; 1'b1: 1'b1; }
  Instance c Of Cell { InputPort data = data; InputPort en = en; InputPort rst = reset_gate; }
  DataOutPort observed { Source c.q; }
}""")
        self.run_tool('iPDLLevel 1\niReset; iState reset_data 0; iWrite c.value 1; iApply\n'
                      'iState reset_hold 1; iRead observed 1; iApply\n'
                      'iNote [iGetReadData observed -bin]\n'
                      'iRead observed 0; iApply; iNote [iGetReadData observed -bin]\n',
                      extra=('--model_readback', '--only_release_local_reset', 'released.pdl'))
        replay = self.run_tool(source='result.pdl', output='replay.pdl',
                               extra=('--model_readback', '--only_release_local_reset', 'replayed-release.pdl'))
        self.assertIn('iNote 0b1\n', replay)
        self.assertTrue(replay.endswith('iRead observed 0b0\niApply\niNote 0b0\n'))
        self.assertNotIn('iWrite reset_hold', (self.root / 'replayed-release.pdl').read_text())

    def test_invalid_directives_do_not_publish(self):
        models = [
            "Module EndState { DataInPort pin; Alias a = pin { iApplyEndState 1'b0; } Alias b = pin { iApplyEndState 1'b1; } }",
            "Module EndState { DataOutPort tie { Source 1'b0; } Alias a = tie { iApplyEndState 1'b1; } }",
            MODEL.replace("iApplyEndState 1'b0", "iApplyEndState 1'bx"),
            MODEL.replace("iApplyEndState 1'b0", "iApplyEndState 1'b1"),
            MODEL.replace("ResetValue 2'b00;", ''),
            MODEL.replace('ScanOutPort so', "Alias conflict = trigger[0] { iApplyEndState 1'b1; } ScanOutPort so"),
            '''Module EndState { DataInPort pin; DataInPort en;
               DataOutPort out { Source pin; Enable en; }
               Alias idle = out { iApplyEndState 1'b0; } }''',
        ]
        for model in models:
            with self.subTest(model=model):
                (self.root / 'source.icl').write_text(model)
                (self.root / 'result.pdl').write_text('previous output\n')
                error = self.run_tool('iApply\n', ok=False, extra=('--debug',))
                self.assertIn('iApplyEndState', error)
                self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output\n')
                self.assertFalse((self.root / 'debug/EndState.icl').exists())


if __name__ == '__main__':
    unittest.main()
