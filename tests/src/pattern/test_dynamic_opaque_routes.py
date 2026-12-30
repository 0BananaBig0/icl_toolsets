#!/usr/bin/env python3
"""Opaque scalar routes execute only their active pre-CSU intervals."""
import unittest

import test_modeled_child_prefix as helpers
from benchmark_dynamic_opaque_routes import model

CASES = helpers.helpers.helpers.ROOT/'tests/cases/ours/pattern_generation'


def single():
    source = (CASES/'active_child_raw/model.icl').read_text()
    source = source.replace(" ScanRegister value[7:0] { ScanInSource si; CaptureSource value; ResetValue 8'b0; }\n",'')
    source = source.replace('ScanOutPort so { Source value[0]; }','ScanOutPort so;')
    return source.replace("Port reset; }","Port reset; DefaultLoadValue 8'b0; }",1).replace('Module Top','Module Chains')


def mixed():
    visible = helpers.model().split('Module Chains {',1)[0].replace('Module Leaf','Module Visible')
    return visible+model(2,8).replace('Instance child1 Of Leaf','Instance child1 Of Visible')


def one_hot(name, visible=False):
    source = (CASES/'gated_sib_raw'/name).read_text().replace('Module Top', 'Module Chains')
    source = source.replace("Port reset; }", "Port reset; DefaultLoadValue 8'b0; }", 1)
    if visible:
        return source.replace("CaptureSource value; ResetValue 8'b0;",
                              "CaptureSource 8'bx; ResetValue 8'bx;")
    source = source.replace(" ScanRegister value[7:0] { ScanInSource si; CaptureSource value; ResetValue 8'b0; }\n", '')
    return source.replace('Source value[0]; Enable sel;', 'Enable sel;')


