#!/usr/bin/env python3
"""Fixed fanout must replay one physical stream and unique register events."""
import json
import time
import unittest

from benchmark_fixed_scan_fanout_work import fixture
import test_shared_scan_inputs as helpers

SHARED = helpers.NETWORK.replace('ScanInSource si; CaptureSource b;',
                                 'ScanInSource a[0]; CaptureSource b;')
UNEQUAL = helpers.NETWORK.replace('b[3:0]', 'b[1:0]')
FORK = SHARED.replace('b[3:0]', 'b[1:0]').replace(' ScanOutPort oa', '''
 ScanRegister c[3:0] {ScanInSource a[0]; CaptureSource c; ResetValue 0;}
 ScanOutPort oc {Source c[0];}
 ScanOutPort oa''')
RESET_SHARED = '''Module Cell {
 ScanInPort si; ResetPort rst;
 ScanRegister b[3:0] {ScanInSource si; CaptureSource b; ResetValue 0;}
 ScanOutPort so {Source b[0];}
}
Module Chains {
 ScanInPort si; ResetPort global;
 ScanRegister a[3:0] {ScanInSource si; CaptureSource a; ResetValue 0;}
 DataMux reset_gate SelectedBy a[0] {1'b0:global;1'b1:1'b1;}
 Instance cell Of Cell {InputPort si=a[0]; InputPort rst=1'b0;}
 ScanOutPort oa {Source a[0];} ScanOutPort ob {Source cell.so;}
}'''


