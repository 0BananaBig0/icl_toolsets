#!/usr/bin/env python3
"""Common-phase TAP lanes retain shared state and canonical PDL replay."""
import itertools
import json
import re
import time
import unittest

import test_tap_pdl_replay as helpers


def network(widths=(4, 7), ir_widths=(4, 5), shared_tms=False, separate_clocks=False):
    source = """Module TapCell {
 Parameter W = 4;
 ScanInPort si; ScanOutPort so { Source value[0]; }
 SelectPort select; CaptureEnPort capture; ShiftEnPort shift;
 UpdateEnPort update; TCKPort clock;
 ResetPort reset { ActivePolarity 0; }
 ScanRegister value[$W-1:0] { ScanInSource si; ResetValue 0; }
 DataOutPort q[$W-1:0] { Source value; }
 ScanInterface client {
  Port si; Port so; Port select; Port capture; Port shift; Port update;
  Port clock;
 }
}
Module MultiTapTop {
"""
    template = (helpers.FIXTURE / 'simple.bsdl').read_text()
    models = []
    for lane, (width, ir_width) in enumerate(zip(widths, ir_widths)):
        suffix = str(lane)
        source += f""" TRSTPort TRST{suffix};
 Instance c{lane} Of TapCell {{ Parameter W = {width}; InputPort reset = TRST{suffix}; }}
 AccessLink tap{lane} Of STD_1149_1_2001 {{
  BSDLEntity Probe{lane};
  IJTAG_ON {{ ScanInterface {{ c{lane}.client; }} }}
  IJTAG_OFF {{ ScanInterface {{ c{lane}.client; }} }}
 }}
"""
        model = template.replace('AccessProbe', 'Probe' + suffix)
        if separate_clocks:
            model = model.replace('TCK', 'TCK' + suffix)
        for pin in ('TDI', 'TDO', 'TMS', 'TRST'):
            if pin != 'TMS' or not shared_tms:
                model = model.replace(pin, pin + suffix)
        model = model.replace('entity is 4;', f'entity is {ir_width};')
        model = re.sub(r'\(([01]+)\)',
                       lambda match: '(' + (('1' * ir_width) if set(match[1]) == {'1'}
                                            else match[1].zfill(ir_width)) + ')', model)
        capture = ('1' if lane % 2 else '0') + '0' * (ir_width - 3) + '01'
        model = model.replace('entity is "0001";', f'entity is "{capture}";')
        models.append(model)
    return source + '}\n', '\n'.join(models)


def hidden_network(peer, separate=False):
    source, models = network((4, peer), (4, 4), separate_clocks=separate)
    hidden = source.split('Module MultiTapTop')[0].replace('TapCell', 'HiddenCell')
    hidden = hidden.replace('Source value[0];', 'Source route;')
    hidden = hidden.replace('ScanRegister value[$W-1:0] { ScanInSource si;',
        "ScanRegister gate[1:0] { ScanInSource si; ResetValue 0; }\n"
        " ScanMux route SelectedBy gate[0] { 1'b0: gate[0]; 1'b1: value[0]; }\n"
        " ScanRegister value[$W-1:0] { ScanInSource gate[0];")
    source = hidden + source.replace('c0 Of TapCell', 'c0 Of HiddenCell')
    return source, models


