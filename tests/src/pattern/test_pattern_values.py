#!/usr/bin/env python3
"""IEEE 1687 sections 7.5.3 and 7.7 allow pdl_number at either range endpoint."""
import re
import unittest

import test_modeled_readback as modeled
import test_simultaneous_scan_chains as cli

HEADER = "iPDLLevel 1 -version STD_1687_2014\niProcsForModule Chains\n"
PINS = "SelectPort sel; CaptureEnPort ce; ShiftEnPort se; UpdateEnPort ue; TCKPort ck;"
PIO = """Module Chains {
 DataInPort p[3:0] {DefaultLoadValue 4'b1010;} DataOutPort q[3:0] {Source p;}
}"""


def decimal(program):
    # Preserve the delimiters, data operands and even the order of reversed ranges.
    return re.sub(r'(?<=[(\[:])0(?:[xX][0-9a-fA-F]+|[bB][01]+)(?=[:)\]])',
                  lambda m: str(int(m[0], 0)), program)


def invoke(body, definitions=""):
    return definitions + "\niProc exercise {} { " + body + " }\niCall exercise"


def clocks():
    divided = """Module Chains {
 ClockPort root[11:10]; ToClockPort out[1:0] {Source root; FreqDivider 3;}
}"""
    yield ("7.9.17(b)", divided, "iClock out(1); iRunLoop 4 -sck out(0x1)",
           "iClock root(11)\niRunLoop 12 -sck root(11)")
    osc = "Module Chains {ToClockPort osc[3:2] {Period 10;}}"
    yield ("6.4.6.20(f)", osc, "iClock osc(0b11); iRunLoop 6 -sck osc(3)",
           "iRunLoop 6 -sck osc(3)")
    yield ("6.4.6.20(h)", divided.replace("Divider", "Multiplier"),
           "iClock out[0B0]; iRunLoop 7 -sck out(0)", "iRunLoop 3 -sck root(10)")
    yield ("6.4.6.20(i)", divided, "iClock out(0X1:0b1); iRunLoop 6 -sck out(1)",
           "iRunLoop 18 -sck root(11)")
    yield ("6.4.6.20(j)", osc, "iClock osc(0x2); iRunLoop 5 -sck osc[0b10]",
           "iClock osc(2)\niRunLoop 5 -sck osc(2)")
    mux = """Module Chains {
 ClockPort a; ClockPort b; DataInPort s[1:0];
 ClockMux route SelectedBy s[1] {1'bx: a; 1'b1: b;}
 ToClockPort out[4] {Source route;}
}"""
    yield ("6.4.13(c)", mux, "iState s 2; iClock out(0x4); iRunLoop 2 -sck out(4)",
           "iClock a\niRunLoop 2 -sck a")
    yield ("7.9.16(e)", divided, "iClockOverride out(0) -source root[0xB]; "
           "iClock out(0); iRunLoop 2 -sck out(0)", "iRunLoop 6 -sck root(11)")
    yield ("7.9.15(b)", mux.replace("1'bx: a;", ""),
           "iState s 2; iClock out[0b100]; iRunLoop 3 -sck out(4)", "iRunLoop 3 -sck b")
    yield ("7.9.17(f)", divided, "iClock out(0); iRunLoop 5 -sck out[0b0]; iNote after",
           "iRunLoop 15 -sck root(10)\niNote after")
    yield ("7.9.18(j)", divided, "iProc wait {n} {iClock out(1); iRunLoop $n -sck out(0b1)}\n"
           "iMerge -begin; iCall wait 3; iCall wait 5; iMerge -end",
           "iRunLoop 9 -sck root(11)\niClock root(11)\niRunLoop 15 -sck root(11)")


