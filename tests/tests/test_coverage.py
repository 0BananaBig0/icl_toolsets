#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('coverage_reader', ROOT / 'tests/coverage.py')
coverage = importlib.util.module_from_spec(spec)
spec.loader.exec_module(coverage)

class CoverageReader(unittest.TestCase):
    def test_all_authored_implementation_files_are_measured(self):
        authored = {path.name for path in (ROOT / 'src').glob('*/*.cc')}
        self.assertEqual(authored - set(coverage.SOURCES), set())

    def test_generator_misses_fail_the_coverage_gate(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name in coverage.SOURCES:
                Path(tmp, name + '.gcov').write_text('1:1:covered;\n')
            Path(tmp, 'pattern_flatten.cc.gcov').write_text('#####:1:uncovered;\n')
            run = subprocess.run(
                [sys.executable, str(ROOT / 'tests/coverage.py'),
                 '--strict', '--min-line', '100'],
                cwd=tmp, capture_output=True, text=True)
        self.assertEqual(run.returncode, 1, run.stdout + run.stderr)
        self.assertIn('pattern_flatten.cc', run.stdout)

    def test_emitted_authored_header_counts_toward_strict_gate(self):
        header = 'pattern_access_queue.h'
        relative = Path('src/pattern', header)
        with tempfile.TemporaryDirectory() as tmp:
            for name in coverage.SOURCES:
                Path(tmp, name + '.gcov').write_text('1:1:covered;\n')
            Path(tmp, 'icl_driver.cc.gcov').write_text(
                '1:1:covered;\nbranch 0 taken 1\n')
            for source, authored in ((relative, True),
                                     (ROOT / relative, True),
                                     (Path('/usr/include', header), False)):
                with self.subTest(source=source):
                    Path(tmp, header + '.gcov').write_text(
                        f'-:0:Source:{source}\n'
                        '#####:22:bool Empty() const { return operations_.empty(); }\n'
                        'branch 0 never executed\n')
                    run = subprocess.run(
                        [sys.executable, str(ROOT / 'tests/coverage.py'),
                         '--strict', '--min-line', '100', '--min-branch', '90'],
                        cwd=tmp, capture_output=True, text=True)
                    self.assertEqual(run.returncode, 1 if authored else 0,
                                     run.stdout + run.stderr)
                    self.assertEqual(header in run.stdout, authored)
                    if authored:
                        self.assertIn('uncovered lines [22]', run.stdout)
                        self.assertIn('line coverage', run.stderr)
                        self.assertIn('branch coverage 50.0% < 90.0%', run.stderr)

    def test_counts_and_duplicate_source_lines(self):
        self.assertEqual(coverage.line_coverage(ROOT/'tests/cases/ours/coverage/counts.txt'), (2, 5, [2, 4, 5]))

    def test_never_executed_and_exception_edges_are_counted(self):
        self.assertEqual(coverage.branch_coverage(ROOT/'tests/cases/ours/coverage/counts.txt'), (1, 3, [6]))

    def test_missing_source_report_is_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            Path(tmp, 'icl_driver.cc.gcov').write_text('1:1:x;\n')
            p = subprocess.run([sys.executable, str(ROOT/'tests/coverage.py'), '--strict'], cwd=tmp, capture_output=True, text=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn('missing', p.stderr.lower())

    def test_empty_report_is_not_full_coverage(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name in coverage.SOURCES: Path(tmp, name+'.gcov').write_text('-:0:Source:'+name+'\n')
            p = subprocess.run([sys.executable, str(ROOT/'tests/coverage.py'), '--strict'], cwd=tmp, capture_output=True, text=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn('executable', p.stderr.lower())

    def test_source_lines_resolve_from_report_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            for name in coverage.SOURCES:
                Path(tmp, name + '.gcov').write_text('#####:1:placeholder\nbranch 0 never executed\n')
            run = subprocess.run([sys.executable, str(ROOT / 'tests/coverage.py')],
                                 cwd=tmp, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertNotIn('<source not found>', run.stdout)
        self.assertIn((ROOT / 'src/icl/icl_driver.cc').read_text().splitlines()[0], run.stdout)

if __name__ == '__main__': unittest.main()
