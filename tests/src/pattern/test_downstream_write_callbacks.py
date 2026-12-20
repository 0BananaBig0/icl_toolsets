#!/usr/bin/env python3
"""Transparent downstream writes invoke callback prerequisites before native work."""
import json
from pathlib import Path
import subprocess
import unittest

import test_simultaneous_scan_chains as cli
import test_modeled_readback as observations
import test_mixed_callback_groups as groups
import test_callback_execution as callbacks

MODEL = """Module Chains {
 DataInPort en; DataInPort p[3:0]; DataOutPort endpoint[3:0] {Source p;}
 DataInPort spare[3:0]; DataOutPort spare_out[3:0] {Source spare;}
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister dest[3:0] {WriteDataSource value; WriteEnSource en;}
 DataRegister other[3:0] {WriteDataSource value; WriteEnSource en;}
 DataOutPort q[3:0] {Source dest;}
 Alias inverse[3:0] = ~dest;
}"""
PROCS = """iPDLLevel 1
iProcsForModule Chains
set ::calls 0
iProc store {data reg} {
 incr ::calls; iNote "$reg=$data"; iWrite en 0; iWrite p $data
}
"""


class DownstreamWriteCallbacks(unittest.TestCase):
    setUp = cli.SimultaneousChains.setUp
    run_tool = observations.ModeledReadback.run_tool
    replay = cli.SimultaneousChains.replay
    notes = groups.MixedCallbackGroups.notes

    def generation_replay(self, body, source=MODEL, second=""):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(source)
        pdl.write_text(PROCS + body)
        extra = ()
        if second:
            other = self.root / "second.pdl"
            other.write_text(second)
            extra = ("--pdl", str(other))
        original = self.run_tool(icl, pdl, modeled=False, extra=extra)
        self.assertEqual(original, self.run_tool(
            self.root / "debug/Chains.icl", pdl, "flat/result.pdl",
            modeled=False, extra=extra))
        self.assertEqual(original, self.run_tool(
            icl, self.root / "result.pdl", "generated/result.pdl", modeled=False))
        return original

    def rejected(self, body, diagnostic, source=MODEL, modeled=False, extra=()):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(source)
        pdl.write_text(PROCS + body)
        artifacts = [self.root / "result.pdl", self.root / "debug/Chains.icl"]
        for artifact in artifacts:
            artifact.parent.mkdir(parents=True, exist_ok=True)
            artifact.write_bytes(b"retained")
        message = self.run_tool(icl, pdl, ok=False, modeled=modeled, extra=extra)
        self.assertIn(diagnostic, message)
        for artifact in artifacts:
            self.assertEqual(artifact.read_bytes(), b"retained")
        return message

    def reset_replay(self, source, text, definitions=(), second=""):
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(source)
        pdl.write_text(text)
        extra = ()
        if second:
            other = self.root / "second.pdl"
            other.write_text(second)
            extra = ("--pdl", str(other))
        output = self.run_tool(
            icl, pdl, modeled=False,
            extra=(*extra, "--only_release_local_reset", str(self.root / "reset.pdl")))
        rewritten = (self.root / "reset.pdl").read_text()
        for definition in definitions:
            self.assertIn(definition, rewritten)
        self.assertEqual(output, self.run_tool(
            self.root / "debug/Chains.icl", pdl, "flat/result.pdl",
            modeled=False,
            extra=(*extra, "--only_release_local_reset", str(self.root / "flat/reset.pdl"))))
        self.assertEqual(output, self.run_tool(
            icl, self.root / "result.pdl", "generated/result.pdl", modeled=False))
        # Rewritten source already includes the second file.
        self.assertEqual(output, self.run_tool(
            icl, self.root / "reset.pdl", "rewritten/result.pdl", modeled=False))
        return output, rewritten

    def test_nested_prerequisites_keep_outer_pending_writes(self):
        source = MODEL.replace("DataInPort en;", "DataInPort go; DataInPort en;").replace(
            " Alias inverse", """ DataRegister peer[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister remote[3:0] {WriteDataSource peer; WriteEnSource go;}
 Alias inverse""")
        body = """iProc store {data reg} {
 incr ::calls
 if {$reg eq "value"} {iWrite remote 6; iApply}
 iNote "$reg=$data"; iWrite en 0; iWrite go 0; iWrite p $data
}
iWrite spare 0; iWrite dest 9; iApply
if {$::calls != 2} {error count}
"""
        output = self.generation_replay(body, source)
        self.assertEqual(self.notes(output), [b"peer=0b0110", b"value=0b1001"])
        same_target = body.replace("iWrite remote 6; iApply",
                                   "iState value $data; iWrite remote 6; iWrite dest $data; iApply")
        self.assertEqual(self.notes(self.generation_replay(same_target, source)),
                         [b"peer=0b0110", b"value=0b1001"])

    def test_held_destinations_need_no_callback(self):
        for body in ["iState dest 9; iWrite dest 9; iApply",
                     "iState dest 3; iState other 9; iWrite dest 3; iWrite other 9; iApply"]:
            with self.subTest(body=body):
                output = self.generation_replay(body + "; if {$::calls} {error count}")
                self.assertEqual(self.notes(output), [])
        unbound = MODEL.replace("Chains store <D> <R>", "Chains missing <D> <R>")
        self.assertEqual(self.notes(self.generation_replay(
            "iState dest 9; iWrite dest 9; iApply", unbound)), [])
        output = self.generation_replay("iState dest 3; iWrite dest 9; iApply")
        self.assertEqual(self.notes(output), [b"value=0b1001"])

    def test_zero_invocation_groups_preserve_native_options(self):
        for body in [
                "iWrite value 9; iApply; iWrite dest 9; iApply -together",
                "iState value 9; iState dest 9; iWrite dest 0bxxxx; iApply -together",
                "iWrite value 9; iApply; iProc access {} {iWrite dest 9; iApply}; "
                "iMerge -begin; iCall access; iMerge -end"]:
            with self.subTest(body=body):
                self.generation_replay(body)
        source = MODEL.replace(" Alias inverse", " Alias pair[7:0] = dest,other {AccessTogether;} Alias inverse")
        output = self.generation_replay(
            "iState value 9; iState dest 9; iState other 9; iWrite pair 0x99; iApply -together", source)
        self.assertEqual(self.notes(output), [])
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(MODEL)
        pdl.write_text(PROCS + "iState value 9; iState dest 9; iWrite dest 0bxxxx; iApply -together")
        self.run_tool(icl, pdl, modeled=True)

    def test_inferred_order_uses_effective_operand_positions(self):
        source = MODEL.replace("DataInPort en;", "DataInPort go; DataInPort en;").replace(
            " Alias inverse", """ DataRegister peer[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister remote[3:0] {WriteDataSource peer; WriteEnSource go;}
 Alias reverse[7:0] = remote,dest;
 Alias inverse""")
        proc = "iProc store {data reg} {incr ::calls; iNote \"$reg=$data\"; iWrite en 0; iWrite go 0; iWrite p $data}; "
        for writes in ["iWrite reverse 0x69", "iWrite value 3; iWrite remote 6; iWrite value 9; iWrite dest 9"]:
            with self.subTest(writes=writes):
                output = self.generation_replay(proc + writes + "; iApply", source)
                self.assertEqual(self.notes(output), [b"peer=0b0110", b"value=0b1001"])

    def test_direct_and_forwarded_paths(self):
        output = self.generation_replay(
            "iWrite dest 9; iApply; if {$::calls != 1} {error count}")
        self.assertEqual(self.notes(output), [b"value=0b1001"])
        self.assertIn(b"iWrite p 0b1001", output)
        self.assertIn(b"iState value 0b1001", output)
        self.assertLess(output.index(b"iWrite p 0b1001"),
                        output.rindex(b"iWrite en 0b1"))
        forwarded = MODEL.replace("Module Chains {", """Module Leaf {
 DataInPort data[3:0]; DataInPort enable;
 DataRegister dest[3:0] {WriteDataSource data; WriteEnSource enable;}
}
Module Chains {""").replace(" Alias inverse", """
 Instance child Of Leaf {InputPort data = value; InputPort enable = en;}
 Alias inverse""")
        result = self.generation_replay(
            "iWrite child.dest 9; iApply; if {$::calls != 1} {error count}",
            forwarded)
        self.assertEqual(self.notes(result), [b"value=0b1001"])
        segmented = forwarded.replace(
            "DataInPort data[3:0];",
            "DataInPort data[0:1]; DataInPort data[2:3];")
        result = self.generation_replay(
            "iWrite child.dest 5; iApply; if {$::calls != 1} {error count}",
            segmented)
        self.assertEqual(self.notes(result), [b"value=0b0101"])

    def test_fixed_data_mux_invokes_selected_downstream_callback(self):
        body = "iReset; iWrite dest 9; iWrite other 9; iApply; if {$::calls != 1} {error count}"
        for select, codes, arm, expected in (
                ("1'b1", ("1'b0", "1'b1"), "value", b"value=0b1001"),
                ("2'b10", ("2'b0x", "2'b1x"), "~value", b"value=0b0110")):
            with self.subTest(select=select, arm=arm):
                model = MODEL.replace("WriteDataSource value;", "WriteDataSource selected;")
                mux = (f" DataMux selected[3:0] SelectedBy {select} "
                       f"{{{codes[0]}: 4'b0000; {codes[1]}: {arm};}}")
                model = model.replace(" DataRegister dest", mux + "\n DataRegister dest", 1)
                output = self.generation_replay(body, model)
                self.assertEqual(self.notes(output), [expected])

                icl, pdl = self.root / "source.icl", self.root / "observed.pdl"
                pdl.write_text(PROCS + body + """
iRead endpoint 0bxxxx; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
""")
                modeled = self.run_tool(icl, pdl, "observed/result.pdl")
                self.assertEqual(self.notes(modeled), [
                    expected, b"{endpoint=" + expected.split(b"=", 1)[1] + b" status=0}"])
                self.assertEqual(modeled, self.run_tool(
                    self.root / "observed/debug/Chains.icl", pdl, "observed-flat/result.pdl"))

    def test_wired_data_mux_selector_preserves_callback_and_observation(self):
        model = """Module Tied {
 DataInPort mode[0:1]; DataInPort data[3:0]; DataInPort enable;
 Alias select[1:0] = ~mode[1],mode[0];
 DataMux selected[3:0] SelectedBy select {
  2'b00: 4'b0000;
  2'b11: data;
 }
 DataRegister dest[3:0] {WriteDataSource selected; WriteEnSource enable;}
}
Module Bridge {
 DataInPort mode[0:1]; DataInPort data[3:0]; DataInPort enable;
 Instance leaf Of Tied {
  InputPort mode = mode; InputPort data = data; InputPort enable = enable;
 }
}
""" + MODEL.replace(" Alias inverse", """ Instance wired Of Bridge {
  InputPort mode = 2'b10; InputPort data = value; InputPort enable = en;
 }
 Alias inverse""")
        sequence = "iWrite wired.leaf.dest 9; iApply"
        body = PROCS + "iReset; " + sequence + """
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 0bxxxx; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        pdl.write_text(body)
        observed = self.run_tool(icl, pdl)
        self.assertEqual(self.notes(observed), [
            b"value=0b1001", b"{endpoint=0b1001 status=0}"])
        flat, generated = (self.root / "debug/Chains.icl",
                           self.root / "result.pdl")
        self.assertEqual(observed, self.run_tool(flat, pdl, "flat/result.pdl"))
        self.assertEqual(observed, self.run_tool(icl, generated, "generated/result.pdl"))
        self.assertEqual(observed, self.run_tool(flat, generated, "flat-generated/result.pdl"))
        direct = self.root / "direct.pdl"
        direct.write_text(body.replace(sequence, "iWrite value 9; " + sequence))
        self.assertEqual(observed, self.run_tool(icl, direct, "direct/result.pdl"))

        repeated = model.replace("~mode[1],mode[0]", "mode[0],~mode[0]").replace(
            "2'b11: data;", "2'b10: data;")
        icl.write_text(repeated)
        self.assertEqual(observed, self.run_tool(icl, pdl, "repeated/result.pdl"))

        rejected = ("iProc store {data reg} {error {unexpected callback}}; iReset; "
                    + sequence + "; iRead endpoint; iApply")
        for tie in ("2'b1x", "choose"):
            with self.subTest(tie=tie):
                source = model.replace("InputPort mode = 2'b10", f"InputPort mode = {tie}")
                if tie == "choose":
                    source = source.replace(
                        "Module Chains {", "Module Chains { DataInPort choose[0:1];")
                self.rejected(rejected, "cannot justify primary-input write requirements",
                              source, modeled=True)

    def test_data_mux_selector_follows_ungated_child_outputs(self):
        # IEEE 1687-2014 6.4.6.7 connects Source to an ungated DataOutPort.
        model = """Module Link {
 DataInPort mode[0:1];
 DataOutPort pins[0:1] {Source mode;}
}
Module Forward {
 DataInPort mode[0:1];
 Instance link Of Link {InputPort mode = mode;}
 DataOutPort select[1:0] {Source ~link.pins[1],link.pins[0];}
}
"""
        mux = """ Instance wired Of Forward {InputPort mode = 2'b10;}
 DataMux selected[3:0] SelectedBy wired.select {
  2'b00: 4'b0000;
  2'b11: value;
 }
"""
        model += MODEL.replace("WriteDataSource value;", "WriteDataSource selected;", 1).replace(
            " DataRegister dest", mux + " DataRegister dest", 1)
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        body = """iReset; iWrite dest 9; iApply
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 9; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        pdl.write_text(PROCS + body)
        observed = self.run_tool(icl, pdl)
        self.assertEqual(self.notes(observed), [
            b"value=0b1001", b"{endpoint=0b1001 status=0}"])
        flat, generated = self.root / "debug/Chains.icl", self.root / "result.pdl"
        for source, program, label in (
                (flat, pdl, "flat"), (icl, generated, "generated"),
                (flat, generated, "flat-generated")):
            self.assertEqual(observed, self.run_tool(source, program, f"{label}/result.pdl"))
        literal = self.root / "literal.icl"
        literal.write_text(model.replace("SelectedBy wired.select", "SelectedBy 2'b11"))
        self.assertEqual(observed, self.run_tool(literal, pdl, "literal/result.pdl"))

        disabled = model.replace("{Source mode;}", "{Source mode; Enable 1'b0;}")
        variable = model.replace("Module Chains {", "Module Chains { DataInPort live[0:1];")
        variable = variable.replace("InputPort mode = 2'b10", "InputPort mode = live")
        for label, source in (("disabled", disabled), ("variable", variable)):
            with self.subTest(selector=label):
                message = self.rejected("""iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply
""", "iWrite dest 0b1001", source, modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_data_mux_selector_follows_fixed_logic(self):
        # IEEE 1687-2014 6.4.10 and 6.4.12 permit LogicSignal mux selectors.
        decode = """Module Decode {
 DataInPort strap[0:3];
 LogicSignal either { strap[0] || strap[1]; }
 LogicSignal inside { either && strap[2]; }
 LogicSignal selected { EXPR; }
 DataOutPort mode {Source selected;}
}
"""
        mux = """ Instance decode Of Decode {InputPort strap = 4'b1010;}
 DataMux selected[3:0] SelectedBy decode.mode {
  1'bOTHER: 4'b0000;
  1'bACTIVE: value;
 }
 DataMux inverse_selected[3:0] SelectedBy ~decode.mode {
  1'bACTIVE: 4'b0000;
  1'bOTHER: value;
 }
"""
        model = decode + MODEL.replace("WriteDataSource value;", "WriteDataSource selected;", 1)
        model = model.replace("Module Chains {", "Module Chains { DataInPort live[0:3];")
        model = model.replace(" DataRegister dest", mux + " DataRegister dest", 1)
        model = model.replace("DataRegister other[3:0] {WriteDataSource value;",
                              "DataRegister other[3:0] {WriteDataSource inverse_selected;")
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        literal = self.root / "literal.icl"
        body = """iReset; iWrite dest 9; iWrite other 9; iApply
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 9; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        update_live = PROCS.replace("iWrite p $data", "iWrite p $data; iWrite live 15")
        for expression, active, tie in (
                ("strap[0]", 1, "4'b1010"),
                ("!strap[0]", 0, "4'b1010"),
                ("!strap[1]", 1, "4'b1010"),
                ("1'b1", 1, "4'b1010"),
                ("strap[0] && strap[2]", 1, "4'b1010"),
                ("strap[0] && strap[3]", 0, "4'b1010"),
                ("strap[1] || strap[3]", 0, "4'b1010"),
                ("strap == 4'b10xx", 1, "4'b1010"),
                ("either && inside", 1, "4'b1010"),
                ("!either || !inside", 0, "4'b1010"),
                ("strap[0] && strap[2]", 0, "1'b0,live[1:3]"),
                ("strap[0] || strap[2]", 1, "live[0:1],1'b1,live[3]"),
                ("either && inside", 1, "1'b1,live[1],1'b1,live[3]"),
                ("strap == 4'b100x", 0, "live[0:1],1'b1,live[3]"),
                ("strap == 4'bx0xx", 1, "live[0],1'b0,live[2:3]")):
            with self.subTest(expression=expression):
                pdl.write_text((update_live if "live" in tie else PROCS) + body)
                case = model.replace("EXPR", expression).replace("OTHER", str(1 - active))
                case = case.replace("ACTIVE", str(active))
                case = case.replace("InputPort strap = 4'b1010", f"InputPort strap = {tie}")
                control = case.replace("SelectedBy decode.mode", f"SelectedBy 1'b{active}")
                control = control.replace("SelectedBy ~decode.mode", f"SelectedBy 1'b{1 - active}")
                literal.write_text(control)
                expected = self.run_tool(literal, pdl, "literal/result.pdl")
                self.assertEqual(self.notes(expected), [
                    b"value=0b1001", b"{endpoint=0b1001 status=0}"])
                icl.write_text(case)
                self.assertEqual(expected, self.run_tool(icl, pdl))
                flat, generated = self.root / "debug/Chains.icl", self.root / "result.pdl"
                for source, program, label in (
                        (flat, pdl, "flat"), (icl, generated, "generated"),
                        (flat, generated, "flat-generated")):
                    self.assertEqual(expected, self.run_tool(source, program, f"{label}/result.pdl"))

        fixed = model.replace("EXPR", "!strap[0]").replace("OTHER", "1").replace("ACTIVE", "0")
        variable = fixed.replace("InputPort strap = 4'b1010", "InputPort strap = live")
        gated = fixed.replace("{Source selected;}", "{Source selected; Enable 1'b0;}")
        combined = variable.replace("!strap[0]", "strap[0] && strap[2]")
        partly_fixed = combined.replace("InputPort strap = live",
                                         "InputPort strap = 1'b1,live[1:3]")
        comparison = partly_fixed.replace("strap[0] && strap[2]", "strap == 4'b10xx")
        gated_operand = model.replace("EXPR", "strap[0] && strap[2]")
        gated_operand = gated_operand.replace("OTHER", "0").replace("ACTIVE", "1")
        gated_operand = gated_operand.replace(" DataOutPort mode",
            " DataOutPort guarded {Source strap[0]; Enable 1'b0;}\n"
            " DataOutPort tied {Source strap[2];}\n DataOutPort mode")
        gated_operand = gated_operand.replace(" DataMux selected[3:0] SelectedBy decode.mode",
            " LogicSignal unproven { decode.guarded && decode.tied; }\n"
            " DataMux selected[3:0] SelectedBy unproven")
        for label, source in (("variable", variable), ("gated", gated),
                              ("combined", combined), ("partly fixed", partly_fixed),
                              ("live comparison", comparison),
                              ("gated operand", gated_operand)):
            with self.subTest(selector=label):
                message = self.rejected("""iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply
""", "iWrite dest 0b1001", source, modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_data_mux_ignores_unresolved_bits_in_one_covering_row(self):
        model = MODEL.replace("WriteDataSource value;", "WriteDataSource selected;")
        mux = """ DataInPort choose;
 DataMux selected[3:0] SelectedBy 1'b1,choose {
  2'b0x: 4'b0000;
  2'b1x: value;
 }
"""
        model = model.replace(" DataRegister dest", mux + " DataRegister dest", 1)
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        body = """iWrite dest 9; iApply
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 9; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        for label, setup in (("unknown", ""),
                             ("low", "iWrite choose 0; iApply\n"),
                             ("high", "iWrite choose 1; iApply\n")):
            with self.subTest(selector=label):
                pdl.write_text(PROCS + "iReset\n" + setup + body)
                observed = self.run_tool(icl, pdl, f"{label}/result.pdl")
                self.assertEqual(self.notes(observed), [
                    b"value=0b1001", b"{endpoint=0b1001 status=0}"])
                base = self.root / label
                flat, generated = base / "debug/Chains.icl", base / "result.pdl"
                self.assertEqual(observed, self.run_tool(
                    flat, pdl, f"{label}/flat/result.pdl"))
                self.assertEqual(observed, self.run_tool(
                    icl, generated, f"{label}/generated/result.pdl"))
                self.assertEqual(observed, self.run_tool(
                    flat, generated, f"{label}/flat-generated/result.pdl"))

        flip = PROCS.replace("iWrite p $data", "iWrite p $data; iWrite choose 1")
        pdl.write_text(flip + "iReset; iWrite choose 0; iApply\n" + body)
        observed = self.run_tool(icl, pdl, "changed/result.pdl")
        self.assertIn(b"iWrite choose 0b1", observed)
        self.assertEqual(self.notes(observed), [
            b"value=0b1001", b"{endpoint=0b1001 status=0}"])

        rejected = """iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply; iRead endpoint 9; iApply
"""
        shadowed = model.replace("2'b1x: value;", "2'b1x: value; 2'b11: 4'b1111;")
        self.assertEqual(self.notes(self.generation_replay("iWrite dest 9; iApply", shadowed))[0],
                         b"value=0b1001")
        for row in ("2'b10: value;", "2'b11: 4'b1111; 2'b1x: value;"):
            with self.subTest(row=row):
                message = self.rejected(rejected, "iWrite dest 0b1001",
                                        model.replace("2'b1x: value;", row), modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_data_mux_combines_codes_in_one_callback_row(self):
        model = MODEL.replace("WriteDataSource value;", "WriteDataSource selected;")
        row = "3'b10x | 3'b1x0 | 3'b111: value;"
        mux = f""" DataInPort choose[1:0];
 DataMux selected[3:0] SelectedBy 1'b1,choose {{
  3'b0xx: 4'b0000;
  {row}
 }}
"""
        model = model.replace(" DataRegister dest", mux + " DataRegister dest", 1)
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        body = """iWrite dest 9; iApply
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 9; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        pdl.write_text(PROCS + "iReset\n" + body)
        observed = self.run_tool(icl, pdl)
        expected = [b"value=0b1001", b"{endpoint=0b1001 status=0}"]
        self.assertEqual(self.notes(observed), expected)
        flat, generated = self.root / "debug/Chains.icl", self.root / "result.pdl"
        for source, program, label in (
                (flat, pdl, "flat"), (icl, generated, "generated"),
                (flat, generated, "flat-generated")):
            with self.subTest(replay=label):
                self.assertEqual(observed, self.run_tool(
                    source, program, f"{label}/result.pdl"))

        flip = PROCS.replace("iWrite p $data", "iWrite p $data; iWrite choose 3")
        pdl.write_text(flip + "iReset; iWrite choose 0; iApply\n" + body)
        observed = self.run_tool(icl, pdl, "changed/result.pdl")
        self.assertIn(b"iWrite choose 0b11", observed)
        self.assertEqual(self.notes(observed), expected)

        rejected = """iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply; iRead endpoint 9; iApply
"""
        shadowed = model.replace(row, row + " 3'b101: 4'b1111;")
        self.assertEqual(self.notes(self.generation_replay("iWrite dest 9; iApply", shadowed))[0],
                         b"value=0b1001")
        for invalid in (row.replace(" | 3'b111", ""),
                        "3'b101: 4'b1111; " + row):
            with self.subTest(row=invalid):
                message = self.rejected(rejected, "iWrite dest 0b1001",
                                        model.replace(row, invalid), modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_data_mux_combines_rows_with_identical_callback_sources(self):
        model = MODEL.replace("WriteDataSource value;", "WriteDataSource selected;")
        last = "3'b111: value;"
        mux = f""" DataInPort choose[1:0];
 DataMux selected[3:0] SelectedBy 1'b1,choose {{
  3'b10x: value;
  3'b0xx: 4'b0000;
  3'b1x0: value;
  {last}
 }}
