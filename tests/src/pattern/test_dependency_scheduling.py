#!/usr/bin/env python3
"""Independent tree checks plus source/flat/generated-PDL fixed points."""
import itertools
import pathlib
import re
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
FIXTURE = ROOT / 'tests/cases/ours/pattern_generation/dependency_scheduling'
BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else ROOT / 'build/icl-pattern-generation'


def padded(body):
    return ('Module DependencyProbe { ScanInPort si;\n' + body + '\n' +
            ''.join(f"ScanRegister pad{i} {{ ScanInSource si; ResetValue 1'b0; }}\n"
                    for i in range(32)) + '}\n')


class DependencyScheduling(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = pathlib.Path(temporary.name)

    def run_tool(self, *args):
        start = time.monotonic()
        result = subprocess.run([str(BIN), *map(str, args)], cwd=self.directory,
                                capture_output=True, text=True, timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return time.monotonic() - start

    def check_tree(self, text, deep, count=None):
        count = count if count is not None else 40 if deep else 64
        gates = [0] * count
        targets = {}
        pending = {}
        scans = 0
        for line in text.splitlines():
            words = line.split()
            if not words:
                continue
            if words[0] == 'iWrite':
                self.assertEqual(len(words), 3)
                pending[words[1]] = int(words[2], 2)
            elif words[0] == 'iApply':
                visible = set()
                for i in range(count):
                    if deep and i and not gates[i - 1]:
                        break
                    visible.add(f'gate{i}')
                    if not deep and gates[i]:
                        visible.add(f'target{i}')
                if deep and all(gates):
                    visible.add('target')
                self.assertTrue(set(pending) <= visible, (pending, visible))
                for name, value in pending.items():
                    if name.startswith('gate'):
                        gates[int(name[4:])] = value
                    else:
                        targets[name] = value
                pending.clear()
                scans += 1
            else:
                self.assertIn(words[0], ('iPDLLevel', 'iProcsForModule', 'iReset'))
        self.assertFalse(pending)
        self.assertEqual(scans, 41 if deep else 2)
        self.assertEqual(gates, [1] * count)
        self.assertEqual(targets, {'target': 0xa5} if deep else
                         {f'target{i}': 0xa5 for i in range(count)})

    def check_case(self, name, top):
        source = FIXTURE / (name + '.icl')
        pdl = FIXTURE / (name + '.pdl')
        elapsed = self.run_tool('--icl', source, '--pdl', pdl,
                                '--output', 'result.pdl', '--debug')
        original = (self.directory / 'result.pdl').read_bytes()
        self.check_tree(original.decode(), name == 'deep')
        replay_seconds = self.run_tool('--icl', source, '--pdl', 'result.pdl', '--output', 'again.pdl')
        self.assertEqual(original, (self.directory / 'again.pdl').read_bytes())
        flat = self.directory / f'debug/{top}.icl'
        flat_seconds = self.run_tool('--icl', flat, '--pdl', pdl, '--output', 'flat/result.pdl', '--debug')
        self.assertEqual(original, (self.directory / 'flat/result.pdl').read_bytes())
        self.assertEqual(flat.read_bytes(), (self.directory / f'flat/debug/{top}.icl').read_bytes())
        print(f'{name}: source_seconds={elapsed:.6f} replay_seconds={replay_seconds:.6f} '
              f'flat_seconds={flat_seconds:.6f}', flush=True)

    def test_deep_tree(self):
        self.check_case('deep', 'DeepDependencies')

    def test_deep_tree_with_protected_storage(self):
        source = self.protected_deep_tree()
        (self.directory / 'source.icl').write_text(source)
        (self.directory / 'source.pdl').write_text(
            'iReset\niTake held -persistent\niState held 2\niWrite target 0xa5\niApply\n')
        elapsed = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                '--output', 'result.pdl', '--debug')
        text = (self.directory / 'result.pdl').read_text()
        held = [line for line in text.splitlines() if line.startswith('iWrite held ')]
        self.assertEqual(held, ['iWrite held 0b10'] * 41)
        self.check_tree('\n'.join(line for line in text.splitlines()
                                  if not line.startswith(('iState ', 'iWrite held '))), True)
        for icl, pdl in [('source.icl', 'result.pdl'),
                         ('debug/DeepDependencies.icl', 'source.pdl')]:
            self.run_tool('--icl', icl, '--pdl', pdl, '--output', 'again.pdl')
            self.assertEqual(text, (self.directory / 'again.pdl').read_text())
        print(f'protected deep40: bytes={len(source)} seconds={elapsed:.6f}', flush=True)

    @staticmethod
    def protected_deep_tree():
        return (FIXTURE / 'deep.icl').read_text().replace(
            "ScanRegister gate0 { ScanInSource si;",
            "ScanRegister held[1:0] { ScanInSource si; ResetValue 2'b10; }\n"
            "  ScanRegister gate0 { ScanInSource held[0];")

    def test_deep_repeated_ownership_change(self):
        (self.directory / 'source.icl').write_text(self.protected_deep_tree())
        pdl = self.directory / 'source.pdl'
        prefix = """iPDLLevel 1
iReset
iTake held -persistent; iState held 2
iWrite target 0xa5; iApply
iWrite gate20 0; iApply
iTake gate20; iState gate20 0
iRunLoop 5 -tck
"""
        pdl.write_text(prefix + """iRelease gate20
iWrite target 0x5a; iApply
iWrite gate10 0; iApply
iTake gate10; iState gate10 0
iRunLoop 7 -tck
iRelease gate10
iWrite target 0xa5; iApply
""")
        result = self.replay_sparse('DeepDependencies')
        frames = result.split('iApply\n')
        self.assertEqual(frames.pop(), '')
        self.assertEqual(len(frames), 47)
        self.assertEqual([(i, line) for i, frame in enumerate(frames)
                          for line in frame.splitlines() if line.startswith(('iState', 'iRunLoop'))],
                         [(0, 'iState held 0b10'), (42, 'iState gate20 0b0'),
                          (42, 'iRunLoop 5 -tck'), (45, 'iState gate10 0b0'),
                          (45, 'iRunLoop 7 -tck')])
        # The closing scan still includes the target. The reopening scan
        # stops at the closed gate, retaining every deeper gate and byte.
        gates = [0] * 40
        target = 0
        for index, frame in enumerate(frames):
            visible = gates.index(0) + 1 if 0 in gates else 40
            open_path = all(gates)
            if index < 40:
                gates[index] = 1
            elif index in (41, 42):
                gates[20] = index - 41
            elif index in (44, 45):
                gates[10] = index - 44
            else:
                target = 0x5a if index == 43 else 0xa5
            loads = [f'iWrite gate{i} 0b{gates[i]}' for i in range(visible)]
            loads.append('iWrite held 0b10')
            if open_path:
                loads.append(f'iWrite target 0b{target:08b}')
            self.assertCountEqual([line for line in frame.splitlines()
                                   if line.startswith('iWrite ')], loads)

        pdl.write_text(prefix + 'iRead target 0xa5\niWrite target 0x5a\niApply -together\n')
        self.check_blocked_read('reserved gate20 = 0', 'reserved held = 10', 'iRead target')

    def test_deep_tree_with_explicit_protected_control_update(self):
        source = (FIXTURE / 'deep.icl').read_text().replace(
            "ScanRegister gate0 { ScanInSource si; ResetValue 1'b0; }",
            "ScanRegister gate0[1:0] { ScanInSource si; ResetValue 2'b10; }")
        source = source.replace('gate0;', 'gate0[0];').replace(
            'SelectedBy gate0 {', 'SelectedBy gate0[0] {')
        (self.directory / 'source.icl').write_text(source)
        for write, value in (('iWrite gate0[0] 1', '11'),
                             ('iWrite gate0 0bX1', '11'),
                             ('iWrite gate0 0b01', '01')):
            with self.subTest(write=write):
                (self.directory / 'source.pdl').write_text(
                    f'iReset\niTake gate0\niState gate0 2\n{write}\niWrite target 0xa5\niApply\n')
                self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
                text = (self.directory / 'result.pdl').read_text()
                writes = [line for line in text.splitlines() if line.startswith('iWrite gate0 ')]
                self.assertEqual(writes, [f'iWrite gate0 0b{value}'] * 41)
                normalized = text.replace(f'iWrite gate0 0b{value}', 'iWrite gate0 0b1')
                self.check_tree('\n'.join(line for line in normalized.splitlines()
                                          if not line.startswith('iState ')), True)
                self.run_tool('--icl', 'source.icl', '--pdl', 'result.pdl', '--output', 'again.pdl')
                self.assertEqual(text, (self.directory / 'again.pdl').read_text())

    def test_protected_control_cannot_take_intermediate_value(self):
        (self.directory / 'source.icl').write_text(padded('''
ScanRegister gate[1:0] { ScanInSource si; ResetValue 2'b00; }
ScanRegister target[3:0] { ScanInSource gate[0]; ResetValue 4'b0; }
ScanMux route SelectedBy gate[0] { 1'b0: gate[0]; 1'b1: target[0]; }
ScanOutPort so { Source route; }
'''))
        for write in ('', 'iWrite gate 2;'):
            with self.subTest(write=write):
                (self.directory / 'source.pdl').write_text(
                    f'iReset; iTake gate; iState gate 0; {write} iWrite target 5; iApply')
                (self.directory / 'result.pdl').write_text('previous artifact')
                result = subprocess.run([str(BIN), '--icl', 'source.icl', '--pdl', 'source.pdl',
                                         '--output', 'result.pdl'], cwd=self.directory,
                                        text=True, capture_output=True, timeout=40)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('reserved gate', result.stdout)
                self.assertEqual((self.directory / 'result.pdl').read_text(), 'previous artifact')

    def test_wide_tree(self):
        self.check_case('wide', 'WideDependencies')

    @staticmethod
    def wider_tree(count=256):
        source = (FIXTURE / 'wide.icl').read_text().replace(
            '  ScanOutPort so { Source path63; }\n}', '')
        for i in range(64, count):
            source += f''' ScanRegister gate{i} {{ ScanInSource path{i - 1}; ResetValue 1'b0; }}
 ScanRegister target{i}[7:0] {{ ScanInSource gate{i}; ResetValue 8'b0; }}
 ScanMux path{i} SelectedBy gate{i} {{ 1'b0: gate{i}; 1'b1: target{i}[0]; }}
'''
        return source + f' ScanOutPort so {{ Source path{count - 1}; }}\n}}\n'

    def test_wider_tree(self):
        source = self.wider_tree()
        (self.directory / 'source.icl').write_text(source)
        (self.directory / 'source.pdl').write_text('iReset\n' + ''.join(
            f'iWrite target{i} 0xa5\n' for i in range(256)) + 'iApply\n')
        seconds = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
        self.check_tree((self.directory / 'result.pdl').read_text(), False, 256)
        print(f'wide256: bytes={len(source)} registers=512 seconds={seconds:.6f}', flush=True)

    def test_unknown_initial_selectors_do_not_publish(self):
        (self.directory / 'source.pdl').write_text('iWrite target 0xa5\niApply\n')
        (self.directory / 'result.pdl').write_text('previous artifact\n')
        result = subprocess.run([str(BIN), '--icl', str(FIXTURE / 'deep.icl'),
                                 '--pdl', 'source.pdl', '--output', 'result.pdl'],
                                cwd=self.directory, text=True, capture_output=True, timeout=60)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('reachability not proved', result.stdout)
        self.assertEqual((self.directory / 'result.pdl').read_text(), 'previous artifact\n')

    def test_explicit_selector_close_and_reopen(self):
        pdl = (FIXTURE / 'wide.pdl').read_text().replace(
            'iApply\n', 'iWrite gate0 0\niApply -together\niWrite target0 0x5a\niApply\n')
        (self.directory / 'source.pdl').write_text(pdl)
        self.run_tool('--icl', FIXTURE / 'wide.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
        result = (self.directory / 'result.pdl').read_text()
        groups = result.split('iApply')
        self.assertEqual(len(groups) - 1, 4)
        self.assertIn('iWrite gate0 0b0\n', groups[1])
        self.assertIn('iWrite target0 0b10100101\n', groups[1])
        self.assertIn('iWrite gate0 0b1\n', groups[2])
        self.assertIn('iWrite target0 0b01011010\n', groups[3])
        self.assertIn('iApply -together', result)
        self.run_tool('--icl', FIXTURE / 'wide.icl', '--pdl', 'result.pdl', '--output', 'again.pdl')
        self.assertEqual(result, (self.directory / 'again.pdl').read_text())

    def test_partial_control_write_keeps_original_fill(self):
        (self.directory / 'source.icl').write_text(padded('''
ScanRegister control[1:0] { ScanInSource si; ResetValue 2'b00; }
ScanRegister target[3:0] { ScanInSource control[0]; ResetValue 4'b0; }
ScanMux route SelectedBy control[1] { 1'b0: control[0]; 1'b1: target[0]; }
ScanOutPort so { Source route; }
'''))
        for request in ('iWrite control[0] 1', 'iWrite control 0bX1'):
            with self.subTest(request=request):
                (self.directory / 'source.pdl').write_text(
                    f'iReset\n{request}\niWrite target 5\niApply -together\n')
                self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
                text = (self.directory / 'result.pdl').read_text()
                final = text.split('iApply')[1]
                self.assertIn('iWrite control 0b01\n', final)
                self.assertIn('iWrite target 0b0101\n', final)
                self.assertIn('iApply -together', text)
                self.run_tool('--icl', 'source.icl', '--pdl', 'result.pdl', '--output', 'again.pdl')
                self.assertEqual(text, (self.directory / 'again.pdl').read_text())

    def test_small_tree_matches_independent_search(self):
        (self.directory / 'source.icl').write_text(padded('''
ScanRegister outer { ScanInSource si; }
ScanRegister inner { ScanInSource outer; }
ScanRegister target[3:0] { ScanInSource inner; }
ScanMux inner_path SelectedBy inner { 1'b0: inner; 1'b1: target[0]; }
ScanMux outer_path SelectedBy outer { 1'b0: outer; 1'b1: inner_path; }
ScanOutPort so { Source outer_path; }
'''))
        for outer in (0, 1):
            for inner in (0, 1):
                with self.subTest(outer=outer, inner=inner):
                    frontier = {(outer, inner, False): 0}
                    minimum = None
                    for scans in range(1, 5):
                        following = {}
                        for (a, b, touched), cost in frontier.items():
                            for next_a in (0, 1):
                                for next_b in (0, 1):
                                    if not a and next_b != b:
                                        continue
                                    key = (next_a, next_b, touched or bool(a and b))
                                    cycles = cost + (6 if a and b else 2 if a else 1)
                                    following[key] = min(following.get(key, cycles), cycles)
                        complete = [cost for (_, _, touched), cost in following.items() if touched]
                        if complete:
                            minimum = scans, min(complete)
                            break
                        frontier = following
                    self.assertIsNotNone(minimum)
                    (self.directory / 'source.pdl').write_text(
                        f'iState outer {outer}\niState inner {inner}\niWrite target 5\niApply\n')
                    self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
                    text = (self.directory / 'result.pdl').read_text()
                    shifted = sum(len(line.split()[2]) - 2 for line in text.splitlines()
                                  if line.startswith('iWrite '))
                    self.assertEqual((text.count('iApply\n'), shifted), minimum)

    def test_exclusive_routes_fall_back(self):
        (self.directory / 'source.icl').write_text(padded('''
ScanRegister sel { ScanInSource si; ResetValue 1'b0; }
ScanRegister left[3:0] { ScanInSource sel; ResetValue 4'b0; }
ScanRegister right[3:0] { ScanInSource sel; ResetValue 4'b0; }
ScanMux route SelectedBy sel { 1'b0: left[0]; 1'b1: right[0]; }
ScanOutPort so { Source route; }
'''))
        (self.directory / 'source.pdl').write_text('iReset\niWrite left 5\niWrite right 10\niApply\n')
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
        text = (self.directory / 'result.pdl').read_text()
        self.assertEqual(text.count('iApply\n'), 2)
        self.assertIn('iWrite left 0b0101\n', text)
        self.assertIn('iWrite right 0b1010\n', text)
        self.run_tool('--icl', 'source.icl', '--pdl', 'result.pdl', '--output', 'again.pdl')
        self.assertEqual(text, (self.directory / 'again.pdl').read_text())

    def test_access_together_alias(self):
        (self.directory / 'source.pdl').write_text('iReset\niWrite pair[15:8] 0xa5\niApply\n')
        for count, model in ((64, (FIXTURE / 'wide.icl').read_text()), (256, self.wider_tree())):
            with self.subTest(count=count):
                source = model.rsplit('}', 1)[0]
                source += ' Alias pair[15:0] = target0, target1 { AccessTogether; }\n}\n'
                (self.directory / 'source.icl').write_text(source)
                self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                              '--debug', '--output', 'result.pdl')
                result = (self.directory / 'result.pdl').read_text()
                # The old path has only gates. The next one includes both alias members.
                gates = [f'iWrite gate{i} 0b{int(i < 2)}' for i in range(count)]
                before, after = result.split('iApply\n')
                self.assertCountEqual([line for line in before.splitlines() if line.startswith('iWrite ')],
                                      gates)
                self.assertEqual(after.splitlines()[-1], 'iApply -together')
                self.assertCountEqual(after.splitlines()[:-1],
                                      gates + ['iWrite target0 0b10100101', 'iWrite target1 0b00000000'])
                for icl, pdl in (('debug/WideDependencies.icl', 'source.pdl'),
                                 ('source.icl', 'result.pdl')):
                    self.run_tool('--icl', icl, '--pdl', pdl, '--output', 'again.pdl')
                    self.assertEqual(result, (self.directory / 'again.pdl').read_text())

    def test_reserved_output_keeps_minimum_selector_changes(self):
        (self.directory / 'source.icl').write_text(padded("""
ScanRegister a { ScanInSource si; ResetValue 1'b0; }
ScanRegister b { ScanInSource a; ResetValue 1'b0; }
ScanRegister c { ScanInSource b; ResetValue 1'b0; }
ScanRegister t { ScanInSource c; ResetValue 1'b0; }
LogicSignal guarded { t & ~(a | (b & c)); }
DataOutPort observed { Source guarded; }
ScanMux route SelectedBy guarded { 1'b0: t; 1'b1: si; }
ScanOutPort so { Source route; }
"""))
        (self.directory / 'source.pdl').write_text("""iPDLLevel 1
iReset; iTake observed; iWrite observed 0; iApply
iState b 0bx; iState c 0bx; iWrite t 1; iApply
""")
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
        result = (self.directory / 'result.pdl').read_text()
        # Holding the output low needs a=1 or both b=c=1. Only a=1
        # minimizes changes from the stored fills while updating t.
        self.assertCountEqual([line for line in result.split('iState c')[-1].splitlines()
                               if line.startswith('iWrite ')],
                              ['iWrite a 0b1', 'iWrite b 0b0', 'iWrite c 0b0', 'iWrite t 0b1'])

    def test_sparse_merge_preserves_closed_gate_and_wait_boundary(self):
        for count in (64, 704):
            with self.subTest(count=count):
                self.check_sparse_merge(count)

    def test_competing_sparse_merge(self):
        for count, routes, held in (
                (1024, ((0, 2), (1,)), 1023),  # Equal write counts, prefer gate0 low.
                (1024, ((0, 2), (1, 2)), 1023),  # One shared write beats two.
                (64, ((0, 2), (1, 2)), 2),
                (64, ((0, 1), (0, 2)), 63)):
            with self.subTest(count=count, routes=routes, held=held):
                self.check_sparse_merge(count, routes, held)

    def test_overlapping_sparse_merge(self):
        triangle = ((0, 1), (1, 2), (2, 0))
        for count, routes, held in (
                (64, triangle, 63),
                (64, triangle, 2),
                (64, triangle + ((2, 3), (3, 4), (4, 2)), 63),
                (64, ((0, 1, 2), (0, 3), (1, 3), (2, 3)), 63),
                (64, tuple((i, i + 4) for i in range(4)), 63),
                (64, tuple((i, i + 6) for i in range(5)), 63),
                (64, tuple((i, (i + 1) % 7) for i in range(7)), 63),
                (1024, triangle + ((3, 4), (4, 5), (5, 3)), 1023)):
            with self.subTest(count=count, routes=routes, held=held):
                self.check_sparse_merge(count, routes, held)

    def test_sparse_prerequisites_through_eight_writes(self):
        for count, routes in (
                # Picking gate2 first needs three choices where gates 0 and 1 suffice.
                (64, ((0, 2), (0, 4), (1, 2), (1, 3), (5,), (6,), (7,))),
                (64, tuple((i, (i + 1) % 15) for i in range(15))),
                (64, tuple((i, i + 8) for i in range(8))),
                (1024, tuple((i, i + 5) for i in range(5))),
                (1024, tuple((i, (i + 1) % 11) for i in range(11))),
                (1024, tuple((base + i, base + (i + 1) % 3)
                             for base in range(0, 12, 3) for i in range(3)))):
            with self.subTest(count=count, routes=routes):
                self.check_sparse_merge(count, routes)

    def test_sparse_greedy_eight_adjacent_pairs(self):
        self.check_sparse_merge(1024, tuple((2 * i, 2 * i + 1) for i in range(8)))

    def test_sparse_eight_triangles(self):
        routes = tuple((base + i, base + (i + 1) % 3)
                       for base in range(0, 24, 3) for i in range(3))
        # Each triangle needs two gates. Keep the earliest name low.
        groups = [set(range(base, base + 3)) for base in range(0, 24, 3)]
        best = set().union(*(group - {min(group, key=lambda i: f'gate{i}')}
                             for group in groups))
        self.assertEqual(len(best), 16)
        for count in (64, 1024):
            with self.subTest(count=count):
                result = self.run_sparse_merge(count, routes, count - 1)
                self.check_sparse_result(result, count, routes, count - 1, best)

    def test_sparse_three_write_groups(self):
        def clique(base):
            return tuple(itertools.combinations(range(base, base + 4), 2))

        shared = clique(0) + clique(3)
        for routes, held, writes in ((clique(0), 63, 3),
                                     (clique(0) + clique(4), 63, 6),
                                     (shared, 63, 5), (shared, 3, 6)):
            with self.subTest(routes=routes, held=held):
                self.assertEqual(len(self.check_sparse_merge(64, routes, held)), writes)

        # Two closed gates would leave their pair uncovered. Keep the
        # earliest name in each clique low, including gate10 before gate8.
        bases = range(0, 20, 4)
        routes = tuple(edge for base in bases for edge in clique(base))
        best = {i for base in bases
                for i in sorted(range(base, base + 4), key=lambda j: f'gate{j}')[1:]}
        self.assertEqual(len(best), 15)
        for count in (64, 1024):
            with self.subTest(count=count):
                result = self.run_sparse_merge(count, routes, count - 1)
                self.check_sparse_result(result, count, routes, count - 1, best)

    def test_sparse_three_group_conflict(self):
        def conflict(base):
            pairs = tuple((i, i + 1) for i in range(base, base + 6, 2))
            return pairs + tuple(itertools.product(*pairs))

        routes = conflict(0)
        self.assertEqual(self.check_sparse_merge(64, routes, 63), {1, 3, 4, 5})
        self.assertEqual(self.check_sparse_merge(64, routes, 5), {1, 2, 3, 4})

        # One closed gate per pair would miss their triple. Leave the
        # earliest two names from distinct pairs closed in each copy.
        for count, copies in ((64, 4), (1024, 4), (1024, 5)):
            with self.subTest(count=count, copies=copies):
                bases = range(0, 6 * copies, 6)
                routes = tuple(route for base in bases for route in conflict(base))
                best = set(range(6 * copies))
                for base in bases:
                    first = [min(pair, key=lambda i: f'gate{i}') for pair in conflict(base)[:3]]
                    best.difference_update(sorted(first, key=lambda i: f'gate{i}')[:2])
                self.assertEqual(len(best), 4 * copies)
                result = self.run_sparse_merge(count, routes, count - 1)
                self.check_sparse_result(result, count, routes, count - 1, best)
                first = result.split('iApply\n')[0].splitlines()
                gates = [line.split()[1] for line in first if line.startswith('iWrite ')]
                self.assertEqual(gates, sorted(gates))
                self.check_flat_sparse_replay(result)

    def test_sparse_cycle_cover(self):
        for count, length, held in ((1024, 33, 1023), (1024, 63, 1023),
                                    (1024, 37, 5), (128, 64, 127)):
            with self.subTest(length=length, held=held):
                routes = tuple((i, (i + 1) % length) for i in range(length))
                # Each gate covers two edges. A minimum cover alternates
                # except for one adjacent open pair on an odd cycle.
                order = sorted(range(length), key=lambda i: f'gate{i}')
                covers = ({(start + offset) % length for offset in range(0, length, 2)}
                          for start in range(length))
                best = min((s for s in covers if held not in s),
                           key=lambda s: [i in s for i in order])
                result = self.run_sparse_merge(count, routes, held)
                self.check_sparse_result(result, count, routes, held, best)
                self.check_flat_sparse_replay(result)

    def test_sparse_cover_repair_and_fallback(self):
        # Greedy picks gate2 first and needs three writes. Two suffice.
        routes = ((0, 2), (1, 2), (0, 3), (1, 4))
        self.assertEqual(self.check_sparse_merge(64, routes, 63), {0, 1})
        self.assertEqual(self.check_sparse_merge(128, ((0, 1),) * 65), {1})

        # Covering the first row with just one gate cannot open an AND.
        routes = ((0, 1), (2, 3))
        result = self.run_sparse_merge(64, routes, 63, conjunctions={0})
        self.check_sparse_result(result, 64, routes, 63, {0, 1, 3})
        self.check_flat_sparse_replay(result)

    def test_sparse_one_hot_padding_depends_on_narrow_enable(self):
        # A narrow contributor can invalidate even the upper bit of the
        # group. Opening gate0 disables that contributor and exposes both
        # targets. Changing gate1 as well would be redundant.
        source = """Module WidePort {
 DataOutPort q[1:0] { Source 2'b10; Enable 1'b1; }
}
Module NarrowPort {
 DataInPort en;
 DataOutPort q { Source 1'b0; Enable en; }
}
""" + self.wider_tree(64).replace('ScanMux path1 SelectedBy gate1', """
 Instance wide Of WidePort;
 Instance narrow Of NarrowPort { InputPort en = ~gate0; }
 OneHotDataGroup group[1:0] { Port wide.q; Port narrow.q; }
 LogicSignal select1 { gate1 | group[1]; }
 ScanMux path1 SelectedBy gate0 { 1'b0: gate1; 1'b1: inner; }
 ScanMux inner SelectedBy select1""")
        (self.directory / 'source.icl').write_text(source)
        (self.directory / 'source.pdl').write_text(
            'iReset\niWrite target0 0xa5\niWrite target1 0x5a\niApply\n')
        result = self.replay_sparse()
        first, tail = result.split('iApply\n', 1)
        self.assertEqual(re.findall(r'iWrite (gate\d+) 0b1\n', first), ['gate0'])
        self.assertIn('iWrite target0 0b10100101\n', tail)
        self.assertIn('iWrite target1 0b01011010\n', tail)
        self.check_flat_sparse_replay(result)

    def test_sparse_prerequisites_through_sixteen_writes(self):
        for count, routes in (
                (64, ((0, 1), (2, 3), (0, 2))),  # Gates 1 and 3 miss the last route.
                (64, tuple((i,) for i in range(9))),
                (64, tuple((i, i + 16) for i in range(16))),
                (64, tuple((i,) for i in range(17))),  # Outside the proof budget.
                (1024, tuple((i,) for i in range(9))),
                (1024, tuple((i, i + 9) for i in range(9))),
                (1024, tuple((i + 10, i + 20, i + 30) for i in range(8))),
                (1024, tuple((i, (i + 1) % 17) for i in range(17))),
                (1024, tuple((base + i, base + (i + 1) % 3)
                             for base in range(0, 15, 3) for i in range(3)))):
            with self.subTest(count=count, routes=routes):
                self.check_sparse_merge(count, routes)

    def test_sparse_merge_after_ownership_change(self):
        for count in (64, 1024):
            with self.subTest(count=count):
                self.check_sparse_ownership_change(count)

    def test_sparse_repeated_ownership_change(self):
        self.check_sparse_ownership_change(64, repeat=True)

    def check_sparse_ownership_change(self, count, repeat=False):
        routes = tuple((2 * i, 2 * i + 1) for i in range(8))
        held = count - 1
        changes = [(1, 5), (0, 7)] if repeat else [(1, 5)]
        extra = ''.join(f"""iWrite gate{gate} 0; iApply
iTake gate{gate}; iState gate{gate} 0
iRunLoop {wait} -tck
iMerge -begin; iCall high; iCall low; iMerge -end
iRelease gate{gate}
""" for gate, wait in changes)
        result = self.run_sparse_merge(count, routes, held, extra)
        frames = re.split(r'iApply(?: -together)?\n', result)[:-1]
        together = 'iApply -together'
        merge = ['iApply', together, 'iRunLoop 2 -tck', together]
        events = merge.copy()
        self.assertIn(f'iState gate{held} 0b0\n', frames[0])
        odd = set(range(1, 16, 2))
        closed = odd - {1}
        picks = [odd] * 3
        for gate, wait in changes:
            events += ['iApply', f'iRunLoop {wait} -tck'] + merge
            picks += [closed] + [closed | {1 - gate}] * 3
            self.assertIn(f'iState gate{gate} 0b0\n', frames[len(picks) - 3])
        self.assertEqual(re.findall(r'^i(?:Apply|RunLoop).*$', result, re.M), events)
        self.assertEqual(len(frames), len(picks))
        previous = set()
        for index, (frame, opened) in enumerate(zip(frames, picks)):
            loads = [f'iWrite gate{i} 0b{int(i in opened)}' for i in range(count)]
            visible = {i for i, route in enumerate(routes) if previous.intersection(route)}
            visible.update(i for i in previous if i >= len(routes))
            data = {0: 0xa5, 7: 0x5a if index >= 2 else 0}
            loads.extend(f'iWrite target{i} 0b{data.get(i, 0):08b}' for i in visible)
            self.assertCountEqual([line for line in frame.splitlines()
                                   if line.startswith('iWrite ')], loads)
            previous = opened

    def test_sparse_blocked_ownership_preserves_output_with_pending_read(self):
        self.run_sparse_merge(64, ((0, 1), (2, 3)), 63)
        pdl = self.directory / 'source.pdl'
        with pdl.open('a') as source:
            source.write("""iWrite gate1 0; iApply
iTake gate0; iState gate0 0
iTake gate1; iState gate1 0
iRead target0 0xa5
iWrite pair[15:8] 0xa5
iApply -together
""")
        self.check_blocked_read('reserved gate0 = 0', 'reserved gate1 = 0', 'iRead target0')

    def check_blocked_read(self, *details):
        output = self.directory / 'result.pdl'
        output.write_bytes(b'previous artifact\n')
        failure = subprocess.run(
            [str(BIN), '--icl', 'source.icl', '--pdl', 'source.pdl',
             '--output', output.name],
            cwd=self.directory, capture_output=True, text=True, timeout=60,
        )
        diagnostic = failure.stdout + failure.stderr
        self.assertEqual(failure.returncode, 2, diagnostic)
        for detail in details:
            self.assertIn(detail, diagnostic)
        self.assertEqual(output.read_bytes(), b'previous artifact\n')

    def run_sparse_merge(self, count, routes, held, extra='', *, conjunctions=()):
        model = self.wider_tree(count).rsplit('}', 1)[0]
        for i, route in enumerate(routes):
            if route == (i,):
                continue
            operator = ' & ' if i in conjunctions else ' | '
            enable = operator.join(f'gate{j}' for j in route)
            model = model.replace(f'ScanMux path{i} SelectedBy gate{i}',
                                  f'LogicSignal enable{i} {{ {enable}; }}\n'
                                  f' ScanMux path{i} SelectedBy enable{i}')
        width = 8 * len(routes)
        targets = ', '.join(f'target{i}' for i in range(len(routes)))
        (self.directory / 'source.icl').write_text(
            model + f' Alias pair[{width - 1}:0] = {targets} {{ AccessTogether; }}\n}}\n')
        (self.directory / 'source.pdl').write_text("""iPDLLevel 1
iProcsForModule WideDependencies
iProc high {} { iWrite pair[15:8] 0xa5; iApply }
iProc low {} { iRunLoop 2 -tck; iWrite pair[7:0] 0x5a; iApply }
iReset
iTake gate63; iState gate63 0
iMerge -begin; iCall high; iCall low; iMerge -end
iRelease gate63
""".replace("gate63", f"gate{held}").replace("15:8", f"{width - 1}:{width - 8}") + extra)
        return self.replay_sparse()

    def replay_sparse(self, top='WideDependencies'):
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--debug', '--output', 'result.pdl')
        result = (self.directory / 'result.pdl').read_bytes()
        flat = f'debug/{top}.icl'
        self.run_tool('--icl', flat, '--pdl', 'source.pdl', '--debug', '--output', 'flat/result.pdl')
        self.assertEqual(result, (self.directory / 'flat/result.pdl').read_bytes())
        self.assertEqual((self.directory / flat).read_bytes(),
                         (self.directory / 'flat' / flat).read_bytes())
        self.run_tool('--icl', 'source.icl', '--pdl', 'result.pdl', '--output', 'again.pdl')
        self.assertEqual(result, (self.directory / 'again.pdl').read_bytes())
        return result.decode()

    def check_flat_sparse_replay(self, result):
        self.run_tool('--icl', 'debug/WideDependencies.icl', '--pdl', 'result.pdl',
                      '--output', 'flat-replay.pdl')
        self.assertEqual(result.encode(), (self.directory / 'flat-replay.pdl').read_bytes())

    def check_sparse_merge(self, count, routes=((0,), (1,)), held=None):
        held = count - 1 if held is None else held
        result = self.run_sparse_merge(count, routes, held)
        # Disjoint routes each need exactly one available selector. Enumerate
        # their product instead of all subsets of up to 32 selectors.
        controls = set().union(*routes)
        selectors = sorted(controls - {held}, key=lambda i: f'gate{i}')
        if sum(map(len, routes)) == len(controls):
            feasible = map(set, itertools.product(*(set(route) - {held} for route in routes)))
        else:
            candidates = (set(itertools.compress(selectors, bits))
                          for bits in itertools.product((0, 1), repeat=len(selectors)))
            feasible = (s for s in candidates if all(s.intersection(route) for route in routes))
        # Prefer fewer changes, then a zero at the earliest name in a tie.
        best = min(feasible, key=lambda s: (len(s), [i in s for i in selectors]))
        self.check_sparse_result(result, count, routes, held, best)
        return best

    def check_sparse_result(self, result, count, routes, held, best):
        gates = [f'iWrite gate{i} 0b{int(i in best)}' for i in range(count)]
        first, tail = result.split('iApply\n')
        self.assertIn(f'iState gate{held} 0b0\n', first)
        self.assertCountEqual([line for line in first.splitlines() if line.startswith('iWrite ')], gates)
        high, low = tail.split('iRunLoop 2 -tck\n')
        for frame, word in ((high, '00000000'), (low, '01011010')):
            lines = frame.splitlines()
            self.assertEqual(lines[-1], 'iApply -together')
            data = ['10100101'] + ['00000000'] * (len(routes) - 2) + [word]
            loads = [f'iWrite target{i} 0b{value}' for i, value in enumerate(data)]
            loads.extend(f'iWrite target{i} 0b00000000' for i in best if i >= len(routes))
            self.assertCountEqual(lines[:-1], gates + loads)

    def test_sparse_overlap_uses_name_order_and_unsigned_fill(self):
        wide = self.wider_tree(64).split(' ScanOutPort so')[0]
        (self.directory / 'source.pdl').write_text('iReset\niWrite target 0xa5\niApply\n')
        # Keep a low, then prefer changing every low bit of z over bit 32.
        cases = [(width, False) for width in (1, 12, 16, 31, 32)]
        # Either disjoint pair in a four-vertex clique can use one write
        # when the other pair is unrestricted. Three writes are needed.
        cases += [(30, True), (31, True)]
        for (width, four_controls), invert in itertools.product(cases, ('', '~')):
            low = (1 << width) - 1
            reset = ((1 << 32) | low) if invert else 0
            terms = ' & '.join(f'{invert}z[{i}]' for i in range(width))
            extra = ''
            clauses = ''
            upstream = 'b'
            if four_controls:
                extra = "ScanRegister c { ScanInSource b; ResetValue 1'b0; }"
                clauses = " & (pick | c) & (a | c) & (b | c)"
                upstream = 'c'
            route = f"""
ScanRegister z[32:0] {{ ScanInSource path63; ResetValue 33'h{reset:09x}; }}
ScanRegister a {{ ScanInSource z[0]; ResetValue 1'b0; }}
ScanRegister b {{ ScanInSource a; ResetValue 1'b0; }}
{extra}
LogicSignal pick {{ ({terms}) | {invert}z[32]; }}
LogicSignal active {{ (pick | a) & (pick | b) & (a | b){clauses}; }}
ScanRegister target[7:0] {{ ScanInSource {upstream}; ResetValue 8'b0; }}
ScanMux route SelectedBy active {{ 1'b0: {upstream}; 1'b1: target[0]; }}
ScanOutPort so {{ Source route; }}
}}"""
            with self.subTest(width=width, reset=reset, four_controls=four_controls):
                (self.directory / 'source.icl').write_text(wide + route)
                lines = self.replay_sparse().splitlines()
                loads = ['a 0b0', 'b 0b1', f'z 0b{reset ^ low:033b}']
                if four_controls:
                    loads.append('c 0b1')
                for load in loads:
                    self.assertEqual(lines.count('iWrite ' + load), 2)
                self.assertIn('iWrite target 0b10100101', lines)

    def test_selector_tie_uses_unsigned_difference_across_bit_32(self):
        (self.directory / 'source.pdl').write_text('iReset\niWrite target 0xa5\niApply\n')
        # A write to sel is mandatory, but its value is not. Keep the
        # unsigned tie break when the sparse prerequisite probe runs.
        wide = self.wider_tree(64).split(' ScanOutPort so')[0]
        for reset, expected in (('000000000', 1), ('100000001', 1 << 32)):
            route = f'''
ScanRegister sel[32:0] {{ ScanInSource si; ResetValue 33'h{reset}; }}
ScanRegister target[7:0] {{ ScanInSource sel[0]; ResetValue 8'b0; }}
ScanMux route SelectedBy sel[32:0] {{
  33'h000000001: target[0]; 33'h100000000: target[0]; 33'h{reset}: sel[0];
}}
ScanOutPort so {{ Source route; }}
'''
            extended = wide + route.replace('ScanInSource si;', 'ScanInSource path63;') + '}'
            for label, network in (('padded', padded(route)), ('wide', extended)):
                with self.subTest(reset=reset, network=label):
                    (self.directory / 'source.icl').write_text(network)
                    self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl', '--output', 'result.pdl')
                    text = (self.directory / 'result.pdl').read_text()
                    self.assertEqual(text.count(f'iWrite sel 0b{expected:033b}\n'), 2)
                    self.assertIn('iWrite target 0b10100101\n', text)

    def test_tap_select_dependencies(self):
        source = '''Module SelectedLeaf {
 ScanInPort si; SelectPort select; CaptureEnPort capture;
 ShiftEnPort shift; UpdateEnPort update; TCKPort clock;
 ScanRegister value[7:0] { ScanInSource si; ResetValue 8'b0; }
 ScanOutPort so { Source value[0]; }
 ScanInterface client {
  Port si; Port so; Port select; Port capture; Port shift; Port update; Port clock;
 }
}
Module SelectedNetwork {
 ScanInPort si; SelectPort sel; CaptureEnPort capture;
 ShiftEnPort shift; UpdateEnPort update; TCKPort clock;
'''
        for i in range(16):
            previous = f'path{i - 1}' if i else 'si'
            source += f''' ScanRegister gate{i} {{ ScanInSource {previous}; ResetValue 1'b0; }}
 LogicSignal enabled{i} {{ sel & gate{i}; }}
 Instance target{i} Of SelectedLeaf {{
  InputPort si = gate{i}; InputPort select = enabled{i};
  InputPort capture = capture; InputPort shift = shift;
  InputPort update = update; InputPort clock = clock;
 }}
 ScanMux path{i} SelectedBy gate{i} {{ 1'b0: gate{i}; 1'b1: target{i}.so; }}
'''
        source += ''' ScanOutPort so { Source path15; }
 ScanInterface client {
  Port si; Port so; Port sel; Port capture; Port shift; Port update; Port clock;
 }
}
Module SelectedTop {
 Instance core Of SelectedNetwork;
 AccessLink tap Of STD_1149_1_2001 {
  BSDLEntity AccessProbe;
  IJTAG_ON { ScanInterface { core.client; } }
  IJTAG_OFF { ScanInterface { core.client; } }
 }
}
'''
        (self.directory / 'source.icl').write_text(source)
        (self.directory / 'source.pdl').write_text('iReset\n' + ''.join(
            f'iWrite core.target{i}.value 0xa5\n' for i in range(16)) + 'iApply -together\n')
        inputs = ('--icl', 'source.icl', '--bsdl', 'AccessProbe',
                  FIXTURE.parent / 'access_link/simple.bsdl')
        self.run_tool(*inputs, '--pdl', 'source.pdl', '--output', 'result.pdl', '--debug')
        result = (self.directory / 'result.pdl').read_text()
        self.assertEqual(result.count('iApply'), 3)
        self.assertIn('iWrite tap.INSTRUCTION', result.split('iApply')[0])
        self.assertEqual(result.count('iApply -together'), 1)
        for i in range(16):
            self.assertIn(f'iWrite core.target{i}.value 0b10100101\n', result)
            self.assertIn(f'iWrite core.gate{i} 0b1\n', result.split('iApply')[2])
        self.run_tool(*inputs, '--pdl', 'result.pdl', '--output', 'again.pdl')
        self.assertEqual(result, (self.directory / 'again.pdl').read_text())
        self.run_tool('--icl', 'debug/SelectedTop.icl', '--pdl', 'source.pdl',
                      '--output', 'flat.pdl')
        self.assertEqual(result, (self.directory / 'flat.pdl').read_text())
        source_pdl = (self.directory / 'source.pdl').read_text().replace(
            'iReset\n', 'iReset\niTake core.gate0\niState core.gate0 0\niWrite core.gate0 1\n')
        (self.directory / 'source.pdl').write_text(source_pdl)
        self.run_tool(*inputs, '--pdl', 'source.pdl', '--output', 'protected.pdl')
        protected = (self.directory / 'protected.pdl').read_text()
        self.assertEqual(protected.count('iApply'), 3)
        self.assertEqual([line for line in protected.splitlines()
                          if line.startswith('iWrite core.gate0 ')],
                         ['iWrite core.gate0 0b1'] * 2)
        self.run_tool(*inputs, '--pdl', 'protected.pdl', '--output', 'again.pdl')
        self.assertEqual(protected, (self.directory / 'again.pdl').read_text())


if __name__ == '__main__':
    unittest.main()
