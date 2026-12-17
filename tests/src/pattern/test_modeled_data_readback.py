#!/usr/bin/env python3
"""Actual DataRegister readback through PIO and lazy manual history order."""
import unittest
import subprocess

import test_simultaneous_scan_chains as cli

import test_modeled_readback as helpers
import test_data_register_callback_model as callbacks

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
            icl, pdl, extra=("--local_reset", str(self.root / "reset.pdl")))
        self.assertIn(body, (self.root / "reset.pdl").read_text())
        self.assertIn(b"iNote 15\n", output)
        self.assertEqual(pdl.read_bytes(), (self.root / "reset.pdl").read_bytes())

    def test_legacy_label_migrates_once_and_default_is_unchanged(self):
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
        self.assertNotIn(legacy.encode(), output)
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


if __name__ == "__main__":
    unittest.main()
