#!/usr/bin/env python3
"""Actual modeled parallel raw returns and exact source/flat/generated replay."""
import unittest

import test_modeled_readback as helpers
import test_modeled_scan_readback as scan
import test_simultaneous_scan_chains as cli

MODEL = cli.NETWORK
START = "iPDLLevel 1\niReset\n"


class ModeledParallelRaw(unittest.TestCase):
    setUp = helpers.ModeledReadback.setUp
    run_tool = helpers.ModeledReadback.run_tool
    replay = helpers.ModeledReadback.replay
    notes = scan.ModeledScanReadback.notes

    def assert_failure(self, source, commands, diagnostic, extra=()):
        icl, pdl = self.root / "bad.icl", self.root / "bad.pdl"
        icl.write_text(source)
        pdl.write_text(commands)
        output = self.root / "result.pdl"
        output.write_bytes(b"old artifact\n")
        message = self.run_tool(icl, pdl, ok=False, extra=extra)
        self.assertIn(diagnostic, message)
        self.assertEqual(output.read_bytes(), b"old artifact\n")

    def test_benchmark_payloads_distinguish_lanes_and_match_scalar(self):
        from benchmark_modeled_parallel_raw import inputs
        for mode, expected in [('parallel',[b'0x0',b'0x0',b'0x8',b'0x9']),
                               ('scalar',[b'0x00',b'0x89']),
                               ('implicit',[b'0x0',b'0x8']),
                               ('opaque',[b'0xX',b'0xX',b'0xX',b'0xX'])]:
            source, commands = inputs([4,4],mode)
            output = self.replay(source.replace('Module Top','Module Chains'),commands)
            self.assertEqual(self.notes(output),expected,mode)

    def test_benchmark_rejects_exchanged_lane_histories(self):
        from benchmark_modeled_parallel_raw import inputs
        source, commands = inputs([4,4],'parallel')
        commands = commands.replace('iGetReadData client -chain lane0','iGetReadData client -chain swap')
        commands = commands.replace('iGetReadData client -chain lane1','iGetReadData client -chain lane0')
        commands = commands.replace('iGetReadData client -chain swap','iGetReadData client -chain lane1')
        self.assert_failure(source.replace('Module Top','Module Chains'),commands,
                            'actual return mismatch 1/0')

    def test_fixed_mux(self):
        model = MODEL.replace("ScanOutPort so[5:4] { Source a[0]", """
  ScanMux route SelectedBy 1'b1 {1'b0: si[3]; 1'b1: ~a[0];}
  ScanOutPort so[5:4] { Source route""")
        program = START + """
iScan client -chain first 4 -si 9; iScan client -chain second 2 -si 2; iApply
iNote [iGetReadData client -chain first -dec]
iScan client -chain first 4 -si 6; iScan client -chain second 2 -si 1; iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
"""
        variable = model.replace("SelectedBy 1'b1", "SelectedBy b[0]")
        for source in (model, variable.replace("1'b0: si[3]", "1'b0: ~a[0]")):
            with self.subTest(model=source):
                self.assertEqual(self.notes(self.replay(source, program)), [b"15", b"6", b"2"])
        self.assert_failure(variable, program, "parallel raw")
        self.assert_failure(variable.replace("1'b0: si[3]; ", ""), program, "parallel raw")

    def test_actual_returns_care_counts_and_one_apply(self):
        output = self.replay(MODEL, START + """
iScan client -chain first 4 -si 9 -so 15
iScan client -chain second 2 -si 2 -so 3
iApply -together
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetMiscompares client -chain first -bin]
iNote [iGetMiscompares client -chain second -bin]
iNote [iGetStatus -clear]; iNote [iGetStatus]
iScan client -chain first 4 -si 6 -so 0
iScan client -chain second 2 -si 1 -so 0
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output),
                         [b"0", b"0", b"0b1111", b"0b11", b"6", b"0",
                          b"9", b"2", b"3"])
        self.assertEqual(output.count(b"iApply"), 2)
        self.assertEqual(output.count(b"iScan"), 4)

    def test_unequal_raw_lanes_capture_before_update(self):
        program = START
        expected = []
        previous = 0
        # Clock one extra frame to observe the last word.
        for word in (*range(64), 0):
            program += (f"iScan client -chain first 4 -si {word >> 2} -so 0\n"
                        f"iScan client -chain second 2 -si {word & 3} -so 0\n"
                        "iApply -together\n"
                        "iNote [iGetReadData client -chain first -dec]\n"
                        "iNote [iGetReadData client -chain second -dec]\n"
                        "iNote [iGetStatus -clear]\n")
            expected.extend([previous >> 2, previous & 3, previous.bit_count()])
            previous = word
        output = self.replay(MODEL, program)
        self.assertEqual(output.count(b"iApply"), 65)
        self.assertEqual([int(note) for note in self.notes(output)], expected)

    def test_latest_queue_keeps_each_chain(self):
        output = self.replay(MODEL, START + """
iScan client -chain first 4 -si 3
iScan client -chain second 2 -si 1
iScan client -chain first 4 -si 9
iApply
iScan client -chain first 4 -si 6
iScan client -chain second 2 -si 2
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
""")
        self.assertEqual(self.notes(output), [b"9", b"1"])
        self.assertEqual(output.count(b"iScan"), 4)

    def test_implicit_field_preserves_fill_and_source_history(self):
        output = self.replay(MODEL, START + """
iScan client -chain first 4 -si 9
iScan client -chain second 2 -si 2
iApply
iScan client -chain first 4 -si 6
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetMiscompares client -chain second -bin]
iRead b 2; iApply
iNote [iGetReadData b -dec]
""")
        self.assertEqual(self.notes(output), [b"9", b"0", b"0b00", b"2"])
        self.assertIn(b"-chain second 2 -si 0b10 -so 0bxx -stable", output)

    def test_implicit_field_does_not_create_a_history(self):
        output = self.replay(MODEL, START + """
