"""Exercise resume checks across all five stages with synthetic tool outputs."""
from pathlib import Path
import tempfile
import time
import unittest
from unittest import mock

import run_local_reset_scale as scale


class Resume(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.case = scale.generate(self.root, 'hundreds')
        self.gen = self.root / 'generator'
        self.trace = self.root / 'pdl_pattern_trace'
        for binary in (self.gen, self.trace):
            binary.write_text(binary.name)
        self.first, vendor = self.vendor(scale.prepare_vendor(self.case, 'T1'))
        coverage = dict(domains=1, targets=2, writes=3, reads=5, releases=4, compared_bits=40,
                        reassertions=0, projection_sha256='a' * 64)
        for patch in (mock.patch.object(scale, 'TESSENT', str(vendor)),
                      mock.patch.object(scale, 'execute', self.execute),
                      mock.patch.object(scale, 'check_structure', return_value=260),
                      mock.patch.object(scale, 'check_schedule',
                                        side_effect=lambda *a, **kw: coverage.copy())):
            patch.start()
            self.addCleanup(patch.stop)
        scale.accept_vendor(self.case, 'T1', self.first)
        scale.run_native(self.case, 'N1', self.gen)
        scale.run_native(self.case, 'N2', self.gen)

    def vendor(self, bundle, name='remote'):
        from test_local_reset_scale import Gates
        return Gates.vendor(self, bundle, name)

    def execute(self, command, folder, name, seconds, memory_mib):
        args = scale.timed_command(command, folder, name, memory_mib)
        stdout = folder / (name + '.stdout')
        if command[0] == self.trace:
            scale.save(stdout, dict(binding=scale.TOP, operations=[dict(writes=[1, 2])]))
        else:
            self.assertEqual(command[0], self.gen)
            stdout.touch()
            output = folder / command[command.index('--output') + 1]
            output.write_text('scheduled\n')
            if '--only_release_local_reset' in command:
                released = folder / command[command.index('--only_release_local_reset') + 1]
                source = output if name == 'replay' else self.case / 'inputs/explicit.pdl'
                released.write_bytes(source.read_bytes())
            if '--local_reset_structure' in command:
                scale.save(folder / 'structure.json', {})
        (folder / (name + '.stderr')).touch()
        (folder / (name + '.time')).write_text('0 0 0 1\n')
        scale.save(folder / (name + '.json'), dict(command=list(map(str, args)), cwd=str(folder),
                   start=time.time(), end=time.time(), seconds=seconds, memory_mib=memory_mib,
                   exit_code=0, wall_s=0, cpu_s=0, peak_kib=1))
        return stdout

    def rehash(self, stage):
        path = self.case / 'stage' / (stage + '.json')
        receipt = scale.load(path)
        receipt['files'] = scale.files(self.case / stage)
        scale.save(path, receipt)

    def test_recycled_t1(self):
        bundle = scale.prepare_vendor(self.case, 'T2')
        self.assertEqual(scale.load(bundle / 'bundle.json')['cases'][0]['pdl'], ['N2/released.pdl'])
        with self.assertRaises(ValueError):
            scale.accept_vendor(self.case, 'T2', self.first)
        self.assertFalse((self.case / 'stage/T2.json').exists())

    def test_changed_n2_source(self):
        path = self.case / 'N2/generate.json'
        record = scale.load(path)
        args = record['command']
        index = args.index('--pdl') + 1
        self.assertEqual(args[index], str(self.case / 'inputs/implicit.pdl'))
        args[index] = str(self.case / 'inputs/explicit.pdl')
        scale.save(path, record)
        self.rehash('N2')
        with self.assertRaises(ValueError):
            scale.prepare_vendor(self.case, 'T2')
        self.assertFalse((self.case / 'T2').exists())

    def test_rewrite_repeats_the_explicit_schedule(self):
        # Implicit planning can keep a SIB open across releases. Its main
        # must still replay exactly, while the rewritten input is explicit.
        folder = self.case / 'N2'
        for name in ('native.pdl', 'replay.pdl', 'replay-released.pdl'):
            (folder / name).write_text('kept open\n')
        self.rehash('N2')
        self.assertEqual(scale.require_stage(self.case, 'N2')['status'], 'PASS')
        (folder / 'repeat.pdl').write_text('kept open\n')
        self.rehash('N2')
        with self.assertRaisesRegex(ValueError, 'explicit schedule'):
            scale.prepare_vendor(self.case, 'T2')
        self.assertFalse((self.case / 'T2').exists())

    def test_failure_metadata_cannot_replace_e_receipt(self):
        returned, _ = self.vendor(scale.prepare_vendor(self.case, 'T2'), 'second')
        scale.accept_vendor(self.case, 'T2', returned)
        folder = self.case / 'E'
        folder.mkdir()
        for status, expected in [('PASS', 'INCONCLUSIVE'), ('FAIL', 'FAIL'),
                                 ('INCONCLUSIVE', 'INCONCLUSIVE')]:
            with self.subTest(status=status):
                scale.save(folder / 'failure.json', dict(status=status, reason='interrupted'))
                row = scale.summarize(self.root)['hundreds']
                self.assertEqual(row['E']['status'], expected)

    def test_resume_equivalence(self):
        returned, _ = self.vendor(scale.prepare_vendor(self.case, 'T2'), 'second')
        scale.accept_vendor(self.case, 'T2', returned)
        scale.compare_case(self.case, self.gen, self.trace)
        with mock.patch.object(scale, 'execute', side_effect=AssertionError('resume ran a tool')):
            self.assertEqual(scale.require_stage(self.case, 'E')['status'], 'PASS')
            self.assertEqual(scale.summarize(self.root)['hundreds']['E']['status'], 'PASS')
            for binary in (self.gen, self.trace):
                with self.subTest(changed=binary.name):
                    binary.write_text('changed')
                    row = scale.summarize(self.root)['hundreds']
                    binary.write_text(binary.name)
                    self.assertEqual(row['T1']['status'], 'PASS')
                    self.assertNotEqual(row['N1']['status'], 'PASS')
                    self.assertEqual(row['E']['status'], 'BLOCKED')
            for name in ('T1', 'T2'):
                with self.subTest(reverse=name):
                    path = self.case / 'E' / (name + '-reverse.stdout')
                    original = path.read_bytes()
                    if name == 'T1':
                        path.unlink()
                    else:
                        scale.save(path, dict(binding=scale.TOP, operations=[dict(writes=[2, 1])]))
                    self.rehash('E')
                    row = scale.summarize(self.root)['hundreds']
                    with self.subTest(gate=name), self.assertRaises((ValueError, OSError)):
                        scale.require_stage(self.case, 'E')
                    path.write_bytes(original)
                    self.rehash('E')
                    self.assertEqual(row['T2']['status'], 'PASS')
                    self.assertNotEqual(row['E']['status'], 'PASS')
