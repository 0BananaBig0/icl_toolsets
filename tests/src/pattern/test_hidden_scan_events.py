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

    def test_multiple_capture_overlap(self):
        path = self.root / 'source.icl'
        source = path.read_text().replace("ResetValue 2'b00;", "CaptureSource 2'b11; ResetValue 2'b00;")
        source = source.replace("ResetValue 4'b0;", "CaptureSource 4'b1110; ResetValue 4'b0;")
        source = source.replace("1'b1: target[0]", "1'b1: tail[0]").replace(
            '  ScanMux route', '  ScanRegister tail[1:0] { ScanInSource target[0]; ResetValue 0; }\n'
            '  ScanMux route')
        # Exhaust all concrete assignments to the two unknown capture bits.
        for count, valid in [(2, []), (3, ['100'])]:
            streams = [format(x, f'0{count}b') for x in range(1 << count)]
            self.assertEqual([s for s in streams if all(
                (s[::-1] + '111110' + format(t, '02b'))[:8] == '00111111'
                for t in range(4))], valid)
        for mode in ('full', 'ascending', 'inverted', 'masked'):
            with self.subTest(mode=mode):
                network = source
                take = 'iTake core.target\niTake core.tail'
                if mode == 'ascending':
                    network = source.replace('tail[1:0]', 'tail[0:1]').replace(
                        'tail[0]; }', 'tail[1]; }')
                if mode == 'inverted':
                    network = source.replace('ScanInSource target[0]', 'ScanInSource ~target[0]')
                if mode == 'masked':
                    take = 'iTake core.target[3]\niTake core.tail[0]'
                path.write_text(network)
                tail = 0 if mode == 'inverted' else 3
                (self.root / 'source.pdl').write_text(
                    'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 1\niApply\n'
                    f'{take}\niWrite core.target 15\niWrite core.tail {tail}\n'
                    'iWrite core.gate 2\niApply -together\niWrite core.gate 0\niApply\n')
                timing = ('--stil', 'scan.stil', '--stil_timing', '100', '25', '75', '20')
                text = self.run_tool(extra=('--debug', *timing))
                waveform = (self.root / 'scan.stil').read_bytes()
                rows = [r for r in waveform.splitlines() if b'V {' in r]
                self.assertEqual(len(rows), 40)
                self.assertEqual(b''.join(r.split(b'Drives = ')[1].split(b';')[0][-1:]
                                          for r in rows[-5:-2]), b'100')
                self.assertEqual(text, self.run_tool('result.pdl', output='again.pdl', extra=timing))
                self.assertEqual(waveform, (self.root / 'scan.stil').read_bytes())
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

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

    def test_hidden_primary_and_end_state(self):
        for end, initial in ((False, 0), (True, 0), (True, 1)):
            with self.subTest(end=end, initial=initial):
                port = ' DataInPort marker;'
                if end:
                    port += " Alias idle = marker { iApplyEndState 1'b0; }"
                source = (FIXTURE / 'slices.icl').read_text().replace(
                    'Module SliceTop {', 'Module SliceTop {' + port)
                (self.root / 'source.icl').write_text(source)
                program = ('iPDLLevel 1\niProcsForModule SliceTop\niReset\n'
                           'iState marker 0\niWrite core.gate 2\niApply\n'
                           f'iState marker {initial}\niTake core.target\niState core.target 11\n')
                if not end:
                    program += 'iWrite marker 1\n'
                program += 'iWrite core.gate 0\niApply\niRelease core.target\n'
                (self.root / 'source.pdl').write_text(program)
                text = self.run_tool(extra=('--debug',))
                self.assertIn('iWrite core.gate 0b00', text)
                if not end:
                    self.assertIn('iWrite marker 0b1', text)
                elif initial:
                    self.assertIn('iWrite marker 0b0', text)
                self.assertEqual(text, self.run_tool(pdl='result.pdl', output='again.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))
                if end and initial:
                    (self.root / 'source.pdl').write_text(program.replace(
                        'iState marker 1', 'iTake marker\niState marker 1'))
                    self.assertIn('conflicts with reserved', self.run_tool(ok=False))
                    self.assertEqual((self.root / 'result.pdl').read_text(), text)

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

    def wide_model(self, width):
        source = (FIXTURE / 'slices.icl').read_text().replace(
            'target[3:0]', f'target[{width - 1}:0]').replace(
            "ResetValue 4'b0;", f"ResetValue {width}'b0;")
        (self.root / 'source.icl').write_text(source)

    def test_dense_capture_overlap(self):
        for width in (1536, 2048, 4096):
            for mask in ('full', 'partial', 'match'):
                with self.subTest(width=width, mask=mask):
                    self.wide_model(width)
                    path = self.root / 'source.icl'
                    capture = 1 << (width * 3 // 4 - 1) if mask == 'match' else 0
                    path.write_text(path.read_text().replace("ResetValue 2'b00;",
                        "CaptureSource 2'b00; ResetValue 2'b00;").replace(
                        f"ResetValue {width}'b0;",
                        f"CaptureSource {width}'b{capture:b}; ResetValue {width}'b0;"))
                    held = 'core.target' + (f'[{width-17}:0]' if mask == 'partial' else '')
                    body = ('iPDLLevel 1\niProcsForModule SliceTop\niReset\n'
                            f'iWrite core.gate 2\niApply\niTake {held}\niState core.target 1\n'
                            f'iWrite core.gate 0\niApply\niRelease {held}\n')
                    (self.root / 'source.pdl').write_text(body)
                    text = self.run_tool(extra=('--debug',))
                    self.assertEqual(text, self.run_tool('result.pdl', output='again.pdl'))
                    self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_sparse_capture_overlap(self):
        for width in (256, 1024, 2048):
            with self.subTest(width=width):
                self.wide_model(width)
                path = self.root / 'source.icl'
                position = 3 * width // 4 - 1
                capture = f'{1 << position:0{width}b}'
                path.write_text(path.read_text().replace("ResetValue 2'b00;",
                    "CaptureSource 2'b00; ResetValue 2'b00;").replace(
                    f"ResetValue {width}'b0;",
                    f"CaptureSource {width}'b{capture}; ResetValue {width}'b0;"))
                chain = '00' + capture
                # Shift in zeroes until the surviving LSB first matches.
                for clocks in range(2, position + 1):
                    self.assertEqual(chain[-1 - clocks], '1' if clocks == position else '0')
                body = ('iPDLLevel 1\niProcsForModule SliceTop\niReset\n'
                        'iWrite core.gate 2\niApply\niTake core.target[0]\niState core.target 1\n'
                        'iWrite core.gate 0\niApply\niRelease core.target[0]\n')
                (self.root / 'source.pdl').write_text(body)
                text = self.run_tool(extra=('--debug',))
                self.assertEqual(text, self.run_tool('result.pdl', output='again.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_wide_setup_from_reset(self):
        self.wide_model(1024)
        for name, value in [('tap.INSTRUCTION', '0011'), ('core.gate', '01')]:
            with self.subTest(name=name):
                write = f'iWrite {name} 0b{value}'
                (self.root / 'source.pdl').write_text(
                    f'iProcsForModule SliceTop\niReset\n{write}\niApply\n')
                text = self.run_tool(extra=('--debug',))
                self.assertIn(write, text)
                if name == 'core.gate':
                    self.assertIn('iRead tap.INSTRUCTION 0b0001', text)
                self.assertEqual(text, self.run_tool(pdl='result.pdl', output='again.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_wide_shadow_storage_and_resource_limit(self):
        for width in (32, 128, 1024):
            with self.subTest(width=width):
                self.wide_model(width)
                (self.root / 'source.pdl').write_text(
                    'iProcsForModule SliceTop\niReset\niWrite core.target 5\niApply\n')
                text = self.run_tool(extra=('--debug',))
                self.assertIn('iWrite core.target 0b' + format(5, f'0{width}b'), text)
                self.assertEqual(text, self.run_tool(pdl='result.pdl', output='replay.pdl'))
                self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_repeated_wide_chain_from_reset(self):
        self.wide_model(256)
        path = self.root / 'source.icl'
        previous = 'gate'
        chain = []
        for name in ('head', 'middle', 'last', 'target'):
            chain.append(f"ScanRegister {name}[255:0] {{ ScanInSource {previous}[0]; ResetValue 256'b0; }}")
            previous = name
        path.write_text(path.read_text().replace(
            "ScanRegister target[255:0] { ScanInSource gate[0]; ResetValue 256'b0; }",
            '\n  '.join(chain)))
        (self.root / 'source.pdl').write_text(
            'iProcsForModule SliceTop\n' + 'iReset\niWrite core.target 5\niApply\n' * 3)
        text = self.run_tool(extra=('--debug',))
        self.assertEqual(text.count('iWrite core.middle '), 3)
        self.assertEqual(text, self.run_tool(pdl='result.pdl', output='again.pdl'))
        self.assertEqual(text, self.run_tool(icl='debug/SliceTop.icl', output='flat.pdl'))

    def test_disabled_link_cannot_supply_a_hidden_bit(self):
        self.wide_model(1024)
        path = self.root / 'source.icl'
        source = path.read_text().replace('ScanInSource gate[0];', 'ScanInSource link.so;')
        source = source.replace('  ScanMux route', '''  Instance link Of Link { InputPort si = gate[0]; }
  ScanMux route''')
        path.write_text(source + """
Module Link {
  ScanInPort si;
  ScanOutPort so { Source si; Enable 1'b0; }
}
""")
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 2\niApply\n'
            'iTake core.target[0]\niState core.target 1\niWrite core.gate 0\niApply\n')
        (self.root / 'result.pdl').write_text('previous output')
        self.assertIn('resource limit', self.run_tool(ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')

    def test_unproved_wide_control_preserves_output(self):
        self.wide_model(1024)
        path = self.root / 'source.icl'
        path.write_text(path.read_text().replace('ScanInSource gate[0];',
                                                'ScanInSource ~gate[0];'))
        (self.root / 'source.pdl').write_text(
            'iProcsForModule SliceTop\niReset\niWrite core.target 5\niApply\n')
        (self.root / 'result.pdl').write_text('previous output')
        self.assertIn('scan event resource limit', self.run_tool(ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output')

    def test_wide_hidden_ones(self):
        self.wide_model(1024)
        path = self.root / 'source.icl'
        path.write_text(path.read_text().replace("ResetValue 2'b00;",
            "CaptureSource 2'b11; ResetValue 2'b00;").replace("ResetValue 1024'b0;",
            "CaptureSource 1024'b1010; ResetValue 1024'b0;"))
        self.check_hold(f'iTake core.target\niState core.target {(1 << 1024) - 1}')
        # STIL needs a physical load in place of the logical assumption.
        (self.root / 'source.pdl').write_text(
            'iPDLLevel 1\niProcsForModule SliceTop\niReset\niWrite core.gate 1\niApply\n'
            f'iTake core.target\niWrite core.target {(1 << 1024) - 1}\n'
            'iWrite core.gate 2\niApply -together\niWrite core.gate 0\niApply\n')
        timing = ('--stil', 'wide.stil', '--stil_timing', '100', '25', '75', '20')
        text = self.run_tool(extra=timing)
        waveform = (self.root / 'wide.stil').read_bytes()
        self.assertEqual(text, self.run_tool('result.pdl', output='again.pdl', extra=timing))
        self.assertEqual(waveform, (self.root / 'wide.stil').read_bytes())
        rows = [r for r in (self.root / 'wide.stil').read_bytes().splitlines() if b'V {' in r]
        stream = b''.join(r.split(b'Drives = ')[1].split(b';')[0][-1:] for r in rows[-1026:-2])
        self.assertEqual(stream, b'1' * 1022 + b'00')
        self.assertEqual((stream[::-1] + b'11' + b'0' * 1020 + b'1010')[:1026],
                         b'00' + b'1' * 1024)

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