class MultipleTaps(unittest.TestCase):
    setUp = helpers.TapPdlReplay.setUp
    run_tool = helpers.TapPdlReplay.run_tool

    def rotating_taps(self, count):
        source, bsdl = network((4,) * count, (4,) * count, separate_clocks=True)
        outputs = ''.join(f' DataOutPort q{lane}[3:0] {{ Source c{lane}.q; }}'
                          for lane in range(count))
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop {' + outputs)
        source = source.replace('ScanInSource si; ResetValue 0;',
                                "ScanInSource si; CaptureSource value[2:0], value[3]; ResetValue 4'b1000;")
        for lane in range(count):
            source = source.replace(f'InputPort reset = TRST{lane};',
                                    f"InputPort reset = TRST{lane}; InputPort select = 1'b1; "
                                    "InputPort capture = 1'b1; InputPort update = 1'b1; InputPort shift = 1'b0;")
        model, bindings, program = (self.root / name for name in ('rotate.icl', 'board.bsdl', 'wait.pdl'))
        model.write_text(source)
        bindings.write_text(bsdl)
        self.inputs = ['--icl', model]
        for lane in range(count):
            self.inputs += ['--bsdl', f'Probe{lane}', bindings]
        return source, model, program

    def test_active_elapsed_wait_updates_two_independent_taps(self):
        source, model, program = self.rotating_taps(2)
        read = 'iRead q0 0\niRead q1 0\niApply\n'
        notes = 'iNote [iGetReadData q0 -dec]\niNote [iGetReadData q1 -dec]\niNote [iGetStatus]\n'
        prefix = 'iPDLLevel 1\niReset\niState c0.value 8\niState c1.value 2\n' + read + notes
        suffix = notes + read + notes
        modeled = ('--model_readback',)
        program.write_text(prefix + 'iRunLoop 3 -tck\n' + suffix)
        counted = self.run_tool(program, 'counted.pdl', extra=modeled)
        self.assertEqual(re.findall(r'^iNote (\d+)$', counted, re.M), list('822822414'))
        program.write_text(prefix + 'iRunLoop -time 250ns\n' + suffix)
        active = (*modeled, '--active_tck_period', '100')
        self.assertEqual(counted, self.run_tool(program, extra=('--debug', *active)))
        flat = ['--icl', 'debug/MultiTapTop.icl']
        self.assertEqual(counted, self.run_tool(program, 'flat.pdl', inputs=flat, extra=active))
        self.assertEqual(counted, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                               inputs=flat, extra=modeled))

        program.write_text('iPDLLevel 1\niReset\niState c0.value 8\niTake c1.value\n'
                           'iState c1.value 2\niRunLoop -time 400ns\niRelease c1.value\n')
        self.assertIn('reserved resource c1.value', self.run_tool(program, extra=active, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), counted)
        program.write_text('iPDLLevel 1\niRunLoop -time 250ns\n')
        self.assertIn('initialized TAPs', self.run_tool(program, extra=active, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), counted)

        program.write_text(prefix + 'iRunLoop -time 250ns\n' + suffix)
        model.write_text(source.replace('Module MultiTapTop {', 'Module MultiTapTop { TCKPort spare;'))
        self.assertIn('distinct root TCKs', self.run_tool(program, extra=active, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), counted)
        crossed = source.replace('ScanInPort si;', 'DataInPort peer[3:0]; ScanInPort si;')
        crossed = crossed.replace('CaptureSource value[2:0], value[3];', 'CaptureSource peer;')
        crossed = crossed.replace('InputPort reset = TRST0;', 'InputPort reset = TRST0; InputPort peer = 0;')
        crossed = crossed.replace('InputPort reset = TRST1;', 'InputPort reset = TRST1; InputPort peer = c0.q;')
        model.write_text(crossed)
        self.assertIn('isolated TCK domains', self.run_tool(program, extra=active, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), counted)

    def test_active_elapsed_wait_updates_three_independent_taps(self):
        source, model, program = self.rotating_taps(3)
        read = 'iRead q0 0; iRead q1 0; iRead q2 0; iApply\n'
        notes = (''.join(f'iNote [iGetReadData q{lane} -dec]\n' for lane in range(3))
                 + 'iNote [iGetStatus]\n')
        prefix = 'iPDLLevel 1\niReset\niState c0.value 8; iState c1.value 2; iState c2.value 1\n'
        program.write_text(prefix + read + notes + 'iRunLoop -time 250ns\n' + notes + read + notes)
        modeled = ('--model_readback',)
        active = (*modeled, '--active_tck_period', '100')
        output = self.run_tool(program, extra=('--debug', *active))
        self.assertIn('iRunLoop 3 -tck\n', output)
        self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M), list('821382134186'))
        flat = ['--icl', 'debug/MultiTapTop.icl']
        self.assertEqual(output, self.run_tool(program, 'flat.pdl', inputs=flat, extra=active))
        for inputs in (self.inputs, flat):
            self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                                   inputs=inputs, extra=modeled))
        crossed = source.replace('ScanInPort si;', 'DataInPort peer[3:0]; ScanInPort si;')
        crossed = crossed.replace('CaptureSource value[2:0], value[3];', 'CaptureSource peer;')
        for lane, data in ((0, '0'), (1, '0'), (2, 'c1.q')):
            binding = f'InputPort reset = TRST{lane};'
            crossed = crossed.replace(binding, binding + f' InputPort peer = {data};')
        model.write_text(crossed)
        self.assertIn('isolated TCK domains', self.run_tool(program, extra=active, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), output)

    def test_active_elapsed_wait_advances_each_root_at_its_declared_period(self):
        _, _, program = self.rotating_taps(2)
        read = 'iRead q0 0; iRead q1 0; iApply\n'
        notes = ('iNote [iGetReadData q0 -dec]; iNote [iGetReadData q1 -dec]; '
                 'iNote [iGetStatus]\n')
        setup = 'iPDLLevel 1\niReset\niState c0.value 8; iState c1.value 2\n'
        timing = ('--active_tck_period', '100', '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK1')
        flags = ('--model_readback', *timing, '200', '50', '150', '40')
        flat = ['--icl', 'debug/MultiTapTop.icl']
        generated = self.root / 'result.pdl'
        nonharmonic = ('--model_readback', *timing, '140', '35', '105', '20')
        for minimum, expected, options in (
                ('0ns', '822822824', flags),
                ('200ns', '822822244', flags),
                ('250ns', '822822884', flags),
                ('200.000000000001ns', '822822884', flags),
                ('250ns', '822822444', nonharmonic)):
            with self.subTest(minimum=minimum, second_period=options[-4]):
                wait = f'iRunLoop -time {minimum}\n'
                program.write_text(setup + read + notes + wait + notes + read + notes)
                output = self.run_tool(program, extra=('--debug', *options))
                self.assertIn(wait, output)
                self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M), list(expected))
                for pdl, model in ((program, flat), (generated, self.inputs), (generated, flat)):
                    self.assertEqual(output, self.run_tool(pdl, 'replay.pdl', inputs=model,
                                                           extra=options))

        output = generated.read_text()
        reserved = setup.replace('iState c1.value 2', 'iTake c1.value; iState c1.value 2')
        huge_period = ('--model_readback', *timing, '18446744073709551615', '50', '150', '40')
        for invalid, diagnostic, options in (
                (setup + 'iRunLoop -time 1ns\n', 'shared cycle period exceeds 64 bits', huge_period),
                (reserved + 'iRunLoop -time 250ns\niRelease c1.value\n',
                 'reserved resource c1.value', flags)):
            with self.subTest(invalid=invalid):
                program.write_text(invalid)
                self.assertIn(diagnostic, self.run_tool(program, extra=options, ok=False))
                self.assertEqual(generated.read_text(), output)

    def test_callback_endpoint_after_tap_wait(self):
        source, model, program = self.rotating_taps(2)
        model.write_text(source.replace('Module MultiTapTop {', """Module MultiTapTop {
 DataInPort p[3:0]; DataOutPort q[3:0] {Source p;}
 DataRegister command[3:0] {WriteCallBack MultiTapTop store <D>;}"""))
        program.write_text("""iPDLLevel 1
iProcsForModule MultiTapTop
iProc store {value} {iRunLoop 2 -tck; iWrite p $value}
iReset; iState c0.value 8; iWrite command 9; iApply
iRead q 9; iRead q0 2; iApply
iNote [iGetReadData q -dec]; iNote [iGetReadData q0 -dec]; iNote [iGetStatus]
""")
        flags = ('--model_readback',)
        output = self.run_tool(program, extra=('--debug', *flags))
        self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M), ['9', '2', '0'])
        for inputs in (self.inputs, ['--icl', 'debug/MultiTapTop.icl']):
            self.assertEqual(output, self.run_tool(program, 'flat.pdl', inputs=inputs, extra=flags))
            self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                                   inputs=inputs, extra=flags))

    def test_elapsed_data_register(self):
        source, model, program = self.rotating_taps(2)
        source = source.replace('Module TapCell {', """Module TapCell {
 DataRegister saved {WriteDataSource value[0]; WriteEnSource 1'b1; ResetValue 0;}
 DataOutPort obs { Source saved; }""")
        model.write_text(source.replace('Module MultiTapTop {', """Module MultiTapTop {
 DataOutPort s0 { Source c0.obs; } DataOutPort s1 { Source c1.obs; }"""))
        setup = 'iPDLLevel 1\niReset; iState c0.value 8; iState c1.value 2\n'
        initial = "iState c0.saved 0; iState c1.saved 0\n"
        read = 'iRead q0 0; iRead q1 0; iRead s0 0; iRead s1 0; iApply\n'
        notes = ''.join(f'iNote [iGetReadData {name} -dec]\n'
                        for name in ('q0', 'q1', 's0', 's1'))
        active = ('--model_readback', '--active_tck_period', '100')
        unequal = (*active, '--stil_timing', '100', '25', '75', '20',
                   '--stil_clock_timing', 'TCK1', '200', '50', '150', '40')
        wait = 'iRunLoop -time 250ns\n'
        flat = ['--icl', 'debug/MultiTapTop.icl']
        generated = self.root / 'result.pdl'
        for flags, expected in ((active, '4101'), (unequal, '8800')):
            with self.subTest(timing=flags):
                program.write_text(setup + initial + read + wait + notes + read + notes)
                output = self.run_tool(program, extra=('--debug', *flags))
                self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M), list('8200' + expected))
                for pdl, inputs in ((program, flat), (generated, self.inputs), (generated, flat)):
                    self.assertEqual(output, self.run_tool(pdl, 'replay.pdl', inputs=inputs, extra=flags))
                if flags == active:
                    program.write_text(setup + initial + read + 'iRunLoop 3 -tck\n' + notes + read + notes)
                    self.assertEqual(output, self.run_tool(program, 'counted.pdl',
                                                           extra=('--model_readback',)))
                # saved returns to zero but changes on the first update.
                program.write_text(setup + 'iTake c0.saved; iState c0.saved 0\n' + wait +
                                   'iRelease c0.saved\n')
                self.assertIn('reserved resource c0.saved', self.run_tool(program, extra=flags, ok=False))
                self.assertEqual(generated.read_text(), output)

    def test_coincident_data_feedback_preserves_output(self):
        source, model, program = self.rotating_taps(2)
        model.write_text(source.replace('Module TapCell {', """Module TapCell {
 LogicSignal sticky { ~value[0] | saved; }
 DataRegister saved {WriteDataSource sticky; WriteEnSource 1'b1; ResetValue 0;}
 DataOutPort obs { Source saved; }""").replace('Module MultiTapTop {', """Module MultiTapTop {
 DataOutPort s0 { Source c0.obs; } DataOutPort s1 { Source c1.obs; }"""))
        program.write_text("""iPDLLevel 1
iReset
iState c0.value 8; iState c1.value 8
iState c0.saved 0; iState c1.saved 0
iRunLoop -time 100ns
iRead s0 0; iRead s1 0; iApply
iNote [iGetReadData s0 -dec]; iNote [iGetReadData s1 -dec]
""")
        timing = ('--model_readback', '--active_tck_period', '100',
                  '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK1', '100', '50')
        # The first update sees the other lane's old low bit and sets
        # its sticky flag. A grouped update would leave both flags clear.
        for fall, expected in (('80', ['0', '1']), ('70', ['1', '0'])):
            output = self.run_tool(program, extra=(*timing, fall, '40'))
            self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M), expected)
        failure = self.run_tool(program, extra=(*timing, '75', '40'), ok=False)
        self.assertIn('coincident edges at 75 ns', failure)
        self.assertEqual((self.root / 'result.pdl').read_text(), output)

    def test_active_elapsed_wait_bounds_total_pulses_across_roots(self):
        _, _, program = self.rotating_taps(16)
        flags = ('--model_readback', '--active_tck_period', '100',
                 '--stil_timing', '100', '25', '75', '20',
                 '--stil_clock_timing', 'TCK1', '200', '50', '150', '40')
        setup = 'iPDLLevel 1\niReset\n'
        program.write_text(setup + 'iRunLoop -time 26399ns\n')
        output = self.run_tool(program, extra=flags)
        self.assertIn('iRunLoop -time 26399ns\n', output)

        program.write_text(setup + 'iRunLoop -time 26401ns\n')
        self.assertIn('timed TCK idle replay resource limit exceeded',
                      self.run_tool(program, extra=flags, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), output)

    def capture_coupled_taps(self, count, receivers):
        source, model, program = self.rotating_taps(count)
        cell, board = source.split('Module MultiTapTop', 1)
        receiver = (cell.replace('Module TapCell', 'Module ReceiverCell')
                    .replace('ScanInPort si;', 'DataInPort peer[3:0]; ScanInPort si;')
                    .replace('CaptureSource value[2:0], value[3];', 'CaptureSource peer;'))
        for lane in receivers:
            board = (board.replace(f'Instance c{lane} Of TapCell', f'Instance c{lane} Of ReceiverCell')
                     .replace(f'InputPort reset = TRST{lane};',
                              f'InputPort reset = TRST{lane}; InputPort peer = c0.q;'))
        coupled = cell + receiver + 'Module MultiTapTop' + board
        model.write_text(coupled)
        return coupled, model, program

    def test_timed_elapsed_wait_captures_peer_data_in_edge_order(self):
        coupled, model, program = self.capture_coupled_taps(3, (1,))
        setup = 'iPDLLevel 1\niReset\niState c0.value 8; iState c1.value 2\n'
        read = 'iRead q0 0; iRead q1 0; iApply\n'
        notes = ('iNote [iGetReadData q0 -dec]; iNote [iGetReadData q1 -dec]; '
                 'iNote [iGetStatus]\n')
        wait = 'iRunLoop -time 200ns\n'
        program.write_text(setup + read + notes + wait + notes + read + notes)
        timing = ('--model_readback', '--active_tck_period', '100',
                  '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK1')
        flat = ['--icl', 'debug/MultiTapTop.icl']
        generated = self.root / 'result.pdl'
        # TCK0 and the unrelated TCK2 use identical edge times.
        for period, rise, fall, sample, peer in (('200', '25', '150', '20', '8'),
                                                 ('200', '50', '175', '40', '8'),
                                                 ('100', '35', '70', '20', '1'),
                                                 ('100', '85', '95', '40', '2'),
                                                 ('200', '90', '150', '40', '1')):
            flags = (*timing, period, rise, fall, sample)
            output = self.run_tool(program, extra=('--debug', *flags))
            self.assertIn(wait, output)
            self.assertEqual(re.findall(r'^iNote (\d+)$', output, re.M),
                             list(f'8228222{peer}4'), f'{period} ns period, capture at {rise} ns')
            for pdl, inputs in ((program, flat), (generated, self.inputs), (generated, flat)):
                self.assertEqual(output, self.run_tool(pdl, 'replay.pdl', inputs=inputs,
                                                       extra=flags))

        output = generated.read_text()
        for period, fall in (('100', '95'), ('200', '150')):
            self.assertIn('coincident edges at 75 ns', self.run_tool(
                program, extra=(*timing, period, '75', fall, '20'), ok=False))
            self.assertEqual(generated.read_text(), output)

        stil = self.root / 'ordered.stil'
        program.write_text('iPDLLevel 1\niReset\n' + wait)
        physical_output = self.run_tool(program, 'physical.pdl',
                                        extra=(*timing[1:], '200', '25', '150', '20', '--stil', stil))
        waveform = stil.read_text()
        self.assertIn('coincident edges at 75 ns', self.run_tool(
            program, 'physical.pdl', extra=(*timing[1:], '200', '75', '150', '20', '--stil', stil), ok=False))
        self.assertEqual((self.root / 'physical.pdl').read_text(), physical_output)
        self.assertEqual(stil.read_text(), waveform)

        reserved = setup.replace('iState c1.value 2', 'iTake c1.value; iState c1.value 2')
        program.write_text(reserved + wait + 'iRelease c1.value\n')
        self.assertIn('reserved resource c1.value', self.run_tool(program, extra=flags, ok=False))
        self.assertEqual(generated.read_text(), output)

        program.write_text(setup + wait)
        model.write_text(coupled.replace('InputPort peer = c0.q; InputPort select = 1\'b1;',
                                         'InputPort peer = c0.q; InputPort select = c0.q[0];'))
        self.assertIn('isolated TCK domains', self.run_tool(program, extra=flags, ok=False))
        self.assertEqual(generated.read_text(), output)

    def test_timed_elapsed_wait_bounds_coupled_edge_order_replay(self):
        _, _, program = self.capture_coupled_taps(5, range(1, 5))
        wait = 'iRunLoop -time 200ns\n'
        program.write_text('iPDLLevel 1\niReset\n' + wait)
        timing = ('--active_tck_period', '100', '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK1', '200', '25', '150', '20')
        output = self.run_tool(program, extra=timing)
        self.assertIn(wait, output)
        _, _, program = self.capture_coupled_taps(6, range(1, 6))
        program.write_text('iPDLLevel 1\niReset\n' + wait)
        self.assertIn('timed TCK idle replay resource limit exceeded',
                      self.run_tool(program, extra=timing, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), output)

    def test_inserted_controller_ir_and_bypass_without_bsdl(self):
        self.check_controller_scans(untagged=False)

    def test_untagged_controller_scans(self):
        self.check_controller_scans(untagged=True)

    def check_controller_scans(self, untagged):
        corpus = helpers.ROOT / 'tests/cases/pass/tessent/eda'
        for chip, controller, fsm in (('chip', 'fb33604de4d0ce75', 'bf20eb113a8d5606'),
                                      ('cpu', 'b7af6fb4632f65f4', 'd07eb7cc9449614a')):
            top = chip + '_top_rtl1_tessent_tap_main'
            model = corpus / (top + '_' + controller + '.icl')
            if untagged:
                source = re.sub(r'^ *Attribute tessent_.*\n', '', model.read_text(), flags=re.M)
                model = self.root / 'controller.icl'
                model.write_text(re.sub(r'\bbypass\b', 'short_path', re.sub(r'\binstruction\b', 'opcode', source)))
            self.inputs = ['--top_module', top, '--icl', str(model),
                           str(corpus / (top + '_fsm_' + fsm + '.icl'))]
            main = self.root / 'source.pdl'
            main.write_text('iPDLLevel 1\niReset\niScan -ir tap_client 4 -si 15 -so 1\niApply\n'
                            'iScan tap_client 1 -si 1 -so 0\niApply\n'
                            'iNote [iGetReadData tap_client -bin]\n')
            with self.subTest(chip=chip):
                opts = ('--model_readback', '--physical_pdl')
                output = self.run_tool(main, extra=('--debug', *opts))
                self.assertIn('iNote 0b0', output)
                self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl', extra=opts))
                self.assertEqual(output, self.run_tool(main, 'flat.pdl', inputs=['--icl', f'debug/{top}.icl'],
                                                       extra=opts))
                wrapper = self.root / 'wrapper.icl'
                wrapper.write_text(f"""Module Socket {{
  TCKPort ck; TMSPort ms; TRSTPort rst; ScanInPort si;
  ScanOutPort so {{ Source controller.tdo; }}
  ScanInterface boundary {{ Port ck; Port ms; Port rst; Port si; Port so; }}
  Instance controller Of {top} {{
    InputPort tck = ck; InputPort tms = ms; InputPort trst = rst; InputPort tdi = si;
    InputPort host_1_from_so = instrument.so;
  }}
  Instance instrument Of Instrument {{
    InputPort si = si; InputPort ck = ck; InputPort sel = controller.host_1_to_sel;
    InputPort ce = controller.capture_dr_en; InputPort se = controller.shift_dr_en;
    InputPort ue = controller.update_dr_en;
  }}
}}
Module Instrument {{
  ScanInPort si; TCKPort ck; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue;
  ScanRegister value[3:0] {{ ScanInSource si; CaptureSource value; ResetValue 0; }}
  ScanOutPort so {{ Source value[0]; }}
  ScanInterface client {{ Port si; Port so; Port ck; Port sel; Port ce; Port se; Port ue; }}
}}
""")
                self.inputs[1] = 'Socket'
                self.inputs.append(str(wrapper))
                main.write_text('iPDLLevel 1\niReset\niScan -ir boundary 4 -si 0 -so 1\niApply\n'
                                'iScan boundary 4 -si 9\niApply\niScan boundary 4 -si 9 -so 9\niApply\n'
                                'iNote [iGetReadData boundary -bin]\n')
                bound = self.run_tool(main, extra=('--debug', *opts))
                self.assertIn('iNote 0b1001', bound)
                self.assertEqual(bound, self.run_tool(self.root / 'result.pdl', 'socket-replay.pdl',
                                                      extra=opts))
                self.assertEqual(bound, self.run_tool(main, 'socket-flat.pdl',
                                                      inputs=['--icl', 'debug/Socket.icl'], extra=opts))

    def test_plain_tap_requires_clock(self):
        model = self.root / 'plain.icl'
        source = """Module StateMachine {
  TCKPort ck; TMSPort ms; ToIRSelectPort mode; ToResetPort reset;
}
Module Plain {
  TCKPort ck; TMSPort ms; ScanInPort si;
  ScanOutPort so { Source route; }
  ScanInterface client { Port ck; Port ms; Port si; Port so; }
  ToResetPort reset_out; ToCaptureEnPort capture; ToShiftEnPort shift; ToUpdateEnPort update;
  Instance control Of StateMachine { InputPort ck = ck; InputPort ms = ms; }
  Enum Commands { BYPASS = 3'b111; }
  ScanRegister command[2:0] {
    ScanInSource si; CaptureSource 3'b001; ResetValue 3'b111; RefEnum Commands;
  }
  ScanRegister short_path { ScanInSource si; CaptureSource 1'b0; }
  ScanMux route SelectedBy control.mode { 1'b1 : command[0]; 1'b0 : data; }
  ScanMux data SelectedBy command { 3'b111 : short_path; 3'bxxx : short_path; }
}"""
        model.write_text(source)
        self.inputs = ['--icl', model]
        main = self.root / 'plain.pdl'
        main.write_text('iPDLLevel 1\niReset\niScan -ir client 3 -si 7 -so 1\niApply\n'
                        'iScan client 1 -si 1 -so 0\niApply\niNote [iGetReadData client -bin]\n')
        opts = ('--strict-ieee', '--physical_pdl', '--model_readback')
        expected = self.run_tool(main, extra=('--debug', *opts))
        self.assertIn('iNote 0b0', expected)
        self.assertEqual(expected, self.run_tool(self.root / 'result.pdl', 'flat.pdl',
                                                 inputs=['--icl', 'debug/Plain.icl'], extra=opts))
        model.write_text(source.replace('TCKPort ck;', '').replace('Port ck;', '').replace('InputPort ck = ck;', ''))
        self.assertIn('requires a TCKPort', self.run_tool(main, extra=opts, ok=False))
        self.assertEqual(expected, (self.root / 'result.pdl').read_text())

    def test_icl_idcode_reset(self):
        model = self.root / 'plain.icl'
        self.inputs = ['--icl', model]
        fixture = helpers.ROOT / 'tests/cases/ours/pattern_generation/icl_idcode'
        source = (fixture / 'model.icl').read_text()
        model.write_text(source)
        main = fixture / 'source.pdl'
        opts = ('--strict-ieee', '--physical_pdl', '--model_readback')
        expected = self.run_tool(main, extra=('--debug', *opts))
        self.assertEqual(expected.count('iNote 0b00010000000000000000000000000011'), 3)
        self.assertEqual(expected, self.run_tool(self.root / 'result.pdl', 'again.pdl', extra=opts))
        self.assertEqual(expected, self.run_tool(main, 'flat.pdl', inputs=['--icl', 'debug/Plain.icl'], extra=opts))
        for old, new, error in (
                ("ResetValue 3'b010", "ResetValue 3'b111", 'IDCODE'),
                ("identity[31:0] { ScanInSource si; CaptureSource 32'h",
                 "identity[30:0] { ScanInSource si; CaptureSource 31'h", 'IDCODE'),
                ('10000003', '10000002', 'IDCODE'),
                ('identity[0]', 'short_path', 'IDCODE'),
                ('identity[0]', 'identity[1]', 'DR return bit'),
                ('identity[31:0] { ScanInSource si', 'identity[31:0] { ScanInSource short_path', 'IDCODE'),
                ('Module Plain {', 'Module Plain { Attribute tessent_device_id_reg = "short_path";', 'IDCODE')):
            with self.subTest(replacement=new):
                self.assertIn(old, source)
                model.write_text(source.replace(old, new))
                self.assertIn(error, self.run_tool(main, extra=opts, ok=False))
                self.assertEqual(expected, (self.root / 'result.pdl').read_text())

        # The explicit device-ID declaration rules out a BYPASS-only reset.
        no_opcode = source.replace("IDCODE = 3'b010;", '').replace("3'b010 : identity[0];", '').replace(
            "ResetValue 3'b010", "ResetValue 3'b111")
        bypass = self.root / 'bypass.pdl'
        bypass.write_text('iPDLLevel 1\niReset\niScan client 1 -si 0 -so 0\niApply\n')
        for name in ('identity', 'absent'):
            model.write_text(no_opcode.replace('Module Plain {', 'Module Plain { '
                                               f'Attribute tessent_device_id_reg = "{name}";'))
            self.assertIn('requires an IDCODE opcode', self.run_tool(bypass, extra=opts, ok=False))
            self.assertEqual(expected, (self.root / 'result.pdl').read_text())

        model.write_text(source.replace('Module Plain {', """Module Plain {
  Attribute tessent_instrument_type = "mentor::ijtag_node";
  Attribute tessent_instrument_subtype = "tap_controller";
  Attribute tessent_instruction_reg = "command";
  Attribute tessent_bypass_reg = "short_path";
  Attribute tessent_device_id_reg = "identity";""") + """
Module Socket {
  TCKPort ck; TMSPort ms; ScanInPort si;
  ScanOutPort so { Source controller.so; }
  ScanInterface client { Port ck; Port ms; Port si; Port so; }
  Instance controller Of Plain { InputPort ck = ck; InputPort ms = ms; InputPort si = si; }
}""")
        board = self.run_tool(main, 'board.pdl', extra=('--debug', *opts))
        self.assertEqual(expected.replace('iProcsForModule Plain', 'iProcsForModule Socket'), board)
        self.assertEqual(board, self.run_tool(main, 'board-flat.pdl', inputs=['--icl', 'debug/Socket.icl'],
                                              extra=opts))

    def test_untagged_controller_binding(self):
        corpus = helpers.ROOT / 'tests/cases/pass/tessent/eda'
        top = 'chip_top_rtl1_tessent_tap_main'
        source = (corpus / (top + '_fb33604de4d0ce75.icl')).read_text()
        model = self.root / 'controller.icl'
        self.inputs = ['--icl', model, corpus / (top + '_fsm_bf20eb113a8d5606.icl')]
        main = self.root / 'source.pdl'
        main.write_text('iPDLLevel 1\niReset\niScan -ir tap_client 4 -si 15 -so 1\niApply\n'
                        'iScan tap_client 1 -si 1 -so 0\niApply\n')
        opts = ('--physical_pdl',)
        model.write_text(source)
        expected = self.run_tool(main, extra=opts)
        source = re.sub(r'^ *Attribute tessent_instrument_(?:type|subtype) = .*\n', '', source, flags=re.M)
        model.write_text(source)
        self.assertEqual(expected, self.run_tool(main, extra=opts))
        plain = re.sub(r'^ *Attribute tessent_.*\n', '', source, flags=re.M)
        for text, error in (
                (source.replace('tessent_instruction_reg = "instruction"', 'tessent_instruction_reg = "bypass"'),
                 'IR select does not switch'),
                (source.replace('tessent_bypass_reg = "bypass"', 'tessent_bypass_reg = "instruction"'),
                 'invalid inserted TAP'),
                (plain.replace("4'b1111 : bypass;", ''), 'BYPASS route'),
                (plain.replace('instruction == HOSTIJTAG_1;', 'instruction == CLAMP;'), 'decoder and DR mux disagree'),
                (plain.replace('ToShiftEnPort shift_dr_en;', 'ToShiftEnPort shift_dr_en; ToShiftEnPort other;'),
                 'ambiguous TAP control')):
            with self.subTest(error=error):
                model.write_text(text)
                self.assertIn(error, self.run_tool(main, extra=opts, ok=False))
                self.assertEqual(expected, (self.root / 'result.pdl').read_text())

    def test_fullchip_inserted_sri_sib(self):
        cases = helpers.ROOT / 'tests/cases'
        manifest = json.loads((cases / 'eda_sources.json').read_text())
        chip = next(item for item in manifest['sources'] if item['path'].endswith(
            '/chip_top_rtl2.dft_inserted_design/chip_top.icl'))
        modules = {item['id']: item['path'] for item in manifest['modules']}
        self.inputs = ['--top_module', 'chip_top', '--icl',
                       *(cases / modules[mid] for mid in chip['modules'])]
        sib = 'chip_top_rtl1_tessent_sib_sri_inst.sib'
        ir = 'chip_top_rtl1_tessent_tap_main_inst.instruction'
        program = self.root / 'source.pdl'
        program.write_text(f'iPDLLevel 1\niReset\niWrite {sib} 1\niApply\n'
                           f'iRead {sib} 1\niApply\niNote [iGetReadData {sib} -bin]\n')
        options = ('--model_readback',)
        output = self.run_tool(program, extra=('--debug', *options))
        oracle = helpers.FIXTURE.parent / 'tessent_hierarchical_tap/fullchip/sri.pdl'
        def writes(program):
            return [sorted(tuple(line.replace('[3:0]', '').split())
                           for line in frame.splitlines() if line.strip().startswith('iWrite'))
                    for frame in program.split('iApply')[:-1]]

        self.assertEqual(writes(output), writes(oracle.read_text()))
        self.assertIn(f'iRead {ir} 0b0001', output)
        self.assertIn(f'iRead {sib} 0b1', output)
        self.assertIn('iNote 0b1', output)
        generated = self.root / 'result.pdl'
        flat = ['--icl', 'debug/chip_top.icl']
        self.assertEqual(output, self.run_tool(generated, 'replay.pdl', extra=options))
        self.assertEqual(output, self.run_tool(program, 'flat.pdl', inputs=flat, extra=options))
        self.assertEqual(output, self.run_tool(generated, 'flat-replay.pdl', inputs=flat, extra=options))

        # Every exported compare must match the bit that actually leaves TDO.
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule chip_top\niCall test\n')
        physical = ('--physical_pdl',)
        self.run_tool(call, 'vendor.pdl', inputs=self.inputs + ['--pdl', oracle], extra=physical)
        changed = self.root / 'wrong.pdl'
        changed.write_text(oracle.read_text().replace('iRead  ' + sib + ' 0b0',
                                                      'iRead  ' + sib + ' 0b1'))
        error = self.run_tool(call, inputs=self.inputs + ['--pdl', changed], extra=physical, ok=False)
        self.assertIn('TAP capture comparison differs at serial bit 0: expected 1, observed 0', error)

    def test_inserted_nested_sib_first_load(self):
        cases = helpers.ROOT / 'tests/cases'
        manifest = json.loads((cases / 'eda_sources.json').read_text())
        chip = next(item for item in manifest['sources'] if item['path'].endswith(
            '/cpu_top_gate.dft_inserted_design/cpu_top.icl'))
        modules = {item['id']: item['path'] for item in manifest['modules']}
        self.inputs = ['--top_module', 'cpu_top', '--icl',
                       *(cases / modules[mid] for mid in chip['modules'])]
        endpoint = 'cpu_top_rtl2_tessent_lbist_inst'
        main = self.root / 'source.pdl'
        main.write_text(f'iPDLLevel 1\niReset\niWrite {endpoint}.bist_setup LongSetup\niApply\n')
        output = self.run_tool(main, extra=('--debug',))
        groups = output.split('iApply\n')
        self.assertEqual(len(groups), 6)
        self.assertIn(f'iWrite {endpoint}.ijtag_so_ff 0b0', groups[3])
        self.assertNotIn(f'{endpoint}.capture_phase_size', output)
        self.assertNotIn(f'{endpoint}.bist_setup', groups[3])
        self.assertIn(f'iWrite {endpoint}.bist_setup 0b001', groups[4])
        self.assertEqual(output, self.run_tool(main, 'flat.pdl',
                                               inputs=['--icl', 'debug/cpu_top.icl']))
        generated = self.root / 'result.pdl'
        self.assertEqual(output, self.run_tool(generated, 'replay.pdl'))
        # Capture precedes the update that closes the innermost SIB.
        sib = f'{endpoint}.cpu_top_rtl2_tessent_lbist_sib_control_registers_i.sib'
        groups[4] = groups[4].replace(f'iWrite {sib} 0b1', f'iWrite {sib} 0b0')
        groups[4] += f'iRead {endpoint}.bist_setup 0b000\n'
        main.write_text('iApply\n'.join(groups))
        opts = ('--physical_pdl', '--debug')
        closed = self.run_tool(main, 'closed.pdl', extra=opts)
        closing_apply = closed.split('iApply\n')[4]
        self.assertIn(f'iWrite {sib} 0b0', closing_apply)
        self.assertIn(f'iRead {endpoint}.bist_setup 0b000', closing_apply)
        artifacts = (self.root / 'closed.pdl', self.root / 'debug/cpu_top.icl')
        previous = [file.read_bytes() for file in artifacts]
        main.write_text(main.read_text() + f'iWrite {endpoint}.bist_setup 0b001\niApply\n')
        error = self.run_tool(main, 'closed.pdl', extra=opts, ok=False)
        self.assertIn(f'physical target outside current TAP route: {endpoint}.bist_setup', error)
        self.assertEqual(previous, [file.read_bytes() for file in artifacts])

    def test_inserted_short_ir_with_long_inactive_branch(self):
        corpus = helpers.ROOT / 'tests/cases/pass/tessent/eda'
        top = 'chip_top_rtl1_tessent_tap_main'
        wrapper = self.root / 'socket.icl'
        self.inputs = ['--top_module', 'Socket', '--icl',
                       corpus / (top + '_fb33604de4d0ce75.icl'),
                       corpus / (top + '_fsm_bf20eb113a8d5606.icl'), wrapper]
        wrapper.write_text(f"""Module Socket {{
  TCKPort ck; TMSPort ms; TRSTPort rst; ScanInPort si;
  ScanOutPort so {{ Source controller.tdo; }}
  ScanInterface boundary {{ Port ck; Port ms; Port rst; Port si; Port so; }}
  Instance controller Of {top} {{
    InputPort tck = ck; InputPort tms = ms; InputPort trst = rst; InputPort tdi = si;
    InputPort host_1_from_so = branch.so;
  }}
  Instance branch Of Branch {{ InputPort si = si; }}
}}
Module Branch {{
  ScanInPort si;
  ScanRegister payload[1099:0] {{ ScanInSource si; ResetValue 0; }}
  ScanMux mux SelectedBy sib {{ 1'b0: si; 1'b1: payload[0]; }}
  ScanRegister sib {{ ScanInSource mux; CaptureSource sib; ResetValue 0; }}
  ScanOutPort so {{ Source sib; }}
}}""")
        main = self.root / 'source.pdl'
        request = ('iPDLLevel 1\niReset\niWrite controller.instruction 0\n'
                   'iRead controller.instruction 1\niApply\n'
                   'iWrite branch.sib 1\niRead branch.sib 0\niApply\n')
        main.write_text(request)
        opts = ('--physical_pdl', '--debug')
        output = self.run_tool(main, extra=opts)
        self.assertEqual(output.count('iApply\n'), 2)
        flat = self.root / 'debug/Socket.icl'
        previous = flat.read_bytes()
        for program, error in (
                (request.replace('iRead controller.instruction 1', 'iRead controller.instruction 0'),
                 'TAP capture comparison differs at serial bit 0'),
                (request + 'iWrite branch.payload 0\niApply\n', 'event-work limit exceeded')):
            main.write_text(program)
            self.assertIn(error, self.run_tool(main, extra=opts, ok=False))
            self.assertEqual(output, (self.root / 'result.pdl').read_text())
            self.assertEqual(previous, flat.read_bytes())

    def test_inserted_internal_scans_preserve_external_data_register(self):
        corpus = helpers.ROOT / 'tests/cases/pass/tessent/eda'
        top = 'chip_top_rtl1_tessent_tap_main'
        wrapper = self.root / 'socket.icl'
        self.inputs = ['--top_module', 'Socket', '--icl',
                       str(corpus / (top + '_fb33604de4d0ce75.icl')),
                       str(corpus / (top + '_fsm_bf20eb113a8d5606.icl')), str(wrapper)]
        source = f"""Module Socket {{
  TCKPort ck; TMSPort ms; TRSTPort rst; ScanInPort si; ClockPort functional;
  Instance orphan Of Orphan;
  ScanOutPort so {{ Source controller.tdo; }}
  ScanInterface boundary {{ Port ck; Port ms; Port rst; Port si; Port so; }}
  Instance controller Of {top} {{
    InputPort tck = ck; InputPort tms = ms; InputPort trst = rst; InputPort tdi = si;
    InputPort host_1_from_so = branch.so;
  }}
  Instance branch Of Branch {{
    InputPort si = si; InputPort returned = side.so; InputPort sel = controller.host_1_to_sel;
  }}
  Instance side Of Side {{
    InputPort si = si; InputPort ck = ck; InputPort functional = functional;
    InputPort ce = controller.capture_dr_en; InputPort se = controller.shift_dr_en;
    InputPort ue = controller.update_dr_en; InputPort sel = branch.gate;
  }}
}}
Module Branch {{
  ScanInPort si; ScanInPort returned; ToSelectPort gate; SelectPort sel;
  ScanOutPort so {{ Source sib; }}
  ScanInterface client {{ Port si; Port so; Port sel; }}
  ScanInterface host {{ Port returned; Port gate; }}
  ScanRegister sib {{ ScanInSource mux; ResetValue 0; }}
  ScanMux mux SelectedBy sib {{ 1'b0 : si; 1'b1 : returned; }}
}}
Module Orphan {{
  ScanInPort returned; ToSelectPort gate;
  ScanInterface host {{ Port returned; Port gate; }}
}}
Module Side {{
  ScanInPort si; TCKPort ck; SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue;
  ClockPort functional;
  ScanRegister value {{ ScanInSource si; CaptureSource value; ResetValue 0; }}
  ScanOutPort so {{ Source value; }}
  ScanInterface client {{ Port si; Port so; Port ck; Port sel; Port ce; Port se; Port ue; }}
  DataRegister sentinel {{ WriteDataSource 1'b1; WriteEnSource 1'b1; ResetValue 0; }}
}}
"""
        wrapper.write_text(source)
        main = self.root / 'source.pdl'
        main.write_text('iPDLLevel 1\niReset\niTake side.sentinel\n'
                        'iScan -ir boundary 4 -si 15 -so 1\niApply\n'
                        'iNote [iGetReadData boundary -bin]\n'
                        'iScan boundary 1 -si 1 -so 0\niApply\n'
                        'iNote [iGetReadData boundary -bin]\n')
        opts = ('--model_readback', '--physical_pdl')
        output = self.run_tool(main, extra=('--debug', *opts))
        self.assertIn('iNote 0b0001', output)
        self.assertIn('iNote 0b0\n', output)
        generated = self.root / 'result.pdl'
        self.assertEqual(output, self.run_tool(generated, 'replay.pdl', extra=opts))
        flat = ['--icl', 'debug/Socket.icl']
        self.assertEqual(output, self.run_tool(main, 'flat.pdl', inputs=flat, extra=opts))
        self.assertEqual(output, self.run_tool(generated, 'flat-replay.pdl', inputs=flat, extra=opts))
        old_flat = self.root / 'legacy.icl'
        metadata = (self.root / flat[1]).read_text()
        marker = r',\"broadcast_declarations_known\":true'
        self.assertIn(marker, metadata)
        old_flat.write_text(metadata.replace(marker, '', 1))
        self.assertIn('external scan event', self.run_tool(
            main, inputs=['--icl', str(old_flat)], extra=opts, ok=False))
        instrument = self.root / 'instrument.pdl'
        instrument.write_text('iPDLLevel 1\niReset\niTake side.sentinel\n'
                              'iWrite controller.instruction 0\niApply\n'
                              'iWrite branch.sib 1\niApply\n'
                              'iWrite side.value 1\niApply\niRead side.value 1\niApply\n')
        instrument_output = self.run_tool(instrument, 'instrument-out.pdl', extra=opts)
        self.assertIn('iRead side.value 0b1', instrument_output)
        self.assertEqual(instrument_output, self.run_tool(instrument, 'instrument-flat.pdl',
                                                          inputs=flat, extra=opts))
        with_id = self.root / 'with-id.icl'
        chip = (corpus / (top + '_fb33604de4d0ce75.icl')).read_text()
        with_id.write_text(chip.replace('Enum instruction_opcodes {',
                                        "Enum instruction_opcodes { IDCODE = 4'b1000;").replace(
            "ResetValue 4'b1111;", "ResetValue 4'b1000;").replace('ScanRegister bypass {', """
   ScanRegister identity[31:0] { ScanInSource tdi; CaptureSource 32'h10000003; }
   ScanRegister bypass {""").replace("4'b1111 : bypass;", "4'b1000 : identity[0]; 4'b1111 : bypass;"))
        id_inputs = [*self.inputs[:3], with_id, *self.inputs[4:]]
        read_id = self.root / 'read-id.pdl'
        read_id.write_text('iPDLLevel 1\niReset\niTake side.sentinel\n'
                           'iScan boundary 32 -si 0 -so 0x10000003\niApply\n'
                           'iNote [iGetReadData boundary -bin]\n')
        ident = self.run_tool(read_id, 'ident.pdl', inputs=id_inputs, extra=('--debug', *opts))
        self.assertIn('iNote 0b00010000000000000000000000000011', ident)
        self.assertEqual(ident, self.run_tool(read_id, 'ident-flat.pdl', inputs=flat, extra=opts))
        for old, new, diagnostic in (
                ('functional = functional', 'functional = ck', 'data clock'),
                ('sel = branch.gate', "sel = 1'b1", 'external scan event'),
                ('sel = branch.gate', "sel = 1'bx", 'external scan event'),
                ('sel = branch.gate', 'sel = orphan.gate', 'external scan event')):
            with self.subTest(new=new):
                wrapper.write_text(source.replace(old, new))
                self.assertIn(diagnostic, self.run_tool(main, extra=opts, ok=False))
                self.assertIn(diagnostic, self.run_tool(read_id, inputs=id_inputs, extra=opts, ok=False))
                self.assertIn(diagnostic if diagnostic == "data clock" else "scan event differs",
                              self.run_tool(instrument, extra=opts, ok=False))
                self.assertEqual(generated.read_text(), output)

    def test_tessent_exported_controllers_and_board_procedures(self):
        fixture = helpers.FIXTURE.parent / 'tessent_hierarchical_tap'
        for case, lanes in (('singleA', 'A'), ('singleB', 'B'), ('boardA', 'A'),
                            ('board_shared', 'AB'), ('board_distinct', 'AB')):
            with self.subTest(case=case):
                board = case.startswith('board')
                top = 'Board' if board else 'Chip' + lanes
                self.inputs = ['--top_module', top, '--icl']
                self.inputs += [str(fixture / ('single' + lane) / 'complete.icl') for lane in lanes]
                if board:
                    self.inputs.append(str(fixture / case / 'board.icl'))
                for lane in lanes:
                    self.inputs += ['--bsdl', 'Probe' + lane, str(fixture / ('Probe' + lane + '.bsdl'))]
                writes = [('c' + lane + '.' if board else '') + 'a.value' for lane in lanes]
                main = self.root / 'source.pdl'
                main.write_text('iPDLLevel 1\niReset\n' +
                                ''.join(f'iWrite {name} 5\niApply\n' for name in writes))
                # Tessent produced the same sequential export for both clock wirings.
                oracle_case = 'board_shared' if case == 'board_distinct' else case
                oracle = fixture / oracle_case / 'result.pdl'
                call = self.root / 'call.pdl'
                call.write_text(f'iPDLLevel 1\niProcsForModule {top}\niCall test\n')
                for is_export in (False, True):
                    source = call if is_export else main
                    definitions = ['--pdl', str(oracle)] if is_export else []
                    output = self.run_tool(source, inputs=self.inputs + definitions, extra=('--debug',))
                    for name in writes:
                        self.assertIn(f'iWrite {name} 0b0101\n', output)
                        if is_export:
                            instruction = name.removesuffix('a.value') + 'tapA.INSTRUCTION'
                            self.assertIn(f'iWrite {instruction} 0b0100\n', output)
                            self.assertIn(f'iRead {instruction} 0b0001\n', output)
                    generated = self.root / 'result.pdl'
                    self.assertEqual(output, self.run_tool(generated, 'replay.pdl'))
                    flat = ['--icl', f'debug/{top}.icl']
                    self.assertEqual(output, self.run_tool(source, 'flat.pdl', inputs=flat + definitions))
                    self.assertEqual(output, self.run_tool(generated, 'flat-replay.pdl', inputs=flat))

    def test_inserted_controller_rejects_false_decoder_and_masked_data_route(self):
        corpus = helpers.ROOT / 'tests/cases/pass/tessent/eda'
        top = 'chip_top_rtl1_tessent_tap_main'
        source = (corpus / (top + '_fb33604de4d0ce75.icl')).read_text()
        bad = self.root / 'controller.icl'
        self.inputs = ['--icl', str(bad), str(corpus / (top + '_fsm_bf20eb113a8d5606.icl'))]
        main = self.root / 'source.pdl'
        main.write_text('iPDLLevel 1\niReset\niScan -ir tap_client 4 -si 15 -so 1\niApply\n')
        for old, new, error in (('instruction == HOSTIJTAG_1;', 'instruction == CLAMP;',
                                 'decoder and DR mux disagree'),
                                ("4'b0000 : host_1_from_so;", "'bx : bypass;\n4'b0000 : host_1_from_so;",
                                 'masked DR route')):
            with self.subTest(error=error):
                self.assertIn(old, source)
                bad.write_text(source.replace(old, new, 1))
                (self.root / 'result.pdl').write_text('old artifact\n')
                self.assertIn(error, self.run_tool(main, extra=('--physical_pdl',), ok=False))
                self.assertEqual((self.root / 'result.pdl').read_text(), 'old artifact\n')

    def prepare(self, source, models, count, body):
        icl, bsdl, pdl = (self.root / name for name in ('network.icl', 'models.bsdl', 'source.pdl'))
        icl.write_text(source)
        bsdl.write_text(models)
        pdl.write_text('iProcsForModule MultiTapTop\n' + body)
        self.inputs = ['--icl', str(icl)]
        for lane in range(count):
            self.inputs += ['--bsdl', 'Probe' + str(lane), str(bsdl)]
        return pdl

    def replay(self, body, widths=(4, 7), ir_widths=(4, 5), shared_tms=False, separate_clocks=False):
        source, models = network(widths, ir_widths, shared_tms, separate_clocks)
        pdl = self.prepare(source, models, len(widths), body)
        output = self.run_tool(pdl, extra=('--debug',))
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        flat = ['--icl', 'debug/MultiTapTop.icl']
        self.assertEqual(output, self.run_tool(pdl, 'flat.pdl', inputs=flat))
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'flat-replay.pdl', inputs=flat))
        return output

    def test_hidden_hold_with_peer(self):
        for separate, peer in ((False, 3), (True, 5), (False, 7)):
            with self.subTest(separate=separate, peer=peer):
                source, models = hidden_network(peer, separate)
                program = self.prepare(source, models, 2,
                    'iReset\niWrite tap0.INSTRUCTION 3\niWrite tap1.INSTRUCTION 3\niApply -together\n'
                    'iWrite c0.gate 2\niWrite c1.value 1\niApply -together\n'
                    'iTake c0.value\niState c0.value 11\n'
                    'iWrite c0.gate 0\niWrite c1.value 5\niApply -together\niRelease c0.value\n')
                output = self.run_tool(program, extra=('--debug',))
                self.assertIn('iWrite c1.value 0b' + format(5, f'0{peer}b'), output)
                self.assertIn('iTake c0.value\n', output)
                self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
                self.assertEqual(output, self.run_tool(program, 'flat.pdl',
                                                       inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_reserved_peer_keeps_replay_length(self):
        source, models = hidden_network(8)
        program = self.prepare(source, models, 2,
            'iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
            'iWrite c0.gate 1; iApply; iTake c0.value; iTake c1.value; '
            'iWrite c0.value 11; iWrite c0.gate 2; iWrite c1.value 1; iApply -together; '
            'iWrite c0.gate 0; iWrite tap1.INSTRUCTION 4; iApply -together;\n')
        timing = ('--stil', 'peer.stil', '--stil_timing', '100', '25', '75', '20')
        text = self.run_tool(program, extra=('--debug', *timing))
        vectors = (self.root / 'peer.stil').read_bytes()
        for model in (self.inputs, ['--icl', 'debug/MultiTapTop.icl']):
            self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                                 inputs=model, extra=timing))
            self.assertEqual(vectors, (self.root / 'peer.stil').read_bytes())

    def test_hidden_hold_with_composite_peer(self):
        source, models = hidden_network(4)
        source = source.replace('ScanRegister value[$W-1:0] { ScanInSource si;',
            'ScanRegister head[2:0] { ScanInSource si; ResetValue 0; } '
            'ScanRegister value[$W-1:0] { ScanInSource head[0];')
        program = self.prepare(source, models, 2,
            'iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
            'iWrite c0.gate 2; iWrite c1.value 1; iApply -together; '
            'iTake c0.value; iState c0.value 11; iWrite c0.gate 0; '
            'iWrite c1.head 4; iWrite c1.value 5; iApply -together; iRelease c0.value;\n')
        text = self.run_tool(program)
        self.assertIn('iWrite c1.head 0b100', text)
        self.assertIn('iWrite c1.value 0b0101', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'again.pdl'))

    def test_shared_tdi_hidden_hold(self):
        # 110100 on TDI loads 00 into the gate, 1011 into hidden storage
        # and 001 into the shorter peer. The seventh tick case adds a prefix.
        for peer, value, conflict in ((3, 1, 0), (7, 22, 20)):
            with self.subTest(peer=peer):
                source, models = hidden_network(peer, separate=True)
                program = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                    'iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                    f'iWrite c0.gate 2; iWrite c1.value {1 << (peer - 1)}; iApply -together; '
                    'iTake c0.value; iState c0.value 11; iWrite c0.gate 0; '
                    f'iWrite c1.value {value}; iApply -together; iRelease c0.value;\n')
                text = self.run_tool(program, extra=('--debug',))
                self.assertIn(f'iWrite c1.value 0b{value:0{peer}b}\n', text)
                self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
                self.assertEqual(text, self.run_tool(program, 'flat.pdl',
                                                      inputs=['--icl', 'debug/MultiTapTop.icl']))
                program.write_text(program.read_text().replace(f'c1.value {value};',
                                                              f'c1.value {conflict};'))
                self.run_tool(program, ok=False)
                self.assertEqual(text, (self.root / 'result.pdl').read_text())

    def test_physical_replay_of_serial_bound_taps(self):
        # Tessent ExpandedPlain exported the two separately expanded controllers.
        export = helpers.FIXTURE.parent / 'multiple_taps/expanded_pair.pdl'
        physical = ('--physical_pdl',)
        expected = ('iPDLLevel 0\niProcsForModule MultiTapTop\niReset\n'
                    'iWrite tap0.INSTRUCTION 0b0100\niRead tap0.INSTRUCTION 0b0001\niApply\n'
                    'iWrite c0.value 0b0001\niApply\n'
                    'iWrite tap1.INSTRUCTION 0b00100\niRead tap1.INSTRUCTION 0b10001\niApply\n'
                    'iWrite c1.value 0b00010\niApply\n')
        result = self.root / 'result.pdl'
        for separate in (False, True):
            source, models = network((4, 5), separate_clocks=separate)
            call = self.prepare(source, models, 2, 'iCall oracle\n')
            inputs = self.inputs + ['--pdl', export]
            self.assertEqual(expected, self.run_tool(call, inputs=inputs, extra=('--debug', *physical)))
            for model in (self.inputs, ['--icl', 'debug/MultiTapTop.icl']):
                self.assertEqual(expected, self.run_tool(result, 'again.pdl', inputs=model, extra=physical))

        for bad, error in (
                (expected.replace('10001', '10000'), 'TAP capture comparison differs'),
                (expected.replace('iApply', 'iWrite tap1.INSTRUCTION 4\niApply', 1),
                 'one exact physical TAP CSU')):
            call.write_text(bad)
            self.assertIn(error, self.run_tool(call, extra=physical, ok=False))
            self.assertEqual(result.read_text(), expected)

        source, models = network((4, 5), shared_tms=True)
        call = self.prepare(source, models, 2, 'iCall oracle\n')
        self.assertIn('cannot isolate shared TCK and TMS',
                      self.run_tool(call, inputs=self.inputs + ['--pdl', export], extra=physical, ok=False))
        self.assertEqual(result.read_text(), expected)

    def test_physical_peer_retains_reserved_value(self):
        source, models = network((4, 5))
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        program = self.prepare(source, models, 2, (
            'iReset; iWrite tap0.INSTRUCTION 4; iApply; iTake c0.value; iWrite c0.value 1; iApply; '
            'iWrite tap1.INSTRUCTION 4; iApply; iWrite c1.value 2; iApply; iRelease c0.value; '
            'iRead c0.value 1; iApply; iRead c1.value 2; iApply; '
            'iNote [iGetReadData c0.value -dec]; iNote [iGetReadData c1.value -dec]\n'))
        extra = ('--physical_pdl', '--model_readback')
        result = self.run_tool(program, extra=extra)
        self.assertEqual(result.count('iApply'), 6)
        self.assertTrue(result.endswith('iNote 1\niNote 2\n'), result)

    def test_unequal_lanes_write_and_read_together(self):
        text = self.replay('iReset; iWrite c0.value 9; iWrite c1.value 85; iApply -together; '
                           'iRead c0.value 9; iRead c1.value 85; iApply;\n')
        self.assertIn('iWrite tap0.INSTRUCTION 0b0011', text)
        self.assertIn('iWrite tap1.INSTRUCTION 0b00011', text)
        self.assertIn('iRead tap0.INSTRUCTION 0b0001', text)
        self.assertIn('iRead tap1.INSTRUCTION 0b10001', text)
        self.assertEqual(text.count('iApply'), 3)

    def test_shared_tms_uses_the_same_phase(self):
        self.replay('iReset; iWrite c0.value 5; iWrite c1.value 42; iApply; '
                    'iRead c0.value 5; iRead c1.value 42; iApply;\n', shared_tms=True)

    def test_unrequested_lane_preserves_taken_data(self):
        self.replay('iReset; iWrite c1.value 85; iApply; iTake c1.value; '
                    'iState c1.value 85; iWrite c0.value 9; iApply; '
                    'iRead c1.value 85; iRead c0.value 9; iApply;\n')

    def test_explicit_ir_comparison_and_implicit_other_ir(self):
        text = self.replay('iReset; iWrite tap0.INSTRUCTION 3; '
                           'iRead tap0.INSTRUCTION 0bxx01; iWrite c1.value 85; iApply;\n')
        self.assertIn('iRead tap0.INSTRUCTION 0bxx01', text)
        self.assertIn('iRead tap1.INSTRUCTION 0b10001', text)

    def test_root_reset_port_is_asserted_and_released_with_tap_reset(self):
        for polarity in (0, 1):
            for synchronous in (False, True):
                with self.subTest(polarity=polarity, synchronous=synchronous):
                    source, models = network((4,), (4,))
                    source = source.replace('TRSTPort TRST0;',
                                            f'TRSTPort TRST0; ResetPort rst {{ ActivePolarity {polarity}; }}')
                    source = source.replace('InputPort reset = TRST0;',
                                            'InputPort reset = ' + ('~rst' if polarity else 'rst') + ';')
                    reset = 'iReset -sync' if synchronous else 'iReset'
                    pdl = self.prepare(source, models, 1, reset + '; iWrite c0.value 9; iApply;\n')
                    text = self.run_tool(pdl, extra=('--debug',))
                    self.assertIn('iWrite c0.value 0b1001', text)
                    self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_only_one_requested_lane_keeps_builtin_paths_internal(self):
        text = self.replay('iReset; iWrite c0.value 9; iApply; iRead c0.value 9; iApply;\n')
        self.assertNotIn('iWrite tap1.DEVICE_ID', text)
        self.assertNotIn('iWrite tap1.BYPASS', text)
        self.assertNotIn('iRead tap1.DEVICE_ID', text)
        self.assertNotIn('iRead tap1.BYPASS', text)

    def test_both_instruction_registers_share_a_group(self):
        self.replay('iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; '
                    'iApply -together; iWrite c0.value 9; iWrite c1.value 85; iApply;\n')

    def test_missing_reset_and_virtual_reset_preserve_output(self):
        for implicit in (False, True):
            with self.subTest(implicit=implicit):
                source, models = network()
                if implicit:
                    source = source.replace('InputPort reset = TRST1;', '')
                pdl = self.prepare(source, models, 2,
                                   ('iReset; ' if implicit else '') + 'iWrite c0.value 9; iApply;\n')
                (self.root / 'result.pdl').write_text('previous output\n')
                error = self.run_tool(pdl, ok=False)
                self.assertIn('explicit reset connectivity' if implicit else 'explicit iReset', error)
                self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output\n')

    def test_distinct_equivalent_clock_roots_share_one_phase(self):
        for synchronous in (False, True):
            with self.subTest(synchronous=synchronous):
                reset = 'iReset -sync' if synchronous else 'iReset'
                self.replay(reset + '; iWrite c0.value 9; iWrite c1.value 85; iApply -together; '
                            'iRunLoop 3; iRead c0.value 9; iRead c1.value 85; iApply;\n',
                            separate_clocks=True)

    def test_single_tap_instrument_uses_an_additional_clock_root(self):
        source, models = network((4,), (4,))
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { TCKPort extra_clock;')
        source = source.replace('InputPort reset = TRST0;',
                                'InputPort reset = TRST0; InputPort clock = extra_clock;')
        pdl = self.prepare(source, models, 1,
                           'iReset; iWrite c0.value 9; iApply; iRunLoop 2; iRead c0.value 9; iApply;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_additional_clock_root_retains_gate_qualification(self):
        for count, gate in itertools.product((1, 2), ('1', '0', 'x', 'inverted')):
            with self.subTest(count=count, gate=gate):
                source, models = network((4,) * count, (4,) * count)
                source = source.replace('Module MultiTapTop {',
                                        'Module MultiTapTop { TCKPort extra_clock; '
                                        + f"LogicSignal gate {{ 1'b{gate if gate != 'inverted' else '1'}; }} "
                                        + "ClockMux gated SelectedBy gate { 1'b0: 1'b0; 1'b1: extra_clock; } "
                                        + "Instance clock_forward Of ClockForward { InputPort incoming = gated; }")
                source = ('Module ClockForward { ClockPort incoming; ToTCKPort out { Source incoming; } } '
                          + source)
                # Existing lowered ToTCK Source extension forwards the gated clock.
                if gate == 'inverted':
                    source = source.replace("1'b1: extra_clock;", "1'b1: ~extra_clock;")
                source = source.replace('InputPort reset = TRST0;',
                                        'InputPort reset = TRST0; InputPort clock = clock_forward.out;')
                request = 'iWrite c0.value 9; iApply;'
                if count == 2:
                    request = 'iWrite c0.value 9; iWrite c1.value 5; iApply -together;'
                pdl = self.prepare(source, models, count, f'iReset; {request}\n')
                if gate == '1':
                    text = self.run_tool(pdl, extra=('--debug',))
                    self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
                    self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                                        inputs=['--icl', 'debug/MultiTapTop.icl']))
                else:
                    (self.root / 'result.pdl').write_text('previous output\n')
                    error = self.run_tool(pdl, ok=False)
                    if gate == 'inverted':
                        self.assertIn('inverted child TCK phase', error)
                    self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output\n')

    def test_equivalent_root_scale(self):
        for count in (4, 16):
            with self.subTest(count=count):
                widths = tuple(4 + lane % 5 for lane in range(count))
                ir_widths = tuple(4 + lane % 3 for lane in range(count))
                body = 'iReset; ' + ''.join(f'iWrite c{lane}.value {lane % 15 + 1}; '
                                            for lane in range(count)) + 'iApply -together;\n'
                started = time.monotonic()
                text = self.replay(body, widths, ir_widths, separate_clocks=True)
                source, models = network(widths, ir_widths, separate_clocks=True)
                print(f'equivalent TCK scale: roots={count}, model_bytes={len(source) + len(models)}, '
                      f'output_bytes={len(text)}, four_replays_seconds={time.monotonic() - started:.6f}',
                      flush=True)

    def test_mixed_trst_availability_uses_common_reset_clocks(self):
        source, models = network()
        models = models.replace('  attribute TAP_SCAN_RESET of TRST1 : signal is true;\n', '')
        source = source.replace('InputPort reset = TRST1;', 'InputPort reset = TRST0;')
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite c0.value 9; iWrite c1.value 85; iApply -together;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_cross_tap_control_and_capture_data_share_one_state(self):
        source, models = network((4, 4), (4, 5))
        source = source.replace('DataOutPort q',
                                'ToCaptureEnPort capture_out { Source capture; }\n DataOutPort q')
        source = source.replace('Parameter W = 4;',
                                'Parameter W = 4; DataInPort observed[$W-1:0];', 1)
        source = source.replace('ScanInSource si; ResetValue 0;',
                                'ScanInSource si; CaptureSource observed; ResetValue 0;')
        source = source.replace('InputPort reset = TRST0;',
                                'InputPort reset = TRST0; InputPort observed = c1.q;')
        source = source.replace('InputPort reset = TRST1;',
                                'InputPort reset = TRST1; InputPort capture = c0.capture_out; '
                                'InputPort observed = c0.q;')
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite c0.value 5; iWrite c1.value 10; iApply -together; '
                           'iRead c0.value 10; iRead c1.value 5; iApply;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_shared_serial_storage_is_rejected(self):
        source, models = network()
        source = source.replace('c1.client;', 'c0.client;')
        pdl = self.prepare(source, models, 2, 'iReset; iWrite c0.value 9; iApply;\n')
        (self.root / 'result.pdl').write_text('previous output\n')
        error = self.run_tool(pdl, ok=False)
        self.assertRegex(error, 'multiple|shared|conflicting')
        self.assertEqual((self.root / 'result.pdl').read_text(), 'previous output\n')

    def test_multiple_tap_scale(self):
        for count in (4, 16, 32):
            with self.subTest(count=count):
                widths = tuple(4 + lane % 5 for lane in range(count))
                ir_widths = tuple(4 + lane % 3 for lane in range(count))
                setup = 'iReset; '
                if count == 32:
                    setup += ''.join(f'iWrite tap{lane}.INSTRUCTION 3; ' for lane in range(count))
                    setup += 'iApply -together; '
                body = setup + ''.join(f'iWrite c{lane}.value {lane % ((1 << widths[lane]) - 1) + 1}; '
                                            for lane in range(count)) + 'iApply -together;\n'
                started = time.monotonic()
                text = self.replay(body, widths, ir_widths)
                # Both routes reach the register. Keep opcode 3 and name order
                # even when the setup is inferred and includes IR comparisons.
                lanes = sorted(range(count), key=str)
                expected = ['iPDLLevel 0', 'iProcsForModule MultiTapTop', 'iReset']
                expected.extend(f'iWrite tap{i}.INSTRUCTION 0b{3:0{ir_widths[i]}b}' for i in lanes)
                if count != 32:
                    for i in lanes:
                        capture = (i % 2 << (ir_widths[i] - 1)) | 1
                        expected.append(f'iRead tap{i}.INSTRUCTION 0b{capture:0{ir_widths[i]}b}')
                expected.append('iApply -together' if count == 32 else 'iApply')
                for i in lanes:
                    value = i % ((1 << widths[i]) - 1) + 1
                    expected.append(f'iWrite c{i}.value 0b{value:0{widths[i]}b}')
                expected.append('iApply -together')
                self.assertEqual(text, '\n'.join(expected) + '\n')
                source, models = network(widths, ir_widths)
                print(f'multiple TAP scale: taps={count}, model_bytes={len(source) + len(models)}, '
                      f'output_bytes={len(text)}, four_replays_seconds={time.monotonic() - started:.6f}',
                      flush=True)

    def test_primary_frames_and_end_state_replay(self):
        for count in (1, 2):
            with self.subTest(count=count):
                source, models = network((7,) * count, (4,) * count)
                target = f'c{count - 1}.value'
                source = source.replace('Module MultiTapTop {',
                                        'Module MultiTapTop { DataInPort pin; DataOutPort pout { Source pin; } '
                                        + f"Alias idle = {target}[0] {{ iApplyEndState 1'b0; }}")
                pdl = self.prepare(source, models, count,
                                   f'iReset; iWrite pin 1; iWrite {target} 85; iApply; '
                                   f'iRead pout 1; iRead {target} 85; iApply;\n')
                text = self.run_tool(pdl, extra=('--debug',))
                self.assertIn('iWrite pin 0b1', text)
                self.assertIn(f'iWrite {target} 0b1010100', text)
                self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
                self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                                    inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_hidden_instrument_events_remain_joint(self):
        source, models = network()
        source = source.replace('Source value[0];', 'Source route;')
        source = source.replace('ScanRegister value',
                                "ScanRegister gate { ScanInSource si; ResetValue 1'b0; }\n ScanRegister value")
        source = source.replace('ScanRegister value[$W-1:0] { ScanInSource si;',
                                'ScanRegister value[$W-1:0] { ScanInSource gate;')
        source = source.replace('DataOutPort q',
                                "ScanMux route SelectedBy gate { 1'b0: gate; 1'b1: value[0]; }\n DataOutPort q")
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply; '
                           'iWrite c0.gate 1; iWrite c1.gate 1; iApply; '
                           'iWrite c0.value 5; iWrite c1.value 85; iApply; '
                           'iWrite c1.gate 0; iApply; iWrite c0.value 9; iApply; '
                           'iRead c1.value 85; iApply;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_instruction_frame_expires_unrepresented_scan_override(self):
        source, models = network()
        source = source.replace('Module MultiTapTop {',
                                "Module MultiTapTop { Alias idle = c0.value[0] { iApplyEndState 1'b0; }")
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite c0.value 9; iApply; '
                           'iWrite tap1.INSTRUCTION 3; iApply;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertIn('iWrite c0.value 0b1000', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_local_reset_rewrite_keeps_explicit_reset_calls(self):
        source, models = network()
        body = 'iReset; iWrite c0.value 9; iWrite c1.value 85; iApply;\n'
        pdl = self.prepare(source, models, 2, body)
        text = self.run_tool(pdl, extra=('--only_release_local_reset', 'reset.pdl'))
        rewritten = (self.root / 'reset.pdl').read_text()
        self.assertEqual(rewritten.count('iReset'), 1)
        self.assertNotIn('tap0.INSTRUCTION', rewritten)
        self.assertNotIn('tap1.INSTRUCTION', rewritten)
        self.assertEqual(text, self.run_tool(self.root / 'reset.pdl', 'reset-replay.pdl'))

    def test_selection_resets_pending_capture(self):
        source, models = network((4, 4), (4, 4))
        source = source.replace('ScanRegister value', 'ToSelectPort on {Source select;} ScanRegister value')
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        source = source.replace('Instance c0', """Alias pair[7:0] = tap0.INSTRUCTION,c1.value {AccessTogether;}
            DataMux prep SelectedBy c1.on {1'b0:TRST1;1'b1:1'b0;}
            Instance c0""")
        body = 'iReset; iTake c1.value; iState c1.value 11; iRead pair 27; iApply; iRelease c1.value\n'
        program = self.prepare(source, models, 2, body)
        result = self.run_tool(program, extra=('--debug',))
        self.assertIn('iApply -together', result)
        flat = ['--icl', 'debug/MultiTapTop.icl']
        self.assertEqual(result, self.run_tool(program, 'flat.pdl', inputs=flat))
        program = self.prepare(source.replace('reset = TRST1', 'reset = prep'), models, 2, body)
        for flags in ((), ('--model_readback',)):
            error = self.run_tool(program, extra=flags, ok=False)
            self.assertIn('selection resets c1.value before capture', error)
            self.assertIn('reserved c1.value = 1011', error)
            self.assertEqual(result, (self.root / 'result.pdl').read_text())

    def test_cross_tap_access_together_alias(self):
        source, models = network()
        source = source.replace('Module MultiTapTop {',
                                'Module MultiTapTop { Alias pair[10:0] = c0.value, c1.value { AccessTogether; }')
        pdl = self.prepare(source, models, 2,
                           'iReset; iWrite pair 1237; iApply; iRead pair 1237; iApply;\n')
        text = self.run_tool(pdl, extra=('--debug',))
        self.assertIn('iWrite c0.value 0b1001', text)
        self.assertIn('iWrite c1.value 0b1010101', text)
        self.assertIn('iApply -together', text)
        self.assertEqual(text.count('iApply'), 3)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(pdl, 'flat.pdl',
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_trst_assumptions_remain_rejected(self):
        for value in ('0', '0bx'):
            with self.subTest(value=value):
                source, models = network((4,), (4,))
                body = f'iReset; iState TRST0 {value}; iState TRST0 1; iWrite c0.value 9; iApply;\n'
                pdl = self.prepare(source, models, 1, body)
                previous = b'previous output\n'
                (self.root / 'result.pdl').write_bytes(previous)
                error = self.run_tool(pdl, ok=False)
                self.assertIn('state assumption for TRST0', error)
                self.assertEqual((self.root / 'result.pdl').read_bytes(), previous)


if __name__ == '__main__':
    unittest.main()
