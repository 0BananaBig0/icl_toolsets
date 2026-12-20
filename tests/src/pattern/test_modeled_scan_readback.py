#!/usr/bin/env python3
"""Actual serial-return history, independent of expected values and updates."""
import unittest

import test_simultaneous_scan_chains as cli
import test_modeled_readback as helpers

BASE = """Module Chains {
 ScanInPort si;
 ScanRegister r[3:0] {ScanInSource si; CaptureSource r; ResetValue 0;}
 ScanOutPort so {Source r[0];}
 Alias inverted[3:0] = ~r;
}"""

IDLE_PORTS = """ScanInPort si; SelectPort sel; CaptureEnPort ce;
 ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}"""
IDLE_ROTATING_CLIENT = f"""Module RotatingScan {{
 {IDLE_PORTS}
 ScanRegister value[3:0] {{
  ScanInSource si; CaptureSource value[2:0], value[3]; ResetValue 0;
 }}
 ScanOutPort so {{Source value[0];}}
 DataOutPort q[3:0] {{Source value;}}
}}
"""
IDLE_ROTATION = IDLE_ROTATING_CLIENT + f"""Module Chains {{
 {IDLE_PORTS}
 Instance child Of RotatingScan {{
  InputPort si = si; InputPort ck = ck; InputPort sel = 1'b1;
  InputPort ce = 1'b1; InputPort se = 1'b0; InputPort ue = 1'b1;
 }}
 ScanOutPort so {{Source child.so;}}
 DataOutPort observed[3:0] {{Source child.q;}}
}}"""