def reservations():
    fixture = cli.ROOT / "tests/cases/ours/pattern_generation/resources/network.icl"
    gate = fixture.read_text().replace("ResourceNetwork {", "Chains { " + PINS)
    nested = gate.replace("Module Chains", "Module Leaf") + "Module Chains {" + PINS + """
 ScanInPort si; Instance core Of Leaf {InputPort si=si; InputPort sel=sel;
 InputPort ce=ce; InputPort se=se; InputPort ue=ue; InputPort ck=ck;}
 ScanOutPort so {Source core.so;}
}"""
    merged = "iReset; iMerge -begin; iCall owner; iCall other; iMerge -end"
    other = "iProc other {} {iWrite target 5; iApply}\n"
    for rule, take, release, value in (
            ("7.9.18(h)", "gate(0x0)", "iRelease gate", 2),
            ("7.9.19(c)", "gate_alias[0b0]", "", 2),
            ("7.9.20(c)", "gate", "iRelease gate(0X0); iWrite target 9; iApply", 0)):
        owner = ("iProc owner {} {iTake " + take + "; iWrite gate 0; iApply; "
                 "iWrite gate " + str(value) + "; iApply; " + release + "}\n")
        sequence = f"iWrite gate 0b{value:02b}\niApply\niWrite gate 0b{value + 1:02b}\niApply"
        if rule == "7.9.20(c)":
            sequence += ("\niWrite gate 0b00\niWrite target 0b1001\niApply\niWrite gate 0b01\n"
                         "iApply\niWrite gate 0b00\niWrite target 0b0101")
        yield (rule, gate, invoke(merged, owner + other), sequence)
    for rule, write in (
            ("7.9.19(b)", "core.gate(0b0)"),
            ("7.9.20(b)", "core.gate_alias[0x1:0b0]")):
        yield (rule, nested, invoke(f"iReset; iTake core; iWrite {write} 0; iApply; "
                                    "iRelease core; iWrite core.target 5; iApply"),
               "iWrite core.gate 0b00\niApply\niWrite core.gate 0b01\niApply")
    access = "iWrite target 5; iApply"
    opened = "iWrite gate 0b01\niApply\niWrite gate 0b00\niWrite target 0b0101"
    yield ("7.9.19(d)", gate, invoke("iReset; iTake gate(0x0); " + access), opened)
    hold = "iReset; iTake gate; iWrite gate 0; iApply; "
    yield ("7.9.19(e)", gate, invoke(hold + "iCall free; iCall access",
           "iProc free {} {iRelease gate(0B0)}\niProc access {} {" + access + "}"), opened)
    yield ("7.9.19(f)", gate, invoke("iReset; iTake gate(0b0); iMerge -begin; iCall use; "
           "iMerge -end; iRelease gate; " + access, "iProc use {} {iWrite gate 0; iApply}"), opened)
    yield ("7.9.20(d)", gate, invoke(hold + "iRelease gate_alias(0x0); " + access), opened)
    yield ("7.9.20(e)", gate, invoke(hold + "iCall release; " + access,
           "iProc release {} {iRelease gate_alias[0b0]}"), opened)
    yield ("7.9.20(f)", gate, invoke("iReset; iTake gate(0); iWrite gate 0; iApply; "
           "iRelease gate(0x0:0B0); " + access), opened)
    yield ("7.9.18(b)", PIO, "iProc work {} {iWrite p(0b11:0x2) 1; iApply}\n"
           "iMerge -begin; iCall work; iNote first; iMerge -end", "iNote first\niWrite p 0b0110")


def data_access():
    yield ("6.3.10.4.2(e)", PIO, "iWrite p(0x0:0b11) 3; iApply; iRead q 0; iApply; "
           "iNote [iGetReadData q]", "iWrite p 0b1100\niApply\niRead q 0b0000\niApply\niNote 0b1100")
    yield ("6.4.6.6(d)", PIO, "iWrite p[0x0] 1; iApply; iWrite p(0b11) 0; iApply",
           "iWrite p 0b1011\niApply\niWrite p 0b0011")
    logic = """Module Chains {
 DataInPort p[3:0]; LogicSignal match {p == 'b11;} DataOutPort q[2] {Source match;}
}"""
    yield ("6.4.10(i)", logic, "iWrite p 3; iApply; iRead q(0x2) 0; iApply; "
           "iNote [iGetReadData q]", "iNote 0b1")
    group = """Module Leaf {DataInPort en; DataInPort val; DataOutPort q {Source val; Enable en;}}
Module Chains {DataInPort e[1:0];
 Instance a Of Leaf {InputPort en=e[1]; InputPort val=1'b0;}
 Instance b Of Leaf {InputPort en=1'b1; InputPort val=1'b1;}
 OneHotDataGroup g {Port a.q; Port b.q;} DataOutPort q {Source g;}
}"""
    yield ("6.4.15(e)", group, "iWrite e(0x1) 1; iApply; iRead q 1; iApply; "
           "iNote [iGetReadData q]", "iNote 0bx")
    reg = """Module Chains {
 DataInPort p[3:0]; DataInPort en;
 DataRegister r[3:0] {WriteDataSource p; WriteEnSource en; DefaultLoadValue 4'b1010;}
 DataOutPort q[3:0] {Source r;}
}"""
    reset = reg.replace("DefaultLoadValue", "ResetValue 4'b1x1x; DefaultLoadValue")
    for rule, source, start, expected in (
            ("6.4.9(f)", reg, "", "1011"),
            ("6.4.9(g)", reset.replace("1010", "x110"), "iReset; iWrite r 6; iApply; iReset; ", "1111"),
            ("6.4.9(h)", reset, "iReset; iWrite r 6; iApply; ", "0111")):
        yield (rule, source, invoke(start + "iWrite r[0B0] 1; iApply; iRead q 1; iApply; "
                                    "iNote [iGetReadData q]"),
               f"iWrite p 0b{expected}\niApply\niRead q 0b0001\niApply\niNote 0b{expected}")
    yield ("6.4.6.7(e)", PIO.replace("Source p;", "Source p; Enable en;").replace(
           "DataInPort p", "DataInPort en; DataInPort p"),
           "iWrite p 10; iApply; iRead q(0x3:0b10) 0; iApply; iNote [iGetReadData q(3:2)]",
           "iWrite en 0b1\niRead {q[3:2]} 0b00\niApply\niNote 0b10")
    yield ("7.9.8(f)", PIO, "iProc setbits {{v 3}} "
           "{iWrite p(0x2:0b1) $v; iApply}\niCall setbits", "iWrite p 0b1110")


