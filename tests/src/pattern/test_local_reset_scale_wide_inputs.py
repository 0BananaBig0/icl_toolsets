"""Offline construction and audit of the four sub-100,000 examples."""

from dataclasses import replace
import hashlib
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import local_reset_scale as scale


class Examples(unittest.TestCase):
    def test_sub_100k_sizes(self):
        self.assertCountEqual(scale.EXAMPLES, ("d05", "d20", "d39", "wide"))
        for name, total, resets in (("d05", 12725, 20), ("d20", 50900, 80), ("d39", 99255, 156)):
            with self.subTest(name=name):
                spec = scale.case_spec(name)
                counts = scale.audit_inventory(spec, scale.inventory(spec))
                self.assertEqual((counts.total, counts.resets), (total, resets))


class WideInputs(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.inputs = Path(temp.name) / "inputs"
        self.spec = scale.case_spec("wide")
        scale.write_inputs(self.spec, self.inputs)

    def test_inventory(self):
        items = list(scale.inventory(self.spec))
        self.assertEqual(scale.audit_inventory(self.spec, items),
                         scale.InventorySummary(1, 3, 4, 8, 3005))
        for i, item in enumerate(items[5:]):
            self.assertEqual(item, scale.Element(f"core.d0000.tdr{i}", "payload", 1000,
                                                 "core.d0000.r3.release", ("core.open_d0000",), i + 4))
        for change in (dict(width=8), dict(reset="core.d0000.r2.release"), dict(position=5)):
            with self.subTest(change=change), self.assertRaises(ValueError):
                scale.audit_inventory(self.spec, items[:-1] + [replace(items[-1], **change)])

    def test_shared_domain(self):
        network = (self.inputs / "network.icl").read_text()
        domain = network.split("Module Domain {")[1].split("Module Network {")[0]
        self.assertEqual(domain.count("ScanRegister "), 3)
        self.assertNotIn("Module Bank", network)
        self.assertNotIn("Module Leaf", network)
        for port in ("CaptureEnPort ijtag_ce", "ShiftEnPort ijtag_se",
                     "UpdateEnPort ijtag_ue", "ResetPort ijtag_reset"):
            self.assertEqual(domain.count(port + ";"), 1)
        for i, source in enumerate(("r3.so", "tdr0[0]", "tdr1[0]")):
            self.assertIn(f"ScanRegister tdr{i}[999:0] {{ ScanInSource {source}; "
                          f"CaptureSource tdr{i};", domain)
        self.assertIn("ScanOutPort so { Source tdr2[0]; }", domain)
        self.assertIn("InputPort ijtag_reset = d0000.ijtag_to_reset;", network)

    def test_callers_and_retention(self):
        explicit = (self.inputs / "explicit.pdl").read_text().splitlines()
        implicit = (self.inputs / "implicit.pdl").read_text().splitlines()
        self.assertEqual(explicit[:3] + explicit[11:], implicit)
        self.assertEqual(explicit[3:11], [line for i in range(4) for line in
                                        (f"iWrite core.d0000.r{i}.release 0b1", "iApply")])
        a, b, c, d = ("10100101", "00111100", "10010110", "01011010")
        expected = [(0, a), (0, a), (1, b), (1, b), (2, c), (2, c), (0, d), (0, d), (1, b), (2, c)]
        self.assertEqual(implicit[4::2], ["iApply"] * 10)
        for i, (tdr, byte) in enumerate(expected):
            kind = "iWrite" if i in (0, 2, 4, 6) else "iRead"
            self.assertEqual(implicit[3 + i * 2], f"{kind} core.d0000.tdr{tdr} 0b{byte * 125}")

    def test_audit_inputs(self):
        self.assertEqual(scale.audit_inputs(self.inputs), scale.InventorySummary(1, 3, 4, 8, 3005))

    def test_reject_rehashed_mutations(self):
        changes = (
            ("network.icl", "InputPort ijtag_ce = ce", "InputPort ijtag_ce = se"),
            ("network.icl", "ScanInSource tdr0[0]", "ScanInSource tdr0[1]"),
            ("network.icl", "CaptureSource tdr1", "CaptureSource tdr0"),
            ("network.icl", "d0000.ijtag_to_reset", "~trst"),
            ("events.jsonl", '"width": 1000', '"width": 999'),
            ("explicit.pdl", "r3.release 0b1", "r3.release 0b0"),
            ("implicit.pdl", "tdr1 0b00111100", "tdr1 0b10111100"),
            ("implicit.pdl", "10010110\niApply\n", "10010111\niApply\n"),
        )
        manifest = self.inputs / "case.json"
        original = manifest.read_text()
        for name, before, after in changes:
            with self.subTest(before=before):
                path = self.inputs / name
                text = path.read_text()
                self.assertIn(before, text)
                path.write_text(text.replace(before, after, 1))
                changed = json.loads(original)
                changed["sha256"][name] = hashlib.sha256(path.read_bytes()).hexdigest()
                manifest.write_text(json.dumps(changed))
                with self.assertRaisesRegex(ValueError, name + ":"):
                    scale.audit_inputs(self.inputs)
                path.write_text(text)


if __name__ == "__main__":
    unittest.main()
