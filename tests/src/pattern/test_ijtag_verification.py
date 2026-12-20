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
LOADS = {
    'outer': ['0', '1'],
    'child.inner': ['0', '1'],
    'child.leaf.payload': ['000', '101', '010'],
}


def request(top='Chain', path=DEVICE / 'chain.icl', loads=LOADS):
    return dict(
        top=top,
        icl=[str(path)],
        strict=True,
        budget=32,
        bsdl=[],
        loads=[dict(name=k, bits=b) for k, values in loads.items() for b in values],
    )


class Model(unittest.TestCase):
    def model(self, **options):
        result = subprocess.run(
            [MODEL],
            input=json.dumps({**request(), **options}),
            capture_output=True,
            text=True,
            timeout=15,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)

    def test_nested(self):
        model = self.model()
        self.assertEqual(model['muxes'], {'a': 2, 'child.b': 2})
        self.assertEqual(
            model['registers'], {'child.inner': '0', 'outer': '0', 'child.leaf.payload': ''}
        )
        self.assertEqual(len(model['probes']), 7)
        for probe in model['probes']:
            self.assertNotIn('reason', probe)
        probe = model['probes'][-2]
        self.assertEqual(
            [s['route'] for s in probe['steps'][:3]],
            [{'a': 0}, {'a': 1, 'child.b': 0}, {'a': 1, 'child.b': 1}],
        )
        self.assertEqual(probe['steps'][-1]['so'], 'xx101')
        self.assertIn('iRead child.leaf.payload', probe['pdl'])

    def test_direct_and_flat(self):
        with tempfile.TemporaryDirectory() as tmp:
            d = Path(tmp)
            for probe in self.model()['probes']:
                (d / 'input.pdl').write_text(probe['pdl'])
                for icl, pdl, out in [
                    (DEVICE / 'chain.icl', 'input.pdl', 'direct.pdl'),
                    ('debug/Chain.icl', 'direct.pdl', 'flat.pdl'),
                ]:
                    result = subprocess.run(
                        [
                            ROOT / 'build/icl-pattern-generation',
                            '--strict-ieee',
                            '--icl',
                            icl,
                            '--pdl',
                            pdl,
                            '--output',
                            out,
                        ]
                        + (['--debug'] if out == 'direct.pdl' else []),
                        cwd=d,
                        capture_output=True,
                        text=True,
                        timeout=15,
                    )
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
        data['loads'] = request(loads={'core.r': ['10010110'], 'tap.INSTRUCTION': ['0011']})[
            'loads'
        ]
        probe = self.model(**data)['probes'][0]
        self.assertNotIn('reason', probe)
        ir, dr = probe['steps']
        self.assertEqual((ir['phase'], ir['si'], ir['so']), ('ir', '1100', '1000'))
        self.assertEqual((dr['phase'], dr['si'], dr['route']), ('dr', '01101001', {'core.mux': 0}))
        data = request('Opaque', CASES / 'opaque_root_scan/model.icl', {})
        self.assertEqual(self.model(**data)['opaque'], {'client': 8})


HANDOFF, TMS, FORWARD, CLOCK, STARTUP, RESET, OPAQUE, TAP, ALL = (
    '6.4.5(k)',
    '6.4.6.15(b)',
    '6.4.6.16(f)',
    '6.4.6.19(a)',
    '6.4.6.22(a)',
    '6.4.8(h)',
    '6.4.16(c)',
    '6.4.17(c)',
    '6.7(c)',
)


