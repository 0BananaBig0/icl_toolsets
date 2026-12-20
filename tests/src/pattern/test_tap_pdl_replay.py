#!/usr/bin/env python3
"""Explicit TAP instruction transactions survive flat PDL generation."""
import pathlib
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
FIXTURE = ROOT / 'tests/cases/ours/pattern_generation/access_link'
BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else ROOT / 'build/icl-pattern-generation'


class TapPdlReplay(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = pathlib.Path(temp.name)
        self.inputs = ['--icl', str(FIXTURE / 'simple.icl'), '--bsdl',
                       'AccessProbe', str(FIXTURE / 'simple.bsdl')]

    def run_tool(self, source, output='result.pdl', ok=True, inputs=None, extra=(), timeout=40):
        result = subprocess.run([str(BIN), *(self.inputs if inputs is None else inputs),
                                 '--pdl', str(source), '--output', output, *extra],
                                cwd=self.root, text=True, capture_output=True, timeout=timeout)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return (self.root / output).read_text() if ok else result.stdout

    def generate(self, body, **kwargs):
        source = self.root / 'source.pdl'
        source.write_text('iProcsForModule AccessTop\niReset\n' + body)
        return self.run_tool(source, **kwargs)

    def test_implicit_ir_is_explicit_and_idempotent(self):
        text = self.generate('iWrite core.r 0x59\niApply\n', extra=('--debug',))
        self.assertEqual(text.count('iApply\n'), 2)
        self.assertIn('iWrite tap.INSTRUCTION 0b0011\n', text)
        self.assertIn('iRead tap.INSTRUCTION 0b0001\niApply\n', text)
        self.assertLess(text.index('iWrite tap.INSTRUCTION'), text.index('iWrite core.r'))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(self.root / 'source.pdl', 'flat.pdl',
                                            inputs=['--icl', 'debug/AccessTop.icl']))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'flat-replay.pdl',
                                            inputs=['--icl', 'debug/AccessTop.icl']))

    def test_configured_corpus_flat_icl_and_pdl_are_canonical(self):
        fixtures = FIXTURE.parent
        cases = (
            ('mixed_io/vendor.icl', 'mixed_io/vendor_primary.pdl',
             'MixedPrimaryDataProbe', ('AccessProbe',), b'iRead core.value 0b0101'),
            ('mixed_io/vendor.icl', 'mixed_io/vendor_scan.pdl',
             'MixedScanDataProbe', ('AccessProbe',), b'iRead core.value 0b0101'),
            ('multiple_taps/multiple_explicit.icl', 'multiple_taps/multiple_explicit.pdl',
             'MultiTapTop', ('ProbeA', 'ProbeB'), b'iRead b.value 0b1010'),
            ('multiple_taps/single_explicit.icl', 'multiple_taps/single_explicit.pdl',
             'MultiTapTop', ('ProbeA',), b'iRead a.value 0b0101'),
            ('multiple_taps/single_second_entity.icl', 'multiple_taps/single_second_entity.pdl',
             'MultiTapTop', ('ProbeB',), b'iRead a.value 0b0101'),
            ('port_control_merge/network.icl', 'port_control_merge/computed.pdl',
             'PortControlTop', ('AccessProbe',), b'iRead core.a 0b1001'),
            ('resources/slices.icl', 'resources/slice_partial_write.pdl',
             'SliceTop', ('AccessProbe',), b'iWrite core.target 0b0101'),
            ('resources/vendor.icl', 'resources/vendor_close_reopen.pdl',
             'ResourceAccessTop', ('AccessProbe',), b'iWrite core.leaf.value 0b10100101'),
            ('scan_data_registers/vendor.icl', 'scan_data_registers/vendor.pdl',
             'ScanData', ('AccessProbe',), b'iRead core.value 0b0110'),
        )
        for index, (icl, pdl, top, entities, access) in enumerate(cases):
            with self.subTest(icl=icl, pdl=pdl, top=top):
                bsdl = (FIXTURE / 'simple.bsdl' if entities == ('AccessProbe',)
                        else fixtures / 'multiple_taps/models.bsdl')
                bound_inputs = ['--icl', fixtures / icl]
                for entity in entities:
                    bound_inputs.extend(('--bsdl', entity, bsdl))
                options = ('--top_module', top, '--debug')
                case = self.root / str(index)
                generated = case / 'source/result.pdl'
                self.run_tool(fixtures / pdl, generated, inputs=bound_inputs,
                              extra=options)
                pdl_bytes = generated.read_bytes()
                flat = generated.parent / 'debug' / (top + '.icl')
                flat_bytes = flat.read_bytes()
                self.assertIn(access, pdl_bytes.splitlines())
                for label, program, inputs in (
                        ('flat', fixtures / pdl, ['--icl', flat]),
                        ('generated', generated, bound_inputs),
                        ('flat-generated', generated, ['--icl', flat])):
                    with self.subTest(replay=label):
                        output = case / label / 'result.pdl'
                        self.run_tool(program, output, inputs=inputs, extra=options)
                        self.assertEqual(output.read_bytes(), pdl_bytes)
                        self.assertEqual((output.parent / 'debug' / flat.name).read_bytes(),
                                         flat_bytes)

    def test_configured_corpus_keeps_access_link_requirements(self):
        fixtures = FIXTURE.parent / 'multiple_taps'
        source = fixtures / 'single_explicit.icl'
        bsdl = fixtures / 'models.bsdl'
        missing_child = self.root / 'missing_child.icl'
        missing_child.write_text(source.read_text().replace(
            '  Instance a Of TapCell { InputPort reset = TRSTA; }\n', ''))
        output = self.root / 'result.pdl'
        flat = self.root / 'debug/MultiTapTop.icl'
        flat.parent.mkdir()
        output.write_bytes(b'previous PDL\n')
        flat.write_bytes(b'previous ICL\n')
        cases = (
            (source, 'single_explicit.pdl', (),
             'no BSDL model loaded for entity ProbeA'),
            (missing_child, 'single_explicit.pdl', ('ProbeA',),
             'unknown instance a'),
            (fixtures / 'multiple_implicit.icl', 'multiple_implicit.pdl',
             ('ProbeA', 'ProbeB'), 'multiple TAPs require explicit reset connectivity'),
        )
        for icl, pdl, entities, diagnostic in cases:
            with self.subTest(icl=icl.name):
                inputs = ['--icl', icl]
                for entity in entities:
                    inputs.extend(('--bsdl', entity, bsdl))
                error = self.run_tool(fixtures / pdl, inputs=inputs, ok=False,
                                      extra=('--top_module', 'MultiTapTop', '--debug'))
                self.assertIn(diagnostic, error)
                self.assertEqual(output.read_bytes(), b'previous PDL\n')
                self.assertEqual(flat.read_bytes(), b'previous ICL\n')

    def test_explicit_ir_preserves_comparison_and_group(self):
        for value in ('0b0001', '0bxx01', '0b1011'):
            with self.subTest(value=value):
                text = self.generate('iWrite tap.INSTRUCTION[3:0] 0b0011\n'
                                     f'iRead tap.INSTRUCTION[3:0] {value}\niApply\n'
                                     'iWrite core.r 5\niApply\n')
                self.assertEqual(text.count('iApply\n'), 2)
                self.assertIn(f'iRead tap.INSTRUCTION {value}\n', text)
                self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_ir_read_only_retains_instruction_and_does_not_add_compare(self):
        text = self.generate('iWrite tap.INSTRUCTION 3\niApply\n'
                             'iRead tap.INSTRUCTION\niApply\n'
                             'iWrite core.r 5\niApply\n')
        self.assertEqual(text.count('iApply\n'), 3)
        self.assertEqual(text.count('iWrite tap.INSTRUCTION 0b0011\n'), 2)
        self.assertEqual(text.count('iRead tap.INSTRUCTION'), 1)
        self.assertIn('iRead tap.INSTRUCTION 0bxxxx\n', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_instruction_only_together_and_mixed_rejection(self):
        text = self.generate('iWrite tap.INSTRUCTION 3\niApply -together\n')
        self.assertIn('iApply -together\n', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        previous = (self.root / 'result.pdl').read_bytes()
        error = self.generate('iWrite tap.INSTRUCTION 3\niWrite core.r 5\n'
                              'iApply -together\n', ok=False)
        self.assertIn('iApply -together', error)
        self.assertEqual(previous, (self.root / 'result.pdl').read_bytes())

    def test_ir_read_after_reset_retains_reset_instruction(self):
        text = self.generate('iRead tap.INSTRUCTION 1\niApply\n')
        self.assertIn('iWrite tap.INSTRUCTION 0b0010\n', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_ambiguous_reset_instruction_requires_explicit_write(self):
        model = self.root / 'multiple-reset.bsdl'
        model.write_text((FIXTURE / 'simple.bsdl').read_text().replace(
            'IDCODE (0010)', 'IDCODE (0010, 0101)'))
        self.inputs[-1] = str(model)
        for body in ('iRead tap.INSTRUCTION; iApply',
                     'iWrite tap.INSTRUCTION[0] 1; iRead tap.INSTRUCTION; iApply'):
            with self.subTest(body=body):
                error = self.generate(body, ok=False)
                self.assertIn('ambiguous instruction', error)
        text = self.generate('iWrite tap.INSTRUCTION 3; iRead tap.INSTRUCTION; iApply')
        self.assertIn('iWrite tap.INSTRUCTION 0b0011', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        text = self.generate('iWrite core.r 5; iApply')
        self.assertIn('iWrite tap.INSTRUCTION 0b0011', text)

    def test_controller_assumptions_and_synthetic_data_still_rejected(self):
        error = self.generate('iState tap.INSTRUCTION 3\n', ok=False)
        self.assertIn('controller-owned', error)
        error = self.generate('iWrite tap.DEVICE_ID 0\niApply\n', ok=False)
        self.assertIn('synthetic TAP data registers', error)

    def test_sib_closes_with_update_and_reopens_for_next_update(self):
        fixture = FIXTURE.parent / 'resources'
        self.inputs[1] = str(fixture / 'vendor.icl')
        text = self.run_tool(fixture / 'vendor_close_reopen.pdl')
        self.assertEqual(text.count('iApply\n'), 5)
        groups = text.split('iApply\n')
        self.assertIn('iWrite tap.INSTRUCTION', groups[0])
        for opening, closing, value in ((1, 2, '10100101'), (3, 4, '01011010')):
            self.assertIn('iWrite core.gate 0b01\n', groups[opening])
            self.assertIn('iWrite core.gate 0b00\n', groups[closing])
            self.assertIn(f'iWrite core.leaf.value 0b{value}\n', groups[closing])
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_transitive_reset_preserves_scanned_reset_held_storage(self):
        fixture = FIXTURE.parent / 'local_reset'
        self.inputs = ['--icl', str(fixture / 'nested.icl'), str(fixture / 'vendor.icl'),
                       '--bsdl', 'AccessProbe', str(FIXTURE / 'simple.bsdl'),
                       '--top_module', 'ResetAccessTop']
        text = self.run_tool(fixture / 'vendor.pdl', extra=('--only_release_local_reset', 'reset.pdl'))
        groups = text.split('iApply\n')
        self.assertEqual(text.count('iApply\n'), 4)
        self.assertIn('iWrite core.root 0b1\n', groups[1])
        self.assertNotIn('iRead core.branch.release', groups[1])
        self.assertNotIn('iWrite core.branch.release', groups[1])
        self.assertIn('iWrite core.branch.release 0b1\n', groups[2])
        self.assertIn('iWrite core.a.value 0b1010\n', groups[3])
        self.assertIn('iWrite core.b.value 0b0011\n', groups[3])
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        reset = (self.root / 'reset.pdl').read_text()
        self.assertNotIn('tap.INSTRUCTION', reset)
        self.assertNotIn('iRead core.branch.release', reset)
        tail = self.root / 'history-tail.pdl'
        tail.write_text('iPDLLevel 1; '
                        'iNote unread=[iGetReadData core.branch.release -bin]; '
                        'iNote mismatch=[iGetMiscompares core.branch.release -bin];\n')
        for program, name, local in (
                (fixture / 'vendor.pdl', 'source-history.pdl',
                 ('--only_release_local_reset', 'source-reset.pdl')),
                (self.root / 'result.pdl', 'generated-history.pdl', ())):
            output = self.run_tool(program, name,
                                   extra=(*local, '--model_readback', '--pdl', str(tail)))
            self.assertIn('iNote unread=0bx\n', output)
            self.assertIn('iNote mismatch=0bx\n', output)


if __name__ == '__main__':
    unittest.main()
