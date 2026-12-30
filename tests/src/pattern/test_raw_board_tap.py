#!/usr/bin/env python3
"""Board TAP scheduling on independent and cascaded serial paths."""
import re
import unittest

import test_tap_pdl_replay as tap
from test_multiple_tap_scheduling import network

FIXTURE = tap.FIXTURE.parent / 'tessent_hierarchical_tap'


def stil_timing_events(text):
    tables = {}
    for name, period, waveforms in re.findall(
            r'WaveformTable (\w+) \{\s+Period \'(\d+)ns\';\s+Waveforms \{\n(.*?)\n    \}',
            text, re.S):
        pulse = re.search(r"P \{ '0ns' D; '(\d+)ns' U; '(\d+)ns' D;", waveforms)
        strobe = re.search(r"LHX \{ '(\d+)ns' L/H/X;", waveforms)
        tables[name] = (int(period), tuple(map(int, pulse.groups())) if pulse else (),
                        int(strobe[1]))
    now, levels, edges, compares = 0, {}, [], []
    for line in text.split('Pattern TapPatterns {', 1)[1].splitlines():
        if match := re.fullmatch(r'  W (\w+);', line):
            period, pulse, strobe = tables[match[1]]
        elif match := re.fullmatch(r'  V \{ (.*?)Drives = ([01]+); Returns = ([LHX]+); \}', line):
            for name, value in re.findall(r'"(\w+)" = ([01P]);', match[1]):
                if value == 'P':
                    edges.extend(((now + pulse[0], name, '1'), (now + pulse[1], name, '0')))
                    value = '0'
                elif value != levels.get(name, '0'):
                    edges.append((now, name, value))
                levels[name] = value
            if set(match[3]) != {'X'}:
                compares.append((now + strobe, match[2], match[3]))
            now += period
        elif line.strip() not in ('', 'Stop;', '}'):
            raise AssertionError(f'unexpected STIL row {line}')
    return now, sorted(edges), compares


