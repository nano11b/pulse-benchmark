import unittest
import tempfile
import sys
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "linux"))
import suite as s


class SuiteTests(unittest.TestCase):
    def setUp(self):
        s.reset()
        self.report = dict(
            samples=[[10.0, 12.0, 11.0] for _ in range(12)],
            profile="Extended",
            date="2026-01-01",
            selected=list(s.KEYS),
            system=dict(cpu='Test CPU, "quoted"', gpu="Example", workers=1),
            stopped=False,
        )

    def test_import_and_scoring(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "report.csv"
            import csv

            with path.open("w") as f:
                w = csv.writer(f)
                w.writerow(s.HEADER)
                for i in range(12):
                    w.writerow(
                        [
                            "2026-01-01",
                            s.GROUPS[s.GROUP[i]],
                            s.NAMES[i],
                            s.UNITS[i],
                            "11.00000",
                            10,
                            12,
                            11,
                            "OK",
                            1,
                            "Extended",
                            "Example CPU",
                            "GPU",
                            "",
                        ]
                    )
            base = s.read_reference(path)
            self.report["samples"][7] = [5.0, 6.0, 5.5]
            self.assertAlmostEqual(s.scores(self.report, base)[4], 1000 * 2 ** (1 / 16))
            self.report["system"]["gpu"] = "llvmpipe"
            self.assertIsNone(s.scores(self.report, base)[4])
            self.report["profile"] = "Quick"
            self.assertFalse(any(s.scores(self.report, base)))
            path.write_text(path.read_text().replace("11.00000", "15.00000", 1))
            with self.assertRaises(ValueError):
                s.read_reference(path)

    def test_spread(self):
        self.assertEqual(s.metrics([42]), (42, None))
        self.assertEqual(s.metrics([2, 4, 3]), (3, 200 / 3))
        self.assertEqual(s.metrics([1, None, 5]), (None, None))

    def test_history_and_cancel(self):
        with tempfile.TemporaryDirectory() as d:
            state = s.history()
            for _ in range(21):
                s.remember(state, self.report)
            self.assertEqual(len(state["runs"]), 20)
            self.assertEqual(len(s.history()["runs"]), 0)
            self.assertFalse(hasattr(s, "export"))
            s.cancel()
            self.assertTrue(s.run(["cpu"], False, d)["stopped"])

    def test_native_and_thermal_stop(self):
        self.assertEqual(s.native.verify(0), 1)
        self.assertEqual(s.native.verify(1), 1)
        with self.assertRaises(ValueError):
            s.stress("Memory", 1, 85, {"cpu": 90}, lambda x: None)
        with patch.object(s, "temps", return_value={}):
            msg, _ = s.stress("Memory", 1, 85, {"cpu": 72}, lambda x: None)
            self.assertEqual(msg, "Sensor lost")

    def test_storage_cleanup(self):
        with tempfile.TemporaryDirectory() as d:
            result = {}
            try:
                s.disk(d, 1, lambda i, v: result.update({i: v}))
            except OSError as e:
                if e.errno not in (22, 95):
                    raise
                self.skipTest("Direct I/O not supported")
            self.assertEqual(set(result), {8, 9, 10, 11})
            self.assertEqual(list(Path(d).iterdir()), [])

    def test_regressions(self):
        from copy import deepcopy

        self.report["system"].update(ram="16", volume=42, gpu_index=0)
        old = deepcopy(self.report)
        self.report["samples"] = [[9] * 3 for _ in range(12)]
        self.assertFalse(s.regressions(self.report, [old] * 2))
        self.assertEqual(len(s.regressions(self.report, [old] * 3)), 11)
        self.report["samples"][7] = [13] * 3
        self.report["system"].update(volume=3, gpu_index=1)
        self.assertEqual(set(s.regressions(self.report, [old] * 3)), set("0124567"))
        self.report["profile"] = "Quick"
        self.assertFalse(s.regressions(self.report, [old] * 3))

    def test_device_index(self):
        s.select_gpu(-1)
        for index in (-2, s.native.device_count()):
            with self.assertRaises(ValueError):
                s.select_gpu(index)
        self.assertEqual(s.gpu_index, -1)