iScan client -chain first 4 -si 9; iApply
if {![catch {iGetReadData client -chain second}]} {error {implicit history}}
if {[iGetReadData a -bin] ne "0bxxxx"} {error {raw fabricated register history}}
iNote [iGetReadData client -chain first -hex]
""")
        self.assertEqual(self.notes(output), [b"0x0"])

    def test_named_default_is_literal(self):
        output = self.replay(MODEL.replace("Chain first", "Chain default"),
                             START + """
iScan client -chain default 4 -si 9
iScan client -chain second 2 -si 2
iApply
iScan client -chain default 4 -si 6; iApply
iNote [iGetReadData client -chain default -dec]
""")
        self.assertEqual(self.notes(output), [b"9"])
        self.assertIn(b"-chain default", output)

    def test_constant_unknown_and_inverted_capture(self):
        variants = (
            (MODEL.replace("CaptureSource a", "CaptureSource 4'b0101"),
             b"0b0101", b"0b0101"),
            (MODEL.replace("CaptureSource a", "CaptureSource 4'bxxxx"),
             b"0bxxxx", b"0bxxxx"),
            (MODEL.replace("Source a[0]", "Source ~a[0]"),
             b"0b1111", b"0b1111"),
        )
        for source, value, mismatch in variants:
            with self.subTest(value=value):
                output = self.replay(source, START + """
iScan client -chain first 4 -si 9 -so 0; iApply
iNote [iGetReadData client -chain first -bin]
iNote [iGetMiscompares client -chain first -bin]
""")
                self.assertEqual(self.notes(output), [value, mismatch])

    def test_ascending_indices_and_input_output_inversion(self):
        source = MODEL.replace("a[3:0]", "a[0:3]").replace("a[0]", "a[3]")
        source = source.replace("ScanInSource si[2]", "ScanInSource ~si[2]")
        source = source.replace("b[0]; }", "~b[0]; }")
        output = self.replay(source, START + """