class ModeledScanReadback(unittest.TestCase):
    setUp = helpers.ModeledReadback.setUp
    run_tool = helpers.ModeledReadback.run_tool
    replay = helpers.ModeledReadback.replay

    def notes(self, output):
        return [line[6:] for line in output.splitlines()
                if line.startswith(b"iNote ") and b"modeled " not in line]

    def test_actual_bits_alias_and_count_clear(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iWrite r 9; iApply; iRead r 0; iApply
iNote [iGetReadData r -dec]; iNote [iGetReadData inverted -dec]
iNote [iGetMiscompares inverted -bin]
iNote [iGetStatus -clear]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"6", b"0b1001", b"2", b"0"])

    def test_read_before_write_and_later_history(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iWrite r 9; iApply
iRead r 0; iWrite r 6; iApply; iNote [iGetReadData r -dec]
iRead r 0; iApply; iNote [iGetReadData r -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"6", b"4"])

    def test_tck_idle_changes_actual_storage_without_replacing_history(self):
        source = IDLE_ROTATION.replace("Module Chains {", "Module Chains { ClockPort sck;")
        output = self.replay(source, """iPDLLevel 1
iReset; iState child.value 8
iRead observed 0; iApply
iRunLoop 0
iNote [iGetReadData observed -dec]
iClock sck; iRunLoop 7 -sck sck
iRead observed 0; iApply; iNote [iGetReadData observed -dec]
iRunLoop -tck 0b1
iNote [iGetReadData observed -dec]
iRead observed 0; iApply
iNote [iGetReadData observed -dec]; iNote [iGetMiscompares observed -bin]
iRunLoop 0x2 -tck
iRead observed 0; iApply
iNote [iGetReadData observed -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output),
                         [b"8", b"8", b"8", b"1", b"0b0001", b"4", b"4"])
        self.assertIn(b"iClock sck\niRunLoop 7 -sck sck\n", output)
        for count in range(3):
            self.assertIn(f"iRunLoop {count} -tck\n".encode(), output)

    def opposite_clock_source(self):
        stage = IDLE_ROTATING_CLIENT.replace("ScanInPort si;", "ScanInPort si; DataInPort seed[3:0];")
        stage = stage.replace("CaptureSource value[2:0], value[3]", "CaptureSource seed")
        return stage + f"""Module ClockForward {{
 ClockPort incoming; ToTCKPort out {{ Source incoming; }}
}}
Module Chains {{
 {IDLE_PORTS}
 DataInPort enabled;
 ClockMux gate SelectedBy enabled {{ 1'b0: 1'b0; 1'b1: ~ck; }}
 Instance forwarded Of ClockForward {{ InputPort incoming = gate; }}
 Instance rev Of RotatingScan {{
   InputPort si = si; InputPort ck = forwarded.out; InputPort seed = 4'b1010;
   InputPort sel = 1'b1; InputPort ce = 1'b1; InputPort se = 1'b0; InputPort ue = 1'b1;
 }}
 Instance fwd Of RotatingScan {{
   InputPort si = rev.so; InputPort ck = ck; InputPort seed = rev.q;
   InputPort sel = 1'b1; InputPort ce = 1'b1; InputPort se = 1'b0; InputPort ue = 1'b1;
 }}
 ScanOutPort so {{Source fwd.so;}}
 DataOutPort observed[3:0] {{Source fwd.q;}}
 DataOutPort reverse[3:0] {{Source rev.q;}}
}}"""

    def test_opposite_local_idle_edges_use_one_capture_snapshot(self):
        output = self.replay(self.opposite_clock_source(), """iPDLLevel 1
iReset; iState rev.value 8; iState enabled 1
iRunLoop 1 -tck
iRead observed; iRead reverse; iApply
iNote [iGetReadData observed -bin]; iNote [iGetReadData reverse -bin]
iRunLoop 1 -tck
iRead observed; iRead reverse; iApply
iNote [iGetReadData observed -bin]; iNote [iGetReadData reverse -bin]
iRunLoop 1 -tck
iRead observed; iApply
iNote [iGetReadData observed -bin]
""")
        self.assertEqual(self.notes(output), [b"0b1000", b"0bxxxx", b"0bxxxx",
                                              b"0b1010", b"0b1010"])

    def test_closed_inverting_clock_gate_preserves_only_its_register(self):
        stopped = self.replay(self.opposite_clock_source(), """iPDLLevel 1
iReset; iState enabled 0; iState rev.value 8
iRunLoop 3 -tck
iRead observed; iRead reverse; iApply
iNote [iGetReadData observed -bin]; iNote [iGetReadData reverse -bin]
""")
        self.assertEqual(self.notes(stopped), [b"0b1000", b"0b1000"])

    def test_clock_gate_rejects_a_second_edge_from_a_scan_update(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(self.opposite_clock_source().replace("SelectedBy enabled", "SelectedBy fwd.q[3]"))
        pdl.write_text("iPDLLevel 1; iReset; iState fwd.value 0; iState rev.value 8; "
                       "iRunLoop 1 -tck; iRead observed; iApply; iGetReadData observed")
        old = self.root / "result.pdl"
        old.write_bytes(b"preserve")
        self.assertIn("derived TCK transition", self.run_tool(icl, pdl, ok=False))
        self.assertEqual(old.read_bytes(), b"preserve")

    def register_clock_source(self):
        source = self.opposite_clock_source().replace(
            "InputPort ck = forwarded.out;", "InputPort ck = fwd.q[3];")
        source = source.replace("DataInPort enabled;", "DataInPort enabled; DataInPort drive[3:0];")
        return source.replace("InputPort seed = rev.q;", "InputPort seed = drive;")

    def test_scan_update_drives_a_child_capture_then_update(self):
        output = self.replay(self.register_clock_source(), """iPDLLevel 1
iReset; iState fwd.value 0; iState rev.value 3
iState drive 8; iRunLoop 1 -tck
iRead observed; iRead reverse; iApply
iNote [iGetReadData observed -bin]; iNote [iGetReadData reverse -bin]
iRunLoop 2 -tck
iState drive 0; iRunLoop 1 -tck
iRead observed; iRead reverse; iApply
iNote [iGetReadData observed -bin]; iNote [iGetReadData reverse -bin]
""")
        self.assertEqual(self.notes(output), [b"0b1000", b"0b0011", b"0b0000", b"0b1010"])

    def register_clock_with_root_reset(self, polarity):
        side = """Module SideReset {
 ScanInPort si; ResetPort reset;
 ScanRegister cell[3:0] { ScanInSource si; ResetValue 4'b0101; }
 DataOutPort value[3:0] { Source cell; }
}
"""
        return side + self.register_clock_source().replace("Module Chains {", f"""Module Chains {{
 ResetPort global {{ ActivePolarity {polarity}; }}
 Instance side Of SideReset {{ InputPort si = si; InputPort reset = global; }}
 DataOutPort side_value[3:0] {{ Source side.value; }}
""")

    def test_register_clock_runs_with_an_independent_released_root_reset(self):
        read = ("iRead side_value; iRead reverse; iApply\n"
                "iNote [iGetReadData side_value -bin]; iNote [iGetReadData reverse -bin]\n")
        program = ("iPDLLevel 1\niState side.cell 7; iReset; iState fwd.value 0; iState rev.value 3\n"
                   + read + "iState side.cell 7; iState drive 8; iRunLoop 1 -tck\n" + read
                   + "iState drive 0; iRunLoop 1 -tck\n" + read)
        active_low = self.register_clock_with_root_reset(0)
        inverted = """Module ResetForward {
 ResetPort incoming { ActivePolarity 0; }
 ToResetPort outgoing { ActivePolarity 1; Source ~incoming; }
}
""" + active_low.replace("Instance side Of SideReset", """Instance bridge Of ResetForward {
  InputPort incoming = global;
 }
 Instance side Of SideReset""").replace("InputPort reset = global;",
                                        "InputPort reset = bridge.outgoing;")
        cold_wait = program.replace("iPDLLevel 1\n", "iPDLLevel 1\niState drive 0; "
                                    "iState fwd.value 0; iRunLoop 1 -tck\n", 1)
        for label, model, pdl in (("active low", active_low, program),
                                  ("active high", self.register_clock_with_root_reset(1), program),
                                  ("inverted forwarding after cold wait", inverted, cold_wait)):
            with self.subTest(reset=label):
                output = self.replay(model, pdl)
                self.assertEqual(self.notes(output), [b"0b0101", b"0b0011", b"0b0111",
                                                      b"0b0011", b"0b0111", b"0b1010"])
                self.assertEqual(output, self.run_tool(self.root / "debug/Chains.icl",
                                                       self.root / "result.pdl",
                                                       "flat-replay/result.pdl"))

    def test_register_clock_with_root_reset_preserves_output_on_invalid_wait(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(self.register_clock_with_root_reset(1))
        output = self.root / "result.pdl"
        output.write_bytes(b"preserve")
        seeds = "iState fwd.value 0; iState rev.value 3; "
        rise = "iState drive 8; iRunLoop 1 -tck; "
        fall = "iState drive 0; iRunLoop 1 -tck\n"
        for body, diagnostic in (
                (seeds + rise, "derived TCK transition"),
                ("iReset; iTake rev.value; " + seeds + rise + fall,
                 "reserved resource rev.value")):
            with self.subTest(diagnostic=diagnostic):
                pdl.write_text("iPDLLevel 1; " + body)
                self.assertIn(diagnostic, self.run_tool(icl, pdl, ok=False))
                self.assertEqual(output.read_bytes(), b"preserve")

    def test_register_clock_rejects_a_reset_coupled_to_the_driving_register(self):
        coupled = self.register_clock_with_root_reset(1).replace(
            "InputPort reset = global;", "InputPort reset = block_reset;").replace(
            "ResetPort global { ActivePolarity 1; }", """ResetPort global { ActivePolarity 1; }
 DataMux block_reset SelectedBy fwd.q[3] { 1'b0 : global; 1'b1 : 1'b1; }
""")
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(coupled)
        pdl.write_text("iPDLLevel 1; iReset; iState fwd.value 0; iState rev.value 3; "
                       "iState drive 8; iRunLoop 1 -tck\n")
        output = self.root / "result.pdl"
        output.write_bytes(b"preserve")
        self.assertIn("derived TCK transition", self.run_tool(icl, pdl, ok=False))
        self.assertEqual(output.read_bytes(), b"preserve")

    def test_register_clock_samples_primary_data_only_on_capture(self):
        source = self.register_clock_source().replace(
            "DataInPort enabled;", "DataInPort enabled; DataInPort payload[3:0];"
        ).replace("InputPort seed = 4'b1010;", "InputPort seed = ~payload;")
        output = self.replay(source, """iPDLLevel 1
iReset; iState fwd.value 0; iState rev.value 3
iState drive 8; iState payload 5; iRunLoop 1 -tck
iState payload 12; iState drive 0; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
iState drive 8; iRunLoop 1 -tck
iState drive 0; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
""")
        self.assertEqual(self.notes(output), [b"0b1010", b"0b0011"])

    def held_register_clock_source(self, update):
        held = IDLE_ROTATING_CLIENT.replace("Module RotatingScan", "Module HeldScan")
        held = held.replace(" ResetValue 0;", "")
        source = self.register_clock_source().replace(
            "InputPort seed = 4'b1010;", "InputPort seed = held.q;")
        return held + source.replace("Instance rev Of RotatingScan", f"""
 Instance held Of HeldScan {{
   InputPort si = si; InputPort ck = ck; InputPort sel = 1'b1;
   InputPort ce = 1'b0; InputPort se = 1'b0; InputPort ue = {update};
 }}
 Instance rev Of RotatingScan""")

    def test_derived_clock_samples_a_held_scan_register(self):
        output = self.replay(self.held_register_clock_source("1'b0"), """iPDLLevel 1
iReset; iState fwd.value 0; iState rev.value 3; iState held.value 6
iState drive 8; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
iState held.value 12; iState drive 0; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
iState drive 8; iRunLoop 1 -tck
iState drive 0; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
iState held.value 0b10x0
iState drive 8; iRunLoop 1 -tck
iState drive 0; iRunLoop 1 -tck
iRead reverse; iApply; iNote [iGetReadData reverse -bin]
""")
        self.assertEqual(self.notes(output), [b"0b0011", b"0b0110", b"0b1100",
                                              b"0b10x0"])

    def test_derived_clock_rejects_unproven_held_register(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        output = self.root / "result.pdl"
        pdl.write_text("""iPDLLevel 1
iReset; iState fwd.value 0; iState rev.value 3; iState held.value 6
iState drive 8; iRunLoop 1 -tck
iRead reverse; iApply; iGetReadData reverse
""")
        for enable in ("1'b1", "1'bx"):
            with self.subTest(enable=enable):
                icl.write_text(self.held_register_clock_source(enable))
                output.write_bytes(b"preserve")
                self.assertIn("derived TCK transition", self.run_tool(icl, pdl, ok=False))
                self.assertEqual(output.read_bytes(), b"preserve")

    def test_cascaded_registered_clocks_preserve_capture_until_falling_edge(self):
        source = self.register_clock_source().replace(
            "DataInPort enabled;", "DataInPort enabled; DataInPort middle[3:0];"
        ).replace("InputPort seed = 4'b1010;", "InputPort seed = middle;")
        source = source.replace("ScanOutPort so {Source fwd.so;}", """
 Instance last Of RotatingScan {
   InputPort si = fwd.so; InputPort ck = rev.q[3]; InputPort seed = 4'b1101;
   InputPort sel = 1'b1; InputPort ce = 1'b1; InputPort se = 1'b0; InputPort ue = 1'b1;
 }
 ScanOutPort so {Source last.so;}
 DataOutPort result[3:0] {Source last.q;}
""")
        output = self.replay(source, """iPDLLevel 1
iReset; iState fwd.value 0; iState rev.value 0; iState last.value 1
iState middle 8; iState drive 8; iRunLoop 1 -tck
iState drive 0; iRunLoop 1 -tck
iRead reverse; iRead result; iApply
iNote [iGetReadData reverse -bin]; iNote [iGetReadData result -bin]
iState middle 0; iState drive 8; iRunLoop 1 -tck
iState drive 0; iRunLoop 1 -tck
iRead reverse; iRead result; iApply
iNote [iGetReadData reverse -bin]; iNote [iGetReadData result -bin]
""")
        self.assertEqual(self.notes(output), [b"0b1000", b"0b0001", b"0b0000", b"0b1101"])

    def test_registered_clock_rejects_changing_capture_or_held_update(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        output = self.root / "result.pdl"
        for source, hold, diagnostic in (
                (self.register_clock_source().replace("InputPort seed = 4'b1010;",
                                                       "InputPort seed = fwd.q;"),
                 "", "derived TCK transition"),
                (self.register_clock_source(), "iTake rev.value; ", "reserved")):
            with self.subTest(diagnostic=diagnostic):
                icl.write_text(source)
                pdl.write_text("iPDLLevel 1; iReset; iState fwd.value 0; " + hold +
                               "iState rev.value 3; iState drive 8; iRunLoop 1; "
                               "iState drive 0; iRunLoop 1; iRead reverse; iApply; iGetReadData reverse")
                output.write_bytes(b"preserve")
                self.assertIn(diagnostic, self.run_tool(icl, pdl, ok=False))
                self.assertEqual(output.read_bytes(), b"preserve")

    def test_unselected_client_ignores_unknown_tck_direction(self):
        source = IDLE_ROTATION.replace("InputPort ck = ck; InputPort sel = 1'b1;",
                                       "InputPort ck = 1'bx; InputPort sel = 1'b0;")
        result = self.replay(source, """iPDLLevel 1
iReset; iState child.value 8; iRunLoop 1 -tck
iRead observed; iApply; iNote [iGetReadData observed -dec]
""")
        self.assertEqual(self.notes(result), [b"8"])

    def test_tck_idle_errors_preserve_output(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(IDLE_ROTATION.replace("Module Chains {", """Module Chains {
 ClockPort sck; ToTCKPort forwarded {Source sck;}
"""))
        output = self.root / "result.pdl"
        for commands, diagnostic in (
                ("iTake child.value; iState child.value 8; iRunLoop 1",
                 "changed reserved resource child.value"),
                ("iTake child.value; iState child.value 8; iRunLoop 18446744073709551615",
                 "changed reserved resource child.value"),
                ("iRunLoop 0bX -tck", "cycle count must be known"),
                ("iRunLoop 18446744073709551616", "truncates significant bits"),
                ("iClock sck; iRunLoop 1 -sck sck", "system-clock root has unsupported fanout"),
                ("iRunLoop -time 1ns", "requires absolute period models"),
                ("iRead observed 0; iRunLoop 1", "unapplied operations")):
            with self.subTest(commands=commands):
                pdl.write_text("iPDLLevel 1; iReset; " + commands +
                               "; iRead observed 0; iApply; iGetReadData observed")
                output.write_bytes(b"preserve")
                self.assertIn(diagnostic, self.run_tool(icl, pdl, ok=False))
                self.assertEqual(output.read_bytes(), b"preserve")

    def test_long_periodic_tck_waits_replay_the_exact_final_phase(self):
        output = self.replay(IDLE_ROTATION, """iPDLLevel 1
iReset; iState child.value 8
iRead observed 0; iApply
iRunLoop 18446744073709551615 -tck
iNote [iGetReadData observed -dec]
iRead observed 0; iApply; iNote [iGetReadData observed -dec]
iRunLoop 18446744073709551614 -tck
iRead observed 0; iApply
iNote [iGetReadData observed -dec]; iNote [iGetMiscompares observed -bin]
iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"8", b"4", b"1", b"0b0001", b"3"])
        self.assertIn(b"iRunLoop 18446744073709551615 -tck\n", output)
        self.assertIn(b"iRunLoop 18446744073709551614 -tck\n", output)

    def test_unproven_tck_period_preserves_existing_output(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(IDLE_ROTATION.replace("[3:0]", "[4096:0]").replace(
            "value[2:0], value[3]", "value[4095:0], value[4096]"))
        pdl.write_text("iPDLLevel 1; iReset; iState child.value 1; "
                       "iRunLoop 18446744073709551615 -tck; "
                       "iRead observed[0] 0; iApply; iGetReadData observed[0]")
        output = self.root / "result.pdl"
        output.write_bytes(b"preserve")
        self.assertIn("TCK idle replay resource limit", self.run_tool(icl, pdl, ok=False))
        self.assertEqual(output.read_bytes(), b"preserve")

    def test_long_rotation_can_repeat_the_first_checkpoint(self):
        width = 3072
        cycles = 18446744073709551615
        phase = cycles % width
        source = (IDLE_ROTATION.replace("[3:0]", f"[{width - 1}:0]")
                  .replace("value[2:0], value[3]",
                           f"value[{width - 2}:0], value[{width - 1}]")
                  .replace(f"DataOutPort q[{width - 1}:0] {{Source value;}}",
                           f"DataOutPort q {{Source value[{phase}];}}")
                  .replace(f"DataOutPort observed[{width - 1}:0]",
                           "DataOutPort observed"))
        commands = """iPDLLevel 1
iReset; iState child.value 1
iRunLoop {} -tck
iRead observed 0; iApply
iNote [iGetReadData observed -bin]; iNote [iGetStatus]
"""
        control = self.replay(source, commands.format(phase))
        self.assertEqual(self.notes(control), [b"0b1", b"1"])
        output = self.replay(source, commands.format(cycles))
        self.assertEqual(output, control.replace(
            f"iRunLoop {phase} -tck\n".encode(),
            f"iRunLoop {cycles} -tck\n".encode()))

    def test_path_inversions_and_ascending_declarations(self):
        for ascending in (False, True):
            for inverted in (False, True):
                source = BASE
                if ascending:
                    source = source.replace("[3:0]", "[0:3]").replace("Source r[0]", "Source r[3]")
                if inverted:
                    source = source.replace("ScanInSource si", "ScanInSource ~si").replace("Source r[", "Source ~r[")
                with self.subTest(ascending=ascending, inverted=inverted):
                    output = self.replay(source, """iPDLLevel 1
iReset; iWrite r 10; iApply; iRead r 0; iApply
iNote [iGetReadData r -dec]; iNote [iGetMiscompares r -bin]
""")
                    self.assertEqual(self.notes(output), [b"10", b"0b1010"])

    def test_two_register_order_and_sparse_latest_expected(self):
        source = BASE.replace(" ScanOutPort", """
 ScanRegister next[2:0] {ScanInSource ~r[0]; CaptureSource next; ResetValue 0;}
 ScanOutPort""").replace("Source r[0];", "Source ~next[0];")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite r 9; iWrite next 3; iApply
iRead r[3:2] 0; iRead r[3] 0bx; iRead next 0; iApply
iNote [iGetReadData r -bin]; iNote [iGetMiscompares r -bin]
iNote [iGetReadData next -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"0b10xx", b"0b00xx", b"3", b"2"])

    def test_unknown_capture_and_dont_care(self):
        source = BASE.replace("CaptureSource r", "CaptureSource data").replace(
            " ScanInPort si;", " DataInPort data[3:0]; ScanInPort si;")
        output = self.replay(source, """iPDLLevel 1
iReset; iRead r 0bxxxx; iApply
iNote [iGetReadData r -bin]; iNote [iGetMiscompares r -bin]; iNote [iGetStatus]
iRead r 0; iApply
if {![catch {iGetStatus -clear}]} {error {unknown count cleared}}
iNote [iGetReadData r -bin]
""")
        self.assertEqual(self.notes(output), [b"0bxxxx", b"0b0000", b"0", b"0bxxxx"])

    def test_unequal_client_lanes(self):
        output = self.replay(cli.NETWORK, """iPDLLevel 1
iReset; iWrite a 9; iWrite b 2; iApply -together
iRead a 0; iRead b 0; iWrite a 6; iWrite b 1; iApply -together
iNote [iGetReadData a -dec]; iNote [iGetReadData b -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"2", b"3"])

    def test_scan_accessed_data_register_projection(self):
        source = (cli.ROOT / "tests/cases/ours/pattern_generation/scan_data_registers/selectable.icl").read_text()
        source = source.replace("Module ScanData", "Module Chains").replace(
            "CaptureSource value", "CaptureSource ~value").replace(
            "  ScanOutPort", "  Alias inverted[3:0] = ~value;\n  ScanOutPort")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite value 9; iApply
iRead value 0; iWrite value 6; iApply
iNote [iGetReadData value -dec]; iNote [iGetMiscompares value -bin]
iRead inverted 0; iApply
iNote [iGetReadData inverted -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"0b1001", b"9", b"4"])

    def test_manual_planes_and_lazy_backlog(self):
        output = self.replay(BASE, """iPDLLevel 1
iReset; iWrite r 9; iApply; iRead r 0; iApply
iState r 15 -LastReadValue
iNote [iGetMiscompares r -bin]; iNote [iGetReadData r -dec]
iRead r 0; iApply; iState r 0 -LastMiscompareValue
iNote [iGetReadData r -dec]; iNote [iGetMiscompares r -bin]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"0b1001", b"15", b"9", b"0b0000", b"4"])

    def test_reset_held_downstream_still_shifts_returned_bits(self):
        source = """Module Held {
 ScanInPort si; ResetPort rst;
 ScanRegister held[1:0] {ScanInSource si; CaptureSource held; ResetValue 0;}
 ScanOutPort so {Source held[0];}
}
Module Chains {
 ScanInPort si;
 ScanRegister r[3:0] {ScanInSource si; CaptureSource r; ResetValue 0;}
 Instance tail Of Held {InputPort si = r[0]; InputPort rst = 1'b1;}
 ScanOutPort so {Source tail.so;}
}"""
        output = self.replay(source, """iPDLLevel 1
iReset; iState r 9; iRead r 0; iApply
iNote [iGetReadData r -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"2"])

    def test_bound_tap_is_lazy_and_observes_unknown_capture(self):
        fixture = cli.ROOT / "tests/cases/ours/pattern_generation/access_link"
        source = (fixture / "simple.icl").read_text().replace("Module AccessTop", "Module Chains")
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(source)
        extra = ("--bsdl", "AccessProbe", str(fixture / "simple.bsdl"))
        pdl.write_text("iPDLLevel 1; iReset; iWrite core.r 9; iApply")
        modeled = self.run_tool(icl, pdl, extra=extra)
        default = self.run_tool(icl, pdl, "default.pdl", modeled=False, extra=extra)
        self.assertEqual([line for line in modeled.splitlines() if helpers.LABEL not in line],
                         default.splitlines())
        pdl.write_text("iPDLLevel 1; iReset; iRead core.r 0; iApply; "
                       "iNote [iGetReadData core.r -bin]; "
                       "if {![catch {iGetStatus}]} {error {unknown status returned}}")
        self.assertIn(b"iNote 0bxxxxxxxx", self.run_tool(icl, pdl, extra=extra))

    def test_only_current_model_label_is_special(self):
        for note in ("modeled combinational PIO readback; no live device",
                     "modeled PIO/DataRegister readback; no live device"):
            output = self.replay(BASE, "iPDLLevel 1; iNote {" + note + "}; "
                                 "iReset; iRead r 0; iApply; iNote [iGetStatus]")
            self.assertEqual(output.count(helpers.LABEL), 1)
            self.assertEqual(output.count(note.encode()), 1)

    def test_child_setup_frames_and_first_observation(self):
        child = """Module Child {
 ScanInPort si; ScanOutPort so {Source r[0];} SelectPort sel;
 ScanRegister r[3:0] {ScanInSource si; CaptureSource r; ResetValue 0;}
}
"""
        source = cli.NETWORK.replace(
            "ScanRegister a[3:0] { ScanInSource si[3]; CaptureSource a; ResetValue 4'b0; }",
            "Instance child Of Child {InputPort si = si[3]; InputPort sel = b[0];}")
        source = source.replace("Source a[0], b[0]", "Source path, b[0]").replace(
            "  SelectPort sel;",
            "  ScanMux path SelectedBy b[0] {1'b0: si[3]; 1'b1: child.so;}\n  SelectPort sel;")
        output = self.replay(child + source, """iPDLLevel 1
iReset; iWrite child.r 9; iApply
iState b 0; iRead child.r 0; iRead b 0; iApply
iNote [iGetReadData child.r -dec]; iNote [iGetReadData b -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"9", b"0", b"2"])

    def test_native_client_readback_keeps_fast_replay(self):
        fixture = cli.ROOT / "tests/cases/ours/pattern_generation/native_ordinary_scans/model.icl"
        source = fixture.read_text().replace("Module NativeOrdinaryTop", "Module Chains")
        for capture, expected, count in (("value", "9", "2"),
                                         ("8'b00001010", "10", "2"),
                                         ("8'bxxxxxxxx", "X", None)):
            model = source.replace("CaptureSource value", "CaptureSource " + capture)
            status = ("iNote [iGetStatus]" if count is not None else
                      "if {![catch {iGetStatus}]} {error {unknown count lost}}")
            with self.subTest(capture=capture):
                output = self.replay(model, """iPDLLevel 1
iReset; iWrite open 1; iApply; iWrite child.value 9; iApply
iRead child.value 0; iApply
iNote [iGetReadData child.value -dec]
""" + status)
                self.assertEqual(self.notes(output),
                                 [expected.encode()] + ([count.encode()] if count else []))

    def test_wide_native_observation_retains_batched_shift(self):
        fixture = cli.ROOT / "tests/cases/ours/pattern_generation/native_ordinary_scans/model.icl"
        source = fixture.read_text().replace("Module NativeOrdinaryTop", "Module Chains")
        source = source.replace("[7:0]", "[4095:0]").replace("8'b0", "4096'b0")
        output = self.replay(source, """iPDLLevel 1
iReset; iWrite open 1; iApply; iWrite child.value 0x""" + "f" * 1024 + """; iApply
iRead child.value 0; iApply
iNote [iGetReadData child.value -bin]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"0b" + b"1" * 4096, b"4096"])

    def test_regular_read_trial_projects_constant_capture(self):
        fixture = cli.ROOT / "tests/cases/ours/pattern_generation/control_mux_operations/capture.icl"
        source = fixture.read_text().replace("Module ClientTop", "Module Chains")
        output = self.replay(source, """iPDLLevel 1
iReset; iState cap_enable 1; iRead child.value 0; iApply
iNote [iGetReadData child.value -dec]; iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"10", b"2"])

    def test_unsupported_operation_preserves_output(self):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(BASE)
        pdl.write_text("iPDLLevel 1; iReset; iRead r 0; iApply; iRunLoop 1 -tck; iGetStatus")
        output = self.root / "result.pdl"
        output.write_bytes(b"preserve")
        self.assertIn("modeled readback", self.run_tool(icl, pdl, ok=False))
        self.assertEqual(output.read_bytes(), b"preserve")


if __name__ == "__main__":
    unittest.main()
