"""Hand-calculated resolved frames, independent of the planner and input writer."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import local_reset_scale
import local_reset_scale_check as check


IR = 'tap.INSTRUCTION'
D = 'core.open_d0000'
R = [f'core.d0000.r{i}.release' for i in range(4)]
BANK = 'core.d0000.open_b00'
A = 'core.d0000.b00.p00.value'
B = 'core.d0000.b03.p62.value'


def bits(target, value):
    width = 4 if target == IR else 8 if target in (A, B) else 1
    return [[target, i, str(value >> i & 1)] for i in range(width)]


def frame(writes, reads=None):
    return dict(apply=['iApply'],
                writes=[row for k, v in writes.items() for row in bits(k, v)],
                reads=[row for k, v in (reads or {}).items() for row in bits(k, v)])


def schedule(x=1, y=254, z=128):
    # The two distant banks stay open behind a closed entrance on the revisit.
    domain = {D: 1}
    operations = [['iReset'], frame({IR: 3}, {IR: 1}), frame(domain)]
    for stage in R:
        domain[stage] = 1
        operations.append(frame(domain))
    domain.update({f'core.d0000.open_b{i:02}': int(i in (0, 3)) for i in range(4)})
    operations.append(frame(domain))
    domain.update({f'core.d0000.b{b:02}.open_p{i:02}': int((b, i) in ((0, 0), (3, 62)))
                   for b in (0, 3) for i in range(63)})
    operations.append(frame(domain))
    first = {**domain, A: x, B: 0}
    middle = {**domain, A: x, B: y}
    last = {**domain, A: z, B: y}
    return operations + [
        frame(first), frame(first, {A: x}),
        frame(middle), frame(middle, {B: y}),
        frame(last), frame(last, {A: z}), frame({**last, D: 0}, {B: y}),
        frame({D: 1}), frame(last, {A: z})]


def two_domains(early=None):
    first = schedule()
    second = schedule(2, 253, 129)[2:-2]
    for group in second:
        for target in group['writes'] + group['reads']:
            target[0] = target[0].replace('d0000', 'd0001')
        group['writes'].extend(bits(D, 0))
    for group in first[2:]:
        group['writes'].extend(bits('core.open_d0001', 0))
    if early:
        # Open domain one a frame early, release r0 while closing, and later
        # reload that same one in its original frame. The final state still agrees.
        first[early - 1]['writes'][-1][2] = '1'
        first[early]['writes'].extend(bits('core.d0001.r0.release', 1))
        second[1]['writes'].extend(bits('core.d0001.r1.release', 0))
    return first[:-2] + second + first[-2:]


def full_capture_schedule():
    # One payload is visible per scan. Switch the exposed leaf on read updates.
    ops = schedule()[:8]
    ops[2]['reads'] = bits(D, 0)
    domain = {D: 1, **dict.fromkeys(R, 0),
              **{f'core.d0000.open_b{i:02}': 0 for i in range(4)}}
    for index, target in enumerate(R, 3):
        ops[index]['reads'] = frame({}, domain)['reads']
        domain[target] = 1
    ops[7]['reads'] = frame({}, domain)['reads']
    domain.update({'core.d0000.open_b00': 1, 'core.d0000.open_b03': 1})
    domain.update({f'core.d0000.b{b:02}.open_p{i:02}': 0
                   for b in (0, 3) for i in range(63)})
    a = {**domain, 'core.d0000.b00.open_p00': 1}
    b = {**domain, 'core.d0000.b03.open_p62': 1}
    return ops + [
        frame(a, domain),
        frame({**a, A: 1}, {**a, A: 0}),
        frame({**b, A: 1}, {**a, A: 1}),
        frame({**b, B: 254}, {**b, B: 0}),
        frame({**a, B: 254}, {**b, B: 254}),
        frame({**a, A: 128}, {**a, A: 1}),
        frame({**b, A: 128}, {**a, A: 128}),
        frame({**a, B: 254}, {**b, B: 254}),
        frame({**a, A: 128}, {**a, A: 128})]


class Schedule(unittest.TestCase):
    @patch.dict(local_reset_scale.CASES, {'pair': (2, 4)})
    def test_explicit_release_boundaries(self):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp) / 'trace.json'
            case = Path(temp) / 'test_pair'

            def pair(ops, **options):
                trace.write_text(json.dumps(dict(binding='ResetScaleTop', operations=ops)))
                return check.check_schedule(case, trace, **options)

            self.assertEqual(pair(two_domains(3))['release_applies'], 7)
            self.assertEqual(pair(two_domains(), explicit=True)['release_applies'], 8)
            for index in (3, 8, 9, 10, 15):
                with self.subTest(index=index), self.assertRaisesRegex(
                        ValueError, f'frame {index},.*explicit release.*d0001'):
                    pair(two_domains(index), explicit=True)

            vendor = full_capture_schedule()[:4]
            vendor[2]['writes'].extend(bits('core.open_d0001', 1))
            vendor[2]['reads'].extend(bits('core.open_d0001', 0))
            vendor[3]['writes'].extend(bits('core.open_d0001', 0))
            vendor[3]['writes'].extend(bits('core.d0001.r0.release', 1))
            vendor[3]['reads'].extend(bits('core.open_d0001', 1))
            for target, bit, value in vendor[3]['reads'][1:-1]:
                vendor[3]['reads'].append([target.replace('d0000', 'd0001'), bit, value])
            with self.assertRaisesRegex(ValueError, 'frame 3,.*explicit release.*d0001'):
                pair(vendor, vendor=True)

    def replay(self, operations, *, vendor=False):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp) / 'trace.json'
            trace.write_text(json.dumps(dict(binding='ResetScaleTop', operations=operations)))
            return check.check_schedule(Path(temp) / 'test_hundreds', trace, vendor=vendor)

    def test_vendor_self_capture(self):
        result = self.replay(full_capture_schedule(), vendor=True)
        native = self.replay(schedule())
        self.assertEqual(result['projection_sha256'], native['projection_sha256'])
        self.assertEqual((result['reads'], result['compared_bits']), (5, 40))
        self.assertEqual((result['incidental_compared_bits'], result['incidental_payload_bits']),
                         (1285, 24))
        with self.assertRaisesRegex(ValueError, 'unexpected comparison'):
            self.replay(full_capture_schedule())

    def test_vendor_self_capture_errors(self):
        for index, bit in ((2, 0), (3, 2), (9, -1), (13, -8)):
            ops = full_capture_schedule()
            row = ops[index]['reads'][bit]
            row[2] = str(1 - int(row[2]))
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, 'capture'):
                self.replay(ops, vendor=True)
        ops = full_capture_schedule()
        del ops[10]['reads'][-8:]
        with self.assertRaisesRegex(ValueError, 'mask'):
            self.replay(ops, vendor=True)

    def test_read_requires_dedicated_frame(self):
        ops = schedule()
        ops[11]['reads'] = ops[10]['reads']
        del ops[10]
        with self.assertRaisesRegex(ValueError, 'merged payload'):
            self.replay(ops)

    def test_retention_and_revisit(self):
        ops = schedule()
        result = self.replay(ops)
        self.assertEqual((result['frames'], result['shifts'], result['min_dr'],
                          result['max_dr']), (17, 1394, 1, 151))
        self.assertEqual((result['targets'], result['writes'], result['reads'],
                          result['compared_bits']), (2, 3, 5, 40))
        self.assertEqual((result['releases'], result['release_applies'],
                          result['reassertions'], result['sib_only_frames']), (4, 4, 0, 4))
        ops[1] = frame({IR: 4}, {IR: 1})
        ops[3]['reads'] = [[R[1], 0, 'x']]
        ops.insert(10, ops[9])
        other = self.replay(ops)
        self.assertEqual(result['projection_sha256'], other['projection_sha256'])
        self.assertGreater(other['retained_loads'], result['retained_loads'])

    def test_parent_before_child(self):
        for loads in ({R[1]: 1}, {R[0]: 1, R[1]: 1}, {BANK: 1}):
            ops = schedule()
            ops[3] = frame({D: 1, **loads})
            with self.subTest(loads=loads), self.assertRaisesRegex(ValueError, 'held'):
                self.replay(ops)
        for target in (R[0], 'core.d0001.r0.release', A):
            ops = schedule()
            ops[2]['writes'].extend(bits(target, 1))
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, 'off-route'):
                self.replay(ops)

    def test_capture_before_update(self):
        ops = schedule()
        ops[9]['reads'] = bits(A, 1)
        with self.assertRaisesRegex(ValueError, 'capture.*expected 1.*observed 0'):
            self.replay(ops)
        ops = schedule()
        ops[1] = frame({IR: 4}, {IR: 2})
        with self.assertRaisesRegex(ValueError, 'instruction capture'):
            self.replay(ops)
        ops[1] = frame({IR: 15}, {IR: 1})
        with self.assertRaisesRegex(ValueError, 'instruction opcode'):
            self.replay(ops)

    def test_domain_reset_chains_are_independent(self):
        entrances = {f'core.open_d{d:04}': int(d < 2) for d in range(10)}
        roots = {**entrances, R[0]: 1, 'core.d0001.r0.release': 1}
        with tempfile.TemporaryDirectory() as temp:
            case = Path(temp) / 'test_ten_thousands'
            trace = Path(temp) / 'trace.json'
            ops = schedule()[:2] + [frame(entrances), frame(roots)]
            # r1 in domain 1 cannot release r2 in domain 0.
            ops.append(frame({**roots, 'core.d0001.r1.release': 1, R[2]: 1}))
            trace.write_text(json.dumps(dict(binding='ResetScaleTop', operations=ops)))
            with self.assertRaisesRegex(ValueError, 'frame 4.*d0000.r2.release held'):
                check.check_schedule(case, trace)

    def test_malformed_bits(self):
        for target, bit, value in ((D, 0, '1'), (D, 1, '1'), (D, 0, '2'), (None, 0, '0')):
            ops = schedule()
            ops[2]['writes'].append([target, bit, value])
            with self.subTest(target=target, bit=bit, value=value), self.assertRaisesRegex(
                    ValueError, 'frame 2.*bit'):
                self.replay(ops)

    def test_missing_observation(self):
        ops = schedule()
        ops[10]['reads'][2][2] = 'x'
        with self.assertRaisesRegex(ValueError, 'mask'):
            self.replay(ops)
        ops[10]['reads'] = []
        with self.assertRaisesRegex(ValueError, 'event 2.*read'):
            self.replay(ops)
        ops = schedule()
        with self.assertRaisesRegex(ValueError, 'missing.*event 8'):
            self.replay(ops[:-1])
        with self.assertRaisesRegex(ValueError, 'unexpected.*read'):
            self.replay(ops + [ops[-1]])

    def test_reassertion(self):
        ops = schedule()
        ops[4]['writes'][1][2] = '0'
        with self.assertRaisesRegex(ValueError, 'reassertion'):
            self.replay(ops)
        with self.assertRaisesRegex(ValueError, 'global reset'):
            self.replay(schedule() + [['iReset']])

    def test_transient_payload_corruption(self):
        ops = schedule()
        corrupt = [row if row[0] != B else [B, row[1], '0'] for row in ops[13]['writes']]
        ops.insert(14, dict(ops[13], writes=corrupt))
        with self.assertRaisesRegex(ValueError, 'event 6.*write'):
            self.replay(ops)

    def test_inconclusive_load(self):
        ops = schedule()
        ops[9]['writes'][-1][2] = 'x'
        with self.assertRaisesRegex(check.Inconclusive, 'load'):
            self.replay(ops)
        ops[9]['writes'].pop()
        with self.assertRaisesRegex(check.Inconclusive, 'load'):
            self.replay(ops)

    def test_stream_requires_complete_trace(self):
        ops = schedule()
        ops[10:10] = [ops[9]] * 40
        with tempfile.TemporaryDirectory() as temp:
            case = Path(temp) / 'test_hundreds'
            trace = Path(temp) / 'trace.json'
            data = json.dumps(dict(binding='ResetScaleTop', operations=ops))
            trace.write_text(data)
            self.assertEqual(check.check_schedule(case, trace)['frames'], 57)
            for bad in (data[:-1], data[:-30], data + '{}', data.replace('ResetScaleTop', 'Bad')):
                trace.write_text(bad)
                with self.assertRaises(ValueError):
                    check.check_schedule(case, trace)


if __name__ == '__main__':
    unittest.main()