iScan client -chain first 4 -si 9
iScan client -chain second 2 -si 2
iApply
iNote [iGetReadData client -chain second -dec]
iScan client -chain first 4 -si 6
iScan client -chain second 2 -si 1
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
""")
        self.assertEqual(self.notes(output), [b"3", b"9", b"2"])

    def test_reset_cancellation_before_replay_and_history_survives(self):
        output = self.replay(MODEL, """iPDLLevel 1
iScan client -chain first 3 -si 1
iReset
iScan client -chain first 4 -si 9; iApply
iScan client -chain second 3 -si 1; iReset
iNote [iGetReadData client -chain first -dec]
iScan client -chain first 4 -si 6; iApply
iNote [iGetReadData client -chain first -dec]
""")
        self.assertEqual(self.notes(output), [b"0", b"0"])

    def test_split_files_share_chain_queue(self):
        icl, first, second = (self.root / name for name in
                              ("source.icl", "first.pdl", "second.pdl"))
        icl.write_text(MODEL)
        first.write_text(START + "iScan client -chain first 4 -si 9\n")
        second.write_text("""iScan client -chain second 2 -si 2
iApply
iScan client -chain first 4 -si 6; iApply
iNote [iGetReadData client -chain first -dec]
""")
        output = self.run_tool(icl, first, extra=("--pdl", str(second)))
        self.assertEqual(self.notes(output), [b"9"])

    def test_held_storage_and_ordinary_preparation(self):
        output = self.replay(MODEL, START + """
iTake b; iWrite b 2; iApply
iWrite a 3
iScan client -chain first 4 -si 9; iApply
iNote [iGetReadData client -chain first -dec]
iRead b 2; iApply
iNote [iGetReadData b -dec]
iRelease b
""")
        self.assertEqual(self.notes(output), [b"3", b"2"])

    def test_invalid_fields_and_mixed_together_preserve_artifact(self):
        cases = (
            ("iScan client -chain first 3 -si 1; iApply\n", "length"),
            ("iScan client -chain absent 4 -si 1; iApply\n", "chain"),
            ("iScan -ir client -chain first 4 -si 1; iApply\n", "IR scan"),
            ("iScan client -chain first 4 -si 0binvalid; iReset\n", "invalid"),
            ("iWrite a 3; iScan client -chain first 4 -si 1; "
             "iApply -together\n", "mixed raw"),
        )
        for commands, diagnostic in cases:
            with self.subTest(commands=commands):
                self.assert_failure(MODEL, START + commands, diagnostic)

    def test_no_reset_and_disabled_readback_remain_explicit(self):
        self.assert_failure(MODEL, "iPDLLevel 1\n"
                  "iScan client -chain first 4 -si 1; iApply\n", "iReset")
        icl, pdl = self.root / "model.icl", self.root / "model.pdl"
        icl.write_text(MODEL)
        pdl.write_text(START + "iScan client -chain first 4 -si 9; iApply\n"
                       "iNote [iGetReadData client -chain first]\n")
        message = self.run_tool(icl, pdl, ok=False, modeled=False)
        self.assertIn("unavailable", message)

    def test_unsupported_topologies_preserve_artifact(self):
        cases = (
            (MODEL.replace("Source a[0], b[0]", "Source a[0], a[0]"),
             "shared"),
            (MODEL.replace("ScanOutPort so[5:4] {",
                           "ScanOutPort so[5:4] {Enable b[0];"), "parallel raw"),
            (MODEL.replace("ScanInPort", "ScanRegister hidden "
                           "{ScanInSource si[3]; ResetValue 0;} ScanInPort", 1),
             "parallel raw"),
            (MODEL.replace("ScanInPort", "Alias idle = a[0] "
                           "{iApplyEndState 0;} ScanInPort", 1), "parallel raw"),
        )
        for source, diagnostic in cases:
            with self.subTest(diagnostic=diagnostic):
                self.assert_failure(source, START +
                          "iScan client -chain first 4 -si 9; iApply\n",
                          diagnostic)

    def test_named_chain_through_child_and_enabled_return(self):
        cell = """Module Cell {
          ScanInPort si; ScanOutPort so { Source ~r[0]; }
          ScanRegister r[3:0] { ScanInSource ~si; CaptureSource r; ResetValue 0; }
        }
        """
        reg = "ScanRegister a[3:0] { ScanInSource si[3]; CaptureSource a; ResetValue 4'b0; }"
        source = MODEL.replace(reg, "Instance child Of Cell { InputPort si = si[3]; }")
        source = cell + source.replace("Source a[0], b[0];", "Source child.so, b[0];")
        for enable in ("", "Enable 1'b1;"):
            with self.subTest(enable=enable):
                output = self.replay(source.replace("Source ~r[0];", "Source ~r[0];" + enable),
                                     START + """
