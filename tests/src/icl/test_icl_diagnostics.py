#!/usr/bin/env python3
"""Live syntax diagnostics against maintained expectations and editor lifecycle."""
import argparse
import json
from pathlib import Path
import sys
import unittest

TESTS = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(TESTS))
from lsp_test import Client

BINARY = 'build/icl-lsp'
FIXTURES = TESTS / 'cases/ours/diagnostics'


def fixture(name):
    return (FIXTURES / (name + '.icl')).read_bytes().decode()


def position(text, offset):
    prefix = text[:offset]
    return {'line': prefix.count('\n'),
            'character': len(prefix.rsplit('\n', 1)[-1].encode('utf-16-le')) // 2}


class Diagnostics(unittest.TestCase):
    def setUp(self):
        self.client = Client(BINARY)
        self.uri = 'file:///nonexistent/icl-diagnostics.icl'
        self.client.request('initialize', {'capabilities': {}})
        self.client.notify('initialized')

    def tearDown(self):
        self.client.stop()

    def receive(self):
        result = self.client.wait(lambda m: m.get('method') ==
                                  'textDocument/publishDiagnostics' and
                                  m['params']['uri'] == self.uri,
                                  'syntax diagnostics', timeout=2)
        self.assertIsNotNone(result)
        return result['params']

    def open(self, text, version=1):
        self.client.notify('textDocument/didOpen', {'textDocument': {
            'uri': self.uri, 'languageId': 'icl', 'version': version, 'text': text}})
        return self.receive()

    def change(self, text, version):
        self.client.notify('textDocument/didChange', {
            'textDocument': {'uri': self.uri, 'version': version},
            'contentChanges': [{'text': text}]})
        return self.receive()

    def test_precise_parser_lexer_unicode_and_nul_ranges(self):
        for name, token in [('parser', 'unexpected'), ('lexer', '@'),
                            ('unicode', '@'), ('nul', '\0')]:
            with self.subTest(name=name):
                self.uri = f'file:///nonexistent/diagnostic-{name}.icl'
                text = fixture(name)
                result = self.open(text)
                diagnostic, = result['diagnostics']
                offset = text.index(token)
                self.assertEqual(diagnostic['range'], {
                    'start': position(text, offset),
                    'end': position(text, offset + len(token))})
                self.assertEqual(diagnostic['severity'], 1)
                self.assertEqual(diagnostic['source'], 'icl-lsp')
                self.client.notify('textDocument/didClose', {'textDocument': {'uri': self.uri}})
                self.receive()

    def test_eof_range_is_at_document_end(self):
        for name in ['eof', 'generic_eof', 'generic_eof_newline']:
            with self.subTest(name=name):
                self.uri = f'file:///nonexistent/diagnostic-{name}.icl'
                text = fixture(name)
                diagnostic, = self.open(text)['diagnostics']
                end = position(text, len(text))
                self.assertEqual(diagnostic['range'], {'start': end, 'end': end})

    def test_semantic_range_excludes_crlf(self):
        text = fixture('semantic_crlf')
        diagnostic, = self.open(text)['diagnostics']
        line = diagnostic['range']['start']['line']
        self.assertEqual(diagnostic['range'], {
            'start': {'line': line, 'character': 0},
            'end': {'line': line, 'character': len(text.splitlines()[line])}})

    def test_versions_correction_close_and_reopen(self):
        self.assertEqual(self.open(fixture('lexer'), 4)['version'], 4)
        corrected = self.change(fixture('valid'), 5)
        self.assertEqual(corrected['version'], 5)
        self.assertEqual(corrected['diagnostics'], [])
        # A stale edit must neither replace the valid document nor publish errors.
        self.client.notify('textDocument/didChange', {
            'textDocument': {'uri': self.uri, 'version': 3},
            'contentChanges': [{'text': fixture('lexer')}]})
        reply = self.client.request('textDocument/formatting', {
            'textDocument': {'uri': self.uri}, 'options': {'tabSize': 2}})
        self.assertNotIn('error', reply)
        self.assertFalse(self.client.drain(timeout=0.01))
        self.client.notify('textDocument/didClose', {'textDocument': {'uri': self.uri}})
        closed = self.receive()
        self.assertEqual(closed['diagnostics'], [])
        self.assertNotIn('version', closed)
        reopened = self.open(fixture('parser'), 1)
        self.assertEqual(reopened['version'], 1)
        self.assertTrue(reopened['diagnostics'])

    def test_repeated_properties_share_one_warning(self):
        text = ("Module M { TMSPort a; ToTMSPort b { Source a;\n /* 😀 */ Source a; Source a; } "
                "ScanInterface s { DefaultLoadValue 0; DefaultLoadValue 1; } }")
        offset = text.index("Source", text.index("😀"))
        warning, = self.open(text)['diagnostics']
        self.assertEqual(warning['severity'], 2)
        self.assertEqual(warning['range'], dict(start=position(text, offset),
                                                end=position(text, offset + len("Source"))))
        self.assertEqual(warning['message'].count("Tessent 2026.2"), 1)
        both = text + "\nModule N { LogicSignal x { a ? b : c; } }"
        warning, = self.change(both, 2)['diagnostics']
        self.assertEqual(warning['range']['start'], position(both, both.index('?')))
        self.assertIn("6.4.10", warning['message'])
        self.assertIn("Tessent 2026.2", warning['message'])
        self.assertIn("first repeat on line 2", warning['message'])
        self.assertEqual(self.change(fixture("valid"), 3)['diagnostics'], [])

    def test_all_conformance_expectations_through_live_edits(self):
        self.open(fixture('valid'), 0)
        cases = json.loads((TESTS / 'cases/conformance.json').read_text())
        for version, case in enumerate(cases, 1):
            with self.subTest(path=case['path']):
                text = (TESTS / case['path']).read_text()
                result = self.change(text, version)
                if case.get('warning'):
                    warning, = result['diagnostics']
                    self.assertTrue(case['accept'])
                    self.assertEqual(warning['severity'], 2)
                    self.assertIn(case['warning'], warning['message'])
                else:
                    self.assertEqual(not result['diagnostics'], case['accept'])
                self.assertEqual(result.get('version'), version)

    def test_parameter_width_overflow_diagnostic_response(self):
        # Publication/version checks remain independent of numeric validation.
        result = self.open(fixture('parameter_width_overflow'))
        self.assertEqual(result['version'], 1)
        self.assertIsInstance(result['diagnostics'], list)

    def test_parameter_width_overflow_is_diagnosed(self):
        # IEEE 6.3.8(j): resolving WIDTH=8 must reject the ninth set bit.
        result = self.open(fixture('parameter_width_overflow'))
        diagnostic, = result['diagnostics']
        self.assertEqual(diagnostic['severity'], 1)
        self.assertEqual(diagnostic['range']['start']['line'], 1)
        self.assertIn('truncat', diagnostic['message'])
        corrected = self.change(fixture('parameter_width_corrected'), 2)
        self.assertEqual(corrected['version'], 2)
        self.assertEqual(corrected['diagnostics'], [])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--binary', default=BINARY)
    args, remaining = parser.parse_known_args()
    BINARY = str(Path(args.binary).resolve())
    unittest.main(argv=[sys.argv[0], *remaining])
