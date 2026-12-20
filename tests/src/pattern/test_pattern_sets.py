#!/usr/bin/env python3
"""Tessent pattern-set boundaries and test setup/end ownership."""
import unittest

import test_tap_pdl_replay as tap


class PatternSets(unittest.TestCase):

    def setUp(self):
        tap.TapPdlReplay.setUp(self)
        fixtures = tap.FIXTURE.parent
        self.inputs = ['--icl', fixtures / 'resources/slices.icl', '--bsdl',
                       'AccessProbe', fixtures / 'access_link/simple.bsdl']
        self.procs = self.file('defs.pdl', '''iPDLLevel 1
iProcsForModule SliceTop
iProc lock {} { iTake tap.INSTRUCTION -persistent; iWrite tap.INSTRUCTION 15; iApply }
iProc scoped {} { iTake tap.INSTRUCTION; iWrite tap.INSTRUCTION 15; iApply }
iProc need {v} { iWrite core.target $v; iApply }
iProc free {} { iRelease tap.INSTRUCTION; iCall need 5 }
iProc held_open {} { iTake core.gate -persistent; iWrite core.gate 1; iApply }
iProc observe_open {} { iRead core.target; iApply }
iProc open_gate {} { iWrite core.gate 1; iApply }
''')

    def file(self, name, data):
        path = self.root / name
        path.write_text(data)
        return path

    def run_tool(self, extra, ok=True, output='result.pdl'):
        return tap.TapPdlReplay.run_tool(self, self.procs, output, extra=extra, ok=ok)

    def verify_stil_replay(self, lifecycle):
        stil = self.root / 'result.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        pdl = self.run_tool([*lifecycle, '--debug', *timing])
        reference = stil.read_bytes()
        self.assertIn(b'"TCK" = P;', reference)
        for model in (self.inputs, ('--icl', 'debug/SliceTop.icl')):
            with self.subTest(model=model):
                self.assertEqual(pdl, tap.TapPdlReplay.run_tool(
                    self, self.root / 'result.pdl', 'replayed.pdl',
                    inputs=model, extra=timing))
                self.assertEqual(stil.read_bytes(), reference)
        return pdl, reference

    def test_stil_sets_close_pending_apply_carry_and_restore(self):
        opening = self.file('opening.pdl', 'iWrite core.gate 1\n')
        carry = self.file('carry.pdl', 'iCall need 5\niRunLoop -time 250ns\n')
        reset = self.file('reset.pdl', 'iCall need 3\n')
        flags = ['--pattern_set', 'open', '--pdl', opening,
                 '--pattern_set', 'carry', '--no_initial_ireset',
                 '--network_end_state', 'initial', '--pdl', carry,
                 '--pattern_set', 'reset', '--network_end_state', 'reset',
                 '--pdl', reset]
        pdl, stil = self.verify_stil_replay(flags)
        self.assertEqual(self.run_tool(flags, output='ordinary.pdl'), pdl)
        self.assertEqual(2, pdl.count('iReset\n'))
        opening, carry = pdl.split('pattern set carry', 1)
        carry, reset = carry.split('pattern set reset', 1)
        self.assertIn('iWrite core.gate 0b01\niApply\n', opening)
        self.assertIn('iWrite core.target 0b0101\niApply\n', carry)
        self.assertNotIn('iWrite tap.INSTRUCTION', carry)
        self.assertIn('iWrite core.gate 0b00', reset)
        self.assertEqual(stil.count(b'V { "TCK" = 0; Drives = 000; Returns = X; }'), 2)
        self.assertRegex(stil, rb'Loop 3 \{\s+V \{ "TCK" = 0;')

    def test_repeated_closed_route_meets_budget_and_preserves_payloads(self):
        sources = {value: self.file(f'write-{value}.pdl',
                                    f'iWrite core.target {value}\niApply\niRunLoop -time 250ns\n')
                   for value in (5, 9)}
        payloads = [5] * 12 + [9] + [5] * 11
        flags = []
        for index, value in enumerate(payloads):
            flags.extend(('--pattern_set', f'repeat_{index}',
                          '--network_end_state', 'initial', '--pdl', sources[value]))
        stil = self.root / 'result.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        output = tap.TapPdlReplay.run_tool(
            self, self.procs, extra=(*flags, *timing, '--debug'), timeout=12)
        expected_stil = stil.read_bytes()
        self.assertEqual([f'iWrite core.target 0b{value:04b}' for value in payloads],
                         [line for line in output.splitlines()
                          if line.startswith('iWrite core.target ')])
        self.assertEqual(expected_stil.count(b'Loop 3 {'), len(payloads))
        self.assertEqual(output, tap.TapPdlReplay.run_tool(
            self, self.root / 'result.pdl', 'replayed.pdl',
            inputs=('--icl', 'debug/SliceTop.icl'), extra=timing))
        self.assertEqual(stil.read_bytes(), expected_stil)
        held = self.file('held.pdl', 'iTake core.gate -persistent\n'
                                     'iWrite core.gate 0\niApply\n'
                                     'iWrite core.target 5\niApply\n')
        self.assertIn('reserved core.gate', self.run_tool(
            [*flags[:12], '--pattern_set', 'held',
             '--network_end_state', 'initial', '--pdl', held, *timing], ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), output)
        self.assertEqual(stil.read_bytes(), expected_stil)

    def test_learned_data_control_changes_repeated_route(self):
        fixture = self.inputs[1].read_text()
        fixture = ('Module Driver { DataInPort d; }\n' + fixture).replace(
            "ResetValue 2'b00;", "ResetValue 2'b10; DefaultLoadValue 2'b10;")
        fixture = fixture.replace(
            '  Alias high',
            '  Instance driver Of Driver { InputPort d = gate[1]; }\n  Alias high')
        model = self.file('control.icl', fixture)
        access = 'iReset\niWrite core.target 5\niApply\n'
        source = self.file('control.pdl', 'iProcsForModule SliceTop\n' + access * 2 +
                           'iWrite core.driver.d 1\niApply\n' + access * 2)
        output = tap.TapPdlReplay.run_tool(
            self, source, inputs=('--icl', model, *self.inputs[2:]))
        route_loads = [next(line for line in group.splitlines()
                            if line.startswith('iWrite core.gate '))
                       for group in output.split('iReset\n')[1:]]
        self.assertEqual(route_loads, ['iWrite core.gate 0b11'] * 2 +
                         ['iWrite core.gate 0b01'] * 2)

    def test_stil_registered_setup_and_end_restore_route(self):
        flags = ['--test_setup_icall', 'held_open',
                 '--test_setup_network_end_state', 'keep',
                 '--test_end_icall', 'observe_open']
        pdl, _ = self.verify_stil_replay(flags)
        read = pdl.index('iRead core.target')
        self.assertIn('iWrite core.gate 0b01', pdl[:read])
        self.assertIn('iWrite core.gate 0b00', pdl[read:])
        self.assertEqual(self.run_tool(flags, output='ordinary.pdl'), pdl)

    def test_stil_merge_uses_one_set_and_preserves_previous_outputs_on_failure(self):
        first = self.file('merge-first.pdl', 'iMerge -begin; iCall open_gate\n')
        second = self.file('merge-second.pdl', 'iCall need 5; iMerge -end\n')
        flags = ['--pattern_set', 'merged', '--pdl', first]
        pdl, stil = self.verify_stil_replay(flags + ['--pdl', second])
        self.assertIn('iWrite core.target 0b0101', pdl)
        options = ['--stil', self.root / 'result.stil',
                   '--stil_timing', '100', '25', '75', '20']
        self.assertIn('unclosed iMerge', self.run_tool(
            flags + ['--pattern_set', 'next', '--no_initial_ireset',
                     '--pdl', second, *options], ok=False))
        lock = self.file('lock.pdl', 'iCall lock\n')
        need = self.file('need.pdl', 'iCall need 5\n')
        self.assertIn('reserved tap.INSTRUCTION', self.run_tool(
            ['--pattern_set', 'lock', '--pdl', lock, '--pattern_set', 'need',
             '--no_initial_ireset', '--pdl', need, *options], ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), pdl)
        self.assertEqual((self.root / 'result.stil').read_bytes(), stil)

    def test_pending_close_carry_and_default_reset(self):
        lock = self.file('first.pdl', 'iTake tap.INSTRUCTION -persistent\niWrite tap.INSTRUCTION 15\n')
        need = self.file('second.pdl', 'iCall need 5\n')
        flags = ['--pattern_set', 'first', '--pdl', lock, '--pattern_set', 'second']
        self.assertIn('reserved tap.INSTRUCTION', self.run_tool(
            flags + ['--no_initial_ireset', '--pdl', need], ok=False))
        output = self.run_tool(flags + ['--pdl', need, '--only_release_local_reset', 'portable.pdl'])
        self.assertEqual(output.count('iReset\n'), 2)
        self.assertIn('iWrite core.target 0b0101', output)
        self.assertEqual(output, self.run_tool(['--pdl', self.root / 'portable.pdl'], output='again.pdl'))
        self.assertIn('duplicate pattern set', self.run_tool(flags[:4] + ['--pattern_set', 'first'], ok=False))

    def test_top_level_and_procedure_takes_across_sets(self):
        need = self.file('next.pdl', 'iCall need 5\n')
        for name, start, blocked in [
                ('plain', 'iTake tap.INSTRUCTION; iWrite tap.INSTRUCTION 15; iApply', True),
                ('scoped', 'iCall scoped', False)]:
            first = self.file(name + '.pdl', start + '\n')
            result = self.run_tool(['--pattern_set', 'first', '--pdl', first,
                                    '--pattern_set', 'second', '--no_initial_ireset',
                                    '--pdl', need], ok=not blocked)
            self.assertIn('reserved tap.INSTRUCTION' if blocked else 'iWrite core.target 0b0101', result)

    def test_merge_stays_within_one_set(self):
        first = self.file('begin.pdl', 'iMerge -begin; iCall open_gate\n')
        second = self.file('end.pdl', 'iCall need 5; iMerge -end\n')
        flags = ['--pattern_set', 'first', '--pdl', first]
        self.assertIn('unclosed iMerge', self.run_tool(
            flags + ['--pattern_set', 'second', '--no_initial_ireset', '--pdl', second], ok=False))
        self.assertIn('iWrite core.target 0b0101', self.run_tool(flags + ['--pdl', second]))

    def test_carried_initial_configuration(self):
        opened = self.file('open.pdl', 'iCall open_gate\n')
        access = self.file('access.pdl', 'iCall need 5\n')
        for mode, expected in [('initial', '0b01'), ('reset', '0b00')]:
            result = self.run_tool(['--pattern_set', 'opening', '--pdl', opened,
                                    '--pattern_set', 'access', '--no_initial_ireset',
                                    '--network_end_state', mode, '--pdl', access])
            writes = [line.split()[-1] for line in result.splitlines()
                      if line.startswith('iWrite core.gate ')]
            self.assertEqual(writes[-1], expected)
            second = result.split('pattern set access', 1)[1]
            self.assertEqual('iWrite tap.INSTRUCTION 0b0010' in second, mode == 'reset')
            self.assertIn('iWrite core.target 0b0101', second)

    def test_registered_calls_use_real_ownership(self):
        def flags(start, end):
            return ['--test_setup_icall', start, '--test_setup_network_end_state', 'keep',
                    '--test_end_icall', *end, '--test_end_network_end_state', 'keep']
        self.assertIn('reserved tap.INSTRUCTION', self.run_tool(flags('lock', ['need', '5']), ok=False))
        for start, end in [('scoped', ['need', '5']), ('lock', ['free'])]:
            self.assertIn('iWrite core.target 0b0101', self.run_tool(flags(start, end)))

    def test_end_restores_route_after_held_setup(self):
        result = self.run_tool(['--test_setup_icall', 'held_open',
                                '--test_setup_network_end_state', 'keep',
                                '--test_end_icall', 'observe_open'])
        read = result.index('iRead core.target')
        self.assertIn('iWrite core.gate 0b01', result[:read])
        self.assertIn('iWrite core.gate 0b00', result[read:])

    def test_cleanup_restores_route_and_preserves_payload(self):
        first = self.file('open.pdl', 'iCall need 5\n')
        for setting in ('initial', 'reset'):
            result = self.run_tool(['--pattern_set', 'demo', '--network_end_state', setting,
                                    '--pdl', first])
            gate_writes = [line for line in result.splitlines() if line.startswith('iWrite core.gate ')]
            self.assertEqual(gate_writes[-1], 'iWrite core.gate 0b00')
            self.assertIn('iWrite core.target 0b0101', result)
            self.assertEqual(result.count('iReset\n'), 1)
            self.assertNotIn('iWrite core.target 0b0000', result)
        for mode, wanted in [('keep', False), ('reset', False), ('reset_all', True)]:
            result = self.run_tool(['--test_setup_icall', 'open_gate',
                                    '--test_setup_network_end_state', mode])
            self.assertEqual('iWrite core.gate 0b00' in result, wanted)


if __name__ == '__main__':
    unittest.main()