iScan client -chain first 4 -si 9; iScan client -chain second 2 -si 2; iApply
iNote [iGetReadData client -chain first -dec]
iScan client -chain first 4 -si 6; iApply
iNote [iGetReadData client -chain first -dec]
iRead child.r 0bx; iRead b 0bx; iApply
iNote [iGetReadData child.r -dec]; iNote [iGetReadData b -dec]
""")
                self.assertEqual(self.notes(output), [b"15", b"9", b"9", b"2"])


    def test_physical_merge_timing_and_resource_limits_stay_rejected(self):
        self.assert_failure(MODEL, START +
                            "iScan client -chain first 4 -si 1; iApply\n",
                            "unsupported operation in physical PDL: iScan",
                            extra=("--physical_pdl",))
        self.assert_failure(MODEL, START +
                            "iMerge -begin; iScan client -chain first 4 -si 1; "
                            "iApply; iMerge -end\n", "iMerge")
        self.assert_failure(MODEL, START + "iRunLoop -time 1ns\n"
                            "iScan client -chain first 4 -si 1; iApply\n"
                            "iGetReadData client -chain first\n",
                            "requires absolute period models")
        wide = MODEL.replace("a[3:0]", "a[524288:0]").replace(
            "b[1:0]", "b[524288:0]").replace(
            "ResetValue 4'b0", "ResetValue 0").replace(
            "ResetValue 2'b0", "ResetValue 0")
        self.assert_failure(wide, START +
                            "iScan client -chain first 524289 -si 1; iApply\n",
                            "parallel raw")
        self.assert_failure(MODEL, START +
                            "iTake a; iWrite a 0; iApply\n"
                            "iScan client -chain first 4 -si 0bxxxx; iApply\n",
                            "reserved resource is unknown")


    def test_replaced_physical_length_matches_native_queue(self):
        output = self.replay(MODEL, START + """
iScan client -chain first 3 -si 7
iScan client -chain second 2 -si 2
iScan client -chain first 4 -si 9
iApply
iScan client -chain first 4 -si 6; iApply
iNote [iGetReadData client -chain first -dec]
""")
        self.assertEqual(self.notes(output), [b"9"])

    def test_independent_sck_and_tck_replay_nested_capture_and_update(self):
        source = scan.IDLE_ROTATING_CLIENT + """Module Chains {
 ClockPort root; ToClockPort slow {Source root; FreqDivider 3;}
 ScanInPort si[1:0]; SelectPort sel; CaptureEnPort ce;
 ShiftEnPort se; UpdateEnPort ue; TCKPort ck;
 ScanInterface client {
  Chain rotating {Port si[0]; Port so[0];}
  Chain stable {Port si[1]; Port so[1];}
  Port sel; Port ce; Port se; Port ue; Port ck;
 }
 Instance child Of RotatingScan {
  InputPort si = si[0]; InputPort ck = ck; InputPort sel = 1'b1;
  InputPort ce = 1'b1; InputPort se = 1'b0; InputPort ue = 1'b1;
 }
 ScanRegister control[1:0] {ScanInSource si[1]; CaptureSource control; ResetValue 0;}
 ScanOutPort so[1:0] {Source control[0], child.so;}
 DataOutPort observed[3:0] {Source child.q;}
}"""
        output = self.replay(source, START + """
