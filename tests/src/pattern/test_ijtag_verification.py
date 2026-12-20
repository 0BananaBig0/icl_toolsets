#!/usr/bin/env python3
"""Independent access verification, including deliberate device defects."""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DEVICE = HERE / 'device'
CASES = ROOT / 'tests/cases/ours/pattern_generation'
MODEL = ROOT / 'build/ijtag_model'
LOADS = {'outer': ['0', '1'], 'child.inner': ['0', '1'], 'child.leaf.payload': ['000', '101', '010']}


def request(top='Chain', path=DEVICE / 'chain.icl', loads=LOADS):
    return dict(top=top, icl=[str(path)], strict=True, budget=32, bsdl=[],
                loads=[dict(name=k, bits=b) for k, values in loads.items() for b in values])


class Model(unittest.TestCase):
    def model(self, **options):
        result = subprocess.run([MODEL], input=json.dumps({**request(), **options}),
                                capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    def test_nested(self):
        model = self.model()
        self.assertEqual(model['muxes'], {'a': 2, 'child.b': 2})
        self.assertEqual(model['registers'], {'child.inner': '0', 'outer': '0', 'child.leaf.payload': ''})
        self.assertEqual(len(model['probes']), 7)
        for probe in model['probes']:
            self.assertNotIn('reason', probe)
        probe = model['probes'][-2]
        self.assertEqual([s['route'] for s in probe['steps'][:3]],
                         [{'a': 0}, {'a': 1, 'child.b': 0}, {'a': 1, 'child.b': 1}])
        self.assertEqual(probe['steps'][-1]['so'], 'xx101')
        self.assertIn('iRead child.leaf.payload', probe['pdl'])

    def test_direct_and_flat(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for probe in self.model()['probes']:
                (d / 'input.pdl').write_text(probe['pdl'])
                for icl, pdl, out in [(DEVICE / 'chain.icl', 'input.pdl', 'direct.pdl'),
                                      ('debug/Chain.icl', 'direct.pdl', 'flat.pdl')]:
                    result = subprocess.run([ROOT / 'build/icl-pattern-generation',
                                             '--strict-ieee', '--icl', icl, '--pdl', pdl,
                                             '--output', out] + (['--debug'] if out == 'direct.pdl' else []),
                                            cwd=d, capture_output=True, text=True, timeout=15)
                    self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual((d / 'direct.pdl').read_text(), (d / 'flat.pdl').read_text())

    def test_limits(self):
        self.assertIn('budget', self.model(budget=1)['probes'][1]['reason'])
        denied = self.model(**request(loads={'child.leaf.payload': ['010']}))
        self.assertIn('blocked', denied['probes'][0]['reason'])
        self.assertNotIn('steps', denied['probes'][0])

    def test_tap_and_opaque(self):
        base = CASES / 'access_link/simple'
        data = request('AccessTop', base.with_suffix('.icl'), {})
        data['bsdl'] = [dict(entity='AccessProbe', path=str(base.with_suffix('.bsdl')))]
        tap = self.model(**data)['links']['tap']
        self.assertIn('TMS', tap.values())
        data = request('Opaque', CASES / 'opaque_root_scan/model.icl', {})
        self.assertEqual(self.model(**data)['opaque'], {'client': 8})


if __name__ == '__main__':
    unittest.main()