def scan_access():
    source = "Module Chains {" + PINS + """
 ScanInPort si; ResetPort rst;
 ScanRegister value[3:0] {ScanInSource si; CaptureSource value; ResetValue 4'b0010;}
 ScanOutPort so {Source value[0];}
 ScanInterface client {Port si; Port so; Port sel; Port ce; Port se; Port ue; Port ck;}
}"""
    yield ("6.4.5(i)", source, invoke("iReset; iWrite value(0b11:0x0) 9; iApply; "
           "iRead value 0; iApply; iNote [iGetReadData value]"), "iNote 0b1001")
    yield ("7.6(e)", source.replace("ResetValue 4'b0010;", "DefaultLoadValue 4'b1010;"),
           "iWrite value(0b0) 1; iApply", "iWrite value 0b1011")
    yield ("7.9.22(d)", source, invoke("iReset; iState value(0x3:0b0) 6; iWrite value(0) 1; iApply"),
           "iWrite value 0b0111")
    yield ("7.9.9(c)", source, invoke("iReset; iWrite value 7; iApply; iReset; iRead value[0b10:0x1] 0; "
           "iApply; iNote [iGetReadData value(2:1)]"), "iNote 0b01")
    together = source.replace("ScanOutPort", "Alias both[3:0] = value[1:0],value[3:2] "
                              "{AccessTogether;} ScanOutPort")
    yield ("6.5.2(i)", together, invoke("iReset; iWrite both(0x3:0b0) 9; iApply"),
           "iReset\niWrite value 0b0110\niApply -together")
    child = """Module Child {ScanInPort si; ScanOutPort so {Source r[0];} SelectPort sel;
 ScanRegister r[3:0] {ScanInSource si; CaptureSource r; ResetValue 0;}}
"""
    chains = child + cli.NETWORK.replace(
        "ScanRegister a[3:0] { ScanInSource si[3]; CaptureSource a; ResetValue 4'b0; }",
        "Instance child Of Child {InputPort si=si[3]; InputPort sel=b[0];} "
        "ScanMux path SelectedBy b[0] {1'b0: si[3]; 1'b1: child.so;}").replace("a[0],", "path,")
    yield ("6.4.6.11(b)", chains, invoke("iReset; iWrite child.r(0b11:0x0) 9; iApply"),
           "iWrite b 0b01\niApply\niWrite b 0b00\niWrite child.r 0b1001")
    yield ("7.9.8(j)", chains, invoke("iReset; iPrefix child; iWrite r(0x3:0b00) 5; iApply"),
           "iWrite child.r 0b0101")
    prepare = "iReset; iWrite child.r 9; iApply; iState b 0; iRead child.r 9; "
    later = "\niApply\niWrite b 0b00\niWrite child.r 0b1001\niRead child.r 0b1001\niApply\n"
    yield ("7.9.10(f)", chains, invoke(prepare + "iRead b(0b0) 1; iApply; iNote [iGetStatus]"),
           "iWrite b 0b01\niRead {b[0]} 0b1" + later + "iNote 1")
    yield ("8.4.1(i)", chains, invoke(prepare + "iRead b 1; iApply; iNote [iGetReadData b(0x0)]"),
           "iWrite b 0b01\niRead b 0b01" + later + "iNote 0b0")


