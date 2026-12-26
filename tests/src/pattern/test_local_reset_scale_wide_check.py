"""Resolved wide-register frames independent of the PDL generator and scheduler."""
import json
from pathlib import Path
import tempfile
import unittest

import local_reset_scale_check as check


SIB = 'core.open_d0000'
RELEASES = [f'core.d0000.r{i}.release' for i in range(4)]
A, B, C = (f'core.d0000.tdr{i}' for i in range(3))


def rows(state):
    return [[name, i, bit] for name, word in state.items() for i, bit in enumerate(word[::-1])]


def schedule(vendor=False):
    ops = [['iReset']]

    def scan(load, capture):
        ops.append(dict(apply=['iApply'], writes=rows(load), reads=rows(capture)))

    scan({'tap.INSTRUCTION': '0011'}, {'tap.INSTRUCTION': '0001'})
    scan({SIB: '1'}, {SIB: '0'} if vendor else {})
    state = {SIB: '1', **dict.fromkeys(RELEASES, '0'), **dict.fromkeys((A, B, C), '0' * 1000)}
    for target in RELEASES:
        old = state.copy()
        state[target] = '1'
        scan(state, old if vendor else {})
    for target, byte in ((A, '10100101'), (B, '00111100'), (C, '10010110'), (A, '01011010')):
        old = state.copy()
        state[target] = byte * 125
        scan(state, old if vendor else {})
        scan(state, state if vendor else {target: state[target]})
    for target in (B, C):
        scan(state, state if vendor else {target: state[target]})
    return ops


class WideSchedule(unittest.TestCase):
    def replay(self, ops, **options):
        with tempfile.TemporaryDirectory() as temp:
            trace = Path(temp) / 'trace.json'
            trace.write_text(json.dumps(dict(binding='ResetScaleTop', operations=ops)))
            return check.check_schedule(Path(temp) / 'test_wide', trace, **options)

    def test_shared_route_and_full_vendor_self_capture(self):
        native = self.replay(schedule(), explicit=True)
        self.assertEqual((native['frames'], native['shifts'], native['min_dr'], native['max_dr']),
                         (16, 42075, 1, 3005))
        self.assertEqual((native['targets'], native['writes'], native['reads'],
                          native['compared_bits'], native['release_applies']), (3, 4, 6, 6000, 4))
        vendor = self.replay(schedule(vendor=True), vendor=True)
        self.assertEqual(native['projection_sha256'], vendor['projection_sha256'])
        self.assertEqual((vendor['incidental_compared_bits'], vendor['incidental_payload_bits']),
                         (36071, 36000))

    def test_releases_precede_all_payload_updates(self):
        ops = schedule()
        del ops[6]  # r3 and the first data word now load in the same frame.
        with self.assertRaisesRegex(ValueError, 'tdr0 held'):
            self.replay(ops, explicit=True)
        ops = schedule()
        ops[3]['writes'][2][2] = '1'
        with self.assertRaisesRegex(ValueError, 'r1.release held'):
            self.replay(ops)

    def test_require_both_end_bits_and_retained_siblings(self):
        for index, side, bit, error in ((8, 'reads', 999, 'mask'), (10, 'reads', 0, 'mask'),
                                        (13, 'writes', -1, 'load')):
            ops = schedule()
            del ops[index][side][bit]
            with self.subTest(index=index), self.assertRaisesRegex(ValueError, error):
                self.replay(ops)
        ops = schedule()
        ops[13]['writes'][-1][2] = '0'  # Corrupt C[999] during the replacement of A.
        with self.assertRaisesRegex(ValueError, 'merged payload'):
            self.replay(ops)
        ops = schedule()
        ops[11]['writes'][-1][2] = '0'  # A known zero cannot replace the high bit of C.
        with self.assertRaisesRegex(ValueError, 'event 5 .*tdr2'):
            self.replay(ops)

    def test_effective_order_and_individual_read_frames(self):
        ops = schedule()
        ops[7]['writes'][5:1005] = rows({A: '0' * 1000})
        ops[7]['writes'][1005:2005] = rows({B: '00111100' * 125})
        with self.assertRaisesRegex(ValueError, 'event 1 .*tdr0.*tdr1'):
            self.replay(ops)
        ops = schedule()
        ops[-2], ops[-1] = ops[-1], ops[-2]
        with self.assertRaisesRegex(ValueError, 'event 9 .*tdr1.*tdr2'):
            self.replay(ops)
        ops = schedule(vendor=True)
        with self.assertRaisesRegex(ValueError, 'missing event 10'):
            self.replay(ops[:-1], vendor=True)
        with self.assertRaisesRegex(ValueError, 'unexpected read'):
            self.replay(ops + [ops[-1]], vendor=True)
        del ops[8]
        with self.assertRaisesRegex(ValueError, 'event 2 .*read'):
            self.replay(ops, vendor=True)

    def test_incidental_vendor_comparisons_are_checked(self):
        ops = schedule(vendor=True)
        ops[6]['reads'][-1][2] = '1'  # C is held in reset on release of r3.
        with self.assertRaisesRegex(ValueError, 'capture .*tdr2'):
            self.replay(ops, vendor=True)
        ops = schedule(vendor=True)
        ops[14]['reads'][-1][2] = 'x'  # B is required, but C must also be compared.
        with self.assertRaisesRegex(ValueError, 'mask .*tdr2'):
            self.replay(ops, vendor=True)


if __name__ == '__main__':
    unittest.main()
