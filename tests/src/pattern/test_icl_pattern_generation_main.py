#!/usr/bin/env python3
"""Generator CLI and original/flat/generated replay contracts."""
import os
import json
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest

BIN = pathlib.Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else pathlib.Path("build/icl-pattern-generation").resolve()
ICL = """Module Network {
  ScanInPort si;
  ScanRegister gate { ScanInSource si; }
  ScanRegister target[3:0] { ScanInSource gate; }
  ScanMux route SelectedBy gate { 1'b0: gate; 1'b1: target[0]; }
  ScanOutPort so { Source route; }
}
"""
PDL = """iPDLLevel 1
iProcsForModule Network
iState gate 0
iProc write_value {value} { iWrite target $value; iApply }
iCall write_value 10
"""


class GeneratorCli(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = pathlib.Path(self.temp.name)

    def run_tool(self, *arguments, ok=True):
        result = subprocess.run([str(BIN), *map(str, arguments)], cwd=self.root,
                                text=True, capture_output=True, timeout=30)
        self.assertEqual(result.returncode == 0, ok, result.stdout + result.stderr)
        return result


class Generator(GeneratorCli):
    def setUp(self):
        super().setUp()
        (self.root / "source.icl").write_text(ICL)
        (self.root / "source.pdl").write_text(PDL)

    def test_conditional_warning_and_flat_replay(self):
        source = ICL.replace('ScanMux route SelectedBy gate', '''LogicSignal enabled { gate ? 1'b1 : 0; }
  ScanMux route SelectedBy enabled''')
        (self.root / 'source.icl').write_text(source)
        result = self.run_tool('--icl', 'source.icl', '--top_module', 'Network',
                               '--pdl', 'source.pdl', '--debug', '--output', 'result.pdl')
        self.assertEqual(result.stdout.count('6.4.10'), 1, result.stdout)
        self.assertIn('source.icl:5:', result.stdout)
        self.assertIn('warning:', result.stdout)
        flat = self.root / 'debug/Network.icl'
        self.assertIn(' ? ', flat.read_text())
        self.run_tool('--icl', flat, '--pdl', 'source.pdl', '--output', 'again.pdl')
        self.assertEqual((self.root / 'result.pdl').read_bytes(),
                         (self.root / 'again.pdl').read_bytes())

    def test_repeated_icl_properties(self):
        args = ("--icl", "source.icl", "--top_module", "Network",
                "--pdl", "source.pdl", "--output", "result.pdl")
        repeat = "DefaultLoadValue 0; DefaultLoadValue 1;"
        for declaration, prop in (
                ("TMSPort t; ToTMSPort u { Source t; Source t; }", "Source"),
                ("ScanInterface s { " + repeat + " }", "DefaultLoadValue"),
                ("ScanInterface s { Chain c { " + repeat + " } }", "DefaultLoadValue")):
            with self.subTest(declaration=declaration):
                (self.root / "source.icl").write_text(ICL.replace("{", "{\n" + declaration, 1))
                result = self.run_tool(*args, ok=False)
                self.assertIn("source.icl:2:", result.stdout)
                self.assertIn("cannot generate patterns with repeated " + prop, result.stdout)
                self.assertFalse((self.root / "result.pdl").exists())
        unused = "Module Unused { ScanInterface s { " + repeat + " } }\n"
        (self.root / "source.icl").write_text(ICL + unused)
        self.run_tool(*args)

    def test_help_version(self):
        help_text = self.run_tool("--help").stdout
        self.assertIn("--icl", help_text)
        self.assertIn("versioned PDL streams across files", help_text)
        self.assertIn("level-0 generated_pattern", help_text)
        self.assertIn("--skip_child_blocks", help_text)
        self.assertIn("--skip_child_block ", help_text)
        self.assertIn("--skip ", help_text)
        self.assertIn("source overrides expand native ICL defaults", help_text)
        self.assertIn("Independent clock paths may use root-relative lowering.", help_text)
        self.assertIn("TCK waits with opaque children require iReset", help_text)
        self.assertIn("Active standalone waits require one root client TCK", help_text)
        self.assertIn("share one TCK and preserve all scan state in Run-Test/Idle", help_text)
        self.assertNotIn("source overrides require source and both frequency factors", help_text)
        self.assertIn("icl-pattern-generation", self.run_tool("--version").stdout)

    def test_qualified_top_survives_elaboration_and_flat_replay(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/standard/module"
        source = ("--icl", fixture / "namespace_file1.icl", fixture / "namespace_file2.icl")
        (self.root / "source.pdl").write_text("iPDLLevel 1\niNote {namespace example}\n")
        for qualified, canonical in (("::ex1", "ex1"), ("ex1ns::ex1", "ex1ns::ex1")):
            with self.subTest(top=qualified):
                output = self.root / canonical / "result.pdl"
                self.run_tool(*source, "--top_module", qualified, "--pdl", "source.pdl",
                              "--debug", "--output", output)
                flat = output.parent / "debug" / f"{canonical}.icl"
                line, = (line for line in flat.read_text().splitlines()
                         if "Attribute icl_pattern_origins_v1" in line)
                origins = json.loads(json.loads(line.split("=", 1)[1].strip().removesuffix(";")))
                self.assertEqual(origins["scopes"][0][:2], ["", canonical])
                result = output.parent / "replay.pdl"
                self.run_tool("--icl", flat, "--pdl", output, "--output", result)
                pattern = output.read_bytes()
                self.assertIn(b"iNote {namespace example}", pattern)
                self.assertEqual(pattern, result.read_bytes())

        output = self.root / "ambiguous.pdl"
        previous = b"previous artifact\n"
        output.write_bytes(previous)
        result = self.run_tool(*source, "--top_module", "ex1", "--pdl", "source.pdl",
                               "--output", output, ok=False)
        self.assertIn("ambiguous top module ex1", result.stdout + result.stderr)
        self.assertEqual(output.read_bytes(), previous)

    def test_argument_errors_preserve_outputs(self):
        (self.root / "debug").mkdir()
        outputs = ("result.pdl", "reset.pdl", "debug/Network.icl")
        cases = (
            (("--icl", "--pdl", "source.pdl", "--output", "result.pdl"), "missing files for --icl"),
            (("--pdl", "--icl", "source.icl", "--output", "result.pdl"), "missing files for --pdl"),
            (("--output", "result.pdl", "--unknown"), "--unknown"),
            (("--output",), "--output"),
            (("--output", "--debug"), "--output"),
            (("--output", "result.pdl"), "--icl and --pdl"),
        )
        for arguments, context in cases:
            with self.subTest(arguments=arguments):
                for name in outputs:
                    (self.root / name).write_text("previous artifact\n")
                result = self.run_tool(*arguments, ok=False)
                self.assertEqual(result.returncode, 2)
                self.assertIn(context, result.stdout + result.stderr)
                for name in outputs:
                    self.assertEqual((self.root / name).read_text(), "previous artifact\n")

    def test_skip_child_blocks_uses_icl_read_order(self):
        marker = "//tessent_pragma child_block_beginning"
        sources = {
            "aaa.icl": "Module Leaf { DataInPort initial; }",
            "yyy.icl": "Module Leaf { DataInPort middle; }\n" + marker + "\n"
                       "Module Leaf { DataInPort skipped_y; }",
            "zzz.icl": marker + "\nModule Leaf { DataInPort skipped_z; }",
            "xxx.icl": "Module Leaf { DataInPort selected; }\n" + marker + "\n"
                       "Module Leaf { DataInPort skipped_x; }",
            "cccc.icl": "Module Network { DataInPort data; Instance child Of Leaf { "
                        "InputPort selected = data; } Instance aux Of Auxiliary; }\n"
                        + marker + "\nModule Auxiliary {}",
        }
        for name, text in sources.items():
            (self.root / name).write_text(text)
        (self.root / "source.pdl").write_text("iProcsForModule Network\niNote retained\n")
        result = self.run_tool(
            "--icl", *sources, "--skip_child_blocks", "xxx.icl", "yyy.icl",
            "--skip_child_block", "zzz.icl", "--skip", "xxx.icl", "--pdl", "source.pdl",
            "--output", "result.pdl")
        overrides = [line for line in result.stdout.splitlines() if " overrides " in line]
        self.assertEqual(len(overrides), 2)
        self.assertRegex(overrides[0], r"yyy[.]icl:1:.* overrides aaa[.]icl:1:")
        self.assertRegex(overrides[1], r"xxx[.]icl:1:.* overrides yyy[.]icl:1:")
        self.assertIn("iNote retained", (self.root / "result.pdl").read_text())

    def test_invalid_timing_and_lifecycle_options_preserve_artifacts(self):
        timing = ("100", "25", "75", "20")
        default = ("--stil_timing", *timing)
        override = ("--stil_clock_timing", "ck", *timing)
        active = ("--active_tck_period", "100")
        output = self.root / "result.pdl"
        output.write_text("previous artifact")
        for options, message in (
            (("--pattern_set",), "missing value for --pattern_set"),
            (("--network_end_state", "keep"), "requires --pattern_set"),
            (("--pattern_set", "one", "--network_end_state", "invalid"), "invalid pattern-set"),
            (("--test_setup_network_end_state", "initial"), "invalid scan procedure"),
            (("--test_end_network_end_state", "reset"), "requires its registered iCall"),
            (("--test_setup_icall", "setup", "--pattern_set", "one"), "separate contexts"),
            ((*active, *active), "repeated option --active_tck_period"),
            (("--stil_timing", "100ns"), "STIL timing requires unsigned whole ns"),
            ((*default, *default), "repeated option --stil_timing"),
            ((*override, *override), "duplicate STIL timing for TCK pin ck"),
            ((*active, *override), "per-clock active TCK timing requires --stil_timing"),
            (default, "--stil_timing requires --stil"),
            (override, "--stil_clock_timing requires --stil"),
            ((*default, "--stil", "out.stil", "--model_readback"), "--stil cannot use"),
            ((*default, "--stil", "out.stil", "--only_release_local_reset", "reset.pdl"), "--stil cannot use"),
        ):
            with self.subTest(options=options):
                result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                       "--output", output, *options, ok=False)
                self.assertEqual(result.returncode, 2)
                self.assertIn(message, result.stdout + result.stderr)
                self.assertEqual(output.read_text(), "previous artifact")
                self.assertFalse((self.root / "out.stil").exists())
                self.assertFalse((self.root / "reset.pdl").exists())

    def test_skip_child_blocks_usage_errors(self):
        for option in ("--skip_child_blocks", "--skip_child_block", "--skip"):
            for arguments, expected in (
                    ((option,), "missing files for " + option),
                    ((option, "missing.icl"), "missing.icl is not in --icl")):
                with self.subTest(arguments=arguments):
                    output = self.root / "result.pdl"
                    output.write_text("previous artifact\n")
                    result = self.run_tool(
                        "--icl", "source.icl", "--pdl", "source.pdl",
                        "--output", output, *arguments, ok=False)
                    self.assertEqual(result.returncode, 2)
                    self.assertIn(expected, result.stdout + result.stderr)
                    self.assertEqual(output.read_text(), "previous artifact\n")

    def test_missing_or_nul_inputs_preserve_outputs(self):
        (self.root / "debug").mkdir()
        outputs = ("result.pdl", "reset.pdl", "debug/Network.icl")
        for language in ("icl", "pdl"):
            valid = (ICL if language == "icl" else PDL).encode()
            for content in (None, valid + b"\0"):
                with self.subTest(language=language, content=content):
                    path = self.root / (("missing." if content is None else "nul.") + language)
                    if content is not None:
                        path.write_bytes(content)
                    for name in outputs:
                        (self.root / name).write_text("previous artifact\n")
                    result = self.run_tool(
                        "--icl", path.name if language == "icl" else "source.icl",
                        "--pdl", path.name if language == "pdl" else "source.pdl",
                        "--output", "result.pdl", "--debug", "--only_release_local_reset", "reset.pdl",
                        ok=False)
                    self.assertEqual(result.returncode, 2)
                    self.assertIn(path.name, result.stdout + result.stderr)
                    if content is not None:
                        self.assertIn("cannot read text input " + path.name,
                                      result.stdout + result.stderr)
                    for name in outputs:
                        self.assertEqual((self.root / name).read_text(), "previous artifact\n")

    def test_non_data_sources_preserve_outputs(self):
        (self.root / "debug").mkdir()
        outputs = ("result.pdl", "reset.pdl", "debug/Network.icl")
        (self.root / "source.pdl").write_text("iProcsForModule Network\n")
        for source in ("clock", "wrapped"):
            with self.subTest(source=source):
                text = ("Module Network { TCKPort clock; Alias wrapped = clock; "
                    f"DataOutPort observed {{ Source {source}; }} }}\n")
                (self.root / "source.icl").write_text(text)
                for name in outputs:
                    (self.root / name).write_text("previous artifact\n")
                result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                       "--output", "result.pdl", "--debug",
                                       "--only_release_local_reset", "reset.pdl", ok=False)
                self.assertIn("data signal", result.stdout + result.stderr)
                self.assertIn("source.icl:", result.stdout + result.stderr)
                for name in outputs:
                    self.assertEqual((self.root / name).read_text(), "previous artifact\n")

    def test_flat_data_source_kinds_are_checked(self):
        text = ("Module Network { TCKPort clock; DataInPort data; "
            "DataOutPort observed { Source data; } }\n")
        (self.root / "source.icl").write_text(text)
        (self.root / "source.pdl").write_text(
            "iProcsForModule Network\niWrite data 1\niApply\niRead observed 1\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        flat = (self.root / "debug/Network.icl").read_text()
        original = (self.root / "result.pdl").read_bytes()
        self.run_tool("--icl", "debug/Network.icl", "--pdl", "result.pdl",
                      "--output", "again.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), original)
        self.assertIn("Source n64617461;", flat)
        (self.root / "invalid.icl").write_text(
            flat.replace("Source n64617461;", "Source n636c6f636b;"))
        result = self.run_tool("--icl", "invalid.icl", "--pdl", "source.pdl",
                               "--output", "result.pdl", ok=False)
        self.assertIn("data signal", result.stdout + result.stderr)
        self.assertEqual((self.root / "result.pdl").read_bytes(), original)

    def test_restored_hardware_source_scope_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for deep in (False, True):
            source = ('Module Leaf { DataInPort incoming; '
                      'DataOutPort out { Source incoming; } } ')
            if deep:
                source += ('Module Middle { DataInPort incoming; Instance leaf Of Leaf { '
                           'InputPort incoming = incoming; } DataOutPort out { Source leaf.out; } } ')
            source += ('Module Network { DataInPort data; Instance child Of ' +
                       ('Middle' if deep else 'Leaf') +
                       ' { InputPort incoming = data; } DataOutPort result { Source child.out; } }')
            (self.root / 'source.icl').write_text(source)
            self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                          '--top_module', 'Network', '--output', 'seed.pdl', '--debug')
            flat = (self.root / 'debug/Network.icl').read_text()
            old = 'Source n' + 'child.out'.encode().hex() + ';'
            target = 'child.leaf.out' if deep else 'child.incoming'
            self.assertEqual(flat.count(old), 1)
            (self.root / 'altered.icl').write_text(
                flat.replace(old, 'Source n' + target.encode().hex() + ';'))
            for path in outputs:
                (self.root / path).write_text('previous artifact\n')
            result = self.run_tool('--icl', 'altered.icl', '--pdl', 'source.pdl',
                                   '--top_module', 'Network', '--output', 'result.pdl',
                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
            self.assertIn('reference scope', result.stdout + result.stderr)
            for path in outputs:
                self.assertEqual((self.root / path).read_text(), 'previous artifact\n')


    def test_clock_input_pair_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for declaration, source in (('DataInPort bad;', 'bad'),
                                    ('TCKPort bad;', 'bad'), ('', "1'b0"),
                                    ('Instance provider Of Osc;', 'provider.out')):
            with self.subTest(source=source, declaration=declaration):
                (self.root / 'source.icl').write_text(
                    "Module Osc { ToClockPort out { Period 10ns; } } "
                    "Module PairOwner { " + declaration +
                    " ClockPort negative { DifferentialInvOf " + source + "; } } "
                    "Module Network { ScanInPort si; ShiftEnPort se; "
                    "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
                    "ScanOutPort so { Source r; } Instance owner Of PairOwner; "
                    "ScanInterface client { Port si; Port so; Port se; } }")
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn('requires a positive ClockPort', result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')


    def test_clock_output_pair_scope_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        source = (
            "Module Leaf { ToClockPort out { Period 10ns; } } "
            "Module Middle { ClockPort incoming; Instance leaf Of Leaf; "
            "ToClockPort out { Source incoming; } Alias wrapped = incoming; } "
            "Module Network { ScanInPort si; ShiftEnPort se; "
            "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
            "ScanOutPort so { Source r; } "
            "ScanInterface client { Port si; Port so; Port se; } "
            "Instance child Of Middle; "
            "ToClockPort negative { DifferentialInvOf child.out; } }")
        (self.root / 'source.icl').write_text(source)
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                      '--top_module', 'Network', '--output', 'seed.pdl', '--debug')
        flat = (self.root / 'debug/Network.icl').read_text()
        old = 'DifferentialInvOf n' + 'child.out'.encode().hex() + ';'
        self.assertEqual(flat.count(old), 1)
        for target, diagnostic in (
                ('child.incoming', 'reference scope'),
                ('child.leaf.out', 'reference scope'),
                ('child.wrapped', 'hierarchical source')):
            with self.subTest(target=target):
                altered = flat.replace(
                    old, 'DifferentialInvOf n' + target.encode().hex() + ';')
                (self.root / 'altered.icl').write_text(altered)
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool(
                    '--icl', 'altered.icl', '--pdl', 'source.pdl',
                    '--top_module', 'Network', '--output', 'result.pdl',
                    '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(),
                                     'previous artifact\n')

    def test_clock_source_kinds_preserve_outputs(self):
        (self.root / "source.pdl").write_text("iProcsForModule Network\n")
        for source in ("bad", "wrapped"):
            (self.root / "source.icl").write_text(
                "Module Network { ResetPort bad; Alias wrapped = bad; "
                f"ToClockPort out {{ Source {source}; }} }}")
            (self.root / "result.pdl").write_text("previous artifact\n")
            result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                   "--output", "result.pdl", ok=False)
            self.assertIn("clock or data signal", result.stdout + result.stderr)
            self.assertEqual((self.root / "result.pdl").read_text(), "previous artifact\n")

    def test_flat_clock_sources_and_differential_references(self):
        (self.root / "source.icl").write_text(
            "Module Child { ClockPort positive; ClockPort negative { DifferentialInvOf positive; } } "
            "Module Network { ClockPort root; ResetPort bad; Instance child Of Child { InputPort positive = root; } "
            "ToClockPort out { Source root; } }")
        (self.root / "source.pdl").write_text("iProcsForModule Network\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        original = (self.root / "result.pdl").read_bytes()
        self.run_tool("--icl", "debug/Network.icl", "--pdl", "source.pdl",
                      "--output", "again.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), original)
        flat = (self.root / "debug/Network.icl").read_text()
        self.assertIn("Source n726f6f74;", flat)
        (self.root / "invalid.icl").write_text(
            flat.replace("Source n726f6f74;", "Source n626164;"))
        result = self.run_tool("--icl", "invalid.icl", "--pdl", "source.pdl",
                               "--output", "result.pdl", ok=False)
        self.assertIn("clock or data signal", result.stdout + result.stderr)
        self.assertEqual((self.root / "result.pdl").read_bytes(), original)

    def test_differential_binding_metadata_validation(self):
        (self.root / "source.icl").write_text('''Module Leaf { DataOutPort data { Source 1'b0; Enable 1'b1; } }
Module Mid { Instance leaf Of Leaf; }
Module Child { ClockPort p; ClockPort n { DifferentialInvOf p; } }
Module Network { ClockPort root; Instance provider Of Leaf;
OneHotDataGroup group { Port provider.data; }
Instance mid Of Mid; Alias deep = mid.leaf.data;
Instance child Of Child { InputPort p = root; InputPort n = group; }
}''')
        (self.root / "source.pdl").write_text("iProcsForModule Network\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        flat = (self.root / "debug/Network.icl").read_text()
        self.run_tool("--icl", "debug/Network.icl", "--pdl", "source.pdl",
                      "--output", "again.pdl")
        match = re.search(r'Attribute icl_pattern_origins_v1 = (".*");', flat)
        self.assertIsNotNone(match)
        for conflict in (True, False):
            metadata = json.loads(json.loads(match.group(1)))
            node = next(n for n in metadata['nodes'] if n[1] == 'child.n')
            if conflict:
                node[4] = True
                node[8] = ['x']
                diagnostic = 'invalid flat differential binding'
            else:
                node[8] = [['n64656570', '0', False, 0]]
                diagnostic = 'only available to PDL'
            quoted = json.dumps(json.dumps(metadata, separators=(',', ':')))
            (self.root / 'invalid.icl').write_text(
                flat[:match.start(1)] + quoted + flat[match.end(1):])
            result = self.run_tool('--icl', 'invalid.icl', '--pdl', 'source.pdl',
                                   '--output', 'invalid.pdl', ok=False)
            self.assertIn(diagnostic, result.stdout + result.stderr)



    def test_implied_totck_errors_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for declarations, diagnostic in (
                ('ToTCKPort out;', 'requires a local TCKPort'),
                ('TCKPort ck[1:0]; ToTCKPort out;', 'unsupported implicit TCK mapping')):
            with self.subTest(declarations=declarations):
                (self.root / 'source.icl').write_text(
                    'Module Owner { ' + declarations + ' } '
                    "Module Network { ScanInPort si; ShiftEnPort se; "
                    "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
                    "ScanOutPort so { Source r; } Instance owner Of Owner; "
                    "ScanInterface client { Port si; Port so; Port se; } }")
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_lowered_totck_source_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for declaration, diagnostic in (
                ('ShiftEnPort bad; ToTCKPort out { Source bad; }', 'clock or data signal'),
                ('ClockPort ck; ToClockPort producer { Source ck; } '
                 'ToTCKPort out { Source producer; }', 'output must be referenced from an instance')):
            with self.subTest(declaration=declaration):
                (self.root / 'source.icl').write_text(
                    'Module Owner { ' + declaration + ' } '
                    "Module Network { ScanInPort si; ShiftEnPort se; "
                    "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
                    "ScanOutPort so { Source r; } Instance owner Of Owner; "
                    "ScanInterface client { Port si; Port so; Port se; } }")
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_tck_input_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        for declaration in ('ClockPort source;', 'ToClockPort source;',
                            "ClockPort ck; ClockMux source SelectedBy 1'b0 { 1'b0: ck; }",
                            'ResetPort source;', 'ScanInPort source;'):
            for reference in ('source', 'wrapped'):
                (self.root / 'source.icl').write_text(
                    'Module Child { TCKPort ck; } Module Network { ' + declaration +
                    ' Alias wrapped = source; Instance child Of Child { InputPort ck = ' + reference + '; } }')
                (self.root / 'result.pdl').write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--output', 'result.pdl', ok=False)
                self.assertIn('TCK or data signal', result.stdout + result.stderr)
                self.assertEqual((self.root / 'result.pdl').read_text(), 'previous artifact\n')
        for declaration in ('TCKPort source;', 'ToTCKPort source;',
                            'DataInPort source;', "LogicSignal source { 1'b0; }"):
            output = declaration.startswith('ToTCKPort')
            provider = ('Module Provider { TCKPort incoming; ToTCKPort source; } '
                        if output else '')
            producer = ('TCKPort incoming; Instance provider Of Provider { '
                        'InputPort incoming = incoming; } ' if output else declaration)
            reference = 'provider.source' if output else 'source'
            (self.root / 'source.icl').write_text(
                provider + 'Module Child { TCKPort ck; } Module Network { ' + producer +
                ' Alias wrapped = ' + reference + '; Instance child Of Child { InputPort ck = wrapped; } }')
            self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                          '--output', 'result.pdl', '--debug')
            self.run_tool('--icl', 'debug/Network.icl', '--pdl', 'source.pdl',
                          '--output', 'again.pdl')

    def test_reset_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        for declaration in ('TCKPort source;', 'ClockPort source;',
                            'CaptureEnPort source;', 'ShiftEnPort source;',
                            'UpdateEnPort source;', 'TMSPort source;', 'ScanInPort source;'):
            for consumer in ('ToResetPort out { Source wrapped; }',
                             'Instance child Of Child { InputPort reset = wrapped; }'):
                (self.root / 'source.icl').write_text(
                    'Module Child { ResetPort reset; } Module Network { ' + declaration +
                    ' Alias wrapped = source; ' + consumer + ' }')
                (self.root / 'result.pdl').write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--output', 'result.pdl', '--top_module', 'Network', ok=False)
                self.assertIn('reset or data signal', result.stdout + result.stderr)
                self.assertEqual((self.root / 'result.pdl').read_text(), 'previous artifact\n')

    def test_inherited_reset_polarity_roundtrips(self):
        (self.root / 'source.icl').write_text(
            'Module Child { ResetPort rst; ScanInPort si; '
            "ScanRegister r { ScanInSource si; ResetValue 1'b1; } "
            'ScanOutPort so { Source r; } } Module Network { '
            'ResetPort root { ActivePolarity 0; } ScanInPort si; '
            'Alias first = ~root; Alias second = ~first; '
            'Instance child Of Child { InputPort rst = second; InputPort si = si; } '
            'ScanOutPort so { Source child.so; } }')
        (self.root / 'source.pdl').write_text(
            'iProcsForModule Network\niReset\niWrite child.r 0\niApply\n'
            'iRead child.r 0\niApply\n')
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                      '--output', 'result.pdl', '--debug')
        output = (self.root / 'result.pdl').read_bytes()
        self.assertIn(b'iWrite', output)
        self.run_tool('--icl', 'debug/Network.icl', '--pdl', 'source.pdl',
                      '--output', 'flat/result.pdl', '--debug')
        self.assertEqual(output, (self.root / 'flat/result.pdl').read_bytes())
        self.assertEqual((self.root / 'debug/Network.icl').read_bytes(),
                         (self.root / 'flat/debug/Network.icl').read_bytes())
        self.run_tool('--icl', 'source.icl', '--pdl', 'result.pdl', '--output', 'replay.pdl')
        self.assertEqual(output, (self.root / 'replay.pdl').read_bytes())

    def test_reset_polarity_conflicts_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for consumer in ('ToResetPort out { Source lo; }',
                         'Instance child Of Child { InputPort rst = lo; }'):
            (self.root / 'source.icl').write_text(
                'Module Child { ResetPort rst { ActivePolarity 1; } } '
                'Module Network { ResetPort lo { ActivePolarity 0; } ' + consumer + ' }')
            for output in outputs:
                (self.root / output).write_text('previous artifact\n')
            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                   '--output', 'result.pdl', '--top_module', 'Network',
                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
            self.assertIn('reset source polarity', result.stdout + result.stderr)
            for output in outputs:
                self.assertEqual((self.root / output).read_text(), 'previous artifact\n')

    def test_reset_mux_path_polarity_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for consumer in ('ToResetPort out { Source route; ActivePolarity 0; }',
                         'Instance sink Of Sink { InputPort rst = route; }'):
            (self.root / 'source.icl').write_text(
                'Module Sink { ResetPort rst { ActivePolarity 0; } } '
                'Module Network { ResetPort rst; DataInPort mode; '
                "DataMux route SelectedBy mode { 1'b0: rst; 1'b1: 1'b0; } " + consumer + ' }')
            for output in outputs:
                (self.root / output).write_text('previous artifact\n')
            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                   '--top_module', 'Network', '--output', 'result.pdl',
                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
            self.assertIn('reset mux path polarity', result.stdout + result.stderr)
            for output in outputs:
                self.assertEqual((self.root / output).read_text(), 'previous artifact\n')

    def test_trst_mux_path_polarity_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for consumer in ('ToTRSTPort out { Source ~route; }',
                         'Instance sink Of Sink { InputPort trst = ~route; }'):
            (self.root / 'source.icl').write_text(
                'Module Sink { TRSTPort trst; } Module Network { TRSTPort trst; '
                "DataInPort mode; DataMux route SelectedBy mode { 1'b0: trst; 1'b1: 1'b1; } " +
                consumer + ' }')
            for output in outputs:
                (self.root / output).write_text('previous artifact\n')
            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                   '--top_module', 'Network', '--output', 'result.pdl',
                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
            self.assertIn('TRST mux path polarity', result.stdout + result.stderr)
            for output in outputs:
                self.assertEqual((self.root / output).read_text(), 'previous artifact\n')

    def test_control_mux_identity_paths_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for family in ('CaptureEn', 'UpdateEn', 'TMS'):
            port = family + 'Port'
            for consumer in (f'To{port} out {{ Source ~route; }}',
                             'Instance sink Of Sink { InputPort ctl = ~route; }'):
                (self.root / 'source.icl').write_text(
                    f'Module Sink {{ {port} ctl; }} Module Network {{ {port} ctl; '
                    "DataInPort mode; DataMux route SelectedBy mode { 1'b0: ctl; 1'b1: 1'b0; } " +
                    consumer + ' }')
                for output in outputs:
                    (self.root / output).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(f'{family} mux path polarity', result.stdout + result.stderr)
                for output in outputs:
                    self.assertEqual((self.root / output).read_text(), 'previous artifact\n')

    def test_control_output_source_scope_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for family in ('Reset', 'TCK', 'CaptureEn', 'ShiftEn', 'UpdateEn', 'TMS', 'TRST'):
            port = family + 'Port'
            for output in (False, True):
                if output and family == 'TCK':
                    continue
                consumer = (f'To{port} out {{ Source wrapped; }}' if output else
                            'Instance sink Of Sink { InputPort ctl = wrapped; }')
                (self.root / 'source.icl').write_text(
                    f'Module Sink {{ {port} ctl; }} Module Network {{ {port} incoming; '
                    f'To{port} producer {{ Source incoming; }} Alias wrapped = producer; ' +
                    consumer + ' }')
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn('output must be referenced from an instance',
                              result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')



    def test_flat_ir_selector_scope_preserves_outputs(self):
        (self.root / 'source.icl').write_text(
            'Module Leaf { TMSPort tms; ToIRSelectPort ir; } '
            'Module Owner { TMSPort tms; ToIRSelectPort ir; Alias wrapped = ir; '
            'Instance leaf Of Leaf { InputPort tms = tms; } } '
            "Module Network { ScanInPort si; ShiftEnPort se; "
            "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
            "ScanOutPort so { Source r; } Instance owner Of Owner { InputPort tms = 1'b0; } "
            "ScanMux unused SelectedBy owner.ir { 1'b0: si; 1'b1: si; } "
            "ScanInterface client { Port si; Port so; Port se; } }")
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                      '--top_module', 'Network', '--output', 'result.pdl', '--debug')
        flat = (self.root / 'debug/Network.icl').read_text()
        old = 'SelectedBy n' + 'owner.ir'.encode().hex() + ' {'
        self.assertIn(old, flat)
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for source, diagnostic in (('owner.leaf.ir', 'reference scope'),
                                    ('owner.wrapped', 'hierarchical source')):
            with self.subTest(source=source):
                (self.root / 'invalid.icl').write_text(
                    flat.replace(old, 'SelectedBy n' + source.encode().hex() + ' {'))
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'invalid.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_ir_select_owner_controls_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for declarations, bindings, diagnostic in (
                ('', '', 'exactly one TMSPort declaration'),
                ('TMSPort a; TMSPort b;', "InputPort a = 1'b0; InputPort b = 1'b0;",
                 'exactly one TMSPort declaration'),
                ('TMSPort a; TRSTPort b; TRSTPort c;',
                 "InputPort a = 1'b0; InputPort b = 1'b1; InputPort c = 1'b1;",
                 'at most one TRSTPort declaration')):
            with self.subTest(declarations=declarations):
                (self.root / 'source.icl').write_text(
                    "Module IrOwner { ToIRSelectPort selector; " + declarations + " } "
                    "Module Network { ScanInPort si; ShiftEnPort se; "
                    "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
                    "ScanOutPort so { Source r; } Instance owner Of IrOwner { " + bindings + " } "
                    "ScanInterface client { Port si; Port so; Port se; } }")
                for path in outputs:
                    (self.root / path).write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for path in outputs:
                    self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_onehot_scan_source_scope_preserves_outputs(self):
        (self.root / 'source.icl').write_text(
            "Module Network { ScanInPort si; ShiftEnPort se; "
            "ScanRegister r { ScanInSource si; ResetValue 1'b0; } "
            "ScanOutPort producer { Source r; Enable 1'b1; } "
            "Alias wrapped = producer; OneHotScanGroup group { Port wrapped; } "
            "ScanInterface client { Port si; Port producer; Port se; } }")
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for path in outputs:
            (self.root / path).write_text('previous artifact\n')
        result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                               '--top_module', 'Network', '--output', 'result.pdl',
                               '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
        self.assertIn('output must be referenced from an instance', result.stdout + result.stderr)
        for path in outputs:
            self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_ordinary_output_source_scope_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        (self.root / 'debug').mkdir()
        outputs = ('result.pdl', 'reset.pdl', 'debug/Network.icl')
        for output, incoming in (('DataOutPort', 'DataInPort'), ('ToSelectPort', 'DataInPort'),
                                 ('ScanOutPort', 'ScanInPort'), ('ToClockPort', 'ClockPort'),
                                 ('ToTCKPort', 'ClockPort')):
            consumer = ('ToClockPort out { Source wrapped; }' if incoming == 'ClockPort' else
                        'Instance sink Of Sink { InputPort ctl = wrapped; }')
            (self.root / 'source.icl').write_text(
                f'Module Sink {{ {incoming} ctl; }} Module Network {{ {incoming} incoming; '
                f'{output} producer {{ Source incoming; }} Alias wrapped = producer; ' +
                consumer + ' }')
            for path in outputs:
                (self.root / path).write_text('previous artifact\n')
            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                   '--top_module', 'Network', '--output', 'result.pdl',
                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
            self.assertIn('output must be referenced from an instance', result.stdout + result.stderr)
            for path in outputs:
                self.assertEqual((self.root / path).read_text(), 'previous artifact\n')

    def test_scan_control_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        for family, diagnostic in [('CaptureEn', 'capture-enable'),
                                   ('ShiftEn', 'shift-enable'), ('UpdateEn', 'update-enable')]:
            for source_kind in ('TCK', 'Clock', 'Reset', 'ScanIn', 'CaptureEn', 'ShiftEn', 'UpdateEn'):
                if source_kind == family:
                    continue
                for consumer in (f'To{family}Port out {{ Source wrapped; }}',
                                 'Instance child Of Child { InputPort ctl = wrapped; }'):
                    (self.root / 'source.icl').write_text(
                        f'Module Child {{ {family}Port ctl; }} Module Network {{ {source_kind}Port source; '
                        'Alias wrapped = source; ' + consumer + ' }')
                    (self.root / 'result.pdl').write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl', ok=False)
                    self.assertIn(diagnostic + ' or data signal', result.stdout + result.stderr)
                    self.assertEqual((self.root / 'result.pdl').read_text(), 'previous artifact\n')

    def test_tms_trst_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        for family in ('TMS', 'TRST'):
            for source_kind in ('TCK', 'Clock', 'Reset', 'ScanIn', 'CaptureEn', 'ShiftEn', 'UpdateEn', 'TMS', 'TRST'):
                if source_kind == family:
                    continue
                for consumer in (f'To{family}Port out {{ Source wrapped; }}',
                                 'Instance child Of Child { InputPort ctl = wrapped; }'):
                    (self.root / 'source.icl').write_text(
                        f'Module Child {{ {family}Port ctl; }} Module Network {{ {source_kind}Port source; '
                        'Alias wrapped = source; ' + consumer + ' }')
                    (self.root / 'result.pdl').write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl', ok=False)
                    self.assertIn(family + ' or data signal', result.stdout + result.stderr)
                    self.assertEqual((self.root / 'result.pdl').read_text(), 'previous artifact\n')

    def test_concat_scan_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for family in ('TCK', 'Clock', 'Reset', 'CaptureEn', 'ShiftEn', 'UpdateEn', 'TMS', 'TRST'):
            for consumer in ('ScanOutPort out { Source wrapped; }',
                             'Instance child Of Child { InputPort si = wrapped; }',
                             "ScanMux mux SelectedBy 1'b0 { 1'b0 : wrapped; }"):
                with self.subTest(family=family, consumer=consumer):
                    (self.root / 'source.icl').write_text(
                        'Module Child { ScanInPort si; ScanOutPort so { Source si; } } '
                        f'Module Network {{ {family}Port source; Alias wrapped = source; ' + consumer + ' }')
                    for artifact in artifacts:
                        artifact.write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl',
                                           '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                    self.assertIn('scan or data signal', result.stdout + result.stderr)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_bare_scan_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        declarations = ['DataInPort source;', 'SelectPort source;',
                        "DataOutPort source { Source 1'b0; }",
                        "ToSelectPort source { Source 1'b0; }",
                        "DataRegister source { WriteDataSource 1'b0; WriteEnSource 1'b1; }",
                        "LogicSignal source { 1'b0; }",
                        "DataMux source SelectedBy 1'b0 { 1'b0 : 1'b0; }",
                        'Instance data Of Data; OneHotDataGroup source { Port data.out; }']
        declarations += [family + 'Port source;' for family in
                         ('TCK', 'Clock', 'Reset', 'CaptureEn', 'ShiftEn', 'UpdateEn', 'TMS', 'TRST')]
        for declaration in declarations:
            for reference in ('source', 'wrapped'):
                with self.subTest(declaration=declaration, reference=reference):
                    (self.root / 'source.icl').write_text(
                        "Module Data { DataOutPort out { Source 1'b0; Enable 1'b1; } } "
                        'Module Network { ' + declaration + ' Alias wrapped = source; '
                        'ScanRegister target { ScanInSource ' + reference + '; } '
                        'ScanOutPort so { Source target; } }')
                    for artifact in artifacts:
                        artifact.write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl',
                                           '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                    self.assertIn('requires a scan signal', result.stdout + result.stderr)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_alias_scan_register_taps(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for bounds, middle in (('[3:0]', 2), ('[0:3]', 1)):
            for alias in (f'Alias wrapped = reg[{middle}];',
                          f'Alias first = reg[{middle}]; Alias wrapped = ~first;',
                          f'Alias first[1:0] = reg[{middle}], si; Alias wrapped = first[1];'):
                for consumer in ('ScanOutPort so { Source wrapped; }',
                                 'ScanRegister target { ScanInSource wrapped; }'):
                    with self.subTest(bounds=bounds, alias=alias, consumer=consumer):
                        (self.root / 'source.icl').write_text(
                            'Module Network { ScanInPort si; ScanRegister reg' + bounds +
                            ' { ScanInSource si; } ' + alias + consumer + ' }')
                        for artifact in artifacts:
                            artifact.write_text('previous artifact\n')
                        result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                               '--top_module', 'Network', '--output', 'result.pdl',
                                               '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                        self.assertIn('rightmost bit', result.stdout + result.stderr)
                        for artifact in artifacts:
                            self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_address_port_source_kinds(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for family in ('Address', 'WriteEn', 'ReadEn'):
            sources = [(kind, kind + 'Port source;') for kind in
                       ('Address', 'WriteEn', 'ReadEn', 'TCK', 'Clock', 'Reset',
                        'CaptureEn', 'ShiftEn', 'UpdateEn', 'TMS', 'TRST', 'ScanIn', 'Select')
                       if kind != family]
            sources += [('constant ' + value, '')
                        for value in ("1'b0", "1'b1", "1'bx")]
            sources += [('data register', "DataRegister source { WriteDataSource 1'b0; WriteEnSource 1'b1; }"),
                        ('logic', "LogicSignal source { 1'b0; }"),
                        ('data mux', "DataMux source SelectedBy 1'b0 { 1'b0 : 1'b0; }"),
                        ('select output', "ToSelectPort source { Source 1'b0; }"),
                        ('data group', 'Instance proxy Of Proxy; OneHotDataGroup source { Port proxy.out; }')]
            for source_kind, declaration in sources:
                with self.subTest(family=family, source_kind=source_kind):
                    reference = 'wrapped' if declaration else source_kind[len('constant '):]
                    alias = 'Alias wrapped = source;' if declaration else ''
                    (self.root / 'source.icl').write_text(
                        "Module Proxy { DataOutPort out { Source 1'b0; Enable 1'b1; } } "
                        f'Module Child {{ {family}Port ctl; }} Module Network {{ '
                        + declaration + alias + ' Instance child Of Child { InputPort ctl = '
                        + reference + '; } }')
                    for artifact in artifacts:
                        artifact.write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl',
                                           '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                    self.assertIn(family + 'Port, DataInPort, DataOutPort or ScanRegister',
                                  result.stdout + result.stderr)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_direct_control_data_drivers_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        declarations = ('DataInPort src;', 'DataInPort data; LogicSignal src { data; }',
                        'DataRegister src { WriteDataSource 0; WriteEnSource 0; ResetValue 0; }')
        for family in ('Reset', 'TMS', 'TRST'):
            for output in (False, True):
                for declaration in declarations:
                    for signal in ('src', 'wrapped'):
                        with self.subTest(family=family, output=output, declaration=declaration, signal=signal):
                            child = '' if output else f'Module Child {{ {family}Port ctl; }} '
                            consumer = (f'To{family}Port out {{ Source {signal}; }}' if output else
                                        f'Instance child Of Child {{ InputPort ctl = {signal}; }}')
                            (self.root / 'source.icl').write_text(
                                child + 'Module Network { ' + declaration +
                                ' Alias wrapped = src; ' + consumer + ' }')
                            for artifact in artifacts:
                                artifact.write_text('previous artifact\n')
                            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                                   '--top_module', 'Network', '--output', 'result.pdl',
                                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                            self.assertIn('requires a direct DataMux data driver', result.stdout + result.stderr)
                            for artifact in artifacts:
                                self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_typed_control_inversion_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for family in ('TCK', 'TMS', 'TRST', 'CaptureEn', 'ShiftEn', 'UpdateEn'):
            forwarded = ('ToTCKPort out;' if family == 'TCK' else
                         f'To{family}Port out {{ Source ctl; }}')
            modules = (f'Module Driver {{ {family}Port ctl; {forwarded} }} '
                       f'Module Sink {{ {family}Port ctl; }} ')
            for output in ((False,) if family == 'TCK' else (False, True)):
                for producer in ('ctl', 'driver.out'):
                    for signal in ('~' + producer, 'odd'):
                        with self.subTest(family=family, output=output, producer=producer, signal=signal):
                            consumer = (f'To{family}Port out {{ Source {signal}; }}' if output else
                                        f'Instance sink Of Sink {{ InputPort ctl = {signal}; }}')
                            (self.root / 'source.icl').write_text(
                                modules + f'Module Network {{ {family}Port ctl; '
                                'Instance driver Of Driver { InputPort ctl = ctl; } '
                                f'Alias odd = ~{producer}; ' + consumer + ' }')
                            for artifact in artifacts:
                                artifact.write_text('previous artifact\n')
                            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                                   '--top_module', 'Network', '--output', 'result.pdl',
                                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                            self.assertIn('requires a non-inverted typed control source',
                                          result.stdout + result.stderr)
                            for artifact in artifacts:
                                self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_reset_mux_input_structure_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for family in ('Reset', 'TMS', 'TRST'):
            for output in (False, True):
                for rows in ("2'd0 : d0; 2'd1 : d1;",
                             "2'd0 : 1'b0; 2'd1 : 1'b1;",
                             "2'd0 : ctl; 2'd1 : d0; 2'd2 : d1;"):
                    for signal in ('mux', 'wrapped'):
                        with self.subTest(family=family, output=output, rows=rows, signal=signal):
                            child = '' if output else f'Module Child {{ {family}Port ctl; }} '
                            consumer = (f'To{family}Port out {{ Source {signal}; }}' if output else
                                        f'Instance child Of Child {{ InputPort ctl = {signal}; }}')
                            (self.root / 'source.icl').write_text(
                                child + f'Module Network {{ {family}Port ctl; '
                                'DataInPort mode[1:0]; DataInPort d0; DataInPort d1; '
                                f'DataMux mux SelectedBy mode {{ {rows} }} '
                                'Alias wrapped = ~mux; ' + consumer + ' }')
                            for artifact in artifacts:
                                artifact.write_text('previous artifact\n')
                            result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                                   '--top_module', 'Network', '--output', 'result.pdl',
                                                   '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                            self.assertIn('requires a corresponding control path and at most two data inputs',
                                          result.stdout + result.stderr)
                            for artifact in artifacts:
                                self.assertEqual(artifact.read_text(), 'previous artifact\n')

        for family in ('Reset', 'TMS', 'TRST'):
            for output in (False, True):
                child = '' if output else f'Module Child {{ {family}Port ctl; }} '
                consumer = (f'To{family}Port out {{ Source mux; }}' if output else
                            'Instance child Of Child { InputPort ctl = mux; }')
                (self.root / 'source.icl').write_text(
                    child + f'Module Network {{ {family}Port ctl; '
                    'DataInPort mode[1:0]; DataInPort d0; DataInPort d1; '
                    "DataMux local SelectedBy mode[0] { 1'b0 : d0; 1'b1 : d1; } "
                    "DataMux unused SelectedBy mode { 2'd0 : ctl; 2'd1 : d0; 2'd2 : d1; } "
                    "DataMux mux SelectedBy mode[1] { 1'b0 : local; 1'b1 : ctl; } " + consumer + ' }')
                self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                              '--top_module', 'Network', '--output', 'result.pdl', '--debug')
                expected = (self.root / 'result.pdl').read_bytes()
                for model, pdl in (('debug/Network.icl', 'source.pdl'), ('source.icl', 'result.pdl')):
                    self.run_tool('--icl', model, '--pdl', pdl, '--top_module', 'Network',
                                  '--output', 'again.pdl')
                    self.assertEqual((self.root / 'again.pdl').read_bytes(), expected)

    def test_capture_update_mux_structure_preserves_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        for family in ('CaptureEn', 'UpdateEn'):
            prefix = (f'Module Network {{ {family}Port src; {family}Port other; '
                      'DataInPort data; DataInPort mode[1:0]; Alias wrapped = src; ')
            output = f'To{family}Port out {{ Source mux; }} }}'
            models = {
                'one force': prefix + "DataMux mux SelectedBy mode { 0 : 1'b1; 1 : src; } " + output,
                'unknown force': prefix + "DataMux mux SelectedBy mode { 0 : 1'bx; 1 : src; } " + output,
                'extra data': prefix + "DataMux mux SelectedBy mode { 0 : 1'b0; 1 : src; 2 : data; } " + output,
                'extra control': prefix + "DataMux mux SelectedBy mode { 0 : 1'b0; 1 : src; 2 : other; } " + output,
                'inverted distinct control': prefix + "DataMux mux SelectedBy mode { 0 : 1'b0; 1 : src; 2 : ~wrapped; } " + output,
                'outer chain': (prefix + "DataMux inner SelectedBy mode { 0 : 1'b0; 1 : src; } "
                                "Alias forwarded = inner; DataMux mux SelectedBy mode { 0 : 1'b1; 1 : forwarded; } " + output),
                'unused gate': prefix + "DataMux mux SelectedBy mode { 0 : 1'b1; 1 : src; } }",
            }
            for label, source in models.items():
                with self.subTest(family=family, label=label):
                    (self.root / 'source.icl').write_text(source)
                    for artifact in artifacts:
                        artifact.write_text('previous artifact\n')
                    result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                           '--top_module', 'Network', '--output', 'result.pdl',
                                           '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                    self.assertIn('requires zero and one corresponding control input',
                                  result.stdout + result.stderr)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_mux_expansion_and_string_codes_preserve_outputs(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        models = {}
        for kind in ('DataMux', 'ScanMux', 'ClockMux'):
            rows = ' '.join(f'{code} : data;' for code in range(65))
            models[kind + ' source expansion'] = (
                'Module Network { DataInPort data[65535:0]; DataInPort mode[6:0]; '
                f'{kind} mux[65535:0] SelectedBy mode {{ {rows} }} }}',
                'mux expansion bit limit exceeded')
            models[kind + ' string code'] = (
                'Module Network { Parameter CODE = "0"; DataInPort mode; '
                f'{kind} mux SelectedBy mode {{ $CODE : 0; }} }}',
                'mux selector code must be numeric')
        models['code expansion'] = (
            'Module Network { DataInPort mode[1048575:0]; '
            'DataMux mux SelectedBy mode { 0 | 1 | 2 : 0; } }',
            'mux expansion bit limit exceeded')
        models['padded source'] = (
            'Module Network { DataInPort mode[1048574:0]; '
            'DataMux mux[4:0] SelectedBy mode { 0 | 1 | 2 : 0; } }',
            'mux expansion bit limit exceeded')
        models['instance aggregate'] = (
            'Module Child { DataInPort mode[524287:0]; '
            'DataMux mux SelectedBy mode { 0 | 1 | 2 : 0; } } '
            'Module Network { Instance a Of Child; Instance b Of Child; }',
            'mux expansion bit limit exceeded')
        for label, (source, diagnostic) in models.items():
            with self.subTest(label=label):
                (self.root / 'source.icl').write_text(source)
                for artifact in artifacts:
                    artifact.write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn(diagnostic, result.stdout + result.stderr)
                for artifact in artifacts:
                    self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_data_mux_impossible_sources(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        declarations = [kind + 'Port source;' for kind in
                        ('TCK', 'Clock', 'ShiftEn', 'ScanIn', 'Address', 'WriteEn', 'ReadEn')]
        declarations += ["TCKPort owner_tck; ToTCKPort source;",
                         "ToShiftEnPort source { Source 1'b1; }",
                         'TMSPort tms; ToIRSelectPort source;']
        for declaration in declarations:
            with self.subTest(declaration=declaration):
                (self.root / 'source.icl').write_text(
                    'Module Network { ' + declaration +
                    " Alias wrapped = source; DataMux mux SelectedBy 1'b0 { 1'b0 : wrapped; } }")
                for artifact in artifacts:
                    artifact.write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn('data signal or supported control source', result.stdout + result.stderr)
                for artifact in artifacts:
                    self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_data_mux_matching_control_use(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        debug = self.root / 'debug/Network.icl'
        debug.parent.mkdir(exist_ok=True)
        artifacts = (self.root / 'result.pdl', self.root / 'reset.pdl', debug)
        models = {}
        for family in ('Reset', 'CaptureEn', 'UpdateEn', 'TMS', 'TRST'):
            body = (f'Module Network {{ DataInPort mode; {family}Port source; '
                    "DataMux mux SelectedBy mode { 1'b0 : " +
                    ("1'b1" if family == 'Reset' else "1'b0") + "; 1'b1 : source; } ")
            models[family + ' data only'] = body + 'DataOutPort observed { Source mux; } }'
            other = 'TMS' if family != 'TMS' else 'Reset'
            models[family + ' wrong family'] = (
                f'Module Child {{ {other}Port ctl; }} ' + body +
                'Instance child Of Child { InputPort ctl = mux; } }')
        prefix = ("Module Child { ResetPort ctl; } Module Network { ResetPort source; "
                  "DataInPort mode; DataMux mux SelectedBy mode { 1'b0 : 1'b1; 1'b1 : source; } ")
        for kind in ('ScanMux', 'ClockMux'):
            models[kind + ' choice'] = prefix + kind + " observed SelectedBy 1'b0 { 1'b0 : mux; } }"
        models['selector'] = (prefix + 'DataMux outer SelectedBy mux { '
                              "1'b0 : 1'b0; 1'b1 : 1'b1; } "
                              'Instance child Of Child { InputPort ctl = outer; } }')
        models['enable'] = prefix + "DataOutPort observed { Source 1'b0; Enable mux; } }"
        models['logic'] = (prefix + 'LogicSignal logic { mux; } '
                           'DataOutPort observed { Source logic; } }')
        models['data port'] = (
            'Module Forward { DataInPort d; DataOutPort out { Source d; } } ' + prefix +
            'Instance forward Of Forward { InputPort d = mux; } '
            'DataOutPort observed { Source forward.out; } }')
        models['observed vector bit'] = (
            'Module Child { ResetPort ctl; } Module Network { ResetPort source[1:0]; '
            "DataInPort mode; DataMux mux[1:0] SelectedBy mode { 1'b0 : 2'b11; 1'b1 : source; } "
            'Instance child Of Child { InputPort ctl = mux[1]; } '
            'DataOutPort observed { Source mux[0]; } }')
        for label, source in models.items():
            with self.subTest(label=label):
                (self.root / 'source.icl').write_text(source)
                for artifact in artifacts:
                    artifact.write_text('previous artifact\n')
                result = self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                                       '--top_module', 'Network', '--output', 'result.pdl',
                                       '--only_release_local_reset', 'reset.pdl', '--debug', ok=False)
                self.assertIn('matching control use', result.stdout + result.stderr)
                for artifact in artifacts:
                    self.assertEqual(artifact.read_text(), 'previous artifact\n')

    def test_inferred_control_vector_roundtrips(self):
        (self.root / 'source.pdl').write_text('iProcsForModule Network\n')
        for family in ('Reset', 'TRST', 'TMS'):
            (self.root / 'source.icl').write_text(
                f'Module Child {{ {family}Port ctl[4:5]; }} Module Network {{ '
                f'{family}Port source[7]; To{family}Port output[1:0]; Instance child Of Child; }}')
            self.run_tool('--icl', 'source.icl', '--pdl', 'source.pdl',
                          '--output', 'result.pdl', '--debug')
            self.run_tool('--icl', 'debug/Network.icl', '--pdl', 'source.pdl',
                          '--output', 'again.pdl')

    def test_round_trips(self):
        result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--debug", "--log", "run.log")
        self.assertIn("warning", result.stdout)
        self.assertIn("out/Network.pdl", result.stdout)
        self.assertEqual((self.root / "run.log").read_text(), result.stdout)
        original = (self.root / "out/Network.pdl").read_text()
        self.assertNotIn("iProc ", original)
        self.assertNotIn("iCall ", original)
        self.assertIn("iWrite gate 0b1", original)
        flat = self.root / "out/debug/Network.icl"
        first_flat = flat.read_text()
        self.run_tool("--icl", flat, "--pdl", "source.pdl", "--output", "again/result.pdl", "--debug")
        self.assertEqual(original, (self.root / "again/result.pdl").read_text())
        self.assertEqual(first_flat, (self.root / "again/debug/Network.icl").read_text())
        self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "replay.pdl")
        self.assertEqual(original, (self.root / "replay.pdl").read_text())

    def test_primary_input_one_hot_write_round_trips(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/one_hot_width.icl"
        for top, value in (("EqualWidthProbe", "0x96"),
                           ("WidthProbe", "0bXXXXXXXX10010110"),
                           ("AscendingWidthProbe", "0bXXXXXXXX10010110")):
            with self.subTest(top=top):
                (self.root / "source.pdl").write_text(
                    f"iProcsForModule {top}\niWrite observed {value}\niApply\n")
                inputs = ("--icl", fixture, "--top_module", top)
                self.run_tool(*inputs, "--pdl", "source.pdl", "--output", "result.pdl",
                              "--debug", "--only_release_local_reset", "reset.pdl")
                output = (self.root / "result.pdl").read_text()
                self.assertIn("iWrite data 0b10010110\n", output)
                self.assertIn("iWrite enable 0b1\n", output)
                self.assertEqual((self.root / "reset.pdl").read_bytes(),
                                 (self.root / "source.pdl").read_bytes())
                self.run_tool(*inputs, "--pdl", "result.pdl", "--output", "again.pdl")
                self.assertEqual(output, (self.root / "again.pdl").read_text())
                flat = self.root / f"debug/{top}.icl"
                flat_bytes = flat.read_bytes()
                self.run_tool("--icl", flat, "--pdl", "source.pdl", "--output", "flat/result.pdl", "--debug")
                self.assertEqual(output, (self.root / "flat/result.pdl").read_text())
                self.assertEqual(flat_bytes, (self.root / f"flat/debug/{top}.icl").read_bytes())
        for top in ("WidthProbe", "AscendingWidthProbe"):
            for value in ("0x96", "0xff96", "0b10010110XXXXXXXX"):
                with self.subTest(top=top, rejected=value):
                    (self.root / "source.pdl").write_text(
                        f"iProcsForModule {top}\niWrite observed {value}\niApply\n")
                    original = b"previous output\n"
                    (self.root / "result.pdl").write_bytes(original)
                    failure = self.run_tool("--icl", fixture, "--top_module", top,
                                            "--pdl", "source.pdl", "--output", "result.pdl", ok=False)
                    self.assertIn("cannot justify", failure.stdout)
                    self.assertEqual((self.root / "result.pdl").read_bytes(), original)

    def test_deep_alias_and_pdl_targets_round_trip(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        (self.root / "source.icl").write_bytes(fixture.read_bytes())
        (self.root / "source.pdl").write_text(
            "iProcsForModule ConnectionHierarchy\niReset\niWrite deep 5\niApply\n"
            "iRead deep_port 5\niRead middle.leaf.value 5\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        expected = (self.root / "result.pdl").read_bytes()
        self.assertIn(b"iWrite middle.leaf.value 0b0101", expected)
        flat = self.root / "debug/ConnectionHierarchy.icl"
        self.run_tool("--icl", flat, "--pdl", "source.pdl",
                      "--output", "flat/result.pdl", "--debug")
        self.assertEqual((self.root / "flat/result.pdl").read_bytes(), expected)
        self.assertEqual((self.root / "flat/debug/ConnectionHierarchy.icl").read_bytes(),
                         flat.read_bytes())
        self.run_tool("--icl", "source.icl", "--pdl", "result.pdl", "--output", "again.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), expected)

    def test_invalid_direct_hierarchy_preserves_outputs(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        source = fixture.read_text()
        (self.root / "source.pdl").write_text("iProcsForModule ConnectionHierarchy\niNote hierarchy\n")
        for target in ("child.value", "child.local", "child.data", "middle.leaf.q"):
            with self.subTest(target=target):
                position = source.rfind("}")
                invalid = source[:position] + f"DataOutPort bad[3:0] {{ Source {target}; }}\n" + source[position:]
                (self.root / "source.icl").write_text(invalid)
                (self.root / "result.pdl").write_text("preserve pattern\n")
                (self.root / "reset.pdl").write_text("preserve reset\n")
                debug = self.root / "debug/ConnectionHierarchy.icl"
                debug.parent.mkdir(exist_ok=True)
                debug.write_text("preserve debug\n")
                result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                       "--output", "result.pdl", "--only_release_local_reset", "reset.pdl",
                                       "--debug", ok=False)
                self.assertIn("source.icl:", result.stdout)
                self.assertIn("multi-level hierarchy is allowed only in Alias"
                              if target == "middle.leaf.q" else "must name an output port",
                              result.stdout)
                self.assertEqual((self.root / "result.pdl").read_text(), "preserve pattern\n")
                self.assertEqual((self.root / "reset.pdl").read_text(), "preserve reset\n")
                self.assertEqual(debug.read_text(), "preserve debug\n")

    def test_local_and_child_output_alias_chains_round_trip(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        source = fixture.read_text()
        position = source.rfind("}")
        source = source[:position] + (
            "Alias first[3:0] = child.q; Alias second[3:0] = first;\n"
            "DataOutPort via_alias[3:0] { Source second; }\n") + source[position:]
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text(
            "iProcsForModule ConnectionHierarchy\niReset\niWrite child.value 5\niApply\n"
            "iRead second 5\niRead via_alias 5\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        expected = (self.root / "result.pdl").read_bytes()
        self.assertIn(b"iWrite child.value 0b0101", expected)
        flat = self.root / "debug/ConnectionHierarchy.icl"
        self.run_tool("--icl", flat, "--pdl", "source.pdl",
                      "--output", "flat/result.pdl", "--debug")
        self.assertEqual((self.root / "flat/result.pdl").read_bytes(), expected)
        self.assertEqual((self.root / "flat/debug/ConnectionHierarchy.icl").read_bytes(),
                         flat.read_bytes())
        self.run_tool("--icl", "source.icl", "--pdl", "result.pdl", "--output", "again.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), expected)

    def test_alias_instance_boundaries_preserve_outputs(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        source = fixture.read_text()
        (self.root / "source.pdl").write_text("iProcsForModule ConnectionHierarchy\niNote alias\n")
        for target in ("child.value", "child.data", "child.local"):
            for wrapped in (False, True):
                with self.subTest(target=target, wrapped=wrapped):
                    extra = f"Alias a[3:0] = {target}; "
                    extra += ("Alias b[3:0] = a; DataOutPort bad[3:0] { Source b; }"
                              if wrapped else "DataOutPort bad[3:0] { Source a; }")
                    position = source.rfind("}")
                    (self.root / "source.icl").write_text(source[:position] + extra + source[position:])
                    debug = self.root / "debug/ConnectionHierarchy.icl"
                    debug.parent.mkdir(exist_ok=True)
                    artifacts = (self.root / "result.pdl", self.root / "reset.pdl", debug)
                    for artifact in artifacts:
                        artifact.write_text("preserve " + artifact.name + "\n")
                    result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                           "--output", "result.pdl", "--only_release_local_reset", "reset.pdl",
                                           "--debug", ok=False)
                    self.assertIn("source.icl:", result.stdout)
                    self.assertIn("only available to aliases or PDL", result.stdout)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), "preserve " + artifact.name + "\n")

    def test_hidden_alias_wrappers_round_trip(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        source = fixture.read_text()
        position = source.rfind("}")
        source = source[:position] + (
            "Alias second[3:0] = ~first[0:3]; Alias first[3:0] = child.value;\n") + source[position:]
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text(
            "iProcsForModule ConnectionHierarchy\niReset\niWrite second 1\niApply\n"
            "iRead child.value 7\niRead second 1\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "result.pdl", "--debug")
        expected = (self.root / "result.pdl").read_bytes()
        self.assertIn(b"iWrite child.value 0b0111", expected)
        flat = self.root / "debug/ConnectionHierarchy.icl"
        self.run_tool("--icl", flat, "--pdl", "source.pdl", "--output", "flat/result.pdl")
        self.assertEqual((self.root / "flat/result.pdl").read_bytes(), expected)
        self.run_tool("--icl", "source.icl", "--pdl", "result.pdl", "--output", "again.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), expected)

    def test_deep_alias_consumers_preserve_outputs(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/connection_hierarchy.icl"
        source = fixture.read_text()
        (self.root / "source.pdl").write_text("iProcsForModule ConnectionHierarchy\niNote alias\n")
        for extra in ("DataOutPort bad[3:0] { Source deep; }",
                      "DataOutPort bad[3:0] { Source deep_port; }",
                      "Alias wrapper[3:0] = deep;",
                      "Alias mixed[7:0] = child.q, middle.leaf.value; "
                      "DataOutPort bad[3:0] { Source mixed[7:4]; }"):
            for forward in (False, True):
                with self.subTest(extra=extra, forward=forward):
                    position = source.index("  Alias deep[") if forward else source.rfind("}")
                    (self.root / "source.icl").write_text(source[:position] + extra + source[position:])
                    debug = self.root / "debug/ConnectionHierarchy.icl"
                    debug.parent.mkdir(exist_ok=True)
                    artifacts = (self.root / "result.pdl", self.root / "reset.pdl", debug)
                    for artifact in artifacts:
                        artifact.write_text("preserve " + artifact.name + "\n")
                    result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                           "--output", "result.pdl", "--only_release_local_reset", "reset.pdl",
                                           "--debug", ok=False)
                    self.assertIn("source.icl:", result.stdout)
                    self.assertIn("multi-level alias", result.stdout)
                    for artifact in artifacts:
                        self.assertEqual(artifact.read_text(), "preserve " + artifact.name + "\n")

    def test_scan_output_rightmost_round_trips(self):
        for bounds, bit in (("[3:0]", 0), ("[0:3]", 3)):
            for inversion in ("", "~"):
                with self.subTest(bounds=bounds, inversion=inversion):
                    (self.root / "source.icl").write_text(
                        f"Module ScanOutput {{ ScanInPort si; ScanRegister r{bounds} "
                        "{ ScanInSource si; CaptureSource r; ResetValue 0; } "
                        f"ScanOutPort so {{ Source {inversion}r[{bit}]; }} "
                        "DataOutPort middle { Source r[2]; } }\n")
                    (self.root / "source.pdl").write_text(
                        "iProcsForModule ScanOutput\niReset\niWrite r[2] 1\niApply\n"
                        "iRead r[2] 1\niApply\n")
                    self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                  "--output", "result.pdl", "--debug")
                    expected = (self.root / "result.pdl").read_bytes()
                    self.assertIn(b"iWrite r ", expected)
                    flat = self.root / "debug/ScanOutput.icl"
                    self.run_tool("--icl", flat, "--pdl", "source.pdl",
                                  "--output", "flat/result.pdl", "--debug")
                    self.assertEqual((self.root / "flat/result.pdl").read_bytes(), expected)
                    self.assertEqual((self.root / "flat/debug/ScanOutput.icl").read_bytes(),
                                     flat.read_bytes())
                    self.run_tool("--icl", "source.icl", "--pdl", "result.pdl",
                                  "--output", "again.pdl")
                    self.assertEqual((self.root / "again.pdl").read_bytes(), expected)

    def test_invalid_scan_output_preserves_outputs(self):
        cases = (("[3:0]", "", "r[2]"), ("[0:3]", "", "~r[0]"),
                 ("[3:0]", "[3:0]", "r"), ("[0:3]", "[1:0]", "r[2:3]"),
                 ("[3:0]", "[1:0]", "r[0], r[2]"))
        (self.root / "source.pdl").write_text("iProcsForModule ScanOutput\niNote source\n")
        for bounds, output_bounds, source in cases:
            with self.subTest(bounds=bounds, source=source):
                (self.root / "source.icl").write_text(
                    f"Module ScanOutput {{ ScanInPort si; ScanRegister r{bounds} "
                    "{ ScanInSource si; } "
                    f"ScanOutPort so{output_bounds} {{ Source {source}; }} }}\n")
                debug = self.root / "debug/ScanOutput.icl"
                debug.parent.mkdir(exist_ok=True)
                artifacts = (self.root / "result.pdl", self.root / "reset.pdl", debug)
                for artifact in artifacts:
                    artifact.write_text("preserve " + artifact.name + "\n")
                result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                       "--output", "result.pdl", "--only_release_local_reset", "reset.pdl",
                                       "--debug", ok=False)
                self.assertIn("source.icl:", result.stdout)
                self.assertIn("ScanOutPort Source must use the rightmost bit of r", result.stdout)
                for artifact in artifacts:
                    self.assertEqual(artifact.read_text(), "preserve " + artifact.name + "\n")

    def test_tap_active_signal_range_warning(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        source = (fixture / "simple.icl").read_text().replace("long_setup;", "long_setup[3];")
        (self.root / "source.pdl").write_text("iProcsForModule AccessTop\niReset -sync\niWrite core.r 0x59\niApply\n")
        for bit in [3, 5]:
            model = source.replace("IJTAG_OFF {", f"IJTAG_OFF {{ ActiveSignals {{ long_setup[{bit}]; }}")
            (self.root / "source.icl").write_text(model)
            result = self.run_tool("--icl", "source.icl", "--bsdl", "AccessProbe", fixture / "simple.bsdl",
                                   "--pdl", "source.pdl", "--output", "result.pdl")
            self.assertEqual(result.stdout.count("6.4.17"), int(bit != 3), result.stdout)
            if bit != 3:
                self.assertIn("source.icl:26:33: warning:", result.stdout)

    def test_tap_round_trips(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        for name in ("simple.icl", "simple.bsdl"):
            (self.root / name).write_bytes((fixture / name).read_bytes())
        (self.root / "source.pdl").write_text(
            "iProcsForModule AccessTop\niReset -sync\niWrite core.r 0x59\niApply -together\n"
            "iRunLoop 0x100000000 -tck\niRunLoop -tck 0b11\niRunLoop 0\n"
            "iRead core.r 0x59\niWrite core.r 0xa6\niApply\n")
        inputs = ("--icl", "simple.icl", "--bsdl", "AccessProbe", "simple.bsdl")
        self.run_tool(*inputs, "--pdl", "source.pdl", "--debug", "--only_release_local_reset", "reset.pdl")
        self.assertEqual((self.root / "reset.pdl").read_bytes(), (self.root / "source.pdl").read_bytes())
        original = (self.root / "out/AccessTop.pdl").read_text()
        self.assertIn("iReset -sync\n", original)
        self.assertEqual(original.count("iApply -together"), 1)
        self.assertIn("iRunLoop 4294967296 -tck\n", original)
        self.assertIn("iRunLoop 3 -tck\n", original)
        self.assertIn("iRunLoop 0 -tck\n", original)
        self.assertIn("iWrite core.r 0b01011001", original)
        self.assertNotIn("__", original)
        flat = self.root / "out/debug/AccessTop.icl"
        self.run_tool("--icl", flat, "--pdl", "source.pdl", "--output", "again/result.pdl", "--debug")
        self.assertEqual(original, (self.root / "again/result.pdl").read_text())
        self.assertEqual(flat.read_text(), (self.root / "again/debug/AccessTop.icl").read_text())
        self.run_tool(*inputs, "--pdl", "out/AccessTop.pdl", "--output", "replay.pdl")
        self.assertEqual(original, (self.root / "replay.pdl").read_text())
        source = (self.root / "simple.bsdl").read_bytes()
        self.run_tool(*inputs, "--pdl", "source.pdl", "--output", "simple.bsdl", ok=False)
        self.assertEqual(source, (self.root / "simple.bsdl").read_bytes())

    def test_tap_instruction_switching(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        source = (fixture / "simple.icl").read_text().replace(
            "  AccessLink tap", "  Instance other Of AccessInstrument { InputPort mode = 1'b1; }\n  AccessLink tap"
        ).replace("IJTAG_OFF { ScanInterface { core.client; } }",
                  "IJTAG_OFF { ScanInterface { other.client; } }")
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text(
            "iProcsForModule AccessTop\niReset\niWrite core.r 3\niApply\n"
            "iWrite other.r 9\niApply\niWrite core.r 5\niApply\n")
        inputs = ("--icl", "source.icl", "--bsdl", "AccessProbe", fixture / "simple.bsdl")
        self.run_tool(*inputs, "--pdl", "source.pdl")
        original = (self.root / "out/AccessTop.pdl").read_text()
        self.assertEqual(original.count("iApply"), 6)
        self.assertEqual(original.count("iWrite tap.INSTRUCTION"), 3)
        self.assertIn("iWrite other.r 0b00001001", original)
        self.run_tool(*inputs, "--pdl", "out/AccessTop.pdl", "--output", "replay.pdl")
        self.assertEqual(original, (self.root / "replay.pdl").read_text())
        (self.root / "source.pdl").write_text(
            "iProcsForModule AccessTop\niReset\niWrite core.r 3\niWrite other.r 9\niApply -together\n")
        result = self.run_tool(*inputs, "--pdl", "source.pdl", "--output", "impossible.pdl", ok=False)
        self.assertIn("iApply -together", result.stdout)
        self.assertFalse((self.root / "impossible.pdl").exists())

    def test_bsdl_arguments(self):
        for args in (("--bsdl",), ("--bsdl", "AccessProbe"),
                     ("--bsdl", "AccessProbe", "--debug"), ("--bsdl", "", "file")):
            self.assertIn("requires ENTITY FILE", self.run_tool(*args, ok=False).stdout)

    def test_apply_together_round_trips(self):
        (self.root / "source.pdl").write_text(
            "iState gate 0\niWrite gate 1\niWrite target 10\niApply -together\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--debug")
        original = (self.root / "out/Network.pdl").read_text()
        self.assertEqual(original.count("iApply"), 2)
        self.assertEqual(original.count("iApply -together"), 1)
        self.assertIn("iWrite target 0b1010", original)
        self.run_tool("--icl", "out/debug/Network.icl", "--pdl", "source.pdl", "--output", "flat.pdl")
        self.assertEqual(original, (self.root / "flat.pdl").read_text())
        self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "again.pdl")
        self.assertEqual(original, (self.root / "again.pdl").read_text())

    def test_access_together_round_trips(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_together.icl"
        (self.root / "source.icl").write_bytes(fixture.read_bytes())
        for operation in ("iWrite", "iRead"):
            with self.subTest(operation=operation):
                (self.root / "source.pdl").write_text(
                    "iState gate 0\niState a 0\niState b 0\niState c 0\n"
                    f"{operation} nested 1\n{operation} c 0\niApply\n")
                self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--debug")
                original = (self.root / "out/Network.pdl").read_text()
                self.assertEqual(original.count("iApply"), 2)
                flat = self.root / "out/debug/Network.icl"
                self.assertIn("AccessTogether;", flat.read_text())
                first_flat = flat.read_text()
                self.run_tool("--icl", flat, "--pdl", "source.pdl", "--output", "again/result.pdl", "--debug")
                self.assertEqual(original, (self.root / "again/result.pdl").read_text())
                self.assertEqual(first_flat, (self.root / "again/debug/Network.icl").read_text())
                self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "replay.pdl")
                self.assertEqual(original, (self.root / "replay.pdl").read_text())

    def test_access_together_overlapping_reads(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_together_overlap.icl"
        (self.root / "source.icl").write_bytes(fixture.read_bytes())
        (self.root / "source.pdl").write_text(
            "iState gate 0\niRead first 0\niRead second 0\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--debug")
        original = (self.root / "out/Network.pdl").read_text()
        scans = original.split("iApply")
        self.assertEqual(len(scans), 3)
        self.assertNotIn("iRead", scans[0])
        for target in ("a", "b", "c"):
            self.assertIn(f"iRead {target} 0b0", scans[1])
        self.run_tool("--icl", "out/debug/Network.icl", "--pdl", "source.pdl", "--output", "flat.pdl")
        self.assertEqual(original, (self.root / "flat.pdl").read_text())
        self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "again.pdl")
        self.assertEqual(original, (self.root / "again.pdl").read_text())

    def test_local_reset_structure_writable_targets(self):
        fixtures = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        args = ("--icl", fixtures / "nested.icl", "--local_reset_structure", "reports/reset.json")
        report = self.root / "reports/reset.json"
        self.run_tool(*args, "--log", "report.log")
        targets = json.loads(report.read_text())
        self.assertEqual(targets, {"branch": "root", "a": "branch.release", "b": "branch.release"})
        self.assertFalse((self.root / "out").exists())
        self.assertIn("reports/reset.json", (self.root / "report.log").read_text())
        self.assertIn("--local_reset_structure", self.run_tool("--help").stdout)

        # Use the returned targets in dependency order, then replay on flat ICL.
        (self.root / "write.pdl").write_text(
            "iPDLLevel 0\niProcsForModule Network\niReset\n"
            f"iWrite {targets['branch']} 1\niApply\niWrite {targets['a']} 1\niApply\n"
            "iWrite a.value 5\niApply\n")
        report.unlink()
        self.run_tool(*args, "--pdl", "write.pdl", "--debug", "--only_release_local_reset", "released.pdl")
        self.assertEqual(json.loads(report.read_text()), targets)
        self.assertEqual((self.root / "released.pdl").read_bytes(), (self.root / "write.pdl").read_bytes())
        self.run_tool("--icl", "out/debug/Network.icl", "--local_reset_structure", "flat.json")
        self.assertEqual(json.loads((self.root / "flat.json").read_text()), targets)

    def test_local_reset_structure_indexed_and_forwarded(self):
        source = """Module Leaf { ResetPort rst; }
Module Driver {
  ScanInPort si;
  ResetPort global;
  ScanRegister controls[3:0] { ScanInSource si; ResetValue 0; }
  Alias release = controls[2];
  DataMux gate SelectedBy release { 1'b0 : 1'b1; 1'b1 : global; }
  ToResetPort reset_out { Source gate; }
  ScanOutPort so { Source controls[0]; }
}
Module Sub {
  ResetPort rst;
  Instance leaf Of Leaf;
}
Module Network {
  ScanInPort si;
  ResetPort global;
  Instance driver Of Driver { InputPort si = si; InputPort global = global; }
  Instance sub Of Sub { InputPort rst = driver.reset_out; }
  Instance plain Of Leaf { InputPort rst = global; }
  ScanOutPort so { Source driver.so; }
}
"""
        (self.root / "source.icl").write_text(source)
        self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
        targets = json.loads((self.root / "reset.json").read_text())
        self.assertEqual(targets, {"sub": "driver.controls[2]", "sub.leaf": "driver.controls[2]"})
        (self.root / "write.pdl").write_text("iPDLLevel 0\niProcsForModule Network\niReset\n"
                                             f"iWrite {targets['sub']} 1\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "write.pdl")

    def test_local_reset_structure_mux_bits(self):
        (self.root / "source.icl").write_text("""Module Leaf { ResetPort rst; }
Module Network {
  ScanInPort si;
  ResetPort global;
  ScanRegister ctrl[2:1] { ScanInSource si; ResetValue 0; }
  DataMux gate[1:0] SelectedBy ctrl[2:1] {
    2'b0x : global,1'b1;
    2'b1x : global,global;
  }
  Instance plain Of Leaf { InputPort rst = gate[1]; }
  Instance gated Of Leaf { InputPort rst = gate[0]; }
  ScanOutPort so { Source ctrl[1]; }
}
""")
        self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
        targets = json.loads((self.root / "reset.json").read_text())
        self.assertEqual(targets, {"gated": "ctrl[2]"})
        (self.root / "write.pdl").write_text(f"iReset\niWrite {targets['gated']} 1\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "write.pdl")

    def test_local_reset_structure_pin_and_global(self):
        source = """Module Leaf { ResetPort rst; }
Module Network {
  ResetPort global;
  DataInPort enable;
  DataMux gate SelectedBy enable { 1'b0 : 1'b1; 1'b1 : global; }
  Instance child Of Leaf { InputPort rst = gate; }
}
"""
        for driver, expected in (("gate", {"child": "enable"}), ("global", {})):
            (self.root / "source.icl").write_text(source.replace("rst = gate", "rst = " + driver))
            self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
            self.assertEqual(json.loads((self.root / "reset.json").read_text()), expected)
        # An unconditional forwarding mux cannot change the child's reset.
        (self.root / "source.icl").write_text(source.replace("0 : 1'b1;", "0 : global;"))
        self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
        self.assertEqual(json.loads((self.root / "reset.json").read_text()), {})

    def test_local_reset_structure_independent_mux_outputs(self):
        (self.root / "source.icl").write_text("""Module Leaf { ResetPort rst; }
Module Network {
  ScanInPort si;
  ResetPort global;
  ScanRegister ctrl[2:1] { ScanInSource si; ResetValue 0; }
  DataMux gate[1:0] SelectedBy ctrl[2:1] {
    2'b00 : 1'b1,1'b1;
    2'b01 : 1'b1,global;
    2'b10 : global,1'b1;
    2'b11 : global,global;
  }
  Instance a Of Leaf { InputPort rst = gate[1]; }
  Instance b Of Leaf { InputPort rst = gate[0]; }
  ScanOutPort so { Source ctrl[1]; }
}
""")
        self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
        self.assertEqual(json.loads((self.root / "reset.json").read_text()),
                         {"a": "ctrl[2]", "b": "ctrl[1]"})

    def test_local_reset_structure_instance_pin(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/data_reset_release_replay.icl"
        args = ("--icl", fixture, "--top_module", "DataResetReleaseMixed")
        self.run_tool(*args, "--local_reset_structure", "reset.json")
        targets = json.loads((self.root / "reset.json").read_text())
        self.assertEqual(targets, {"d": "gate", "c": "d.q"})
        (self.root / "write.pdl").write_text(
            f"iReset\niWrite {targets['d']} 1\niApply\niWrite {targets['c']} 1\niApply\n")
        self.run_tool(*args, "--pdl", "write.pdl")

    def test_local_reset_structure_computed_pin(self):
        (self.root / "source.icl").write_text("""Module Leaf { ResetPort rst; }
Module Driver {
  DataInPort a;
  DataInPort b;
  LogicSignal combined { a | b; }
  DataOutPort q { Source combined; }
}
Module Network {
  DataInPort a;
  DataInPort b;
  ResetPort global;
  Instance ctrl Of Driver { InputPort a = a; InputPort b = b; }
  DataMux gate SelectedBy ctrl.q { 1'b0 : 1'b1; 1'b1 : global; }
  Instance child Of Leaf { InputPort rst = gate; }
}
""")
        (self.root / "write.pdl").write_text("iReset\niWrite ctrl.q 1\niApply\niWrite ctrl.q 0\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "write.pdl",
                      "--local_reset_structure", "reset.json")
        self.assertEqual(json.loads((self.root / "reset.json").read_text()), {"child": "ctrl.q"})

    def test_local_reset_structure_data_write_enable(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/data_reset_probe.icl"
        for enable, expected in (("enable", {"c": "release"}), ("1'b0", {})):
            with self.subTest(enable=enable):
                source = fixture.read_text().replace("WriteEnSource enable", "WriteEnSource " + enable)
                (self.root / "source.icl").write_text(source)
                self.run_tool("--icl", "source.icl", "--local_reset_structure", "reset.json")
                self.assertEqual(json.loads((self.root / "reset.json").read_text()), expected)

    def test_local_reset_structure_fixed_sources(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/data_reset_release_replay.icl"
        for source in ("1'b0", "release"):
            with self.subTest(source=source):
                # No writable storage behind the selector pin.
                text = fixture.read_text().replace("Source release;", "Source " + source + ";")
                text = text.replace("WriteDataSource data; WriteEnSource enable; ", "")
                (self.root / "fixed.icl").write_text(text)
                self.run_tool("--icl", "fixed.icl", "--top_module", "DataResetReleaseMixed",
                              "--local_reset_structure", "reset.json")
                self.assertEqual(json.loads((self.root / "reset.json").read_text()), {"d": "gate"})

    def test_local_reset_structure_fixed_register_inputs(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/data_reset_release_replay.icl"
        for old, new, writable in (
                ("InputPort enable=enable", "InputPort enable=1'b0", False),
                ("InputPort enable=enable", "InputPort enable=1'b1", True),
                ("InputPort data=data", "InputPort data=1'b0", False),
                ("WriteDataSource data", "WriteDataSource 1'b0", False),
                ("WriteDataSource data", "WriteDataSource 1'b1", True)):
            with self.subTest(new=new):
                (self.root / "source.icl").write_text(fixture.read_text().replace(old, new))
                self.run_tool("--icl", "source.icl", "--top_module", "DataResetReleaseMixed",
                              "--local_reset_structure", "reset.json")
                expected = {"c": "d.q", "d": "gate"} if writable else {"d": "gate"}
                self.assertEqual(json.loads((self.root / "reset.json").read_text()), expected)

    def test_local_reset_structure_ambiguous(self):
        fixtures = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        report = self.root / "reset.json"
        report.write_text("keep\n")
        result = self.run_tool("--icl", fixtures / "nested.icl", fixtures / "alternatives.icl",
                               "--top_module", "ResetChoice", "--local_reset_structure", "reset.json",
                               ok=False)
        self.assertIn("ambiguous", result.stdout)
        self.assertIn("child", result.stdout)
        self.assertRegex(result.stdout, r"\ba\b.*\bb\b")
        self.assertEqual(report.read_text(), "keep\n")

    def test_local_reset_structure_output_safety(self):
        option = "--local_reset_structure"
        args = ("--icl", "source.icl", option)
        report = self.root / "reset.json"
        report.write_text("prior\n")
        (self.root / "linked.json").hardlink_to(self.root / "source.icl")
        for extra, message in (
                ((), "missing value"),
                (("reset.json", option, "second.json"), "repeated option"),
                (("reset.json", "--output", "result.pdl"), "--pdl"),
                (("linked.json",), "aliases"),
                (("reset.json", "--log", "reset.json"), "aliases"),
                (("reset.json", "--pdl", "source.pdl", "--output", "reset.json"), "aliases"),
                (("new.json", "--pdl", "source.pdl", "--output", "./new.json"), "aliases"),
                (("missing/../linked.json",), "aliases"),
                (("absent/../source.icl",), "aliases"),
                (("out/Network.pdl", "--pdl", "source.pdl"), "aliases"),
                (("out/debug/Network.icl", "--pdl", "source.pdl", "--debug"), "aliases")):
            with self.subTest(extra=extra):
                self.assertIn(message, self.run_tool(*args, *extra, ok=False).stdout)
        self.assertEqual((self.root / "source.icl").read_text(), ICL)
        self.assertFalse((self.root / "new.json").exists())
        self.assertEqual(report.read_text(), "prior\n")
        (self.root / "source.pdl").write_text("iWrite unknown 1\niApply\n")
        self.run_tool(*args, "reset.json", "--pdl", "source.pdl", ok=False)
        self.assertEqual(report.read_text(), "prior\n")

    def test_local_reset_structure_new_parent_before_symlink(self):
        design = self.root / "design"
        (design / "sub").mkdir(parents=True)
        (self.root / "link").symlink_to(design / "sub")
        source = design / "network.icl"
        source.write_text(ICL)
        result = self.run_tool("--icl", source, "--local_reset_structure",
                               "missing/../link/../network.icl", ok=False)
        self.assertIn("aliases", result.stdout)
        self.assertEqual(source.read_text(), ICL)

    def test_local_reset_structure_parent_activates_link(self):
        for name in ("report", "log"):
            with self.subTest(name=name):
                source = self.root / (name + ".icl")
                source.write_text(ICL)
                path = name + "-dir/../"
                (self.root / name).symlink_to(path + source.name)
                args = [path + name, "--log", "diagnostics.log"]
                if name == "log":
                    args = ["reset.json", "--log", path + name, "--top_module", "Unknown"]
                result = self.run_tool("--icl", source, "--local_reset_structure", *args, ok=False)
                self.assertEqual(result.stdout.count("output aliases"), 1)
                self.assertEqual(source.read_text(), ICL)

    def test_local_reset_passthrough_preserves_procedures(self):
        source = (self.root / "source.pdl").read_bytes()
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--only_release_local_reset", "reset.pdl", "--debug")
        self.assertEqual((self.root / "reset.pdl").read_bytes(), source)
        original = (self.root / "out/Network.pdl").read_bytes()
        self.run_tool("--icl", "out/debug/Network.icl", "--pdl", "reset.pdl",
                      "--output", "again.pdl", "--only_release_local_reset", "again-reset.pdl")
        self.assertEqual((self.root / "again.pdl").read_bytes(), original)
        self.assertEqual((self.root / "again-reset.pdl").read_bytes(), source)
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--only_release_local_reset", "source.pdl", ok=False)
        self.assertEqual((self.root / "source.pdl").read_bytes(), source)
        (self.root / "blocked-reset").mkdir()
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--output", "out/Network.pdl", "--only_release_local_reset", "blocked-reset", ok=False)
        self.assertEqual((self.root / "out/Network.pdl").read_bytes(), original)
        (self.root / "second.pdl").write_text("iApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "second.pdl",
                      "--only_release_local_reset", "multi.pdl")
        self.assertEqual((self.root / "multi.pdl").read_bytes(), source + b"\n\niApply\n")

    def test_local_reset_passthrough_checks_reset_connections(self):
        source = """Module Child {
 ScanInPort si; ResetPort rst;
 ScanRegister r { ScanInSource si; ResetValue 1'b0; }
 ScanOutPort so { Source r; }
}
Module Network {
 ScanInPort si; ResetPort rst;
 ScanRegister release { ScanInSource si; }
 Instance child Of Child { InputPort si = release; }
 ScanOutPort so { Source child.so; }
}
"""
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text("iReset\niWrite child.r 1\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--only_release_local_reset", "reset.pdl")
        self.assertEqual((self.root / "reset.pdl").read_bytes(), (self.root / "source.pdl").read_bytes())
        for connection in ("1'bx", "loop"):
            invalid = source.replace("InputPort si = release;",
                                     f"InputPort si = release; InputPort rst = {connection};")
            if connection == "loop":
                invalid = invalid.replace(" ScanRegister release", " ToResetPort loop { Source loop; }\n ScanRegister release")
            (self.root / "source.icl").write_text(invalid)
            failure = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                                    "--only_release_local_reset", "invalid-reset.pdl", ok=False)
            self.assertIn("cycle" if connection == "loop" else "unknown local-reset",
                          failure.stdout)
            self.assertFalse((self.root / "invalid-reset.pdl").exists())
        source = source.replace(
            'ScanRegister release { ScanInSource si; }',
            "ScanRegister release { ScanInSource si; } "
            "DataMux reset_gate SelectedBy release { 1'b0 : 1'b1; 1'b1 : rst; }")
        source = source.replace("InputPort si = release;", "InputPort si = release; InputPort rst = reset_gate;")
        (self.root / "source.icl").write_text(source)
        (self.root / "reset.pdl").write_text("preserve reset output\n")
        (self.root / "result.pdl").write_text("preserve pattern output\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--only_release_local_reset", "reset.pdl", "--output", "result.pdl")
        self.assertIn("iWrite release 0b1\niApply\niWrite child.r 1",
                      (self.root / "reset.pdl").read_text())

    def test_release_only_option_and_replay(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        args = ("--icl", fixture / "nested.icl", "--pdl", fixture / "procedures.pdl",
                fixture / "main.pdl", "--output", "main.pdl")
        option = "--only_release_local_reset"
        self.assertIn(option, self.run_tool("--help").stdout)
        self.run_tool(*args, option, "reset.pdl")
        reset = (self.root / "reset.pdl").read_bytes()
        main = (self.root / "main.pdl").read_bytes()
        for name in (b"root", b"branch.release"):
            write = b"iWrite " + name + b" 0b1\n"
            self.assertEqual(reset.count(write), 1)
            self.assertEqual(main.count(write), 1)
        self.assertNotIn(b"iWrite gate", reset)
        self.assertIn(b"iWrite gate 0b1", main)
        self.assertFalse((self.root / "main.rpt").exists())
        self.assertNotIn("--local_reset ", self.run_tool("--help").stdout)
        error = self.run_tool(*args, "--local_reset", "old.pdl", ok=False)
        self.assertIn("unknown option --local_reset", error.stdout)
        self.assertFalse((self.root / "old.pdl").exists())
        self.assertEqual(main, (self.root / "main.pdl").read_bytes())
        self.run_tool(*args, option, "one.pdl", option, "two.pdl", ok=False)
        self.run_tool(*args[:2], "--pdl", "main.pdl", "--output", "again.pdl")
        self.assertEqual(main, (self.root / "again.pdl").read_bytes())

    def test_reset_reassertion_report(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "lib.pdl").write_text("""iProc block {} {
  iWrite root 1
  iWrite root 0
  iApply
}
iProc outer {} { iCall block }
""")
        caller = self.root / "calls.pdl"
        caller.write_text("iCall configure 1\niCall outer\niCall configure 2\niCall configure 3\n")
        args = ("--icl", fixture / "nested.icl", "--pdl", fixture / "procedures.pdl",
                "lib.pdl", "calls.pdl", "--output", "run/main.pdl")
        report = self.root / "run/main.rpt"
        self.run_tool(*args)
        first = report.read_text()
        self.assertIn("root 1 -> 0", first)
        for detail in ("Network", "branch", "root", "iCall outer", "iCall block", "calls.pdl:2:",
                       "lib.pdl:3:", "iWrite root 0", "lib.pdl:4:", "iApply"):
            self.assertIn(detail, first)
        self.assertNotIn("lib.pdl:2:", first)
        self.run_tool(*args, "--only_release_local_reset", "released.pdl")
        self.assertEqual(first, report.read_text())
        rewritten = (self.root / "released.pdl").read_text()
        self.assertEqual(rewritten.count("iWrite root 0b1\n"), 2)
        self.assertEqual(rewritten.count("iWrite branch.release 0b1\n"), 2)
        old = (self.root / "run/main.pdl").read_bytes()
        self.run_tool(*args, "--only_release_local_reset", report, ok=False)
        self.assertEqual(first, report.read_text())
        self.assertEqual(old, (self.root / "run/main.pdl").read_bytes())
        caller.write_text("iCall missing\n")
        self.run_tool(*args, "--log", report, ok=False)
        self.assertEqual(first, report.read_text())
        self.assertEqual(old, (self.root / "run/main.pdl").read_bytes())
        caller.write_text("iCall configure 1\niReset\n")
        self.run_tool(*args)
        self.assertIn("iReset", report.read_text())
        self.assertIn("calls.pdl:2:", report.read_text())
        caller.write_text("iCall configure 1\n")
        self.run_tool(*args)
        self.assertNotIn("calls.pdl:2:", report.read_text())
        report.write_text("independent report\n")
        caller.write_text("iCall configure 1\niCall outer\n")
        self.run_tool(*args, ok=False)
        self.assertEqual(report.read_text(), "independent report\n")
        report.rename(report.with_suffix(".saved"))
        report.symlink_to("main.saved")
        self.run_tool(*args, ok=False)
        self.assertTrue(report.is_symlink())
        self.assertEqual(report.read_text(), "independent report\n")

    def test_reset_report_merged_calls(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "merge.pdl").write_text("""iProc block {} { iWrite root 0; iApply }
iProc other {} { iWrite gate 1; iApply }
iCall configure 3
iMerge -begin
iCall block
iCall other
iMerge -end
""")
        self.run_tool("--icl", fixture / "nested.icl", "--pdl",
                      fixture / "procedures.pdl", "merge.pdl")
        report = (self.root / "out/Network.rpt").read_text()
        self.assertIn("Command = iWrite root 0", report)
        self.assertIn("Applied by = iApply\n    Source = merge.pdl:1:", report)
        self.assertNotIn("iCall other", report)

    def test_reset_report_ignores_inactive_mux_inputs(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        definition = (fixture / "nested.icl").read_text()
        (self.root / "switch.pdl").write_text(
            "iWrite root 1\niWrite gate 0\niApply\niWrite root 0\niWrite gate 1\niApply\n")
        for mux in ("root, gate { 2'b0x: 1'b1; 2'b1x: rst; }",
                    "root { 1'b0: 1'b1; 1'b1: aux; }"):
            with self.subTest(mux=mux):
                (self.root / "switch.icl").write_text(definition.replace(
                    "root { 1'b0: 1'b1; 1'b1: rst; }", mux).replace(
                    "  DataMux branch_reset", "  DataMux aux SelectedBy gate "
                    "{ 1'b0: rst; 1'b1: 1'b1; }\n  DataMux branch_reset"))
                self.run_tool("--icl", "switch.icl", "--pdl",
                              fixture / "procedures.pdl", "switch.pdl")
                report = (self.root / "out/Network.rpt").read_text()
                self.assertIn("Command = iWrite root 0", report)
                self.assertNotIn("gate", report)
                self.assertNotIn("switch.pdl:5:", report)

    def test_reset_report_polarity_and_pattern_sets(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        args = ("--icl", fixture / "nested.icl", fixture / "parallel.icl",
                "--top_module", "ParallelResetNetwork", "--output", "main.pdl")
        (self.root / "open.pdl").write_text("iWrite b.value 5\niApply\n")
        (self.root / "block.pdl").write_text("iWrite rb 1\niApply\n")
        report = self.root / "main.rpt"
        sets = (*args, "--pattern_set", "open", "--pdl", "open.pdl",
                "--pattern_set", "next")
        self.run_tool(*sets, "--pdl", "open.pdl")
        self.assertFalse(report.exists())
        self.run_tool(*sets, "--no_initial_ireset", "--pdl", "block.pdl")
        text = report.read_text()
        self.assertIn("rb 0 -> 1", text)
        self.assertIn("block.pdl:1:", text)
        self.assertNotIn("Reset control = ra", text)

    def test_reset_report_separates_control_bits(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "vector.icl").write_text("""Module Vector {
  ScanInPort si; ResetPort global;
  ScanRegister ctrl[1:0] {ScanInSource si; ResetValue 0;}
  DataMux gateA SelectedBy ctrl[1] {1'b0: 1'b1; 1'b1: global;}
  DataMux gateB SelectedBy ctrl[0] {1'b0: 1'b1; 1'b1: global;}
  Instance a Of Leaf {InputPort si=ctrl[0]; InputPort rst=gateA;}
  Instance b Of Leaf {InputPort si=a.so; InputPort rst=gateB;}
  ScanOutPort so {Source b.so;}
}
""")
        (self.root / "bits.pdl").write_text(
            "iReset\niWrite ctrl 2\niApply\niWrite ctrl[1] 0\niWrite ctrl[0] 1\niApply\n")
        self.run_tool("--top_module", "Vector", "--icl", fixture / "nested.icl",
                      "vector.icl", "--pdl", "bits.pdl")
        text = (self.root / "out/Vector.rpt").read_text()
        self.assertIn("bits.pdl:4:", text)
        self.assertIn("ctrl[1]", text)
        self.assertNotIn("bits.pdl:5:", text)
        self.assertNotIn("b.rst", text)

    PIN = """Module Leaf {
  ResetPort rst; ScanInPort si;
  ScanRegister r {ScanInSource si; ResetValue 0;}
  ScanOutPort so {Source r;}
}
Module Network {
  ScanInPort si; ResetPort global; DataInPort enable;
  DataMux gate SelectedBy enable { 1'b0 : 1'b1; 1'b1 : global; }
  Instance child Of Leaf {InputPort rst = gate; InputPort si = si;}
  ScanOutPort so {Source child.so;}
}
"""

    def test_reset_report_primary_pin(self):
        (self.root / "pin.icl").write_text(self.PIN)
        (self.root / "pin.pdl").write_text(
            "iReset\niWrite enable 1\niApply\niWrite child.r 1\niApply\niWrite enable 0\niApply\n")
        self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl")
        text = (self.root / "out/Network.rpt").read_text()
        self.assertIn("enable 1 -> 0", text)
        self.assertIn("pin.pdl:6:", text)
        self.assertIn("child.rst", text)

    def test_pin_release_rewrite(self):
        for release in (1, 0):
            with self.subTest(release=release):
                model = self.PIN
                if not release:
                    model = (model.replace("rst;", "rst {ActivePolarity 0;}")
                             .replace("global;", "global {ActivePolarity 0;}", 1)
                             .replace("1'b0 : 1'b1; 1'b1 : global", "1'b1 : 1'b0; 1'b0 : global"))
                (self.root / "pin.icl").write_text(model)
                access = "iWrite child.r 1\niApply\n"
                before = (f"iReset\niWrite enable {release}\niApply\n" + access
                          + f"iWrite enable {1-release}\niApply\n")
                source = before + access * 2
                (self.root / "pin.pdl").write_text(source)
                self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl", "--output", "main.pdl",
                              "--debug", "--only_release_local_reset", "released.pdl")
                report = (self.root / "main.rpt").read_text()
                self.assertIn(f"enable {release} -> {1-release}", report)
                self.assertIn("pin.pdl:6:1", report)
                self.assertIn("pin.pdl:7:1", report)
                expected = before + f"iWrite enable 0b{release}\niApply\n" + access * 2
                self.assertEqual((self.root / "released.pdl").read_text(), expected)
                for icl, pdl in (("debug/Network.icl", "pin.pdl"), ("pin.icl", "main.pdl"),
                                 ("pin.icl", "released.pdl")):
                    self.run_tool("--icl", icl, "--pdl", pdl, "--output", "again/main.pdl", "--debug",
                                  "--only_release_local_reset", "again.pdl")
                    for path in ("main.pdl", "debug/Network.icl"):
                        self.assertEqual((self.root / path).read_bytes(), (self.root / "again" / path).read_bytes())
                    if pdl != "main.pdl":
                        self.assertEqual((self.root / "again.pdl").read_text(), expected)

    def test_pin_release_before_register(self):
        model = self.PIN.replace("Module Network", """Module Branch {
  ResetPort rst; ScanInPort si;
  ScanRegister release {ScanInSource si; ResetValue 0; CaptureSource release;}
  DataMux local_gate SelectedBy release { 1'b0: 1'b1; 1'b1: rst; }
  Instance child Of Leaf {InputPort rst = local_gate; InputPort si = release;}
  ScanOutPort so {Source child.so;}
}
Module Network""").replace("child Of Leaf {InputPort rst = gate", "child Of Branch {InputPort rst = gate")
        (self.root / "pin.icl").write_text(model)
        access = "iWrite child.child.r 1\niApply\n"
        (self.root / "pin.pdl").write_text("iReset\n" + access)
        self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl", "--only_release_local_reset", "released.pdl")
        self.assertEqual((self.root / "released.pdl").read_text(),
                         "iReset\niWrite enable 0b1\niApply\niWrite child.release 0b1\niApply\n" + access)

    def test_pin_release_before_pending_read(self):
        model = (self.PIN.replace("enable;", "enable[2:1];")
                 .replace("SelectedBy enable", "SelectedBy enable[1]")
                 .replace("Instance child", "ScanRegister peer {ScanInSource si; ResetValue 0; "
                          "CaptureSource peer;}\n  Instance child")
                 .replace("InputPort si = si", "InputPort si = peer"))
        (self.root / "pin.icl").write_text(model)
        prefix = "iReset\niTake enable[2]\n"
        queue = "iRead peer 0\niWrite child.r 1\niApply\n"
        (self.root / "pin.pdl").write_text(prefix + queue)
        self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl", "--model_readback",
                      "--only_release_local_reset", "released.pdl")
        self.assertEqual((self.root / "released.pdl").read_text(),
                         prefix + "iWrite {enable[1]} 0b1\niApply\n" + queue)

    def test_pin_release_partial_call(self):
        model = self.PIN.split("Module Network")[0] + """Module Network {
  ScanInPort si; ResetPort global; DataInPort enable[2:0];
  DataMux first SelectedBy enable[0] { 1'b0 : 1'b1; 1'b1 : global; }
  DataMux second SelectedBy enable[1] { 1'b0 : 1'b1; 1'b1 : global; }
  DataMux third SelectedBy enable[2] { 1'b0 : 1'b1; 1'b1 : global; }
  Instance a Of Leaf {InputPort rst = first; InputPort si = si;}
  Instance b Of Leaf {InputPort rst = second; InputPort si = a.so;}
  Instance c Of Leaf {InputPort rst = third; InputPort si = b.so;}
  ScanOutPort so {Source c.so;}
}
"""
        (self.root / "pin.icl").write_text(model)
        for bit, before, after, required in (
                (0, "", "", "1"), (1, "", "", "0"),
                (0, "iWrite b.r 1; iApply; ", "", "1"),
                (0, "", "iWrite c.r 1; iApply; ", "2:1")):
            with self.subTest(bit=bit, before=before, after=after):
                source = ("iPDLLevel 1\niProcsForModule Network\n"
                          f"iProc run {{}} {{ {before}iWrite enable[{bit}] 1; iApply; "
                          f"iWrite a.r 1; iWrite b.r 1; iApply; {after}}}\niReset\niCall run\n")
                (self.root / "pin.pdl").write_text(source)
                self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl",
                              "--only_release_local_reset", "released.pdl")
                value = "11" if after else "1"
                release = f"iWrite {{enable[{required}]}} 0b{value}\niApply\n"
                self.assertEqual((self.root / "released.pdl").read_text(),
                                 source.replace("iCall run", release + "iCall run"))

    def test_repeated_pin_write(self):
        (self.root / "pin.icl").write_text(self.PIN)
        for value in (0, 1):
            with self.subTest(value=value):
                writes = f"iWrite enable 0b{value}\niApply\n" * 2
                source = "iReset\n" + writes
                (self.root / "pin.pdl").write_text(source)
                self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl", "--output", "main.pdl",
                              "--only_release_local_reset", "released.pdl", "--debug")
                main = (self.root / "main.pdl").read_text()
                self.assertEqual(main.split("iReset\n")[1], writes)
                self.assertEqual((self.root / "released.pdl").read_text(), source)
                self.assertFalse((self.root / "main.rpt").exists())
                for icl, pdl in (("debug/Network.icl", "pin.pdl"), ("pin.icl", "main.pdl")):
                    self.run_tool("--icl", icl, "--pdl", pdl, "--output", "again.pdl")
                    self.assertEqual((self.root / "again.pdl").read_text(), main)

    def test_pin_release_partial_control(self):
        model = self.PIN.replace("DataInPort enable;", "DataInPort enable[1:0];").replace(
            "1'b0 : 1'b1; 1'b1 : global", "2'b00 : 1'b1; 2'b01 : 1'b1; 2'b10 : 1'b1; 2'b11 : global")
        (self.root / "pin.icl").write_text(model)
        write = "iWrite enable[0] 1; iApply"
        take = "iTake enable[0]\n"
        for setup, reservation in ((write, ""), (write, take), (write, take + "iWrite enable[0] 0\niApply\n"),
                                   ("iState enable[0] 1", "")):
            with self.subTest(setup=setup, reservation=reservation):
                source = ("iPDLLevel 1\niProcsForModule Network\n"
                          f"iProc run {{}} {{ {setup}; iWrite child.r 1; iApply }}\n"
                          "iReset\n" + reservation + "iCall run\n")
                (self.root / "pin.pdl").write_text(source)
                self.run_tool("--icl", "pin.icl", "--pdl", "pin.pdl",
                              "--only_release_local_reset", "released.pdl")
                release = "iWrite {enable[1]} 0b1\niApply\n"
                self.assertEqual((self.root / "released.pdl").read_text(),
                                 source.replace("iCall run", release + "iCall run"))

    def test_pin_release_inside_call_and_reservation(self):
        (self.root / "pin.icl").write_text(self.PIN)
        args = ("--icl", "pin.icl", "--pdl", "pin.pdl", "--output", "main.pdl", "--debug",
                "--only_release_local_reset", "released.pdl")
        call = ("iPDLLevel 1\niProcsForModule Network\n"
                "iProc run {} { iWrite enable 1; iApply; iWrite child.r 1; iApply }\niReset\niCall run\n")
        (self.root / "pin.pdl").write_text(call)
        self.run_tool(*args)
        self.assertEqual((self.root / "released.pdl").read_text(), call)
        prefix = call.split("iCall run")[0]
        tail = "iWrite child.r 1\niApply\niWrite enable 0\niApply\niCall run\n"
        (self.root / "pin.pdl").write_text(prefix + tail)
        self.run_tool(*args)
        self.assertEqual((self.root / "released.pdl").read_text(),
                         prefix + "iWrite enable 0b1\niApply\n" + tail)
        saved = {self.root / name: (self.root / name).read_bytes()
                 for name in ("main.pdl", "released.pdl", "debug/Network.icl", "main.rpt")}
        for source, reason in ((call.replace("enable 1", "enable 0"), "child.r"),
                               ("iReset\niTake enable\niWrite enable 0\niApply\niWrite child.r 1\niApply\n",
                                "reserved enable")):
            with self.subTest(reason=reason):
                (self.root / "pin.pdl").write_text(source)
                message = self.run_tool(*args, ok=False).stdout
                self.assertIn(reason, message)
                if "iCall" in source:
                    self.assertIn("iCall run", message)
                for path, data in saved.items():
                    self.assertEqual(path.read_bytes(), data)

    def test_reset_reassertion_ignores_holds(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "calls.pdl").write_text("""iCall configure 1
iWrite root 0
iWrite root 1
iApply
iRead root 1
iApply
iCall configure 2
""")
        self.run_tool("--icl", fixture / "nested.icl", "--pdl", fixture / "procedures.pdl",
                      "calls.pdl", "--only_release_local_reset", "released.pdl")
        self.assertFalse((self.root / "out/Network.rpt").exists())
        self.assertEqual((self.root / "released.pdl").read_text().count("iWrite root 0b1\n"), 1)
        self.assertEqual((self.root / "out/Network.pdl").read_text().count("iWrite root 0b1\n"), 2)

    def test_release_survives_unchanged_wait(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "wait.pdl").write_text(
            "iCall configure 1\niRunLoop 5 -tck\niCall configure 2\n")
        self.run_tool("--icl", fixture / "nested.icl", "--pdl",
                      fixture / "procedures.pdl", "wait.pdl")
        main = (self.root / "out/Network.pdl").read_text()
        self.assertIn("iRunLoop 5 -tck", main)
        for name in ("root", "branch.release"):
            self.assertEqual(main.count(f"iWrite {name} 0b1\n"), 1)
        self.assertFalse((self.root / "out/Network.rpt").exists())
        self.run_tool("--icl", fixture / "nested.icl", "--pdl",
                      "out/Network.pdl", "--output", "again.pdl")
        self.assertEqual(main, (self.root / "again.pdl").read_text())

    def test_local_reset_commands_nested(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "calls.pdl").write_text(
            "iCall configure 1\niWrite root 0\niApply\niCall configure 2\niReset\niCall configure 3\n")
        args = ("--icl", fixture / "nested.icl", "--pdl", fixture / "procedures.pdl",
                "calls.pdl", "--output", "main.pdl", "--only_release_local_reset", "rewrite.pdl")
        self.run_tool(*args)
        before = {p: p.read_bytes() for p in self.root.glob("*") if p.is_file()}
        self.run_tool(*args, "--local_reset_commands", "commands.pdl", "--debug")
        for p, data in before.items():
            self.assertEqual(p.read_bytes(), data, p)
        expected = b"iWrite root 0b1\niApply\niWrite branch.release 0b1\niApply\n"
        self.assertEqual((self.root / "commands.pdl").read_bytes(), expected)
        for icl, pdl in ((fixture / "nested.icl", "main.pdl"), ("debug/Network.icl", "rewrite.pdl")):
            self.run_tool("--icl", icl, "--pdl", pdl, "--local_reset_commands", "again.pdl")
            self.assertEqual((self.root / "again.pdl").read_bytes(), expected)

    def test_local_reset_commands_parallel(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        args = ("--icl", fixture / "nested.icl", fixture / "parallel.icl",
                "--top_module", "ParallelResetNetwork", "--pdl", "source.pdl",
                "--local_reset_commands", "commands.pdl")
        for setup, expected in (("", "iWrite ra 0b1\niWrite rb 0b0\niApply\n"),
                                ("iWrite rb 0; iApply; ", "iWrite rb 0b0\niApply\niWrite ra 0b1\niApply\n")):
            with self.subTest(setup=setup):
                (self.root / "source.pdl").write_text(
                    "iReset; " + setup + "iWrite a.value 5; iWrite b.value 6; iApply; "
                    "iReset; iWrite b.value 7; iApply\n")
                self.run_tool(*args)
                self.assertEqual((self.root / "commands.pdl").read_text(), expected)

    def test_local_reset_commands_pin_slice(self):
        (self.root / "source.icl").write_text(self.PIN.replace("DataInPort enable;", "DataInPort enable[2:0];")
                                              .replace("SelectedBy enable ", "SelectedBy enable[1] "))
        (self.root / "source.pdl").write_text(
            "iReset; iWrite enable 7; iApply; iWrite child.r 1; iApply; "
            "iWrite enable 2; iWrite enable 0; iApply; iWrite child.r 0; iApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                      "--local_reset_commands", "commands.pdl")
        self.assertEqual((self.root / "commands.pdl").read_text(), "iWrite {enable[1]} 0b1\niApply\n")

    def test_local_reset_commands_segmented_pin(self):
        model = self.PIN.replace("DataInPort enable;", "DataInPort enable[3:2]; DataInPort enable[1:0];")
        (self.root / "source.icl").write_text(model.replace("SelectedBy enable ", "SelectedBy enable[1] "))
        body = "iWrite enable 7; iApply\n"
        for _ in range(2):
            (self.root / "source.pdl").write_text("iReset; " + body)
            self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--local_reset_commands", "commands.pdl")
            body = (self.root / "commands.pdl").read_text()
            self.assertEqual(body, "iWrite {enable[1]} 0b1\niApply\n")

    def test_local_reset_commands_data_register(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation"
        self.run_tool("--icl", fixture / "data_reset_probe.icl",
                      "--pdl", fixture / "data_reset_release_request.pdl",
                      "--local_reset_commands", "commands.pdl")
        self.assertEqual((self.root / "commands.pdl").read_text(), "iWrite release 0b1\niApply\n")

    def test_local_reset_commands_partial_control(self):
        model = self.PIN.replace("DataInPort enable;", "DataInPort enable[1:0];").replace(
            "1'b0 : 1'b1; 1'b1 : global", "2'b00 : 1'b1; 2'b01 : 1'b1; 2'b10 : 1'b1; 2'b11 : global")
        (self.root / "source.icl").write_text(model)
        for finish in ("iWrite child.r 1", "iReset; iWrite enable 3"):
            with self.subTest(finish=finish):
                (self.root / "source.pdl").write_text("iReset; iWrite enable[0] 1; iApply; " + finish + "; iApply\n")
                self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--local_reset_commands", "commands.pdl")
                self.assertEqual((self.root / "commands.pdl").read_text(),
                                 "iWrite {enable[0]} 0b1\niApply\niWrite {enable[1]} 0b1\niApply\n")

    def test_local_reset_commands_initial_assertion(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        model = (fixture / "alternatives.icl").read_text()
        model = model.replace("ScanRegister a { ScanInSource si; ResetValue 1'b0; }", "DataInPort a;")
        model = model.replace("ScanRegister b { ScanInSource a; ResetValue 1'b0; }", "DataInPort b;")
        (self.root / "source.icl").write_text(model.replace("InputPort si = b;", "InputPort si = si;"))
        (self.root / "source.pdl").write_text("iReset; iWrite a 0; iWrite b 0; iApply; iWrite b 1; iApply\n")
        self.run_tool("--icl", fixture / "nested.icl", "source.icl", "--top_module", "ResetChoice",
                      "--pdl", "source.pdl", "--local_reset_commands", "commands.pdl")
        self.assertEqual((self.root / "commands.pdl").read_text(), "iWrite b 0b1\niApply\n")

    def test_local_reset_commands_alternative_after_reassertion(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        (self.root / "source.pdl").write_text(
            "iReset; iWrite a 1; iApply; iWrite a 0; iApply; iWrite b 1; iApply\n")
        self.run_tool("--icl", fixture / "nested.icl", fixture / "alternatives.icl",
                      "--top_module", "ResetChoice", "--pdl", "source.pdl",
                      "--local_reset_commands", "commands.pdl")
        self.assertEqual((self.root / "commands.pdl").read_text(), "iWrite a 0b1\niApply\niWrite b 0b1\niApply\n")

    def test_local_reset_commands_tap(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation"
        self.run_tool("--icl", fixture / "local_reset/nested.icl", fixture / "local_reset/vendor.icl",
                      "--bsdl", "AccessProbe", fixture / "access_link/simple.bsdl",
                      "--top_module", "ResetAccessTop", "--pdl", fixture / "local_reset/vendor.pdl",
                      "--local_reset_commands", "commands.pdl")
        self.assertEqual((self.root / "commands.pdl").read_text(),
                         "iWrite core.root 0b1\niApply\niWrite core.branch.release 0b1\niApply\n")

    def test_local_reset_commands_mixed_scan(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation"
        for separator in ("", "iApply; "):
            with self.subTest(separator=separator):
                (self.root / "source.pdl").write_text(
                    "iReset; iWrite core.root 1; " + separator + "iScan unnamed 3 -si 0b110; iApply\n")
                self.run_tool("--icl", fixture / "local_reset/nested.icl", fixture / "local_reset/vendor.icl",
                              "--bsdl", "AccessProbe", fixture / "access_link/simple.bsdl",
                              "--top_module", "ResetAccessTop", "--pdl", "source.pdl",
                              "--local_reset_commands", "commands.pdl")
                self.assertEqual((self.root / "commands.pdl").read_text(), "iWrite core.root 0b1\niApply\n")

    def test_local_reset_commands_publication(self):
        args = ("--icl", "source.icl", "--pdl", "source.pdl", "--output", "main.pdl")
        option = "--local_reset_commands"
        path = self.root / "commands.pdl"
        path.write_bytes(b"previous\n")
        self.run_tool(*args, option, path)
        self.assertEqual(path.read_bytes(), b"")
        path.write_bytes(b"prior\n")
        main = (self.root / "main.pdl").read_bytes()
        source = (self.root / "source.pdl").read_bytes()
        for extra in ((option, "main.pdl"), (option, "source.pdl"), (option, path, "--log", path),
                      (option, path, "--only_release_local_reset", path), (option, path, option, path)):
            with self.subTest(extra=extra):
                self.run_tool(*args, *extra, ok=False)
        self.assertEqual((self.root / "source.pdl").read_bytes(), source)
        self.run_tool("--icl", "source.icl", "--local_reset_structure", "map.json", option, path, ok=False)
        (self.root / "source.pdl").write_text("iReset; iWrite missing 1; iApply\n")
        self.run_tool(*args, option, path, ok=False)
        self.assertEqual(path.read_bytes(), b"prior\n")
        self.assertEqual((self.root / "main.pdl").read_bytes(), main)

    def test_transitive_local_reset_rewrite_preserves_procedures(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        self.run_tool("--icl", fixture / "nested.icl", "--pdl",
                      fixture / "procedures.pdl", fixture / "main.pdl",
                      "--only_release_local_reset", "reset.pdl", "--output", "result.pdl")
        rewritten = (self.root / "reset.pdl").read_text()
        self.assertTrue(rewritten.startswith((fixture / "procedures.pdl").read_text()))
        self.assertIn("iWrite root 0b1\niApply\niWrite branch.release 0b1\niApply\n", rewritten)
        self.assertTrue(rewritten.endswith("iCall configure 10\n"))
        self.assertNotIn("iWrite gate", rewritten)
        original = (self.root / "result.pdl").read_bytes()
        self.run_tool("--icl", fixture / "nested.icl", "--pdl", "reset.pdl",
                      "--only_release_local_reset", "again-reset.pdl", "--output", "replayed.pdl")
        self.assertEqual(rewritten, (self.root / "again-reset.pdl").read_text())
        self.assertIn(b"iWrite a.value 0b1010", original)
        self.assertIn(b"iWrite a.value 0b1010", (self.root / "replayed.pdl").read_bytes())

    def test_local_reset_groups_parallel_controls_before_user_queue(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        source = "iReset\niWrite a.value 5; iWrite b.value 6; iApply\n"
        (self.root / "source.pdl").write_text(source)
        self.run_tool("--icl", fixture / "nested.icl", fixture / "parallel.icl",
                      "--top_module", "ParallelResetNetwork", "--pdl", "source.pdl",
                      "--only_release_local_reset", "reset.pdl")
        expected = "iReset\niWrite ra 0b1\niWrite rb 0b0\niApply\n" + source.split("\n", 1)[1]
        self.assertEqual((self.root / "reset.pdl").read_text(), expected)

    def test_local_reset_tap_round_trips(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation"
        inputs = ("--icl", fixture / "local_reset/nested.icl", fixture / "local_reset/vendor.icl",
                  "--bsdl", "AccessProbe", fixture / "access_link/simple.bsdl",
                  "--top_module", "ResetAccessTop")
        self.run_tool(*inputs, "--pdl", fixture / "local_reset/vendor.pdl",
                      "--output", "result.pdl", "--only_release_local_reset", "reset.pdl", "--debug")
        original = (self.root / "result.pdl").read_bytes()
        rewritten = (self.root / "reset.pdl").read_text()
        source = (fixture / "local_reset/vendor.pdl").read_text()
        release = "iWrite core.root 0b1\niApply\niWrite core.branch.release 0b1\niApply\n"
        self.assertEqual(rewritten, source.replace("iReset\n", "iReset\n" + release, 1))
        self.run_tool(*inputs, "--pdl", "reset.pdl", "--output", "reset-result.pdl",
                      "--only_release_local_reset", "reset-again.pdl")
        self.assertEqual(rewritten, (self.root / "reset-again.pdl").read_text())
        self.run_tool(*inputs, "--pdl", "result.pdl", "--output", "again.pdl")
        self.assertEqual(original, (self.root / "again.pdl").read_bytes())
        flat = self.root / "debug/ResetAccessTop.icl"
        self.run_tool("--icl", flat, "--pdl", fixture / "local_reset/vendor.pdl",
                      "--output", "flat/result.pdl", "--debug")
        self.assertEqual(original, (self.root / "flat/result.pdl").read_bytes())
        self.assertEqual(flat.read_bytes(), (self.root / "flat/debug/ResetAccessTop.icl").read_bytes())
        (self.root / "call.pdl").write_text("iPDLLevel 1\niProcsForModule ResetAccessTop\niCall oracle\n")
        vendor = fixture / "local_reset/tessent-released.pdl"
        self.run_tool(*inputs, "--physical_pdl", "--pdl", vendor, "call.pdl",
                      "--output", "vendor-physical.pdl")
        self.run_tool("--icl", flat, "--physical_pdl", "--pdl", vendor, "call.pdl",
                      "--output", "vendor-flat.pdl")
        self.assertEqual((self.root / "vendor-physical.pdl").read_bytes(),
                         (self.root / "vendor-flat.pdl").read_bytes())
        physical = (self.root / "vendor-physical.pdl").read_text()
        self.assertIn("iWrite core.a.value 0b1010", physical)
        self.assertIn("iWrite core.b.value 0b0011", physical)


    def test_local_reset_prefix_and_called_body_failure(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset/nested.icl"
        body = "iProc configure {v} { iWrite value $v; iApply }"
        source = "iPDLLevel 1\niProcsForModule Leaf\n" + body + "\niReset\niPrefix a\niCall configure 7\n"
        (self.root / "source.pdl").write_text(source)
        self.run_tool("--icl", fixture, "--pdl", "source.pdl", "--only_release_local_reset", "reset.pdl")
        rewritten = (self.root / "reset.pdl").read_text()
        self.assertIn(body, rewritten)
        self.assertIn("iPrefix -\niWrite root 0b1\niApply\niWrite branch.release 0b1\niApply\niPrefix a\niCall", rewritten)
        self.run_tool("--icl", fixture, "--pdl", "reset.pdl", "--output", "replayed.pdl")
        source = "iPDLLevel 1\niProcsForModule Network\niProc bad {} { iWrite root 0; iApply; iWrite a.value 7; iApply }\niReset\niCall bad\n"
        (self.root / "source.pdl").write_text(source)
        (self.root / "reset.pdl").write_text("previous artifact\n")
        failure = self.run_tool("--icl", fixture, "--pdl", "source.pdl", "--only_release_local_reset", "reset.pdl", ok=False)
        self.assertIn("cannot repair", failure.stdout)
        self.assertIn("iCall bad", failure.stdout)
        self.assertEqual((self.root / "reset.pdl").read_text(), "previous artifact\n")

    def test_local_reset_repairs_argument_resets(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset/nested.icl"
        source = "iPDLLevel 1\niWrite a.value [iReset; expr 3]\niApply\n"
        (self.root / "source.pdl").write_text(source)
        self.run_tool("--icl", fixture, "--pdl", "source.pdl",
                      "--only_release_local_reset", "reset.pdl")
        rewritten = (self.root / "reset.pdl").read_text()
        self.assertIn("apply ", rewritten)
        self.assertIn("iWrite a.value [iReset; expr 3]", rewritten)

    def test_local_reset_nested_access_together(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/local_reset"
        source = (fixture / "parallel.icl").read_text()
        source = source.rsplit("}", 1)[0] + """
 Alias inner[7:0] = a.value, b.value { AccessTogether; }
 Alias outer[4:0] = ra, inner[7:4] { AccessTogether; }
}
"""
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text("iReset\niWrite outer[4] 1\niApply\n")
        self.run_tool("--icl", fixture / "nested.icl", "source.icl", "--top_module",
                      "ParallelResetNetwork", "--pdl", "source.pdl", "--only_release_local_reset", "reset.pdl")
        self.assertIn("iWrite ra 0b1\niWrite rb 0b0\niApply\n",
                      (self.root / "reset.pdl").read_text())

    def test_local_reset_multi_file_continued_comment(self):
        (self.root / "source.pdl").write_text("iPDLLevel 1\niState gate 0\n# continued comment " + chr(92) + "\n")
        (self.root / "next.pdl").write_text("iWrite target 10\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "next.pdl",
                      "--only_release_local_reset", "reset.pdl", "--output", "first.pdl")
        self.run_tool("--icl", "source.icl", "--pdl", "reset.pdl", "--output", "second.pdl")
        self.assertEqual((self.root / "first.pdl").read_bytes(), (self.root / "second.pdl").read_bytes())

    def test_idle_transient_reset_fill(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        (self.root / "source.pdl").write_text(
            "iReset\niState trigger.r 2\niState gate.r 0\niState core.r 0xff\n"
            "iRunLoop 1\niWrite core.r 0bXXXXXXXX\niApply\n")
        inputs = ("--icl", fixture / "idle_reset.icl", "--bsdl", "AccessProbe", fixture / "simple.bsdl")
        self.run_tool(*inputs, "--pdl", "source.pdl", "--debug")
        output = (self.root / "out/AccessTop.pdl").read_text()
        self.assertIn("iWrite core.r 0b00000000\n", output)
        self.assertNotIn("iWrite core.r 0b11111111\n", output)
        self.run_tool(*inputs, "--pdl", "out/AccessTop.pdl", "--output", "again.pdl")
        self.assertEqual(output, (self.root / "again.pdl").read_text())
        self.run_tool("--icl", "out/debug/AccessTop.icl", "--pdl", "source.pdl", "--output", "flat.pdl")
        self.assertEqual(output, (self.root / "flat.pdl").read_text())

    def test_top_level_port_assumptions(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        source = (fixture / "simple.icl").read_text().replace(
            "Module AccessTop {", "Module AccessTop {\n  SelectPort enabled; DataInPort mode;"
        ).replace("InputPort mode = tap.long_setup;", "InputPort mode = mode; InputPort select = enabled;")
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text(
            "iReset\niState enabled 1\niState mode 1\niWrite core.r 0x59\niApply\n"
            "iState enabled 0\niRunLoop 1\niState enabled 1 -LastWrittenValue\n"
            "iRead core.r 0x59\niApply\n")
        inputs = ("--icl", "source.icl", "--bsdl", "AccessProbe", fixture / "simple.bsdl")
        self.run_tool(*inputs, "--pdl", "source.pdl", "--debug")
        output = (self.root / "out/AccessTop.pdl").read_text()
        self.assertIn("iState enabled 0b1\n", output)
        self.assertIn("iState mode 0b1\n", output)
        self.assertIn("iWrite core.r 0b01011001\n", output)
        self.run_tool(*inputs, "--pdl", "out/AccessTop.pdl", "--output", "again.pdl")
        self.assertEqual(output, (self.root / "again.pdl").read_text())
        self.run_tool("--icl", "out/debug/AccessTop.icl", "--pdl", "source.pdl", "--output", "flat.pdl")
        self.assertEqual(output, (self.root / "flat.pdl").read_text())
        for target in ("core.mode", "core.select", "core.so"):
            with self.subTest(target=target):
                (self.root / "bad.pdl").write_text(f"iReset; iState {target} 1\n")
                for design in (inputs, ("--icl", "out/debug/AccessTop.icl")):
                    result = self.run_tool(*design, "--pdl", "bad.pdl", "--output", "bad-result.pdl", ok=False)
                    self.assertIn("bad.pdl", result.stdout)
                    self.assertIn("top-level", result.stdout)
                    self.assertFalse((self.root / "bad-result.pdl").exists())

    def test_enumerated_operands(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/enumerated_values.icl"
        (self.root / "source.pdl").write_text(
            "iProcsForModule EnumChild\niProc configure {value} {iWrite r $value; iApply}\n"
            "iProcsForModule EnumTop\niCall a.configure Active\niCall b.configure Active\n"
            "iWrite a.r 0xf\niApply\niWrite a.r Mask\niApply\n"
            "iRead a.r Mask\niApply\niWrite a.complement Active\niApply\n"
            "iWrite a.r(2:3) Clear\niApply\niRead b.r Active\niRead a.r AllX\niApply\n")
        inputs = ("--icl", fixture)
        self.run_tool(*inputs, "--pdl", "source.pdl", "--debug")
        output = (self.root / "out/EnumTop.pdl").read_text()
        self.assertIn("iWrite a.r 0b0101\n", output)
        self.assertIn("iWrite b.r 0b1010\n", output)
        self.assertIn("iWrite a.r 0b1101\n", output)
        self.assertIn("iRead a.r 0bxx01\n", output)
        self.assertIn("iWrite a.r 0b0100\n", output)
        self.assertIn("iRead b.r 0b1010\n", output)
        self.assertIn("iRead a.r 0bxxxx\n", output)
        self.run_tool(*inputs, "--pdl", "out/EnumTop.pdl", "--output", "again.pdl")
        self.assertEqual(output, (self.root / "again.pdl").read_text())
        self.run_tool("--icl", "out/debug/EnumTop.icl", "--pdl", "source.pdl", "--output", "flat.pdl")
        self.assertEqual(output, (self.root / "flat.pdl").read_text())
        for command, message in (
                ("iWrite a.r Missing", "unknown enum value"),
                ("iRead a.unnamed Active", "no RefEnum"),
                ("iWrite a.r(2:3) Active", "truncates significant bits")):
            with self.subTest(command=command):
                (self.root / "bad.pdl").write_text(command + "; iApply\n")
                result = self.run_tool(*inputs, "--pdl", "bad.pdl", "--output", "bad-result.pdl", ok=False)
                self.assertIn("bad.pdl", result.stdout)
                self.assertIn(message, result.stdout)
                self.assertFalse((self.root / "bad-result.pdl").exists())

    def test_idle_rejections(self):
        fixture = pathlib.Path(__file__).resolve().parents[2] / "cases/ours/pattern_generation/access_link"
        inputs = ("--icl", fixture / "simple.icl", "--bsdl", "AccessProbe", fixture / "simple.bsdl")
        for source, message in (
                ("iRunLoop 1", "explicit iReset"),
                ("iReset; iWrite core.r 1; iRunLoop 1", "unapplied"),
                ("iRunLoop -time 10ns", "initialized TAPs in Run-Test/Idle"),
                ("iReset; iRunLoop 1 -sck clock", "unknown PDL target clock"),
                ("iReset; iRunLoop 0xX00000000000000000", "must be known"),
                ("iReset; iRunLoop 18446744073709551616", "truncates significant bits")):
            with self.subTest(source=source):
                (self.root / "source.pdl").write_text(source + "\n")
                result = self.run_tool(*inputs, "--pdl", "source.pdl", "--output", "failed.pdl", ok=False)
                self.assertIn(message, result.stdout)
                self.assertFalse((self.root / "failed.pdl").exists())
        (self.root / "source.pdl").write_text("iRunLoop 1\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl")
        self.assertIn("iRunLoop 1 -tck\n", (self.root / "out/Network.pdl").read_text())

    def test_input_aliases_and_failure_publication(self):
        source = (self.root / "source.pdl").read_bytes()
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--output", "source.pdl", ok=False)
        self.assertEqual(source, (self.root / "source.pdl").read_bytes())
        os.link(self.root / "source.pdl", self.root / "link.pdl")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "--log", "link.pdl", ok=False)
        self.assertEqual(source, (self.root / "source.pdl").read_bytes())
        (self.root / "bad.pdl").write_text("iWrite missing 1; iApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "bad.pdl", "--output", "failed.pdl", ok=False)
        self.assertFalse((self.root / "failed.pdl").exists())

    def test_reset_and_ordered_redefinition(self):
        source = ICL.replace("ScanInPort si;", "ScanInPort si; ResetPort rst;", 1).replace(
            "ScanRegister gate { ScanInSource si; }",
            "ScanRegister gate { ScanInSource si; ResetValue 1'b0; }")
        (self.root / "source.icl").write_text(source)
        (self.root / "source.pdl").write_text(PDL.replace("iState gate 0", "iReset"))
        (self.root / "later.pdl").write_text(
            "iProcsForModule Network\niProc write_value {value} {iWrite target 3; iApply}\niCall write_value 10\n")
        result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl", "later.pdl")
        self.assertIn("overrides", result.stdout)
        original = (self.root / "out/Network.pdl").read_text()
        self.assertLess(original.index("0b1010"), original.index("0b0011"))
        self.assertIn("iReset\n", original)
        self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "replay.pdl")
        self.assertEqual(original, (self.root / "replay.pdl").read_text())

    def test_pending_redefinition(self):
        (self.root / "network.icl").write_text("""Module Leaf {
  ScanInPort si; ClockPort ck;
  ScanRegister r[3:0] { ScanInSource si; ResetValue 4'b0; CaptureSource r; }
  ScanOutPort so { Source r[0]; }
}
Module Top {
  ScanInPort si; ClockPort root[1:0];
  Instance a Of Leaf { InputPort si=si; InputPort ck=root[1]; }
  Instance b Of Leaf { InputPort si=a.so; InputPort ck=root[0]; }
  ScanOutPort so {Source b.so;}
}
""")
        first = """iPDLLevel 1
iProcsForModule Leaf
iProc configure {} {iRead r 0; iWrite r 10}
iReset
iPrefix a
iClock ck
iCall configure
"""
        second = """iProcsForModule Leaf
iProc configure {} {iRead r 0; iWrite r 3}
iPrefix b
iApply
iPrefix a
iRunLoop 3 -sck ck
iPrefix b
iClock ck
iCall configure
iApply
iRunLoop 2 -sck ck
"""
        (self.root / "first.pdl").write_text(first)
        (self.root / "second.pdl").write_text(second)
        (self.root / "joined.pdl").write_text(first + second)
        files = ("first.pdl", "second.pdl")
        args = ("--output", "main.pdl", "--debug", "--only_release_local_reset", "rewrite.pdl")
        result = self.run_tool("--icl", "network.icl", "--pdl", *files, *args)
        self.assertIn("second.pdl:2:1: warning:", result.stdout)
        self.assertIn("overrides first.pdl:3:1", result.stdout)
        main = (self.root / "main.pdl").read_text()
        self.assertIn("iRead a.r 0b0000\niApply\niRunLoop 3 -sck root(1)", main)
        self.assertIn("iRead b.r 0b0000\niApply\niRunLoop 2 -sck root(0)", main)
        self.assertEqual(main.count("iWrite a.r 0b1010"), 2)
        self.assertEqual(main.count("iWrite b.r 0b0011"), 1)
        for icl, pdl in (("network.icl", ["joined.pdl"]), ("network.icl", ["main.pdl"]),
                         ("debug/Top.icl", files), ("network.icl", ["rewrite.pdl"])):
            self.run_tool("--icl", icl, "--pdl", *pdl, "--output", "again/main.pdl", "--debug")
            for name in ("main.pdl", "debug/Top.icl"):
                self.assertEqual((self.root / name).read_bytes(), (self.root / "again" / name).read_bytes())
        (self.root / "main.rpt").write_text("keep")
        saved = {self.root / name: (self.root / name).read_bytes()
                 for name in ("main.pdl", "rewrite.pdl", "debug/Top.icl", "main.rpt")}
        for operand in ("iRead r 0", "iWrite r 10"):
            for split in (True, False):
                with self.subTest(operand=operand, split=split):
                    bad = first.replace(operand, operand.rsplit(" ", 1)[0] + " 31")
                    (self.root / "bad.pdl").write_text(bad if split else bad + second)
                    extra = ["second.pdl"] if split else []
                    result = self.run_tool("--icl", "network.icl", "--pdl", "bad.pdl", *extra, *args, ok=False)
                    self.assertEqual(result.returncode, 2)
                    self.assertIn("truncates significant bits", result.stdout)
                    self.assertIn("iCall configure at bad.pdl:7:", result.stdout)
                    self.assertIn("bad.pdl:3:", result.stdout.split("error:")[-1])
                    self.assertIn("second.pdl:4:" if split else "bad.pdl:11:", result.stdout)
                    for path, data in saved.items():
                        self.assertEqual(path.read_bytes(), data)

    def test_read_obligations_and_staging(self):
        (self.root / "source.pdl").write_text(
            "iState gate 1\niRead target 0b1010\niWrite target 3\niApply\niRead target\niApply\n")
        self.run_tool("--icl", "source.icl", "--pdl", "source.pdl")
        original = (self.root / "out/Network.pdl").read_text()
        self.assertIn("iRead target 0b1010", original)
        self.assertIn("iRead target 0bxxxx", original)
        self.run_tool("--icl", "source.icl", "--pdl", "out/Network.pdl", "--output", "replay.pdl")
        self.assertEqual(original, (self.root / "replay.pdl").read_text())
        # A staging failure must leave an existing debug artifact untouched.
        (self.root / "bad-output.pdl").mkdir()
        (self.root / "debug").mkdir()
        debug = self.root / "debug/Network.icl"
        debug.write_text("previous artifact\n")
        result = self.run_tool("--icl", "source.icl", "--pdl", "source.pdl",
                               "--output", "bad-output.pdl", "--debug", ok=False)
        self.assertNotIn("info: generated", result.stdout)
        self.assertEqual(debug.read_text(), "previous artifact\n")
        self.assertFalse(list((self.root / "debug").glob(".icl-toolsets-*")))


class VersionedPdl(GeneratorCli):
    header = "iPDLLevel 1 -version STD_1687_2014\n"
    binding = "iProcsForModule M\n"
    args = ("--icl", "source.icl", "--top_module", "M",
            "--pdl", "source.pdl", "--output", "result.pdl", "--debug")

    def setUp(self):
        super().setUp()
        (self.root / "source.icl").write_text(
            "Module M { DataInPort p; DataOutPort q { Source p; } }\n"
            "Module N { DataInPort p; }\n")
        self.source = self.root / "source.pdl"
        self.flat = self.root / "debug/M.icl"
        self.output = self.root / "result.pdl"

    def check_pair(self, invalid, valid, diagnostic):
        # Neither a second header nor a file without commands changes the checks.
        extra = self.root / "library.pdl"
        extra.write_text(valid.split("\n", 1)[0] + "\n")
        notes = self.root / "notes.pdl"
        notes.write_text("  # build notes\r\n\n")
        self.source.write_text(invalid)
        self.run_tool(*self.args)
        for args in (self.args, (*self.args, "--pdl", extra),
                     ("--pdl", notes, *self.args)):
            self.source.write_text(valid)
            self.run_tool(*args, "--strict-ieee")
            self.source.write_text(invalid)
            for path in (self.flat, self.output):
                path.write_bytes(b"keep")
            result = self.run_tool(*args, "--strict-ieee", ok=False)
            self.assertRegex(result.stdout, r"source\.pdl:\d+:\d+: .*" + re.escape(diagnostic))
            for path in (self.flat, self.output):
                self.assertEqual(path.read_bytes(), b"keep")

    def test_strict_procedure_calls(self):
        tail = self.root / "tail.pdl"
        tail.write_text(self.header)
        prefix = self.header + self.binding
        command = "set level 0; iPDLLevel {*}$level"
        for phase in ("setup", "end"):
            for extra in ((), ("--pdl", tail)):
                with self.subTest(phase=phase, extra=extra):
                    args = (*self.args, *extra, f"--test_{phase}_icall", "run",
                            f"--test_{phase}_network_end_state", "keep")
                    self.source.write_text(prefix + "iProc run {} {" + command +
                                           " -version STD_1687_2014}\n")
                    self.run_tool(*args, "--strict-ieee")
                    self.source.write_text(prefix + "iProc run {} {" + command + "}\n")
                    self.run_tool(*args)
                    result = self.run_tool(*args, "--strict-ieee", ok=False)
                    self.assertIn("expected iPDLLevel", result.stdout)
        self.source.write_text(prefix + "iProc f {args} {iApply}\n")
        for arguments in ("", " 1 2"):
            with self.subTest(arguments=arguments):
                tail.write_text(self.header + "iCall f 1\n")
                args = (*self.args, "--pdl", tail)
                self.run_tool(*args, "--strict-ieee")
                tail.write_text(self.header + "iCall f" + arguments + "\n")
                self.run_tool(*args)
                result = self.run_tool(*args, "--strict-ieee", ok=False)
                self.assertIn("wrong number of iCall arguments", result.stdout)

    def test_each_file_header(self):
        tail = self.root / "tail.pdl"
        for header in (self.header.rstrip(), self.header.replace(" 1 ", " 0 ").rstrip(),
                       self.header.replace(" 1 ", "\f0 ")):
            with self.subTest(header=header):
                self.source.write_text(self.header)
                tail.write_text(header)
                result = self.run_tool(*self.args, "--strict-ieee", "--pdl", tail, ok=False)
                self.assertIn("tail.pdl:1:", result.stdout)
                self.source.write_text(self.header + header)
                result = self.run_tool(*self.args, "--strict-ieee", ok=False)
                self.assertIn("source.pdl:2:", result.stdout)

    def test_expanded_switch_across_files(self):
        tail = self.root / "tail.pdl"
        for switch in ("iPDLLevel {*}{1 -version STD_1687_2014}",
                       "iPDLLevel {*}{0\v-version\fSTD_1687_2014}\n"):
            with self.subTest(switch=switch):
                self.source.write_text(self.header + switch)
                self.run_tool(*self.args, "--strict-ieee")
                self.source.write_text(self.header)
                tail.write_text(switch)
                self.run_tool(*self.args, "--strict-ieee", "--pdl", tail)

    def test_conditional_formals(self):
        # §7.9.5(a) constrains the literal declaration even in an uncalled branch.
        prefix = self.header + self.binding
        invalid = prefix + "if 0 {iProc p {{x 0} y} {iApply}}\n"
        valid = invalid.replace("{x 0} y", "y {x 0}")
        self.check_pair(invalid, valid, "required iProc argument follows a default")

    def test_ordered_libraries(self):
        tail = self.root / "tail.pdl"
        strict = ("--strict-ieee", "--pdl", tail)
        prefix = self.header + self.binding
        self.source.write_text(prefix + "iProc f {x y} {}\niProc g {} {iCall f 1}")
        # A definition can replace an earlier one and inherit the first file's binding.
        tail.write_text(self.header + "iProc f {x} { iWrite p $x; iApply }\n")
        self.run_tool(*self.args, *strict)
        tail.write_text(self.header + "iProc f {} { iApply }\n")
        result = self.run_tool(*self.args, *strict, ok=False)
        self.assertIn("source.pdl:4:", result.stdout)
        self.assertIn("wrong number of iCall arguments", result.stdout)
        tail.write_text(self.header + "iProc f {x} { iWrite p $x; iApply }\niCall g\n")
        self.run_tool(*self.args, *strict)
        expected, flat = self.output.read_bytes(), self.flat.read_bytes()
        self.assertIn(b'iWrite p 0b1\niApply', expected)
        self.run_tool("--icl", self.flat, "--pdl", self.source, *strict, "--debug",
                      "--output", "reload/result.pdl")
        self.assertEqual((self.root / "reload/debug/M.icl").read_bytes(), flat)
        self.assertEqual((self.root / "reload/result.pdl").read_bytes(), expected)
        self.run_tool("--icl", "source.icl", "--top_module", "M", "--pdl", self.output,
                      "--strict-ieee", "--output", "replay.pdl")
        self.assertEqual((self.root / "replay.pdl").read_bytes(), expected)
        tail.write_text(self.header + "  if 1 { iReset }\n")
        result = self.run_tool(*self.args, *strict, ok=False)
        self.assertIn("tail.pdl:2:", result.stdout)
        self.assertIn("iReset requires an iProc", result.stdout)

    def test_library_boundaries(self):
        zero = self.header.replace("Level 1", "Level 0")
        tail = self.root / "tail.pdl"
        strict = ("--strict-ieee", "--pdl", tail)
        tail.write_text(zero + "iProc run {} { iApply; }\n")
        for missing in ("iProcsForModule M", "iProcsForModule M\n# end"):
            self.source.write_text(zero + missing)
            result = self.run_tool(*self.args, *strict, ok=False)
            self.assertIn("source.pdl:", result.stdout)
            self.source.write_text(zero + missing + "\n")
            self.run_tool(*self.args, *strict)
        tail.write_text(zero + "iProc f {} { iWrite p(0) 2; }\n")
        result = self.run_tool(*self.args, *strict, ok=False)
        self.assertIn("tail.pdl:2:", result.stdout)
        self.assertIn("iWrite value exceeds", result.stdout)

    def test_empty_library_between_definitions_and_calls(self):
        empty = self.root / "empty.pdl"
        empty.write_bytes(b"")
        tail = self.root / "tail.pdl"
        args = (*self.args, "--strict-ieee", "--pdl", empty, "--pdl", tail)
        self.source.write_text(self.header + self.binding + "iProc run {} {iWrite p 1; iApply}\n")
        tail.write_text(self.header + "iCall run\n")
        self.run_tool(*args)
        self.assertIn(b"iWrite p 0b1\niApply", self.output.read_bytes())
        tail.write_text(self.header + "  iReset\n")
        result = self.run_tool(*args, ok=False)
        self.assertIn("tail.pdl:2:3: iReset requires an iProc", result.stdout)
        self.source.write_text(self.header + self.binding + "iReset\n")
        result = self.run_tool(*self.args, "--strict-ieee", "--pdl", empty, ok=False)
        self.assertIn("source.pdl:3:1: iReset requires an iProc", result.stdout)

    def test_runtime_level(self):
        for clause, invalid, valid, reason in (
                ('7.6(a)', 'iGetStatus -clear', 'iNote okay', 'level-0: iGetStatus'),
                ('7.9.3(a)', 'iGetReadData q', 'iPDLLevel 1 -version STD_1687_2014\niGetReadData q',
                 'level-0: iGetReadData'),
                ('7.9.3(b)', '', '', '-version STD_1687_2014')):
            with self.subTest(clause=clause):
                body = self.header + self.binding + 'set level 0\niPDLLevel {*}$level'
                version = ' -version STD_1687_2014\n'
                good = body + version + valid + '\niWrite p 1; iApply\n'
                bad = body + ('\n' if not invalid else version) + invalid + '\niWrite p 1; iApply\n'
                self.check_pair(bad, good, reason)

    def test_caught_module_binding(self):
        (self.root / 'source.icl').write_text('Module M { Parameter K = 1; DataInPort p; }')
        for clause, args, value, call in [('7.9.5(b)', '{}', '1', ''),
                                         ('7.9.5(c)', '{other}', '$K', ' 0')]:
            with self.subTest(clause=clause):
                body = f'iProc f {args} {{ iWrite p {value}; iApply }}\niCall f{call}\n'
                prefix = self.header + self.binding
                self.source.write_text(prefix + body)
                self.run_tool(*self.args, '--strict-ieee')
                expected, original = self.output.read_bytes(), self.flat.read_bytes()
                self.assertIn(b'iWrite p 0b1', expected)
                caught = 'if {![catch {iProcsForModule Unknown}]} {error missed}\n'
                self.source.write_text(prefix + caught + body)
                self.run_tool(*self.args, '--strict-ieee')
                self.assertEqual(expected, self.output.read_bytes())
                self.assertEqual(original, self.flat.read_bytes())
                self.run_tool('--icl', self.flat, '--pdl', self.source, '--debug', '--strict-ieee',
                              '--output', 'flat/result.pdl')
                self.assertEqual(expected, (self.root / 'flat/result.pdl').read_bytes())
                self.assertEqual(original, (self.root / 'flat/debug/M.icl').read_bytes())
                self.run_tool('--icl', 'source.icl', '--pdl', self.output, '--strict-ieee',
                              '--output', 'again/result.pdl')
                self.assertEqual(expected, (self.root / 'again/result.pdl').read_bytes())
                self.source.write_text(prefix + caught + body.replace(args, '{K}'))
                result = self.run_tool(*self.args, '--strict-ieee', ok=False)
                self.assertIn('conflicts with ICL parameter K', result.stdout + result.stderr)

    def test_literal_procedures(self):
        fixtures = pathlib.Path(__file__).resolve().parents[2] / "cases/ieee1687/validation.json"
        cases = json.loads(fixtures.read_text())
        keys = """
            S03-top S03-outside S03-module S03-explicit S03-use S03-namespace
            S03-last-after S03-required S03-total S03-nested S03-flatten
            S03-effective S03-prefix S03-prefix-clear S03-queue S03-data
            S03-independent S03-dirty S03-reset T11-terminator T11-typed
            S02-sync S02-7-9-10a S02-7-9-11a S02-7-9-12g S02-7-9-12h
            S02-7-9-13a S02-7-9-13b S02-7-9-13d S02-7-9-13e S02-7-9-13g
            S02-7-9-13j S02-7-9-14c S02-7-9-17b S02-7-9-22f S02-7-9-22g
            S02-7-9-22h S02-8-4-1f S02-8-4-2b S02-8-4-2f S02-8-4-2g
            S02-8-4-3b S02-8-4-4a S02-7-9-7a S02-7-9-10c S02-7-9-11c S02-7-9-12a S02-7-9-12b
            S02-7-9-15a S02-7-9-16a S02-7-9-16b S02-7-9-16c S02-7-9-16d
            S02-7-9-17a S02-7-9-17c S02-7-9-17d S02-merge S02-7-9-19a
            S02-7-9-20a S02-7-9-22a S02-7-9-22c S02-8-4-1a S02-8-4-1b
            S02-8-4-1c S02-8-4-1g S02-8-4-1h S02-8-4-2c S02-8-4-2d
        """

        def source(key):
            text = cases[key]["source"]
            if not key.startswith("S02-") or key.startswith("S02-sync"):
                return text
            # Check literal list expansion even when Tcl never calls f.
            header, body = text.split("\n", 1)
            if key.startswith(("S02-7-9-17a", "S02-7-9-17b")):
                body = "iClock clk\n" + body
            return header + "\n" + self.binding + "iProc f {} {\n" + body + "}\n"

        for key in keys.split():
            with self.subTest(rule=cases[key]["clause"], case=key):
                self.check_pair(source(key), source(key + "-ok"), cases[key]["strict"])

    def test_call_context(self):
        bound = self.header + self.binding
        with self.subTest(rule="7.9.18(a)"):
            merge = bound + "iProc p {} {iMerge -begin; %s; iMerge -end}\n"
            self.check_pair(merge % "iRead q", merge % "iNote ok",
                            "only iCall and iNote are permitted inside iMerge")
        with self.subTest(rule="7.9.8(b)"):
            caller = "iProc p {} {iCall f}\n"
            self.check_pair(bound + caller, bound + "iProc f {} {iApply}\n" + caller,
                            "undefined local iCall")
        with self.subTest(rule="7.9.17(g)"):
            self.check_pair(bound + "iProc p {} {iRunLoop 1 -sck clk}\n",
                            bound + "iProc p {} {iClock clk; iRunLoop 1 -sck clk}\n",
                            "iRunLoop -sck requires a prior iClock")

        zero = bound + "iPDLLevel 0 -version STD_1687_2014\n"
        for rule, definition, target, bad, good in (
                ("7.9.8(f)", "iProc f {s {n abc}} { iScan $s $n; }\n", "f", "s", "s 2"),
                ("7.9.8(g)", "iProc f {a b} { iScan s $b; }\n"
                 "iProc h {x y} { iCall f $y $x; }\n", "h", "abc 2", "2 abc")):
            with self.subTest(rule=rule):
                call = zero + definition + "iProc p {} { iCall " + target + " "
                self.check_pair(call + bad + "; }\n", call + good + "; }\n",
                                "invalid iCall argument")

    def test_level_zero_library_widths(self):
        library = "iPDLLevel 0 -version STD_1687_2014\n" + self.binding
        for rule, command, bad, good, message in (
                ("7.8(c)", "iWrite p(0)", "0bX10", "0bX01", "iWrite value exceeds"),
                ("7.9.10(b)", "iRead q(0)", "2", "1", "iRead value exceeds"),
                ("7.9.11(b)", "iWrite p(0)", "2", "1", "iWrite value exceeds"),
                ("7.9.22(b)", "iState p(0)", "3", "1", "iState value exceeds"),
                ("7.9.12(c)", "iScan s 1 -so", "0b11", "0b01", "iScan data exceeds")):
            with self.subTest(rule=rule):
                prefix = library + "iProc f {} { " + command + " "
                self.check_pair(prefix + bad + "; }\n", prefix + good + "; }\n", message)

    def test_conditional_binding(self):
        for enabled in (True, False):
            with self.subTest(enabled=enabled):
                self.source.write_text(self.header + "set bind " + str(int(enabled)) +
                                       "\nif {$bind} {iProcsForModule M}\n"
                                       "iProc f {} { iWrite p 1; iApply }\niCall f\n")
                result = self.run_tool(*self.args, "--strict-ieee", ok=enabled)
                if enabled:
                    self.assertIn("iWrite p 0b1\niApply\n", self.output.read_text())
                else:
                    self.assertIn("iProcsForModule", result.stdout)

    def test_conditional_reset(self):
        self.source.write_text(self.header + self.binding + "if 1 {iReset}\n")
        self.run_tool(*self.args)
        result = self.run_tool(*self.args, "--strict-ieee", ok=False)
        self.assertIn("iReset requires an iProc", result.stdout)
        self.source.write_text(self.header + self.binding + "if 0 {iReset}\n")
        self.run_tool(*self.args, "--strict-ieee")
        self.assertNotIn("iReset", self.output.read_text())
        self.source.write_text(self.header + self.binding +
                               "iProc start {} { if 1 {iReset} }\niCall start\n")
        self.run_tool(*self.args, "--strict-ieee")
        self.assertIn("iReset\n", self.output.read_text())

    def test_reset_location_and_fragments(self):
        strict = (*self.args, "--strict-ieee")
        self.source.write_text("# header\n" + self.header + self.binding + "  iReset -sync\n")
        result = self.run_tool(*strict, ok=False)
        self.assertIn("source.pdl:4:3: iReset requires an iProc", result.stdout)
        for prefix in ("", "iPDLLevel 0\n", "# " + self.header,
                       "set note {-version STD_1687_2014}\n"):
            with self.subTest(prefix=prefix):
                self.source.write_text(prefix + self.binding + "iReset\n")
                self.run_tool(*strict)
                self.assertTrue(self.output.read_text().endswith("iReset\n}\n"))
        self.source.write_text(self.header + self.binding + "iReset\n")
        (self.root / "tail.pdl").write_text("iWrite p 1; iApply\n")
        self.run_tool(*self.args, "--pdl", "tail.pdl")
        self.assertIn("iReset\niWrite p 0b1\niApply\n", self.output.read_text())
        previous = self.output.read_bytes()
        result = self.run_tool(*strict, "--pdl", "tail.pdl", ok=False)
        self.assertIn("source.pdl:3:1: iReset requires an iProc", result.stdout)
        self.assertEqual(previous, self.output.read_bytes())

    def test_dynamic_initial_version(self):
        setup = "set args {1 -version STD_1687_2014}\nset op iPDLLevel\n"
        tail = self.root / "tail.pdl"
        strict = (*self.args, "--strict-ieee")
        for cmd in ("iPDLLevel {*}$args", "$op 1 -version STD_1687_2014",
                    "if 1 {iPDLLevel 1 -version STD_1687_2014}",
                    "catch {iPDLLevel {*}$args}"):
            for split in (False, True):
                for reset in ("", "iReset\n"):
                    with self.subTest(cmd=cmd, split=split, reset=reset):
                        body = cmd + "\n" + self.binding + reset
                        self.source.write_text(setup if split else setup + body)
                        tail.write_text(body)
                        extra = ("--pdl", tail) if split else ()
                        self.run_tool(*self.args, *extra)
                        for path in (self.output, self.flat):
                            path.write_bytes(b"keep")
                        result = self.run_tool(*strict, *extra, ok=False)
                        self.assertEqual(result.returncode, 2)
                        self.assertIn("tail.pdl:" if split else "source.pdl:", result.stdout)
                        self.assertIn("literal", result.stdout)
                        for path in (self.output, self.flat):
                            self.assertEqual(path.read_bytes(), b"keep")
        self.source.write_text(setup + "if 0 {iPDLLevel {*}$args}\n" + self.binding + "iReset\n")
        self.run_tool(*strict)
        self.source.write_text(self.header + setup)
        tail.write_text("iPDLLevel {*}$args\n" + self.binding + "iWrite p 1; iApply\n")
        self.run_tool(*strict, "--pdl", tail)
        self.assertIn("iWrite p 0b1", self.output.read_text())

    def test_computed_command_in_library(self):
        self.source.write_text(self.binding +
                               "iProc f {} {set op iPDLLevel; $op 1 -version STD_1687_2014}\n")
        (self.root / "tail.pdl").write_text("iCall f\n")
        result = self.run_tool(*self.args, "--strict-ieee", "--pdl", "tail.pdl", ok=False)
        self.assertIn("source.pdl:2:", result.stdout)
        self.assertIn("while iCall f at tail.pdl:1:", result.stdout)

    def test_qualified_set_fail_option(self):
        self.source.write_text(self.header + self.binding + "set op ::iSetFail\n$op alert invalid\n")
        self.output.write_bytes(b"keep")
        result = self.run_tool(*self.args, "--strict-ieee", ok=False)
        self.assertIn("invalid", result.stdout)
        self.assertEqual(self.output.read_bytes(), b"keep")

    def test_mixed_stream(self):
        tail = self.root / "tail.pdl"
        strict = (*self.args, "--strict-ieee", "--pdl", tail)
        self.source.write_text("iNote before\n")
        tail.write_text(self.header + self.binding + "iReset\n")
        result = self.run_tool(*strict, ok=False)
        self.assertIn("source.pdl:1:1:", result.stdout)
        self.source.write_text(self.header + self.binding)
        tail.write_text("if 1 {iReset}\n")
        result = self.run_tool(*strict, ok=False)
        self.assertIn("tail.pdl:1:", result.stdout)
        self.assertIn("iReset requires an iProc", result.stdout)
        tail.write_text("iProc f {} { iReset; iWrite p 1; iApply }\niCall f\n")
        self.run_tool(*strict)
        self.assertIn("iReset\niWrite p 0b1\niApply\n", self.output.read_text())
        self.source.write_text(self.header.replace("Level 1", "Level 0") + self.binding)
        tail.write_text("iWrite p 1\niApply\n")
        result = self.run_tool(*strict, ok=False)
        self.assertIn("tail.pdl:1:1: action outside a level-0 iProc", result.stdout)
        self.source.write_text(self.binding + "iReset\n")
        self.run_tool(*strict)
        self.assertIn("iReset\niWrite p 0b1\niApply\n", self.output.read_text())

    def test_level_switch_at_file_boundary(self):
        tail = self.root / "tail.pdl"
        for level in ("$x", "{1}"):
            with self.subTest(level=level):
                prefix = self.header + "set x 1\n" + self.binding
                body = f"iPDLLevel {level} -version STD_1687_2014\niWrite p 1\niApply\n"
                self.source.write_text(prefix + body)
                self.run_tool(*self.args, "--strict-ieee")
                expected = self.output.read_bytes()
                self.source.write_text(prefix)
                tail.write_text(body)
                self.run_tool(*self.args, "--strict-ieee", "--pdl", tail)
                self.assertEqual(self.output.read_bytes(), expected)

    def test_inherited_level_zero_comments(self):
        self.source.write_text(self.header.replace("Level 1", "Level 0") + self.binding)
        tail = self.root / "tail.pdl"
        strict = (*self.args, "--strict-ieee", "--pdl", tail)
        for fragment in ("# incomplete", "\f"):
            with self.subTest(fragment=fragment):
                tail.write_text(fragment)
                self.assertIn("tail.pdl:1:", self.run_tool(*strict, ok=False).stdout)
        tail.write_text("# complete\n")
        self.run_tool(*strict)

    def test_marked_library_rewrite(self):
        self.source.write_text(self.header + self.binding + "iWrite p 1\niApply\n")
        self.run_tool(*self.args, "--strict-ieee")
        generated = self.output.read_text()
        self.source.write_text(generated)
        tail = self.root / "tail.pdl"
        tail.write_text("# no caller\n")
        reset = self.root / "reset.pdl"
        self.run_tool(*self.args, "--strict-ieee", "--pdl", tail, "--only_release_local_reset", reset)
        inactive = self.output.read_text()
        self.assertNotIn("iWrite", inactive)
        self.source.write_bytes(reset.read_bytes())
        self.run_tool(*self.args, "--strict-ieee")
        self.assertEqual(self.output.read_text(), inactive)
        self.source.write_text(generated)
        tail.write_text(self.header + "iCall generated_pattern\n")
        self.run_tool(*self.args, "--strict-ieee", "--pdl", tail, "--only_release_local_reset", reset)
        self.assertEqual(self.output.read_text(), generated)

    def test_strict_note_in_procedure(self):
        note = 'iNote -comment "literal \\{ and \\[3\\]"\n'
        self.source.write_text(self.header + self.binding + note)
        self.run_tool(*self.args, "--strict-ieee")
        result = self.output.read_text()
        self.assertIn(note, result)
        self.source.write_text(result)
        self.run_tool(*self.args, "--strict-ieee")
        self.assertEqual(result, self.output.read_text())

    def test_strict_library_is_inert(self):
        self.source.write_text(self.header.replace("Level 1", "Level 0") + self.binding +
                               "iProc generated_pattern {} { iReset; }\n")
        self.run_tool(*self.args, "--strict-ieee")
        empty = self.output.read_text()
        self.assertNotIn("iReset", empty)
        self.assertIn("iProc generated_pattern {} {\n;\n}", empty)
        self.source.write_text(empty)
        self.run_tool(*self.args, "--strict-ieee")
        self.assertEqual(empty, self.output.read_text())

    def test_execution_and_replay(self):
        self.source.write_text(self.header + self.binding + """\
iProc start {} {
    iReset
    iWrite {*}{p 1}
    iApply
    set args {q 1}
    iRead {*}$args
    iApply
}
iCall start
""")
        body = "iReset\niWrite p 0b1\niApply\niRead q 0b1\niApply\n"
        self.run_tool(*self.args)
        self.assertEqual(self.output.read_text(), "iPDLLevel 0\n" + self.binding + body)
        self.run_tool(*self.args, "--strict-ieee")
        expected = (self.header.replace("Level 1", "Level 0") + self.binding +
                    "# icl-pattern-generation entry\niProc generated_pattern {} {\n" +
                    body + "}\n").encode()
        self.assertEqual(self.output.read_bytes(), expected)
        flat = self.flat.read_bytes()
        self.run_tool("--icl", self.flat, "--pdl", self.source, "--strict-ieee",
                      "--debug", "--output", "reload/result.pdl")
        self.assertEqual((self.root / "reload/debug/M.icl").read_bytes(), flat)
        self.assertEqual((self.root / "reload/result.pdl").read_bytes(), expected)
        self.run_tool("--icl", "source.icl", "--top_module", "M", "--pdl", self.output,
                      "--strict-ieee", "--output", "replay.pdl")
        self.assertEqual((self.root / "replay.pdl").read_bytes(), expected)

    def test_width_failure_stays_catchable(self):
        self.source.write_text(self.header + self.binding +
                               "if {![catch {iWrite p(0) 2; iApply}]} {error expected}\n")
        self.run_tool(*self.args, "--strict-ieee")
        self.assertNotIn("iWrite", self.output.read_text())


if __name__ == "__main__":
    unittest.main()