def addressed():
    bank = """Module Leaf {
 AddressPort a; ReadEnPort re; WriteEnPort we; DataInPort data[3:0];
 OneHotDataGroup inner[3:0] {DataRegister r[3:0] {AddressValue 0; ResetValue 4'b1001;}}
 DataOutPort hi[1:0] {Source inner[3:2];} DataOutPort lo[1:0] {Source inner[1:0];}
}
Module Bank {
 WriteEnPort we; AddressPort addr; ReadEnPort re; DataInPort d[3:0];
 OneHotDataGroup g[3:0] {Instance c Of Leaf {AddressValue 0;}}
 DataOutPort q[3:0] {Source g;}
}
Module Chains {
 ReadEnPort p; WriteEnPort w; DataInPort data[3:0]; AddressPort a;
 Instance b Of Bank {InputPort we=w; InputPort d=data; InputPort addr=a; InputPort re=p;}
 DataOutPort q[3:0] {Source b.q;}
}"""
    read = "iReset; iWrite a 0; iWrite p 1; iApply; "
    yield ("6.4.6.7(f)", bank, invoke(read + "iRead q(0b11:0x0) 0; iApply; "
           "iNote [iGetReadData q]"), "iNote 0b1001")
    yield ("6.4.7(t)", bank, invoke("iReset; iWrite a 0; iWrite w 1; iWrite data(0X3:0) 5; "
           "iApply; iWrite w 0; iWrite p 1; iApply; iRead q 0; iApply; iNote [iGetReadData q]"),
           "iNote 0b0101")
    yield ("6.4.7(u)", bank, invoke(read + "iRead q[0b11:0b10] 0; iApply; "
           "iNote [iGetReadData q(3:2)]"), "iNote 0b10")
    bus = "Module Chains {" + PINS + """
 ScanInPort si; ScanRegister bus[7:0] {ScanInSource si; ResetValue 8'b0;}
 Instance bank Of Bank {
   InputPort hi=bus[7]; InputPort lo=bus[4]; InputPort we=bus[5];
   InputPort re=bus[6]; InputPort data=bus[3:0];
 }
 ScanRegister observed[3:0] {ScanInSource bus[0]; CaptureSource bank.out; ResetValue 4'b0;}
 ScanOutPort so {Source observed[0];}
}
Module Bank {
 AddressPort hi; AddressPort lo; WriteEnPort we; ReadEnPort re; DataInPort data[3:0];
 OneHotDataGroup group[3:0] {
   DataRegister a[3:0] {AddressValue 2'b00; ResetValue 4'b0;}
   DataRegister b[3:0] {AddressValue 2'b01; ResetValue 4'b0;}
 }
 DataOutPort out[3:0] {Source group;}
}"""
    yield ("6.4.6.26(c)", bus, invoke("iReset; iRead bank.b[0x3:0] 0; iApply"),
           "iWrite bus 0b01010000\niWrite observed 0b0000\niApply\niWrite bus 0b00000000")
    yield ("6.4.9(r)", bus, invoke("iReset; iWrite bank.b(0b11:0) 9; iApply; "
           "iRead bank.b 0; iApply; iNote [iGetReadData bank.b]"), "iNote 0b1001")
    yield ("6.4.9(s)", bus, invoke("iReset; iWrite bank.a 6; iApply; iWrite bank.b 3; iApply; "
           "iRead bank.a(0x2:0x1) 0; iApply; iNote [iGetReadData bank.a(2:1)]"), "iNote 0b11")


