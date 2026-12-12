#!/usr/bin/env python3
"""Exercise the safety targets with small C++ programs and real tools."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Safety(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / 'probe.cc'

    def make(self, *args):
        return subprocess.run(['make', '-s', '--no-print-directory', *args], cwd=ROOT,
                              text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              env=dict(os.environ, LC_ALL='C', MAKEFLAGS='', MFLAGS=''))

    def test_compile_errors(self):
        def compile_probe(source):
            self.source.write_text(source)
            return self.make(f'BUILD_DIR={self.root}/obj', f'SRC_DIR={self.root}',
                             'PREBUILT=1', f'PARSER_HH={self.source}', 'CPPFLAGS=-Isrc',
                             'CXXFLAGS=-O1', f'{self.root}/obj/probe.o')

        valid = compile_probe('int f() { return 1; }')
        self.assertEqual(valid.returncode, 0, valid.stdout)
        for source, diagnostic in (
            ('int f(bool b) { if (b) return 1; }', 'return-type'),
            ('int f() { int n; return n; }', 'uninitialized'),
            ('int* f() { int n; return &n; }', 'return-'),
            ('unsigned f(unsigned n) { return n << 42; }', 'shift-count-overflow'),
            ('#include "utility/file_output.h"\n'
             'void f() { std::string e; toolsets::WriteTextFile("x", "", &e); }',
             'unused-result'),
        ):
            with self.subTest(source=source):
                run = compile_probe(source)
                self.assertNotEqual(run.returncode, 0, run.stdout)
                self.assertIn(diagnostic, run.stdout)

    def test_sanitizers_are_isolated(self):
        dry = self.make('-n', 'sanitizercheck', 'SANITIZER_CXX=probe-compiler')
        self.assertEqual(dry.returncode, 0, dry.stdout)
        commands = [line for line in dry.stdout.splitlines() if ' -fsanitize=' in line
                    and ' -o ' in line]
        self.assertTrue(commands)
        for command in commands:
            self.assertIn(' -o build/sanitize/', command)
            self.assertNotIn(' -static ', command)
        self.assertTrue(any(' -o build/sanitize/icl-pattern-generation' in c for c in commands))

    def test_static_diagnostics(self):
        for source, diagnostic in (
            ('int f() { int *p = new int(1); delete p; return *p; }', 'NewDelete'),
            ('struct Point { int x, y; }; int f(Point p) { auto [x, y] = p; '
             'return [&] { return x + y; }(); }', 'c++20-extensions'),
            ('#include <string>\n#include <utility>\n'
             'int f(std::string s) { auto t = std::move(s); return s.size(); }',
             'use-after-move'),
        ):
            with self.subTest(diagnostic=diagnostic):
                self.source.write_text(source)
                run = self.make('staticcheck', f'SOURCES={self.source}')
                self.assertNotEqual(run.returncode, 0, run.stdout)
                self.assertIn(diagnostic, run.stdout)

    def test_runtime_diagnostics(self):
        # Replace just the unit test entry point in an isolated checkout.
        (self.root / 'Makefile').symlink_to(ROOT / 'Makefile')
        (self.root / 'src').symlink_to(ROOT / 'src')
        (self.root / 'tests').mkdir()
        (self.root / 'tests/unit_tests.cc').symlink_to(self.source)
        for target, body, diagnostic in (
            ('sanitizercheck', 'volatile int n = 2147483647; n += argc; return 0;',
             'signed integer overflow'),
            ('sanitizercheck', 'int *volatile p = new int[1]{}; return p[argc];',
             'AddressSanitizer'),
            ('sanitizercheck', 'int *volatile p = new int[10]; (void)p; return 0;',
             'LeakSanitizer: detected memory leaks'),
            ('memcheck', 'int *volatile p = new int[10]; (void)p; return 0;',
             'definitely lost'),
        ):
            with self.subTest(diagnostic=diagnostic):
                self.source.write_text('int main(int argc, char**) {' + body + '}')
                run = self.make('-C', str(self.root), '-o', 'build/icl-pattern-generation', target)
                self.assertNotEqual(run.returncode, 0, run.stdout)
                self.assertIn(diagnostic, run.stdout)
                failure = 'memcheck] Error 99' if target == 'memcheck' else 'unitcheck] Error'
                self.assertIn(failure, run.stdout)


if __name__ == '__main__':
    unittest.main()
