#!/usr/bin/env python3
"""Build graph, distribution and installed-header integration checks."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]

class BuildGraph(unittest.TestCase):
    def test_generator_suites_match_for_dynamic_static_and_coverage(self):
        suites = []
        for target, binary in (
                ('pattern-generation-check', 'build/icl-pattern-generation'),
                ('pattern-generation-static-check', 'build/icl-pattern-generation-static'),
                ('coverage', 'build/cov/icl-pattern-generation')):
            run = subprocess.run(['make', '-n', target, 'BISON=/usr/bin/bison'],
                                 cwd=ROOT, capture_output=True, text=True, check=True)
            commands = [shlex.split(line) for line in run.stdout.splitlines()
                        if line.startswith('python3 ') and line.endswith(' ' + binary)]
            scripts = [words[1] for words in commands
                       if len(words) == 3 and words[2] == binary]
            self.assertIn('tests/src/pattern/test_hidden_client_events.py', scripts)
            self.assertIn('tests/src/pattern/test_compound_reset_sources.py', scripts)
            self.assertIn('tests/src/pattern/test_merge_primary_inputs.py', scripts)
            self.assertIn('tests/src/pattern/test_merge_computed_ports.py', scripts)
            self.assertIn('tests/src/pattern/test_argument_reset_sources.py', scripts)
            self.assertIn('tests/src/pattern/test_multiple_client_interfaces.py', scripts)
            self.assertIn('tests/src/pattern/test_multiple_client_chain_groups.py', scripts)
            self.assertIn('tests/src/pattern/test_shift_enable_clients.py', scripts)
            self.assertIn('tests/src/pattern/test_source_literals.py', scripts)
            self.assertIn('tests/src/pattern/test_port_reservations.py', scripts)
            self.assertIn('tests/src/pattern/test_data_register_state.py', scripts)
            self.assertIn('tests/src/pattern/test_data_reset_dependencies.py', scripts)
            self.assertIn('tests/src/pattern/test_queued_state.py', scripts)
            self.assertIn('tests/src/pattern/test_observation_state.py', scripts)
            self.assertIn('tests/src/pattern/test_data_reset_releases.py', scripts)
            self.assertIn('tests/src/pattern/test_feedback_resets.py', scripts)
            self.assertEqual(len(scripts), len(set(scripts)))
            suites.append(scripts)
        self.assertEqual(suites[0], suites[1])
        self.assertEqual(suites[0], suites[2])

    def test_generator_suite_stops_at_first_failed_script(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            python = root / 'python3'
            python.write_text('#!/bin/sh\nprintf "%s\\n" "$*" >> "$PATTERN_PROBE_LOG"\nexit 23\n')
            python.chmod(0o755)
            log = root / 'calls.log'
            environment = dict(os.environ, PATH=str(root) + os.pathsep + os.environ['PATH'],
                               PATTERN_PROBE_LOG=str(log))
            run = subprocess.run(['make', '--no-print-directory',
                                  '--assume-old=build/icl-pattern-generation',
                                  'pattern-generation-check', 'BISON=/usr/bin/bison'],
                                 cwd=ROOT, env=environment, capture_output=True, text=True,
                                 timeout=30)
            self.assertEqual(run.returncode, 2, run.stdout + run.stderr)
            self.assertEqual(log.read_text().splitlines(),
                             ['tests/src/pattern/test_icl_pattern_generation_main.py build/icl-pattern-generation'])

    def test_coverage_test_links_exclude_header_prerequisites(self):
        header = 'src/utility/text_position.h'
        for name in ('pattern_design_test', 'pattern_runtime_test', 'pattern_scheduler_test'):
            with self.subTest(name=name):
                target = f'build/cov/{name}'
                run = subprocess.run(['make', '-n', '-W', header,
                                      f'--eval={target}: {header}', target,
                                      'BISON=/usr/bin/bison'], cwd=ROOT,
                                     capture_output=True, text=True, check=True)
                link = next(shlex.split(line) for line in run.stdout.splitlines()
                            if f' -o {target}' in line)
                self.assertIn(f'tests/src/pattern/{name}.cc', link)
                self.assertNotIn(header, link)
                self.assertTrue(any(word.endswith('.o') for word in link))

    def test_coverage_includes_inline_code_emitted_by_pattern_tests(self):
        run = subprocess.run(['make', '-n', 'coverage', 'BISON=/usr/bin/bison'],
                             cwd=ROOT, capture_output=True, text=True, check=True)
        commands = set(run.stdout.splitlines())
        gcov = next(shlex.split(line) for line in commands if line.startswith('gcov '))
        for test in ('pattern_tap_test', 'pattern_netlist_test',
                     'pattern_design_test', 'pattern_expression_test',
                     'pattern_bsdl_test', 'pattern_access_link_test',
                     'pattern_address_test', 'pattern_logic_test',
                     'pattern_runtime_test', 'pattern_flatten_test', 'pattern_state_test',
                     'pattern_symbolic_test', 'pattern_scheduler_test',
                     'pattern_segment_tree_test', 'pattern_segment_pdl_test',
                     'pattern_segment_schedule_test'):
            with self.subTest(test=test):
                self.assertIn(f'build/cov/{test}-{test}.gcno', gcov)
                if test.startswith('pattern_segment_'):
                    self.assertIn(f'build/cov/{test}', commands)

    def test_regression_entrypoints_share_the_suite(self):
        for target in ('check', 'check-dynamic'):
            with self.subTest(target=target):
                run = subprocess.run(['make', '-n', target, 'BISON=/usr/bin/bison'],
                                     cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stderr)
                for required in ('tests/regression.py', 'tests/lsp_test.py',
                                 'tests/fuzz.py', 'tests/grammar_coverage.py',
                                 'tests/vim-icl-pdl-modern/test_plugin.py',
                                 'build/pattern_flatten_test', 'build/pattern_scheduler_test',
                                 'tests/src/pattern/test_icl_pattern_generation_main.py'):
                    self.assertIn(required, run.stdout)
                if target == 'check-dynamic':
                    self.assertNotIn(' -static ', run.stdout)
                    self.assertNotIn('build/pattern_runtime_test-static', run.stdout)

    def test_coverage_cleanup_preserves_other_worktrees(self):
        run = subprocess.run(['make', '-n', 'clean'], cwd=ROOT,
                             capture_output=True, text=True, check=True)
        removals = [shlex.split(line)[2:] for line in run.stdout.splitlines()
                    if line.startswith('rm -rf ')]
        self.assertEqual(removals, [['build', '.worktrees/coverage']])

    def test_grammar_coverage_header_dependencies(self):
        target = 'build/gramcov/icl/format_job.o'
        subprocess.run(['make', target, 'BISON=/usr/bin/bison'], cwd=ROOT,
                       capture_output=True, text=True, check=True)
        for header in ('src/icl/icl_semantics.h', 'src/utility/text_position.h'):
            with self.subTest(header=header):
                # Hold generated headers fixed: their empty rule can otherwise
                # make a dry run pretend to rebuild unrelated objects.
                run = subprocess.run(['make', '-n', '-o', 'build/gramcov/icl_parser.hh',
                                      '-W', header, target,
                                      'BISON=/usr/bin/bison'], cwd=ROOT,
                                     capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stderr)
                self.assertIn('-c src/icl/format_job.cc', run.stdout)

    def test_unit_header_dependencies(self):
        subprocess.run(['make', 'build/unit_tests', 'BISON=/usr/bin/bison'],
                       cwd=ROOT, capture_output=True, text=True, check=True)
        for header in ('src/utility/text_position.h', 'src/utility/utf8.h'):
            with self.subTest(header=header):
                run = subprocess.run(['make', '-n', '-W', header, 'build/unit_tests',
                                      'BISON=/usr/bin/bison'],
                                     cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stderr)
                self.assertIn('tests/unit_tests.cc', run.stdout)

    def test_installed_headers_resolve_without_checkout(self):
        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory)
            run = subprocess.run(
                ['make', 'install-dynamic', 'BISON=/usr/bin/bison',
                 f'prefix={prefix}', f'MANIFEST={prefix}/manifest'],
                cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual({p.name for p in (prefix / 'bin').iterdir()},
                             {'icl-format', 'icl-lsp', 'pdl-format', 'pdl-lsp', 'icl-pattern-generation'})
            for name in ('icl-format', 'icl-lsp', 'pdl-format', 'pdl-lsp', 'icl-pattern-generation'):
                installed = subprocess.run([str(prefix / 'bin' / name), '--version'],
                                           capture_output=True, text=True, timeout=5)
                self.assertEqual(installed.returncode, 0, installed.stderr)
                self.assertTrue(installed.stdout.startswith(name + ' '))
            notices = prefix / 'share/doc/icl-format/third-party-notices.md'
            self.assertTrue(notices.is_file())
            self.assertIn('Regents of the University of', notices.read_text())
            self.assertIn(str(notices), (prefix / 'manifest').read_text())
            include = prefix / 'include/icl-format'
            self.assertEqual({p.name for p in include.iterdir()},
                             {'icl', 'pdl', 'pattern', 'utility'})
            headers = sorted(p.relative_to(include) for p in include.rglob('*.h'))
            self.assertEqual(set(headers),
                             {p.relative_to(ROOT / 'src') for p in (ROOT / 'src').rglob('*.h')})
            self.assertTrue(headers)
            source = ''.join(f'#include "{header.as_posix()}"\n' for header in headers)
            flags = subprocess.run(
                ['make', '-s', '--no-print-directory',
                 '--eval=print-z3-cflags:;@echo $(Z3_CFLAGS)', 'print-z3-cflags'],
                cwd=ROOT, capture_output=True, text=True, check=True).stdout
            run = subprocess.run(
                shlex.split(os.environ.get('CXX', 'g++')) + shlex.split(flags) +
                ['-std=c++17', '-fsyntax-only', '-x', 'c++',
                 f'-I{prefix}/include/icl-format', '-'],
                cwd=prefix, input=source, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)

    def test_install_migrates_only_owned_flat_headers(self):
        with tempfile.TemporaryDirectory() as directory:
            prefix = Path(directory)
            include = prefix / 'include/icl-format'
            include.mkdir(parents=True)
            old = include / 'json.h'
            old.write_text('previous installed header\n')
            unowned = include / 'text_input.h'
            unowned.write_text('preserve unowned header\n')
            manifest = prefix / 'manifest'
            manifest.write_text(str(old) + '\n')
            options = ['BISON=/usr/bin/bison', f'prefix={prefix}', f'MANIFEST={manifest}']
            run = subprocess.run(['make', 'install-dynamic'] + options,
                                 cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertFalse(old.exists(), 'obsolete owned flat header must be migrated')
            self.assertTrue((include / 'utility/json.h').is_file())
            self.assertEqual(unowned.read_text(), 'preserve unowned header\n')
            run = subprocess.run(['make', 'uninstall'] + options,
                                 cwd=ROOT, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertEqual(list(include.iterdir()), [unowned])
            self.assertEqual(unowned.read_text(), 'preserve unowned header\n')

    def test_source_distribution_needs_no_static_libraries(self):
        run = subprocess.run(['make', '-n', 'dist', 'BISON=/usr/bin/bison'], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        self.assertNotIn(' -static ', run.stdout)
        self.assertIn('--exclude=__pycache__', run.stdout)

    def test_one_generator_invocation(self):
        if (ROOT / '.prebuilt').exists():
            self.skipTest('source archive ships generated parser/scanner')
        run = subprocess.run(['make', '-n', '-B', 'dynamic', 'BISON=/usr/bin/bison'], cwd=ROOT, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stderr)
        bison = [line for line in run.stdout.splitlines() if line.startswith('/usr/bin/bison ') and '--output=' in line]
        flex = [line for line in run.stdout.splitlines() if line.startswith('flex ') and '--outfile=' in line]
        self.assertEqual(len(bison), 1, bison)
        self.assertEqual(len(flex), 1, flex)

if __name__ == '__main__': unittest.main()