def bindings():
    read = """Module Chains {
 DataInPort p[3:0]; DataOutPort q[3:0] {Source p;}
 DataRegister r[3:0] {ReadCallBack Chains load <D> <R>; ReadDataSource p;}
}"""
    yield ("6.4.9(x)", read, 'iProc load {data reg} {iNote "$reg=$data"; iRead q $data}\n'
           "iRead r(0b11:0X0) 9; iApply", "iNote r=0b1001\niRead q 0b1001")
    write = """Module Leaf {
 DataInPort p; DataRegister r[3:0] {WriteCallBack ::Chains::api store <D> <R>;}
}
Module Chains {
 DataInPort d; Instance x0 Of Leaf {InputPort p=d;} Instance x1 Of Leaf {InputPort p=d;}
}"""
    proc = 'iProcsForModule Chains -iProcNameSpace api\niProc store {d r} {iNote "$r=$d"}\n'
    yield ("6.4.9(y)", write, proc + "iWrite x0.r[0x3:0B0] 9; iApply", "iNote x0.r=0b1001")
    yield ("6.4.9(z)", write, proc + "iWrite x1.r(0b1:0) 3; iApply", "iNote x1.r=0bxx11")
    leaf = "Module Leaf {DataInPort d[3:0];}\n"
    scoped = leaf + "NameSpace V;\n" + leaf + """NameSpace;
Module Chains {DataInPort p[3:0]; Instance x Of ::Leaf {InputPort d=p;}
 Instance y Of V::Leaf {InputPort d=p;}}"""
    yield ("7.9.4(a)", scoped, "iProcsForModule Leaf\niProc mark {} {iNote default; iWrite d(0x0) 1; iApply}\n"
           "iProcsForModule V::Leaf\niProc mark {} {iNote scoped; iWrite d(0b11) 1; iApply}\n"
           "iCall x.mark; iCall y.mark", "iNote default\niWrite p 0b0001\niApply\niNote scoped\niWrite p 0b1000")


def cases():
    yield from clocks()
    yield from reservations()
    yield from data_access()
    yield from scan_access()
    yield from addressed()
    yield from bindings()


class TargetIndices(unittest.TestCase):
    setUp = modeled.ModeledReadback.setUp
    replay = modeled.ModeledReadback.replay

    def run_tool(self, icl, pdl, output="result.pdl", ok=True):
        return modeled.ModeledReadback.run_tool(self, icl, pdl, output, ok, extra=("--strict-ieee",))

    def test_equivalent_indices(self):
        for rule, source, body, expected in cases():
            with self.subTest(rule=rule):
                self.assertNotEqual(body, decimal(body))
                control = self.replay(source, HEADER + decimal(body))
                self.assertIn(expected.encode() + b"\n", control)
                flat = (self.root / "debug/Chains.icl").read_bytes()
                if rule == "6.4.6.20(f)":
                    self.assertRegex(flat, rb"Period\s+10\s*ns;")
                result = self.replay(source, HEADER + body)
                self.assertEqual((self.root / "debug/Chains.icl").read_bytes(), flat)
                # iState preserves endpoint spelling. Other emitted operations are canonical.
                if rule == "7.9.22(d)":
                    result = decimal(result.decode()).encode()
                self.assertEqual(result, control)

    def test_limits_and_failed_output(self):
        control = self.replay(PIO, HEADER + "iWrite p(3:0) 9; iApply\n")
        flat = self.root / "debug/Chains.icl"
        saved = flat.read_bytes()
        commands = self.root / "source.pdl"
        for index, message in (("0x4", "index outside"), ("0b100:0x1", "index outside"),
                               ("0x7FFFFFFFFFFFFFFF", "index outside"),
                               ("0X8000000000000000", "invalid PDL target bit index"),
                               ("0b1" + "0" * 64, "invalid PDL target bit index"),
                               ("0xx", "invalid PDL target bit index"),
                               ("0bX0", "invalid PDL target bit index")):
            with self.subTest(index=index):
                commands.write_text(HEADER + f"iWrite p({index}) 0; iApply\n")
                self.assertIn(message, self.run_tool(self.root / "source.icl", commands, ok=False))
                self.assertEqual((self.root / "result.pdl").read_bytes(), control)
                self.assertEqual(flat.read_bytes(), saved)

    def test_unsensitized_clock(self):
        source, body = next((s, b) for rule, s, b, _ in clocks() if rule == "7.9.15(b)")
        icl, commands = self.root / "input.icl", self.root / "input.pdl"
        icl.write_text(source)
        commands.write_text(HEADER + body.replace("iState s 2", "iState s 0"))
        self.assertIn("uncovered clock selector", self.run_tool(icl, commands, ok=False))

    def test_held_route(self):
        for rule, source, body, _ in reservations():
            if rule not in ("7.9.19(b)", "7.9.19(f)", "7.9.20(c)", "7.9.20(d)", "7.9.20(f)"):
                continue
            with self.subTest(rule=rule):
                icl, commands = self.root / "input.icl", self.root / "input.pdl"
                icl.write_text(source)
                commands.write_text(HEADER + re.sub(r"iRelease [^;]+;", "", body))
                self.assertIn("reserved ", self.run_tool(icl, commands, ok=False))


if __name__ == "__main__":
    unittest.main()
