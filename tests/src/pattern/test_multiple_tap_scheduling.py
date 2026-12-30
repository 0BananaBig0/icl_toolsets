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

    def shared_replay(self, source, models, body, count=2, timing=True):
        for lane in reversed(range(1, count)):
            models = models.replace(f'TDI{lane}', 'TDI0')
        program = self.prepare(source, models, count, 'iReset\n' + body + '\n')
        wave = self.root / 'shared.stil'
        mode = ('--stil', wave, '--stil_timing', '100', '25', '75', '20') if timing else ()
        mode = ('--top_module', 'MultiTapTop', *mode)
        text = self.run_tool(program, extra=('--debug', *mode))
        vectors = wave.read_text() if timing else ''
        for pdl, dest, inputs in ((self.root / 'result.pdl', 'replay.pdl', self.inputs),
                                  (program, 'flat.pdl', ['--icl', 'debug/MultiTapTop.icl'])):
            self.assertEqual(text, self.run_tool(pdl, dest, inputs=inputs, extra=mode))
            if timing:
                self.assertEqual(vectors, wave.read_text())
        return text, vectors

    def test_shared_instruction_choices(self):
        source, models = hidden_network(3, separate=True)
        first, second = models.split('entity Probe1 is')
        group = 'iWrite c0.gate 2; iWrite c1.value 4; iApply -together'
        for codes, expected, held in [((5, 4), (4, 4), False), ((5, 6), (3, 5), False),
                                      ((3, 4), (4, 4), True)]:
            with self.subTest(codes=codes):
                model = first + 'entity Probe1 is' + second.replace(
                    'IJTAG_ON (0011), IJTAG_OFF (0100)',
                    f'IJTAG_ON ({codes[0]:04b}), IJTAG_OFF ({codes[1]:04b})')
                body = group
                if held:
                    body = ('iTake tap0.INSTRUCTION[0]\niWrite tap0.INSTRUCTION 2; iApply\n'
                            + group + '\niRelease tap0.INSTRUCTION[0]')
                text, wave = self.shared_replay(source, model, body)
                for lane, code in enumerate(expected):
                    self.assertIn(f'iWrite tap{lane}.INSTRUCTION 0b{code:04b}', text)
                self.assertIn('iRead tap0.INSTRUCTION 0b0001', text)
                self.assertIn('iRead tap1.INSTRUCTION 0b1001', text)
                self.assertEqual(text.count('iApply -together'), 2 if codes[1] == 4 else 1)
                if codes[1] == 6:
                    self.assertEqual(wave.count('"TCK0" = P; "TCK1" = 0;'), 10)
                    self.assertEqual(wave.count('"TCK0" = 0; "TCK1" = P;'), 10)

    def test_shared_restore_read(self):
        source, models = network((4, 4), (4, 4), separate_clocks=True)
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c0.value[0] { iApplyEndState 1'b0; }")
        write = 'iWrite c0.value 9; iApply\n'
        text, _ = self.shared_replay(source, models, write + 'iRead c1.value 0; iApply',
                                     timing=False)
        self.assertIn('iRead c1.value 0b0000', text)
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        cell = source.split('Module MultiTapTop')[0].replace(
            'Module TapCell {', 'Module Dependent { DataInPort driver[3:0];')
        dependent = cell.replace('CaptureSource value;', 'CaptureSource driver;') + source.replace(
            'Instance c1 Of TapCell {', 'Instance c1 Of Dependent { InputPort driver = c0.q;')
        seed = 'iWrite c1.value 6; iApply\n'
        for model, setup, actual, mask in [(source, seed, '0110', '0000'),
                                           (source, '', '0000', '0110'),
                                           (dependent, seed, '1001', '1111'),
                                           (dependent, '', '1001', '1111')]:
            with self.subTest(actual=actual, setup=setup):
                program = self.prepare(model, models.replace('TDI1', 'TDI0'), 2,
                                       'iReset\n' + setup + write + 'iRead c1.value 6; iApply\n'
                                       'iNote [iGetReadData c1.value -bin]\n'
                                       'iNote [iGetMiscompares c1.value -bin]\n')
                mode = ('--model_readback',)
                text = self.run_tool(program, extra=('--debug', *mode))
                self.assertIn(f'iNote 0b{actual}\niNote 0b{mask}', text)
                self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'again.pdl', extra=mode))
                self.assertEqual(text, self.run_tool(program, 'flat.pdl', extra=mode,
                                                      inputs=['--icl', 'debug/MultiTapTop.icl']))
        self.shared_replay(dependent, models, seed + write + 'iRead c1.value[3:1] 4; iApply')
        text, wave = self.shared_replay(dependent, models, seed + write + 'iRead c1.value 9; iApply')
        bad = self.root / 'bad.pdl'
        bad.write_text((self.root / 'source.pdl').read_text().replace('iRead c1.value 9',
                                                                      'iRead c1.value 6'))
        timing = ('--stil', self.root / 'shared.stil', '--stil_timing', '100', '25', '75', '20')
        self.assertIn('STIL TDO mismatch', self.run_tool(bad, ok=False, extra=timing))
        self.assertEqual((self.root / 'result.pdl').read_text(), text)
        self.assertEqual((self.root / 'shared.stil').read_text(), wave)

        # An incidental shift-through load must not become a second
        # requested register on replay of the read and implicit cleanup.
        longer = dependent.replace('ScanRegister value[$W-1:0] { ScanInSource si;',
                                   'ScanRegister prefix[1:0] { ScanInSource si; ResetValue 0; }\n'
                                   ' ScanRegister value[$W-1:0] { ScanInSource prefix[0];', 1)
        self.shared_replay(longer, models, write + 'iRead c1.value 9; iApply')

    def test_shared_restore_group(self):
        for count, setup, value in [(2, 'iState c0.value 1', 0),
                                    (2, 'iWrite c0.value 9; iApply', 8),
                                    (3, 'iWrite c1.value 9; iApply', 8)]:
            with self.subTest(count=count, setup=setup):
                source, models = network((4,) * count, (4,) * count, separate_clocks=True)
                owner = count - 2
                source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                        f"Alias idle = c{owner}.value[0] {{ iApplyEndState 1'b0; }}")
                group = ('iWrite c1.value 9' if count == 2 else
                         'iWrite c0.value 9; iWrite c2.value 9')
                text, wave = self.shared_replay(source, models, setup + '\n' + group +
                                                 '; iApply -together', count, timing=bool(value))
                restore = f'iWrite c{owner}.value 0b{value:04b}'
                self.assertLess(text.index(restore), text.index('iApply -together'))
                self.assertEqual(text.count(restore), 1)
                if count == 3:
                    self.assertEqual(wave.count('"TCK0" = P; "TCK1" = 0; "TCK2" = P;'), 9)
                    changed = group.replace('c2.value 9', 'c2.value 6')
                    restored, split = self.shared_replay(source, models, setup + '\n' + changed +
                                                        '; iApply -together', count)
                    self.assertLess(restored.index(restore), restored.index('iApply -together'))
                    self.check_shared_frame(split, {0: '1001', 2: '0110'}, 6)
                elif value:
                    same = setup + '\niWrite c1.value 8; iApply -together'
                    shared, vectors = self.shared_replay(source, models, same)
                    self.assertEqual(vectors.count('V {'), 40)
                    self.assertIn('iWrite c0.value 0b1000\niWrite c1.value 0b1000\n'
                                  'iApply -together', shared)
                    _, split = self.shared_replay(source, models,
                                                 'iWrite c0.value 8; iWrite c1.value 9; iApply -together')
                    self.check_shared_frame(split, {0: '0001', 1: '1001'}, 5)

    def test_shared_register_end_state(self):
        source, models = network((4, 4), (4, 4), separate_clocks=True)
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c0.value[0] { iApplyEndState 1'b0; }")
        peer = 'iWrite c1.value 9; iApply'
        text, wave = self.shared_replay(source, models, peer)
        self.assertNotIn('c0.', text)
        self.assertEqual(wave.count('"TCK0" = P;'), 1)
        text, _ = self.shared_replay(source, models, 'iWrite c0.value 6; iApply')
        self.assertIn('iWrite c0.value 0b0110', text)
        for later in ('', '\n' + peer):
            text, _ = self.shared_replay(source, models, 'iWrite c0.value 9; iApply' + later)
            self.assertLess(text.index('iWrite c0.value 0b1001'), text.index('iWrite c0.value 0b1000'))
        for hold in ('', 'iTake c0.value[1]; '):
            body = hold + 'iState c0.value 1; ' + peer
            text, _ = self.shared_replay(source, models, body, timing=False)
            self.assertIn('iWrite c0.value 0b0000', text)
        bad = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                           'iReset\niTake c0.value[0]; iState c0.value 1; ' + peer + '\n')
        self.assertIn("iApplyEndState conflicts with reserved", self.run_tool(bad, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_text(), text)

    def test_shared_end_state_replay_boundaries(self):
        source, models = network((4, 4), (4, 4), separate_clocks=True)
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c0.value[0] { iApplyEndState 1'b0; }")
        pair = 'iWrite c0.value 9; iWrite c1.value 9; iApply'
        for body in (pair, 'iWrite c0.value 9; iApply\n' + pair + ' -together'):
            with self.subTest(body=body):
                text, wave = self.shared_replay(source, models, body)
                self.assertEqual(text.count('iWrite c0.value 0b1000'), 1)
                self.assertIn('"TCK1" = P;', wave)
        for body in ('iRead c0.value 0; iApply',
                     'iWrite c0.value 6; iWrite c1.value 6; iApply -together'):
            with self.subTest(body=body):
                self.shared_replay(source, models, 'iState c0.value 1; ' + body, timing=False)
        source = source.replace('Alias idle', "Alias peer = c1.value[0] { "
                                "iApplyEndState 1'b0; } Alias idle")
        self.shared_replay(source, models, 'iState c0.value 1; iState c1.value 1; iApply',
                           timing=False)

    def test_shared_pending_peer_defaults(self):
        source, models = network((4, 4), (4, 4), separate_clocks=True)
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias first = c0.value[0] { iApplyEndState 1'b0; } "
                                "Alias other = c1.value[0] { iApplyEndState 1'b0; }")
        pair = 'iWrite c0.value 9; iWrite c1.value 9; iApply -together\n'
        for owner in (0, 1):
            for request in (f'iWrite c{owner}.value 9; iApply -together',
                            f'iRead c{owner}.value 9; iApply',
                            f'iWrite c{owner}.value 9; iRead c{owner}.value 9; iApply'):
                with self.subTest(request=request):
                    self.shared_replay(source, models, pair + request)

    def test_shared_implicit_opcode_hold(self):
        source, models = network((4, 4), (4, 4), separate_clocks=True)
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c0.value[0] { iApplyEndState 1'b0; }")
        body = ('iTake tap1.INSTRUCTION[0]\niWrite tap1.INSTRUCTION 2; iApply\n'
                'iWrite c0.value 9; iWrite c1.value 9; iApply\niRelease tap1.INSTRUCTION[0]')
        text, _ = self.shared_replay(source, models, body)
        self.assertIn('iTake {tap1.INSTRUCTION[0]}', text)

    def aligned_subset(self, first, last, inversion):
        source, models = network((first, 4, last), (4,) * 3, separate_clocks=True)
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        cell = source.split('Module MultiTapTop')[0].replace('TapCell', 'LastCell')
        if 'i' in inversion:
            cell = cell.replace('ScanInSource si;', 'ScanInSource ~si;')
        if 'o' in inversion:
            cell = cell.replace('Source value[0];', 'Source ~value[0];')
        return cell + source.replace('c2 Of TapCell', 'c2 Of LastCell'), models

    def test_shared_stream_alignment(self):
        for a, b, inv, left, right, stream in [
                (4, 2, '', 13, 3, '1011'), (2, 4, '', 3, 13, '1011'),
                (7, 3, '', 85, 5, '1010101'), (9, 3, '', 341, 5, '101010101'),
                (4, 4, 'i', 9, 6, '1001'), (4, 4, 'o', 9, 9, '1001'),
                (4, 4, 'io', 9, 6, '1001'), (5, 3, 'i', 19, 3, '11001')]:
            with self.subTest(widths=(a, b), inversion=inv):
                model = self.aligned_subset(a, b, inv)
                body = f'iWrite c0.value {left}; iWrite c2.value {right}; iApply'
                text, wave = self.shared_replay(*model, body + ' -together', 3)
                self.assertEqual((text, wave), self.shared_replay(*model, body, 3))
                rows = [r.split('Drives = ')[1] for r in wave.splitlines() if 'V {' in r]
                self.assertEqual(len(rows), 27 + len(stream))
                self.assertEqual(''.join(r[2] for r in rows[-len(stream)-2:-2]), stream)
                self.assertEqual(wave.count('"TCK1" = P;'), 1)
        self.shared_replay(*self.aligned_subset(4, 2, ''),
                           'iTake c2.value[0]; iWrite c2.value 0; iApply\n'
                           'iWrite c0.value 13; iWrite c2.value 3; iApply -together\n'
                           'iRelease c2.value[0]', 3)

    def shared_readback(self, source, models, count, body, *notes):
        for lane in reversed(range(1, count)):
            models = models.replace(f'TDI{lane}', 'TDI0')
        program = self.prepare(source, models, count, 'iReset\n' + body + '\n')
        mode = ('--top_module', 'MultiTapTop', '--model_readback')
        text = self.run_tool(program, extra=('--debug', *mode))
        self.assertEqual([s[8:] for s in text.splitlines() if s.startswith('iNote 0b')],
                         list(notes))
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'again.pdl', extra=mode))
        self.assertEqual(text, self.run_tool(program, 'flat.pdl', extra=mode,
                                            inputs=['--icl', 'debug/MultiTapTop.icl']))
        return text

    def test_shared_subset_capture(self):
        for inv, load in [('', 3), ('o', 3), ('io', 0)]:
            with self.subTest(inv=inv):
                model = self.aligned_subset(4, 2, inv)
                seed = ('iWrite c2.value 2; iApply\n'
                        f'iWrite c0.value 13; iWrite c2.value {load}; ')
                notes = ('\niNote [iGetReadData c2.value -bin]\n'
                         'iNote [iGetMiscompares c2.value -bin]')
                for value, mask in [(2, '00'), (1, '11')]:
                    body = seed + f'iRead c2.value {value}; iApply -together'
                    self.shared_readback(*model, 3, body + notes, '10', mask)
                self.shared_replay(*model, seed + 'iRead c2.value[1] 1; iApply -together', 3)
                self.shared_replay(*model, seed + 'iRead c2.value; iApply -together', 3)
                text, wave = self.shared_replay(*model, seed + 'iRead c2.value 2; iApply -together', 3)
                program = self.root / 'source.pdl'
                program.write_text(program.read_text().replace('iRead c2.value 2', 'iRead c2.value 1'))
                path = self.root / 'shared.stil'
                timing = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
                self.assertIn('STIL TDO mismatch', self.run_tool(program, ok=False, extra=timing))
                self.assertEqual((self.root / 'result.pdl').read_text(), text)
                self.assertEqual(path.read_text(), wave)

    def linked_owners(self, count, drivers):
        source, models = network((4,) * count, (4,) * count, separate_clocks=True)
        source = source.replace('ScanInSource si;', 'ScanInSource si; CaptureSource value;')
        if drivers:
            cell = source.split('Module MultiTapTop')[0].replace('TapCell', 'Dependent')
            cell = cell.replace('ScanInPort si;', 'DataInPort driver[3:0]; ScanInPort si;')
            source = cell.replace('CaptureSource value;', 'CaptureSource driver;') + source
            for lane, driver in drivers.items():
                source = source.replace(f'Instance c{lane} Of TapCell {{',
                    f'Instance c{lane} Of Dependent {{ InputPort driver = c{driver}.q;')
        return source, models

    def read_notes(self, lanes):
        return ''.join(f'\niNote [iGetReadData c{i}.value -bin]\n'
                       f'iNote [iGetMiscompares c{i}.value -bin]' for i in lanes)

    def test_shared_read_order(self):
        for count in range(2, 5):
            model = self.linked_owners(count, {})
            reads = ''.join(f'iRead c{i}.value 0; ' for i in range(count)) + 'iApply'
            self.shared_readback(*model, count, reads + self.read_notes(range(count)),
                                 *(['0000'] * (2 * count)))
            self.shared_replay(*model, 'iWrite c0.value 9; iRead c1.value 0; iApply', count)
        for driver in (0, 2):
            model = self.linked_owners(3, {1: driver})
            seed = f'iWrite c{driver}.value 6; iApply\n'
            write = f'iWrite c{driver}.value 9; '
            self.shared_readback(*model, 3, seed + write + 'iRead c1.value 5; iApply' +
                                 self.read_notes([1]), '0110', '0011')
            for setup in ('', 'iWrite tap1.INSTRUCTION 3; iApply\n',
                          'iTake tap1.INSTRUCTION[0]; iWrite tap1.INSTRUCTION 2; iApply\n'):
                text, _ = self.shared_replay(*model, setup + seed + write +
                                             'iRead c1.value 6; iApply -together' +
                                             ('\niRelease tap1.INSTRUCTION[0]' if 'iTake' in setup else ''), 3)
                self.assertLess(text.index('iRead c1.value'), text.index(f'iWrite c{driver}.value 0b1001'))
                if 'iTake' in setup:
                    self.assertIn('iWrite tap1.INSTRUCTION 0b0100', text)

    def test_shared_dependency_chain(self):
        for count in (3, 4, 6, 8, 12, 16, 17):
            with self.subTest(count=count):
                order = [*range(1, count, 2), *range(0, count, 2)]
                model = self.linked_owners(count, dict(zip(order, order[1:])))
                body = ''.join(f'iRead c{i}.value 0; iWrite c{i}.value {i % 15 + 1}; '
                               for i in range(count)) + 'iApply'
                text = self.shared_readback(*model, count, body + self.read_notes(range(count)),
                                             *(['0000'] * (2 * count)))
                self.assertEqual([int(i) for i in re.findall(r'iRead c(\d+)\.value', text)], order)
                for i in order:
                    self.assertIn(f'iWrite c{i}.value 0b{i % 15 + 1:04b}', text)
                if count in (3, 17):
                    text, wave = self.shared_replay(*model, body, count)
                    self.assertLessEqual(text.count('iApply'), count + 1)
                    self.assertLessEqual(wave.count('V {'), 12 + count * 9)

    def test_shared_alias_dependency(self):
        alias = 'Alias pair[7:0] = c0.value,c2.value { AccessTogether; }'
        for lane, driver in [(1, 0), (0, 1), (2, 1)]:
            source, models = self.linked_owners(3, {lane: driver})
            source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { ' + alias)
            seed = f'iWrite c{driver}.value 6; iApply\n'
            peer = '' if lane == 1 else 'iWrite c1.value 9; '
            body = seed + f'iWrite pair 0x99; iRead c{lane}.value 6; ' + peer + 'iApply'
            self.shared_readback(source, models, 3, body + self.read_notes([lane]), '0110', '0000')
            text, wave = self.shared_replay(source, models, body, 3)
            self.assertIn('iWrite c0.value 0b1001\niWrite c2.value 0b1001', text)
            self.assertIn('iApply -together', text)
            if lane == 1:
                self.assertLess(text.index('iRead c1.value'), text.index('iWrite c0.value 0b1001'))
                self.assertEqual(wave.count('"TCK0" = P; "TCK1" = 0; "TCK2" = P;'), 9)
            changed = body.replace('0x99', '0x96')
            split, _ = self.shared_replay(source, models, changed, 3)
            self.assertIn('iWrite c2.value 0b0110', split)
            self.shared_readback(source, models, 3, changed + self.read_notes([lane]), '0110', '0000')
        self.shared_replay(source, models, 'iWrite pair 0x99; iApply', 3)
        self.shared_replay(source, models, 'iRead pair 0; iApply', 3)

    def test_shared_capture_cycle(self):
        for count in (2, 3):
            last = count - 1
            model = self.linked_owners(count, {0: last, last: 0})
            for peer in (6, 9):
                with self.subTest(count=count, peer=peer):
                    body = ('iRead c0.value 0; iWrite c0.value 9; '
                            f'iRead c{last}.value 0; iWrite c{last}.value {peer}; iApply')
                    self.shared_readback(*model, count, body + self.read_notes([0, last]),
                                         *(['0000'] * 4))
                    text, wave = self.shared_replay(*model, body, count)
                    self.assertEqual(text.count('iApply'), count - 1 + (1 if peer == 9 else 3))
                    self.assertEqual(text.count('iRead c0.value'), 1)
                    self.assertEqual(text.count(f'iRead c{last}.value'), 1)
                    if count == 3:
                        self.assertEqual(wave.count('"TCK1" = P;'), 1)
                    if peer == 6:
                        _, split = self.shared_replay(*model, body + ' -together', count)
                        self.check_shared_frame(split, {0: '1001', last: '0110'}, 6)

    def test_shared_multiple_default_reads(self):
        source, models = self.linked_owners(3, {0: 1, 2: 1})
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c1.value[0] { iApplyEndState 1'b0; }")
        seed = 'iWrite c1.value 9; iApply\n'
        reads = 'iRead c0.value 9; iRead c2.value 9; '
        held = 'iTake tap0.INSTRUCTION[0]; iWrite tap0.INSTRUCTION 2; iApply\n'
        for group in ('iApply', 'iWrite c0.value 9; iWrite c2.value 9; iApply -together'):
            with self.subTest(group=group):
                body = seed + reads + group
                text = self.shared_readback(source, models, 3, body + self.read_notes([0, 2]),
                                            '1001', '0000', '1001', '0000')
                self.assertEqual(text.count('iNote 0b1001'), 2)
                self.assertEqual(text.count('iNote 0b0000'), 2)
                text, wave = self.shared_replay(source, models, held + body +
                                                '\niRelease tap0.INSTRUCTION[0]', 3)
                self.assertIn('iTake {tap0.INSTRUCTION[0]}', text)
                program = self.root / 'source.pdl'
                program.write_text(program.read_text().replace('iRead c2.value 9', 'iRead c2.value 8'))
                path = self.root / 'shared.stil'
                timing = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
                self.assertIn('STIL TDO mismatch', self.run_tool(program, ok=False, extra=timing))
                self.assertEqual((self.root / 'result.pdl').read_text(), text)
                self.assertEqual(path.read_text(), wave)

    def test_shared_alias_with_peer_cleanup(self):
        source, models = self.linked_owners(4, {1: 0})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c2.value { AccessTogether; } '
                                "Alias idle = c3.value[0] { iApplyEndState 1'b0; }")
        seed = 'iWrite c3.value 9; iApply\n'
        for access in ('iWrite pair 0x99; iRead c1.value 0; iApply',
                       'iWrite pair 0x99; iWrite c1.value 6; iRead c1.value 0; iApply',
                       'iWrite c0.value 9; iWrite c2.value 9; iRead c1.value 0; iApply -together'):
            with self.subTest(access=access):
                body = seed + access
                self.shared_replay(source, models, body, 4)
                self.shared_readback(source, models, 4, body + self.read_notes([1]),
                                     '0000', '0000')

    def test_shared_satisfied_peer_default(self):
        source, models = self.linked_owners(3, {0: 1, 2: 1})
        source = source.replace('Module MultiTapTop {', "Module MultiTapTop { "
                                "Alias idle = c1.value[0] { iApplyEndState 1'b0; }")
        for value in (0, 8):
            with self.subTest(value=value):
                seed = ('iWrite c1.value 9; iApply\n'
                        'iRead c0.value 9; iRead c2.value 9; iApply\n') if value else ''
                body = seed + f'iRead c0.value {value}; iRead c2.value {value}; iApply'
                text, wave = self.shared_replay(source, models, body, 3)
                if not value:
                    self.assertEqual(wave.count('"TCK1" = P;'), 1)
                self.shared_readback(source, models, 3, body + self.read_notes([0, 2]),
                                     *([f'{value:04b}', '0000'] * 2))

    def test_shared_alias_read_separate_writes(self):
        source, models = self.linked_owners(3, {1: 0})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c2.value { AccessTogether; }')
        body = 'iRead pair 0; iWrite c0.value 9; iWrite c2.value 6; iApply'
        text, wave = self.shared_replay(source, models, body, 3)
        self.assertIn('iRead c0.value 0b0000\niRead c2.value 0b0000\niApply -together', text)
        self.assertLess(text.index('iRead c2.value'), text.index('iWrite c0.value 0b1001'))
        self.assertIn('iWrite c2.value 0b0110', text)
        self.assertEqual(wave.count('"TCK1" = P;'), 1)
        self.shared_readback(source, models, 3, body + self.read_notes([0, 2]), *(['0000'] * 4))
        _, split = self.shared_replay(source, models, body + ' -together', 3)
        self.check_shared_frame(split, {0: '1001', 2: '0110'}, 6)

    def test_shared_alias_outside_writer(self):
        source, models = self.linked_owners(3, {1: 0})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c2.value { AccessTogether; }')
        for value in (6, 9):
            with self.subTest(value=value):
                body = f'iWrite pair 0x99; iWrite c1.value {value}; iApply'
                text, wave = self.shared_replay(source, models, body, 3)
                self.assertIn(f'iWrite c1.value 0b{value:04b}', text)
                self.assertIn('iWrite c2.value 0b1001\niApply -together', text)
                self.assertEqual(wave.count('V {'), 30 if value == 6 else 21)

    def serial_owners(self, count, width, drivers=None):
        source, models = self.linked_owners(count, drivers or {})
        source = source.replace('ScanRegister value[$W-1:0] { ScanInSource si; CaptureSource value;',
            f'ScanRegister prefix[{width-1}:0] {{ ScanInSource si; CaptureSource prefix; ResetValue 0; }}\n'
            ' ScanRegister value[$W-1:0] { ScanInSource prefix[0]; CaptureSource value;')
        return source, models

    def test_shared_serial_dependencies(self):
        for lane, width in itertools.product((0, 1), (1, 2, 3, 9)):
            peer = 1 - lane
            with self.subTest(lane=lane, width=width):
                model = self.serial_owners(2, width, {peer: lane})
                body = (f'iWrite c{lane}.value 9; iRead c{lane}.value 0; '
                        f'iRead c{peer}.value 0; iWrite c{peer}.value 6; ')
                text, _ = self.shared_replay(*model, body + 'iApply')
                self.assertNotIn(f'iWrite c{lane}.prefix', text)
                self.assertLess(text.index(f'iRead c{peer}.value'), text.index(f'iWrite c{lane}.value'))
                load = 2 if width == 2 else 1
                body += f'iWrite c{lane}.prefix {load}; iRead c{lane}.prefix 0; iApply'
                self.shared_replay(*model, body)
                self.shared_readback(*model, 2, body + self.read_notes([lane, peer]),
                                     *(['0000'] * 4))
        source, models = self.serial_owners(2, 2, {1: 0})
        source = source.replace('CaptureSource value; ResetValue 0; }\n DataOutPort q[$W-1:0] { Source value;',
                                "CaptureSource value; ResetValue 0; }\n DataOutPort q[$W-1:0] { Source 2'b00,prefix;")
        body = ('iTake c0.prefix; iWrite c0.prefix 2; iApply\n'
                'iWrite c0.value 9; iRead c1.value 2; iApply\niRelease c0.prefix')
        self.shared_replay(source, models, body)

    def test_shared_grouped_chains(self):
        for count, invert in itertools.product((2, 3), (False, True)):
            with self.subTest(count=count, invert=invert):
                source, models = self.serial_owners(count, 2)
                if invert:
                    source = source.replace('Source value[0];', 'Source ~value[0];')
                pair = ('iWrite c0.value 9; iWrite c0.prefix 2; iRead c0.value 0; '
                        'iWrite c1.value 9; iWrite c1.prefix 2; iRead c1.prefix 0; iApply')
                self.shared_replay(source, models, pair, count)
                text, wave = self.shared_replay(source, models, pair + ' -together', count)
                rows = [r.split('Drives = ')[1] for r in wave.splitlines() if 'V {' in r]
                stream = ''.join(r[2] for r in rows[-8:-2])
                self.assertEqual(stream, '100101')
                if count == 3:
                    self.assertEqual(wave.count('"TCK2" = P;'), 1)
                changed = pair.replace('c1.prefix 2', 'c1.prefix 1')
                _, split = self.shared_replay(source, models, changed + ' -together', count)
                self.check_shared_frame(split, {0: '100101', 1: '100110'}, 7)
                program = self.root / 'source.pdl'
                seed = 'iWrite c1.prefix 2; iApply\n'
                sliced = seed + pair.replace('iRead c1.prefix 0', 'iRead c1.prefix[1] 1')
                text, wave = self.shared_replay(source, models, sliced + ' -together', count)
                self.assertIn('iRead {c1.prefix[1]} 0b1', text)
                program.write_text(program.read_text().replace('prefix[1] 1', 'prefix[1] 0'))
                path = self.root / 'shared.stil'
                mode = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
                self.assertIn('STIL TDO mismatch', self.run_tool(program, ok=False, extra=mode))
                self.assertEqual(path.read_text(), wave)
                self.assertEqual((self.root / 'result.pdl').read_text(), text)
                body = seed + pair.replace('iRead c1.prefix 0', 'iRead c1.prefix 2') + ' -together'
                self.shared_readback(source, models, count, body +
                                     '\niNote [iGetReadData c1.prefix -bin]', '10')

    def test_shared_cycle_batches(self):
        for count in (4, 8, 32):
            with self.subTest(count=count):
                model = self.linked_owners(count, {i: i ^ 1 for i in range(count)})
                body = ''.join(f'iRead c{i}.value 0; iWrite c{i}.value {9 if i % 4 < 2 else 6}; '
                               for i in range(count)) + 'iApply'
                text, wave = self.shared_replay(*model, body, count)
                self.assertEqual(text.count('iApply'), 3)
                self.assertEqual(wave.count('V {'), 30)
                self.shared_readback(*model, count, body + self.read_notes(range(count)),
                                     *(['0000'] * (2 * count)))
        source, models = self.linked_owners(4, {i: i ^ 1 for i in range(4)})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c1.value { AccessTogether; }')
        body = ('iRead pair 0; iWrite pair 0x99; iRead c2.value 0; iRead c3.value 0; '
                'iWrite c2.value 6; iWrite c3.value 6; iApply')
        text, wave = self.shared_replay(source, models, body, 4)
        self.assertEqual(text.count('iApply'), 3)
        path = self.root / 'shared.stil'
        timing = ('--top_module', 'MultiTapTop', '--stil', path,
                  '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK1', '100', '35', '75', '20')
        self.run_tool(self.root / 'source.pdl', ok=False, extra=timing)
        self.assertEqual(path.read_text(), wave)

    def shared_order_model(self, count=5):
        source, models = self.linked_owners(count, {1: 2, 2: 1})
        source = source.replace('Module MultiTapTop {', """Module MultiTapTop {
 Alias left[7:0] = c1.value,c3.value { AccessTogether; }
 Alias right[7:0] = c2.value,c4.value { AccessTogether; }
 LogicSignal L { c0.q[0] & c2.q[0]; }
 LogicSignal R { c0.q[0] & c1.q[0]; }""")
        source = source.replace('driver = c2.q;', "driver = 3'b000,L;")
        source = source.replace('driver = c1.q;', "driver = 3'b000,R;")
        return source, models

    def test_shared_independent_cycle(self):
        model = self.shared_order_model()
        seed = 'iWrite c3.value 6; iWrite c4.value 6; iApply\niWrite c0.value 1; iApply\n'
        left = 'iRead left 6; iWrite left 0x99; '
        right = 'iRead right 6; iWrite right 0x11; '
        notes = ''.join(f'\niNote [iGetReadData {name} -bin]\niNote [iGetMiscompares {name} -bin]'
                        for name in ('left', 'right'))
        for order in (left + right, right + left):
            with self.subTest(order=order):
                body = seed + order + 'iApply'
                text = self.shared_readback(*model, 5, body + notes, *(['00000110', '00000000'] * 2))
                self.assertLess(text.index('iWrite c0.value 0b0001'), text.index('iRead c1.value'))
                _, wave = self.shared_replay(*model, body, 5)
                actual = self.check_shared_frame(wave, {1: '1001', 2: '1000', 3: '1001', 4: '1000'}, 5)
                self.assertEqual(actual, {1: 'LLLL', 2: 'LLLL', 3: 'LHHL', 4: 'LHHL'})
        source, models = self.linked_owners(3, {1: 0})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c2.value { AccessTogether; }')
        body = 'iWrite pair 0x96; iRead c1.value 0; iApply'
        text, wave = self.shared_replay(source, models, body, 3)
        self.assertLess(text.index('iRead c1.value'), text.index('iWrite c0.value'))
        self.check_shared_frame(wave, {0: '1001', 2: '0110'}, 6)

    def test_shared_independent_prefix(self):
        source, models = self.shared_order_model(8)
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias tail[7:0] = c5.value,c6.value { AccessTogether; }')
        body = ('iWrite c3.value 6; iWrite c4.value 6; iApply\niWrite c0.value 1; iApply\n'
                'iRead tail 0; iWrite c5.value 9; iWrite c6.value 6; '
                'iRead left 6; iWrite left 0x99; iRead right 6; iWrite right 0x11; iApply')
        text, wave = self.shared_replay(source, models, body, 8)
        self.assertLess(text.index('iRead c6.value'), text.index('iWrite c5.value 0b1001'))
        self.assertLess(text.index('iWrite c6.value 0b0110'), text.index('iRead c1.value'))
        self.check_shared_frame(wave, {1: '1001', 2: '1000', 3: '1001', 4: '1000'}, 5)
        notes = ''.join(f'\niNote [iGetReadData {name} -bin]\niNote [iGetMiscompares {name} -bin]'
                        for name in ('tail', 'left', 'right'))
        self.shared_readback(source, models, 8, body + notes, '00000000', '00000000',
                             *(['00000110', '00000000'] * 2))

    def test_shared_order_retry(self):
        source, models = self.shared_order_model()
        seed = 'iWrite c3.value 6; iWrite c4.value 6; iApply\n'
        enable = 'iWrite c0.value 1; '
        groups = 'iRead left 6; iWrite left 0x99; iRead right 6; iWrite right 0x11; '
        notes = ''.join(f'\niNote [iGetReadData {name} -bin]\niNote [iGetMiscompares {name} -bin]'
                        for name in ('left', 'right'))
        for actions in (enable + groups, groups + enable):
            body = seed + actions + 'iApply'
            text = self.shared_readback(source, models, 5, body + notes,
                                        *(['00000110', '00000000'] * 2))
            self.assertEqual(text.count('iNote 0b00000110'), 2)
            text, wave = self.shared_replay(source, models, body, 5)
            for lane in (1, 2):
                self.assertLess(text.index(f'iRead c{lane}.value'), text.index('iWrite c0.value 0b0001'))

    def selector_word(self, width, code):
        base, models = hidden_network(3, separate=True)
        bits = f'{code:0{width}b}'
        source = base.replace('gate[1:0] { ScanInSource si;',
            f"gate[{width-1}:0] {{ ScanInSource si; CaptureSource {width}'b{'0' * width};")
        source = source.replace("gate[0] { 1'b0: gate[0]; 1'b1: value[0]; }",
            f"gate {{ {width}'b{bits}: value[0]; {width}'b{'x' * width}: gate[0]; }}")
        return source, models

    def test_shared_open_selector_writes(self):
        setup = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                 'iWrite c0.gate 1; iApply; ')
        for width, explicit, aligned, slots in [(256, False, False, 510), (500, False, False, 751),
                                                (500, True, False, 751), (500, False, True, 502)]:
            with self.subTest(width=width, explicit=explicit, aligned=aligned):
                source, models = hidden_network(width, separate=True)
                source = source.replace('W = 4;', f'W = {width};')
                word = '0' * (width // 2) + '1' * (width // 2)
                peer = '01' + word[:-2] if aligned else word[::-1]
                body = (setup + ('iWrite c0.gate 1; ' if explicit else '') +
                        f'iWrite c0.value 0b{word}; iWrite c1.value 0b{peer}; iApply -together')
                text, wave = self.shared_replay(source, models, body)
                self.assertEqual(text.count('iApply -together'), 2)
                self.assertEqual(wave.count('V {'), 19 + slots + 5)
                first = word[::-1] + '10'
                self.check_write_frame(wave, {0: first, 1: first if aligned else peer[::-1]}, slots)

    def test_shared_resolved_selector_writes(self):
        source, models = hidden_network(500, separate=True)
        source = source.replace('W = 4;', 'W = 500;')
        setup = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                 'iWrite c0.gate 1; iApply; ')
        zeros, ones = '0' * 250, '1' * 250
        word = zeros + ones
        low = f'iWrite c0.value[249:0] 0b{ones}'
        for request, peer, gate, slots in [
                (low, ones + zeros, '01', 751),
                (low, '01' + word[:-2], '01', 502),
                ('iWrite c0.value 0b' + 'x' * 250 + ones, ones + zeros, '01', 751),
                (low + f'; iWrite c0.value[499:250] 0b{zeros}', ones + zeros, '01', 751),
                (low, '01' + '1' * 498, '01', 750),
                (f'iWrite c0.gate 0; iWrite c0.value 0b{word}', ones + zeros, '00', 752)]:
            with self.subTest(slots=slots, request=request[:22]):
                body = setup + f'{request}; iWrite c1.value 0b{peer}; iApply -together'
                text, wave = self.shared_replay(source, models, body)
                self.assertEqual(text.count('iApply -together'), 2)
                self.assertIn(f'iWrite c0.gate 0b{gate}\niWrite c0.value 0b{word}\n', text)
                self.assertEqual(wave.count('V {'), 19 + slots + 5)
                first = word[::-1] + gate[::-1]
                self.check_write_frame(wave, {0: first, 1: first if slots == 502 else peer[::-1]},
                                       slots)

    def test_shared_selector_fill(self):
        model = hidden_network(16, separate=True)
        model = (model[0].replace('W = 4;', 'W = 16;'), model[1])
        setup = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                 'iWrite c0.gate 1; iApply; ')
        seed = setup + 'iWrite c0.gate 1; iWrite c0.value 0xa55a; iApply; '
        peer = '; iWrite c1.value 0x03f0; iApply -together'
        for request, value in [('iWrite c0.value[0:7] 0xc5', '0xa5a3'),
                               ('iWrite c0.value[7:0] 0bxx0000xx', '0xa542'),
                               ('iWrite c0.value[7:0] 0x3c; iWrite c0.value[3:0] 0xa', '0xa53a')]:
            with self.subTest(request=request):
                self.assertEqual(self.shared_replay(*model, seed + request + peer),
                                 self.shared_replay(*model, seed + 'iWrite c0.value ' + value + peer))
        # A free gate can close to make the suffixes match. Holding it
        # explicitly requires an additional shift.
        for command, gate, slots in [('', '00', 18), ('iWrite c0.gate 1; ', '01', 19)]:
            body = setup + command + 'iWrite c0.value[7:0] 0xff; iWrite c1.value 0x3f; iApply -together'
            text, wave = self.shared_replay(*model, body)
            self.assertIn(f'iWrite c0.gate 0b{gate}\niWrite c0.value', text)
            self.assertEqual(wave.count('V {'), 19 + slots + 5)

    def test_shared_selector_clocks(self):
        gate = hidden_network(3, separate=True)
        word = self.selector_word(3, 5)
        opened = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together\n'
                  'iWrite c0.gate 1; iApply\n')
        held = 'iTake c0.gate[1]; iWrite c0.gate 0; iApply\n'
        for model, setup, stream, prefix, compatible in [
                (gate, opened, '101010', 19, (0, 2)),
                (word, held, '1010101', 38, (0, 1, 4, 5))]:
            for peer in range(8):
                with self.subTest(stream=stream, peer=peer):
                    body = setup + f'iWrite c0.value 5; iWrite c1.value {peer}; iApply -together'
                    if model is word:
                        body += '\niRelease c0.gate[1]'
                    _, wave = self.shared_replay(*model, body)
                    slots = wave.count('V {') - prefix - 5
                    peer_bits = f'{peer:03b}'[::-1]
                    if peer in compatible:
                        self.assertEqual(slots, len(stream))
                        # Both clocks take every bit, with the peer retaining the suffix.
                        streams = dict.fromkeys((0, 1), stream[:-3] + peer_bits)
                    else:
                        streams = {0: stream, 1: peer_bits}
                    self.check_write_frame(wave, streams, slots)
        for model, setup, peer, stream, prefix in [
                (gate, '', 5, '101010', 19),
                (word, held + 'iWrite c0.gate 5; iApply\n', 6, '1010101', 38)]:
            with self.subTest(reverse=stream):
                body = setup + f'iWrite c1.value {peer}; iWrite c0.value 5; iApply -together'
                if model is word:
                    body += '\niRelease c0.gate[1]'
                _, wave = self.shared_replay(*model, body)
                self.check_write_frame(wave, {0: stream, 1: f'{peer:03b}'[::-1]},
                                       wave.count('V {') - prefix - 5)

        # A reserved gate makes the target inaccessible even with both IRs set.
        source, models = gate
        body = opened.replace('iWrite c0.gate 1; iApply',
                              'iTake c0.gate[0]; iState c0.gate 0;')
        program = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                               'iReset\n' + body + 'iWrite c0.value 5; iWrite c1.value 5; iApply -together\n')
        previous = (self.root / 'result.pdl').read_bytes()
        self.assertIn('no schedule within 1 scans', self.run_tool(program, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_bytes(), previous)

    def test_shared_selector_reuse(self):
        model = self.selector_word(3, 5)
        seed = 'iWrite c0.gate 0; iApply\n'
        target = 'iWrite c0.value 5; iApply'
        for opcode, held in itertools.product((None, 3, 4), (False, True)):
            with self.subTest(opcode=opcode, held=held):
                setup = f'iWrite tap0.INSTRUCTION {opcode}; iApply\n' if opcode else ''
                body = seed + target
                if held:
                    body = 'iTake c0.gate[1]; ' + body + '\niRelease c0.gate[1]'
                text, wave = self.shared_replay(*model, setup + body)
                self.assertEqual(text.count('iWrite tap0.INSTRUCTION'), 1)
                self.assertIn(f'iWrite tap0.INSTRUCTION 0b{opcode or 3:04b}', text)
                self.assertEqual(wave.count('V {'), 40)
        for gate, request, vectors in [(5, target, 32),
                                       (0, 'iWrite c1.value 6; ' + target, 58),
                                       (0, 'iWrite c1.value 5; ' + target + ' -together', 50)]:
            with self.subTest(request=request):
                body = seed.replace('gate 0', f'gate {gate}') + request
                text, wave = self.shared_replay(*model, 'iTake c0.gate[1]; ' + body +
                                                '\niRelease c0.gate[1]')
                self.assertEqual(wave.count('V {'), vectors)
                self.assertEqual(text.count('iWrite tap0.INSTRUCTION'), 1)

    def test_shared_selector_words(self):
        for width, code in [(2, 1), (3, 5), (4, 15), (8, 165), (12, 4095), (16, 0xA5A5)]:
            with self.subTest(width=width):
                bits = f'{code:0{width}b}'
                source, models = self.selector_word(width, code)
                body = 'iWrite c0.value 5; iApply'
                text, wave = self.shared_replay(source, models, body)
                self.assertIn(f'iWrite c0.gate 0b{bits}\niApply', text)
                self.assertEqual(wave.count('V {'), 26 + 2 * width)
                if width == 3:
                    pair = 'iWrite c0.value 5; iWrite c1.value 6; iApply -together'
                    text, wave = self.shared_replay(source, models, pair)
                    rows = [r.split('Drives = ')[1] for r in wave.splitlines() if 'V {' in r]
                    stream = ''.join(r[2] for r in rows[-9:-2])
                    self.assertEqual(stream, '1010011')
                    held = 'iTake c0.gate[1]; iWrite c0.gate 0; iApply\n' + body + '\niRelease c0.gate[1]'
                    text, _ = self.shared_replay(source, models, held)
                    program = self.root / 'source.pdl'
                    program.write_text(program.read_text().replace('gate[1]', 'gate[0]'))
                    self.run_tool(program, ok=False)
                    self.assertEqual((self.root / 'result.pdl').read_text(), text)

    def test_shared_joint_selectors(self):
        source, models = hidden_network(3, separate=True)
        source = source.replace('ScanInSource si; ResetValue 0;',
                                "ScanInSource si; CaptureSource 2'b00; ResetValue 0;", 1)
        source = source.replace("ScanMux route SelectedBy gate[0] { 1'b0: gate[0];",
            """ScanRegister next[1:0] { ScanInSource gate[0]; CaptureSource 2'b00; ResetValue 0; }
 LogicSignal both { gate[0] & next[0]; }
 ScanMux route SelectedBy both { 1'b0: next[0];""")
        source = source.replace('ScanRegister value[$W-1:0] { ScanInSource gate[0];',
                                'ScanRegister value[$W-1:0] { ScanInSource next[0];')
        text, wave = self.shared_replay(source, models, 'iWrite c0.value 5; iApply')
        self.assertIn('iWrite c0.gate 0b01\niWrite c0.next 0b01\niApply', text)
        self.assertEqual(wave.count('V {'), 34)

        for gate in ('next', 'gate'):
            with self.subTest(preloaded=gate):
                body = f'iWrite c0.{gate} 1; iApply\niWrite c0.value 5; iApply'
                text, _ = self.shared_replay(source, models, body)
                self.assertIn('iWrite c0.gate 0b01\niWrite c0.next 0b01\niApply', text)

    def test_shared_alias_transit(self):
        for count in (2, 3, 4):
            source, models = self.serial_owners(count, 2)
            source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                    'Alias pair[7:0] = c0.value,c1.value { AccessTogether; }')
            if count == 2:
                for seed in ('', 'iWrite c0.prefix 2; iWrite c1.prefix 2; iApply -together\n'):
                    for mode in ('', ' -together'):
                        with self.subTest(seed=seed, mode=mode):
                            body = seed + 'iRead pair 0; iWrite pair 0x99; iApply' + mode
                            text, _ = self.shared_replay(source, models, body)
                            self.assertEqual(text.count('.prefix '), 2 if seed else 0)
                            self.assertEqual(text.count('.value 0b1001'), 2)
            else:
                with self.subTest(count=count):
                    body = 'iWrite pair 0x99; iWrite c0.prefix 0; iWrite c2.value 6; iApply'
                    text, _ = self.shared_replay(source, models, body, count)
                    self.assertIn('iWrite c0.prefix 0b00', text)
                    self.assertNotIn('iWrite c1.prefix', text)
                    self.assertIn('iWrite c1.value 0b1001\niApply -together', text)
                    self.assertIn('iWrite c2.value 0b0110', text)

    def check_shared_frame(self, wave, streams, slots):
        def signals(group):
            line = next(line for line in wave.splitlines() if line.strip().startswith(group + ' ='))
            return re.findall(r'"(\w+)"', line)
        drives, returns = signals('Drives'), signals('Returns')
        rows = [r for r in wave.splitlines() if 'V {' in r][-slots-5:]
        local = {i: '' for i in streams}
        modes = local.copy()
        compared = local.copy()
        for tick, row in enumerate(rows):
            pulses = {int(i) for i in re.findall(r'"TCK(\d+)" = P', row)}
            pins = dict(zip(drives, row.split('Drives = ')[1].split(';')[0]))
            tdo = dict(zip(returns, row.split('Returns = ')[1].split(';')[0]))
            self.assertTrue(pulses and pulses <= streams.keys())
            for name, value in tdo.items():
                if int(name[3:]) not in pulses:
                    self.assertEqual(value, 'X')
            if tick < 3 or tick >= slots + 3:
                self.assertEqual(pulses, streams.keys())
            for i in pulses:
                modes[i] += pins[f'TMS{i}']
                if 3 <= tick < slots + 3:
                    local[i] += pins['TDI0']
                    compared[i] += tdo[f'TDO{i}']
        self.assertEqual(local, streams)
        for i, stream in streams.items():
            self.assertEqual(modes[i], '100' + '0' * (len(stream) - 1) + '110')
        return compared

    def check_write_frame(self, wave, streams, slots):
        samples = self.check_shared_frame(wave, streams, slots)
        self.assertEqual(samples, {i: 'X' * len(bits) for i, bits in streams.items()})

    def test_shared_independent_subset(self):
        source, models = self.serial_owners(3, 2)
        source = source.replace('Source value[0];', 'Source ~value[0];')
        body = ('iWrite c0.value 9; iWrite c0.prefix 2; iRead c0.value 0; '
                'iWrite c1.value 9; iWrite c1.prefix 1; iRead c1.prefix[1] 0; iApply -together')
        text, wave = self.shared_replay(source, models, body, 3)
        samples = self.check_shared_frame(wave, {0: '100101', 1: '100110'}, 7)
        self.assertEqual(samples, {0: 'HHHHXX', 1: 'XXXXXH'})
        program = self.root / 'source.pdl'
        program.write_text(program.read_text().replace('prefix[1] 0', 'prefix[1] 1'))
        path = self.root / 'shared.stil'
        mode = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
        self.assertIn('STIL TDO mismatch', self.run_tool(program, ok=False, extra=mode))
        self.assertEqual(path.read_text(), wave)
        self.assertEqual((self.root / 'result.pdl').read_text(), text)
        self.shared_readback(source, models, 3, body + '\niNote [iGetReadData c1.prefix -bin]', '0x')
        for width, inv, left, right, streams, slots in [
                (2, '', 13, 1, {0: '1011', 2: '10'}, 4),
                (4, 'i', 9, 9, {0: '1001', 2: '0110'}, 6)]:
            model = self.aligned_subset(4, width, inv)
            group = f'iWrite c0.value {left}; iWrite c2.value {right}; iApply -together'
            _, wave = self.shared_replay(*model, group, 3)
            self.check_shared_frame(wave, streams, slots)

    def test_shared_shift_budget(self):
        source, models = self.serial_owners(3, 2)
        # Each character denotes a run in shift order. The small case keeps
        # its original greedy waveform even though 14 slots would suffice.
        for left, right, run, slots in [('10', '01', 4, 17), ('10', '01', 190, 572),
                                       ('001011', '110110', 75, 602)]:
            with self.subTest(run=run):
                bits = [''.join(bit * run for bit in word) for word in (left, right)]
                model = source.replace('W = 4;', f'W = {len(bits[0])};')
                body = ''.join(f'iWrite c{i}.value 0b{data[::-1]}; '
                               for i, data in enumerate(bits)) + 'iApply -together'
                text, wave = self.shared_replay(model, models, body, 3)
                self.check_write_frame(wave, {i: data + '00' for i, data in enumerate(bits)}, slots)

        # Disjoint loads cannot shrink. Opposite halves shrink from 901
        # to 677 slots, which still exceeds the replay budget.
        program = self.root / 'source.pdl'
        path = self.root / 'shared.stil'
        mode = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
        for run in (450, 225):
            with self.subTest(run=run):
                left = '0' * (450 - run) + '1' * run
                right = '1' * (450 - run) + '0' * run
                program.write_text('iProcsForModule MultiTapTop\niReset\n'
                                   f'iWrite c0.value 0b{left}; iWrite c1.value 0b{right}; '
                                   'iApply -together\n')
                failure = self.run_tool(program, ok=False, extra=mode)
                self.assertIn('shared TAP shift work limit', failure)
                self.assertEqual(path.read_text(), wave)
                self.assertEqual((self.root / 'result.pdl').read_text(), text)

    def test_shared_group_shift_budget(self):
        source, models = self.serial_owners(3, 2)
        a, b = '001011', '110110'

        def request(words, run):
            bits = [''.join(bit * run for bit in word) for word in words]
            body = ''.join(f'iWrite c{i}.value 0b{data[::-1]}; '
                           for i, data in enumerate(bits)) + 'iApply -together'
            return body, {i: data + '00' for i, data in enumerate(bits)}

        # Preserve a successful greedy scan. At width 450 the two distinct
        # leading streams span a 602-slot drive that also fits a third word.
        for words, run, slots in [((a, b, b), 2, 22), ((a, b, b), 75, 602),
                                  ((a, b, a), 75, 602), ((a, a, b), 75, 602),
                                  ((a, b, '001101'), 75, 602)]:
            with self.subTest(words=words, run=run):
                body, streams = request(words, run)
                model = source.replace('W = 4;', f'W = {6 * run};')
                text, wave = self.shared_replay(model, models, body, 3)
                self.assertEqual(wave.count('V {'), 12 + slots + 5)
                self.check_write_frame(wave, streams, slots)

        # The first word needs 227 zeros and the third needs 450 ones.
        # The frame permits only 653 shifts. Preserve the last good outputs.
        body, _ = request((a, b, '111111'), 75)
        program = self.root / 'source.pdl'
        program.write_text('iProcsForModule MultiTapTop\niReset\n' + body + '\n')
        path = self.root / 'shared.stil'
        mode = ('--stil', path, '--stil_timing', '100', '25', '75', '20')
        failure = self.run_tool(program, ok=False, extra=mode)
        self.assertIn('shared TAP shift work limit', failure)
        self.assertEqual(path.read_text(), wave)
        self.assertEqual((self.root / 'result.pdl').read_text(), text)

    def test_shared_independent_all(self):
        for count in (4, 8, 32):
            with self.subTest(count=count):
                model = self.linked_owners(count, {i: i ^ 1 for i in range(count)})
                body = ''.join(f'iRead c{i}.value 0; iWrite c{i}.value {9 if i % 4 < 2 else 6}; '
                               for i in range(count)) + 'iApply -together'
                text, wave = self.shared_replay(*model, body, count)
                self.assertEqual(text.count('iApply -together'), 2)
                self.assertEqual(wave.count('V {'), 23)
                streams = {i: '1001' if i % 4 < 2 else '0110' for i in range(count)}
                samples = self.check_shared_frame(wave, streams, 6)
                self.assertEqual(samples, dict.fromkeys(streams, 'LLLL'))
                self.shared_readback(*model, count, body + self.read_notes(range(count)),
                                     *(['0000'] * (2 * count)))
        body = ('iWrite c0.value 9; iWrite c0.prefix 2; iRead c0.value 0; '
                'iWrite c1.value 9; iWrite c1.prefix 1; iRead c1.prefix 0; iApply -together')
        for setup in ('', 'iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together\n'):
            _, wave = self.shared_replay(*self.serial_owners(2, 2), setup + body)
            self.check_shared_frame(wave, {0: '100101', 1: '100110'}, 7)

    def test_shared_alias_write_cleanup(self):
        source, models = self.serial_owners(3, 2)
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c1.value { AccessTogether; } '
                                "Alias idle = c2.value[0] { iApplyEndState 1'b0; }")
        for mode in ('', ' -together'):
            with self.subTest(mode=mode):
                body = 'iWrite c2.value 9; iApply\niWrite pair 0x96; iApply' + mode
                text, _ = self.shared_replay(source, models, body, 3)
                self.assertEqual(text.count('iWrite c2.value 0b1001'), 1)
                reads = '\niRead c0.value 9; iRead c1.value 6; iRead c2.value 8; iApply'
                self.shared_readback(source, models, 3, body + reads + self.read_notes(range(3)),
                                     '1001', '0000', '0110', '0000', '1000', '0000')

    def test_shared_alias_independent_writers(self):
        source, models = self.linked_owners(8, {i: i ^ 1 for i in range(8)})
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop { '
                                'Alias pair[7:0] = c0.value,c1.value { AccessTogether; }')
        body = 'iWrite pair 0x96; ' + ''.join(f'iWrite c{i}.value 7; ' for i in range(2, 6)) + 'iApply'
        text, wave = self.shared_replay(source, models, body, 8)
        self.assertIn('iWrite c0.value 0b1001\niWrite c1.value 0b0110\niApply -together', text)
        for i in range(2, 6):
            self.assertIn(f'iWrite c{i}.value 0b0111', text)
        for i in (6, 7):
            self.assertEqual(wave.count(f'"TCK{i}" = P;'), 1)

    def test_shared_optional_batch(self):
        for count in (4, 3):
            source, models = network((4,) * count, (4,) * count, separate_clocks=True)
            body = ''.join(f'iWrite c{i}.value 9; ' for i in range(count) if i != 1) + 'iApply'
            with self.subTest(count=count):
                text, wave = self.shared_replay(source, models, body, count)
                self.assertEqual(wave.count('V {'), 10 * count + 1)
                self.assertEqual(wave.count('"TCK1" = P;'), 1)
                self.assertEqual(text.count('iApply'), count)
                self.assertEqual(text.count('iApply -together'), 1)
        for model, request in [
                (source, body.replace('c2.value 9', 'c2.value 6')),
                (source.replace('Module MultiTapTop {', 'Module MultiTapTop { Alias alias0[3:0] = c0.value;'),
                 body.replace('c0.value', 'alias0'))]:
            text, _ = self.shared_replay(model, models, request, 3)
            self.assertNotIn('iApply -together', text)
        held = ('iTake tap0.INSTRUCTION[0]\niWrite tap0.INSTRUCTION 2; iApply\n' +
                body + '\niRelease tap0.INSTRUCTION[0]\niRead c1.value 0; iApply')
        text, _ = self.shared_replay(source.replace('ScanInSource si;',
                                      'ScanInSource si; CaptureSource value;'), models, held, 3)
        self.assertIn('iWrite tap0.INSTRUCTION 0b0100', text)
        self.assertIn('iApply -together', text)

    def test_shared_subset_timing(self):
        source, models = network((4, 4, 4), (4, 4, 4), separate_clocks=True)
        program = self.prepare(source, models.replace('TDI1', 'TDI0').replace('TDI2', 'TDI0'),
                               3, 'iReset\niWrite c0.value 9; iWrite c2.value 9; iApply -together\n')
        path = self.root / 'subset.stil'
        def timing(pin):
            return ('--stil', path, '--stil_timing', '100', '25', '75', '20',
                    '--stil_clock_timing', pin, '100', '35', '75', '20')
        text = self.run_tool(program, extra=timing('TCK1'))
        wave = path.read_bytes()
        self.assertEqual(wave.count(b'"TCK1" = P;'), 1)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                             extra=timing('TCK1')))
        self.assertEqual(path.read_bytes(), wave)
        self.run_tool(program, ok=False, extra=timing('TCK2'))
        self.assertEqual((self.root / 'result.pdl').read_text(), text)
        self.assertEqual(path.read_bytes(), wave)

        program.write_text(program.read_text().replace(' -together', ''))
        self.assertEqual(self.run_tool(program, extra=timing('TCK1')), text)
        serial = self.run_tool(program, extra=timing('TCK2'))
        self.assertNotIn('iApply -together', serial)
        self.assertEqual(serial, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                               extra=timing('TCK2')))

    def test_shared_early_selector_update(self):
        source, models = hidden_network(3, separate=True)
        source = source.replace('ScanInSource si; ResetValue 0;',
                                "ScanInSource si; CaptureSource 2'b01; ResetValue 0;", 1)
        source = source.replace('ScanInSource gate[0];',
                                "ScanInSource gate[0]; CaptureSource 4'b0100;")
        program = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                               'iReset\niWrite c0.value 5; iWrite c1.value 2; iApply -together\n')
        output = self.root / 'result.pdl'
        output.write_text('previous')
        self.assertIn('selector', self.run_tool(program, ok=False))
        self.assertEqual(output.read_text(), 'previous')

    def test_shared_subset_together(self):
        source, models = network((4, 4, 4), (4, 4, 4), separate_clocks=True)
        source = source.replace("ScanInSource si;", "ScanInSource si; CaptureSource value;")
        group = 'iWrite c0.value 9; iWrite c2.value 9; iApply -together'
        text, wave = self.shared_replay(source, models, group, 3)
        self.assertEqual(text.count('iApply -together'), 1)
        self.assertNotIn('tap1.', text)
        self.assertNotIn('c1.', text)
        self.assertEqual(wave.count('"TCK1" = P;'), 1)
        self.assertEqual(wave.count('"TCK0" = P; "TCK1" = 0; "TCK2" = P;'), 9)
        _, split = self.shared_replay(source, models, group.replace('c2.value 9', 'c2.value 6'), 3)
        self.check_shared_frame(split, {0: '1001', 2: '0110'}, 6)
        self.shared_replay(source, models, group + '\niRead c1.value 0; iApply', 3)

    def test_shared_nested_selectors(self):
        source, models = hidden_network(3, separate=True)
        source = source.replace('ScanInSource si; ResetValue 0;',
                                "ScanInSource si; CaptureSource 2'b00; ResetValue 0;", 1)
        previous = 'gate'
        for level in range(1, 5):
            gate = f'g{level}'
            source = source.replace("1'b1: value[0];", f"1'b1: route{level};")
            source = source.replace(f'ScanRegister value[$W-1:0] {{ ScanInSource {previous}[0];',
                f"ScanRegister {gate}[1:0] {{ ScanInSource {previous}[0]; CaptureSource 2'b00; ResetValue 0; }}\n"
                f" ScanMux route{level} SelectedBy {gate}[0] {{ 1'b0: {gate}[0]; 1'b1: value[0]; }}\n"
                f" ScanRegister value[$W-1:0] {{ ScanInSource {gate}[0];")
            previous = gate
            depth = level + 1
            if depth == 4:
                continue
            for peer in (False, True):
                with self.subTest(depth=depth, peer=peer):
                    body = 'iWrite c0.value 5; '
                    body += 'iWrite c1.value 2; iApply -together' if peer else 'iApply'
                    text, wave = self.shared_replay(source, models, body)
                    self.assertEqual(text.count('iApply'), depth + 2)
                    stream = '10' * (depth + 2)
                    self.check_write_frame(wave, dict.fromkeys((0, 1) if peer else (0,), stream),
                                           len(stream))
                    rows = [r.split('Drives = ')[1] for r in wave.splitlines() if 'V {' in r]
                    end = len(rows) - len(stream) - 5
                    for shifts in range(2 * depth, 0, -2):
                        self.assertEqual(''.join(r[2] for r in rows[end-shifts-2:end-2]),
                                         '10' * (shifts // 2))
                        end -= shifts + 5
                    self.assertEqual(end, 12)
            if depth == 2:
                wide = source.replace('c1 Of TapCell { Parameter W = 3;',
                                      'c1 Of TapCell { Parameter W = 5;')
                pair = 'iWrite c0.value 5; iWrite c1.value 16; iApply -together'
                _, wave = self.shared_replay(wide, models, pair)
                self.check_write_frame(wave, {0: '10101010', 1: '00001'},
                                       wave.count('V {') - 28 - 5)
                for model, hold in [(source, 'iTake c0.gate[0]; iState c0.gate 0; '),
                                    (source.replace("CaptureSource 2'b00;", '', 1), '')]:
                    program = self.prepare(model, models.replace('TDI1', 'TDI0'), 2,
                                           'iReset\n' + hold + body + '\n')
                    output = self.root / 'result.pdl'
                    output.write_text('previous')
                    self.run_tool(program, ok=False)
                    self.assertEqual(output.read_text(), 'previous')

    def test_shared_selector_setup(self):
        source, models = hidden_network(3, separate=True)
        for peer, stream in [(None, '101010'), (0, '101000'), (2, '101010')]:
            with self.subTest(peer=peer):
                body = 'iWrite c0.value 5; '
                body += 'iApply' if peer is None else f'iWrite c1.value {peer}; iApply -together'
                text, wave = self.shared_replay(source, models, body)
                self.assertIn('iWrite c0.gate 0b01\niApply\n', text)
                self.assertEqual(text.count('iApply'), 3)
                self.assertEqual(wave.count('"TCK0" = P; "TCK1" = 0;'), 28 if peer is None else 7)
                rows = [r.split('Drives = ')[1] for r in wave.splitlines() if 'V {' in r]
                self.assertEqual(len(rows), 30)
                self.assertEqual(''.join(r[2] for r in rows[-8:-2]), stream)

    def test_shared_tdi_setup_from_reset(self):
        source, models = hidden_network(3, separate=True)
        for body in ('iWrite c0.gate 2; iWrite c1.value 4; iApply -together;',
                     'iWrite c1.value 3; iApply;',
                     'iWrite c0.gate 2; iWrite c1.value 2; iApply;'):
            with self.subTest(body=body):
                program = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                                       'iReset; ' + body + '\n')
                text = self.run_tool(program, extra=('--debug',))
                self.assertIn('iWrite tap1.INSTRUCTION 0b0011', text)
                self.assertIn('iWrite c1.value 0b', text)
                if '-together' in body:
                    self.assertEqual(text.count('iApply -together'), 2)
                elif 'c0' not in body:
                    self.assertNotIn('tap0.', text)
                    self.assertNotIn('c0.', text)
                self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
                self.assertEqual(text, self.run_tool(program, 'flat.pdl',
                                                      inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_shared_tdi_parks_unrequested_owner(self):
        source, models = network((4, 4, 4), (4, 4, 4), separate_clocks=True)
        models = models.replace('TDI1', 'TDI0').replace('TDI2', 'TDI0')
        program = self.prepare(source, models, 3,
                               'iReset; iWrite c0.value 9; iWrite c2.value 6; iApply;\n')
        text = self.run_tool(program, extra=('--debug',))
        self.assertNotIn('tap1.', text)
        self.assertNotIn('c1.', text)
        self.assertIn('iWrite c0.value 0b1001', text)
        self.assertIn('iWrite c2.value 0b0110', text)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))
        self.assertEqual(text, self.run_tool(program, 'flat.pdl',
                                              inputs=['--icl', 'debug/MultiTapTop.icl']))

    def test_shared_tdi_partial_setup(self):
        source, models = hidden_network(3, separate=True)
        program = self.prepare(source, models.replace('TDI1', 'TDI0'), 2,
                               'iReset; iWrite tap0.INSTRUCTION 3; iApply; '
                               'iWrite c0.gate 2; iWrite c1.value 4; iApply -together;\n')
        text = self.run_tool(program)
        self.assertEqual(text.count('iWrite tap0.INSTRUCTION'), 1)
        self.assertEqual(text.count('iWrite tap1.INSTRUCTION'), 1)
        self.assertEqual(text.count('iApply -together'), 1)
        self.assertEqual(text, self.run_tool(self.root / 'result.pdl', 'replay.pdl'))

    def test_shared_hidden_clocks(self):
        ir = 'iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
        seed = ('iWrite c0.gate 1; iApply; iTake c0.value; '
                'iWrite c0.value 11; iWrite c0.gate 2; iApply; ')
        for width, values in ((3, range(8)), (7, (20, 22))):
            source, models = hidden_network(width, separate=True)
            state = (f'iWrite c0.gate 2; iWrite c1.value {1 << (width - 1)}; iApply -together; '
                     'iTake c0.value; iState c0.value 11; ')
            for value in values:
                end = (f'iWrite c0.gate 0; iWrite c1.value {value}; '
                       'iApply -together; iRelease c0.value;')
                with self.subTest(width=width, value=value, logical=True):
                    text, _ = self.shared_replay(source, models, ir + state + end, timing=False)
                    self.assertNotIn('iWrite c0.value', text)
                with self.subTest(width=width, value=value, logical=False):
                    text, wave = self.shared_replay(source, models, ir + seed + end)
                    self.assertEqual(text.count('iWrite c0.value 0b1011'), 1)
                    if value != 22:  # Seven common ticks already cover the hidden bits.
                        self.assertIn('iTake c0.value', text)
                        self.assertIn('iRelease c0.value', text)
                    slots = wave.count('V {') - 35
                    if value in (1, 22):
                        self.assertEqual(slots, max(6, width))
                        streams = dict.fromkeys((0, 1), '110100'.zfill(width))
                    else:
                        streams = {0: '110100', 1: f'{value:0{width}b}'[::-1]}
                    self.check_write_frame(wave, streams, slots)
                if width == 3 and value == 0:
                    swapped = source.replace('c0 Of HiddenCell { Parameter W = 4;',
                                             'c0 Of TapCell { Parameter W = 3;').replace(
                        'c1 Of TapCell { Parameter W = 3;', 'c1 Of HiddenCell { Parameter W = 4;')
                    body = (seed + end).replace('c0.', 'temp.').replace('c1.', 'c0.').replace(
                        'temp.', 'c1.')
                    with self.subTest(swapped=True):
                        text, wave = self.shared_replay(swapped, models, ir + body)
                        self.assertEqual(text.count('iWrite c1.value 0b1011'), 1)
                        self.check_write_frame(wave, {0: '000', 1: '110100'}, wave.count('V {') - 35)

    def test_shared_hidden_peer_fill(self):
        for held, word, peer in (('[3:1]', '101x', 0), ('[0]', 'xxx1', 7)):
            with self.subTest(held=held):
                body = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                        'iWrite c0.gate 2; iWrite c1.value 4; iApply -together; '
                        f'iTake c0.value{held}; iState c0.value 0b{word}; '
                        f'iWrite c0.gate 0; iWrite c1.value {peer}; iApply -together; '
                        f'iRelease c0.value{held};')
                text, _ = self.shared_replay(*hidden_network(3, separate=True), body, timing=False)
                self.assertIn(f'iTake {{c0.value{held}}}\niState c0.value 0b{word}\n', text)
                self.assertTrue(text.endswith(f'iApply -together\niRelease {{c0.value{held}}}\n'))
                self.assertNotIn('iWrite c0.value', text)

    def test_shared_partial_hidden_coincident(self):
        body = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                'iWrite c0.gate 1; iApply; iTake c0.value[1]; '
                'iWrite c0.value 11; iWrite c0.gate 2; iApply; '
                'iWrite c0.gate 0; iWrite c1.value 0; iApply -together; iRelease c0.value[1];')
        text, wave = self.shared_replay(*hidden_network(3, separate=True), body)
        self.assertIn('iTake {c0.value[1]}\niWrite c0.value 0b1011', text)
        self.assertTrue(text.endswith('iApply -together\niRelease {c0.value[1]}\n'))
        # Holding only bit 1 lets both TAPs use five coincident shifts.
        self.assertEqual(wave.count('V {'), 40)
        self.check_write_frame(wave, {0: '10000', 1: '10000'}, 5)

    def test_shared_partial_hidden_clocks(self):
        for width, peer, slices in [(3, 4, ('0',)), (3, 0, ('3:1',)),
                                    (3, 6, ('3', '1')), (7, 20, ('3:2', '0'))]:
            with self.subTest(width=width, peer=peer, slices=slices):
                names = [f'c0.value[{part}]' for part in slices]
                take = ''.join(f'iTake {name}; ' for name in names)
                release = ''.join(f'iRelease {name}; ' for name in names)
                body = ('iWrite tap0.INSTRUCTION 3; iWrite tap1.INSTRUCTION 3; iApply -together; '
                        f'iWrite c0.gate 1; iApply; {take}'
                        'iWrite c0.value 11; iWrite c0.gate 2; iApply; '
                        f'iWrite c0.gate 0; iWrite c1.value {peer}; iApply -together; {release}')
                text, wave = self.shared_replay(*hidden_network(width, separate=True), body)
                self.assertEqual(text.count('iWrite c0.value'), 1)
                before, after = text.split('iWrite c0.value 0b1011')
                self.assertEqual([line for line in before.splitlines() if line.startswith('iTake')],
                                 [f'iTake {{{name}}}' for name in names])
                self.assertEqual(after.split('iApply -together\n')[-1].splitlines(),
                                 [f'iRelease {{{name}}}' for name in names])
                self.check_write_frame(wave, {0: '110100', 1: f'{peer:0{width}b}'[::-1]},
                                       wave.count('V {') - 35)

    def test_shared_tdi_hidden_hold(self):
        # 110100 on TDI loads 00 into the gate, 1011 into hidden storage
        # and 001 into the shorter peer. The seventh tick case adds a prefix.
        for peer, value in ((3, 1), (7, 22)):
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
                wave = self.root / 'state.stil'
                wave.write_text('previous')
                mode = ('--stil', wave, '--stil_timing', '100', '25', '75', '20')
                self.assertIn('unsupported STIL operation iState',
                              self.run_tool(program, extra=mode, ok=False))
                self.assertEqual(text, (self.root / 'result.pdl').read_text())
                self.assertEqual(wave.read_text(), 'previous')
                self.assertEqual(text, self.run_tool(program))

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
