#!/usr/bin/env python3
"""IEEE 1687 shadow-register events and concrete TAP replay."""
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else ROOT / 'build/icl-pattern-generation'
FIXTURE = ROOT / 'tests/cases/ours/pattern_generation/resources'
BSDL = FIXTURE.parent / 'access_link/simple.bsdl'


class HiddenEvents(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        (self.root / 'source.icl').write_bytes((FIXTURE / 'slices.icl').read_bytes())

    def run_tool(self, pdl='source.pdl', icl='source.icl', output='result.pdl', ok=True, extra=()):
        result = subprocess.run([str(BIN), '--icl', icl, '--pdl', pdl,
                                 '--bsdl', 'AccessProbe', str(BSDL), '--output', output, *extra],
                                cwd=self.root, capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return (self.root / output).read_text() if ok else result.stdout

    def test_protected_scan_vectors_survive_generated_replay(self):
        self.check_vectors('', 41)
        path = self.root / 'source.icl'
        path.write_text(path.read_text().replace("ResetValue 2'b00;",
                                                "CaptureSource gate; ResetValue 2'b00;"))
        self.check_vectors('iRead core.gate 2\n', 40)

    def check_vectors(self, read, count):
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 1\niApply\n'
            'iTake core.target\niWrite core.target 11\niWrite core.gate 2\niApply -together\n'
            + read + 'iWrite core.gate 0\niApply\niRelease core.target\n')
        def generate(stem, pdl, icl):
            debug = ('--debug',) if stem == 'result' else ()
            text = self.run_tool(pdl, icl, stem + '.pdl', extra=(
                *debug, '--stil', stem + '.stil', '--stil_timing', '100', '25', '75', '20'))
            return text, (self.root / (stem + '.stil')).read_bytes()
        result = generate('result', 'source.pdl', 'source.icl')
        self.assertEqual(result[1].count(b'V {'), count)
        if read:
            rows = [line for line in result[1].splitlines() if b'V {' in line]
            self.assertEqual([row.split(b'Drives = ')[1].split(b';')[0][-1:] for row in rows[-7:-2]],
                             [b'1', b'0', b'1', b'0', b'0'])
            self.assertEqual([row.split(b'Returns = ')[1][:1] for row in rows[-7:-2]],
                             [b'L', b'H', b'X', b'X', b'X'])
        self.assertEqual(result, generate('replay', 'result.pdl', 'source.icl'))
        self.assertEqual(result, generate('flat', 'source.pdl', 'debug/SliceTop.icl'))

    def test_reacquire_hidden_register(self):
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\n'
            'iTake core.target\niState core.target 0\niRelease core.target\n'
            'iWrite core.gate 2\niApply\niTake core.target\niState core.target[3:0] 11\n'
            'iWrite core.gate 0\niApply\niWrite core.gate 2\niApply\niRelease core.target\n')
        text = self.run_tool()
        self.assertEqual(text.count('iTake core.target'), 1)
        self.assertEqual(text.count('iRelease core.target'), 1)
        self.assertIn('iWrite core.gate 0b10\niApply\niTake core.target\niState', text)
        self.assertTrue(text.endswith('iWrite core.gate 0b10\niApply\niRelease core.target\n'))
        self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))

    def check_hold(self, body, extra=''):
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 2\niApply\n'
            + body + '\niWrite core.gate 0\niApply\n' + extra)
        output = self.run_tool(extra=('--debug',))
        self.assertEqual(output, self.run_tool(pdl='result.pdl', output='replay.pdl'))
        self.assertEqual(output, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))
        return output

    def test_masked_and_multiple_holds(self):
        with self.subTest(case='partial'):
            text = self.check_hold('iTake core.target[1:0]\niState core.target 11')
            self.assertIn('iTake {core.target[1:0]}\n', text)
            self.assertIn('iRelease {core.target[1:0]}\n', text)
            self.assertNotIn('iTake core.target\n', text)
        with self.subTest(case='multiple'):
            path = self.root / 'source.icl'
            path.write_text(path.read_text().replace(
                '  ScanMux route',
                '  ScanRegister tail[1:0] { ScanInSource target[0]; ResetValue 0; }\n  ScanMux route'
            ).replace("1'b1: target[0]", "1'b1: tail[0]"))
            text = self.check_hold('iTake core.target\niState core.target 11\n'
                                   'iTake core.tail\niState core.tail 2')
            for name in ('core.target', 'core.tail'):
                self.assertIn(f'iTake {name}\n', text)
                self.assertIn(f'iRelease {name}\n', text)

    def test_split_hold_replay(self):
        high = 'iState core.target[3:2] 2'
        low = 'iState core.target[1:0] 3'
        for parts in ((high, low), (low, high), (high, 'iState core.target[2:0] 3')):
            with self.subTest(parts=parts):
                output = self.check_hold('iTake core.target\n' + '\n'.join(parts))
                self.assertEqual(output.count('iState '), 2)
                self.assertNotIn('iState core.target ', output)

    def test_release_retake_and_nested_hold(self):
        path = self.root / 'source.icl'
        path.write_text(path.read_text().replace('  ScanMux route',
                                                 '  Alias inv = ~target[0];\n  ScanMux route'))
        text = self.check_hold('iTake core.target\niState core.target 11\n'
                               'iWrite core.gate 2\niApply\niRelease core.target[0]\n'
                               'iTake core.inv\niState core.inv 0')
        self.assertIn('iRelease {core.target[0]}\niTake {core.target[0]}\niState core.inv', text)
        for persistent in ('', ' -persistent'):
            with self.subTest(persistent=persistent):
                text = self.check_hold(
                    'iProc own {} {iTake core.target' + persistent + '; '
                    'iState core.target[1:0] 3; iState core.target[3:2] 2}\niCall own')
                self.assertEqual('iTake ' in text, bool(persistent))

    def test_split_hold_across_pattern_sets(self):
        (self.root / 'source.pdl').write_text('iPDLLevel 1\niProcsForModule SliceTop\n')
        (self.root / 'first.pdl').write_text(
            'iWrite core.gate 2\niApply\niTake core.target -persistent\n'
            'iState core.target[3:2] 2\niState core.target[1:0] 3\n')
        (self.root / 'next.pdl').write_text('iWrite core.gate 0\niApply\n')
        first = ('--pattern_set', 'first', '--pdl', 'first.pdl', '--pattern_set', 'next')
        last = ('--pdl', 'next.pdl')
        text = self.run_tool(extra=first + ('--no_initial_ireset',) + last)
        self.assertEqual(text.count('iTake '), 2)
        self.assertEqual(text, self.run_tool('result.pdl', output='again.pdl'))
        fresh = self.run_tool(extra=first + last)
        self.assertNotIn('iTake ', fresh)

    def test_unknown_assignment_preserves_output(self):
        (self.root / 'result.pdl').write_text('previous output')
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 2\niApply\n'
            'iTake core.target\niState core.target[3:2] 2\niState core.target[1:0] 0bx1\n'
            'iWrite core.gate 0\niApply\n')
        self.assertIn('unknown', self.run_tool(ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')

    def test_mixed_hidden_read(self):
        path = self.root / 'source.icl'
        path.write_text(path.read_text().replace("ResetValue 2'b00;",
                                                "CaptureSource gate; ResetValue 2'b00;"))
        for expected in ('10', '11', '1x'):
            with self.subTest(expected=expected):
                text = self.check_hold('iTake core.target\niState core.target 11\n'
                                       f'iRead core.gate 0b{expected}')
                self.assertEqual(text.count(f'iRead core.gate 0b{expected}\n'), 1)
                with (self.root / 'source.pdl').open('a') as source:
                    source.write('iNote [iGetReadData core.gate -bin]\niNote [iGetStatus]\n')
                observed = self.run_tool(output='observed.pdl', extra=('--model_readback',))
                self.assertTrue(observed.endswith(f'iNote 0b10\niNote {int(expected == "11")}\n'),
                                observed)
                self.assertIn('iTake core.target\n', text)

    def test_protected_gate_replays(self):
        for width in (4, 32):
            for capture in (False, True):
                with self.subTest(width=width, capture=capture):
                    source = (FIXTURE / 'slices.icl').read_text()
                    if capture:
                        source = source.replace("ResetValue 2'b00;", "CaptureSource 2'b11; ResetValue 2'b00;")
                        source = source.replace("ResetValue 4'b0;", "CaptureSource 4'b1010; ResetValue 4'b0;")
                    source = source.replace('target[3:0]', f'target[{width-1}:0]').replace("4'b", f"{width}'b")
                    (self.root / 'source.icl').write_text(source)
                    (self.root / 'source.pdl').write_text(
                        'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 2\niApply\n'
                        f'iTake core.target\niState core.target {(1 << width) - 1}\n'
                        'iWrite core.gate 0\niApply\niRelease core.target\n')
                    text = self.run_tool(extra=('--debug',))
                    self.assertIn('iTake core.target\niState core.target', text)
                    self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))
                    self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))
                    self.assertIn('iRelease core.target', self.run_tool(extra=('--model_readback',)))

    def test_original_vendor_slice_probes(self):
        for name in ('slice_high', 'slice_low', 'slice_release', 'slice_alias', 'slice_partial_write'):
            with self.subTest(name=name):
                (self.root / 'source.pdl').write_bytes((FIXTURE / f'{name}.pdl').read_bytes())
                if name == 'slice_low':
                    (self.root / 'result.pdl').write_text('previous output')
                    error = self.run_tool(ok=False)
                    self.assertIn('reserved core.gate', error)
                    self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')
                    continue
                text = self.run_tool(extra=('--debug',))
                self.assertIn('iWrite core.target 0b0101', text)
                self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_suppressed_capture_and_known_shadow_capture(self):
        for suppressed in (False, True):
            with self.subTest(suppressed=suppressed):
                source = (FIXTURE / 'slices.icl').read_text().replace(
                    "ResetValue 2'b00;", "CaptureSource 2'b11; ResetValue 2'b00;").replace(
                    "ResetValue 4'b0;", "CaptureSource 4'b1010; ResetValue 4'b0;")
                if suppressed:
                    source = source.replace('Instance core Of SliceInstrument;',
                                            "Instance core Of SliceInstrument { InputPort capture = 1'b0; }")
                (self.root / 'source.icl').write_text(source)
                (self.root / 'source.pdl').write_text(
                    'iProcsForModule SliceTop\niReset\niWrite core.gate 2\niApply\n'
                    'iWrite core.target 5\niApply\n')
                text = self.run_tool(extra=('--debug',))
                self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_wide_shadow_storage_and_resource_limit(self):
        for width in (32, 128, 1024):
            with self.subTest(width=width):
                source = (FIXTURE / 'slices.icl').read_text().replace(
                    'target[3:0]', f'target[{width - 1}:0]').replace(
                    "ResetValue 4'b0;", f"ResetValue {width}'b0;")
                (self.root / 'source.icl').write_text(source)
                (self.root / 'source.pdl').write_text(
                    'iProcsForModule SliceTop\niReset\niWrite core.target 5\niApply\n')
                if width == 1024:
                    (self.root / 'result.pdl').write_text('previous output')
                    self.assertIn('scan event resource limit', self.run_tool(ok=False))
                    self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')
                else:
                    text = self.run_tool(extra=('--debug',))
                    self.assertIn('iWrite core.target 0b' + format(5, f'0{width}b'), text)
                    self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))
                    self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_unknown_event_control_preserves_output(self):
        source = (FIXTURE / 'slices.icl').read_text().replace(
            'Instance core Of SliceInstrument;',
            "Instance core Of SliceInstrument { InputPort shift = 1'bx; }")
        (self.root / 'source.icl').write_text(source)
        (self.root / 'source.pdl').write_text(
            'iProcsForModule SliceTop\niReset\niWrite core.target 5\niApply\n')
        (self.root / 'result.pdl').write_text('previous output')
        self.run_tool(ok=False)
        self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')


if __name__ == '__main__':
    unittest.main()
