"""Offline regression for the scale campaign's evidence gates."""
import subprocess
import sys
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest import mock

import run_local_reset_scale as scale
from local_reset_scale import case_spec
from test_local_reset_scale_inputs import Construction
from test_local_reset_scale_check import Schedule
from test_local_reset_scale_resume import Resume
from test_local_reset_scale_wide_check import WideSchedule
from test_local_reset_scale_wide_inputs import Examples, WideInputs


class Gates(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.case = self.root / 'test_hundreds'
        self.case.mkdir()
        self.gen = self.root / 'generator'
        self.gen.write_text(f'#!/bin/sh\ntouch {self.root}/started\nexit 1\n')
        self.gen.chmod(0o700)
        shutil.copy(self.gen, self.root / 'pdl_pattern_trace')

    def blocked(self, stage):
        with self.assertRaises((ValueError, OSError)):
            scale.run_native(self.case, stage, self.gen)
        self.assertFalse((self.root / 'started').exists())

    def test_vendor_first(self):
        self.blocked('N1')
        self.blocked('N2')
        with self.assertRaises((ValueError, OSError)):
            scale.prepare_vendor(self.case, 'T2')
        with scale.lock(self.case), self.assertRaises(BlockingIOError):
            with scale.lock(self.case):
                self.fail('second owner')

    def test_examples_require_all_four_receipt_chains(self):
        result = subprocess.run([sys.executable, '-B', scale.__file__, 'summarize',
                                 '--run', self.root, '--examples'], capture_output=True)
        self.assertEqual(result.returncode, 1, result.stderr)
        rows = scale.load(self.root / 'summary.json')
        self.assertEqual({name: row['design']['total'] for name, row in rows.items()},
                         {'wide': 8, 'd05': 12725, 'd20': 50900, 'd39': 99255})
        self.assertEqual(rows['wide']['expected'], dict(domains=1, targets=3, writes=4,
                         reads=6, releases=4, compared_bits=6000, reassertions=0))
        for row in rows.values():
            self.assertEqual(row['T1']['status'], 'UNRUN')
            self.assertEqual(row['E']['status'], 'BLOCKED')

    def test_all_cases_summary_includes_hour_and_excludes_retired_sizes(self):
        command = [sys.executable, '-B', scale.__file__, 'summarize', '--run', self.root,
                   '--all-cases']
        conflict = subprocess.run([*command, '--examples'], capture_output=True)
        self.assertEqual(conflict.returncode, 2)
        self.assertFalse((self.root / 'summary.json').exists())
        result = subprocess.run(command, capture_output=True)
        self.assertEqual(result.returncode, 1, result.stderr)
        rows = scale.load(self.root / 'summary.json')
        self.assertCountEqual(rows, ('hundreds', 'thousands', 'ten_thousands',
                                     'd05', 'd20', 'd39', 'wide', 'hour'))
        hour = rows['hour']
        self.assertEqual(hour['design'], dict(domains=345, banks_per_domain=2, total=89355,
                                              sibs=44505, payloads=43470, resets=1380))
        self.assertEqual(hour['expected'], dict(domains=345, targets=690, writes=1035,
                                                reads=1381, releases=1380, compared_bits=11048,
                                                reassertions=0))
        self.assertEqual(sum(hour['expected'][key] for key in ('writes', 'reads', 'releases')),
                         3796)
        self.assertEqual(hour['T1']['status'], 'UNRUN')
        self.assertEqual(hour['E']['status'], 'BLOCKED')
        spec = case_spec('hour')
        self.assertEqual((spec.domains, spec.banks), (345, 2))

    def test_hour_requires_explicit_opt_in_before_any_stage(self):
        case = self.root / 'test_hour'
        case.mkdir()  # Even a broken gate cannot generate the large inputs here.
        for command in (
            ['generate', '--run', self.root, '--case', 'hour'],
            ['generate', '--run', self.root, '--case', 'hour', '--all'],
            ['prepare-vendor', '--case-dir', case, '--stage', 'T1'],
            ['accept-vendor', '--case-dir', case, '--stage', 'T2', '--returned', self.root],
            ['native', '--case-dir', case, '--stage', 'N1', '--generator', self.gen],
            ['compare', '--case-dir', '.', '--generator', self.gen, '--trace', self.gen],
        ):
            with self.subTest(command=command):
                result = subprocess.run([sys.executable, '-B', scale.__file__, *command],
                                        cwd=case, capture_output=True)
                self.assertEqual(result.returncode, 2, result.stderr)
                if '--all' not in command:
                    self.assertIn(b'--all-cases', result.stderr)
        self.assertEqual(list(case.iterdir()), [])

    def test_hour_vendor_budget(self):
        hour = self.root / 'test_hour'
        for case, options, seconds in ((hour, ['--all-cases'], 4500),
                                       (hour, ['--all-cases', '--seconds', '60'], 60),
                                       (self.case, [], 120)):
            args = [scale.__file__, 'prepare-vendor', '--case-dir', str(case), '--stage', 'T1',
                    *options]
            with self.subTest(args=args), mock.patch.object(sys, 'argv', args), \
                    mock.patch.object(scale, 'prepare_vendor', side_effect=FileNotFoundError) as prepare:
                with self.assertRaises(FileNotFoundError):
                    scale.main()
                prepare.assert_called_once_with(case, 'T1', seconds, 16384)

    def prepared(self):
        scale.generate(self.root, 'hundreds')
        bundle = scale.prepare_vendor(self.case, 'T1')
        self.assertEqual((bundle / self.case.name / 'source_0.pdl').read_bytes(),
                         (self.case / 'inputs/explicit.pdl').read_bytes())
        self.assertFalse(any(bundle.rglob('implicit.pdl')))
        return bundle

    def test_stale_receipt(self):
        self.case.rmdir()
        bundle = self.prepared()
        returned = shutil.copytree(bundle, self.root / 'returned')
        (returned / 'launch.json').write_text('{"stage":"T2"}')
        with self.assertRaises((ValueError, KeyError, OSError)):
            scale.accept_vendor(self.case, 'T1', returned)
        self.blocked('N1')
        self.assertEqual(scale.summarize(self.root)['hundreds']['T1']['status'], 'INCONCLUSIVE')

    def test_wrong_artifact(self):
        self.case.rmdir()
        self.prepared()
        for name in ('explicit.pdl', 'implicit.pdl', 'network.icl', 'model.bsdl'):
            file = self.case / 'inputs' / name
            original = file.read_bytes()
            file.write_bytes(original + b' ')
            self.blocked('N1')
            file.write_bytes(original)
        with self.assertRaises((ValueError, OSError)):
            scale.prepare_vendor(self.case, 'T2')

    def test_resume(self):
        self.case.rmdir()
        self.prepared()
        with self.assertRaises((ValueError, FileExistsError)):
            scale.prepare_vendor(self.case, 'T1')
        self.blocked('N2')
        summary = scale.summarize(self.root)
        self.assertEqual(len(summary), 5)
        self.assertEqual(summary['hundreds']['T1']['status'], 'INCONCLUSIVE')
        self.assertEqual(summary['millions']['T1']['status'], 'UNRUN')

    def vendor(self, bundle, name='remote', *, omit_last=False):
        remote = self.root / name
        returned = shutil.copytree(bundle, remote / 'bundle')
        for script in (scale.ORACLE, scale.LAUNCHER):
            shutil.copy(script, remote)
        vendor = self.root / 'vendor'
        vendor_program = """#!/bin/sh
echo 'Tessent Shell 2026.2'
{
echo 'Tessent Shell 2026.2'
echo '//  sub-command: set_context patterns -ijtag'
echo '//  sub-command: read_icl ./design_0.icl -force -bsdl_file ./model.bsdl'
echo '//  sub-command: set_current_design ResetScaleTop'
echo '//  ICL elaboration completed, CPU time=0.1 sec.'
echo '//  sub-command: set_system_mode analysis'
echo '//  sub-command: open_pattern_set oracle -no_initial_ireset'
echo '//  sub-command: dofile ./source_0.pdl'
sed 's@^@//    command: @' source_0.pdl
echo '//  sub-command: close_pattern_set'
echo '//  sub-command: write_patterns ./result.pdl -pdl -pattern_sets oracle'
echo ICL_TOOLSETS_ORACLE_COMPLETE
} | tee tessent.log
printf 'iProcsForModule ResetScaleTop\niProc oracle {} {\n' >result.pdl
tail -n+3 source_0.pdl >>result.pdl
echo '}' >>result.pdl
"""
        if omit_last:
            vendor_program = vendor_program.replace('tail -n+3 source_0.pdl',
                                                    'tail -n+3 source_0.pdl | head -n-2')
        vendor.write_text(vendor_program)
        vendor.chmod(0o700)
        subprocess.run([sys.executable, '-B', remote / scale.LAUNCHER.name, returned, vendor],
                       check=True, cwd=remote)
        return returned, vendor

    def test_short_wide_export_blocks_native(self):
        self.case = scale.generate(self.root, 'wide')
        bundle = scale.prepare_vendor(self.case, 'T1')
        returned, vendor = self.vendor(bundle, omit_last=True)
        with mock.patch.object(scale, 'TESSENT', str(vendor)):
            with self.assertRaisesRegex(ValueError, 'incomplete oracle'):
                scale.accept_vendor(self.case, 'T1', returned)
        self.blocked('N1')

    def test_wrong_executable(self):
        self.case.rmdir()
        returned, _ = self.vendor(self.prepared())
        with self.assertRaisesRegex(ValueError, 'executable'):
            scale.accept_vendor(self.case, 'T1', returned)
        self.blocked('N1')

    def test_returned_bundle(self):
        self.case.rmdir()
        returned, vendor = self.vendor(self.prepared())
        patch = mock.patch.object(scale, 'TESSENT', str(vendor))
        patch.start()
        self.addCleanup(patch.stop)
        scale.accept_vendor(self.case, 'T1', returned)
        self.assertEqual(scale.require_stage(self.case, 'T1')['status'], 'PASS')
        self.blocked('N2')
        evidence = self.case / 'T1/returned'
        for name in ('launch.json', 'results.json', 'test_hundreds/result.pdl',
                     'test_hundreds/console.log', 'test_hundreds/design_0.icl'):
            path = evidence / name
            original = path.read_bytes()
            path.write_bytes(original + b' ')
            self.blocked('N1')
            path.write_bytes(original)
        for name in ('network.icl', 'model.bsdl'):
            path = self.case / 'inputs' / name
            original = path.read_bytes()
            path.write_bytes(b'changed')
            self.blocked('N1')
            path.write_bytes(original)

    def test_echo_is_not_execution(self):
        self.case.rmdir()
        bundle = self.prepared()
        directory = bundle / self.case.name
        for name in ('console.log', 'tessent.log'):
            (directory / name).write_text('Tessent Shell 2026.2\n' +
                (directory / 'run.tcl').read_text() + 'ICL_TOOLSETS_ORACLE_COMPLETE\n')
        with self.assertRaises(ValueError):
            scale.check_logs(directory, 'Tessent Shell 2026.2')

    def test_diagnostics(self):
        for error in ('//  Error: hidden', 'Warning: ignored target', 'ICL_TOOLSETS_ORACLE_ERROR: bad',
                      'segmentation fault', 'auto-flushed pending actions'):
            (self.root / 'console.log').write_text(error + '\nICL_TOOLSETS_ORACLE_COMPLETE\n')
            with self.assertRaisesRegex(ValueError, 'console.log'):
                scale.check_logs(self.root, '2026.2')

    def test_roundtrip_boundaries(self):
        first, second = self.root / 'first', self.root / 'second'
        first.write_text('{"binding":"ResetScaleTop","operations":[{"writes":[1,2]}]}')
        second.write_text('{"binding":"ResetScaleTop","operations":[{"writes":[1]},{"writes":[2]}]}')
        with self.assertRaises(ValueError):
            scale.check_roundtrip(first, second)

    def test_rewrite(self):
        self.case.rmdir()
        self.prepared()
        explicit = (self.case / 'inputs/explicit.pdl').read_bytes()
        published = self.root / 'released.pdl'
        published.write_bytes(explicit)
        scale.check_rewrite(self.case, published)
        for data in ((self.case / 'inputs/implicit.pdl').read_bytes(),
                     explicit.replace(b'.r1.', b'.r2.'), explicit + b'iApply\n',
                     explicit.replace(b'.value', b'.other')):
            published.write_bytes(data)
            with self.assertRaises(ValueError):
                scale.check_rewrite(self.case, published)

    def test_failed_stage_is_retained(self):
        self.case.rmdir()
        self.prepared()
        with self.assertRaisesRegex(ValueError, 'ordered apply'):
            with scale.record_failure(self.case / 'T1'):
                raise ValueError('ordered apply mismatch')
        failure = scale.load(self.case / 'T1/failure.json')
        self.assertEqual(failure['status'], 'FAIL')
        self.assertIn('ordered apply', failure['reason'])

    def test_modified_script(self):
        self.case.rmdir()
        bundle = self.prepared()
        script = bundle / self.case.name / 'run.tcl'
        script.write_text('puts "ICL_TOOLSETS_ORACLE_COMPLETE"\n')
        report = scale.load(bundle / 'bundle.json')
        report['cases'][0]['inputs']['run.tcl'] = scale.digest(script)
        scale.save(bundle / 'bundle.json', report)
        with self.assertRaises(ValueError):
            scale.verify_bundle(self.case, 'T1')

    def test_summary_failures(self):
        self.case.rmdir()
        self.prepared()
        returned = self.case / 'T1/returned'
        returned.mkdir()
        scale.save(returned / 'results.json', {'cases': [{'outcome': 'timeout', 'exit_code': 124,
                                                          'seconds': 120}]})
        report = scale.summarize(self.root)
        self.assertEqual(report['hundreds']['T1']['reason'], 'timeout')
        self.assertEqual(report['hundreds']['N1']['status'], 'BLOCKED')
        self.assertIn('millions', (self.root / 'summary.md').read_text())
        self.assertEqual(report['hundreds']['network']['total'], 513)
        self.assertEqual(report['hundreds']['payload_reset_depth'], [4, 4])
        self.assertAlmostEqual(report['hundreds']['reset_fraction'], 4/513)
        self.assertIn('40 known bits', (self.root / 'summary.md').read_text())
        self.assertEqual(report['millions']['design']['total'], 2545000)
        self.assertEqual(report['millions']['expected']['compared_bits'], 32008)
        scale.save(self.case / 'T1/returned/results.json', {'cases': [
            {'outcome': 'tool_error', 'exit_code': 1, 'seconds': 2}]})
        self.assertEqual(scale.summarize(self.root)['hundreds']['T1']['status'], 'FAIL')

    def test_process_failure(self):
        with self.assertRaisesRegex(ValueError, 'exit 1'):
            scale.execute([self.gen], self.root, 'generate', 5, 1024)
        self.assertTrue((self.root / 'started').exists())
        self.assertEqual(scale.load(self.root / 'generate.json')['exit_code'], 1)

    def test_bad_export_operands(self):
        file = self.root / 'result.pdl'
        for body in ('iReset\niWrite\niRead\niApply', 'iReset\niWrite x 0b0\niApply\niRead x 0b0',
                     'iWrite x 0b0\niReset\niRead x 0b0\niApply'):
            file.write_text('iProcsForModule ResetScaleTop\niProc oracle {} {\n' + body + '\n}\n')
            with self.assertRaises(ValueError):
                scale.check_export(file, 1)

    def test_bad_exports(self):
        file = self.root / 'result.pdl'
        for body in ('', 'iReset', '# iWrite x 1\n# iApply', 'iWrite x 1\niApply'):
            file.write_text('iProcsForModule ResetScaleTop\niProc oracle {} {\n' + body + '\n}\n')
            with self.assertRaises(ValueError):
                scale.check_export(file, 12)


if __name__ == '__main__':
    unittest.main()
