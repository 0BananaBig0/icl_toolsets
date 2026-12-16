#!/usr/bin/env python3
"""Canonical default control outputs and source-located enum diagnostics."""
import subprocess
import unittest

import test_simultaneous_scan_chains as cli

MODEL = cli.NETWORK


class ModelSourceAudit(unittest.TestCase):
    setUp = cli.SimultaneousChains.setUp
    run_tool = cli.SimultaneousChains.run_tool
    replay = cli.SimultaneousChains.replay

    def reject(self, source, diagnostic, top="Chains"):
        icl, pdl, output = (self.root / name for name in
                            ("invalid.icl", "invalid.pdl", "result.pdl"))
        icl.write_text(source)
        pdl.write_text("iPDLLevel 1; iReset\n")
        output.write_bytes(b"previous artifact\n")
        process = subprocess.run(
            [str(cli.BIN), "--icl", str(icl), "--pdl", str(pdl),
             "--top_module", top, "--output", str(output), "--debug"],
            capture_output=True, text=True, timeout=45)
        self.assertNotEqual(process.returncode, 0)
        self.assertIn(diagnostic, process.stdout + process.stderr)
        self.assertIn(str(icl), process.stdout + process.stderr)
        self.assertEqual(output.read_bytes(), b"previous artifact\n")
        return process.stdout + process.stderr

    def test_wide_disjoint_mux_needs_no_complement_expansion(self):
        source = ("Module Chains {DataInPort sel[4095:0]; DataMux m SelectedBy sel {"
                  "4096'b0: 1'b1; 4096'b1" + "x" * 4095 + ": 1'b0;} "
                  "DataOutPort q {Source m;}}")
        self.assertIn(b"iNote loaded", self.replay(source, "iPDLLevel 1\niNote loaded\n"))
        self.reject(source.replace("4096'b1", "4096'bx"), "DataMux priority resource limit")

    def test_sparse_mux_with_more_rows_than_selector_bits(self):
        for mask in ("same", "varying", "prefix", "overlap"):
            rows = []
            for value in range(65):
                unknown = 2 if mask == "varying" and value % 2 else 1
                prefix = "100000x" if mask == "prefix" and value == 64 else f"{value:07b}"
                if mask == "overlap" and value == 1:
                    prefix = "000000x"
                code = prefix + "0" * (57 - unknown) + "x" * unknown
                rows.append(f"64'b{code}: 1'b{value % 2};")
            source = ("Module Chains {DataInPort sel[63:0]; DataMux m SelectedBy sel {" +
                      "".join(rows) + "} DataOutPort q {Source m;}}")
            with self.subTest(mask=mask):
                self.assertIn(b"iNote loaded", self.replay(source, "iPDLLevel 1\niNote loaded\n"))

    def test_disjoint_wildcard_does_not_expand_exact_rows(self):
        rows = "".join(f"64'b{i:064b}: 1'b{i % 2};" for i in range(363))
        for tail in ("0", "x"):
            source = ("Module Chains {DataInPort sel[63:0]; DataMux m SelectedBy sel {" +
                      rows + "64'b1" + tail * 63 + ": 1'b0;} DataOutPort q {Source m;}}")
            with self.subTest(tail=tail):
                self.assertIn(b"iNote loaded", self.replay(source, "iPDLLevel 1\niNote loaded\n"))

    def test_default_row_shadows_wide_sparse_tail(self):
        rows = ["128'b0: 1'b1;", "128'bx: 1'b0;"]
        for value in range(254):
            code = ["x"] * 128
            code[value // 64] = code[64 + value % 64] = "0"
            rows.append("128'b" + "".join(code) + ": 1'b1;")
        for count in (2, 200, 256):
            source = ("Module Chains {DataInPort sel[127:0]; DataMux m SelectedBy sel {" +
                      "".join(rows[:count]) + "} DataOutPort q {Source m;}}")
            with self.subTest(count=count):
                self.assertIn(b"iNote loaded", self.replay(source, "iPDLLevel 1\niNote loaded\n"))
                flat = (self.root / "debug/Chains.icl").read_text()
                self.assertEqual(flat.count("128'b"), count)

    def test_root_default_control_outputs_nonempty_replay(self):
        for kind in ("ToSelectPort", "ToCaptureEnPort", "ToShiftEnPort",
                     "ToUpdateEnPort", "ToTCKPort", "ToResetPort",
                     "ToClockPort"):
            with self.subTest(kind=kind):
                clock = "ClockPort clock; " if kind == "ToClockPort" else ""
                source = MODEL.replace(
                    "  ScanInPort", f"  {clock}{kind} unused;\n  ScanInPort", 1)
                output = self.replay(source, cli.PDL)
                self.assertEqual(output.count(b"iApply"), 3)
                self.assertIn(b"iWrite a", output)

    def test_nested_shift_enable(self):
        source = ("Module Chains {DataInPort d; Instance a Of A {InputPort s=1'b1;}} "
                  "Module A {ShiftEnPort s; Instance b Of B {InputPort x=s;}} "
                  "Module B {ShiftEnPort x; ToShiftEnPort t {Source x;}}")
        self.reject(source, "a.b.t: ToShiftEnPort tied high")
        data = source.replace("ShiftEnPort s", "DataInPort s")
        self.reject(data, "a.b.t: ToShiftEnPort tied high")
        inverted = data.replace("x=s", "x=~s")
        self.reject(inverted.replace("1'b1", "1'b0"), "a.b.t: ToShiftEnPort tied high")
        self.assertIn(b"iNote loaded", self.replay(inverted, "iPDLLevel 1\niNote loaded\n"))
        for bit in ("0", "x"):
            with self.subTest(bit=bit):
                output = self.replay(source.replace("1'b1", "1'b" + bit),
                                     "iPDLLevel 1\niNote loaded\n")
                self.assertIn(b"iNote loaded", output)

    def test_child_default_output_retains_scope(self):
        source = ("Module Defaults {TCKPort tck; "
                  "ToSelectPort out; ToCaptureEnPort capture;}\n" +
                  MODEL.replace("  ScanInPort", "  Instance child Of Defaults "
                                "{InputPort tck = ck;} \n  ScanInPort", 1))
        output = self.replay(source, cli.PDL)
        self.assertEqual(output.count(b"iApply"), 3)

    def test_nonempty_attributes_and_sources_are_retained(self):
        for body in ("Attribute marker;", "Source sel;"):
            source = MODEL.replace("  ScanInPort",
                                   "  ToSelectPort out {" + body +
                                   "}\n  ScanInPort", 1)
            output = self.replay(source, cli.PDL)
            self.assertEqual(output.count(b"iApply"), 3)
            flat = (self.root / "debug/Chains.icl").read_text()
            self.assertIn("marker" if "marker" in body else "Source", flat)

    def test_missing_enum_has_context_for_each_owner(self):
        declarations = (
            "DataInPort bad {RefEnum Missing;}",
            "Alias bad = a {RefEnum Missing;}",
            "ScanRegister bad {ScanInSource si[3]; RefEnum Missing;}",
            "DataRegister bad {RefEnum Missing; ResetValue 0;}",
            "DataInPort bad[3:2] {RefEnum Missing;} DataInPort bad[1:0];",
        )
        for declaration in declarations:
            with self.subTest(declaration=declaration):
                message = self.reject(
                    MODEL.replace("  ScanInPort",
                                  "  " + declaration + "\n  ScanInPort", 1),
                    "Missing")
                self.assertIn("RefEnum", message)
                self.assertIn("bad", message)
                self.assertNotIn("map::at", message)

    def test_scoped_forward_enum_with_parameterized_defaults(self):
        source = """Module Leaf {
 Parameter initial = 4'b0000;
 ScanInPort si;
 ScanRegister r[3:0] {
  ScanInSource si; CaptureSource r; RefEnum E;
  ResetValue closed; DefaultLoadValue closed;
 }
 ScanOutPort so {Source r[0];}
 Enum E {closed = $initial; open = 4'b1111;}
}
Module Chains {
 ScanInPort si[1:0];
 Instance left Of Leaf {InputPort si = si[1];}
 Instance right Of Leaf {InputPort si = si[0]; Parameter initial = 4'b0101;}
 ScanOutPort so[1:0] {Source left.so, right.so;}
}
"""
        output = self.replay(source, """iPDLLevel 1
iReset; iRead left.r 0; iRead right.r 5; iApply -together
iWrite left.r 9; iWrite right.r 6; iApply -together
iRead left.r 9; iRead right.r 6; iApply -together
""")
        self.assertEqual(output.count(b"iApply"), 3)

    def test_existing_wrong_kind_and_width_guards(self):
        for declaration, diagnostic in (
                ("DataInPort E; ScanRegister bad {ScanInSource si[3]; RefEnum E;}",
                 "RefEnum does not name an Enum"),
                ("Enum E {entry = 1'b0;} ScanRegister bad[3:0] "
                 "{ScanInSource si[3]; RefEnum E;}", "enum value width")):
            self.reject(MODEL.replace("  ScanInPort",
                                      "  " + declaration + "\n  ScanInPort", 1),
                        diagnostic)

    def test_corpus_bare_control_roundtrips(self):
        # Native batch audit covers the other eight models beyond ordinary scheduling.
        fixtures = tuple(("ours/to_select_port/" + name + ".icl", "Example")
                         for name in ("bare", "keywords", "range", "range_expression"))
        for name, top in fixtures:
            path = cli.ROOT / "tests/cases" / name
            self.assertTrue(path.is_file(), str(path))
            source = path.read_text().replace("Module " + top, "Module Chains", 1)
            output = self.replay(source, "iPDLLevel 1\niNote {checked corpus default}\n")
            self.assertIn(b"checked corpus default", output)

    def test_corpus_missing_enum_errors_are_named(self):
        for name, top in (
                ("ours/alias/all_items.icl", "M"),
                ("ours/data_in_port/enum.icl", "Example"),
                ("ours/scan_register/ref_enum.icl", "M"),
                ("pass/ours/instrument_with_refenum.icl", "Instrument")):
            source = (cli.ROOT / "tests/cases" / name).read_text()
            message = self.reject(source, "RefEnum", top)
            self.assertNotIn("map::at", message)


if __name__ == "__main__":
    unittest.main()
