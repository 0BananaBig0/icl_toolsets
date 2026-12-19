#!/usr/bin/env python3
"""Rebuild each current Tessent module sequence and check canonical flat ICL."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests'))
from import_eda_corpus import module_id


class TessentSources(unittest.TestCase):
    def test_ordered_modules(self):
        cases = ROOT / 'tests/cases'
        manifest = json.loads((cases / 'eda_sources.json').read_text())
        sources = {Path(s['path']): s['modules'] for s in manifest['sources']
                   if s['category'] == 'tessent'}
        self.assertTrue(sources)
        needed = {key for sequence in sources.values() for key in sequence}
        paths = sorted({cases / m['path'] for m in manifest['modules'] if m['id'] in needed})
        records = json.loads(subprocess.check_output([ROOT / 'build/icl_corpus_inventory', *paths]))
        self.assertEqual(len(paths), len(records))
        modules = {}
        for path, record in zip(paths, records):
            data = path.read_bytes()
            for item in record['modules']:
                # These snapshots use the root namespace. Never silently drop a binding.
                self.assertEqual((item['namespace'], item['use_namespace']), ('', ''), path)
                modules[module_id(item)] = (item['name'], data[item['begin']:item['end']])

        with tempfile.TemporaryDirectory() as tmp:
            files, expected = [], []
            for path, sequence in sources.items():
                # The two reset examples supply the child in a sibling file.
                if path.name == 'RESET_TDR.icl':
                    sequence = sources[path.with_name('TDR_FOR_RESET.icl')] + sequence
                names, bodies = zip(*(modules[key] for key in sequence))
                model = Path(tmp) / f'{len(files)}.icl'
                model.write_bytes(b'\n'.join(bodies) + b'\n')
                files.append(model)
                expected.append((path, names))
            output = subprocess.check_output([ROOT / 'build/pattern_netlist_inventory', *files])
            rows = output.splitlines()
            self.assertEqual(len(expected), len(rows))
            for (path, names), row in zip(expected, rows):
                with self.subTest(source=path):
                    result = json.loads(row)
                    self.assertNotIn('load_error', result)
                    self.assertCountEqual(names, [m['name'] for m in result['modules']])
                    for module in result['modules']:
                        self.assertTrue(module['ok'], module)
                        self.assertEqual(module['stage'], 'canonical')


if __name__ == '__main__':
    unittest.main()