class FixedScanFanout(unittest.TestCase):
    setUp = helpers.SharedScanInputs.setUp
    run_tool = helpers.SharedScanInputs.run_tool
    replay = helpers.SharedScanInputs.replay
    assert_prefix_notes = helpers.SharedScanInputs.assert_prefix_notes
    notes = staticmethod(helpers.SharedScanInputs.notes)
    reject = helpers.SharedScanInputs.reject

    def test_fixed_mux(self):
        model = SHARED.replace('ScanOutPort ob {Source b[0];}', """
 ScanMux route SelectedBy 1'b1 {1'b0: a[0]; 1'b1: b[0];}
 ScanOutPort ob {Source route;}""")
        self.assert_prefix_notes(model,
                                 'iReset; iWrite a 13; iWrite b 5; iApply; '
                                 'iRead a 0; iRead b 0; iApply;\n',
                                 'iNote [iGetReadData a -dec]; iNote [iGetReadData b -dec]; '
                                 'iNote [iGetStatus];\n', [b'13', b'5', b'5'])
        self.reject(model.replace("SelectedBy 1'b1", "SelectedBy a[0]"),
                    'iWrite b 5; iApply;', 'overlapping-event')

    def test_shared_storage_captures_and_once_only_status(self):
        self.assert_prefix_notes(SHARED,
                                 'iReset; iWrite a 13; iWrite b 5; iApply; '
                                 'iRead a 0; iRead b 0; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin]; '
                                 'iNote [iGetStatus -clear]; iNote [iGetStatus];\n',
                                 [b'0b1101', b'0b0101', b'5', b'0'])

    def test_unequal_lanes_use_most_significant_prefix(self):
        self.assert_prefix_notes(UNEQUAL,
                                 'iReset; iWrite a 13; iWrite b 3; iApply -together; '
                                 'iRead a 0; iRead b 0; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin]; '
                                 'iNote [iGetStatus -clear]; iNote [iGetStatus];\n',
                                 [b'0b1101', b'0b11', b'5', b'0'])

    def test_forked_storage_keeps_independent_capture_words(self):
        self.assert_prefix_notes(FORK,
                                 'iReset; iWrite a 13; iWrite b 2; iWrite c 10; iApply; '
                                 'iRead a 0; iRead b 0; iRead c 0; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin]; '
                                 'iNote [iGetReadData c -bin]; iNote [iGetStatus -clear]; '
                                 'iNote [iGetStatus];\n',
                                 [b'0b1101', b'0b10', b'0b1010', b'6', b'0'])

    def test_shared_midpoint_all_four_bit_streams(self):
        source = FORK.replace('[1:0]', '[0:0]').replace('[3:0]', '[1:0]')
        program = 'iPDLLevel 1\niProcsForModule Chains\niReset\n'
        expected = []
        for stream in range(16):
            # Both branches sample the same pre-shift bit of a on each edge.
            a = b = c = 0
            for shift in range(4):
                incoming = (stream >> shift) & 1
                a, b, c = (incoming << 1) | (a >> 1), a & 1, ((a & 1) << 1) | (c >> 1)
            program += (f'iWrite a {a}; iWrite b {b}; iWrite c {c}; iApply -together\n'
                        'iRead a 0; iRead b 0; iRead c 0; iApply\n')
            for name in 'abc':
                program += f'iNote [iGetReadData {name} -dec]\n'
            program += 'iNote [iGetStatus -clear]\n'
            expected.extend([a, b, c, sum(x.bit_count() for x in (a, b, c))])
        output = self.replay(source, program, extra=('--model_readback',))
        self.assertEqual([int(note) for note in self.notes(output)], expected)

    def test_wire_observer_does_not_replace_capture_with_incoming_load(self):
        source = helpers.NETWORK.replace('ScanOutPort ob {Source b[0];}',
                                         'ScanOutPort wire {Source si;}')
        source = source.replace('CaptureSource a;', "CaptureSource 4'b0101;")
        self.assert_prefix_notes(source, 'iReset; iWrite a 13; iApply; iRead a 0; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetStatus -clear]; '
                                 'iNote [iGetStatus];\n', [b'0b0101', b'2', b'0'])

    def test_inversions_and_ascending_unequal_lanes(self):
        source = UNEQUAL.replace('b[1:0]', 'b[0:1]').replace('Source b[0];', 'Source ~b[1];')
        source = source.replace('ScanInSource si; CaptureSource b;',
                                'ScanInSource ~si; CaptureSource b;')
        self.assert_prefix_notes(source,
                                 'iReset; iWrite a 13; iWrite b 0; iApply; '
                                 'iRead a 0bx; iRead b 0bx; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin];\n',
                                 [b'0b1101', b'0b00'])

    def test_hierarchical_fork_and_partial_read_history(self):
        source = FORK.replace('Module Chains', 'Module Cell') + '''
Module Chains { ScanInPort si;
 Instance cell Of Cell {InputPort si=si;}
 ScanOutPort a {Source cell.oa;} ScanOutPort b {Source cell.ob;}
 ScanOutPort c {Source cell.oc;}
}'''
        self.assert_prefix_notes(source,
                                 'iReset; iWrite cell.a 13; iWrite cell.b 2; iWrite cell.c 10; '
                                 'iApply; iRead cell.a[3] 0; iRead cell.c[1] 0; iApply;\n',
                                 'iNote [iGetReadData cell.a -bin]; '
                                 'iNote [iGetReadData cell.b -bin]; '
                                 'iNote [iGetReadData cell.c -bin]; '
                                 'iNote [iGetStatus -clear]; iNote [iGetStatus];\n',
                                 [b'0b1xxx', b'0bxx', b'0bxx1x', b'2', b'0'])

    def test_conflicting_and_omitted_loads_preserve_output(self):
        for source, body in (
                (UNEQUAL, 'iWrite a 13; iWrite b 1; iApply;'),
                (UNEQUAL, 'iWrite a 13; iApply;'),
                (FORK, 'iWrite a 13; iWrite b 1; iWrite c 10; iApply;'),
                (FORK, 'iWrite a 13; iWrite b 2; iWrite c 10; iApply; '
                       'iWrite c 6; iApply;')):
            for modeled in (False, True):
                with self.subTest(body=body, modeled=modeled):
                    self.reject(source, body, 'no schedule within', modeled)
        source = UNEQUAL.replace(' ScanOutPort oa', '''
 DataMux unused SelectedBy b[0] {1'b0:1'b0;1'b1:1'b1;}
 DataOutPort observer {Source unused;}
 ScanOutPort oa''')
        self.reject(source, 'iWrite a 13; iApply;', 'no schedule within')

    def test_inactive_root_reset_polarities(self):
        for active in (0, 1):
            source = SHARED.replace('ScanInPort si;',
                                     f'ScanInPort si; ResetPort rst {{ActivePolarity {active};}}')
            self.assert_prefix_notes(source,
                                     'iReset; iWrite a 13; iWrite b 5; iApply; '
                                     'iRead a 0bx; iRead b 0bx; iApply;\n',
                                     'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin];\n',
                                     [b'0b1101', b'0b0101'])

    def test_retained_intermediate_and_gated_boundaries(self):
        for source, diagnostic in (
                (SHARED.replace('ScanInSource a[0]', 'ScanInSource a[1]'), 'rightmost bit'),
                (SHARED.replace('Source b[0];', "Source b[0]; Enable a[0];"),
                 'overlapping-event')):
            self.reject(source, 'iWrite a 13; iWrite b 5; iApply;', diagnostic)

    def test_permanently_enabled_overlapping_returns(self):
        source = SHARED.replace('Source b[0];', "Source ~b[0]; Enable 1'b1;")
        self.assert_prefix_notes(source, 'iReset; iWrite a 13; iWrite b 5; iApply; '
                                 'iRead a 0; iRead b 0; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin]; '
                                 'iNote [iGetStatus];\n',
                                 [b'0b1101', b'0b0101', b'5'])

    def test_primary_only_and_partial_writes(self):
        source = UNEQUAL.replace('ScanInPort si;',
                                 'ScanInPort si; DataInPort p; DataOutPort q {Source p;}')
        source = source.replace('CaptureSource b; ResetValue 0;',
                                'CaptureSource b; ResetValue 3;')
        self.assert_prefix_notes(source, 'iReset; iState p 1; iRead q 1; iApply;\n',
                                 'iNote [iGetReadData q -bin]; iNote [iGetStatus];\n',
                                 [b'0b1', b'0'])
        self.assert_prefix_notes(UNEQUAL,
                                 'iReset; iWrite a 13; iWrite b 3; iApply; '
                                 'iWrite a[0] 0; iApply; iRead a 0bx; iRead b 0bx; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData b -bin];\n',
                                 [b'0b1100', b'0b11'])

    def test_dynamic_reset_requires_separate_scheduling(self):
        self.assert_prefix_notes(RESET_SHARED,
                                 'iReset; iWrite a 13; iWrite cell.b 5; iApply; '
                                 'iRead a 0bx; iRead cell.b 0bx; iApply;\n',
                                 'iNote [iGetReadData a -bin]; iNote [iGetReadData cell.b -bin];\n',
                                 [b'0b1101', b'0b0101'])
        self.reject(RESET_SHARED.replace("InputPort rst=1'b0", 'InputPort rst=reset_gate'),
                    'iWrite a 13; iWrite cell.b 5; iApply;',
                    'invariant inactive resets')

    def test_active_and_unknown_resets_preserve_output(self):
        for level in ("1'b1", "1'bx"):
            with self.subTest(level=level):
                source = RESET_SHARED.replace("InputPort rst=1'b0", 'InputPort rst=' + level)
                self.reject(source, 'iWrite a 13; iWrite cell.b 5; iApply;',
                            'no schedule within')

    def test_selected_reset_bus_bit_ignores_unrelated_sibling(self):
        for left, right in ((3, 2), (2, 3)):
            for dynamic_sibling in (False, True):
                with self.subTest(left=left, right=right, dynamic=dynamic_sibling):
                    binding = 'reset_gate, global[4]' if dynamic_sibling else 'global'
                    source = f'''Module Cell {{
 ScanInPort si; ResetPort rst;
 ScanRegister a[3:0] {{ScanInSource si; CaptureSource a; ResetValue 0;}}
 ScanRegister b[1:0] {{ScanInSource si; CaptureSource b; ResetValue 0;}}
 ScanOutPort oa {{Source a[0];}} ScanOutPort ob {{Source b[0];}}
}}
Module Middle {{
 ScanInPort si; ResetPort carry[{left}:{right}];
 Instance cell Of Cell {{InputPort si=si; InputPort rst=carry[{right}];}}
 ScanOutPort oa {{Source cell.oa;}} ScanOutPort ob {{Source cell.ob;}}
}}
Module Chains {{
 ScanInPort si; ResetPort global[5:4]; DataInPort control;
 DataMux reset_gate SelectedBy control {{1'b0:global[5];1'b1:1'b1;}}
 Instance mid Of Middle {{InputPort si=si; InputPort carry={binding};}}
 ScanOutPort oa {{Source mid.oa;}} ScanOutPort ob {{Source mid.ob;}}
}}'''
                    self.assert_prefix_notes(
                        source, 'iReset; iWrite mid.cell.a 13; iWrite mid.cell.b 3; iApply; '
                        'iRead mid.cell.a 0bx; iRead mid.cell.b 0bx; iApply;\n',
                        'iNote [iGetReadData mid.cell.a -bin]; '
                        'iNote [iGetReadData mid.cell.b -bin]; iNote [iGetStatus];\n',
                        [b'0b1101', b'0b11', b'0'])
                    if dynamic_sibling:
                        source = source.replace(f'InputPort rst=carry[{right}]',
                                                f'InputPort rst=carry[{left}]')
                        self.reject(source, 'iWrite mid.cell.a 13; iWrite mid.cell.b 3; iApply;',
                                    'invariant inactive resets')

    def test_fixed_fanout_scale(self):
        for count in (2, 8, 32):
            for width in (4, 64, 256):
                with self.subTest(count=count, width=width):
                    source, body, expected = fixture(count, width)
                    start = time.monotonic()
                    output = self.replay(source, body)
                    elapsed = time.monotonic() - start
                    self.assertEqual(output.splitlines().count(b'iApply'), 2)
                    first_group = output.split(b'iApply\n', 1)[0].splitlines()
                    actual = [tuple(line.split()[1:]) for line in first_group
                              if line.startswith(b'iWrite ')]
                    self.assertCountEqual(actual, expected)
                    self.assertLess(elapsed, 10)
                    print(json.dumps(dict(fanout=count, width=width, forms=4, seconds=elapsed)))


if __name__ == '__main__':
    unittest.main()