class DynamicOpaqueRoutes(unittest.TestCase):
    setUp = helpers.ModeledChildPrefix.setUp
    run_tool = helpers.ModeledChildPrefix.run_tool
    notes = helpers.ModeledChildPrefix.notes
    continued = helpers.ModeledChildPrefix.continued

    def test_inactive_child_hidden_parent(self):
        model = single().replace(' ScanOutPort so { Source open; }', '''
 ScanRegister hidden[3:0] { ScanInSource open; ResetValue 0; }
 ScanMux so_mux SelectedBy open { 1'b0: open; 1'b1: hidden[0]; }
 ScanOutPort so { Source so_mux; }''')
        generated, reference = self.continued(model, '''iReset
iScan child.local 8 -si 0xa6 -so 0b0xxxxxxx -stable; iApply
iWrite open 0; iApply
iTake hidden; iState hidden 11; iWrite open 1; iApply
iRelease hidden
''', '''iRead open 1; iApply
iNote [iGetMiscompares child.local -bin]
iScan child.local 8 -si 0x35 -so 0bx -stable; iApply
iNote [iGetReadData child.local -bin]
''', [b'0bx0000000', b'0bxxxxxxxx'])
        self.assertIn(b'iWrite open 0b1', generated)
        self.assertNotIn(b'__opaque_scan_state', reference)

        for width in (1024, 2048):
            with self.subTest(width=width):
                wide = model.replace("DefaultLoadValue 8'b0", f"DefaultLoadValue {width}'b0")
                seed = f'iScan child.local {width} -si 0xa6 -so 0bx -stable; iApply\n'
                tail = ('iRead open 1; iApply\niNote [iGetReadData open -bin]\n'
                        f'iScan child.local {width} -si 0x35 -so 0bx -stable; iApply\n'
                        'iNote [iGetReadData child.local -bin]\n')
                notes = [b'0b1', b'0b' + b'x' * width]
                automatic, _ = self.continued(wide, 'iReset\n' + seed, tail, notes)
                self.assertIn(b'iWrite open 0b1', automatic)
                prefix = ('iReset\niState open 1\n' + seed + 'iRead open 1; iApply\n'
                          'iWrite open 0; iApply\niTake hidden; iState hidden 11; '
                          'iWrite open 1; iApply\niRelease hidden\n')
                _, replay = self.continued(wide, prefix, tail, notes)
                self.assertNotIn(b'__opaque_scan_state', replay)

                # The mux still bypasses the child, but its CSU is enabled.
                icl, pdl, out = (self.root / n for n in ('fanout.icl', 'fanout.pdl', 'bad.pdl'))
                icl.write_text(wide.replace('InputPort sel = open;', 'InputPort sel = sel;'))
                pdl.write_text('iPDLLevel 1\niProcsForModule Chains\niReset\n'
                               'iTake hidden; iState hidden 11; iWrite open 1; iApply\n')
                out.write_text('previous')
                self.assertIn('scan event resource limit', self.run_tool(icl, pdl, out.name, ok=False))
                self.assertEqual(out.read_text(), 'previous')

    def test_one_hot_child_preparation_and_stable_fill(self):
        generated, reference = self.continued(one_hot('one_hot.icl'), '''iReset
iScan child.local 8 -si 0xa6 -so 0bx -stable; iApply
''', '''iRead open 1; iApply
iNote [iGetReadData open -bin]; iNote [iGetReadData child.local -bin]
iNote [iGetMiscompares child.local -bin]; iNote [iGetStatus]
if {![catch {iGetReadData client}]} {error {implicit root history invented}}
''', [b'0b1', b'0bxxxxxxxx', b'0b00000000', b'0'])
        self.assertEqual(generated.count(b'iWrite open 0b1\n'), 1)
        self.assertIn(b'iScan client 9 -si 0b101001101', generated)
        self.assertNotIn(b'__opaque_scan_state', reference)
        self.assertNotIn(b'__opaque_scan_state', (self.root/'debug/Chains.icl').read_bytes())

    def test_one_hot_idle_holds_route_fill_and_unknown_status(self):
        generated, reference = self.continued(one_hot('one_hot.icl'), '''iReset; iRunLoop 2
iScan child.local 8 -si 0xa6 -so 0b0xxxxxxx -stable; iApply
iRunLoop 3 -tck
''', '''iRead open 1; iApply
iNote [iGetReadData open -bin]; iNote [iGetMiscompares child.local -bin]
if {![catch {iGetStatus -clear}]} {error {unknown status returned}}
if {![catch {iGetReadData client}]} {error {wait invented a root read}}
''', [b'0b1', b'0bx0000000'])
        self.assertEqual(generated.count(b'\niScan client 9 -si 0b101001101'), 1)
        self.assertTrue(generated.endswith(b'iRunLoop 3 -tck\n'))
        elapsed = self.root/'elapsed.pdl'
        elapsed.write_text((self.root/'full.pdl').read_text().replace('3 -tck', '-time 250ns'))
        self.assertEqual(reference, self.run_tool(self.root/'source.icl', elapsed,
                         'elapsed-result.pdl', extra=('--active_tck_period', '100')))

    def test_one_hot_siblings_switch_preserving_unknown_child_histories(self):
        for name in ('three_way.icl', 'nested_one_hot.icl'):
            with self.subTest(name=name):
                generated, reference = self.continued(one_hot(name), '''iReset
iScan client 3 -si 2 -so 1; iApply
iScan a.local 8 -si 0xa6 -so 0bx -stable; iApply
iScan client 11 -si 0b10100110100 -so 0bxxxxxxxx010; iApply
iScan b.local 8 -si 0x5b -so 0b0xxxxxxx -stable; iApply
iScan client 11 -si 0b01011011010 -so 0bxxxxxxxx100; iApply
''', '''iNote [iGetReadData client -bin]
iNote [iGetReadData a.local -bin]; iNote [iGetReadData b.local -bin]
iNote [iGetMiscompares a.local -bin]; iNote [iGetMiscompares b.local -bin]
if {![catch {iGetStatus -clear}]} {error {unknown status returned}}
if {![catch {iGetStatus}]} {error {unknown status cleared}}
''', [b'0bxxxxxxxx100', b'0bxxxxxxxx', b'0bxxxxxxxx', b'0b00000000', b'0bx0000000'])
                scans = [line for line in generated.splitlines() if line.startswith(b'iScan ')]
                self.assertEqual([line.split()[2] for line in scans], [b'3'] + [b'11'] * 4)
                twin = self.root/'visible.icl'
                twin.write_text(one_hot(name, visible=True))
                control = self.run_tool(twin, self.root/'full.pdl', 'visible.pdl')
                self.assertEqual(self.notes(reference), self.notes(control))
                self.assertEqual(scans, [line for line in control.splitlines() if line.startswith(b'iScan ')])

    def test_mux_bypass_can_share_the_opaque_scan_input(self):
        source = single().replace(' ScanOutPort so;', ' ScanOutPort so; ScanOutPort bypass { Source si; }')
        source = source.replace("1'b0: si;", "1'b0: child.bypass;")
        self.continued(source, '''iReset
iScan client 1 -si 1; iApply
iScan client 9 -si 5; iApply
''', 'iNote [iGetReadData client -bin]\n', [b'0bxxxxxxxx1'])

    def test_inverted_one_hot_return_keeps_local_care_mask(self):
        source = one_hot('one_hot.icl').replace('Port child.so;', 'Port ~child.so;')
        generated, _ = self.continued(source, '''iReset
iScan child.local 8 -si 0xa6 -so 0b01x0x1x0 -stable; iApply
''', 'iNote [iGetMiscompares child.local -bin]\n', [b'0bxx0x0x0x'])
        self.assertIn(b'\niScan client 9 -si 0b101001100 -so 0b10x1x0x1x -stable\n', generated)

    def test_one_hot_serial_merge_uses_each_pre_update_width(self):
        leaf, top = one_hot('three_way.icl').split('Module Chains {')
        source = (leaf.replace("8'b0", "4'b0") +
                  leaf.replace("8'b0", "7'b0").replace('ThreeWayLeaf', 'WideLeaf') +
                  'Module Chains {' + top.replace('Instance b Of ThreeWayLeaf', 'Instance b Of WideLeaf'))
        generated, _ = self.continued(source, '''iProc first {} {iScan client 3 -si 2 -so 1; iApply}
iProc second {} {iScan client 7 -si 0b1010100 -so 0bxxxx010; iApply}
iProc third {} {iScan client 10 -si 0b1010010001 -so 0bxxxxxxx100; iApply}
iReset; iMerge -begin; iCall first; iCall second; iCall third; iMerge -end
''', '''iNote [iGetReadData client -bin]; iNote [iGetStatus]
iScan client 3 -si 1 -so 1; iApply; iNote [iGetReadData client -bin]
''', [b'0bxxxxxxx100', b'0', b'0b001'])
        scans = [line.split()[2] for line in generated.splitlines() if line.startswith(b'iScan ')]
        self.assertEqual(scans, [b'3', b'7', b'10'])

    def test_one_hot_rejects_unproven_routes_without_publishing(self):
        direct, nested = one_hot('one_hot.icl'), one_hot('nested_one_hot.icl')
        opened = 'iScan client 1 -si 1; iApply; '
        icl, pdl, out = (self.root/name for name in ('source.icl', 'bad.pdl', 'out.pdl'))
        out.write_bytes(b'prior output')
        for source, program, diagnostic in (
            (direct.replace('Enable sel;', 'Enable ~sel;', 1), opened, 'complete static root'),
            (direct.replace('Enable sel;', "Enable 1'b1;", 1), opened, 'complete static root'),
            (direct, opened+'iScan client 8 -si 0; iApply', 'length differs'),
            (direct, opened+'iScan child.local 8 -si 0; iApply; iRead open 1; iApply', 'length is unknown'),
            (direct, 'iTake open; iState open 0; iScan child.local 8 -si 1; iApply', 'unreserved parent'),
            (nested, 'iState mode 0bx10; iScan client 11 -si 1; iApply', 'known complete root route'),
            (nested, 'iState mode 0bx10; iRunLoop 1', 'known complete root route'),
            (nested, 'iScan client 3 -si 6; iApply; iScan client 11 -si 1; iApply', 'known complete root route'),
        ):
            with self.subTest(program=program, diagnostic=diagnostic):
                icl.write_text(source)
                pdl.write_text('iPDLLevel 1\niReset; '+program+'\n')
                self.assertIn(diagnostic, self.run_tool(icl, pdl, out.name, ok=False))
                self.assertEqual(out.read_bytes(), b'prior output')

    def test_opaque_selector_crosses_a_modeled_output_port(self):
        selector = """Module RouteSelectorCell {
 ScanInPort si;
 ScanOutPort so { Source open; }
 DataOutPort selected { Source open; }
 ScanRegister open { ScanInSource si; CaptureSource open; ResetValue 1'b0; }
}
"""
        source = single().replace('Module Chains {', selector + 'Module Chains {')
        source = source.replace('InputPort sel = open;', 'InputPort sel = ctrl.selected;')
        source = source.replace('SelectedBy open', 'SelectedBy ctrl.selected')
        source = source.replace(
            " ScanRegister open { ScanInSource route; CaptureSource open; ResetValue 1'b0; }",
            ' Instance ctrl Of RouteSelectorCell { InputPort si = route; }')
        source = source.replace('ScanOutPort so { Source open; }\n ScanInterface client',
                                'ScanOutPort so { Source ctrl.so; }\n ScanInterface client')
        prefix = '''iReset
iScan child.local 8 -si 0xa6 -so 0bxxxxxxxx -stable; iApply
'''
        suffix = '''iNote [iGetReadData child.local -bin]
iNote [iGetMiscompares child.local -bin]
iRead ctrl.open 1; iApply
iNote [iGetReadData ctrl.open -dec]
iNote [iGetStatus]
'''
        generated, reference = self.continued(source, prefix, suffix,
                                              [b'0bxxxxxxxx', b'0b00000000', b'1', b'0'])
        self.assertIn(b'iWrite ctrl.open 0b1\niApply\n', generated)
        self.assertIn(b'iScan client 9 -si 0b101001101', generated)
        self.assertEqual(generated.count(b'\niApply\n'), 2)
        self.assertNotIn(b'__opaque_scan_state', generated)
        self.assertNotIn(b'__opaque_scan_state', (self.root / 'debug/Chains.icl').read_bytes())

        twin = self.root / 'visible.icl'
        twin.write_text(source.replace(
            'ScanOutPort so;', "ScanRegister value[7:0] { ScanInSource si; CaptureSource 8'bx; ResetValue 8'bx; }\n"
            ' ScanOutPort so { Source value[0]; }', 1))
        control = self.run_tool(twin, self.root / 'full.pdl', 'visible.pdl')
        self.assertEqual(self.notes(control), self.notes(reference))
        self.assertEqual([line for line in control.splitlines() if line.startswith(b'iScan ')],
                         [line for line in reference.splitlines() if line.startswith(b'iScan ')])

    def test_unused_parent_output_preserves_modeled_port_read(self):
        source = single().replace(' ScanMux route',
                                  ' DataOutPort selected { Source open; }\n ScanMux route')
        icl, pdl = self.root / 'monitor.icl', self.root / 'monitor.pdl'
        icl.write_text(source)
        pdl.write_text('iPDLLevel 1\niReset\niRead selected 0; iApply\n'
                       'iNote [iGetReadData selected -bin]\n')
        result = self.run_tool(icl, pdl)
        self.assertEqual(self.notes(result), [b'0b0'])

    def test_root_opening_then_child_returns_unknown_without_root_overwrite(self):
        generated,_ = self.continued(single(),'''iReset
iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
''','''iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
iNote [iGetReadData client -bin]; iNote [iGetStatus]
''',[b'0bxxxxxxxx',b'0b00000000',b'0b0',b'0'])
        self.assertEqual(sum(line.startswith(b'iScan ') for line in generated.splitlines()),2)
        self.assertNotIn(b'__opaque_scan_state',generated)

    def test_closure_keeps_cared_unknown_child_history_and_unknown_status(self):
        self.continued(single(),'''iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0b0xxxxxxx; iApply
iScan client 9 -si 0 -so 0bx; iApply
''','''iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
if {![catch {iGetStatus -clear}]} {error {unknown status returned}}
if {![catch {iGetStatus}]} {error {unknown status cleared}}
iNote unknown
''',[b'0bxxxxxxxx',b'0bx0000000',b'unknown'])

    def test_disjoint_children_preserve_actual_old_root_geometry(self):
        generated,_ = self.continued(model(2,8),'''iReset
iScan client 10 -si 0b1011110011 -so 0bx; iApply
iScan child0.local 8 -si 165 -so 0bx; iScan child1.local 8 -si 60 -so 0bx; iApply
iScan client 26 -si 0b10100000000000000000010011 -so 0bx; iApply
''','''iNote [iGetReadData child0.local -bin]; iNote [iGetReadData child1.local -bin]
iNote [iGetMiscompares child0.local -bin]; iNote [iGetMiscompares child1.local -bin]
iNote [iGetReadData client -bin]; iNote [iGetStatus]
''',[b'0bxxxxxxxx',b'0bxxxxxxxx',b'0b00000000',b'0b00000000',
     b'0b101xxxxxxxx1xxxxxxxx110011',b'0'])
        self.assertIn(b'iScan client 26 -si 0b10110100101100111100110011 -so ',generated)
        self.assertEqual(sum(line.startswith(b'iScan ') for line in generated.splitlines()),3)

    def test_root_only_scans_do_not_invent_child_history(self):
        self.continued(single(),'''iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan client 9 -si 0b101001010 -so 0bx; iApply
''','''if {![catch {iGetReadData child.local}]} {error {unrequested child history invented}}
iNote [iGetReadData client -bin]; iNote [iGetStatus]
''',[b'0bxxxxxxxx1',b'0'])

    def test_inactive_sibling_keeps_history_without_requiring_implicit_length(self):
        close = '0b101'+'0'*8+'1'+'0'*8+'0'+'10011'
        generated,_ = self.continued(model(2,8),'''iReset
iScan client 10 -si 0b1011110011 -so 0bx; iApply
iScan child1.local 8 -si 90 -so 0b0xxxxxxx; iApply
iScan client 26 -si '''+close+''' -so 0bx; iApply
iScan child0.local 8 -si 165 -so 0bx -stable; iApply
''','''iNote [iGetReadData child0.local -bin]; iNote [iGetReadData child1.local -bin]
iNote [iGetMiscompares child0.local -bin]; iNote [iGetMiscompares child1.local -bin]
if {![catch {iGetStatus -clear}]} {error {unknown status returned}}
iNote unknown
''',[b'0bxxxxxxxx',b'0bxxxxxxxx',b'0b00000000',b'0bx0000000',b'unknown'])
        self.assertIn(b'iScan client 18 -si ',generated)

    def test_old_history_survives_closed_route_cancel_reset_and_reopen(self):
        self.continued(single(),'''iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0b10xxxxxx -stable; iApply
iScan client 9 -si 0 -so 0bx; iApply
''','''iScan child.local 9 -si 0; iReset
iScan client 1 -si 1 -so 0bx; iApply
iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
iScan child.local 8 -si 60 -so 0bx; iApply
iNote [iGetMiscompares child.local -bin]
if {![catch {iGetStatus}]} {error {unknown status lost}}
iNote unknown
''',[b'0bxxxxxxxx',b'0bxx000000',b'0b00000000',b'unknown'])

    def test_default_regeneration_retains_opaque_intent_without_observations(self):
        icl,script,tail = (self.root/n for n in ('source.icl','source.pdl','tail.pdl'))
        icl.write_text(single())
        script.write_text('''iPDLLevel 1
iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
''')
        prefix = self.run_tool(icl,script,'prefix.pdl',modeled=False)
        self.assertIn(b'modeled opaque child raw history ',prefix)
        self.assertEqual(self.run_tool(icl,self.root/'prefix.pdl','again.pdl',modeled=False),prefix)
        tail.write_text('iPDLLevel 1\niGetReadData child.local\n')
        self.assertIn('requires hardware readback',self.run_tool(icl,self.root/'again.pdl',
            'unavailable.pdl',modeled=False,ok=False,extra=('--pdl',str(tail))))
        tail.write_text('''iPDLLevel 1
iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
iNote [iGetStatus -clear]; iNote [iGetStatus]
''')
        output = self.run_tool(icl,self.root/'again.pdl','observed.pdl',extra=('--pdl',str(tail)))
        self.assertEqual(self.notes(output),[b'0bxxxxxxxx',b'0b00000000',b'0',b'0'])

    def test_local_reset_preserves_namespaced_unknown_history_getters(self):
        icl,script,tail = (self.root/n for n in ('source.icl','source.pdl','tail.pdl'))
        icl.write_text(single())
        script.write_text('''iPDLLevel 1
iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
iScan client 9 -si 0 -so 0bx; iApply
''')
        self.run_tool(icl,script,'prefix.pdl')
        definition = 'iProc result {} {iNote [iGetReadData child.local -bin]; iNote [iGetStatus -clear]}'
        tail.write_text('iPDLLevel 1\niProcsForModule Chains -iProcNameSpace ops\n'+definition+
                        '\niCall ops::result; iNote [iGetStatus]\n')
        reference = self.run_tool(icl,self.root/'prefix.pdl','reference.pdl',extra=('--pdl',str(tail)))
        self.assertEqual(self.notes(reference),[b'0bxxxxxxxx',b'0',b'0'])
        for source_icl in (icl,self.root/'debug/Chains.icl'):
            reset = self.root/'reset.pdl'
            output = self.run_tool(source_icl,self.root/'prefix.pdl','reset/result.pdl',
                extra=('--pdl',str(tail),'--only_release_local_reset',str(reset)))
            self.assertEqual(output,reference)
            self.assertIn(definition,reset.read_text())
            self.assertEqual(self.run_tool(source_icl,reset,'reset/replayed.pdl'),reference)

    def test_inverted_bypass_data_keeps_opaque_actual_bits_unknown(self):
        source = single().replace("1'b1: child.so;","1'b1: ~child.so;")
        self.continued(source,'''iReset; iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
iScan client 9 -si 0 -so 0bx; iApply
''','''iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
iNote [iGetReadData client -bin]; iNote [iGetStatus]
''',[b'0bxxxxxxxx',b'0b00000000',b'0bxxxxxxxx1',b'0'])

    def test_closed_root_note_cannot_replace_older_care_mask(self):
        generated,_ = self.continued(single(),'''iReset
iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0b0xxxxxxx; iApply
iScan client 9 -si 0 -so 0bx; iApply
iScan client 1 -si 0 -so 0bx; iApply
iNote -comment {modeled opaque child raw history client child.local 0bxxxxxxxx}
''','''iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
if {![catch {iGetStatus}]} {error {unknown status lost}}
iNote unknown
''',[b'0bxxxxxxxx',b'0bx0000000',b'unknown'])
        self.assertIn(b'iNote -comment "modeled opaque child raw history client child.local 0bxxxxxxxx"',generated)

    def test_shared_deep_mux_arms_do_not_expand_exponentially(self):
        arms = ''
        for i in range(512):
            source = 'si' if not i else 'bypass%d'%(i-1)
            arms += " ScanMux bypass%d SelectedBy open {1'b0: %s; 1'b1: %s;}\n"%(i,source,source)
        source = single().replace(' ScanMux route',arms+' ScanMux route')
        source = source.replace("1'b0: si; 1'b1: child.so;","1'b0: bypass511; 1'b1: child.so;")
        generated,_ = self.continued(source,'''iReset
iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
''','iNote [iGetReadData child.local -bin]; iNote [iGetStatus]\n',
            [b'0bxxxxxxxx',b'0'])
        self.assertEqual(sum(line.startswith(b'iScan ') for line in generated.splitlines()),2)

    def test_unselected_cycle_is_rejected_before_opening(self):
        source = single().replace('InputPort si = si;','InputPort si = open;')
        icl,pdl = self.root/'source.icl',self.root/'source.pdl'
        icl.write_text(source)
        pdl.write_text('iPDLLevel 1\niReset; iScan client 1 -si 1; iApply\n')
        self.assertIn('raw scan',self.run_tool(icl,pdl,'bad.pdl',ok=False))

    def test_held_selector_aliases_and_typed_duplicate_notes(self):
        source = single().replace(' ScanMux route',' Alias held = open;\n ScanMux route')
        source = source.replace('SelectedBy open','SelectedBy held')
        source = source.replace('InputPort sel = open;','InputPort sel = held;')
        generated,_ = self.continued(source,'''iReset
iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 60 -so 0bx; iApply
iNote -status {modeled opaque child raw history client child.local 0bxxxxxxxx}
iNote -status {modeled opaque child raw history client child.local 0bxxxxxxxx}
''','''iNote [iGetReadData child.local -bin]; iNote [iGetMiscompares child.local -bin]
iNote [iGetStatus]
''',[b'0bxxxxxxxx',b'0b00000000',b'0'])
        self.assertEqual(sum(line.startswith(b'iScan ') for line in generated.splitlines()),2)

    def test_empty_opaque_merge_preserves_root_history_without_extra_csu(self):
        generated,_ = self.continued(single(),'''
iReset; iScan client 1 -si 1 -so 0bx; iApply
iMerge -begin; iMerge -end
''','''iNote [iGetReadData client -bin]; iNote [iGetStatus]
if {![catch {iGetReadData child.local}]} {error {implicit child history invented}}
''',[b'0b0',b'0'])
        self.assertEqual(generated.count(b'\niApply\n'),1)

    def test_ordinary_parent_access_does_not_activate_an_inactive_opaque_leaf(self):
        for reclosed in (False,True):
            for command in ('iWrite head 5','iRead head 0'):
                with self.subTest(reclosed=reclosed,command=command):
                    prefix = 'iReset; iScan client 9 -si '+('0b000100000' if reclosed else '0')+' -so 0bx; iApply\n'
                    if reclosed:
                        prefix += '''iScan child0.local 8 -si 165 -so 0bx; iApply
iScan client 17 -si 0 -so 0bx; iApply
'''
                    prefix += command+'; iApply\n'
                    old_root = b'0b000xxxxxxxx100000' if reclosed else b'0b000000000'
                    generated,reference = self.continued(model(),prefix,
                        'iNote [iGetReadData client -bin]; iNote [iGetStatus]\n',[old_root,b'0'])
                    self.assertEqual(generated.count(b'\niApply\n'),4 if reclosed else 2)
                    twin = self.root/'twin.icl';twin.write_text(model(visible=True))
                    control = self.run_tool(twin,self.root/'full.pdl','twin.pdl')
                    self.assertEqual(reference.replace(b'modeled opaque child raw history ',
                                                       b'modeled dynamic child raw history '),control)

    def test_modeled_child_history_survives_an_inactive_opaque_sibling(self):
        generated,_ = self.continued(mixed(),'''iReset
iScan client 10 -si 0b0000100000 -so 0bx; iApply
iScan child1.local 8 -si 165 -so 0; iApply
''','''iNote [iGetReadData child1.local -bin]; iNote [iGetMiscompares child1.local -bin]
iNote [iGetReadData client -bin]; iNote [iGetStatus]
if {![catch {iGetReadData child0.local}]} {error {inactive opaque history invented}}
''',[b'0b00000000',b'0b00000000',b'0b0000000000',b'0'])
        self.assertIn(b'modeled dynamic child raw history client child1.local 0b00000000',generated)

    def test_mixed_requests_keep_both_history_families_and_default_regeneration(self):
        generated,_ = self.continued(mixed(),'''iReset
iScan client 10 -si 0b0001100000 -so 0bx; iApply
iScan child0.local 8 -si 60 -so 0bx
iScan child1.local 8 -si 165 -so 0; iApply
''','''iNote [iGetReadData child1.local -bin]; iNote [iGetMiscompares child1.local -bin]
iNote [iGetReadData child0.local -bin]; iNote [iGetMiscompares child0.local -bin]
iNote [iGetStatus]
''',[b'0b00000000',b'0b00000000',b'0bxxxxxxxx',b'0b00000000',b'0'])
        self.assertIn(b'modeled dynamic child raw history client child1.local 0b00000000',generated)
        self.assertIn(b'modeled opaque child raw history client child0.local 0bxxxxxxxx',generated)
        self.assertEqual(self.run_tool(self.root/'source.icl',self.root/'prefix.pdl',
                                      'default.pdl',modeled=False),generated)

    def test_identical_mux_arms_do_not_qualify_as_an_opaque_bypass(self):
        for upstream in (False,True):
            with self.subTest(upstream=upstream):
                source = model().replace("CaptureSource enable0; ResetValue 0;",
                                         "CaptureSource enable0; ResetValue 1;")
                source = source.replace("DefaultLoadValue 9'b0;","DefaultLoadValue 17'b0;")
                if upstream:
                    source = source.replace('InputPort si = head[0];','InputPort si = route0;')
                    source = source.replace("1'b1: child0.so;","1'b1: head[0];")
                    source = source.replace('ScanInSource route0;','ScanInSource child0.so;')
                else:
                    source = source.replace("1'b0: head[0];","1'b0: child0.so;")
                icl,pdl = self.root/'source.icl',self.root/'source.pdl'
                icl.write_text(source)
                pdl.write_text('iPDLLevel 1\niReset; iScan child0.local 8 -si 1 -so 0bx; iApply\n')
                self.assertIn('raw scan',self.run_tool(icl,pdl,'bad.pdl',ok=False))

    def test_real_bypass_is_independent_of_mux_choice_order(self):
        source = single().replace("1'b0: si; 1'b1: child.so;",
                                  "1'b1: child.so; 1'b0: si;")
        self.continued(source,'''iReset
iScan client 1 -si 1 -so 0bx; iApply
iScan child.local 8 -si 165 -so 0bx; iApply
''','iNote [iGetReadData child.local -bin]; iNote [iGetStatus]\n',
            [b'0bxxxxxxxx',b'0'])

    def test_static_modeled_child_with_opaque_sibling_keeps_history(self):
        visible = helpers.model().split('Module Chains {',1)[0].replace('Module Leaf','Module Visible')
        opaque = model().split('Module Chains {',1)[0]
        root = helpers.model(2,8).split('Module Chains {',1)[1]
        source = opaque+visible+'Module Chains {'+root.replace('Instance child1 Of Leaf','Instance child1 Of Visible')
        generated,_ = self.continued(source,'''iReset
iScan child1.local 8 -si 165 -so 0; iApply
''','''iNote [iGetReadData child1.local -bin]; iNote [iGetMiscompares child1.local -bin]
iNote [iGetStatus]
if {![catch {iGetReadData child0.local}]} {error {implicit opaque history invented}}
''',[b'0b00000000',b'0b00000000',b'0'])
        self.assertIn(b'modeled child raw history client child1.local 0b00000000',generated)

    def test_selector_correlations_cannot_create_a_fictitious_bypass(self):
        source = model().replace("CaptureSource enable0; ResetValue 0;",
                                 "CaptureSource enable0; ResetValue 1;")
        source = source.replace("DefaultLoadValue 9'b0;","DefaultLoadValue 17'b0;")
        source = source.replace(
            "ScanMux route0 SelectedBy enable0 {1'b0: head[0]; 1'b1: child0.so;}",
            "ScanMux route0 SelectedBy enable0 {1'b0: child0.so; 1'b1: alternate;}\n"
            " ScanMux alternate SelectedBy enable0 {1'b0: head[0]; 1'b1: child0.so;}")
        icl,pdl = self.root/'source.icl',self.root/'source.pdl'
        icl.write_text(source)
        pdl.write_text('iPDLLevel 1\niReset; iScan child0.local 8 -si 1 -so 0bx; iApply\n')
        self.assertIn('raw scan',self.run_tool(icl,pdl,'bad.pdl',ok=False))

    def test_bypass_proof_batches_more_than_sixty_four_held_selectors(self):
        opened = '0b101'+'1'*65+'10011'
        generated,_ = self.continued(model(65,1),
            'iReset; iScan client 73 -si '+opened+''' -so 0bx; iApply
iScan child0.local 1 -si 1 -so 0bx
iScan child64.local 1 -si 0 -so 0bx; iApply
''','''iNote [iGetReadData child0.local -bin]; iNote [iGetReadData child64.local -bin]
iNote [iGetMiscompares child0.local -bin]; iNote [iGetMiscompares child64.local -bin]
iNote [iGetStatus]
''',[b'0bx',b'0bx',b'0b0',b'0b0',b'0'])
        self.assertEqual(sum(line.startswith(b'iScan ') for line in generated.splitlines()),2)


if __name__=='__main__':
    unittest.main(argv=[__file__])
