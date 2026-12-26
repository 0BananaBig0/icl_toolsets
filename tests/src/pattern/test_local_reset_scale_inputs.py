"""Pure construction tests. Never invoke a retargeter on the acceptance cases."""

from dataclasses import replace
import hashlib
import json
from pathlib import Path
import re
from tempfile import TemporaryDirectory
import unittest

import local_reset_scale as scale


class Construction(unittest.TestCase):
    def test_size_matrix(self):
        cases = {
            "hundreds": (1, 4, 257, 252, 4, 513, 2277),
            "thousands": (1, 20, 1281, 1260, 4, 2545, 11365),
            "ten_thousands": (10, 20, 12810, 12600, 40, 25450, 113650),
            "hundred_thousands": (100, 20, 128100, 126000, 400, 254500, 1136500),
            "millions": (1000, 20, 1281000, 1260000, 4000, 2545000, 11365000),
        }
        self.assertEqual(list(scale.CASES), list(cases))
        for name, expected in cases.items():
            with self.subTest(name=name):
                spec = scale.case_spec(name)
                counts = scale.audit_inventory(spec, scale.inventory(spec))
                self.assertEqual((spec.domains, spec.banks, counts.sibs, counts.payloads,
                                  counts.resets, counts.total, counts.bits), expected)
        with self.assertRaisesRegex(ValueError, "density"):
            scale.InventorySummary(500, 500, 1, 1001, 4501)

    def test_reset_graph(self):
        spec = scale.case_spec("ten_thousands")
        items = list(scale.inventory(spec))
        by_name = {item.path: item for item in items}
        self.assertEqual(len(by_name), 25450)
        for item in items:
            if item.role == "payload":
                prefix = item.path.split(".b")[0]
                for stage in (3, 2, 1, 0):
                    self.assertEqual(item.reset, f"{prefix}.r{stage}.release")
                    item = by_name[item.reset]
                self.assertIsNone(item.reset)
        last = "core.d0009."
        for path, change in [
            ("r3.release", dict(reset=last + "r3.release")),
            ("r2.release", dict(default=1)),
            ("open_b19", dict(reset="core.d0008.r3.release")),
            ("b19.p62.value", dict(reset=None)),
            ("b19.p62.value", dict(path=last + "b19.p61.value")),
        ]:
            with self.subTest(path=path, change=change):
                bad = (replace(e, **change) if e.path == last + path else e for e in items)
                with self.assertRaisesRegex(ValueError, last + path):
                    scale.audit_inventory(spec, bad)


    def test_matched_inputs(self):
        spec = scale.case_spec("hundreds")
        with TemporaryDirectory() as tmp:
            a, b = Path(tmp) / "a", Path(tmp) / "b"
            for root in (a, b):
                scale.write_inputs(spec, root)
                self.assertEqual(scale.audit_inputs(root).total, 513)
            self.assertEqual({p.name for p in a.iterdir()},
                             {"network.icl", "model.bsdl", "explicit.pdl",
                              "implicit.pdl", "case.json", "events.jsonl"})
            for path in a.iterdir():
                self.assertTrue(path.stat().st_size)
                self.assertEqual(path.read_bytes(), (b / path.name).read_bytes())
            explicit = (a / "explicit.pdl").read_text()
            implicit = (a / "implicit.pdl").read_text()
            self.assertEqual(explicit.count("iApply"), 12)
            self.assertEqual(implicit.count("iApply"), 8)
            projected = re.sub(r"iWrite core\.d0000\.r[0-3]\.release 0b1\niApply\n", "", explicit)
            self.assertEqual(projected, implicit)
            events = [json.loads(line) for line in (a / "events.jsonl").read_text().splitlines()]
            self.assertEqual([e["value"] for e in events], [1, 1, 254, 254, 128, 128, 254, 128])
            self.assertEqual(events[2]["target"], "core.d0000.b03.p62.value")
            self.assertEqual(events[-1]["target"], "core.d0000.b00.p00.value")

    def test_frozen_inputs(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp) / "inputs"
            scale.write_inputs(scale.case_spec("hundreds"), root)
            manifest = json.loads((root / "case.json").read_text())
            self.assertEqual(manifest["sha256"], {
                p.name: hashlib.sha256(p.read_bytes()).hexdigest()
                for p in root.iterdir() if p.name != "case.json"
            })
            original = root / "model.bsdl"
            copy = original.rename(root.parent / "external.bsdl")
            original.symlink_to(copy)
            with self.assertRaisesRegex(ValueError, "model.bsdl"):
                scale.audit_inputs(root)

    def test_unexpected_program(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp) / "inputs"
            scale.write_inputs(scale.case_spec("hundreds"), root)
            (root / "extra.pdl").write_text("iReset\n")
            with self.assertRaisesRegex(ValueError, "extra.pdl"):
                scale.audit_inputs(root)

    def test_event_boundaries(self):
        events = list(scale.functional_events(scale.case_spec("millions")))
        self.assertEqual(len(events), 7001)
        self.assertEqual(events[7 * 63 + 4].value, 255)
        self.assertEqual(events[-2].target, "core.d0999.b19.p62.value")
        self.assertEqual(events[-1].value, 128)

    def test_bad_connections(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp) / "inputs"
            scale.write_inputs(scale.case_spec("ten_thousands"), root)
            for name, before, after in [
                ("network.icl", "InputPort sel = sel_p62;", ""),
                ("network.icl", "1'b1: b19.so", "1'b1: b18.so"),
                ("network.icl", "d0009.ijtag_to_reset", "d0008.ijtag_to_reset"),
                ("network.icl", "1'b0: 1'b1", "1'b0: 1'b0"),
                ("network.icl", "r1.ijtag_to_reset", "r2.ijtag_to_reset"),
                ("implicit.pdl", "core.d0009.b19.p62", "core.d0009.b19.p61"),
                ("implicit.pdl", "iApply\n", ""),
                ("implicit.pdl", "iReset\n", "iReset\niWrite core.d0000.r0.release 0b1\n"),
                ("explicit.pdl", "r2.release", "r3.release"),
                ("events.jsonl", "b19.p62", "b19.p61"),
            ]:
                with self.subTest(before=before):
                    path = root / name
                    original = path.read_text()
                    self.assertIn(before, original)
                    path.write_text(original.replace(before, after, 1))
                    with self.assertRaisesRegex(ValueError, rf"{name}:\d+"):
                        scale.audit_inputs(root)
                    path.write_text(original)


if __name__ == "__main__":
    unittest.main()
