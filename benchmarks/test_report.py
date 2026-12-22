# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import tempfile
import unittest
from pathlib import Path

from report import generate, read, summarize


class ReportTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)

    def sample(self, name, backend=1):
        path = self.root / name
        path.mkdir()
        (path / "metadata.json").write_text('{"revision":"test"}')
        row = {
            "key": "rendering/quick/list/explicit",
            "first_frame_us": 500,
            "frame_us": [100, 40, 60],
            "backend": backend,
        }
        (path / "samples.jsonl").write_text(json.dumps(row))
        return path

    def test_swap_and_action_timings_stay_separate(self):
        _, metrics = read(self.sample("first"))
        key = "rendering/quick/list/explicit"
        self.assertEqual(metrics[key, "first_frame_us"][:2], [1, 500])
        self.assertEqual(metrics[key, "initial_action_frame_us"][:2], [1, 100])
        self.assertEqual(metrics[key, "warm_action_frame_us"][:2], [2, 50])
        self.assertEqual(metrics[key, "frame_us"][:2], [3, 60])

    def test_surface_traversals(self):
        path = self.sample("surface")
        key = "surfaces/quick/surfaceProduction/explicit"
        row = {
            "key": key,
            "frame_us": list(range(120)),
            "step_us": list(range(120, 240)),
        }
        (path / "samples.jsonl").write_text(json.dumps(row))
        _, metrics = read(path)
        self.assertEqual(metrics[key, "first_traversal_frame_us"][:2], [60, 29.5])
        self.assertEqual(metrics[key, "repeat_traversal_frame_us"][:2], [60, 89.5])
        self.assertEqual(metrics[key, "repeat_traversal_step_us"][:2], [60, 209.5])
        self.assertEqual(metrics[key, "warm_action_step_us"][:2], [119, 180])
        row["frame_us"] = row["frame_us"][:6]
        (path / "samples.jsonl").write_text(json.dumps(row))
        self.assertNotIn((key, "repeat_traversal_frame_us"), read(path)[1])

    def test_tails(self):
        self.assertIsNone(summarize(range(99))[3])
        self.assertEqual(summarize(range(1, 101))[:5], [100, 50.5, 95, 99, 100])

    def test_incompatible_backends(self):
        with self.assertRaisesRegex(ValueError, "backend"):
            generate([self.sample("software"), self.sample("gl", 3)], True)


if __name__ == "__main__":
    unittest.main()
