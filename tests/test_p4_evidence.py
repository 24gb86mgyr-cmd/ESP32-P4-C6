import importlib.util
import json
import os
import tempfile
import unittest
from pathlib import Path

p = Path(__file__).resolve().parents[1] / "tools" / "p4_evidence.py"
spec = importlib.util.spec_from_file_location("p4_evidence", p)
e = importlib.util.module_from_spec(spec)
spec.loader.exec_module(e)


def export(rows=None):
    if rows is None:
        rows = ["EV|4294967295|1|123|0|2|0|0|255|0|0", "EV|0|1500|122|0|0|0|0|255|0|0"]
    return "\r\n".join([
        "SYSTEM> LAB EVIDENCE EXPORT",
        f"EDGE_EVIDENCE=1 BOOT=1234ABCD SNAP=7 COUNT={len(rows)} PAGES={(len(rows)+7)//8} DROPPED=11",
        *rows, f"EDGE_EVIDENCE_END BOOT=1234ABCD SNAP=7 COUNT={len(rows)}",
        "SYSTEM> ",
    ])


class EvidenceTests(unittest.TestCase):
    def test_valid(self):
        r=e.parse_export(export())
        self.assertEqual(r["count"], 2)
        self.assertEqual(r["rows"][1]["seq"], 0)
        self.assertEqual(len(r["source_sha256"]), 64)
        self.assertEqual(r["source_sha256"], e.parse_export(export().replace("\r\n", "\n"))["source_sha256"])

    def test_bad(self):
        for bad in (
            export().split("EDGE_EVIDENCE_END")[0],
            export().replace("SNAP=7 COUNT=2\r\nSYSTEM", "SNAP=8 COUNT=2\r\nSYSTEM"),
            export().replace("EV|0|1500", "EV|1|1500"),
            export().replace("EV|0|1500", "EV|0|0"),
            export().replace("|255|", "|256|"),
            export().replace("|255|", "|oops|"),
            export().replace("PAGES=1", "PAGES=2"),
            export().replace("COUNT=2", "COUNT=3"),
            export() + "\n" + export(),
        ):
            with self.subTest(bad=bad), self.assertRaises(e.InvalidSnapshot):
                e.parse_export(bad)

    def test_archive_no_overwrite(self):
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)/"snapshot.json"
            r=e.parse_export(export())
            e.save_new(path,r)
            self.assertEqual(json.loads(path.read_text())["rows"],r["rows"])
            self.assertEqual(path.stat().st_mode & 0o777,0o600)
            with self.assertRaises(FileExistsError):
                e.save_new(path,r)


if __name__=="__main__":
    unittest.main()
