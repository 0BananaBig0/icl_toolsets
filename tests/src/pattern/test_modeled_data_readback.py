#!/usr/bin/env python3
"""Actual DataRegister readback through PIO and lazy manual history order."""
import unittest
import subprocess

import test_simultaneous_scan_chains as cli

import test_modeled_readback as helpers
import test_data_register_callback_model as callbacks
import test_data_register_feedback as feedback

BASE = """Module Chains {
 DataInPort data[3:0]; DataInPort enable;
 DataRegister value[3:0] {WriteDataSource data; WriteEnSource enable; ResetValue 0;}
 DataOutPort q[3:0] {Source value;}
 Alias inverted[3:0] = ~value;
}"""


class ModeledDataReadback(unittest.TestCase):
    setUp = helpers.ModeledReadback.setUp
    run_tool = helpers.ModeledReadback.run_tool
    replay = helpers.ModeledReadback.replay

    mirrored = """Module Chains {
 DataInPort p; DataOutPort q {Source p;} Alias a = q; Alias b = p;
}"""

    def test_transient_reset_reaches_both_sinks(self):
        for masked in (False, True):
            source, body = feedback.reset_network(1, 3, 2, masked)
            for seed in range(8):
                # Start with the two sinks released and set to one.
                if not masked and (seed & 1) != (seed >> 2):
                    continue
                with self.subTest(masked=masked, seed=seed):
                    prefix = body.split('iRead q')[0].replace('iState v0 7', f'iState v0 {seed}')
                    value, sinks = seed, 3
                    while value:
                        value >>= 1
                        if not masked and (value & 1) != (value >> 2):
                            sinks = 0
                    output = self.replay(source, 'iPDLLevel 1\n' + prefix +
                                         'iRead q 0; iApply; iNote [iGetReadData q -dec]\n')
                    self.assertIn(f'iNote {sinks}\n'.encode(), output)

    def test_observable_input_alias(self):
        for name in ('a', 'b', 'p'):
            output = self.replay(self.mirrored, f"""iPDLLevel 1
iWrite p 1; iApply; iRead {name} 0; iApply
iNote [iGetReadData a]; iNote [iGetStatus]
""")
            self.assertIn(b"iRead q 0b0", output)
            self.assertTrue(output.endswith(b"iNote 0b1\niNote 1\n"))
        icl = self.root / "invalid.icl"
        icl.write_text("Module Chains {DataInPort p; Alias b=p;}")
        pdl = self.root / "invalid.pdl"
        pdl.write_text("iPDLLevel 1\niRead b 1; iApply\n")
        self.assertIn('reads require', self.run_tool(icl, pdl, ok=False))
        self.assertEqual((self.root / "result.pdl").read_bytes(), output)
    def test_input_history_via_observed_output(self):
        output = self.replay(self.mirrored, """iPDLLevel 1
iNote [iGetReadData b]
iWrite p 1; iApply; iRead a 0; iApply
iWrite p 0; iApply; iNote [iGetReadData b]
""")
        self.assertIn(b"iNote 0bx", output)
        self.assertTrue(output.endswith(b"iNote 0b1\n"))

    def test_input_mismatch_via_observed_output(self):
        output = self.replay(self.mirrored, """iPDLLevel 1
iWrite p 1; iApply; iRead a 0; iApply
iNote [iGetMiscompares b]; iNote [iGetStatus -clear]; iNote [iGetStatus]
""")
        self.assertIn(b'iNote 0b1\niNote -comment "modeled readback status clear 1"', output)
        self.assertTrue(output.endswith(b"iNote 1\niNote 0\n"))

    def test_inverted_mirror_and_select_fanin(self):
        output = self.replay("""Module Chains {
 DataInPort d[2:0]; Alias b[2:0] = d[0:2]; DataOutPort q[2:0] {Source ~d;}
}""", """iPDLLevel 1
iWrite d 4; iApply; iRead b 0; iApply
iNote [iGetReadData b]; iNote [iGetMiscompares b]
""")
        self.assertTrue(output.endswith(b"iNote 0b001\niNote 0b001\n"))
        icl, pdl = self.root / 'in.icl', self.root / 'in.pdl'
        icl.write_text("""Module Child {
 ScanInPort si; ScanOutPort so {Source si;} SelectPort sel;
 ScanInterface client {Port si; Port so; Port sel;}
}
Module Chains {DataInPort p; DataOutPort q {Source p;} ScanInPort si;
 Instance c Of Child {InputPort sel=p; InputPort si=si;}
}""")
        pdl.write_text("iPDLLevel 1\niRead p 1; iApply\n")
        self.assertIn("reads require", self.run_tool(icl, pdl, ok=False))
        self.assertEqual((self.root / 'result.pdl').read_bytes(), output)

    def test_wide_mux_default_covers_unknown_input(self):
        source = ("Module Chains {DataInPort sel[255:0]; DataMux m SelectedBy sel {"
                  "256'b0: 1'b1; 256'bx: 1'b1;} DataOutPort q {Source m;}}")
        output = self.replay(source, """iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iRead q 1; iApply; iNote [iGetReadData q]
""")
        self.assertEqual(output.splitlines()[-1], b"iNote 0b1")

    def test_first_matching_data_mux_row_controls_observation(self):
        for rows, expected in (
                ("2'b1x: 1'b0; 2'b10: 1'b1;", b"0b0"),
                ("2'b10: 1'b1; 2'b1x: 1'b0;", b"0b1"),
                ("2'b10: 1'b0; 2'b10: 1'b1;", b"0b0")):
            with self.subTest(rows=rows):
                source = """Module Chains {
 DataInPort s[1:0];
 DataMux mux SelectedBy s {""" + rows + """}
 DataOutPort q {Source mux;}
}"""
                output = self.replay(source, """iPDLLevel 1 -version STD_1687_2014
iProcsForModule Chains
iWrite s 2; iApply; iRead q 1; iApply
iNote [iGetReadData q]
""")
                self.assertEqual(output.splitlines()[-1], b"iNote " + expected)

    def test_ieee_callback_example_replays_connected_endpoint(self):
        model = cli.ROOT / "tests/cases/standard/data_register/callback.icl"
        program = self.root / "source.pdl"
        program.write_text("""iPDLLevel 1
iProcsForModule M3
iProc read_proc {data reg} {
    if {$reg ne "R1"} {error {wrong read callback register}}
    iRead observed $data
}
iProc write_proc {data reg} {
    if {$reg ne "W1"} {error {wrong write callback register}}
    iWrite data[0] $data
}
iWrite data 0xA5; iApply
iRead R1 0xA5; iApply
iNote [iGetReadData observed -hex]; iNote [iGetStatus]
iWrite data 0x3C; iApply
iWrite W1 1; iApply
iRead R1 0x3C; iApply
iNote [iGetReadData observed -hex]; iNote [iGetStatus]
""")
        output = self.run_tool(model, program, top="M3")
        flat = self.root / "debug/M3.icl"
        for replay_model in (model, flat):
            for replay_pdl in (program, self.root / "result.pdl"):
                self.assertEqual(output, self.run_tool(
                    replay_model, replay_pdl, "replay/result.pdl", top="M3"))
        notes = [line for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line
                 and not line.startswith(b"iNote -comment ")]
        self.assertEqual(notes, [b"iNote 0xa5", b"iNote 0", b"iNote 0x3d", b"iNote 1"])

    def test_actual_storage_outputs_and_aliases(self):
        for target, actual, mask in (("value", "9", "1001"),
                                     ("q", "9", "1001"),
                                     ("inverted", "6", "0110")):
            with self.subTest(target=target):
                output = self.replay(
                    BASE, "iPDLLevel 1; iState enable 0; iState value 9; "
                    "iRead " + target + " 0; iApply; "
                    "iNote [iGetReadData " + target + " -dec]; "
                    "iNote [iGetMiscompares " + target + " -bin]; "
                    "iNote [iGetStatus]")
                self.assertIn(("iNote " + actual + "\n").encode(), output)
                self.assertIn(("iNote 0b" + mask + "\n").encode(), output)
                self.assertIn(b"iNote 2\n", output)

    def test_read_before_write_observes_old_storage(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iState enable 0; iState value 9
iRead value 0; iWrite value 6; iApply
iNote [iGetReadData value -hex]; iNote [iGetStatus]
iRead q 6; iApply; iNote [iGetReadData q -hex]; iNote [iGetStatus]
""")
        self.assertIn(b"iNote 0x9", output)
        self.assertIn(b"iNote 0x6", output)
        self.assertEqual(output.count(b"iNote 2\n"), 2)

    def test_fixed_route_observes_a_wide_active_data_register(self):
        commands = """iPDLLevel 1
iReset; iWrite value 1; iApply
iRead q[0] 0; iApply
iRunLoop -time 1.25us
iNote [iGetReadData q[0] -bin]; iNote [iGetStatus]
"""
        for width in (1024, 2048, 4095):
            with self.subTest(width=width):
                source = BASE.replace("[3:0]", f"[{width - 1}:0]")
                output = self.replay(source, commands)
                writes = [line for line in output.splitlines() if line.startswith(b"iWrite ")]
                reads = [line for line in output.splitlines() if line.startswith(b"iRead ")]
                self.assertEqual(writes, [b"iWrite data 0b" + b"0" * (width - 1) + b"1",
                                          b"iWrite enable 0b1"])
                self.assertEqual(reads, [b"iRead {q[0]} 0b0"])
                self.assertTrue(output.endswith(b"iRunLoop -time 1.25us\niNote 0b1\niNote 1\n"))

    def test_logical_write_preserves_reversed_source_order(self):
        source = BASE.replace("WriteDataSource data;",
                              "WriteDataSource data[0], data[1], data[2], data[3];")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite value 1; iApply
iRead q 0; iApply
iNote [iGetReadData q -bin]; iNote [iGetStatus]
""")
        self.assertIn(b"iWrite data 0b1000\niWrite enable 0b1\n", output)
        self.assertTrue(output.endswith(b"iNote 0b0001\niNote 1\n"))

    def test_wide_reordered_source_uses_exact_pin_bits(self):
        for data_source, pin_bits in (("data[0:4094]", "1" + "0" * 4094),
                                      ("~data[0:4094]", "0" + "1" * 4094)):
            source = BASE.replace("[3:0]", "[4094:0]").replace(
                "WriteDataSource data;", f"WriteDataSource {data_source};")
            for held in (False, True):
                with self.subTest(data_source=data_source, held=held):
                    setup = "iReset"
                    expected = [b"iWrite enable 0b1"]
                    if held:
                        setup += f"; iTake data; iState data 0b{pin_bits}; iState enable 0"
                    else:
                        expected.insert(0, b"iWrite data 0b" + pin_bits.encode())
                    output = self.replay(source, "iPDLLevel 1\n" + setup + """
iWrite value 1; iApply
iRead q[0] 0; iApply
iNote [iGetReadData q[0] -bin]; iNote [iGetStatus]
""")
                    writes = [line for line in output.splitlines() if line.startswith(b"iWrite ")]
                    self.assertEqual(writes, expected)
                    self.assertTrue(output.endswith(b"iRead {q[0]} 0b0\niApply\niNote 0b1\niNote 1\n"))

    def test_repeated_source_keeps_unmapped_held_bit(self):
        source = BASE.replace("WriteDataSource data;",
                              "WriteDataSource data[3:1], data[1];")
        output = self.replay(source, """iPDLLevel 1
iReset; iTake data[0]; iState data[0] 1
iWrite value 3; iApply
iRead q 0; iApply
iNote [iGetReadData q -bin]; iNote [iGetStatus]
""")
        self.assertIn(b"iWrite data 0b0011\niWrite enable 0b1\n", output)
        self.assertTrue(output.endswith(b"iNote 0b0011\niNote 2\n"))

    def test_wide_register_load_with_repeated_and_constant_bits(self):
        source = BASE.replace("data[3:0]", "data[4091:0]").replace("[3:0]", "[4094:0]")
        source = source.replace("WriteDataSource data;",
                                "WriteDataSource 1'b1, data, ~data[0], data[0];")
        # The low three register bits are one pin bit and its complement.
        goal = "1" + "0" * 4091 + "101"
        result = self.replay(source, f"""iPDLLevel 1
iReset; iWrite value 0b{goal}; iApply
iRead q[2:0] 0; iApply
iNote [iGetReadData q[2:0] -bin]; iNote [iGetStatus]
""")
        self.assertIn(b"iWrite data 0b" + b"0" * 4091 + b"1\n", result)
        self.assertTrue(result.endswith(b"iNote 0b101\niNote 2\n"))

    def test_wide_held_data_pin_has_only_the_required_drive(self):
        for enable, width in ((True, 4095), (False, 4096)):
            with self.subTest(enable=enable):
                source = BASE.replace("[3:0]", f"[{width - 1}:0]")
                setup = "iReset; iTake data; iState data 1"
                if enable:
                    setup += "; iState enable 0"
                    expected_write = b"iWrite enable 0b1"
                else:
                    source = source.replace(" DataInPort enable;", "").replace(
                        " WriteEnSource enable;", "")
                    expected_write = b"iWrite data 0b" + b"0" * (width - 1) + b"1"
                output = self.replay(source, "iPDLLevel 1\n" + setup + """
iWrite value 1; iApply
iRead q[0] 0; iApply
iNote [iGetReadData q[0] -bin]; iNote [iGetStatus]
""")
                writes = [line for line in output.splitlines() if line.startswith(b"iWrite ")]
                self.assertEqual(writes, [expected_write])
                self.assertTrue(output.endswith(b"iRead {q[0]} 0b0\niApply\niNote 0b1\niNote 1\n"))

    def test_explicit_enable_prepares_unknown_data(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iWrite enable 1; iApply
iRead q[0] 0; iApply
iNote [iGetReadData q[0] -bin]; iNote [iGetStatus]
""")
        self.assertIn(b"iWrite data 0b0000\niWrite enable 0b1\n", output)
        self.assertTrue(output.endswith(b"iNote 0b0\niNote 0\n"))

    def test_invariant_absolute_wait_keeps_actual_history(self):
        source = BASE.replace("Module Chains {",
                              "Module Chains { ClockPort clk; TCKPort unused;")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite data 9; iWrite enable 1; iApply
iRead q 0; iApply
iRunLoop -time 1.25us
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]; iNote [iGetStatus]
iRead q 1; iApply
iRunLoop -time 0ns
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]
iNote [iGetStatus -clear]; iNote [iGetStatus]
""")
        notes = [line[6:] for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line]
        self.assertEqual(
            notes, [b"9", b"0b1001", b"2", b"9", b"0b1000",
                    b'-comment "modeled readback status clear 3"', b"3", b"0"])
        self.assertIn(b"iRunLoop -time 1.25us\n", output)
        self.assertIn(b"iRunLoop -time 0ns\n", output)

    def test_invariant_system_clock_wait_preserves_actual_history(self):
        source = BASE.replace("Module Chains {", """Module Chains {
 ClockPort root;
 ToClockPort slow {Source root; FreqDivider 3;}
""")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite data 9; iWrite enable 1; iApply
iRead q 0; iApply
iClock slow; iRunLoop 3 -sck slow
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]; iNote [iGetStatus]
iRead q 1; iApply
iRunLoop 0 -sck slow
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]; iNote [iGetStatus]
""")
        notes = [line[6:] for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line]
        self.assertEqual(notes, [b"9", b"0b1001", b"2", b"9", b"0b1000", b"3"])
        self.assertIn(b"iClock root\niRunLoop 9 -sck root\n", output)
        self.assertIn(b"iRunLoop 0 -sck root\n", output)

    def test_invariant_clock_override_uses_last_checked_route(self):
        source = BASE.replace("Module Chains {", """Module Chains {
 ClockPort first; ClockPort second;
 ToClockPort slow {Source first; FreqDivider 2;}
""")
        output = self.replay(source, """iPDLLevel 1
iReset; iState value 9; iRead q 0; iApply
iClock slow; iRunLoop 2 -sck slow
iClockOverride slow -source second -freqDivider 3
iRunLoop 2 -sck slow
iNote [iGetReadData q -dec]; iNote [iGetStatus]
iClock slow; iRunLoop 2 -sck slow
iRead q 1; iApply
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]; iNote [iGetStatus]
""")
        waits = [line for line in output.splitlines() if line.startswith(b"iRunLoop")]
        self.assertEqual(waits, [b"iRunLoop 4 -sck first", b"iRunLoop 4 -sck first",
                                 b"iRunLoop 6 -sck second"])
        notes = [line[6:] for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line]
        self.assertEqual(notes, [b"9", b"2", b"9", b"0b1000", b"3"])

    def test_invariant_period_override_and_restoration_preserve_history(self):
        source = BASE.replace("Module Chains {", """Module Chains {
 ToClockPort osc {Period 11ns;}
""")
        output = self.replay(source, """iPDLLevel 1
iReset; iState value 9; iRead q 0; iApply
iClock osc; iRunLoop 2 -sck osc
iClockOverride osc -period 3 ns; iClock osc; iRunLoop 5 -sck osc
iClockOverride osc; iClock osc; iRunLoop 7 -sck osc
iNote [iGetReadData q -dec]; iNote [iGetMiscompares q -bin]; iNote [iGetStatus]
""")
        for period, count in ((b"3", b"5"), (b"11", b"7")):
            self.assertIn(b"iClockOverride osc -period " + period + b" ns\n"
                          b"iClock osc\niRunLoop " + count + b" -sck osc\n", output)
        notes = [line[6:] for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line]
        self.assertEqual(notes, [b"9", b"0b1001", b"2"])

    def test_system_clock_validation_preserves_output(self):
        source = BASE.replace("Module Chains {", """Module Chains {
 ClockPort first; ClockPort second; DataInPort select;
 ClockMux clock_route SelectedBy select {1'b0: first; 1'b1: second;}
 ToClockPort clock_out {Source clock_route;}
""")
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(source)
        target = self.root / "result.pdl"
        for commands, diagnostic in (
                ("iRunLoop 0 -sck first", "requires prior iClock"),
                ("iClock first; iRead q 0; iRunLoop 0 -sck first", "unapplied operations"),
                ("iClock first; iRunLoop 0bx -sck first", "cycle count must be known"),
                ("iState select 0; iClock clock_out; iState select 1; iRunLoop 1 -sck clock_out",
                 "changed since iClock"),
                ("iState select 0; iClock clock_out; iWrite select 1; iApply; iRunLoop 1 -sck clock_out",
                 "changed since iClock")):
            with self.subTest(commands=commands):
                pdl.write_text("iPDLLevel 1; iReset; " + commands +
                               "; iRead q 0; iApply; iGetReadData q")
                target.write_bytes(b"preserve")
                self.assertIn(diagnostic, self.run_tool(icl, pdl, ok=False))
                self.assertEqual(target.read_bytes(), b"preserve")

    def test_undelivered_read_plane_keeps_later_manual_override(self):
        output = self.replay(BASE, """iPDLLevel 1
iState enable 0; iState value 9; iRead value 0; iApply
iState value 15 -LastReadValue
iNote [iGetMiscompares value -bin]
iNote [iGetReadData value -dec]; iNote [iGetStatus]
iRead q 9; iApply; iNote [iGetReadData q -dec]
iNote [iGetReadData value -dec]
""")
        self.assertIn(b"iNote 0b1001", output)
        self.assertEqual(output.count(b"iNote 15\n"), 2)
        self.assertIn(b"iNote 9\n", output)
        self.assertIn(b"iNote 2\n", output)

    def test_undelivered_mismatch_plane_and_later_observation(self):
        output = self.replay(BASE, """iPDLLevel 1
iState enable 0; iState value 9; iRead value 0; iApply
iState value 0 -LastMiscompareValue
iNote [iGetReadData value -dec]
iNote [iGetMiscompares value -bin]; iNote [iGetStatus]
iRead value 0; iApply; iNote [iGetMiscompares value -bin]
iNote [iGetStatus]
""")
        self.assertIn(b"iNote 9\n", output)
        self.assertIn(b"iNote 0b0000", output)
        self.assertIn(b"iNote 0b1001", output)
        self.assertIn(b"iNote 2\n", output)
        self.assertIn(b"iNote 4\n", output)

    def test_partial_inverted_manual_planes_across_lazy_queries(self):
        output = self.replay(BASE, """iPDLLevel 1
iState enable 0; iState value 9; iRead value 0; iApply
iState inverted[1:0] 0 -LastReadValue
iNote [iGetReadData inverted[1:0] -dec]
iNote [iGetMiscompares value -bin]
iNote [iGetReadData value -dec]; iNote [iGetReadData inverted -dec]
iState inverted[3:2] 3 -LastMiscompareValue
iNote [iGetMiscompares value -dec]; iNote [iGetStatus]
iRead q 9; iApply; iNote [iGetReadData q -dec]
""")
        notes = [line[6:] for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line]
        self.assertEqual(notes, [b"0", b"0b1001", b"11", b"4", b"13", b"2", b"9"])

    def test_unknown_storage_and_manual_history_do_not_clear_unknown_count(self):
        output = self.replay(BASE, """iPDLLevel 1
iState enable 0; iRead value 0; iApply
iNote [iGetReadData value -hex]
if {![catch {iGetStatus -clear}]} {error {unknown count returned}}
iState value 15 -LastReadValue
iNote [iGetReadData value -dec]
iState value 0; iRead value 0; iApply
if {![catch {iGetStatus}]} {error {unknown count erased}}
iNote [iGetReadData value -dec]
""")
        for note in (b"iNote 0xX", b"iNote 15\n", b"iNote 0\n"):
            self.assertIn(note, output)

    def test_delivered_history_and_backlog_manual_order(self):
        output = self.replay(BASE, """iPDLLevel 1
iState enable 0; iState value 10; iRead value 0; iApply
iNote [iGetReadData value -dec]
iState inverted 0 -LastReadValue; iState value 0 -LastMiscompareValue
iNote [iGetReadData value -dec]; iNote [iGetMiscompares value -dec]
iNote [iGetStatus]
iRead value 0; iApply
iState value 0 -LastReadValue; iState value 0 -LastMiscompareValue
iRead value 0; iApply
iNote [iGetReadData value -dec]; iNote [iGetMiscompares value -dec]
iNote [iGetStatus]
""")
        self.assertEqual(output.count(b"iNote 10\n"), 3)
        for value in (15, 0, 2, 6):
            self.assertIn(("iNote " + str(value) + "\n").encode(), output)

    def test_controlling_state_rewrites_queued_storage_access(self):
        for flag in ("", " -LastWrittenValue"):
            with self.subTest(flag=flag):
                output = self.replay(BASE, """iPDLLevel 1
iReset; iState enable 0; iState value 0
iWrite value 0; iRead value 0; iState value 5""" + flag + """
iApply; iNote [iGetReadData value -dec]; iNote [iGetStatus]
""")
                self.assertIn(b"iNote 5\n", output)
                self.assertIn(b"iNote 0\n", output)

    def test_reset_cancels_queue_and_observes_reset_storage(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iState enable 0; iState value 9
iRead value 0; iApply; iNote [iGetStatus]
iWrite value 6; iRead value 0; iReset
iNote [iGetReadData value -dec]
iRead value 0; iApply
iNote [iGetReadData value -dec]; iNote [iGetStatus -clear]
iNote [iGetStatus]
""")
        self.assertNotIn(b"iWrite data 0b0110", output)
        self.assertEqual(output.count(b"iNote 2\n"), 2)
        self.assertIn(b"iNote 9\n", output)
        self.assertEqual(output.count(b"iNote 0\n"), 2)

    def test_reservation_then_release_and_actual_update(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iState enable 0; iState value 9; iTake value
iRead value 0; iApply; iNote [iGetReadData value -dec]
iRelease value; iWrite value 6; iApply
iRead value 6; iApply; iNote [iGetReadData value -dec]
iNote [iGetStatus]
""")
        for value in (9, 6, 2):
            self.assertIn(("iNote " + str(value) + "\n").encode(), output)

    def test_dag_and_feedback_observe_before_real_events(self):
        for load, declarations, setup in (
                ("2'b11", "", ""),
                ("value[0],1'b1", "", ""),
                ("first", "DataRegister first[1:0] {WriteDataSource 2'b11;}",
                 "iState first 0; ")):
            source = """Module Chains {
 DataInPort trigger;
 """ + declarations + """
 DataRegister value[1:0] {WriteDataSource """ + load + """;}
 DataOutPort q[1:0] {Source value;}
}"""
            with self.subTest(load=load):
                output = self.replay(
                    source, "iPDLLevel 1; iReset; iState trigger 0; "
                    "iState value 0; " + setup +
                    "iRead value 0; iWrite value 3; iApply; "
                    "iNote [iGetReadData value -dec]; "
                    "iRead q 3; iApply; iNote [iGetReadData q -dec]; "
                    "iNote [iGetStatus]")
                self.assertIn(b"iWrite trigger", output)
                self.assertEqual(output.count(b"iNote 0\n"), 2)
                self.assertIn(b"iNote 3\n", output)

    def test_prefix_files_and_once_only_arguments(self):
        source = BASE.replace("Module Chains", "Module Child") + """Module Chains {
 DataInPort data[3:0]; DataInPort enable;
 Instance c Of Child {InputPort data = data; InputPort enable = enable;}
 DataOutPort q[3:0] {Source c.q;}
}"""
        icl, first, second = (self.root / n for n in
                              ("source.icl", "first.pdl", "second.pdl"))
        icl.write_text(source)
        first.write_text("""iPDLLevel 1
set calls 0
proc value {} {incr ::calls; return 9}
iState enable 0; iState c.value [value]; iPrefix c; iRead value 0
""")
        second.write_text("""iApply
iNote [iGetReadData value -dec]; iNote [iGetStatus]
iState value 15 -LastReadValue; iNote [iGetReadData value -dec]
if {$calls != 1} {error {argument evaluated twice}}
""")
        output = self.run_tool(icl, first, extra=("--pdl", str(second)))
        for value in (9, 2, 15):
            self.assertIn(("iNote " + str(value) + "\n").encode(), output)
        self.assertEqual(output, self.run_tool(
            self.root / "debug/Chains.icl", first, "flat/result.pdl",
            extra=("--pdl", str(second))))
        self.assertEqual(output, self.run_tool(
            icl, self.root / "result.pdl", "replayed.pdl"))

    def test_local_reset_keeps_procedure_bytes(self):
        body = """iProc observe {} {
 iRead value 0; iApply
 iNote [iGetReadData value -dec]
 iState value 15 -LastReadValue
 iNote [iGetMiscompares value -bin]
 iNote [iGetReadData value -dec]
}
"""
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(BASE)
        pdl.write_text("iPDLLevel 1\niProcsForModule Chains\n" + body +
                       "iState enable 0; iState value 9; iCall observe\n")
        output = self.run_tool(
            icl, pdl, extra=("--only_release_local_reset", str(self.root / "reset.pdl")))
        self.assertIn(body, (self.root / "reset.pdl").read_text())
        self.assertIn(b"iNote 15\n", output)
        self.assertEqual(pdl.read_bytes(), (self.root / "reset.pdl").read_bytes())

    def test_user_note_survives_modeled_and_default_replay(self):
        help_result = subprocess.run([str(cli.BIN), "--help"], capture_output=True,
                                     text=True, timeout=45)
        self.assertEqual(help_result.returncode, 0, help_result.stderr)
        self.assertIn("Model register/PIO readback", help_result.stdout)
        legacy = "modeled combinational PIO readback; no live device"
        output = self.replay(
            BASE, "iPDLLevel 1; iNote {" + legacy + "}; "
            "iState enable 0; iState value 9; iRead value 0; iApply; "
            "iNote [iGetReadData value -dec]")
        self.assertEqual(output.count(helpers.LABEL), 1)
        self.assertEqual(output.count(legacy.encode()), 1)
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        pdl.write_text("iPDLLevel 1; iNote {" + legacy + "}; "
                       "iState enable 0; iState value 9; iRead value 0; iApply")
        default = self.run_tool(icl, pdl, "default.pdl", modeled=False)
        self.assertIn(legacy.encode(), default)
        self.assertNotIn(helpers.LABEL, default)

    def test_asymmetric_ascending_storage_and_manual_slice(self):
        source = BASE.replace("[3:0]", "[0:3]")
        output = self.replay(source, """iPDLLevel 1
iState enable 0; iState value 10; iRead value 0; iApply
iState inverted[0:1] 0 -LastReadValue
iNote [iGetMiscompares value -dec]
iNote [iGetReadData value -dec]; iNote [iGetReadData inverted -dec]
iNote [iGetStatus]
""")
        for value in (10, 14, 1, 2):
            self.assertIn(("iNote " + str(value) + "\n").encode(), output)

    def test_atomic_default_unreset_history_and_callback_boundaries(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        target = self.root / "result.pdl"
        read = ("iState enable 0; iState value 9; iRead value 0; "
                "iApply; iGetReadData value")
        for source, commands, modeled, message in (
                (BASE, read, False, "hardware readback"),
                (BASE, "iState enable 0; iState value 9; iRead value 0; "
                 "iWrite value 6; iApply; iGetReadData value", True,
                 "cannot justify"),
                (BASE, "iReset; iRunLoop 1 -tck; " + read, True,
                 "does not support iRunLoop"),
                (BASE.replace("Module Chains {", "Module Chains { TCKPort ck; "
                              "ToTCKPort forwarded { Source ck; }"),
                 "iRunLoop -time 10ns; " + read, True, "unsupported clock fanout"),
                (callbacks.MODEL, "iRead first.observed 0; iApply", True,
                 "undefined iProc for callback"),
                (callbacks.MODEL, "iWrite first.value 1; iApply", True,
                 "undefined iProc for callback")):
            with self.subTest(message=message):
                icl.write_text(source)
                pdl.write_text("iPDLLevel 1; " + commands)
                target.write_bytes(b"preserve")
                self.assertIn(message, self.run_tool(
                    icl, pdl, ok=False, modeled=modeled))
                self.assertEqual(target.read_bytes(), b"preserve")
        result = self.replay(BASE, "iPDLLevel 1; iMerge -begin; iMerge -end; "
                             "iState enable 0; iState value 9; iRead value 0; "
                             "iApply; iNote [iGetReadData value -dec]")
        self.assertIn(b"iNote 9\n", result)


class MirroredReadback(unittest.TestCase):
    setUp = helpers.ModeledReadback.setUp
    replay = helpers.ModeledReadback.replay
    header = "iPDLLevel 1 -version STD_1687_2014\niProcsForModule Chains\n"
    history_model = """Module Chains {
 DataInPort p[7:0]; DataOutPort q[7:0] { Source ~p; }
 ScanInPort si; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; SelectPort sel; TCKPort tck;
 ScanRegister r[7:0] { ScanInSource si; CaptureSource r; ResetValue 0; }
 ScanOutPort so { Source r[0]; }
 Alias backward[0:7] = p[0:7];
 Alias inverse[7:0] = ~r;
 Alias control[0:7] = r[0:7];
}"""
    mixed_model = """Module Chains {
 DataInPort p[1:0]; DataOutPort q[1:0] { Source p; }
 ScanInPort si; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; SelectPort sel; TCKPort tck;
 ScanRegister r { ScanInSource si; CaptureSource r; ResetValue 0; }
 ScanRegister t { ScanInSource r; CaptureSource t; ResetValue 1; }
 ScanOutPort so { Source t; }
 Alias a[3:0] = p,r,t;
 Alias visible[3:0] = q,r,t;
}"""

    def run_tool(self, *args, **kwargs):
        return helpers.ModeledReadback.run_tool(self, *args, extra=("--strict-ieee",), **kwargs)

    def check_notes(self, output, expected):
        notes = [line[6:].decode() for line in output.splitlines()
                 if line.startswith(b"iNote ") and helpers.LABEL not in line
                 and not line.startswith(b"iNote -comment")]
        self.assertEqual(notes, expected.split(), output)

    def test_seeded_history(self):
        # The register control uses the same range, without a routed mirror.
        for clause, value, getter, expected in (
                ("7.9.22(g)", "0xa5", "iGetReadData p", "0b10100101"),
                ("7.9.22(h)", "0x3c", "iGetMiscompares p", "0b00111100"),
                ("8.4.1(a)", "0x91", "iGetReadData p -bin", "0b10010001"),
                ("8.4.1(b)", "0xb7", "iGetReadData p -hex", "0xb7"),
                ("8.4.1(c)", "0xda", "iGetReadData p -dec", "218"),
                ("8.4.2(f)", "0x81", "iGetMiscompares p -bin", "0b10000001"),
                ("8.4.2(g)", "0xe2", "iGetMiscompares p -hex", "0xe2"),
                ("7.8(a)", "0x16", "iGetReadData backward", "0b01101000"),
                ("7.8(b)", "0b1", "iGetReadData p", "0b00000001"),
                ("8.4.1(d)", "0x53", "iGetReadData p", "0b01010011"),
                ("8.4.1(e)", "0xf2", "iGetReadData p(5:1)", "0b11001"),
                ("8.4.1(k)", "0b001x1x10", "iGetReadData p", "0b001x1x10"),
                ("8.4.1(l)", "0xx7", "iGetReadData p -hex", "0xX7"),
                ("8.4.1(m)", "0b011010xx", "iGetReadData p -hex", "0x6x"),
                ("8.4.2(a)", "0x37", "iGetMiscompares p(6:2)", "0b01101"),
                ("8.4.2(h)", "0x0f", "iGetMiscompares p", "0b00001111")):
            with self.subTest(rule=clause):
                flag = "-LastReadValue" if "ReadData" in getter else "-LastMiscompareValue"
                body = f"iState p {value} {flag}; iNote [{getter}]\n"
                control = body.replace(" p", " r").replace("backward", "control")
                for program in (control, body):
                    output = self.replay(self.history_model, self.header + program)
                    self.check_notes(output, expected)

    def test_history_order(self):
        # Leave an actual read pending in the lazy model. Fetching status
        # must not republish the old data over either newer history plane.
        for clause, body, expected in (
                ("7.9.22(e)", "iState p 5 -LastReadValue; iState p 6 -LastReadValue; "
                 "iNote [iGetReadData p -dec]", "6"),
                ("7.9.22(i)", "iState p 4 -LastReadValue; iNote [iGetReadData p -dec]; "
                 "iRead p 0x55; iApply; iNote [iGetReadData p -hex]", "4 0x55"),
                ("8.4.1(j)", "iState p(3:0) 9 -LastReadValue; iNote [iGetStatus]; "
                 "iNote [iGetReadData p -hex]; iNote [iGetReadData q -hex]", "4 0x59 0xa6"),
                ("8.4.1(n)", "iState p(2) 0bx -LastReadValue; iNote [iGetReadData p -dec]", "X"),
                ("8.4.2(e)", "iState p(7:4) 0b01x1 -LastMiscompareValue; iNote [iGetStatus]; "
                 "iNote [iGetMiscompares p]; iNote [iGetReadData p -hex]", "4 0b01x10101 0x55")):
            with self.subTest(rule=clause):
                prefix = "iState p 0x55; iRead p 0; iApply\n"
                program = prefix + body + "\n"
                control = program.replace(" p", " r").replace(" q", " inverse")
                for commands in (control, program):
                    output = self.replay(self.history_model, self.header + commands)
                    self.check_notes(output, expected)
                    self.assertEqual(output.count(b"iApply\n"), 2 if clause == "7.9.22(i)" else 1)

    def test_mixed_input_and_register_reads(self):
        # Compare the routed input with a direct read of its mirror. Check
        # both the observed values and the emitted update/observation order.
        cases = (
            ("7.9.22(f)",
             "iState a 10 -LastWrittenValue; iRead a; iApply; "
             "iNote [iGetReadData a -dec]",
             "10", ""),
            ("7.9.14(c)",
             "iState a 4; iRead a 4; iWrite r 1; iWrite t 1; iApply -together; "
             "iNote [iGetStatus]",
             "0", "iWrite r 0b1\niWrite t 0b1\niRead r 0b0\niRead t 0b0\niApply -together"),
            ("8.4.3(b)",
             "iState a 15; iRead a 2; iApply; iNote [iGetStatus -clear]; "
             "iNote [iGetStatus]",
             "3 0", ""),
            ("6.4.8(j)",
             "iState a 5; iRead a; iApply; iNote [iGetReadData a]",
             "0b0111", ""),
            ("6.4.8(m)",
             "iState p 2; iRead a; iApply; iNote [iGetReadData a]",
             "0b10xx", "iWrite r 0b0\niWrite t 0b1"),
            ("6.4.8(n)",
             "iProc boot {} {iReset}; iCall boot; iState p 1; iRead a; iApply; "
             "iNote [iGetReadData a]",
             "0b0101", "iWrite r 0b0\niWrite t 0b1"),
            ("6.4.8(o)",
             "iWrite a 14; iApply; iRead a; iApply; iNote [iGetReadData a]",
             "0b1110", "iWrite r 0b1\niWrite t 0b0\niRead r 0bx"),
            ("7.6(c)",
             "iState a 5; iWrite r 1; iApply; iRead a; iApply; "
             "iNote [iGetReadData a -dec]",
             "7", ""),
            ("7.6(d)",
             "iState a 6; iRead a 12; iApply; iNote [iGetReadData a]; "
             "iNote [iGetMiscompares a]",
             "0b0110 0b1010", ""),
            ("7.6(f)",
             "iState a 9; iRead a; iApply; iNote [iGetStatus]; iNote [iGetReadData a]",
             "0 0b1001", ""),
            ("7.6(g)",
             "iState a 7; iRead a 5; iApply; iRead a; iApply; iNote [iGetStatus]; "
             "iNote [iGetMiscompares a]",
             "1 0b0000", ""),
            ("7.6(h)",
             "iState a 1; iRead a 5; iWrite p 1; iApply; iNote [iGetReadData a]",
             "0b0001", "iRead q 0b01\niApply"),
            ("7.9.9(a)",
             "iProc boot {} {iReset}; iState a 14; iCall boot; iState p 0; iRead a; "
             "iApply; iNote [iGetReadData a]",
             "0b0001", ""),
            ("7.9.10(d)",
             "iState a 9; iRead a 0; iRead a 0bxx10; iApply; iNote [iGetMiscompares a]; "
             "iNote [iGetStatus]",
             "0b0011 2", ""),
            ("7.9.11(d)",
             "iState a 9; iWrite a 0bx01x; iApply; iRead a; iApply; "
             "iNote [iGetReadData a]",
             "0b1011", ""),
            ("7.9.18(e)",
             "iProc setr {} {iWrite r 1; iApply}; iProc check {} {iRead a 3; iApply}; "
             "iState a 1; iMerge -begin; iCall setr; iCall check; iMerge -end; "
             "iNote [iGetReadData a]; iNote [iGetStatus]",
             "0b0011 0", ""),
            ("7.9.18(g)",
             "iProc first {} {iWrite r 1; iApply}; iProc second {} {iWrite p 2; "
             "iApply}; iState a 0; iMerge -begin; iCall first; iCall second; "
             "iMerge -end; iRead a 10; iApply; iNote [iGetReadData a]; "
             "iNote [iGetStatus]",
             "0b1010 0", ""),
            ("7.3.2(a)",
             "iState a 2; iRead a 2; iWrite a 14; iApply; iNote [iGetReadData a]",
             "0b0010", "iRead q 0b00\niApply"),
            ("7.3.2(b)",
             "iState a 2; iWrite a 9; iRead a; iApply; iRead a; iApply; "
             "iNote [iGetReadData a]",
             "0b1001", ""),
            ("7.9.9(e)",
             "iProc boot {} {iReset -sync}; iCall boot; iState p 2; iRead a 9; iApply; "
             "iNote [iGetStatus]",
             "0", "iReset -sync"),
            ("7.9.10(e)",
             "iState a 7; iRead a; iNote [iGetReadData a]; iApply; "
             "iNote [iGetReadData a]",
             "0bxxxx 0b0111", ""),
            ("7.9.11(e)",
             "iState a 11; iRead a; iWrite p 1; iApply; iRead a; iApply; "
             "iNote [iGetReadData a -dec]",
             "7", "iWrite p 0b01\niApply"),
            ("7.9.14(a)",
             "iState a 0; iWrite r 1; iWrite t 1; iRead a; iApply; iRead a 3; iApply; "
             "iNote [iGetStatus]",
             "0", "iWrite r 0b1\niWrite t 0b1"),
            ("7.9.14(d)",
             "iProc step {} {iRead a 3; iWrite r 0; iWrite t 0; iApply -together}; "
             "iState a 3; iMerge -begin; iCall step; iMerge -end; iNote [iGetStatus]",
             "0", "iWrite r 0b0\niWrite t 0b0\niRead r 0b1\niRead t 0b1\niApply -together"),
            ("7.9.18(i)",
             "iProc step {} {iRead a 9; iApply; iWrite r 1; iApply; iRead a 11; "
             "iApply}; iState a 9; iMerge -begin; iCall step; iMerge -end; "
             "iNote [iGetStatus]; iNote [iGetReadData a]",
             "0 0b1011", ""),
            ("8.4.3(a)",
             "iState a 10; iRead a 5; iApply; iNote [iGetStatus]",
             "4", ""),
            ("8.4.3(c)",
             "iState a 6; iRead a 2; iApply; iNote [iGetStatus]; iRead a 0; iApply; "
             "iNote [iGetStatus]",
             "1 3", ""),
            ("7.6(i)",
             "iState a 2; iRead a 2; iWrite p 2; iWrite t 1; iApply; "
             "iNote [iGetStatus]",
             "0", "iWrite p 0b10\niApply"),
            ("6.4.8(q)",
             "iProc rst {} {iReset}; iWrite a 2; iApply; iCall rst; iState p 3; "
             "iRead a; iApply; iNote [iGetReadData a]",
             "0b1101", ""),
        )
        for rule, program, expected, operations in cases:
            with self.subTest(rule=rule):
                model = self.mixed_model
                if rule == "6.4.8(j)":
                    model = model.replace("CaptureSource r;", "CaptureSource p[0];")
                body = self.header + program + "\n"
                control = self.replay(model, body.replace("iRead a", "iRead visible"))
                self.check_notes(control, expected)
                if operations:
                    self.assertIn(operations.encode(), control)
                self.assertEqual(self.replay(model, body), control)

    def test_mirror_boundaries(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(self.history_model)
        pdl.write_text(self.header + "iState p 0xa5 -LastReadValue; "
                       "iNote [iGetReadData p -hex]; iNote [iGetReadData q -hex]\n")
        previous = self.run_tool(icl, pdl, modeled=False)
        self.check_notes(previous, "0xa5 0x5a")
        flat = self.root / "debug/Chains.icl"
        previous_flat = flat.read_bytes()
        pdl.write_text(self.header + "iState q 4 -LastReadValue\n")
        self.assertIn("state assumption", self.run_tool(icl, pdl, ok=False))

        pdl.write_text(self.header + "iRead a; iApply\n")
        for source, reason in (
                (self.mixed_model.replace("Source p;", "Source p; Enable 1'b0;"),
                 "reads require observable"),
                (self.mixed_model.replace("p,r,t;", "p,r,t {AccessTogether;}"),
                 "input reads require independent"),
                (self.mixed_model.replace("Alias a", "DataRegister cb {ReadCallBack Chains load;} Alias a")
                 .replace("p,r,t;", "p,r,cb;"), "input reads require independent")):
            with self.subTest(model=source):
                icl.write_text(source)
                self.assertIn(reason, self.run_tool(icl, pdl, ok=False))
                self.assertEqual((self.root / "result.pdl").read_bytes(), previous)
                self.assertEqual(flat.read_bytes(), previous_flat)


if __name__ == "__main__":
    unittest.main()