class RawBoardTap(unittest.TestCase):
    setUp = tap.TapPdlReplay.setUp
    run_tool = tap.TapPdlReplay.run_tool

    def board(self, wiring, shared_tms=False):
        board = FIXTURE / wiring / 'board.icl'
        if shared_tms:
            text = board.read_text().replace('TMSPort MSB;', '').replace(' MSB;', ' MSA;')
            board = self.root / 'test_board.icl'
            board.write_text(text)
        self.inputs = ['--top_module', 'Board', '--icl',
                       FIXTURE / 'singleA/complete.icl', FIXTURE / 'singleB/complete.icl', board]
        for lane in 'AB':
            self.inputs += ['--bsdl', 'Probe' + lane, FIXTURE / ('Probe' + lane + '.bsdl')]

    def source(self, body):
        path = self.root / 'source.pdl'
        path.write_text('iPDLLevel 1\niProcsForModule Board\niReset\n' + body)
        return path

    def shared_input_board(self, cross_reset=False, active_low_tlr=False,
                           shared_tdi=True, shared_tms=False):
        self.board('board_distinct', shared_tms)
        chip_a, chip_b, board = (path.read_text() for path in self.inputs[3:6])
        chip_b = chip_b.replace('ScanRegister value[3:0] {',
                                'ScanRegister value[3:0] { CaptureSource value;')
        if shared_tdi:
            board = board.replace('ScanInPort DINB; ', '').replace('DINB', 'DINA')
        if active_low_tlr:
            chip_a = chip_a.replace('ToResetPort tlr;',
                                    'ToResetPort tlr { ActivePolarity 0; }')
            chip_a = re.sub(r'Source (~?)fsm\.tlr;',
                            lambda match: 'Source ' + ('' if match[1] else '~') + 'fsm.tlr;',
                            chip_a)
        if cross_reset:
            chip_a = chip_a.replace('Module ChipA {',
                                    'Module ChipA { DataOutPort trigger { Source tapA.trigger; }')
            chip_a = chip_a.replace('Module ProbeA_bsdl_tap {',
                                    'Module ProbeA_bsdl_tap { DataOutPort trigger { Source INSTRUCTION[0]; }')
            chip_b = chip_b.replace('Module ChipB {',
                                    'Module ChipB { ResetPort extraReset { ActivePolarity 0; }')
            chip_b = chip_b.replace('InputPort reset = TRSTB;', 'InputPort reset = extraReset;')
            board = board.replace('Module Board {', """Module Board {
DataMux PeerReset SelectedBy cA.trigger { 1'b0 : RSB; 1'b1 : 1'b0; }""")
            board = board.replace('InputPort TRSTB = RSB;',
                                  'InputPort TRSTB = RSB; InputPort extraReset = PeerReset;')
        for index, name, data in ((3, 'chipA.icl', chip_a), (4, 'chipB.icl', chip_b),
                                   (5, 'board.icl', board)):
            path = self.root / name
            path.write_text(data)
            self.inputs[index] = path

    def test_shared_inputs_keep_separate_raw_tap_state_and_stil_clocks(self):
        body = """iScan -ir IFB 4 -si 3 -so 1; iApply
iScan IFB 4 -si 10 -so 0; iApply
iScan -ir IFA 4 -si 15 -so 1; iApply
iScan IFA 1 -si 1 -so 0; iApply
iScan IFB 4 -si 10 -so 10; iApply
"""
        stil = self.root / 'shared.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'CKB', '200', '50', '150', '40')
        for shared_tdi, shared_tms in ((True, False), (False, True), (True, True)):
            with self.subTest(shared_tdi=shared_tdi, shared_tms=shared_tms):
                self.shared_input_board(shared_tdi=shared_tdi, shared_tms=shared_tms)
                source = self.source(body)
                pdl = self.run_tool(source, extra=('--physical_pdl',))
                self.assertEqual(pdl, self.midpoint_replay(source, mode=timing, stil=stil))
                waveform = stil.read_text()
                for pin, count in (('DINA', 1), ('DINB', int(not shared_tdi)),
                                   ('MSA', 1), ('MSB', int(not shared_tms))):
                    self.assertEqual(waveform.count(f'"{pin}" In;'), count)
                rows = re.findall(
                    r'V \{ "CKA" = ([P0]); "CKB" = ([P0]); Drives = [01]+; Returns = ([LHX]{2});',
                    waveform)
                expected = [('0', 'P', 'X' + bit) for bit in 'HLLLLLLL']
                expected += [('P', '0', bit + 'X') for bit in 'HLLLL']
                expected += [('0', 'P', 'X' + bit) for bit in 'LHLH']
                self.assertEqual([row for row in rows if row[2] != 'XX'], expected)
                self.assertEqual(len(rows), 46)
                self.assertEqual(re.findall(r'^  W (\w+);', waveform, re.M),
                                 ['TapWaveform', 'TapWaveform1', 'TapWaveform', 'TapWaveform1'])
                observed = self.source(body + 'iNote [iGetReadData IFB -bin]\n'
                                       'iNote [iGetReadData IFA -bin]\niNote [iGetStatus]\n')
                output = self.midpoint_replay(observed, mode=('--physical_pdl', '--model_readback'))
                self.assertTrue(output.endswith('iNote 0b1010\niNote 0b0\niNote 0\n'))

    def test_shared_tdi_respects_active_low_tap_reset(self):
        self.shared_input_board(active_low_tlr=True)
        source = self.source("""iScan -ir IFA 4 -si 15 -so 1; iApply
iScan IFA 1 -si 1 -so 0; iApply
iScan IFB 32 -si 0 -so 0x10000003; iApply
""")
        output = self.midpoint_replay(source, mode=('--physical_pdl',))
        self.assertEqual(output.count('iApply\n'), 3)

    def test_shared_tdi_rejects_a_peer_reset_driven_by_the_active_tap(self):
        self.shared_input_board(cross_reset=True)
        source = self.source("""iScan -ir IFB 4 -si 3 -so 1; iApply
iScan IFB 4 -si 10 -so 0; iApply
iScan -ir IFA 4 -si 15 -so 1; iApply
iScan IFB 4 -si 10 -so 0; iApply
""")
        previous = self.root / 'result.pdl'
        previous.write_text('previous result')
        stil = self.root / 'shared.stil'
        stil.write_text('previous STIL')
        for flags in (('--physical_pdl',),
                      ('--stil', stil, '--stil_timing', '100', '25', '75', '20')):
            error = self.run_tool(source, extra=flags, ok=False)
            self.assertIn('shared TAP input cannot isolate reset', error)
            self.assertEqual(previous.read_text(), 'previous result')
            self.assertEqual(stil.read_text(), 'previous STIL')

    def test_shared_tdi_grouped_logical_scans(self):
        self.shared_input_board()
        setup = 'iWrite cA.tapA.INSTRUCTION 3; iWrite cB.tapA.INSTRUCTION 3; iApply -together\n'
        source = self.source(setup + 'iWrite cA.a.value 9; iWrite cB.a.value 9; iApply -together\n')
        timing = ('--stil', 'joint.stil', '--stil_timing', '100', '25', '75', '20')
        result = self.run_tool(source, extra=timing)
        self.assertEqual(result.count('iApply -together'), 2)
        waveform = (self.root / 'joint.stil').read_text()
        self.assertEqual(waveform.count('"DINA" In;'), 1)
        self.assertIn('"CKA" = P; "CKB" = P;', waveform)
        self.assertEqual(result, self.run_tool(self.root / 'result.pdl', 'again.pdl', extra=timing))
        self.assertEqual(waveform, (self.root / 'joint.stil').read_text())
        conflict = self.source(setup + 'iWrite cA.a.value 9; iWrite cB.a.value 6; iApply -together\n')
        path = self.root / 'joint.stil'
        joint = self.midpoint_replay(conflict, mode=timing, stil=path)
        self.assertEqual(joint.count('iApply -together'), 2)
        rows = [line for line in path.read_text().splitlines() if 'V {' in line]
        for clock, bits in [('CKA', '1001'), ('CKB', '0110')]:
            stream = ''.join(r.split('Drives = ')[1][2] for r in rows[-8:-2]
                             if f'"{clock}" = P;' in r)
            self.assertEqual(stream, bits)
        self.assertIn('"CKA" = P; "CKB" = P;', rows[-2])

    def test_shared_tdi_isolated_logical_writes(self):
        self.shared_input_board()
        stil = self.root / 'isolated.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        skew = ('--stil_clock_timing', 'CKB', '200', '50', '150', '40')
        one = self.source('iWrite cA.a.value 3; iApply\n')
        text = self.midpoint_replay(one, mode=timing, stil=stil)
        self.assertNotIn('cB.', text)
        # The reset release clocks both TAPs once.
        self.assertEqual(stil.read_text().count('"CKB" = P;'), 1)
        pair = 'iWrite cA.a.value 9; iWrite cB.a.value 6; iApply'
        for extra in ((), skew):
            text = self.midpoint_replay(self.source(pair), mode=timing + extra, stil=stil)
            self.assertIn('iWrite cA.a.value 0b1001', text)
            self.assertIn('iWrite cB.a.value 0b0110', text)
            wave = stil.read_bytes()
            self.assertIn(b'"CKA" = P; "CKB" = 0;', wave)
            self.assertIn(b'"CKA" = 0; "CKB" = P;', wave)
            self.assertEqual(wave.count(b'"CKA" = P; "CKB" = P;'), 1)
            if extra:
                self.run_tool(self.source(pair + ' -together'), ok=False, extra=timing + extra)
                self.assertEqual(wave, stil.read_bytes())
            else:
                joint = self.midpoint_replay(self.source(pair + ' -together'), mode=timing, stil=stil)
                self.assertIn('iApply -together', joint)
        same = self.source(pair.replace('value 6', 'value 9') + ' -together')
        self.run_tool(same, ok=False, extra=timing + skew)
        generated = self.midpoint_replay(same, mode=timing, stil=stil)
        wave = stil.read_bytes()
        rise = ('--stil_clock_timing', 'CKB', '100', '35', '75', '20')
        self.run_tool(same, ok=False, extra=timing + rise)
        self.assertEqual(stil.read_bytes(), wave)
        self.assertEqual((self.root / 'result.pdl').read_text(), generated)
        read = self.source(pair + '\niRead cB.a.value 6; iApply\niNote [iGetReadData cB.a.value -bin]\n')
        self.assertIn('iNote 0b0110', self.midpoint_replay(read, mode=('--model_readback',)))

    def test_shared_tdi_logical_compare_is_not_a_precondition(self):
        self.shared_input_board()
        body = 'iWrite cB.a.value 6; iApply\niRead cB.a.value 5; iApply\n'
        text = self.midpoint_replay(self.source(body))
        self.assertIn('iRead cB.a.value 0b0101', text)
        notes = 'iNote [iGetReadData cB.a.value -bin]\niNote [iGetMiscompares cB.a.value -bin]\n'
        actual = self.midpoint_replay(self.source(body + notes), mode=('--model_readback',))
        self.assertIn('iNote 0b0110\niNote 0b0011', actual)
        stil = self.root / 'compare.stil'
        stil.write_text('previous vectors')
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        self.assertIn('STIL TDO mismatch', self.run_tool(self.source(body), ok=False, extra=timing))
        self.assertEqual(stil.read_text(), 'previous vectors')
        self.assertEqual((self.root / 'result.pdl').read_text(), actual)

    def test_shared_tdi_setup_preserves_read_origin(self):
        self.shared_input_board()
        chip = self.inputs[4]
        source = chip.read_text().replace(
            'Module ProbeB_bsdl_tap {',
            'Module ProbeB_bsdl_tap { DataOutPort trigger[3:0] { Source INSTRUCTION; }')
        source = source.replace('Module TapCell {', 'Module TapCell { DataInPort driver[3:0];')
        source = source.replace('Instance a Of TapCell {',
                                'Instance a Of TapCell { InputPort driver = tapA.trigger;')
        chip.write_text(source.replace('CaptureSource value;', 'CaptureSource driver;'))
        mode = ('--model_readback',)
        read = 'iRead cB.a.value 3; iApply\niNote [iGetReadData cB.a.value -bin]\n'
        explicit = self.source('iWrite cB.tapA.INSTRUCTION 3; iApply\n' + read)
        text = self.run_tool(explicit, extra=mode)
        self.assertIn('iNote 0b0011', text)
        self.assertIn('capture', self.run_tool(self.source(read), ok=False, extra=mode))
        self.assertEqual((self.root / 'result.pdl').read_text(), text)
        self.run_tool(self.source('iRead cB.a.value[3:1] 1; iApply\n'), extra=mode)

    def test_shared_tdi_rejects_multiple_raw_applies(self):
        self.shared_input_board()
        body = 'iScan -ir IFA 4 -si 15; iScan -ir IFB 4 -si 15; iApply\n'
        self.assertIn('shared TAP input requires one raw scan per apply',
                      self.run_tool(self.source(body), ok=False))
        board = self.inputs[5]
        model = board.read_text()
        board.write_text(model.replace('Module Board {',
                                       "Module Board { DataInPort marker; "
                                       "Alias held = marker { iApplyEndState 1'b1; }"))
        self.assertIn('shared TAP input cannot use iApplyEndState',
                      self.run_tool(self.source('iApply\n'), ok=False))
        board.write_text(model.replace('TCKPort CKB;\n', '')
                         .replace(' = CKB;', ' = CKA;').replace('Port CKB;', 'Port CKA;'))
        self.assertIn('shared TAP input requires separate TCK and TDO pins',
                      self.run_tool(self.source('iScan -ir IFA 4 -si 15; iApply\n'),
                                    ok=False))

    def test_shared_tms_stil_requires_targeted_scans_and_isolated_reset(self):
        stil = self.root / 'shared.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        previous = self.root / 'result.pdl'
        previous.write_text('previous result')
        stil.write_text('previous STIL')
        for reset, body, diagnostic in (
                (False, 'iWrite cA.a.value 3; iApply', 'one raw scan per apply'),
                (False, 'iScan -ir IFA 4 -si 15; iScan -ir IFB 4 -si 15; iApply',
                 'one scan per apply'),
                (True, 'iScan -ir IFA 4 -si 15; iApply', 'cannot isolate reset')):
            with self.subTest(body=body, reset=reset):
                self.shared_input_board(cross_reset=reset, shared_tdi=False, shared_tms=True)
                self.assertIn(diagnostic, self.run_tool(self.source(body), extra=timing, ok=False))
                self.assertEqual(previous.read_text(), 'previous result')
                self.assertEqual(stil.read_text(), 'previous STIL')

        self.board('board_shared', shared_tms=True)
        source = self.source('iScan -ir IFA 4 -si 15; iApply')
        self.assertIn('requires separate TCK and TDO pins',
                      self.run_tool(source, extra=timing, ok=False))
        self.assertEqual(previous.read_text(), 'previous result')
        self.assertEqual(stil.read_text(), 'previous STIL')

    def midpoint_replay(self, source, mode=(), procedure=None, stil=None):
        pdl = ['--pdl', procedure] if procedure else []
        text = self.run_tool(source, inputs=self.inputs + pdl, extra=('--debug', *mode))
        waveform = stil.read_bytes() if stil is not None else None
        flat = ['--icl', 'debug/Board.icl']
        generated = self.root / 'result.pdl'
        for program, result, inputs in ((source, 'flat.pdl', flat + pdl),
                                        (generated, 'again.pdl', self.inputs),
                                        (generated, 'flat-again.pdl', flat)):
            self.assertEqual(text, self.run_tool(program, result, inputs=inputs, extra=mode))
            if stil is not None:
                self.assertEqual(stil.read_bytes(), waveform)
        return text

    def test_tessent_distinct_clock_exports(self):
        self.board('board_distinct')
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule Board\niCall oracle\n')
        directory = FIXTURE / 'board_distinct'
        physical = ('--physical_pdl',)
        active = (*physical, '--active_tck_period', '100')
        prefix = 'iPDLLevel 0\niProcsForModule Board\niReset\n'
        for procedure, flags, wait in (
                ('BoardWait', physical, '-time 250ns'),
                ('BoardWait', active, '3 -tck'),
                ('BoardCount', physical, '3 -tck'),
                ('BoardCount', active, '3 -tck')):
            with self.subTest(procedure=procedure, flags=flags):
                text = self.midpoint_replay(call, flags, directory / (procedure + '.pdl'))
                self.assertEqual(text, prefix + f'iRunLoop {wait}\n')

        # Tessent scheduled B first. Replaying each exported scan must
        # leave its peer idle, with no extra load or capture comparison.
        text = self.midpoint_replay(call, physical, directory / 'BoardFree.pdl')
        expected = prefix
        for lane, bits in (('B', '0010'), ('A', '0001')):
            expected += (f'iWrite c{lane}.tapA.INSTRUCTION 0b0100\n'
                         f'iRead c{lane}.tapA.INSTRUCTION 0b0001\niApply\n'
                         f'iWrite c{lane}.a.value 0b{bits}\niApply\n')
        self.assertEqual(text, expected)

    def test_forwarded_board_controls(self):
        self.board('boardA')
        source = self.source('iScan -ir IFA 4 -si 3 -so 1; iApply')
        expected = self.midpoint_replay(source)
        board = (FIXTURE / 'boardA/board.icl').read_text()
        bridge = '''Module Link {
          TMSPort ms; ToTMSPort out { Source ms; }
          TRSTPort rst; ToTRSTPort tr { Source rst; }
        }
        '''
        wired = board.replace('Instance cA', '''Instance bridge Of Link {
          InputPort ms = MSA; InputPort rst = RSA;
        }
        Instance cA''').replace('TMSA = MSA', 'TMSA = bridge.out').replace(
            'TRSTA = RSA', 'TRSTA = bridge.tr')
        design = self.root / 'forward.icl'
        self.inputs[self.inputs.index(FIXTURE / 'boardA/board.icl')] = design
        for link in (bridge, bridge.replace(' { Source ms; }', ';')):
            design.write_text(link + wired)
            self.assertEqual(expected, self.midpoint_replay(source))
        for pin in ('ms', 'rst'):
            design.write_text(bridge.replace('Source ' + pin, 'Source ~' + pin) + wired)
            self.assertIn('non-inverted', self.run_tool(source, ok=False))
            self.assertEqual(expected, (self.root / 'result.pdl').read_text())

    def test_fixed_tap_control_routes(self):
        model = (FIXTURE / 'singleA/complete.icl').read_text().replace('Module ChipA {', 'Module Board {')
        design = self.root / 'board.icl'
        design.write_text(model)
        self.inputs = ['--top_module', 'Board', '--icl', design, '--bsdl', 'ProbeA', FIXTURE / 'ProbeA.bsdl']
        source = self.source('iWrite a.value 9; iApply\n')
        stil = self.root / 'access.stil'
        mode = ('--stil', stil, '--stil_timing', '100', '20', '70', '10')
        expected = self.midpoint_replay(source, mode=mode, stil=stil)
        self.assertIn('iWrite a.value 0b1001', expected)
        reference = stil.read_bytes()
        self.assertIn('Drives = \'"TRSTA" + "TMSA" + "TDIA"\';', stil.read_text())
        # Async reset without TCK, then idle, select/capture/shift/update IR
        # and DR. Instruction 0011 and payload 1001 enter LSB first.
        rows = re.findall(r'"TCKA" = ([0P]); Drives = ([01])([01])([01]);', stil.read_text())
        self.assertEqual(rows[0], ('0', '0', '0', '0'))
        self.assertEqual([(clk, rst) for clk, rst, _, _ in rows[1:]], [('P', '1')] * 20)
        self.assertEqual(''.join(row[2] for row in rows[1:]), '0' + '1100' + '000110' + '100' + '000110')
        self.assertEqual(''.join(rows[i][3] for i in (6, 7, 8, 9, 15, 16, 17, 18)), '11001001')

        for pin in ('TMS', 'TRST'):
            for forwarded in (False, True):
                with self.subTest(pin=pin, forwarded=forwarded):
                    wire = pin + 'A'
                    mux = "DataMux gate SelectedBy en {1'b0:1'b0; 1'b1:" + wire + ";}"
                    if forwarded:
                        bridge = (f'Module Bridge {{ {pin}Port {wire}; DataInPort en; {mux} '
                                  f'To{pin}Port f {{ Source gate; }} }}\n')
                        setup = f"Instance b Of Bridge {{ InputPort {wire}={wire}; InputPort en=1'b1; }}"
                        path = 'b.f'
                    else:
                        bridge, setup, path = '', "LogicSignal en {1'b1;} " + mux, 'gate'
                    routed = bridge + model.replace('Module Board {', 'Module Board { ' + setup).replace(
                        f'InputPort {pin.lower()} = {wire};', f'InputPort {pin.lower()} = {path};')
                    design.write_text(routed)
                    self.assertEqual(self.midpoint_replay(source, mode=mode, stil=stil), expected)
                    self.assertEqual(stil.read_bytes(), reference)
                    flat = self.root / 'debug/Board.icl'
                    self.assertEqual(expected, self.run_tool(source, 'again/out.pdl',
                                                            inputs=['--icl', flat], extra=('--debug', *mode)))
                    self.assertEqual(flat.read_bytes(), (self.root / 'again/debug/Board.icl').read_bytes())
                    if not forwarded:
                        variable = routed.replace("LogicSignal en {1'b1;}", "DataInPort en {DefaultLoadValue 1'b1;}")
                        design.write_text(variable)
                        self.assertIn('board pin', self.run_tool(source, ok=False))
                        # Both rows match en=1. The first one owns the route.
                        wildcard, exact = f"1'bx:{wire};", "1'b1:1'b0;"
                        rows_text = f"1'b0:1'b0; 1'b1:{wire};"
                        design.write_text(routed.replace(rows_text, wildcard + exact))
                        self.assertEqual(expected, self.midpoint_replay(source, mode=mode, stil=stil))
                        self.assertEqual(stil.read_bytes(), reference)
                        design.write_text(routed.replace(rows_text, exact + wildcard))
                        self.assertIn('board pin', self.run_tool(source, ok=False))
                    # Tied-low TRST prevents access. Tied-high TRST masks assertion.
                    for level in ('0', '1'):
                        wrong = routed.replace("en=1'b1", "en=1'b0").replace("en {1'b1;", "en {1'b0;")
                        design.write_text(wrong.replace("1'b0:1'b0", "1'b0:1'b" + level))
                        self.assertIn('board pin', self.run_tool(source, ok=False, extra=('--debug', *mode)))
                        self.assertEqual((self.root / 'result.pdl').read_text(), expected)
                        self.assertEqual(stil.read_bytes(), reference)

    def test_independent_inserted_taps_replay_separate_applies(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        inputs = ['--icl', tap.ROOT / 'tests/src/pattern/timed_tap_board.icl',
                  corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                  corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        source = self.root / 'inserted.pdl'
        body = """iPDLLevel 1
iProcsForModule TimedTaps
iReset
iScan -ir ifA 4 -si 0 -so 1; iApply
iScan -ir ifB 4 -si 15 -so 1; iApply
iScan ifB 1 -si 1 -so 0; iApply
iScan -ir ifA 4 -si 15 -so 1; iApply
iScan ifA 1 -si 0 -so 0; iApply
"""
        source.write_text(body)
        for mode in ((), ('--physical_pdl',)):
            expected = self.run_tool(source, inputs=inputs, extra=('--debug', *mode))
            self.assertEqual(expected.count('iApply\n'), 5)
            self.assertIn('iScan -ir ifA 4 -si 0b0000 -so 0b0001', expected)
            self.assertIn('iScan ifB 1 -si 0b1 -so 0b0', expected)
            flat = ['--icl', 'debug/TimedTaps.icl']
            self.assertEqual(expected, self.run_tool(source, 'flat.pdl', inputs=flat, extra=mode))
            self.assertEqual(expected, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                                     inputs=flat, extra=mode))
        failures = (
            (body.replace('ifB 1 -si 1 -so 0', 'ifB 1 -si 1 -so 1'),
             'expected 1, observed 0'),
            (body.replace('ifA 4 -si 0 -so 1; iApply', 'ifA 4 -si 0 -so 1'),
             'physical raw TAP scans require one scan per apply'),
            (body.replace('iScan ifB 1', 'iScan ifA 1', 1),
             'raw TAP data requires a known complete register route'),
        )
        for program, diagnostic in failures:
            source.write_text(program)
            error = self.run_tool(source, inputs=inputs, extra=('--physical_pdl',), ok=False)
            self.assertIn(diagnostic, error)
        shared_input = self.root / 'shared_tdi.icl'
        shared_input.write_text(inputs[1].read_text().replace('  ScanInPort diB;\n', '')
                                .replace('diB', 'diA'))
        source.write_text(body)
        self.assertEqual(expected, self.run_tool(
            source, inputs=['--icl', shared_input, *inputs[2:]],
            extra=('--debug', '--physical_pdl')))
        self.assertEqual(expected, self.run_tool(
            self.root / 'result.pdl', 'shared-replay.pdl', inputs=flat,
            extra=('--physical_pdl',)))

    def test_three_device_cascade_uses_only_prefix_to_return(self):
        self.board('board_cascade')
        raw = self.source("""iScan -ir IFC 12 -si 0xf2f -so 0x111; iApply
iScan IFC 34 -si 0 -so 0x20000006; iApply
iNote [iGetReadData IFC -bin]
iScan -ir IFB 8 -si 0x2f -so 0x11; iApply
iScan IFB 33 -si 0 -so 0x20000006; iApply
iScan IFC 34 -si 0 -so 0x4000000c; iApply
iNote [iGetReadData IFC -bin]
""")
        text = self.midpoint_replay(raw, ('--physical_pdl', '--model_readback'))
        self.assertEqual([line for line in text.splitlines() if line.startswith('iNote 0b')],
                         [f'iNote 0b{word:034b}' for word in (0x20000006, 0x4000000c)])

    def test_three_device_cascade_configures_instruments(self):
        self.board('board_cascade')
        text = self.midpoint_replay(self.source(
            'iWrite cA.a.value 5; iApply\niWrite cC.a.value 12; iApply\n'
            'iWrite cB.a.value 10; iApply\n'))
        c = next(frame for frame in text.split('iApply\n') if 'iWrite cC.a.value 0b1100' in frame)
        self.assertIn('iWrite cA.tapA.BOUNDARY 0b0', c)
        self.assertIn('iWrite cB.tapA.BOUNDARY 0b0', c)
        b = next(frame for frame in text.split('iApply\n') if 'iWrite cB.a.value 0b1010' in frame)
        self.assertNotIn('iWrite cC.', b)

    def test_exported_independent_devices_reject_joint_write(self):
        for wiring in ('board_shared', 'board_distinct'):
            with self.subTest(wiring=wiring):
                self.board(wiring)
                source = self.source('iWrite cA.a.value 5; iWrite cB.a.value 10; iApply -together\n')
                err = self.run_tool(source, ok=False)
                self.assertIn('one scan load', err)

                reads = self.source('iRead cA.a.value; iRead cB.a.value; iApply -together\n')
                output = self.run_tool(reads)
                self.assertIn('iRead cA.a.value', output)
                self.assertIn('iRead cB.a.value', output)

    def test_shared_clock_serial_chain_with_only_final_return(self):
        self.board('board_serial')
        raw = self.source('iScan -ir IFC 12 -si 0xf2f -so 0x111; iApply\n'
                          'iScan IFC 34 -si 0 -so 0x20000006; iApply\n'
                          'iNote [iGetReadData IFC -bin]\n')
        text = self.midpoint_replay(raw, ('--physical_pdl', '--model_readback'))
        self.assertIn(f'iNote 0b{0x20000006:034b}', text)
        instrument = self.source('iWrite cA.a.value 5; iApply\n'
                                 'iWrite cC.a.value 12; iApply\n'
                                 'iWrite cB.a.value 10; iApply\n')
        logical = self.midpoint_replay(instrument)
        self.assertIn("iWrite cB.tapA.BYPASS 0b0", logical)
        for lane, value in [('A',5), ('B',10), ('C',12)]:
            self.assertIn(f'iWrite c{lane}.a.value 0b{value:04b}', logical)

    def test_shared_serial_chain_held_bypass(self):
        self.board('board_serial')
        source = self.source('iTake cB.tapA.INSTRUCTION; iWrite cB.tapA.INSTRUCTION 15; iApply\n'
                             'iWrite cC.a.value 10; iApply\n')
        result = self.midpoint_replay(source)
        self.assertIn('iWrite cB.tapA.BYPASS 0b0', result)
        self.assertIn('iWrite cC.a.value 0b1010', result)

    def test_branched_returns_split_an_ordinary_apply(self):
        self.board('board_cascade')
        original = FIXTURE / 'board_cascade/board.icl'
        fork = self.root / 'fork.icl'
        fork.write_text(original.read_text().replace('TDIA = cB.TDOB', 'TDIA = cA.TDOA'))
        self.inputs[self.inputs.index(original)] = fork
        writes = 'iWrite cB.a.value 10; iWrite cC.a.value 3; iApply'
        text = self.midpoint_replay(self.source(writes + '\niRead cB.a.value; iRead cC.a.value; iApply\n'))
        self.assertIn('iWrite cB.a.value 0b1010', text)
        self.assertIn('iWrite cC.a.value 0b0011', text)
        self.assertIn('iRead cB.a.value 0bxxxx', text)
        self.assertIn('iRead cC.a.value 0bxxxx', text)
        self.assertIn('one scan load', self.run_tool(self.source(writes + ' -together\n'), ok=False))
        self.check_vendor_cascade(FIXTURE / 'board_cascade/fork.pdl')
        ir = 'iWrite cA.tapA.INSTRUCTION 0b0100'
        mixed = self.midpoint_replay(self.source(ir + '; ' + writes + '\n'))
        self.assertEqual([line for line in mixed.splitlines()
                          if line.startswith('iWrite cA.tapA.INSTRUCTION ')][-1], ir)

    def check_vendor_cascade(self, procedure):
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule Board\niCall verify\n')
        return self.midpoint_replay(call, ('--physical_pdl',), procedure)

    def test_tessent_three_device_cascade_procedures(self):
        for wiring in ('board_cascade', 'board_serial'):
            with self.subTest(wiring=wiring):
                self.board(wiring)
                procedure = FIXTURE / wiring / 'result.pdl'
                self.check_vendor_cascade(procedure)
                wrong = self.root / 'wrong.pdl'
                wrong.write_text(procedure.read_text().replace('iRead  cB.tapA.BYPASS 0b0',
                                                               'iRead  cB.tapA.BYPASS 0b1', 1))
                err = self.run_tool(self.root / 'call.pdl', inputs=self.inputs + ['--pdl', wrong],
                                    extra=('--physical_pdl',), ok=False)
                self.assertIn('expected 1, observed 0', err)

    def test_midpoint_instrument_writes(self):
        self.board('board_midpoint')
        source = FIXTURE / 'board_midpoint/source.pdl'
        text = self.midpoint_replay(source)
        first = text.index('iWrite cA.a.value 0b0101')
        last = text.index('iWrite cB.a.value 0b1010')
        self.assertLess(first, last)
        self.assertIn('iApply\n', text[first:last])
        downstream = next(frame for frame in text.split('iApply\n')
                          if 'iWrite cB.a.value 0b1010' in frame)
        self.assertRegex(downstream, r'(?m)^iWrite cA\..+ 0b[01]+$')

    def test_midpoint_tessent_instruction_and_data_frames(self):
        self.board('board_midpoint')
        oracle = FIXTURE / 'board_midpoint/result.pdl'
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule Board\niCall test\n')
        text = self.midpoint_replay(call, procedure=oracle)

        # Tessent uses SAMPLE (one boundary bit in A) while accessing B.
        # Normalize only PDL whitespace, full-width slice spelling and order
        # within an apply. The four physical frame boundaries are significant.
        def frames(program):
            result, frame = [], set()
            for line in program.splitlines():
                tokens = line.split()
                if tokens[:1] in (['iRead'], ['iWrite']):
                    operation, name, bits = tokens
                    frame.add((operation, name.split('[')[0], bits))
                elif tokens == ['iApply']:
                    result.append(frame)
                    frame = set()
            return result

        expected = frames(oracle.read_text())
        actual = frames(text)
        self.assertEqual(len(expected), 4)
        self.assertEqual(len(actual), len(expected))
        for got, wanted in zip(actual, expected):
            self.assertTrue(wanted <= got, (wanted, got))
            for op, name, value in got - wanted:
                self.assertEqual((op, name.rsplit('.', 1)[-1], value),
                                 ('iRead', 'INSTRUCTION', '0b0001'))

    def test_midpoint_raw_serial_order_and_capture(self):
        self.board('board_midpoint')
        # In the complete DINA-to-DOUTB path, A supplies the most significant
        # bits of each PDL word. Reversing IDCODE and BYPASS in the two IRs
        # moves the known zero BYPASS capture between the two ends of the DR.
        idcode = 0x10000003
        scans = f"""iScan -ir IFB 8 -si 0xf2 -so 0x11; iApply
iScan IFB 33 -si 0 -so {idcode}; iApply
iNote [iGetReadData IFB -bin]
iScan -ir IFB 8 -si 0x2f -so 0x11; iApply
iScan IFB 33 -si 0 -so {idcode << 1}; iApply
iNote [iGetReadData IFB -bin]
"""
        text = self.midpoint_replay(self.source(scans), ('--physical_pdl', '--model_readback'))
        self.assertEqual([line for line in text.splitlines() if line.startswith('iNote 0b')],
                         [f'iNote 0b{idcode:033b}', f'iNote 0b{idcode << 1:033b}'])

        setup = 'iScan -ir IFB 8 -si 0xf2 -so 0x11; iApply\n'
        for wrong in (idcode << 1, (1 << 32) | idcode):
            with self.subTest(wrong=wrong):
                source = self.source(setup + f'iScan IFB 33 -si 0 -so {wrong}; iApply\n')
                err = self.run_tool(source, extra=('--physical_pdl',), ok=False)
                self.assertIn('expected', err)
                self.assertIn('observed', err)

    def test_stil_cascade_emits_the_selected_prefix_and_return(self):
        self.board('board_midpoint')
        idcode = 0x10000003
        frames = (
            ('-ir IFB', 8, 0xF2, 0x11),
            ('IFA', 1, 1, 0),
            ('IFB', 33, 0, idcode),
            ('-ir IFB', 8, 0x2F, 0x11),
            ('IFA', 32, 0, idcode),
            ('IFB', 33, 0, idcode << 1),
        )
        body = ''.join(f'iScan {target} {width} -si {load} -so {value}; iApply\n'
                       for target, width, load, value in frames)
        source = self.source(body)
        pdl = self.run_tool(source, 'physical.pdl', extra=('--physical_pdl',))
        stil = self.root / 'cascade.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        self.assertEqual(pdl, self.run_tool(source, extra=('--debug', *timing)))
        reference = stil.read_text()
        self.assertEqual(reference.count('"DINA" In;'), 1)
        drives = re.search(r"Drives = '([^']+)';", reference)[1]
        din = re.findall(r'"([^"]+)"', drives).index('DINA')
        self.assertIn('Returns = \'"DOUTA" + "DOUTB"\';', reference)
        observed = [(a, b, bits[din], compare) for a, b, bits, compare in re.findall(
            r'V \{ "CKA" = ([0P]); "CKB" = ([0P]); Drives = ([01]+); Returns = ([LHX]{2});',
            reference) if compare != 'XX']
        expected = []
        for target, width, load, value in frames:
            midpoint = target == 'IFA'
            for tdi, tdo in zip(reversed(f'{load:0{width}b}'),
                                reversed(f'{value:0{width}b}')):
                compare = 'H' if tdo == '1' else 'L'
                expected.append(('P', '0' if midpoint else 'P', tdi,
                                 compare + 'X' if midpoint else 'X' + compare))
        self.assertEqual(observed, expected)

        flat = ['--icl', 'debug/Board.icl']
        for inputs, program in ((flat, source), (self.inputs, self.root / 'result.pdl'),
                                (flat, self.root / 'result.pdl')):
            self.assertEqual(pdl, self.run_tool(program, 'replayed.pdl',
                                               inputs=inputs, extra=timing))
            self.assertEqual(stil.read_text(), reference)
        bad = self.root / 'wrong.pdl'
        bad.write_text(source.read_text().replace(f'-so {idcode};', f'-so {idcode ^ 1};', 1))
        self.assertIn('expected 0, observed 1', self.run_tool(bad, ok=False, extra=timing))
        duration, edges, strobes = stil_timing_events(reference)
        cycles = sum(width + (6 if target.startswith('-ir') else 5)
                     for target, width, _, _ in frames)
        first_scan = duration - cycles * 100
        scan_time = {tick // 100 * 100 for tick, pin, _ in edges
                     if tick >= first_scan and pin == 'CKB'}
        for rise, fall, strobe in ((35, 80, 20), (20, 70, 15)):
            with self.subTest(rise=rise, fall=fall, strobe=strobe):
                skew = (*timing, '--stil_clock_timing', 'CKB',
                        '100', str(rise), str(fall), str(strobe))
                self.assertEqual(pdl, self.midpoint_replay(source, mode=skew, stil=stil))
                want_edges = sorted((tick // 100 * 100 + (rise if edge == '1' else fall)
                                     if tick // 100 * 100 in scan_time and pin == 'CKB'
                                     else tick, pin, edge) for tick, pin, edge in edges)
                want_strobes = [(tick // 100 * 100 + strobe if care[1] != 'X' else tick,
                                 drives, care) for tick, drives, care in strobes]
                self.assertEqual(stil_timing_events(stil.read_text()),
                                 (duration, want_edges, want_strobes))
        waveform = stil.read_text()
        grouped = self.root / 'grouped.pdl'
        grouped.write_text(source.read_text().replace('iApply', 'iApply -together', 1))
        self.assertIn('matching timing', self.run_tool(grouped, ok=False, extra=skew))
        self.assertEqual((self.root / 'result.pdl').read_text(), pdl)
        self.assertEqual(stil.read_text(), waveform)
        for diagnostic, profile in (
                ('common period', ('200', '35', '80', '20')),
                ('upstream falling edge', ('100', '75', '90', '20')),
                ('upstream falling edge', ('100', '80', '90', '20')),
                ('strobe before every active', ('100', '50', '90', '30'))):
            with self.subTest(profile=profile):
                self.assertIn(diagnostic, self.run_tool(source, ok=False, extra=(
                    *timing, '--stil_clock_timing', 'CKB', *profile)))
                self.assertEqual((self.root / 'result.pdl').read_text(), pdl)
                self.assertEqual(stil.read_text(), waveform)

    def test_stil_skew_parks_a_third_clock_on_a_midpoint_scan(self):
        self.board('board_cascade')
        source = self.source('iScan -ir IFB 8 -si 0xf2 -so 0x11; iApply\n'
                             'iScan IFB 33 -si 0 -so 0x10000003; iApply\n')
        stil = self.root / 'midpoint.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        pdl = self.run_tool(source, extra=timing)
        duration, edges, compares = stil_timing_events(stil.read_text())
        start = duration - (8 + 6 + 33 + 5) * 100
        skew = (*timing, '--stil_clock_timing', 'CKB', '100', '35', '80', '15',
                '--stil_clock_timing', 'CKC', '200', '50', '150', '15')
        self.assertEqual(pdl, self.midpoint_replay(source, mode=skew, stil=stil))
        want_edges = sorted((tick // 100 * 100 + (35 if edge == '1' else 80)
                             if tick >= start and pin == 'CKB' else tick, pin, edge)
                            for tick, pin, edge in edges)
        want_compares = [(tick - 5, drives, care) for tick, drives, care in compares]
        self.assertEqual(stil_timing_events(stil.read_text()),
                         (duration, want_edges, want_compares))
        self.assertTrue(all(pin != 'CKC' for tick, pin, _ in edges if tick >= start))
        previous = stil.read_bytes()
        invalid = self.root / 'late.pdl'
        invalid.write_text(source.read_text() + 'iScan -ir IFC 12 -si 0xf2f -so 0x111; iApply\n')
        self.assertIn('common period', self.run_tool(invalid, ok=False, extra=skew))
        self.assertEqual((self.root / 'result.pdl').read_text(), pdl)
        self.assertEqual(stil.read_bytes(), previous)

    def test_stil_cascade_uses_only_the_exposed_final_return(self):
        self.board('board_serial')
        source = self.source('iScan -ir IFC 12 -si 0xf2f -so 0x111; iApply\n'
                             'iScan IFC 34 -si 0 -so 0x20000006; iApply\n')
        expected = self.run_tool(source, 'physical.pdl', extra=('--physical_pdl',))
        stil = self.root / 'tail.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        self.assertEqual(expected, self.run_tool(source, extra=('--debug', *timing)))
        text = stil.read_text()
        self.assertIn('Returns = \'"DOUTC"\';', text)
        self.assertEqual(text.count(' In;'), 4)
        self.assertEqual(text.count(' Out;'), 1)
        self.assertEqual(len(re.findall(r'Returns = [LH];', text)), 46)
        self.assertEqual(expected, self.run_tool(
            self.root / 'result.pdl', 'flat.pdl', inputs=['--icl', 'debug/Board.icl'],
            extra=timing))
        self.assertEqual(stil.read_text(), text)

    def test_stil_skew_preserves_three_device_final_return(self):
        self.board('board_cascade')
        board = self.root / 'final.icl'
        board.write_text(re.sub(r'^ +(?:ScanOutPort DOUT[AB]|ScanInterface IF[AB]) .+\n',
                                '', self.inputs[5].read_text(), flags=re.M))
        self.inputs[5] = board
        source = self.source('iScan -ir IFC 12 -si 0xf2f -so 0x111; iApply\n'
                             'iScan IFC 34 -si 0 -so 0x20000006; iApply\n')
        stil = self.root / 'tail.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        pdl = self.run_tool(source, extra=timing)
        duration, edges, compares = stil_timing_events(stil.read_text())
        self.assertEqual(len(compares), 46)
        start = duration - (12 + 6 + 34 + 5) * 100
        skew = (*timing, '--stil_clock_timing', 'CKB', '100', '35', '80', '20',
                '--stil_clock_timing', 'CKC', '100', '45', '90', '22')
        self.assertEqual(pdl, self.midpoint_replay(source, mode=skew, stil=stil))
        text = stil.read_text()
        self.assertIn('Returns = \'"DOUTC"\';', text)
        times = {'CKB': {'1': 35, '0': 80}, 'CKC': {'1': 45, '0': 90}}
        want_edges = sorted((tick // 100 * 100 + times[pin][edge]
                             if tick >= start and pin in times else tick, pin, edge)
                            for tick, pin, edge in edges)
        self.assertEqual(stil_timing_events(text), (duration, want_edges,
                         [(tick + 2, drives, care) for tick, drives, care in compares]))

    def test_stil_cascade_accepts_an_unequal_idle_peer(self):
        self.board('board_midpoint')
        source = self.source('iScan -ir IFA 4 -si 15 -so 1; iApply\n')
        stil = self.root / 'midpoint.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        self.run_tool(source, extra=(*timing, '--stil_clock_timing',
                                     'CKB', '200', '50', '150', '40'))
        text = stil.read_text()
        self.assertNotIn('W TapWaveform1;', text)
        data = text.split('Pattern TapPatterns {', 1)[1]
        compares = re.findall(r'V \{ "CKA" = P; "CKB" = 0; .* Returns = ([LH])X;', data)
        self.assertEqual(compares, ['H', 'L', 'L', 'L'])

    def test_stil_cascade_ordinary_writes_replay_on_flat_icl(self):
        self.board('board_midpoint')
        source = self.source('iWrite cA.a.value 5; iApply\niWrite cB.a.value 10; iApply\n')
        stil = self.root / 'writes.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        expected = self.run_tool(source, extra=('--debug', *timing))
        self.assertIn('iWrite cA.a.value 0b0101\n', expected)
        self.assertIn('iWrite cB.a.value 0b1010\n', expected)
        wave = stil.read_text()
        output = self.run_tool(self.root / 'result.pdl', 'flat.pdl',
                               inputs=['--icl', 'debug/Board.icl'], extra=timing)
        self.assertEqual(output, expected)
        self.assertEqual(stil.read_text(), wave)
        self.assertIn('matching timing', self.run_tool(source, ok=False, extra=(
            *timing, '--stil_clock_timing', 'CKB', '100', '35', '80', '20')))
        self.assertEqual(stil.read_text(), wave)

    def test_midpoint_downstream_write_preserves_upstream_instrument(self):
        self.board('board_midpoint')
        # The original instrument has no CaptureSource. Use explicit
        # self-capture here to observe the retained state of both devices.
        for lane in 'AB':
            original = FIXTURE / ('single' + lane) / 'complete.icl'
            source = original.read_text()
            reg = 'ScanRegister value[3:0] {'
            self.assertEqual(source.count(reg), 1)
            feedback = self.root / ('feedback' + lane + '.icl')
            feedback.write_text(source.replace(reg, reg + ' CaptureSource value;'))
            self.inputs[self.inputs.index(original)] = feedback
        program = self.source('''iWrite cA.a.value 5; iApply
iWrite cB.a.value 10; iApply
iRead cA.a.value 5; iApply
iNote [iGetReadData cA.a.value -bin]
iRead cB.a.value 10; iApply
iNote [iGetReadData cB.a.value -bin]
''')
        output = self.midpoint_replay(program, ('--model_readback',))
        self.assertEqual([line for line in output.splitlines() if line.startswith('iNote 0b')],
                         ['iNote 0b0101', 'iNote 0b1010'])

    def test_midpoint_partial_read_keeps_the_requested_logical_comparison(self):
        self.board('board_midpoint')
        program = self.source('iWrite cB.a.value 10; iApply\niRead cB.a.value[1] 1; iApply\n')
        output = self.midpoint_replay(program)
        reads = [line.split()[1:] for line in output.splitlines()
                 if line.startswith('iRead ') and 'cB.a.value' in line]
        self.assertEqual(reads, [['{cB.a.value[1]}', '0b1']])
        strict = self.run_tool(self.root / 'result.pdl', 'strict.pdl', extra=('--physical_pdl',),
                               ok=False)
        self.assertIn('expected 1, observed x', strict)

    def test_midpoint_scan_cannot_ignore_taken_storage_on_the_same_clock(self):
        self.board('board_midpoint')
        original = FIXTURE / 'singleA/complete.icl'
        source = original.read_text()
        receiver = '   Instance a Of TapCell {'
        self.assertEqual(source.count(receiver), 1)
        extra = self.root / 'extra.icl'
        extra.write_text(source.replace(receiver, """   Instance extra Of TapCell {
      InputPort reset = TRSTA;
      InputPort clock = TCKA;
      InputPort si = TDIA;
      InputPort select = 1'b1;
      InputPort capture = 1'b0;
      InputPort shift = 1'b1;
      InputPort update = 1'b1;
   }
""" + receiver))
        self.inputs[self.inputs.index(original)] = extra
        program = self.source('iTake cA.extra.value\niScan -ir IFB 8 -si 0xf2 -so 0x11; iApply\n')
        error = self.run_tool(program, extra=('--physical_pdl',), ok=False)
        self.assertIn('cA.extra.value', error)

        # The same unused return and clock are legal when all of this
        # receiver's storage events are disabled at the source.
        active = extra.read_text()
        for control in ('shift', 'update'):
            active = active.replace(f"InputPort {control} = 1'b1;",
                                    f"InputPort {control} = 1'b0;")
        extra.write_text(active)
        output = self.run_tool(program, extra=('--physical_pdl',))
        self.assertIn('iScan -ir IFB 8 -si 0b11110010 -so 0b00010001', output)

    def test_tessent_two_chip_raw_procedure(self):
        oracle = FIXTURE / 'board_shared/raw.pdl'
        call = self.root / 'call.pdl'
        call.write_text('iPDLLevel 1\niProcsForModule Board\niCall test\n')
        for wiring in ('board_distinct', 'board_shared'):
            self.board(wiring)
            for readback in ((), ('--model_readback',)):
                with self.subTest(wiring=wiring, readback=readback):
                    mode = ('--physical_pdl', *readback)
                    text = self.run_tool(call, inputs=self.inputs + ['--pdl', oracle],
                                         extra=('--debug', *mode))
                    scans = [line for line in text.splitlines() if line.startswith('iScan ')]
                    self.assertEqual(scans, ['iScan -ir IFA 4 -si 0b0011 -so 0b0001',
                                             'iScan -ir IFB 4 -si 0b1111 -so 0b0001',
                                             'iScan IFB 1 -si 0b1 -so 0b0'])
                    flat = ['--icl', 'debug/Board.icl']
                    self.assertEqual(text, self.run_tool(call, 'flat.pdl',
                                                         inputs=flat + ['--pdl', oracle], extra=mode))
                    generated = self.root / 'result.pdl'
                    self.assertEqual(text, self.run_tool(generated, 'again.pdl', extra=mode))
                    self.assertEqual(text, self.run_tool(generated, 'flat-again.pdl',
                                                         inputs=flat, extra=mode))

    def test_physical_tessent_register_procedure_selects_one_tap_per_apply(self):
        oracle = FIXTURE / 'board_shared/result.pdl'
        original = FIXTURE / 'singleB/complete.icl'
        capture = self.root / 'with_capture.icl'
        source = original.read_text()
        reg = 'ScanRegister value[3:0] {'
        self.assertEqual(source.count(reg), 1)
        capture.write_text(source.replace(reg, reg + ' CaptureSource value;'))
        call = self.root / 'call.pdl'
        program = ('iPDLLevel 1\niProcsForModule Board\niCall test\n'
                   'iTake cA.a.value\niWrite cA.a.value 5; iApply\n'
                   'iRead cB.a.value 5; iApply\n'
                   'iRelease cA.a.value\niRead cA.a.value 5; iApply\n')
        mode = ('--physical_pdl',)
        for wiring in ('board_shared', 'board_distinct'):
            with self.subTest(wiring=wiring):
                call.write_text(program)
                self.board(wiring)
                self.inputs[self.inputs.index(original)] = capture
                args = self.inputs + ['--pdl', oracle]
                result = self.run_tool(call, inputs=args, extra=('--debug', *mode))
                self.assertEqual(result.count('iApply\n'), 7)
                self.assertIn('iWrite cB.tapA.INSTRUCTION 0b0100\n', result)
                self.assertIn('iRead cB.a.value 0b0101\niApply\n', result)
                flat = ['--icl', 'debug/Board.icl']
                self.assertEqual(result, self.run_tool(call, 'flat.pdl',
                                                       inputs=flat + ['--pdl', oracle], extra=mode))
                self.assertEqual(result, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                                       inputs=flat, extra=mode))

                for suffix, diagnostic in (
                        ('iRead cB.a.value 4; iApply', 'expected 0, observed 1'),
                        ('iRead cA.a.value 5; iRead cB.a.value 5; iApply',
                         'one exact physical TAP CSU')):
                    call.write_text(program + suffix)
                    error = self.run_tool(call, inputs=args, extra=mode, ok=False)
                    self.assertIn(diagnostic, error)
                    self.assertEqual((self.root / 'result.pdl').read_text(), result)

                call.write_text(program)
                self.inputs[self.inputs.index(capture)] = original
                error = self.run_tool(call, inputs=self.inputs + ['--pdl', oracle],
                                      extra=mode, ok=False)
                self.assertIn('expected 1, observed x', error)

        self.board('board_shared', True)
        call.write_text(program)
        error = self.run_tool(call, inputs=self.inputs + ['--pdl', oracle], extra=mode, ok=False)
        self.assertIn('shared TCK and TMS', error)

    def test_targeted_ir_dr_leave_other_device_in_its_instruction(self):
        source = self.source('''
iScan -ir IFB 4 -si 15 -so 1; iApply
iScan IFB 1 -si 1 -so 0; iApply
iScan IFA 32 -si 0 -so 0x10000003; iApply
iScan -ir IFA 4 -si 3 -so 1; iApply
iScan IFA 4 -si 5; iApply
iScan IFB 1 -si 0 -so 0; iApply
''')
        for wiring, shared_tms in [('board_distinct', False), ('board_shared', False),
                                   ('board_distinct', True)]:
            self.board(wiring, shared_tms)
            with self.subTest(wiring=wiring, shared_tms=shared_tms):
                mode = ('--physical_pdl',)
                text = self.run_tool(source, extra=mode + ('--debug',))
                self.assertEqual(text.count('iScan '), 6)
                self.assertIn('iScan -ir IFB 4 -si 0b1111 -so 0b0001', text)
                generated = self.root / 'result.pdl'
                self.assertEqual(text, self.run_tool(generated, 'again.pdl', extra=mode))
                flat = ['--icl', 'debug/Board.icl']
                self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat, extra=mode))
                self.assertEqual(text, self.run_tool(generated, 'flat-again.pdl', inputs=flat, extra=mode))

    def test_physical_register_applies_on_inserted_tap_board(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        controller = corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl'
        fsm = corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl'
        board = FIXTURE / 'inserted_board/board.icl'
        shared = self.root / 'shared.icl'
        shared.write_text(board.read_text().replace('  TCKPort ckB;\n', '')
                          .replace('ckB', 'ckA'))
        program = self.root / 'inserted.pdl'
        body = '''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1; iApply
iWrite tdrA.value 5; iRead tdrA.value 0; iApply
iWrite tapB.instruction 0; iRead tapB.instruction 1; iApply
iWrite tdrB.value 10; iRead tdrB.value 0; iApply
iRead tdrA.value 5; iApply
iRead tdrB.value 10; iApply
'''
        mode = ('--physical_pdl',)
        for model in (board, shared):
            with self.subTest(model=model.name):
                self.inputs = ['--icl', model, controller, fsm]
                program.write_text(body)
                output = self.run_tool(program, extra=('--debug', *mode))
                self.assertEqual(output.count('iApply\n'), 6)
                self.assertIn('iWrite tapB.instruction 0b0000\n', output)
                self.assertIn('iRead tdrA.value 0b0101\n', output)
                self.assertIn('iRead tdrB.value 0b1010\n', output)
                flat = ['--icl', 'debug/TimedTaps.icl']
                self.assertEqual(output, self.run_tool(program, 'flat.pdl', inputs=flat, extra=mode))
                self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                                       inputs=flat, extra=mode))
                for bad, diagnostic in (
                        (body.replace('iRead tdrB.value 10', 'iRead tdrB.value 11'),
                         'expected 1, observed 0'),
                        (body.replace('iRead tdrA.value 5; iApply', 'iRead tdrA.value 5'),
                         'one exact physical TAP CSU')):
                    program.write_text(bad)
                    self.assertIn(diagnostic, self.run_tool(program, extra=mode, ok=False))

        crossed = self.root / 'peer_clock.icl'
        crossed.write_text(board.read_text().replace('InputPort ck = ckB;', 'InputPort ck = ckA;'))
        program.write_text(body)
        error = self.run_tool(program, inputs=['--icl', crossed, controller, fsm],
                              extra=mode, ok=False)
        self.assertIn('cannot isolate peer controls of tapB', error)

    def test_stil_exports_independent_raw_ir_and_dr(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        controller = corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl'
        fsm = corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl'
        board = FIXTURE / 'inserted_board/board.icl'
        shared = self.root / 'shared.icl'
        shared.write_text(board.read_text().replace('  TCKPort ckB;\n', '')
                          .replace('ckB', 'ckA'))
        raw = self.root / 'raw.pdl'
        program = '''iPDLLevel 1
iReset
iScan -ir ifA 4 -si 0 -so 1; iApply
iScan ifA 4 -si 5 -so 0; iApply
iScan -ir ifB 4 -si 0 -so 1; iApply
iScan ifB 4 -si 10 -so 0; iApply
iScan ifA 4 -si 5 -so 5; iApply
iScan ifB 4 -si 10 -so 10; iApply
'''
        registers = self.root / 'registers.pdl'
        registers.write_text('''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1; iApply
iWrite tdrA.value 5; iRead tdrA.value 0; iApply
iWrite tapB.instruction 0; iRead tapB.instruction 1; iApply
iWrite tdrB.value 10; iRead tdrB.value 0; iApply
iRead tdrA.value 5; iApply
iRead tdrB.value 10; iApply
''')
        stil = self.root / 'raw.stil'
        for model in (board, shared):
            with self.subTest(model=model.name):
                self.inputs = ['--icl', model, controller, fsm]
                timing = ('--stil_timing', '100', '25', '75', '20')
                if model == board:
                    timing += ('--stil_clock_timing', 'ckB', '200', '50', '150', '40')
                options = ('--stil', stil, *timing)
                raw.write_text(program)
                self.run_tool(registers, 'reference.pdl', extra=('--physical_pdl', *options))
                reference = stil.read_text()
                expected = self.run_tool(raw, 'raw-only.pdl')
                self.assertEqual(expected.count('iScan '), 6)
                self.assertEqual(reference.count('V {'), 58)
                self.assertEqual(sum(char != 'X' for row in re.findall(
                    r'Returns = ([LHX]+);', reference) for char in row), 24)
                self.assertEqual(expected, self.run_tool(raw, extra=('--debug', *options)))
                self.assertEqual(reference, stil.read_text())
                flat = ['--icl', 'debug/TimedTaps.icl']
                self.assertEqual(expected, self.run_tool(self.root / 'result.pdl', 'flat.pdl',
                                                       inputs=flat, extra=options))
                self.assertEqual(reference, stil.read_text())
                for bad, diagnostic in (
                        (program.replace('ifB 4 -si 10 -so 10', 'ifB 4 -si 10 -so 11'),
                         'expected 1, observed 0'),
                        (program.replace('ifA 4 -si 0 -so 1', 'ifA 4 -si 0b000x -so 1'),
                         'physical raw TAP scan input must be binary'),
                        (program.replace('ifA 4 -si 0 -so 1; iApply',
                                         'ifA 4 -si 0 -so 1; iScan -ir ifB 4 -si 0 -so 1; iApply'),
                         'physical raw TAP scans require one scan per apply'),
                        (program.replace('ifA 4 -si 0 -so 1; iApply',
                                         'ifA 4 -si 0 -so 1; iRead tdrA.value 0; iApply'),
                         'physical raw scans require a separate iApply')):
                    raw.write_text(bad)
                    self.assertIn(diagnostic, self.run_tool(raw, extra=options, ok=False))
                    self.assertEqual(reference, stil.read_text())
                    self.assertEqual(expected, (self.root / 'result.pdl').read_text())

    def test_stil_exports_single_raw_tap_with_partial_compares(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        board = (FIXTURE / 'inserted_board/board.icl').read_text()
        single = self.root / 'single.icl'
        single.write_text(board.split('  TCKPort ckB;', 1)[0] + '}\nModule TimedTdr' +
                          board.split('}\nModule TimedTdr', 1)[1])
        self.inputs = ['--icl', single,
                       corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        source = self.root / 'raw.pdl'
        source.write_text('''iPDLLevel 1
iReset
iScan -ir ifA 4 -si 0 -so 0bxxx1; iApply
iScan ifA 4 -si 5; iApply
iRunLoop 3 -tck
iRunLoop -time 250ns
iScan ifA 4 -si 5 -so 5; iApply
''')
        stil = self.root / 'raw.stil'
        options = ('--physical_pdl', '--stil', stil, '--stil_timing', '100', '25', '75', '20',
                   '--stil_clock_timing', 'ckA', '200', '50', '150', '40')
        expected = self.run_tool(source, extra=('--debug', *options))
        vectors = stil.read_text()
        self.assertIn('iRunLoop 3 -tck\n', expected)
        self.assertRegex(vectors, r'Loop 3 \{\s+V \{ "ckA" = P;[^\n]+Returns = X;')
        self.assertEqual(re.findall(r'Returns = ([LH]);', vectors), list('HHLHL'))
        self.assertIn('iRunLoop -time 250ns\n', expected)
        self.assertRegex(vectors, r'W TapWaveform;\s+Loop 3 \{\s+'
                                  r'V \{ "ckA" = 0;[^\n]+Returns = X;')
        self.assertEqual(expected, self.run_tool(self.root / 'result.pdl', 'flat.pdl',
                                               inputs=['--icl', 'debug/TimedTaps.icl'],
                                               extra=options))
        self.assertEqual(vectors, stil.read_text())
        self.assertEqual(expected, self.run_tool(source, 'physical-only.pdl',
                                                 extra=('--physical_pdl',)))

    def test_stil_exports_concrete_shared_clock_groups(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        controller = corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl'
        fsm = corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl'
        original = FIXTURE / 'inserted_board/board.icl'
        board = self.root / 'shared.icl'
        board.write_text(original.read_text().replace('  TCKPort ckB;\n', '')
                         .replace('ckB', 'ckA'))
        self.inputs = ['--icl', board, controller, fsm]
        program = self.root / 'grouped.pdl'
        body = '''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1
iWrite tapB.instruction 0; iRead tapB.instruction 1
iApply -together
iWrite tdrA.value 5; iRead tdrA.value 0
iWrite tdrB.value 10; iRead tdrB.value 0
iApply -together
iWrite tdrA.value 9; iRead tdrA.value 5
iWrite tapB.instruction 15; iRead tapB.instruction 1
iApply -together
'''
        program.write_text(body)
        stil = self.root / 'board.stil'
        mode = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        pdl = self.run_tool(program, extra=('--debug', *mode))
        text = stil.read_text()
        self.assertEqual(pdl, self.run_tool(program, 'ordinary.pdl'))
        self.assertIn("Period '100ns';", text)
        self.assertIn("'25ns' U; '75ns' D;", text)
        self.assertIn("'20ns' L/H/X;", text)
        vectors = re.findall(r'V \{ "ckA" = ([0P]); Drives = ([01]+); Returns = ([LHX]+); \}', text)
        self.assertEqual(len(vectors), 31)
        self.assertEqual(vectors[0], ('0', '000000', 'XX'))
        self.assertEqual(vectors[6][2], 'HH')
        self.assertEqual(sum(c != 'X' for _, _, returns in vectors for c in returns), 24)
        for lane, expected in ((1, '0100000110'), (4, '1100000110')):
            self.assertEqual(''.join(drives[lane] for _, drives, _ in vectors[21:]),
                             expected)
        flat = ['--icl', 'debug/TimedTaps.icl']
        self.assertEqual(pdl, self.run_tool(program, 'flat.pdl', inputs=flat, extra=mode))
        self.assertEqual(text, stil.read_text())

        program.write_text(body.replace('iRead tdrB.value 0', 'iRead tdrB.value 1'))
        error = self.run_tool(program, extra=mode, ok=False)
        self.assertIn('TDO mismatch', error)
        self.assertEqual(pdl, (self.root / 'result.pdl').read_text())
        self.assertEqual(text, stil.read_text())
        program.write_text(body)
        for args, diagnostic in (
                (('--stil', stil), 'requires --stil_timing'),
                (('--stil', stil, '--stil_timing', '100', '25', '75', '26'), 'STIL timing'),
                (('--stil', 'result.pdl', '--stil_timing', '100', '25', '75', '20'), 'aliases')):
            self.assertIn(diagnostic, self.run_tool(program, extra=args, ok=False))
        self.assertEqual(text, stil.read_text())
        board.write_text(board.read_text().replace('ckA', 'Drives'))
        self.run_tool(program, 'collision.pdl', extra=mode)
        self.assertIn('"Drives" In;', stil.read_text())
        self.assertIn("Drives_ = '", stil.read_text())
        self.assertNotIn("\n  Drives = '", stil.read_text())

    def test_stil_exports_independent_physical_tck_rates(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        self.inputs = ['--icl', FIXTURE / 'inserted_board/board.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        program = self.root / 'independent.pdl'
        program.write_text('''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1; iApply
iWrite tdrA.value 5; iRead tdrA.value 0; iApply
iWrite tapB.instruction 0; iRead tapB.instruction 1; iApply
iWrite tdrB.value 10; iRead tdrB.value 0; iApply
iRead tdrA.value 5; iApply
iRead tdrB.value 10; iApply
''')
        physical = ('--physical_pdl',)
        expected = self.run_tool(program, 'ordinary.pdl', extra=physical)
        stil = self.root / 'independent.stil'
        mode = (*physical, '--stil', stil, '--stil_timing', '100', '25', '75', '20')
        override = ('--stil_clock_timing', 'ckB', '200', '50', '150', '40')
        pdl = self.run_tool(program, extra=('--debug', *mode, *override))
        self.assertEqual(expected, pdl)
        text = stil.read_text()
        periods = dict(re.findall(r"WaveformTable (\w+) \{\s*Period '(\d+)ns'", text))
        self.assertEqual(set(periods.values()), {'100', '200'})
        current = None
        vectors = []
        for line in text.splitlines():
            table = re.fullmatch(r'  W (\w+);', line)
            if table:
                current = periods[table[1]]
            vector = re.fullmatch(r'  V \{ "ckA" = ([0P]); "ckB" = ([0P]); '
                                  r'Drives = [01]+; Returns = ([LHX]+); \}', line)
            if vector:
                vectors.append((current, vector[1], vector[2], vector[3]))
        self.assertEqual(len(vectors), 58)
        self.assertEqual(vectors[:2], [('100', '0', '0', 'XX'), ('100', 'P', 'P', 'XX')])
        self.assertEqual([row[:3] for row in vectors[2:]],
                         [('100', 'P', '0')] * 19 + [('200', '0', 'P')] * 19 +
                         [('100', 'P', '0')] * 9 + [('200', '0', 'P')] * 9)
        self.assertEqual(sum(bit != 'X' for row in vectors for bit in row[3]), 24)
        for _, a, b, compares in vectors:
            if a == '0':
                self.assertEqual(compares[0], 'X')
            if b == '0':
                self.assertEqual(compares[1], 'X')
        self.assertEqual(pdl, self.run_tool(program, 'flat.pdl', inputs=(
            '--icl', 'debug/TimedTaps.icl'), extra=(*mode, *override)))
        self.assertEqual(text, stil.read_text())
        invalid = (*override[:1], 'unknown', *override[2:])
        self.assertIn('unknown STIL TCK pin unknown', self.run_tool(
            program, extra=(*mode, *invalid), ok=False))
        self.assertEqual(text, stil.read_text())
        self.assertEqual(pdl, (self.root / 'result.pdl').read_text())
        program.write_text('iPDLLevel 1\niReset\n'
                           'iWrite tapA.instruction 0; iRead tapA.instruction 1; iApply\n')
        ordinary_stil = mode[1:]
        self.run_tool(program, extra=ordinary_stil)
        self.assertEqual(stil.read_text().count('"ckA" = P; "ckB" = P;'), 11)

    def test_stil_aligns_updates_at_concurrent_tck_rates(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        board = FIXTURE / 'inserted_board/board.icl'
        self.inputs = ['--icl', board,
                       corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        program = self.root / 'concurrent.pdl'
        program.write_text('''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1
iWrite tapB.instruction 0; iRead tapB.instruction 1
iApply -together
iWrite tdrA.value 5; iRead tdrA.value 0
iWrite tdrB.value 10; iRead tdrB.value 0
iApply -together
iWrite tdrA.value 9; iRead tdrA.value 5
iWrite tapB.instruction 15; iRead tapB.instruction 1
iApply -together
iRead tdrA.value 9; iApply
''')
        path = self.root / 'concurrent.stil'
        options = ('--stil', path, '--stil_timing', '100', '25', '75', '20',
                   '--stil_clock_timing', 'ckB', '200', '50', '150', '40')
        pdl = self.run_tool(program, extra=('--debug', *options))
        self.assertEqual(pdl, self.run_tool(program, 'ordinary.pdl'))
        self.assertTrue(pdl.endswith('iRead tdrA.value 0b1001\niApply\n'))
        self.assertNotIn('tapB.bypass', pdl)
        output = path.read_text()
        self.assertEqual(pdl, self.run_tool(program, 'flat.pdl', inputs=(
            '--icl', 'debug/TimedTaps.icl'), extra=options))
        self.assertEqual(output, path.read_text())
        self.assertEqual(pdl, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                            extra=options))
        self.assertEqual(output, path.read_text())

        tables = {name: int(period) for name, period in re.findall(
            r"WaveformTable (\w+) \{\s*Period '(\d+)ns'", output)}
        rises, falls, compares = [[], []], [[], []], [[], []]
        states = ['0', '0']
        time = 0
        for line in output.splitlines():
            table = re.fullmatch(r'  W (\w+);', line)
            if table:
                period = tables[table[1]]
            vector = re.fullmatch(r'  V \{ "ckA" = ([01P]); "ckB" = ([01P]); '
                                  r'Drives = [01]+; Returns = ([LHX]+); \}', line)
            if not vector:
                continue
            for lane, level in enumerate(vector.groups()[:2]):
                if level == 'P':
                    rises[lane].append(time + 25)
                    falls[lane].append(time + 75)
                elif level != states[lane]:
                    (rises if level == '1' else falls)[lane].append(time)
                    states[lane] = level
                if vector[3][lane] != 'X':
                    compares[lane].append(time)
            time += period
        self.assertEqual(time, 7800)
        for lane, (period, setup) in enumerate(((100, 5), (200, 10))):
            self.assertEqual(len(falls[lane]), 39)
            self.assertEqual(len(rises[lane]), 39)
            self.assertEqual([falls[lane][i] for i in (9, 18, 28, 37)],
                             [1950, 3750, 5750, 7550])
            for first, last in ((1, 11), (11, 20), (20, 30), (30, 39)):
                self.assertEqual([b - a for a, b in zip(rises[lane][first:last - 1],
                                                        rises[lane][first + 1:last])],
                                 [period] * (last - first - 1))
            self.assertEqual(len(compares[lane]), (16, 12)[lane])
            self.assertTrue(all(strobe + setup in rises[lane] for strobe in compares[lane]))

        crossed = self.root / 'crossed.icl'
        crossed.write_text(board.read_text().replace(
            'InputPort si = diA;', 'InputPort si = diA; InputPort peer = tdrB.held;')
            .replace('InputPort si = diB;', 'InputPort si = diB; InputPort peer = tdrB.held;')
            .replace('  ScanInPort si;', '  ScanInPort si; DataInPort peer[3:0];')
            .replace('CaptureSource value;', 'CaptureSource peer;')
            .replace('  ScanOutPort so {',
                     '  DataOutPort held[3:0] { Source value; }\n  ScanOutPort so {'))
        # IR accesses still replay; the other lane can affect functional capture.
        program.write_text(program.read_text().split('iWrite tdrA', 1)[0])
        linked = ['--icl', crossed, *self.inputs[2:]]
        self.run_tool(program, 'crossed.pdl', inputs=linked)
        self.assertIn('concurrent STIL requires isolated TCK domains', self.run_tool(
            program, inputs=linked, extra=options, ok=False))
        self.assertEqual(output, path.read_text())
        self.assertEqual(pdl, (self.root / 'result.pdl').read_text())

    def test_stil_exports_clocked_reset_with_tied_inactive_trst(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        original = FIXTURE / 'inserted_board/board.icl'
        board = self.root / 'tied-reset.icl'
        model = (original.read_text().replace('  TRSTPort rsB;\n', '')
                 .replace('InputPort trst = rsB;', "InputPort trst = 1'b1;")
                 .replace('InputPort reset = rsB;', 'InputPort reset = tapB.test_logic_reset;')
                 .replace('Port rsB; ', ''))
        board.write_text(model)
        self.inputs = ['--icl', board,
                       corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        program = self.root / 'reset.pdl'
        program.write_text('''iPDLLevel 1
iReset
iWrite tapA.instruction 0; iRead tapA.instruction 1
iWrite tapB.instruction 0; iRead tapB.instruction 1
iApply -together
iWrite tdrA.value 5; iRead tdrA.value 0
iWrite tdrB.value 10; iRead tdrB.value 0
iApply -together
iReset -sync
iWrite tapA.instruction 0; iRead tapA.instruction 1
iWrite tapB.instruction 0; iRead tapB.instruction 1
iApply -together
iRead tdrA.value 5; iRead tdrB.value 0; iApply -together
''')
        stil = self.root / 'reset.stil'
        options = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        pdl = self.run_tool(program, extra=('--debug', *options))
        self.assertEqual(pdl, self.run_tool(program, 'ordinary.pdl'))
        self.assertIn('iReset -sync\n', pdl)
        output = stil.read_text()
        self.assertNotIn('"rsB"', output)
        vectors = re.findall(r'V \{ "ckA" = ([0P]); "ckB" = ([0P]); '
                             r'Drives = ([01]+); Returns = ([LHX]+); \}', output)
        self.assertEqual(len(vectors), 52)
        tms_reset = [('P', 'P', '11010', 'XX')] * 5 + [('P', 'P', '10000', 'XX')]
        self.assertEqual(vectors[:7], [('0', '0', '00000', 'XX')] + tms_reset)
        self.assertEqual(vectors[26:33], [('0', '0', '10000', 'XX')] + tms_reset)
        self.assertEqual(sum(bit != 'X' for row in vectors for bit in row[3]), 32)
        flat = '--icl', 'debug/TimedTaps.icl'
        self.assertEqual(pdl, self.run_tool(program, 'flat.pdl', inputs=flat, extra=options))
        self.assertEqual(output, stil.read_text())
        cold = self.root / 'cold-sync.pdl'
        cold.write_text('iPDLLevel 1\niReset -sync\n'
                        'iWrite tapB.instruction 0; iRead tapB.instruction 1; iApply\n')
        cold_stil = self.root / 'cold-sync.stil'
        self.run_tool(cold, 'cold.pdl', extra=('--stil', cold_stil, *options[2:]))
        self.assertIn('V { "ckA" = 0; "ckB" = 0; Drives = 10000; Returns = XX; }',
                      cold_stil.read_text())
        board.write_text(model.replace("InputPort trst = 1'b1;", "InputPort trst = 1'b0;"))
        self.assertIn('requires a direct non-inverted serial connection', self.run_tool(
            program, extra=options, ok=False))
        self.assertEqual(output, stil.read_text())
        self.assertEqual(pdl, (self.root / 'result.pdl').read_text())

    def test_stil_exports_counted_single_tap_waits(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        stil = self.root / 'wait.stil'
        options = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                   '--stil_clock_timing', 'TCK', '200', '50', '150', '40')
        header = 'iProcsForModule SliceTop\niReset\n'
        program.write_text(header)
        self.run_tool(program, extra=options)
        reset = stil.read_text().split('Pattern TapPatterns {\n')[1].split('  Stop;')[0]

        for count in (0, 1, 3, 1000000):
            with self.subTest(count=count):
                program.write_text(header + f'iRunLoop {count} -tck\n')
                pdl = self.run_tool(program, extra=('--debug', *options))
                self.assertIn(f'iRunLoop {count} -tck\n', pdl)
                pattern = stil.read_text().split('Pattern TapPatterns {\n')[1].split('  Stop;')[0]
                self.assertTrue(pattern.startswith(reset))
                wait = pattern[len(reset):]
                if count == 0:
                    self.assertEqual(wait, '')
                    continue
                table = re.match(r'^  W (\w+);\n', wait)
                self.assertIsNotNone(table)
                self.assertRegex(stil.read_text(),
                                 rf"WaveformTable {table[1]} \{{\s+Period '200ns';")
                self.assertEqual(re.findall(r'V \{ "TCK" = ([0P]); Drives = ([01]+);'
                                            r' Returns = ([LHX]); \}', wait), [('P', '100', 'X')])
                self.assertEqual(re.findall(r'Loop (\d+) \{', wait),
                                 [str(count)] if count > 1 else [])
                if count == 3:
                    expected = stil.read_text()
                    self.assertEqual(pdl, self.run_tool(self.root / 'result.pdl', 'replay.pdl',
                                                         inputs=['--icl', 'debug/SliceTop.icl'],
                                                         extra=options))
                    self.assertEqual(expected, stil.read_text())

    def test_stil_exports_elapsed_waits_at_the_default_tester_period(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        stil = self.root / 'wait.stil'
        options = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                   '--stil_clock_timing', 'TCK', '200', '50', '150', '40')
        header = 'iProcsForModule SliceTop\niReset\n'

        def pattern():
            return stil.read_text().split('Pattern TapPatterns {\n')[1].split('  Stop;')[0]

        program.write_text(header)
        self.run_tool(program, extra=options)
        reset = pattern()
        for literal, cycles in (
            ('0ns', 0), ('250ns', 3), ('0.25us', 3), ('2.50e-4ms', 3),
            ('100000ps', 1), ('100.000000000000000001ns', 2),
            ('0.1e-999999999999999999999as', 1), ('100000000ns', 1000000),
            ('1844674407370955161500ns', 18446744073709551615),
        ):
            with self.subTest(literal=literal):
                program.write_text(header + f'iRunLoop -time {literal}\n')
                pdl = self.run_tool(program, extra=options)
                self.assertIn(f'iRunLoop -time {literal}\n', pdl)
                self.assertTrue(pattern().startswith(reset))
                repetitions = []
                emitted = 0
                for line in pattern()[len(reset):].splitlines():
                    if count := re.fullmatch(r'\s*Loop (\d+) \{', line):
                        repetitions.append(int(count[1]))
                    elif line.strip() == '}':
                        repetitions.pop()
                    else:
                        self.assertEqual(line.strip(),
                                         'V { "TCK" = 0; Drives = 100; Returns = X; }')
                        copies = 1
                        for count in repetitions:
                            self.assertLessEqual(count, 2147483647)
                            copies *= count
                        emitted += copies
                self.assertEqual(emitted, cycles)

    def test_stil_elapsed_wait_holds_shared_clock_and_both_taps(self):
        self.board('board_shared')
        program = self.source('iRunLoop -time 250ns\n')
        stil = self.root / 'wait.stil'
        self.run_tool(program, extra=('--stil', stil, '--stil_timing', '100',
                                      '25', '75', '20'))
        self.assertRegex(stil.read_text(), r'Loop 3 \{\s+'
                         r'V \{ "CK" = 0; Drives = 100100; Returns = XX; \}')

    def test_stil_elapsed_wait_holds_two_independent_clocks_low(self):
        self.board('board_distinct')
        stil = self.root / 'wait.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'CKB', '200', '50', '150', '40')
        self.run_tool(self.source(''), 'reset.pdl', extra=timing)
        reset = stil.read_text()
        source = self.source('iRunLoop -time 250ns\n')
        output = self.run_tool(source, extra=('--debug', *timing))
        self.assertIn('iRunLoop -time 250ns\n', output)
        stop = '  Stop;\n}\n'
        wait = ('  Loop 3 {\n'
                '    V { "CKA" = 0; "CKB" = 0; Drives = 100100; Returns = XX; }\n'
                '  }\n')
        self.assertEqual(stil.read_text(), reset.removesuffix(stop) + wait + stop)
        flat = ['--icl', 'debug/Board.icl']
        for program, inputs in ((source, flat), (self.root / 'result.pdl', self.inputs),
                                (self.root / 'result.pdl', flat)):
            self.assertEqual(self.run_tool(program, 'replay.pdl', inputs=inputs,
                                           extra=timing), output)
            self.assertEqual(stil.read_text(), reset.removesuffix(stop) + wait + stop)
        self.assertEqual(self.run_tool(source, 'physical.pdl', extra=('--physical_pdl',)),
                         output)

    def test_active_elapsed_wait_uses_its_clock_timeplate(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        counted = self.root / 'counted.pdl'
        stil = self.root / 'wait.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'TCK', '200', '50', '150', '40')
        active = ('--active_tck_period', '200')
        header = 'iProcsForModule SliceTop\niReset\n'
        for duration, cycles in (('0ns', 0), ('450ns', 3), ('0.2us', 1),
                                 ('200.000000000000000001ns', 2),
                                 ('3689348814741910323000ns', 18446744073709551615)):
            with self.subTest(duration=duration):
                program.write_text(header + f'iRunLoop -time {duration}\n')
                counted.write_text(header + f'iRunLoop {cycles} -tck\n')
                baseline = self.run_tool(counted, 'counted-out.pdl', extra=timing)
                expected = stil.read_text()
                output = self.run_tool(program, extra=('--debug', *timing, *active))
                self.assertEqual(output, baseline)
                self.assertEqual(stil.read_text(), expected)
                for replay, extra in ((program, (*timing, *active)),
                                      (self.root / 'result.pdl', timing)):
                    self.assertEqual(output, self.run_tool(replay, 'again.pdl',
                                                         inputs=['--icl', 'debug/SliceTop.icl'],
                                                         extra=extra))
                    self.assertEqual(stil.read_text(), expected)

    def test_active_elapsed_wait_rejects_bad_period_or_route(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        stil = self.root / 'wait.stil'
        pdl = self.root / 'result.pdl'
        stil.write_text('previous STIL')
        pdl.write_text('previous PDL')
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        cases = (
            ('iReset; iRunLoop -time 250ns', '0', 'positive whole ns'),
            ('iReset; iRunLoop -time 250ns', '1.5', 'positive whole ns'),
            ('iReset; iRunLoop -time 250ns', '200', 'active TCK period'),
            ('iRunLoop -time 250ns', '100', 'initialized TAP'),
            ('iReset; iRunLoop -time 1844674407370955161500.01ns', '100',
             'wait cycle count exceeds 64 bits'),
        )
        for commands, period, diagnostic in cases:
            with self.subTest(commands=commands, period=period):
                program.write_text('iPDLLevel 1\niProcsForModule SliceTop\n' + commands)
                error = self.run_tool(program, extra=(*timing, '--active_tck_period', period),
                                      ok=False)
                self.assertIn(diagnostic, error)
                self.assertEqual(pdl.read_text(), 'previous PDL')
                self.assertEqual(stil.read_text(), 'previous STIL')
        self.board('board_shared')
        self.assertIn('distinct root TCKs', self.run_tool(
            self.source('iRunLoop -time 250ns\n'), ok=False,
            extra=(*timing, '--active_tck_period', '100')))
        self.assertEqual(pdl.read_text(), 'previous PDL')
        self.assertEqual(stil.read_text(), 'previous STIL')

    def test_two_tap_active_elapsed_wait_replays_with_two_tck_pulses(self):
        self.board('board_distinct')
        source = self.source('iRunLoop -time 250ns\n')
        stil = self.root / 'wait.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        active = ('--active_tck_period', '100')
        reset_only = self.root / 'reset-only.pdl'
        reset_only.write_text(source.read_text().replace('iRunLoop -time 250ns\n', ''))
        self.run_tool(reset_only, 'reset-only-out.pdl', extra=timing)
        reset_stil = stil.read_text()
        output = self.run_tool(source, extra=('--debug', *timing, *active))
        waveform = stil.read_text()
        self.assertIn('iRunLoop 3 -tck\n', output)
        stop = '  Stop;\n}\n'
        self.assertTrue(reset_stil.endswith(stop))
        self.assertEqual(waveform, reset_stil.removesuffix(stop) +
                         '  Loop 3 {\n'
                         '    V { "CKA" = P; "CKB" = P; Drives = 100100; Returns = XX; }\n'
                         '  }\n' + stop)
        for program, model, options in (
                (source, ['--icl', 'debug/Board.icl'], (*timing, *active)),
                (self.root / 'result.pdl', self.inputs, timing),
                (self.root / 'result.pdl', ['--icl', 'debug/Board.icl'], timing)):
            self.assertEqual(output, self.run_tool(program, 'again.pdl', inputs=model, extra=options))
            self.assertEqual(stil.read_text(), waveform)

    def test_stil_active_elapsed_wait_uses_unequal_clock_periods(self):
        self.board('board_distinct')
        stil = self.root / 'wait.stil'
        timing = ('--active_tck_period', '100', '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'CKB', '200', '50', '150', '40')
        flags = ('--stil', stil, *timing)
        self.run_tool(self.source(''), 'reset.pdl', extra=flags)
        wait_start, reset_edges, _ = stil_timing_events(stil.read_text())
        first_frame = [(25, 'CKA', '1'), (50, 'CKB', '1'), (75, 'CKA', '0'),
                       (125, 'CKA', '1'), (150, 'CKB', '0'), (175, 'CKA', '0')]
        second_frame = [(225, 'CKA', '1'), (250, 'CKB', '1'), (275, 'CKA', '0'),
                        (325, 'CKA', '1'), (350, 'CKB', '0'), (375, 'CKA', '0')]
        flat = ['--icl', 'debug/Board.icl']
        generated = self.root / 'result.pdl'
        for minimum, elapsed, edges in (('200ns', 200, first_frame),
                                        ('250ns', 400, first_frame + second_frame)):
            with self.subTest(minimum=minimum):
                command = f'iRunLoop -time {minimum}\n'
                source = self.source(command)
                output = self.run_tool(source, extra=('--debug', *flags))
                waveform = stil.read_text()
                self.assertIn(command, output)
                end, all_edges, compares = stil_timing_events(waveform)
                self.assertEqual(end - wait_start, elapsed)
                self.assertEqual(all_edges[:len(reset_edges)], reset_edges)
                self.assertEqual([(time - wait_start, name, level)
                                  for time, name, level in all_edges[len(reset_edges):]], edges)
                self.assertFalse(compares)
                for pdl, model in ((source, flat), (generated, self.inputs), (generated, flat)):
                    self.assertEqual(output, self.run_tool(pdl, 'replay.pdl', inputs=model,
                                                           extra=flags))
                    self.assertEqual(stil.read_text(), waveform)
                self.assertEqual(output, self.run_tool(source, 'physical.pdl',
                                                       extra=('--physical_pdl', *timing)))

        too_long = self.source('iRunLoop -time 18446744073709551615ns\n')
        self.assertIn('rounded elapsed wait exceeds 64 bits',
                      self.run_tool(too_long, extra=flags, ok=False))
        self.assertEqual(generated.read_text(), output)
        self.assertEqual(stil.read_text(), waveform)

    def test_stil_elapsed_wait_preserves_capture_coupled_edge_order(self):
        self.board('board_distinct')
        producer, receiver, board = (path.read_text() for path in self.inputs[3:6])
        producer = (producer.replace('TapCell', 'ProducerCell')
                    .replace('Module ChipA {', 'Module ChipA { DataOutPort sample[3:0] { Source a.sample; }')
                    .replace('Module ProducerCell {',
                             'Module ProducerCell { DataOutPort sample[3:0] { Source value; }'))
        receiver = (receiver.replace('TapCell', 'ReceiverCell')
                    .replace('Module ChipB {', 'Module ChipB { DataInPort peer[3:0];')
                    .replace('Module ReceiverCell {', 'Module ReceiverCell { DataInPort peer[3:0];')
                    .replace('Instance a Of ReceiverCell {', 'Instance a Of ReceiverCell { InputPort peer = peer;')
                    .replace('ScanRegister value[3:0] {', 'ScanRegister value[3:0] { CaptureSource peer;'))
        board = board.replace('Instance cB Of ChipB {', 'Instance cB Of ChipB { InputPort peer = cA.sample;')
        for index, name, text in ((3, 'producer.icl', producer), (4, 'receiver.icl', receiver),
                                  (5, 'coupled.icl', board)):
            path = self.root / name
            path.write_text(text)
            self.inputs[index] = path
        stil = self.root / 'wait.stil'
        active = ('--active_tck_period', '100', '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'CKB', '200')
        setup = ('--stil', stil, *active, '90', '150', '40')
        self.run_tool(self.source(''), 'reset.pdl', extra=setup)
        start, reset_edges, _ = stil_timing_events(stil.read_text())
        source = self.source('iRunLoop -time 200ns\n')
        output = self.run_tool(source, extra=('--debug', *setup))
        self.assertIn('iRunLoop -time 200ns\n', output)
        waveform = stil.read_text()
        end, edges, compares = stil_timing_events(waveform)
        self.assertEqual(end - start, 200)
        self.assertEqual(edges[:len(reset_edges)], reset_edges)
        self.assertEqual([(time - start, pin, value) for time, pin, value in edges[len(reset_edges):]],
                         [(25, 'CKA', '1'), (75, 'CKA', '0'), (90, 'CKB', '1'),
                          (125, 'CKA', '1'), (150, 'CKB', '0'), (175, 'CKA', '0')])
        self.assertFalse(compares)
        generated = self.root / 'result.pdl'
        flat = ['--icl', 'debug/Board.icl']
        for pdl, inputs in ((source, flat), (generated, self.inputs), (generated, flat)):
            self.assertEqual(output, self.run_tool(pdl, 'replay.pdl', inputs=inputs, extra=setup))
            self.assertEqual(stil.read_text(), waveform)
        self.assertEqual(output, self.run_tool(source, 'physical.pdl',
                                               extra=('--physical_pdl', *active, '90', '150', '40')))

        tied = ('--stil', stil, *active, '75', '150', '40')
        self.assertEqual(output, self.run_tool(source, extra=tied))
        waveform = stil.read_text()
        end, edges, compares = stil_timing_events(waveform)
        self.assertEqual(end - start, 200)
        self.assertEqual(edges[:len(reset_edges)], reset_edges)
        self.assertEqual([(time - start, pin, value) for time, pin, value in edges[len(reset_edges):]],
                         [(25, 'CKA', '1'), (75, 'CKA', '0'), (75, 'CKB', '1'),
                          (125, 'CKA', '1'), (150, 'CKB', '0'), (175, 'CKA', '0')])
        self.assertFalse(compares)

        counted = self.source('iRunLoop -time 200ns\niRunLoop 2 -tck\n')
        self.assertIn('isolated TCK domains', self.run_tool(counted, extra=setup, ok=False))
        self.assertEqual(generated.read_text(), output)
        self.assertEqual(stil.read_text(), waveform)

        equal = ('--stil', stil, *active[:-1], '100', '85', '95', '20')
        self.run_tool(self.source(''), 'equal-reset.pdl', extra=equal)
        start, reset_edges, _ = stil_timing_events(stil.read_text())
        source = self.source('iRunLoop -time 200ns\n')
        self.assertEqual(output, self.run_tool(source, extra=equal))
        waveform = stil.read_text()
        end, edges, compares = stil_timing_events(waveform)
        self.assertEqual(end - start, 200)
        self.assertEqual(edges[:len(reset_edges)], reset_edges)
        self.assertEqual([(time - start, pin, value) for time, pin, value in edges[len(reset_edges):]],
                         [(25, 'CKA', '1'), (75, 'CKA', '0'), (85, 'CKB', '1'),
                          (95, 'CKB', '0'), (125, 'CKA', '1'), (175, 'CKA', '0'),
                          (185, 'CKB', '1'), (195, 'CKB', '0')])
        self.assertFalse(compares)
        self.assertEqual(output, self.run_tool(generated, 'equal-replay.pdl', inputs=flat, extra=equal))
        self.assertEqual(stil.read_text(), waveform)

    def test_two_tap_elapsed_wait_preserves_physical_readback(self):
        self.board('board_distinct')
        scans = '''iScan -ir IFA 4 -si 15 -so 1; iApply
iScan IFA 1 -si 1 -so 0; iApply
iScan -ir IFB 4 -si 15 -so 0; iApply
'''
        observations = '''iRunLoop -time 250ns
iNote [iGetReadData IFA -bin]
iNote [iGetReadData IFB -bin]
iNote [iGetMiscompares IFB -bin]
iNote [iGetStatus]
'''
        physical = ('--physical_pdl', '--model_readback')
        generated = self.root / 'result.pdl'
        for flags, wait in (((), 'iRunLoop -time 250ns\n'),
                            (('--active_tck_period', '100'), 'iRunLoop 3 -tck\n')):
            with self.subTest(flags=flags):
                # Retire the scan update shadow before the invariant wait.
                setup = '' if flags else 'iRunLoop 1 -tck\n'
                source = self.source(scans + setup + observations)
                output = self.run_tool(source, extra=('--debug', *physical, *flags))
                self.assertIn(wait, output)
                self.assertTrue(output.endswith('iNote 0b0\niNote 0b0001\niNote 0b0001\niNote 1\n'))
                for model in (self.inputs, ['--icl', 'debug/Board.icl']):
                    self.assertEqual(output, self.run_tool(generated, 'physical-again.pdl',
                                                           inputs=model, extra=physical))

    def test_three_independent_tcks_share_the_elapsed_wait(self):
        self.board('board_cascade')
        board = self.root / 'independent.icl'
        board.write_text(self.inputs[5].read_text()
                         .replace('ScanInPort DINA;', 'ScanInPort DINA; ScanInPort DINB; ScanInPort DINC;')
                         .replace('TDIB = cA.TDOA;', 'TDIB = DINB;')
                         .replace('TDIA = cB.TDOB;', 'TDIA = DINC;')
                         .replace('Port DINA; Port DOUTB;', 'Port DINB; Port DOUTB;')
                         .replace('Port DINA; Port DOUTC;', 'Port DINC; Port DOUTC;'))
        self.inputs[5] = board
        stil = self.root / 'wait.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        active = ('--active_tck_period', '100')
        reset_only = self.root / 'reset.pdl'
        reset_only.write_text(self.source('').read_text())
        self.run_tool(reset_only, 'reset-out.pdl', extra=timing)
        reset_wave = stil.read_text()
        source = self.source('iRunLoop -time 250ns\n')
        output = self.run_tool(source, extra=('--debug', *timing, *active))
        waveform = stil.read_text()
        self.assertIn('iRunLoop 3 -tck\n', output)
        stop = '  Stop;\n}\n'
        wait = ('  Loop 3 {\n'
                '    V { "CKA" = P; "CKB" = P; "CKC" = P; '
                'Drives = 100100100; Returns = XXX; }\n  }\n' + stop)
        self.assertEqual(waveform, reset_wave.removesuffix(stop) + wait)
        flat = ['--icl', 'debug/Board.icl']
        generated = self.root / 'result.pdl'
        for model, program, flags in ((flat, source, active),
                                      (self.inputs, generated, ()), (flat, generated, ())):
            self.assertEqual(output, self.run_tool(program, 'replay.pdl', inputs=model,
                                                   extra=(*timing, *flags)))
            self.assertEqual(stil.read_text(), waveform)
        skew = (*timing, '--stil_clock_timing', 'CKB', '100', '35', '80', '20',
                '--stil_clock_timing', 'CKC', '100', '45', '90', '22')
        self.assertEqual(output, self.run_tool(source, extra=('--debug', *skew, *active)))
        skewed = stil.read_text()
        reset_pattern = reset_wave.split('Pattern TapPatterns {', 1)[1].removesuffix(stop)
        pattern = skewed.split('Pattern TapPatterns {', 1)[1]
        self.assertTrue(pattern.startswith(reset_pattern))
        table, loop = re.fullmatch(r'  W (\w+);\n(.*)', pattern[len(reset_pattern):], re.S).groups()
        self.assertEqual(loop, wait)
        wave = re.search(rf'WaveformTable {table} \{{\s+Period \'100ns\';(.*?)\n  \}}',
                         skewed, re.S)[1]
        for clock, rise, fall in (('CKA', 25, 75), ('CKB', 35, 80), ('CKC', 45, 90)):
            self.assertIn(f'"{clock}" {{ 0 {{ \'0ns\' D; }} '
                          f'P {{ \'0ns\' D; \'{rise}ns\' U; \'{fall}ns\' D; }} }}', wave)
        for model, program, flags in ((flat, source, active),
                                      (self.inputs, generated, ()), (flat, generated, ())):
            self.assertEqual(output, self.run_tool(program, 'replay.pdl', inputs=model,
                                                   extra=(*skew, *flags)))
            self.assertEqual(stil.read_text(), skewed)
        board.write_text(board.read_text().replace('TCKPort CKC; ', '').replace('CKC;', 'CKB;'))
        self.assertIn('distinct root TCKs', self.run_tool(source, ok=False, extra=(*timing, *active)))
        self.assertEqual(generated.read_text(), output)
        self.assertEqual(stil.read_text(), skewed)

    def test_two_tap_active_elapsed_wait_carries_through_pattern_sets(self):
        self.board('board_distinct')
        header, first, second = (self.root / name for name in ('header.pdl', 'first.pdl', 'second.pdl'))
        header.write_text('iPDLLevel 1\niProcsForModule Board\n')
        first.write_text('iRunLoop -time 250ns\n')
        second.write_text('iRunLoop -time 150ns\n')
        stil = self.root / 'wait.stil'
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        options = ('--pattern_set', 'first', '--network_end_state', 'initial', '--pdl', first,
                   '--pattern_set', 'carry', '--no_initial_ireset', '--pdl', second,
                   '--active_tck_period', '100')
        output = self.run_tool(header, extra=(*options, *timing, '--debug'))
        waveform = stil.read_text()
        self.assertEqual(re.findall(r'^iRunLoop (\d+) -tck$', output, re.M), ['3', '2'])
        self.assertRegex(waveform, r'Loop 3 \{\s+V \{ "CKA" = P; "CKB" = P;')
        self.assertRegex(waveform, r'Loop 2 \{\s+V \{ "CKA" = P; "CKB" = P;')
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                               inputs=['--icl', 'debug/Board.icl'], extra=timing))
        self.assertEqual(stil.read_text(), waveform)

        first.write_text('iRunLoop -time 200ns\n')
        second.write_text('iRunLoop -time 400ns\n')
        mixed = (*timing, '--stil_clock_timing', 'CKB', '200', '50', '150', '40')
        output = self.run_tool(header, extra=(*options, *mixed))
        waveform = stil.read_text()
        self.assertEqual(re.findall(r'^iRunLoop -time (\d+ns)$', output, re.M), ['200ns', '400ns'])
        self.assertEqual(output, self.run_tool(self.root / 'result.pdl', 'again.pdl',
                                               extra=('--active_tck_period', '100', *mixed)))
        self.assertEqual(stil.read_text(), waveform)

    def test_stil_large_wait_uses_portable_loop_counts(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        stil = self.root / 'wait.stil'
        options = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        for count in (2147483648, 18446744073709551615):
            with self.subTest(count=count):
                program.write_text(f'iProcsForModule SliceTop\niReset\niRunLoop {count} -tck\n')
                self.assertIn(f'iRunLoop {count} -tck\n', self.run_tool(program, extra=options))
                pattern = stil.read_text().split('Pattern TapPatterns {\n')[1]
                loops = []
                pulses = 0
                for line in pattern.splitlines():
                    loop = re.fullmatch(r'\s*Loop (\d+) \{', line)
                    if loop:
                        self.assertLessEqual(int(loop[1]), 2147483647)
                        loops.append(int(loop[1]))
                    elif line.strip() == '}' and loops:
                        loops.pop()
                    elif '"TCK" = P; Drives = 100; Returns = X;' in line:
                        repeats = 1
                        for value in loops:
                            repeats *= value
                        pulses += repeats
                self.assertEqual(pulses, count + 1)  # Includes the reset-to-idle pulse.

    def test_stil_rejects_invalid_wait_without_replacing_patterns(self):
        self.inputs = ['--icl', FIXTURE.parent / 'resources/slices.icl',
                       '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'wait.pdl'
        stil = self.root / 'wait.stil'
        pdl = self.root / 'result.pdl'
        stil.write_text('previous STIL')
        pdl.write_text('previous PDL')
        options = ('--stil', stil, '--stil_timing', '100', '25', '75', '20')
        for body, diagnostic in (
            ('iRunLoop 3 -tck', 'TCK idle replay requires explicit iReset'),
            ('iReset; iWrite core.target 5; iRunLoop 3 -tck', 'iRunLoop has unapplied operations'),
            ('iReset; iScan -ir tap 4 -si 3; iRunLoop 3 -tck', 'iRunLoop has unapplied operations'),
            ('iRunLoop -time 250ns', 'absolute-time wait requires initialized TAPs'),
            ('iReset; iWrite core.target 5; iRunLoop -time 250ns', 'iRunLoop has unapplied operations'),
            ('iReset; iScan -ir tap 4 -si 3; iRunLoop -time 250ns', 'iRunLoop has unapplied operations'),
            ('iReset; set time 250GHz; iRunLoop -time $time', 'invalid PDL time value'),
            ('iReset; iRunLoop -time 1844674407370955161501ns', 'STIL wait cycle count exceeds'),
        ):
            with self.subTest(body=body):
                program.write_text('iPDLLevel 1\niProcsForModule SliceTop\n' + body + '\n')
                self.assertIn(diagnostic, self.run_tool(program, extra=options, ok=False))
                self.assertEqual(pdl.read_text(), 'previous PDL')
                self.assertEqual(stil.read_text(), 'previous STIL')
        self.board('board_shared')
        program = self.source('iRunLoop 3 -tck\n')
        self.assertIn('distinct root TCKs',
                      self.run_tool(program, extra=options, ok=False))
        self.board('board_distinct')
        program.write_text('iPDLLevel 1\niProcsForModule Board\niRunLoop -time 250ns\n')
        self.assertIn('initialized TAPs',
                      self.run_tool(program, extra=options, ok=False))
        self.assertEqual(pdl.read_text(), 'previous PDL')
        self.assertEqual(stil.read_text(), 'previous STIL')

    def test_stil_retains_concrete_route_preparation(self):
        original = (FIXTURE.parent / 'resources/vendor.icl').read_text()
        registers = []
        previous = 'si'
        for index in range(32):
            name = f'extra_{index}'
            registers.append(f"  ScanRegister {name} {{ ScanInSource {previous}; ResetValue 1'b0; }}\n")
            previous = name
        target = '  ScanRegister value[7:0] { ScanInSource si;'
        model = self.root / 'resource.icl'
        model.write_text(original.replace(target, ''.join(registers) +
                                          target.replace('Source si', f'Source {previous}'), 1))
        self.inputs = ['--icl', model, '--bsdl', 'AccessProbe', tap.FIXTURE / 'simple.bsdl']
        program = self.root / 'resource.pdl'
        program.write_text('iPDLLevel 1\niProcsForModule ResourceAccessTop\niReset\n'
                           'iWrite core.leaf.value 5\niApply\n')
        expected = self.run_tool(program, 'ordinary.pdl')
        stil = self.root / 'resource.stil'
        self.assertEqual(expected, self.run_tool(program, extra=(
            '--stil', stil, '--stil_timing', '100', '25', '75', '20')))
        self.assertEqual(expected.count('iApply\n'), 3)
        self.assertGreater(stil.read_text().count('V {'), 52)

    def test_physical_setup_cleanup_restores_each_tap_on_its_own_clock(self):
        corpus = tap.ROOT / 'tests/cases/pass/tessent/eda'
        self.inputs = ['--icl', FIXTURE / 'inserted_board/board.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fb33604de4d0ce75.icl',
                       corpus / 'chip_top_rtl1_tessent_tap_main_fsm_bf20eb113a8d5606.icl']
        source = self.root / 'setup.pdl'
        source.write_text('''iPDLLevel 1
iProcsForModule TimedTaps
iProc setup {} {
    iWrite tapA.instruction 0; iApply
    iWrite tapB.instruction 0; iApply
}
''')
        stil = self.root / 'setup.stil'
        physical = ('--physical_pdl',)
        timing = ('--stil', stil, '--stil_timing', '100', '25', '75', '20',
                  '--stil_clock_timing', 'ckB', '200', '50', '150', '40')
        setup = ('--test_setup_icall', 'setup', '--test_setup_network_end_state', 'reset_all')
        pdl = self.run_tool(source, extra=(*physical, *setup, '--debug', *timing))
        self.assertEqual(self.run_tool(source, 'physical.pdl', extra=(*physical, *setup)), pdl)
        self.assertIn('iWrite tapA.instruction 0b1111\niApply', pdl)
        self.assertIn('iWrite tapB.instruction 0b1111\niApply', pdl)
        reference = stil.read_text()
        self.assertRegex(reference, r'V \{ "ckA" = P; "ckB" = 0;')
        self.assertRegex(reference, r'V \{ "ckA" = 0; "ckB" = P;')
        self.assertEqual(pdl, self.run_tool(self.root / 'result.pdl', 'flat.pdl',
                                             inputs=('--icl', 'debug/TimedTaps.icl'),
                                             extra=(*physical, *timing)))
        self.assertEqual(reference, stil.read_text())

    def test_modeled_returns_belong_to_the_addressed_lane(self):
        self.board('board_distinct')
        source = self.source('''
iScan -ir IFB 4 -si 15 -so 0; iApply
iScan IFA 32 -si 0 -so 0; iApply
iNote [iGetReadData IFB -bin]; iNote [iGetReadData IFA -hex]
iNote [iGetMiscompares IFB -dec]; iNote [iGetStatus]
''')
        mode = ('--physical_pdl', '--model_readback')
        text = self.run_tool(source, extra=mode + ('--debug',))
        notes = [line for line in text.splitlines() if line.startswith('iNote ')
                 and line[6:7].isdigit()]
        self.assertEqual(notes, ['iNote 0b0001', 'iNote 0x10000003', 'iNote 1', 'iNote 4'])
        flat = ['--icl', 'debug/Board.icl']
        self.assertEqual(text, self.run_tool(source, 'flat.pdl', inputs=flat, extra=mode))

    def test_invalid_request_preserves_existing_output(self):
        self.board('board_shared')
        existing = self.root / 'result.pdl'
        existing.write_text('previous pattern')
        for setup, diagnostic in (
                ('iScan -ir IFA 4 -si 3; iScan -ir IFB 4 -si 3', 'one scan per apply'),
                ('iScan -ir IFA 4 -si 0bxxx1', 'binary'),
                ('iScan -ir IFB 4 -si 15 -so 0', 'expected 0, observed 1'),
                ('iScan IFB 31 -si 0', 'length differs')):
            with self.subTest(setup=setup):
                source = self.source(setup + '; iApply')
                error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
                self.assertIn(diagnostic, error)
                self.assertEqual(existing.read_text(), 'previous pattern')

    def test_data_register_requires_domain_qualified_update(self):
        self.board('board_distinct')
        board = self.root / 'data_board.icl'
        board.write_text((FIXTURE / 'board_distinct/board.icl').read_text().replace(
            'Module Board {', "Module Board { DataRegister side { WriteDataSource 1'b1; }"))
        self.inputs[self.inputs.index(FIXTURE / 'board_distinct/board.icl')] = board
        source = self.source('iScan IFB 32 -si 0; iApply')
        error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
        self.assertIn('scan-only storage', error)

    def test_other_tap_register_clock_must_belong_to_its_domain(self):
        source, bsdl = network(separate_clocks=True)
        interfaces = ''.join(
            f'ScanInterface lane{i} {{ Port TDI{i}; Port TDO{i}; Port TMS{i}; '
            f'Port TCK{i}; Port TRST{i}; }}' for i in range(2))
        source = source.replace('Module MultiTapTop {', 'Module MultiTapTop {' + interfaces)
        source = source.replace('InputPort reset = TRST1;',
                                "InputPort reset = TRST1; InputPort clock = TCK0;")
        model, bindings, program = (self.root / name for name in ('mixed.icl', 'board.bsdl', 'scan.pdl'))
        model.write_text(source)
        bindings.write_text(bsdl)
        program.write_text('iProcsForModule MultiTapTop\niReset; iScan -ir lane0 4 -si 3; iApply')
        self.inputs = ['--icl', model, '--bsdl', 'Probe0', bindings, '--bsdl', 'Probe1', bindings]
        error = self.run_tool(program, extra=('--physical_pdl',), ok=False)
        self.assertIn('peer controls', error)

    def test_shared_tms_and_clock_rejects_targeted_csu(self):
        self.board('board_shared', True)
        source = self.source('iScan -ir IFB 4 -si 15 -so 1; iApply')
        error = self.run_tool(source, extra=('--physical_pdl',), ok=False)
        self.assertIn('shared TCK and TMS', error)


if __name__ == '__main__':
    unittest.main()