class Verification(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.d = Path(tmp.name)
        self.config = json.loads((DEVICE / 'chain.json').read_text())
        self.config['icl'] = [str(DEVICE / 'chain.icl')]
        self.yosys = self.d / 'ports.json'

    def run_check(self, *args, code=0):
        manifest = self.d / 'config.json'
        manifest.write_text(json.dumps(self.config))
        r = subprocess.run(
            ['python3', HERE / 'verify_ijtag.py', manifest, '--yosys', self.yosys, *args],
            capture_output=True,
            text=True,
            timeout=30,
        )
        self.assertEqual(r.returncode, code, r.stderr + r.stdout[:1200])
        return json.loads(r.stdout)

    def test_hdl_replay_and_mutations(self):
        subprocess.run(
            [
                'yosys',
                '-q',
                '-p',
                'read_verilog chain.v; hierarchy -check -top Chain; proc; check -assert; '
                f'write_json {self.yosys}',
            ],
            cwd=DEVICE,
            check=True,
        )
        out = self.d / 'run'
        args = ['--bench', DEVICE / 'bench.sv', DEVICE / 'chain.v']
        r = self.run_check('--emit', out, *args)
        self.assertEqual(r['request']['top'], 'Chain')
        self.assertTrue(r['request']['strict'])
        self.assertEqual((r['coverage'], r['replay'], r['rules'][RESET]), ('pass',) * 3)
        self.assertEqual(r['observed'], sorted([*LOADS, 'a:0', 'a:1', 'child.b:0', 'child.b:1']))
        altered = self.d / 'fault.v'
        altered.write_text(
            (DEVICE / 'chain.v').read_text().replace('shadow <= payload;', 'shadow <= ~payload;')
        )
        bad_hdl = self.run_check('--bench', DEVICE / 'bench.sv', altered, code=1)
        self.assertEqual(bad_hdl['replay'], 'fail')
        self.assertTrue(
            any(
                row['object'] == 'so' and row['status'] == 'fail' and 'bit' in row
                for row in bad_hdl['evidence']['replay']
            )
        )
        log = out / 'observed'
        samples = log.read_text().splitlines()
        self.run_check('--trace', log)
        self.run_check('--emit', out, code=2)
        self.assertEqual(samples, log.read_text().splitlines())
        bad = self.d / 'bad'
        for change in ['capture', 'route', 'edge', 'missing', 'unknown', 'reset', 'hold']:
            with self.subTest(change=change):
                lines = samples.copy()
                for i in range(1, len(lines)):
                    row = json.loads(lines[i])
                    if change in ('reset', 'hold'):
                        if row['edges'] != 'AR' or 'child.leaf.payload' not in row['state']:
                            continue
                        if change == 'reset':
                            row['asserted']['outer'] = '1'
                        elif row['state']['child.leaf.payload'] == '101':
                            row['state']['child.leaf.payload'] = '000'
                        else:
                            continue
                    elif row['edges'] != 'CSSSSSU':
                        continue
                    elif change == 'route':
                        row['route']['a'] = 0
                    elif change == 'edge':
                        row['edges'] = 'CSSSSUU'
                    elif change == 'missing':
                        del row['route']['a']
                    elif change in ('capture', 'unknown'):
                        if row['so'][-3:] != '101':
                            continue
                        row['so'] = row['so'][:-1] + ('0' if change == 'capture' else 'x')
                    lines[i] = json.dumps(row)
                    break
                self.assertNotEqual(lines, samples)
                bad.write_text('\n'.join(lines) + '\n')
                missing = change in ('unknown', 'missing')
                r = self.run_check('--trace', bad, code=3 if missing else 1)
                self.assertEqual(r['replay'], 'unresolved' if missing else 'fail')
                if change in ('reset', 'hold'):
                    self.assertEqual(r['rules'][RESET], 'fail')
        for broken in (samples[:-1], samples + samples[-1:], ['stale'] + samples[1:]):
            bad.write_text('\n'.join(broken) + '\n')
            self.run_check('--trace', bad, code=2)
        self.config['revision'] = 'changed'
        self.run_check('--trace', log, code=2)
        self.assertEqual(self.run_check(code=3)['rules'][RESET], 'unresolved')
        self.config['budget'] = 1
        self.assertEqual(self.run_check(code=3)['coverage'], 'unresolved')

    def inventory(self, top, path, roles, outputs):
        self.config = dict(
            revision='reference',
            top=top,
            rtl_top=top,
            icl=[str(path)],
            timing='csu-v1',
            strict=True,
            taps=[],
            observe=[],
            loads={},
            scopes={'': dict(path='', complete=True, roles=roles, retarget=[], iclock=[], low=[])},
        )
        self.ports = {
            p: dict(direction='output' if p in outputs else 'input', bits=[i])
            for i, p in enumerate(roles, 2)
        }
        self.write_inventory()
        return self.config['scopes']['']

    def write_inventory(self):
        self.yosys.write_text(
            json.dumps(
                dict(creator='reference', modules={self.config['top']: dict(ports=self.ports)})
            )
        )

    def trace(self, tag, rows):
        trace = self.d / 'samples'
        trace.write_text(
            tag + '\n' + ''.join(json.dumps(dict(id=i, **row)) + '\n' for i, row in enumerate(rows))
        )
        return '--trace', trace

    def test_reset_transition_before_first_load(self):
        import verify_ijtag as v

        events, rows = [], []
        for prior in (None, '00', '11'):
            if prior:
                events.append(
                    dict(
                        kind='scan',
                        id=len(events),
                        target='r',
                        edges='CSSU',
                        so='xx',
                        loads={'r': prior},
                        route={},
                        output='so',
                    )
                )
                rows.append(dict(edges='CSSU', so='xx', state={'r': prior}))
            events.append(
                dict(
                    kind='reset',
                    id=len(events),
                    target='r',
                    edges='AR',
                    **({'prior': prior} if prior else {}),
                )
            )
            rows.append(dict(edges='AR', asserted={'r': prior or 'x1'}, state={'r': prior or 'x0'}))
        model = {'registers': {'r': ''}, 'widths': {'r': 2}}
        out = v.Results()
        v.compare(out, model, events, rows, {'r'})
        self.assertEqual(out.status(RESET), 'fail')
        self.assertEqual(out.status('replay'), 'fail')
        rows[0]['asserted']['r'] = 'xx'
        out = v.Results()
        v.compare(out, model, events, rows, {'r'})
        self.assertEqual(out.status(RESET), 'pass')
        # Even if the first reset established only one bit, the next
        # release cannot change a newly observed bit with TCK stopped.
        events.insert(1, dict(events[0]))
        rows.insert(1, dict(edges='AR', asserted={'r': '00'}, state={'r': '10'}))
        for i, event in enumerate(events):
            event['id'] = i
        out = v.Results()
        v.compare(out, model, events, rows, {'r'})
        self.assertEqual(out.status(RESET), 'fail')

    def test_consistent_inventory(self):
        path = self.d / 'pin.icl'
        path.write_text('Module M { DataInPort mode; }')
        scope = self.inventory('M', path, dict(mode='DataInPort'), [])
        scope['retarget'] = ['mode']
        self.run_check(code=2)
        scope.update(retarget=[], low=['typo'])
        self.run_check(code=3)

    def test_missing_implementation_pin(self):
        path = self.d / 'pin.icl'
        path.write_text('Module M { TMSPort mode; }')
        scope = self.inventory('M', path, {}, [])
        self.assertEqual(self.run_check(code=1)['rules'][HANDOFF], 'fail')
        scope['complete'] = False
        self.assertEqual(self.run_check(code=3)['rules'][HANDOFF], 'unresolved')

    def test_event_schema(self):
        path = self.d / 'power.icl'
        path.write_text('Module M { ToTRSTPort start; }')
        scope = self.inventory('M', path, dict(start='ToTRSTPort'), ['start'])
        scope['low'] = ['start']
        self.config['observe'] = ['start']
        tag = self.run_check(code=3)['id']
        for extra in [
            dict(so='bogus', asserted='bogus'),
            dict(state={'start': '01', 'bad': 'z'}),
            dict(route={'a': False}),
            dict(edges=1),
        ]:
            with self.subTest(extra=extra):
                row = dict(edges='PF', state={'start': '01'})
                row.update(extra)
                self.run_check(*self.trace(tag, [row]), code=2)

    def test_held_evidence_order(self):
        import verify_ijtag as v

        out = v.Results()
        values = {f'pin{i}': '0' for i in range(20)}
        events = [
            dict(kind='reset', id=0, target='pin0', edges='AR'),
            dict(
                kind='scan',
                id=1,
                target='pin0',
                edges='CSU',
                so='0',
                loads={'pin0': '0'},
                route={},
                output='so',
            ),
        ]
        rows = [
            dict(edges='AR', state=values, asserted=values),
            dict(edges='CSU', so='0', state=values),
        ]
        v.compare(out, {'registers': values}, events, rows, set(values))
        held = [e['object'] for e in out.entries['replay'] if e['object'].endswith(' hold')]
        self.assertEqual(held, sorted(held))

    def test_deselected_storage(self):
        import verify_ijtag as v

        out = v.Results()
        model = {'registers': {'top': '0', 'sibling': '0'}}
        events = [
            dict(kind='reset', id=0, target='top', edges='AR'),
            dict(
                kind='scan',
                id=1,
                target='top',
                edges='CSU',
                so='0',
                loads={'top': '1'},
                route={},
                output='so',
            ),
        ]
        rows = [
            dict(edges='AR', state=model['registers'], asserted=model['registers']),
            dict(edges='CSU', so='0', state={'top': '1', 'sibling': '1'}),
        ]
        v.compare(out, model, events, rows, set(model['registers']))
        self.assertEqual(out.status('replay'), 'fail')

    def test_incomplete_inventory_and_ambiguity(self):
        path = self.d / 'clock.icl'
        path.write_text('Module Source { ClockPort clk; }')
        scope = self.inventory('Source', path, {'clk': 'ClockPort'}, [])
        scope['iclock'] = ['clk']
        self.ports['clk']['bits'] = ['0']
        self.write_inventory()
        self.assertEqual(self.run_check(code=3)['rules'][CLOCK], 'unresolved')
        self.ports['clk']['bits'] = [2]
        self.write_inventory()
        self.run_check()
        self.config['parameters'] = {'width': 2}
        self.run_check(code=2)
        del self.config['parameters']
        scope['iclock'] = 'clk'
        self.run_check(code=2)
        scope['iclock'] = []
        scope['retarget'] = ['missing']
        self.run_check(code=3)
        scope['retarget'] = []
        self.yosys.write_text('{"modules":{}, "modules":{}}')
        self.run_check(code=2)

    def test_child_clock_binding(self):
        path = self.d / 'clock.icl'
        path.write_text(
            'Module Child { ClockPort ck; } Module Host { ClockPort source; '
            'Instance u Of Child { InputPort ck = source; } }'
        )
        scope = self.inventory('Host', path, {'source': 'ClockPort'}, [])
        self.config['scopes']['u'] = dict(
            scope, path='receiver', roles={'ck': 'ClockPort'}, iclock=['ck']
        )
        modules = {
            'Host': dict(
                ports=self.ports, cells={'receiver': dict(type='Sink', connections={'ck': [2]})}
            ),
            'Sink': dict(ports={'ck': dict(direction='input', bits=[6])}),
        }
        self.yosys.write_text(json.dumps(dict(modules=modules)))
        self.assertEqual(self.run_check()['rules'][CLOCK], 'pass')
        modules['Host']['cells']['receiver']['connections']['ck'] = [3]
        self.yosys.write_text(json.dumps(dict(modules=modules)))
        self.assertEqual(self.run_check(code=1)['rules'][CLOCK], 'fail')
        del modules['Host']['cells']['receiver']['connections']
        self.yosys.write_text(json.dumps(dict(modules=modules)))
        self.assertEqual(self.run_check(code=3)['rules'][CLOCK], 'unresolved')

    def test_unobserved_and_invalid_probes(self):
        self.inventory(
            'Opaque',
            CASES / 'opaque_root_scan/model.icl',
            self.config['scopes']['']['roles'],
            ['so'],
        )
        self.config['opaque'] = {'client': 8}
        self.config['observe'] = ['client']
        self.config['budget'] = 1
        report = self.run_check(code=3)
        self.assertEqual(report['coverage'], 'unresolved')
        self.assertEqual(len(report['events']), 1)
        self.config['budget'] = 2
        report = self.run_check(code=3)
        rows = [dict(edges=e['edges'], so='x' * len(e['si'])) for e in report['events']]
        self.run_check(*self.trace(report['id'], rows), code=3)
        self.config['loads'] = {'missing': ['1']}
        self.run_check(code=2)

    def test_ports_and_startup(self):
        scope = self.inventory(
            'Bridge',
            DEVICE / 'bridge.icl',
            dict(
                mode='TMSPort',
                forward='ToTMSPort',
                clk='ClockPort',
                startup='ToTRSTPort',
                bus='DataInPort',
                extra='functional',
            ),
            ['forward', 'startup'],
        )
        scope.update(retarget=['mode', 'forward'], low=['startup'], iclock=['clk'])
        self.config['observe'] = ['startup']
        self.ports['forward']['bits'] = self.ports['mode']['bits']
        self.ports['bus'].update(offset=1, upto=1, bits=[10, 11, 12])
        self.write_inventory()
        run = self.run_check(code=3)
        self.assertEqual(run['rules'][STARTUP], 'unresolved')
        for levels, code in [('01', 0), ('00', 1), ('11', 1), ('x1', 3)]:
            args = self.trace(run['id'], [dict(edges='PF', state={'startup': levels})])
            r = self.run_check(*args, code=code)
            self.assertEqual(r['rules'][STARTUP], {0: 'pass', 1: 'fail', 3: 'unresolved'}[code])
        rules = (HANDOFF, TMS, FORWARD, CLOCK, ALL)
        self.assertTrue(all(run['rules'][k] == 'pass' for k in rules))
        scope['complete'] = False
        r = self.run_check(code=3)
        self.assertTrue(all(r['rules'][k] == 'unresolved' for k in rules))
        scope['complete'] = True
        self.ports['forward']['bits'] = [13]
        self.ports['bus']['upto'] = 0
        self.write_inventory()
        self.assertEqual(self.run_check(code=1)['rules'][FORWARD], 'fail')
        scope['roles']['extra'] = 'TMSPort'
        scope['retarget'].append('extra')
        scope['iclock'] = ['bus']
        r = self.run_check(code=1)
        self.assertTrue(all(r['rules'][k] == 'fail' for k in rules))

    def test_black_box(self):
        self.inventory(
            'Opaque',
            CASES / 'opaque_root_scan/model.icl',
            self.config['scopes']['']['roles'],
            ['so'],
        )
        self.config['opaque'] = {'client': 8}
        self.config['observe'] = ['client']
        run = self.run_check(code=3)
        self.assertEqual(run['rules'][OPAQUE], 'unresolved')
        self.assertEqual(len(run['events']), 2)
        for delay, invert, code in [(8, False, 0), (8, True, 1), (7, False, 1)]:
            rows = []
            for e in run['events']:
                bits = e['si']
                if invert:
                    bits = bits.translate(str.maketrans('01', '10'))
                rows.append(dict(edges='S' * len(bits), so='x' * delay + bits[:-delay]))
            r = self.run_check(*self.trace(run['id'], rows), code=code)
            self.assertEqual(r['rules'][OPAQUE], 'fail' if code else 'pass')

    def test_physical_tap(self):
        base = CASES / 'access_link/simple'
        self.inventory(
            'AccessTop',
            base.with_suffix('.icl'),
            dict(
                TMS='TMSPort', TDI='ScanInPort', TDO='ScanOutPort', TRST='TRSTPort', TCK='TCKPort'
            ),
            ['TDO'],
        )
        self.config['bsdl'] = [dict(entity='AccessProbe', path=str(base.with_suffix('.bsdl')))]
        pins = dict(
            tap_scan_mode='TMS',
            tap_scan_in='TDI',
            tap_scan_out='TDO',
            tap_scan_reset='TRST',
            tap_scan_clock='TCK',
        )
        self.config['taps'] = [pins]
        generated = self.run_check(code=1)
        self.assertEqual(generated['rules'][TAP], 'pass')
        self.assertEqual(generated['rules'][ALL], 'fail')
        # BSDL can synthesize a pin, but only authored declarations count.
        explicit = self.d / 'explicit.icl'
        explicit.write_text(
            base.with_suffix('.icl')
            .read_text()
            .replace(
                'Module AccessTop {',
                'Module AccessTop { TMSPort TMS; TCKPort TCK; '
                'TRSTPort TRST; ScanInPort TDI; ScanOutPort TDO;',
            )
        )
        self.config['icl'] = [str(explicit)]
        scope = self.config['scopes']['']
        scope.update(retarget=['TMS'], low=['TRST'])
        self.config['scopes']['core'] = dict(
            scope,
            path='core',
            low=[],
            retarget=[],
            roles=dict(
                si='ScanInPort',
                so='ScanOutPort',
                select='SelectPort',
                shift='ShiftEnPort',
                capture='CaptureEnPort',
                update='UpdateEnPort',
                clock='TCKPort',
                mode='DataInPort',
            ),
        )
        modules = {
            'AccessTop': dict(ports=self.ports, cells={'core': dict(type='Endpoint')}),
            'Endpoint': dict(
                ports={
                    name: dict(direction='output' if name == 'so' else 'input', bits=[i])
                    for i, name in enumerate(self.config['scopes']['core']['roles'], 2)
                }
            ),
        }
        self.yosys.write_text(json.dumps(dict(modules=modules)))
        r = self.run_check(code=3)
        self.assertEqual([r['rules'][k] for k in (TAP, HANDOFF, ALL, TMS)], ['pass'] * 4)
        self.assertEqual(r['coverage'], 'unresolved')
        self.config.update(
            loads={'core.r': ['10010110'], 'tap.INSTRUCTION': ['0011']},
            observe=['tap.INSTRUCTION', 'core.r', 'core.mux'],
        )
        tap_run = self.run_check(code=3)
        self.assertEqual(
            [e['edges'] for e in tap_run['events'][:4]], ['AR', 'ICSSSSU', 'DCSSSSSSSSU', 'AR']
        )
        # Two physical TAPs may share TMS. These are not duplicate aliases.
        import verify_ijtag as v

        out = v.Results()
        second = dict(pins, tap_scan_in='OTHER_IN', tap_scan_out='OTHER_OUT')
        v.tap_check(
            out,
            {'one': pins, 'two': second},
            [second, pins],
            dict(
                self.ports,
                OTHER_IN=dict(bits=[19], direction='input'),
                OTHER_OUT=dict(bits=[20], direction='output'),
            ),
        )
        self.assertEqual(out.status(TAP), 'pass')
        self.ports['alias'] = self.ports['TMS']
        self.write_inventory()
        self.config['taps'].append(dict(pins, tap_scan_mode='alias'))
        self.assertEqual(self.run_check(code=1)['rules'][TAP], 'fail')
        del self.config['taps']
        self.assertEqual(self.run_check(code=3)['rules'][TAP], 'unresolved')


if __name__ == '__main__':
    unittest.main()