iState child.value 8
iRead observed 0; iApply
iClock slow; iRunLoop 7 -sck slow
iRead observed 0; iApply; iNote [iGetReadData observed -dec]
iRunLoop 1
iNote [iGetReadData observed -dec]
iRead observed 0; iApply; iNote [iGetReadData observed -dec]
iRunLoop 2 -tck
iRead observed 0; iApply
iNote [iGetReadData observed -dec]; iNote [iGetMiscompares observed -bin]
iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"8", b"8", b"1", b"4", b"0b0100", b"4"])
        self.assertIn(b"iClock root\niRunLoop 21 -sck root\n", output)
        self.assertIn(b"iRunLoop 1 -tck\n", output)
        self.assertIn(b"iRunLoop 2 -tck\n", output)

    def test_idle_waits_preserve_named_raw_history_until_next_scan(self):
        source = MODEL.replace("Module Chains {", """Module Chains {
  ClockPort sck; ToClockPort slow {Source sck; FreqDivider 2;}
""")
        output = self.replay(source, START + """
iScan client -chain first 4 -si 9 -so 0
iScan client -chain second 2 -si 2 -so 0
iApply
iRunLoop 3 -tck
iClockOverride slow -freqDivider 3; iClock slow; iRunLoop 4 -sck slow
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iScan client -chain first 4 -si 6 -so 0
iScan client -chain second 2 -si 1 -so 0
iApply
iNote [iGetReadData client -chain first -dec]
iNote [iGetReadData client -chain second -dec]
iNote [iGetMiscompares client -chain first -bin]
iNote [iGetStatus]
""")
        self.assertEqual(self.notes(output), [b"0", b"0", b"9", b"2", b"0b1001", b"3"])
        self.assertIn(b"iRunLoop 3 -tck\n", output)
        self.assertIn(b"iClock sck\niRunLoop 12 -sck sck\n", output)

    def test_system_clock_wait_on_named_chain_with_scalar_peer(self):
        source = MODEL.replace("Module Chains {", """Module Chains {
  ClockPort sck;
  ScanInPort si2; ScanRegister r {ScanInSource si2; CaptureSource r; ResetValue 0;}
  ScanOutPort so2 {Source r;}
  SelectPort sel2; CaptureEnPort ce2; ShiftEnPort se2; UpdateEnPort ue2; TCKPort ck2;
  ScanInterface peer {Port si2; Port so2; Port sel2; Port ce2; Port se2; Port ue2; Port ck2;}
""")
        output = self.replay(source, START + """
iClock sck; iRunLoop 7 -sck sck
iState b 2; iRead b 0; iApply; iNote [iGetReadData b -dec]
""")
        self.assertEqual(self.notes(output), [b"2"])
        self.assertIn(b"iRunLoop 7 -sck sck\n", output)

    def test_named_system_clock_wait_rejects_scan_control_fanout(self):
        source = MODEL.replace("Module Chains {", """Module Chains {
 ClockPort sck; ToTCKPort forwarded {Source sck;}
""")
        self.assert_failure(source, START + """
iClock sck; iRunLoop 7 -sck sck
iScan client -chain first 4 -si 1; iApply
iGetReadData client -chain first
""", "system-clock root has unsupported fanout")
        safe = MODEL.replace("Module Chains {", "Module Chains { ClockPort sck;")
        self.assert_failure(safe, START + """
iClock sck; iScan client -chain first 4 -si 1
iRunLoop 7 -sck sck; iApply
""", "iRunLoop has unapplied operations")

    def test_common_select_bits_and_unused_vector_state(self):
        variants = (
            MODEL.replace("SelectPort sel;", "SelectPort sel[1:0];").replace(
                "} Port sel;", "} Port sel[0];"),
            MODEL.replace("SelectPort sel;", "SelectPort sel; SelectPort other;").replace(
                "} Port sel;", "} Port sel; Port other;"),
        )
        for source in variants:
            output = self.replay(source, START + """
iScan client -chain first 4 -si 9
iScan client -chain second 2 -si 2
iApply
iScan client -chain first 4 -si 6; iApply
iNote [iGetReadData client -chain first -dec]
""")
            self.assertEqual(self.notes(output), [b"9"])


if __name__ == "__main__":
    unittest.main()