"""
        model = model.replace(" DataRegister dest", mux + " DataRegister dest", 1)
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        body = """iWrite dest 9; iApply
if {$::calls != 1} {error {expected one callback}}
iRead endpoint 9; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        pdl.write_text(PROCS + "iReset\n" + body)
        observed = self.run_tool(icl, pdl)
        expected = [b"value=0b1001", b"{endpoint=0b1001 status=0}"]
        self.assertEqual(self.notes(observed), expected)
        flat, generated = self.root / "debug/Chains.icl", self.root / "result.pdl"
        for source, program, label in (
                (flat, pdl, "flat"), (icl, generated, "generated"),
                (flat, generated, "flat-generated")):
            with self.subTest(replay=label):
                self.assertEqual(observed, self.run_tool(
                    source, program, f"{label}/result.pdl"))

        flip = PROCS.replace("iWrite p $data", "iWrite p $data; iWrite choose 3")
        pdl.write_text(flip + "iReset; iWrite choose 0; iApply\n" + body)
        observed = self.run_tool(icl, pdl, "changed/result.pdl")
        self.assertIn(b"iWrite choose 0b11", observed)
        self.assertEqual(self.notes(observed), expected)

        rejected = """iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply; iRead endpoint 9; iApply
"""
        for invalid in ("", "3'b111: ~value;", "3'b111: value[0:3];"):
            with self.subTest(row=invalid):
                message = self.rejected(rejected, "iWrite dest 0b1001",
                                        model.replace(last, invalid), modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_data_mux_routes_only_the_bits_shared_by_compatible_rows(self):
        model = """Module Chains {
 DataInPort en; DataInPort p[3:0]; DataOutPort endpoint[3:0] {Source p;}
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;}
 DataInPort choose[1:0];
 DataMux selected[3:0] SelectedBy 1'b1,choose {
  3'b10x: value[3:2], 2'b00;
  3'b0xx: 4'b0000;
  3'b1x0: value[3:2], 2'b11;
  3'b111: value[3:2], 2'b11;
 }
 DataRegister dest[3:0] {WriteDataSource selected; WriteEnSource en;}
}
"""
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        observation = """if {$::calls != 1} {error {expected one callback}}
iRead endpoint 0b10xx; iApply
iNote "endpoint=[iGetReadData endpoint -bin] status=[iGetStatus]"
"""
        initial = "iReset; iWrite p 1; iApply\n"
        expected = [b"value=0b10xx", b"{endpoint=0b1001 status=0}"]
        projected = model.replace("dest[3:0] {WriteDataSource selected;",
                                  "dest[1:0] {WriteDataSource selected[3:2];")
        before_apply = """if {[iGetReadData endpoint -bin] ne "0b0001"} {error {prior endpoint changed}}
iApply
"""
        for label, source, write in (("slice", model, "dest[3:2] 2"),
                                     ("mask", model, "dest 0b10xx"),
                                     ("overwritten-mask", model,
                                      "dest 0b01xx; iWrite dest 0b10xx"),
                                     ("projected", projected, "dest 2")):
            with self.subTest(route=label):
                icl.write_text(source)
                pdl.write_text(PROCS + initial + "iRead endpoint 1; iApply\n" +
                               f"iWrite {write}\n" + before_apply + observation)
                observed = self.run_tool(icl, pdl, f"{label}/result.pdl")
                if label in {"mask", "overwritten-mask"}:
                    self.assertEqual(observed, (self.root / "slice/result.pdl").read_bytes())
                self.assertEqual(self.notes(observed), expected)
                base = self.root / label
                flat, generated = base / "debug/Chains.icl", base / "result.pdl"
                for source, program, mode in ((flat, pdl, "flat"),
                                              (icl, generated, "generated"),
                                              (flat, generated, "flat-generated")):
                    self.assertEqual(observed, self.run_tool(
                        source, program, f"{label}/{mode}/result.pdl"))

        flip = PROCS.replace("iWrite p $data", "iWrite p $data; iWrite choose 3")
        icl.write_text(model)
        pdl.write_text(flip + initial + "iWrite choose 0; iApply\n"
                       "iWrite dest[3:2] 2; iApply\n" + observation)
        observed = self.run_tool(icl, pdl, "changed/result.pdl")
        self.assertIn(b"iWrite choose 0b11", observed)
        self.assertEqual(self.notes(observed), expected)

        no_call = "iProc store {data reg} {error {unexpected callback}}\niReset\n"
        for row, write, diagnostic in (
                ("", "dest[3:2] 2", "iWrite dest[3:2] 0b10"),
                ("3'b111: ~value[3:2], 2'b11;", "dest[3:2] 2", "iWrite dest[3:2] 0b10"),
                ("3'b111: value[3:2], 2'b11;", "dest[1:0] 1", "iWrite dest[1:0] 0b01")):
            with self.subTest(row=row, write=write):
                source = model.replace("3'b111: value[3:2], 2'b11;", row)
                message = self.rejected(no_call + f"iWrite {write}; iApply\n",
                                        diagnostic, source, modeled=True)
                self.assertNotIn("unexpected callback", message)

    def test_masked_callback_write_preserves_independent_fill(self):
        model = MODEL.replace(
            "dest[3:0] {WriteDataSource value;",
            "dest[3:0] {WriteDataSource value[3:2], 2'b01;")
        model = model.replace(" DataRegister other[3:0] {WriteDataSource value; WriteEnSource en;}\n", "")
        model = model.replace(" Alias inverse", " Alias request[7:0] = dest,spare;\n Alias inverse")
        body = """iReset; iState spare 5; iState dest 0bxx01
iWrite request 0b10xxxxxx; iApply
if {$::calls != 1} {error {expected one callback}}
"""
        output = self.generation_replay(body, model)
        self.assertEqual(self.notes(output), [b"value=0b10xx"])
        self.assertIn(b"iWrite spare 0b0101", output)
        sliced = body.replace("iWrite request 0b10xxxxxx",
                              "iWrite spare 0bxxxx; iWrite dest[3:2] 2")
        self.assertEqual(output, self.generation_replay(sliced, model))

    def test_masked_fill_survives_without_an_inferred_callback(self):
        model = """Module Chains {
 DataInPort en; DataInPort p; DataOutPort q {Source p;}
 DataRegister value {WriteCallBack Chains store <D>;}
 DataRegister other {WriteCallBack Chains observe <D>;}
 DataRegister dest[1:0] {WriteDataSource value,p; WriteEnSource en;}
 Alias duplicate[2:0] = dest[1],dest[1],dest[0];
}
"""
        program = """iProc store {d} {error {unexpected value callback}}
iProc observe {d} {
 iRead q 0bx; iApply
 iNote "inside=[iGetReadData q -bin]"
 iReset
}
iReset; iState en 0; iState p 1; iState value 1
"""
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        for label, write in (
                ("held", "iState dest 0b1x; iWrite dest 0b1x"),
                ("superseded", "iState dest 0b1x; iWrite dest 0b1x; iWrite dest[1] 0bx"),
                ("duplicate", "iState dest 0b1x; iWrite duplicate 0b1xx")):
            with self.subTest(mode=label):
                pdl.write_text(PROCS + program + write + "; iWrite other 1; iApply\n")
                observed = self.run_tool(icl, pdl, f"{label}/result.pdl")
                self.assertEqual(self.notes(observed), [b"inside=0b0"])
                self.assertIn(b"iWrite p 0b0", observed)

    def test_masked_fill_survives_an_explicit_callback_apply_and_reset(self):
        model = """Module Chains {
 DataInPort en; DataInPort p; DataOutPort q {Source p;}
 DataRegister value {WriteCallBack Chains store <D>;}
 DataRegister dest[1:0] {WriteDataSource value,p; WriteEnSource en;}
}
"""
        program = """iProc store {d} {
 iRead q 0bx; iApply
 iNote "store=$d inside=[iGetReadData q -bin]"
 iReset
}
iReset; iState en 0; iState p 1; iState dest 0b1x; iState value 1
iWrite dest 0b0x; iApply
"""
        icl, pdl = self.root / "source.icl", self.root / "source.pdl"
        icl.write_text(model)
        pdl.write_text(PROCS + program)
        observed = self.run_tool(icl, pdl)
        self.assertEqual(self.notes(observed), [b"{store=0b0 inside=0b0}"])
        self.assertIn(b"iWrite p 0b0", observed)

    def test_data_mux_rejects_differing_or_incomplete_callback_routes(self):
        model = MODEL.replace("WriteDataSource value;", "WriteDataSource selected;")
        shadowed = model.replace(" DataRegister dest", """ DataMux selected[3:0] SelectedBy 1'b1 {
   1'bx: value; 1'b1: 4'b1111;
 }
 DataRegister dest""", 1)
        self.assertEqual(self.notes(self.generation_replay("iWrite dest 9; iApply", shadowed))[0],
                         b"value=0b1001")
        for prelude, selector, rows in (
                ("", "1'b1", "1'b1: 4'b1111; 1'bx: value;"),
                (" DataInPort choose;", "choose", "1'b0: 4'b0000; 1'b1: value;")):
            with self.subTest(selector=selector, rows=rows):
                mux = prelude + f" DataMux selected[3:0] SelectedBy {selector} {{{rows}}}"
                source = model.replace(" DataRegister dest", mux + "\n DataRegister dest", 1)
                self.rejected("""iProc store {data reg} {error {unexpected callback}}
iReset; iWrite dest 9; iApply
""", "cannot justify primary-input write requirements", source)
        source = model.replace(" DataRegister dest", """ DataMux selected[3:0] SelectedBy 1'b0 {
   1'b0: 4'b0101; 1'b1: value;
 }
 DataRegister dest""", 1)
        output = self.generation_replay(
            "iReset; iWrite dest 5; iApply; if {$::calls != 0} {error count}", source)
        self.assertEqual(self.notes(output), [])

    def test_sparse_inverted_segments(self):
        for declaration in (
                "DataRegister sparse[1:0] {WriteDataSource value[3],value[1]; WriteEnSource en;}",
                "DataRegister sparse[0:1] {WriteDataSource value[3],value[1]; WriteEnSource en;}"):
            source = ("Module Chains {DataInPort en; DataInPort p[3:0]; "
                      "DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;} "
                      + declaration + "}")
            result = self.generation_replay("iWrite sparse 2; iApply", source)
            self.assertEqual(self.notes(result), [b"value=0b1x0x"])
        result = self.generation_replay("iWrite inverse 6; iApply")
        self.assertEqual(self.notes(result), [b"value=0b1001"])
        source = """Module Chains {
 DataInPort en; DataInPort p[3:0];
 DataRegister value[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister tiny {WriteDataSource value[0]; WriteEnSource en;}
 Alias duplicate[1:0] = tiny,~tiny;
}"""
        result = self.generation_replay("iWrite duplicate 0; iApply", source)
        self.assertEqual(self.notes(result), [b"value=0bxxx1"])

    def test_effective_masks_and_no_care(self):
        output = self.generation_replay(
            "iWrite dest 3; iWrite dest 9; iApply; "
            "if {$::calls != 1} {error superseded}")
        self.assertEqual(self.notes(output), [b"value=0b1001"])
        output = self.generation_replay(
            "iState value 0; iState dest 0; iWrite dest 0bxxxx; iApply; "
            "if {$::calls != 0} {error no_care}; "
            "iWrite dest 9; iReset; if {$::calls != 0} {error canceled}")
        self.assertEqual(self.notes(output), [])

    def test_multiple_targets_and_explicit_requests(self):
        for body in ("iWrite dest 9; iWrite other 9",
                     "iWrite value 9; iWrite dest 9",
                     "iWrite dest 9; iWrite value 9"):
            output = self.generation_replay(
                body + "; iApply; if {$::calls != 1} {error duplicate}")
            self.assertEqual(self.notes(output), [b"value=0b1001"])
        output = self.generation_replay(
            "iWrite value 9; iApply; iWrite dest 9; iApply; "
            "if {$::calls != 1} {error unexpected_extra_callback}")
        self.assertEqual(self.notes(output), [b"value=0b1001"])
        output = self.generation_replay(
            "iWrite value 9; iApply; iWrite dest 9; iApply; "
            "iWrite dest 6; iApply; if {$::calls != 2} {error changed_count}")
        self.assertEqual(self.notes(output), [b"value=0b1001", b"value=0b0110"])
        output = self.generation_replay(
            "iWrite value 9; iApply; iState dest 9; "
            "iWrite dest 0bxxxx; iWrite value 9; iApply; "
            "if {$::calls != 2} {error skipped_explicit_callback}")
        self.assertEqual(self.notes(output), [b"value=0b1001", b"value=0b1001"])
        output = self.generation_replay(
            "iState value 9; iWrite dest 9; iApply; "
            "if {$::calls != 0} {error assumed_callback}")
        self.assertEqual(self.notes(output), [])
        self.rejected("iWrite dest 3; iWrite other 9; iApply", "callback")
        self.rejected("iWrite dest 3; iWrite value 9; iApply", "callback")

    def test_body_apply_and_reset(self):
        output = self.generation_replay("""
iProc store {data reg} {
 incr ::calls; iWrite en 0; iWrite p $data; iApply; iNote $data
}
iWrite dest 9; iApply; if {$::calls != 1} {error duplicate}
""")
        self.assertEqual(self.notes(output), [b"0b1001"])
        output = self.generation_replay("""
iProc store {data reg} {incr ::calls; iReset; iWrite en 0; iWrite p $data}
iWrite dest 9; iApply; if {$::calls != 1} {error count}
""")
        self.assertNotIn(b"iWrite en 0b1", output)
        self.assertIn(b"iWrite p 0b1001", output)

    def test_caller_goals_and_ownership(self):
        self.rejected("iWrite p 3; iWrite dest 9; iApply", "caller")
        output = self.generation_replay("iWrite p 9; iWrite dest 9; iApply")
        self.assertEqual(self.notes(output), [b"value=0b1001"])
        self.rejected("iTake value; iWrite dest 9; iApply", "callback storage")
        self.rejected("iWrite dest 9; iApply -together", "callback")
        self.rejected("iMerge -begin; iWrite dest 9; iApply; iMerge -end", "iMerge")
        output = self.generation_replay(
            "iProc access {} {iWrite dest 9; iApply}; "
            "iMerge -begin; iCall access; iMerge -end")
        self.assertEqual(self.notes(output), [b"value=0b1001"])

    def test_preflight_and_failure_recovery(self):
        source = MODEL.replace(" Alias inverse", """
 DataRegister peer[3:0] {WriteCallBack Chains missing <D>;}
 DataRegister remote[3:0] {WriteDataSource peer; WriteEnSource en;}
 Alias inverse""")
        output = self.generation_replay("""
iWrite dest 9; iWrite remote 9
if {![catch {iApply}]} {error missing_not_detected}
if {$::calls != 0} {error early_effects}
iReset
""", source)
        self.assertEqual(self.notes(output), [])
        self.rejected("iWrite dest 9; iWrite remote 9; iApply",
                      "undefined iProc", source)
        output = self.generation_replay("""
iProc store {data reg} {incr ::calls; iWrite dest $data; iApply}
iWrite dest 9
if {![catch {iApply}]} {error cycle_not_detected}
if {![catch {iApply}]} {error poison_lost}
iReset
iProc store {data reg} {incr ::calls; iWrite en 0; iWrite p $data}
iWrite dest 6; iApply; if {$::calls != 2} {error retry_count}
""")
        self.assertIn(b"iWrite p 0b0110", output)

    def test_read_and_unsupported_mode_guards(self):
        output = self.generation_replay(
            "iRead q 9; iApply; if {$::calls != 0} {error read_is_not_write}")
        self.assertEqual(self.notes(output), [])
        icl,pdl=self.root / "source.icl",self.root / "source.pdl"
        icl.write_text(MODEL);pdl.write_text(PROCS+"iWrite dest 9; iApply\n")
        self.assertIn(b"iWrite en 0b1",self.run_tool(icl,pdl,modeled=True))
        self.rejected("iWrite dest 9; iApply", "callback", extra=("--physical_pdl",))

    def test_prefix_namespace_and_split_inputs(self):
        source = """Module Leaf {
 DataInPort data[3:0]; DataInPort enable;
 DataRegister dest[3:0] {WriteDataSource data; WriteEnSource enable;}
}
Module Chains {
 DataInPort en; DataInPort p[3:0];
 DataRegister value[3:0] {WriteCallBack Chains::api store <D> <R>;}
 Instance child Of Leaf {InputPort data=value; InputPort enable=en;}
}"""
        result = self.generation_replay("""
iProcsForModule Chains -iProcNameSpace api
iProc store {data reg} {
 incr ::calls; iNote "api:$reg=$data"; iWrite en 0; iWrite p $data
}
set ::args 0; iPrefix child; iWrite dest [expr {[incr ::args]+8}]
""", source, "iPrefix -; iApply; "
            "if {$::calls != 1 || $::args != 1} {error split_count}")
        self.assertEqual(self.notes(result), [b"api:value=0b1001"])

    def test_once_only_arguments_and_order(self):
        source = MODEL.replace(" Alias inverse", """
 DataRegister peer[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister remote[3:0] {WriteDataSource peer; WriteEnSource en;}
 Alias inverse""")
        for body, expected in (
                ("iWrite other 9; iWrite remote 6; iWrite dest 9",
                 [b"value=0b1001", b"peer=0b0110"]),
                ("iWrite dest 3; iWrite remote 6; iWrite dest 9",
                 [b"peer=0b0110", b"value=0b1001"])):
            output = self.generation_replay(
                "set ::args 0; " + body + "; iApply; "
                "if {$::calls != 2} {error order_count}", source)
            self.assertEqual(self.notes(output), expected)
        output = self.generation_replay("""
set ::args 0
iProc request {data} {return [iWrite dest $data]}
iCall request [expr {[incr ::args]+8}]; iApply
if {$::args != 1 || $::calls != 1} {error once_only}
""")
        self.assertEqual(self.notes(output), [b"value=0b1001"])

    def test_reset_rewrite_retains_procedure_bytes(self):
        source = callbacks.RESET_MODEL.replace(
            " DataRegister value[3:0] {",
            " DataInPort gate;\n"
            " DataRegister dest[3:0] {WriteDataSource value; WriteEnSource gate;}\n"
            " DataRegister value[3:0] {").replace(
                " DataInPort p; ResetPort global;",
                " DataInPort p; DataInPort go; ResetPort global;").replace(
                    "InputPort reset = reset_gate;}",
                    "InputPort reset = reset_gate; InputPort gate = go;}")
        request = "iProc downstream {data} {iWrite child.dest $data}\n"
        output, rewritten = self.reset_replay(
            source, callbacks.RESET_PROCS + request + "iReset; iCall downstream 9\n",
            (callbacks.STORE_DEF, callbacks.REQUEST_DEF, request), "iApply\n")
        self.assertIn(b"iWrite child.wire 0b1001", output)
        self.assertIn(b"iWrite go 0b1", output)
        self.assertIn("rst", rewritten)

    def test_repeated_and_returned_sites(self):
        request = "iProc request {data} {return [iWrite dest $data]}\n"
        output, rewritten = self.reset_replay(
            MODEL, PROCS + request + """
set ::args 0
foreach value {1 2 5} {iCall request [expr {$value+[incr ::args]-$::args}]; iApply}
if {$::calls != 3 || $::args != 3} {error repeated_count}
""", (request,))
        self.assertEqual(self.notes(output),
                         [b"value=0b0001", b"value=0b0010", b"value=0b0101"])
        self.assertEqual(rewritten.count(request), 1)

    def test_nested_and_canceled_groups(self):
        source = MODEL.replace(" DataInPort en;", " DataInPort go; DataInPort en;").replace(
            " Alias inverse", """
 DataRegister peer[3:0] {WriteCallBack Chains store <D> <R>;}
 DataRegister remote[3:0] {WriteDataSource peer; WriteEnSource go;}
 Alias inverse""")
        body = """
iProc store {data reg} {
 incr ::calls
 if {$reg eq "value"} {iWrite en 0; iApply; iWrite remote 6; iApply}
 iNote "$reg=$data"; iWrite en 0; iWrite go 0; iWrite p $data
}
iWrite dest 9; iApply; if {$::calls != 2} {error nested_count}
"""
        output = self.generation_replay(body, source)
        self.assertEqual(self.notes(output), [b"peer=0b0110", b"value=0b1001"])
        output = self.generation_replay(body.replace(
            'if {$reg eq "value"}',
            'if {$reg eq "peer"} {iReset}; if {$reg eq "value"}'), source)
        self.assertNotIn(b"iWrite en 0b1", output)
        self.assertNotIn(b"iWrite go 0b1", output)
        output = self.generation_replay("""
iProc store {data reg} {
 incr ::calls; if {$reg eq "value"} {iReset}
 iWrite en 0; iWrite p $data
}
iWrite dest 9; iWrite remote 6; iApply
if {$::calls != 2} {error selected_count}
""", source)
        self.assertNotIn(b"iWrite en 0b1", output)
        self.assertNotIn(b"iWrite go 0b1", output)

    def test_logical_and_observation_boundaries(self):
        icl, pdl = self.root / "observed.icl", self.root / "observed.pdl"
        icl.write_text(MODEL)
        pdl.write_text(PROCS+"""
iState p 3; iRead endpoint 0; iApply; iGetStatus
iProc store {data reg} {
 iWrite en 0; iWrite p $data; iApply
 iRead endpoint 0; iApply; iNote [iGetReadData endpoint -dec]
}
iWrite dest 9; iApply
""")
        self.assertEqual(self.notes(self.run_tool(icl,pdl,modeled=True)),[b"9"])
        icl, pdl = self.root / "cancel.icl", self.root / "cancel.pdl"
        icl.write_text(MODEL)
        pdl.write_text(PROCS + """
iState p 3; iRead endpoint 0; iApply; iGetStatus
iWrite dest 9; iReset
iRead endpoint 0; iApply; iNote [iGetReadData endpoint -dec]
if {$::calls != 0} {error canceled_invocation}
""")
        self.assertEqual(self.notes(self.run_tool(icl, pdl, modeled=True)), [b"3"])
        source = MODEL.replace(" Alias inverse", """
 DataRegister sparse[1:0] {WriteDataSource value[3],value[1]; WriteEnSource en;}
 Alias inverse""")
        # The matched explicit control cannot schedule these collateral unknowns.
        self.rejected("iWrite sparse 2; iApply", "cannot justify", source)

    def test_scale_receipts_and_physical_controls(self):
        script = Path(__file__).with_name("benchmark_downstream_write_callbacks.py")
        result = subprocess.run(
            ["python3", str(script), "--binary", str(cli.BIN),
             "--parent", str(cli.BIN), "--sanitized", str(cli.BIN),
             "--output", str(self.root / "scale"), "--sizes", "2",
             "--wide-widths", "--repeats", "1"],
            capture_output=True, text=True, timeout=90)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = json.loads((self.root / "scale/results.json").read_text())
        self.assertEqual(len(report["runs"]), 10)
        self.assertEqual(report["wide_runs"], [])
        for row in report["runs"]:
            self.assertEqual(row["connected_callback_bits"], 8)
            self.assertEqual(row["connected_destination_bits"], 8)
            self.assertEqual(row["csu_count"], 0)
            self.assertEqual(row["shifted_bits"], 0)
            self.assertTrue(row["pio_only_verified"])
            self.assertEqual(row["logical_callback_events"],
                             0 if row["mode"] == "unused" else 8)
            self.assertEqual(row["callback_invocations"],
                             0 if row["mode"] == "unused" or
                             row["form"] == "generated" else 8)
            self.assertEqual(row["destination_writes"],
                             0 if row["mode"] == "unused" else 8)

    def test_wide_dependency_budget(self):
        script = Path(__file__).with_name("benchmark_downstream_write_callbacks.py")
        result = subprocess.run(
            ["python3", str(script), "--binary", str(cli.BIN),
             "--parent", str(cli.BIN), "--sanitized", str(cli.BIN),
             "--output", str(self.root / "wide"), "--sizes",
             "--wide-widths", "16", "--repeats", "1"],
            capture_output=True, text=True, timeout=90)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = json.loads((self.root / "wide/results.json").read_text())
        self.assertEqual(report["runs"], [])
        self.assertEqual(len(report["wide_runs"]), 1)
        row = report["wide_runs"][0]
        self.assertEqual(row["connected_callback_bits"], 16)
        self.assertEqual(row["connected_destination_bits"], 16)
        self.assertEqual(row["callback_invocations"], 4)


if __name__ == "__main__":
    unittest.main()
