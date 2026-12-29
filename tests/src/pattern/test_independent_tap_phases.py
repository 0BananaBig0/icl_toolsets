#!/usr/bin/env python3
"""Different TAP instruction/data phases retain a shared update cycle."""
import unittest
import time
import hashlib
import json

import test_multiple_tap_scheduling as helpers


class IndependentTapPhases(unittest.TestCase):
    setUp = helpers.MultipleTaps.setUp
    prepare = helpers.MultipleTaps.prepare
    replay = helpers.MultipleTaps.replay
    run_tool = helpers.MultipleTaps.run_tool

    def test_different_taps_write_instruction_and_data_together(self):
        text = self.replay(
            'iReset; iWrite tap1.INSTRUCTION 3; iApply; '
            'iWrite tap0.INSTRUCTION 3; iWrite c1.value 85; iApply -together; '
            'iRead c1.value 85; iApply;\n')
        self.assertIn('iApply -together', text)
        self.assertIn('iWrite tap0.INSTRUCTION 0b0011', text)
        self.assertIn('iWrite c1.value 0b1010101', text)

    def test_write_only_mixed_group_keeps_unrequested_ir_capture(self):
        source, models = helpers.network((4, 4, 4), (4, 4, 4))
        body = ('iReset; iWrite tap1.INSTRUCTION 3; iApply; '
                'iWrite tap0.INSTRUCTION 3; iWrite c1.value 5; iApply -together;\n')
        for shared in (False, True):
            for modeled in (False, True):
                with self.subTest(shared=shared, modeled=modeled):
                    text = self.replay_source(
                        source, models.replace('TMS2', 'TMS0') if shared else models,
                        3, body, extra=('--model_readback',) if modeled else ())
                    self.assertEqual(text.count('iApply'), 2)
                    final = text.split('iApply')[-2]
                    self.assertIn('iWrite tap2.INSTRUCTION 0b0010\n', final)
                    self.assertIn('iRead tap2.INSTRUCTION 0b0001\n', final)
                    self.assertIn('iWrite tap0.INSTRUCTION 0b0011\n', final)
                    self.assertIn('iWrite c1.value 0b0101\n', final)
                    self.assertTrue(text.endswith('iApply -together\n'))

    def replay_source(self, source, models, count, body, extra=()):
        pdl = self.prepare(source, models, count, body)
        output = self.run_tool(pdl, extra=('--debug', *extra))
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                              extra=extra))
        flat = self.root / 'debug/MultiTapTop.icl'
        canonical = flat.read_bytes()
        (self.root / 'flat').mkdir(exist_ok=True)
        self.assertEqual(output, self.run_tool(pdl, 'flat/result.pdl', inputs=['--icl', flat],
                                              extra=('--debug', *extra)))
        self.assertEqual(canonical, (self.root / 'flat/debug/MultiTapTop.icl').read_bytes())
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'flat-replay.pdl',
                                              inputs=['--icl', 'debug/MultiTapTop.icl'],
                                              extra=extra))
        return output

    def test_hidden_hold_during_peer_ir(self):
        source, models = helpers.hidden_network(3)
        text = self.replay_source(source, models, 2,
            'iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
            'iWrite c0.gate 2; iWrite c1.value 4; iApply -together; '
            'iTake c0.value; iState c0.value 11; iWrite c0.gate 0; '
            'iWrite tap1.INSTRUCTION 4; iRead tap1.INSTRUCTION 9; iApply -together; '
            'iRelease c0.value;\n')
        self.assertEqual(text.count('iRead tap1.INSTRUCTION 0b1001'), 1)
        self.assertIn('iWrite c0.gate 0b00\niWrite tap1.INSTRUCTION 0b0100\n', text)
        self.assertTrue(text.endswith('iApply -together\niRelease c0.value\n'))

    def test_repeated_mixed_groups(self):
        for count in (2, 4, 16, 32):
            with self.subTest(count=count):
                widths = (4,) * count
                source, models = helpers.network(widths, widths)
                source = source.replace('ScanInSource si; ResetValue 0;',
                                        'ScanInSource si; CaptureSource value; ResetValue 0;')
                even, odd = range(0, count, 2), range(1, count, 2)
                setup = ''.join(f'iWrite tap{i}.INSTRUCTION 3; ' for i in odd)
                ir = ''.join(f'iWrite tap{i}.INSTRUCTION 3; ' for i in even)
                body = 'iPDLLevel 1; iReset; ' + setup + 'iApply; '
                for value in (5, 10):
                    body += ir + ''.join(f'iWrite c{i}.value {value}; ' for i in odd)
                    body += 'iApply -together; '
                body += ''.join(f'iRead c{i}.value 10; ' for i in odd) + 'iApply; '
                body += ''.join(f'iNote c{i}=[iGetReadData c{i}.value -bin]; ' for i in odd)
                body += 'iNote status=[iGetStatus];\n'
                text = self.replay_source(source, models, count, body, ('--model_readback',))
                frames, loads = [], []
                for line in text.split('iReset\n')[1].splitlines():
                    if line.startswith('iApply'):
                        frames.append((line, loads))
                        loads = []
                    else:
                        loads.append(line)
                self.assertEqual([op for op, _ in frames],
                                 ['iApply', 'iApply -together', 'iApply -together', 'iApply'])
                self.assertCountEqual(frames[0][1],
                                      [f'iWrite tap{i}.INSTRUCTION 0b0010' for i in even] +
                                      [f'iWrite tap{i}.INSTRUCTION 0b0011' for i in odd] +
                                      [f'iRead tap{i}.INSTRUCTION 0b0001' for i in even])
                for (_, group), bits in zip(frames[1:3], ('0101', '1010')):
                    self.assertCountEqual(group,
                                          [f'iWrite tap{i}.INSTRUCTION 0b0011' for i in even] +
                                          [f'iWrite c{i}.value 0b{bits}' for i in odd])
                self.assertCountEqual(frames[3][1], [f'iWrite c{i}.value 0b0000' for i in even] +
                                      [f'iWrite c{i}.value 0b1010' for i in odd] +
                                      [f'iRead c{i}.value 0b1010' for i in odd])
                self.assertEqual(loads, [f'iNote c{i}=0b1010' for i in odd] + ['iNote status=0'])
                if count == 2:
                    for separate, reason in (
                            (False, 'shared TAP input requires separate TCK and TDO pins'),
                            (True, 'shared TAP input requires one raw scan per apply')):
                        _, shared = helpers.network(widths, widths, separate_clocks=separate)
                        pdl = self.prepare(source, shared.replace('TDI1', 'TDI0'), count, body)
                        error = self.run_tool(pdl, ok=False, extra=('--model_readback',))
                        self.assertIn(reason, error)
                        self.assertEqual((self.root / 'result.pdl').read_text(), text)

    def selector_network(self, width=4, depth=2, tail=0, reset=None):
        source, models = helpers.network((width, width), (4, 4))
        # Muxes shorten the return path without disabling hidden shifts.
        stages = []
        for i in range(depth):
            incoming = f'gate{i - 1}' if i else 'si'
            stages.append(f' ScanRegister gate{i} {{ ScanInSource {incoming}; ResetValue 0; }}')
        for i in reversed(range(depth)):
            path = 'value[0]' if i == depth - 1 else f'path{i + 1}'
            if i == 0 and tail:
                suffix = '[3:0]' if tail == 4 else ''
                capture = f' CaptureSource tail; ResetValue {reset};' if reset else ''
                stages.append(f' ScanRegister tail{suffix} {{ ScanInSource {path};{capture} }}')
                path = 'tail[0]' if suffix else 'tail'
            stages.append(f" ScanMux path{i} SelectedBy gate{i} {{ 1'b0: gate{i}; 1'b1: {path}; }}")
        source = source.replace('Source value[0];', 'Source path0;').replace(
            'ScanInSource si; ResetValue 0;',
            f'ScanInSource gate{depth - 1}; CaptureSource value; ResetValue 0;')
        return source.replace(' DataOutPort q', '\n'.join(stages) + '\n DataOutPort q'), models

    def check_selector_read(self, width, shared, depth=2, tail=0, reset=None, mismatch=False):
        source, models = self.selector_network(width, depth, tail, reset)
        if shared:
            models = models.replace('TMS1', 'TMS0')
        value = 0xd2a570c3b6148f29 if reset else 10 << (width - 4)
        expected = value ^ ((1 << width) - 1) if mismatch else value
        actual = f'0b{value:0{width}b}'
        body = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; '
                f'iApply; iWrite c1.value {value}; iApply; iRead c1.value {expected}; iApply; '
                'iNote c1=[iGetReadData c1.value -bin]; iNote status=[iGetStatus];\n')
        text = self.replay_source(source, models, 2, body, ('--model_readback',))
        frames = text.split('iApply')
        parked = shared or depth > 4
        self.assertEqual(len(frames) - 1, depth + 3 + parked)
        # After gate0 opens, downstream stages contribute padding.
        instructions = 1 if parked else max(1, depth - 1 - tail)
        self.assertEqual(text.count('iApply -together'), 0 if parked else instructions)
        self.assertEqual(text.count('iRead tap0.INSTRUCTION'), instructions)
        self.assertEqual(text.count('iRead tap1.INSTRUCTION'), int(parked))
        for i in range(1, instructions + 1):
            self.assertIn('iRead tap0.INSTRUCTION 0b0001\n', frames[i])
            if parked:
                self.assertIn('iWrite tap0.INSTRUCTION 0b0010\n', frames[i])
                self.assertIn('iWrite tap1.INSTRUCTION 0b0011\n', frames[i])
                self.assertIn('iRead tap1.INSTRUCTION 0b1001\n', frames[i])
            else:
                self.assertTrue(frames[i + 1].startswith(' -together\n'))
        for i in range(depth):
            gate = f'iWrite c1.gate{i} 0b1\n'
            for frame in frames[i + 1 + parked:-2]:
                self.assertIn(gate, frame)
        if reset:
            self.assertIn("iWrite c1.tail 0b" + reset.split("'b")[1] + '\n', frames[-3])
        self.assertIn(f'iWrite c1.value {actual}\n', frames[-3])
        self.assertNotIn('iRead c1.value', frames[-3])
        self.assertIn(f'iRead c1.value 0b{expected:0{width}b}\n', frames[-2])
        self.assertTrue(text.endswith(f'iNote c1={actual}\niNote status={width if mismatch else 0}\n'))
        for name in ('result.pdl', 'replay.pdl', 'flat/result.pdl', 'flat-replay.pdl'):
            self.assertEqual((self.root / name).read_bytes(), text.encode())

    def test_ungated_selector_read(self):
        for width, shared in ((4, False), (4, True), (32, False), (64, False), (64, True),
                              (65, True), (96, True), (128, False), (128, True)):
            for mismatch in ((False, True) if width in (4, 64) else (False,)):
                with self.subTest(width=width, shared=shared, mismatch=mismatch):
                    self.check_selector_read(width, shared, mismatch=mismatch)

    def test_intermediate_selector_read(self):
        for shared, tail, reset in ((False, 1, None), (True, 1, None), (False, 4, None),
                                    (False, 1, "1'b1"), (False, 4, "4'b1001")):
            with self.subTest(shared=shared, tail=tail, reset=reset):
                self.check_selector_read(64, shared, tail=tail, reset=reset)

    def test_combined_selector_read(self):
        for shared in (False, True):
            for mismatch in (False, True):
                with self.subTest(shared=shared, mismatch=mismatch):
                    self.check_selector_read(64, shared, depth=3, tail=1, mismatch=mismatch)

    def test_deep_selector_without_downstream_padding(self):
        self.check_selector_read(96, False, depth=3)

    def test_greedy_selector_read(self):
        for width, shared, depth, tail in ((128, False, 4, 0), (64, True, 4, 4),
                                           (4, False, 6, 0)):
            for mismatch in (False, True):
                with self.subTest(width=width, mismatch=mismatch):
                    self.check_selector_read(width, shared, depth, tail, mismatch=mismatch)

    def test_wide_selector_frames_with_downstream_storage(self):
        self.check_selector_read(129, True, 4, 4, mismatch=True)

    def test_wide_selector_frames_preserve_capture_across_wait(self):
        source, models = self.selector_network(256, 4)
        value = int('d2a570c3b6148f29' * 4, 16)
        expected = value ^ (2**256 - 1)
        body = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; '
                f'iApply; iWrite c1.value {value}; iApply; iRunLoop 23 -tck; '
                f'iRead c1.value {expected}; iApply; '
                'iNote c1=[iGetReadData c1.value -bin]; iNote status=[iGetStatus]; '
                f'iRead c1.value {value}; iApply; iNote again=[iGetStatus];\n')
        text = self.replay_source(source, models, 2, body, ('--model_readback',))
        before, after = text.split('iRunLoop 23 -tck\n')
        self.assertEqual(before.count('iApply'), 6)
        self.assertEqual(before.count('iApply -together'), 3)
        self.assertEqual(before.count('iRead tap0.INSTRUCTION 0b0001\n'), 3)
        self.assertIn(f'iWrite c1.value 0b{value:0256b}\n', before.split('iApply')[-2])
        self.assertEqual(after.count('iApply'), 2)
        self.assertIn(f'iRead c1.value 0b{expected:0256b}\n', after.split('iApply')[0])
        self.assertIn(f'iNote c1=0b{value:0256b}\niNote status=256\n', after)
        self.assertTrue(after.endswith(f'iRead c1.value 0b{value:0256b}\niApply\niNote again=256\n'))

    def test_greedy_selector_preserves_ordinary_bit(self):
        source, models = self.selector_network()
        # Only after opening gate0 does the path reveal that payload and
        # gate1 are visible together. Rejection must undo that first scan.
        source = source.replace('ScanRegister gate1 { ScanInSource gate0;',
                                'ScanRegister payload { ScanInSource gate0; ResetValue 0; }\n'
                                ' ScanRegister gate1 { ScanInSource payload;')
        body = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; '
                'iWrite tap1.INSTRUCTION 3; iApply; iWrite c1.value 10; iApply; '
                'iRead c1.value 10; iApply; iNote c1=[iGetReadData c1.value -bin]; '
                'iNote status=[iGetStatus];\n')
        text = self.replay_source(source, models, 2, body, ('--model_readback',))
        self.assertEqual(text.count('iApply'), 5)
        self.assertEqual(text.count('iRead tap0.INSTRUCTION 0b0001\n'), 1)
        self.assertIn('iWrite c1.payload 0b0\n', text)
        self.assertNotIn('iWrite c1.payload 0b1\n', text)
        self.assertTrue(text.endswith('iNote c1=0b1010\niNote status=0\n'))

    def test_deep_selector_read(self):
        for depth in (3, 4):
            for shared in (False, True):
                with self.subTest(depth=depth, shared=shared):
                    self.check_selector_read(4, shared, depth=depth)

    def test_selector_wait_preserves_capture(self):
        source, models = self.selector_network()
        for wait, count, shared, expected in (
                ('1 -tck', 1, False, 10), ('1 -tck', 1, False, 5),
                ('2 -tck', 2, False, 10), ('-tck 0x11', 17, True, 5),
                (str(2**64 - 1), 2**64 - 1, False, 5)):
            with self.subTest(wait=wait, shared=shared, expected=expected):
                status = 0 if expected == 10 else 4
                wiring = models.replace('TMS1', 'TMS0') if shared else models
                body = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; '
                        'iWrite tap1.INSTRUCTION 3; iApply; iWrite c1.value 10; iApply; '
                        f'iRunLoop {wait}; iRead c1.value {expected}; iApply; '
                        'iNote c1=[iGetReadData c1.value -bin]; iNote status=[iGetStatus]; '
                        'iRead c1.value 10; iApply; iNote again=[iGetStatus];\n')
                text = self.replay_source(source, wiring, 2, body, ('--model_readback',))
                before, after = text.split(f'iRunLoop {count} -tck\n')
                self.assertEqual(text.count('iRunLoop'), 1)
                self.assertEqual(before.count('iApply'), 5 if shared else 4)
                self.assertEqual(after.count('iApply'), 2)
                peer = ('iRead tap1.INSTRUCTION 0b1001\niApply\n' if shared
                        else 'iApply -together\n')
                self.assertIn('iRead tap0.INSTRUCTION 0b0001\n' + peer, before)
                self.assertTrue(before.endswith('iWrite c1.value 0b1010\niApply\n'))
                self.assertIn(f'iRead c1.value 0b{expected:04b}\n', after.split('iApply')[0])
                self.assertIn(f'iNote c1=0b1010\niNote status={status}\n', after)
                self.assertTrue(after.endswith(f'iRead c1.value 0b1010\niApply\niNote again={status}\n'))

    def test_ungated_selector_fallback(self):
        source, models = self.selector_network()
        write = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; '
                 'iApply; iWrite c1.value 10; iApply; ')
        read = ('iRead c1.value 10; iApply; iNote c1=[iGetReadData c1.value -bin]; '
                'iNote status=[iGetStatus];\n')
        extra = ('--model_readback',)
        held = write.replace('iWrite c1.value', 'iTake c0.gate0; iState c0.gate0 0; iWrite c1.value')
        taken = write.replace('iWrite c1.value', 'iTake c1.value; iWrite c1.value')
        for wiring, body, diagnostic in (
                (models, held + read, 'reserved c0.gate0 = 0'),
                (models, taken + read, 'reachability not proved'),
                (models, write + 'iTake c1.gate0; ' + read, 'reachability not proved'),
                (models.replace('TDI1', 'TDI0'), write + read, 'shared TAP input'),
                (models, write + 'iRunLoop 1 -tck; iRunLoop 1 -tck; ' + read, 'reachability not proved'),
                (models, write + 'iRunLoop 2 -tck; iTake c1.gate0; ' + read, 'reachability not proved'),
                (models, write + 'iRunLoop 0 -tck; ' + read, 'reachability not proved'),
                (models, write + f'iRunLoop {2**64} -tck; ' + read, 'reachability not proved'),
                (models, write, 'reachability not proved')):
            with self.subTest(body=body):
                pdl = self.prepare(source, wiring, 2, body)
                result = self.root / 'result.pdl'
                result.write_bytes(b'prior\n')
                self.assertIn(diagnostic, self.run_tool(pdl, ok=False, extra=extra))
                self.assertEqual(result.read_bytes(), b'prior\n')

    def test_dependent_selector_chain(self):
        source, models = helpers.network((4, 4), (4, 4))
        # Each stage gates both the scan route and the next stage's select.
        ports = """ ResetPort reset { ActivePolarity 0; }
 ScanInPort si; ScanOutPort so { Source path; }
 SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
 UpdateEnPort update; TCKPort clock;
"""
        modules = ['Module Leaf {\n' + ports.replace('Source path;', 'Source value[0];') +
                   ' ScanRegister value[3:0] { ScanInSource si; CaptureSource value; ResetValue 0; }\n}\n']
        for stage, gate, child, target in (('Inner', 'gate1', 'leaf', 'Leaf'),
                                           ('TapCell', 'gate0', 'child', 'Inner')):
            parameter = ' Parameter W = 4;\n' if stage == 'TapCell' else ''
            modules.append(f"""Module {stage} {{
{parameter}{ports} ScanRegister {gate} {{ ScanInSource si; ResetValue 0; }}
 LogicSignal enabled {{ select & {gate}; }}
 Instance {child} Of {target} {{
  InputPort si = {gate}; InputPort select = enabled;
  InputPort capture = capture; InputPort shift = shift;
  InputPort update = update; InputPort clock = clock; InputPort reset = reset;
 }}
 ScanMux path SelectedBy {gate} {{ 1'b0: {gate}; 1'b1: {child}.so; }}
""")
            if stage == 'Inner':
                modules.append('}\n')
        source = ''.join(modules) + source[source.index(' ScanInterface client'):]
        body = ('iPDLLevel 1; iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply; '
                'iWrite c1.child.leaf.value 10; iApply; iRead c1.child.leaf.value 10; iApply; '
                'iNote c1=[iGetReadData c1.child.leaf.value -bin]; iNote status=[iGetStatus];\n')
        text = self.replay_source(source, models, 2, body, ('--model_readback',))
        prepare = ('iWrite c0.gate0 0b0\niWrite c1.gate0 0b1\niApply\n'
                   'iWrite c0.gate0 0b0\niWrite c1.child.gate1 0b1\niWrite c1.gate0 0b1\niApply\n')
        access = ('iWrite c0.gate0 0b0\niWrite c1.child.gate1 0b0\n'
                  'iWrite c1.child.leaf.value 0b1010\niWrite c1.gate0 0b0\n')
        self.assertEqual(text.split('iReset\n')[1],
                         'iWrite tap0.INSTRUCTION 0b0011\niWrite tap1.INSTRUCTION 0b0011\niApply\n' +
                         prepare + access + 'iApply\n' + prepare + access +
                         'iRead c1.child.leaf.value 0b1010\niApply\niNote c1=0b1010\niNote status=0\n')

    def scale(self, independent):
        for count, width in [(2, 8), (2, 32), (2, 64), (2, 256),
                             (4, 8), (8, 8), (16, 8)]:
            with self.subTest(count=count, width=width):
                source, models = helpers.network((width,) * count,
                                                 tuple(4 + i % 3 for i in range(count)))
                source = source.replace('ScanInSource si; ResetValue 0;',
                                        'ScanInSource si; CaptureSource value; ResetValue 0;')
                bits = '10100011' * (width // 8)
                setup = ''.join(f'iWrite tap{i}.INSTRUCTION 3; ' for i in range(1, count, 2))
                ir = ''.join(f'iWrite tap{i}.INSTRUCTION 3; ' for i in range(0, count, 2))
                data = ''.join(f'iWrite c{i}.value 0b{bits}; ' for i in range(1, count, 2))
                reads = ''.join(f'iRead c{i}.value 0; ' for i in range(1, count, 2))
                queries = ''.join(f'iNote c{i}=[iGetReadData c{i}.value -bin]; '
                                  for i in range(1, count, 2))
                body = ('iPDLLevel 1; iReset; ' + setup + 'iApply; ' + ir +
                        ('' if independent else 'iApply; ') + data + 'iApply -together; ' +
                        reads + 'iApply; ' + queries + 'iNote status=[iGetStatus];\n')
                started = time.monotonic()
                text = self.replay_source(source, models, count, body,
                                          extra=('--model_readback',))
                notes = [line[6:] for line in text.splitlines()
                         if line.startswith('iNote ') and 'modeled ' not in line]
                self.assertEqual(notes, [f'c{i}=0b{bits}' for i in range(1, count, 2)] +
                                 [f'status={bits.count("1") * (count // 2)}'])
                print(json.dumps(dict(independent=independent, taps=count, width=width,
                                      input_bytes=len(source) + len(models) + len(body),
                                      four_replays_seconds=time.monotonic() - started,
                                      sha256=hashlib.sha256(text.encode()).hexdigest())),
                      flush=True)

    def test_independent_phase_scale(self):
        self.scale(True)

    def test_common_phase_control_scale(self):
        self.scale(False)

    def test_reverse_orientation_and_explicit_instruction_comparison(self):
        text = self.replay(
            'iReset; iWrite tap0.INSTRUCTION 3; iApply; '
            'iWrite c0.value 9; iWrite tap1.INSTRUCTION 3; '
            'iRead tap1.INSTRUCTION 0bxx001; iApply -together; '
            'iRead c0.value 9; iWrite c1.value 85; iApply;\n')
        self.assertIn('iRead tap1.INSTRUCTION 0bxx001', text)

    def test_access_together_alias_combines_different_taps(self):
        source, models = helpers.network()
        source = source.replace('Module MultiTapTop {',
                                'Module MultiTapTop { Alias pair[10:0] = '
                                'tap0.INSTRUCTION, c1.value {AccessTogether;}')
        text = self.replay_source(
            source, models, 2,
            'iReset; iWrite tap1.INSTRUCTION 3; iApply; '
            'iWrite pair 469; iApply; iRead pair 213; iApply;\n')
        self.assertIn('iWrite c1.value 0b1010101', text)

    def test_distinct_equivalent_clock_roots(self):
        self.replay('iReset; iWrite tap1.INSTRUCTION 3; iApply; '
                    'iWrite tap0.INSTRUCTION 3; iWrite c1.value 85; '
                    'iApply -together;\n', separate_clocks=True)

    def test_four_taps_keep_instruction_and_data_groups_independent(self):
        self.replay(
            'iReset; iWrite tap1.INSTRUCTION 3; iWrite tap3.INSTRUCTION 3; iApply; '
            'iWrite tap0.INSTRUCTION 3; iWrite c1.value 85; '
            'iWrite tap2.INSTRUCTION 3; iWrite c3.value 165; iApply -together; '
            'iRead c1.value 85; iRead c3.value 165; iApply;\n',
            widths=(4, 7, 5, 8), ir_widths=(4, 5, 6, 7))

    def test_live_controls_and_taken_lane_survive_mixed_phases(self):
        self.replay(
            'iReset; iWrite c2.value 21; iApply; iTake c2.value; '
            'iWrite tap1.INSTRUCTION 3; iApply; '
            'iWrite tap0.INSTRUCTION 3; iWrite c1.value 85; iApply -together; '
            'iRead c2.value 21; iApply;\n', widths=(4, 7, 5), ir_widths=(4, 5, 6))
        source, models = helpers.network()
        source = source.replace('ScanInSource si; ResetValue 0;',
                                'ScanInSource si; CaptureSource value; ResetValue 0;')
        source = source.replace('DataOutPort q',
                                'ToCaptureEnPort capture_out {Source capture;} DataOutPort q')
        source = source.replace('InputPort reset = TRST1;',
                                'InputPort reset = TRST1; InputPort capture = c0.capture_out;')
        text = self.replay_source(
            source, models, 2,
            'iPDLLevel 1; iReset; iWrite tap1.INSTRUCTION 3; iApply; '
            'iWrite tap0.INSTRUCTION 3; iWrite c1.value 83; iApply -together; '
            'iRead c1.value 0; iApply; iNote [iGetReadData c1.value -bin]; '
            'iNote [iGetStatus];\n', extra=('--model_readback',))
        self.assertEqual([line[6:] for line in text.splitlines()
                          if line.startswith('iNote ') and 'modeled ' not in line],
                         ['0b1010011', '4'])

    def test_actual_mixed_capture_history_and_status(self):
        source, models = helpers.network()
        source = source.replace('ScanInSource si; ResetValue 0;',
                                'ScanInSource si; CaptureSource value; ResetValue 0;')
        source = source.replace('Module MultiTapTop {',
                                'Module MultiTapTop { Alias pair[10:0] = '
                                'tap0.INSTRUCTION, c1.value {AccessTogether;}')
        text = self.replay_source(
            source, models, 2,
            'iPDLLevel 1; iReset; iWrite tap1.INSTRUCTION 3; iApply; '
            'iWrite pair 467; iApply; iRead pair 0; iApply; '
            'iNote [iGetReadData pair -bin]; '
            'iNote [iGetMiscompares pair -bin]; '
            'iNote [iGetStatus -clear]; iNote [iGetStatus];\n',
            extra=('--model_readback',))
        notes = [line[6:] for line in text.splitlines()
                 if line.startswith('iNote ') and 'modeled ' not in line]
        self.assertEqual(notes, ['0b00011010011', '0b00011010011', '5', '0'])

    def test_absolute_wait_preserves_both_tap_histories(self):
        body = ('iPDLLevel 1; iReset; iWrite c0.value 9; iWrite c1.value 85; iApply; '
                'iTake c1.value; iRead c0.value 0; iRead c1.value 0; iApply; '
                'iRunLoop -time 1.25us; iNote [iGetReadData c0.value -dec]; '
                'iNote [iGetReadData c1.value -dec]; iNote [iGetStatus]; '
                'iRead c1.value 85; iApply; iNote [iGetReadData c1.value -dec]; '
                'iRelease c1.value;\n')
        for separate_clocks in (False, True):
            with self.subTest(separate_clocks=separate_clocks):
                source, models = helpers.network(separate_clocks=separate_clocks)
                source = source.replace('ScanInSource si; ResetValue 0;',
                                        'ScanInSource si; CaptureSource value; ResetValue 0;')
                text = self.replay_source(source, models, 2, body, extra=('--model_readback',))
                notes = [line[6:] for line in text.splitlines()
                         if line.startswith('iNote ') and 'modeled ' not in line]
                self.assertEqual(notes, ['9', '85', '6', '85'])
                self.assertIn('iRunLoop -time 1.25us', text)

    def test_absolute_wait_requires_initialized_taps(self):
        for separate_clocks in (False, True):
            with self.subTest(separate_clocks=separate_clocks):
                source, models = helpers.network(separate_clocks=separate_clocks)
                pdl = self.prepare(source, models, 2, 'iRunLoop -time 1ns;\n')
                output = self.root / 'result.pdl'
                output.write_bytes(b'preserved')
                self.assertIn('initialized TAPs', self.run_tool(pdl, ok=False))
                self.assertEqual(output.read_bytes(), b'preserved')

    def test_absolute_wait_rejects_changing_storage_on_second_tap(self):
        output = self.root / 'result.pdl'
        stil = self.root / 'result.stil'
        output.write_bytes(b'preserved')
        stil.write_bytes(b'preserved STIL')
        for separate_clocks in (False, True):
            source, models = helpers.network((4, 4), separate_clocks=separate_clocks)
            source = source.replace('ScanInSource si; ResetValue 0;',
                                    'ScanInSource si; CaptureSource ~value; ResetValue 0;')
            source = source.replace('InputPort reset = TRST1;',
                                    "InputPort reset = TRST1; InputPort select = 1'b1; "
                                    "InputPort capture = 1'b1; InputPort update = 1'b1; "
                                    "InputPort shift = 1'b0;")
            pdl = self.prepare(source, models, 2, 'iReset; iRunLoop -time 1ns;\n')
            for options in ((), ('--stil', stil, '--stil_timing', '100', '25', '75', '20')):
                with self.subTest(separate_clocks=separate_clocks, options=options):
                    self.assertIn('state-changing TAP idle edge',
                                  self.run_tool(pdl, extra=options, ok=False))
                    self.assertEqual(output.read_bytes(), b'preserved')
                    self.assertEqual(stil.read_bytes(), b'preserved STIL')

    def test_absolute_wait_rejects_coupled_independent_clocks(self):
        source, models = helpers.network((4, 4), separate_clocks=True)
        source = source.replace('ScanInPort si;', 'DataInPort peer[3:0]; ScanInPort si;')
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource peer;')
        source = source.replace('InputPort reset = TRST0;',
                                'InputPort reset = TRST0; InputPort peer = 0;')
        source = source.replace('InputPort reset = TRST1;',
                                'InputPort reset = TRST1; InputPort peer = c0.q;')
        pdl = self.prepare(source, models, 2, 'iReset; iRunLoop -time 250ns;\n')
        output = self.root / 'result.pdl'
        output.write_bytes(b'preserved')
        self.assertIn('isolated TCK domains', self.run_tool(pdl, ok=False))
        self.assertEqual(output.read_bytes(), b'preserved')

    def test_local_reset_rewrite_retains_mixed_update(self):
        source, models = helpers.network()
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite tap1.INSTRUCTION 3; iApply; '
                           'iWrite tap0.INSTRUCTION 3; iWrite c1.value 83; '
                           'iApply -together;\n')
        text = self.run_tool(pdl, extra=('--only_release_local_reset', 'reset.pdl'))
        self.assertEqual(text, self.run_tool(self.root / 'reset.pdl', 'reset-replay.pdl'))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_reset_held_mixed_alias_capture_retains_group(self):
        source, models = helpers.network()
        source = source.replace('InputPort reset = TRST1;', "InputPort reset = 1'b0;")
        source = source.replace('Module MultiTapTop {',
                                'Module MultiTapTop { Alias pair[10:0] = '
                                'tap0.INSTRUCTION, c1.value {AccessTogether;}')
        self.replay_source(source, models, 2,
                           'iReset; iWrite tap1.INSTRUCTION 3; iApply; '
                           'iRead pair 0; iApply;\n')
        text = self.replay_source(source, models, 2,
                                  'iPDLLevel 1; iReset; '
                                  'iWrite tap1.INSTRUCTION 3; iApply; '
                                  'iRead pair 0b0000xxxxxxx; iApply; '
                                  'iNote [iGetReadData pair -bin]; '
                                  'iNote [iGetStatus -clear]; iNote [iGetStatus];\n',
                                  extra=('--model_readback',))
        self.assertEqual([line[6:] for line in text.splitlines()
                          if line.startswith('iNote ') and 'modeled ' not in line],
                         ['0b0001xxxxxxx', '1', '0'])

    def test_implicit_data_owner_setup_for_mixed_group(self):
        for count in (3, 4):
            with self.subTest(count=count):
                request = 'iWrite tap0.INSTRUCTION 3; iWrite c1.value 9; iApply -together;\n'
                widths = (4,) * count
                text = self.replay('iReset; ' + request, widths, widths)
                setup, final, suffix = text.split('iApply')
                self.assertIn('iWrite tap1.INSTRUCTION 0b0100\n', setup)
                self.assertIn('iWrite tap0.INSTRUCTION 0b0011\n', final)
                self.assertIn('iWrite c1.value 0b1001\n', final)
                self.assertEqual(suffix, ' -together\n')
                if count == 4:
                    self.assertIn('iRead tap3.INSTRUCTION 0b1001\n', final)
                    self.assertIn('iWrite tap3.INSTRUCTION 0b0010\n', final)

    def test_reserved_peer_keeps_implicit_setup_and_final_capture(self):
        request = 'iWrite tap0.INSTRUCTION 3; iWrite c1.value 9; iApply -together;\n'
        widths = (4,) * 4
        text = self.replay('iReset; iTake tap3.INSTRUCTION; ' + request, widths, widths)
        self.assertEqual(text, self.replay('iReset; ' + request, widths, widths))

    def test_joint_route_uses_smallest_reaching_opcode(self):
        source, models = helpers.network((4, 4), (4, 4))
        models = models.replace('IJTAG_ON (0011), IJTAG_OFF (0100)',
                                'IJTAG_ON (0110), IJTAG_OFF (0101)')
        # Reset selects IDCODE (2). Lower boundary and ID opcodes miss both cells.
        routes = {5, 6}
        best = min((a, b) for a in range(16) for b in range(16)
                   if a in routes and b in routes)
        text = self.replay_source(source, models, 2,
                                  'iReset; iWrite c0.value 5; iWrite c1.value 9; iApply -together;\n')
        setup, final, suffix = text.split('iApply')
        for lane, opcode in enumerate(best):
            self.assertIn(f'iWrite tap{lane}.INSTRUCTION 0b{opcode:04b}\n', setup)
        self.assertIn('iWrite c0.value 0b0101\n', final)
        self.assertIn('iWrite c1.value 0b1001\n', final)
        self.assertEqual(suffix, ' -together\n')

    def test_implicit_instruction_setup_preserves_pending_capture(self):
        source, models = helpers.network()
        source = source.replace('ScanInSource si; ResetValue 0;',
                                'ScanInSource si; CaptureSource value; ResetValue 0;')
        source = source.replace('DataOutPort q', 'ToSelectPort on {Source select;} DataOutPort q')
        source = source.replace('Module MultiTapTop {',
                                'Module MultiTapTop {Alias pair[10:0] = '
                                'tap0.INSTRUCTION,c1.value {AccessTogether;}')
        source = source.replace(' TRSTPort TRST1;',
                                " TRSTPort TRST1; DataMux prep SelectedBy c1.on "
                                "{1'b0:TRST1;1'b1:1'b0;}")
        source = source.replace('InputPort reset = TRST1;', 'InputPort reset = prep;')
        for expected in ('128', '211', '0bxxxxxxxxxxx'):
            pdl = self.prepare(source, models, 2, 'iReset; iState c1.value 83; '
                               f'iRead pair {expected}; iApply;')
            (self.root / 'result.pdl').write_text('prior output\n')
            self.run_tool(pdl, ok=False, extra=('--model_readback',))
            self.assertEqual((self.root / 'result.pdl').read_text(), 'prior output\n')
        safe = source.replace('InputPort reset = prep;', 'InputPort reset = TRST1;')
        output = self.replay_source(safe, models, 2,
                                   'iReset; iState c1.value 83; iRead pair 128; iApply; '
                                   'iNote actual=[iGetReadData c1.value -bin]; '
                                   'iNote mismatch=[iGetMiscompares pair -bin];',
                                   extra=('--model_readback',))
        self.assertIn('iNote actual=0b1010011', output)
        self.assertIn('iNote mismatch=0b00001010011', output)

    def test_same_tap_simultaneous_ir_and_dr_remains_rejected(self):
        source, models = helpers.network()
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite tap0.INSTRUCTION 3; '
                           'iWrite c0.value 9; iApply -together;\n')
        output = self.root / 'result.pdl'
        output.write_text('preserve previous output\n')
        self.assertIn('IR and DR', self.run_tool(pdl, ok=False))
        self.assertEqual(output.read_text(), 'preserve previous output\n')

    def test_shared_tms_remains_rejected(self):
        source, models = helpers.network(shared_tms=True)
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite tap1.INSTRUCTION 3; iApply; '
                           'iWrite tap0.INSTRUCTION 3; iWrite c1.value 85; '
                           'iApply -together;\n')
        output = self.root / 'result.pdl'
        output.write_text('preserve previous output\n')
        started = time.monotonic()
        self.assertIn('iApply -together', self.run_tool(pdl, ok=False))
        self.assertLess(time.monotonic() - started, 5.0)
        self.assertEqual(output.read_text(), 'preserve previous output\n')


if __name__ == '__main__':
    unittest.main()
