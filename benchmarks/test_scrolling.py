# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest

from scrolling import comparison, schedule, timings


class Scrolling(unittest.TestCase):
    def test_matched_rotations(self):
        jobs = list(schedule(False))
        self.assertEqual(len(jobs), 108)
        for start in range(0, 54, 9):
            orders = "".join(job["case"] for job in jobs[start : start + 9])
            self.assertEqual(orders, "ABCBCACAB")
            reverse = jobs[start + 54 : start + 63]
            self.assertEqual("".join(job["case"] for job in reverse), "CBAACBBAC")

    def test_paired_builds(self):
        jobs = list(comparison(False))
        self.assertEqual(len(jobs), 80)
        for first, second in zip(jobs[::2], jobs[1::2], strict=True):
            self.assertEqual(
                {first.pop("build"), second.pop("build")}, {"before", "after"}
            )
            self.assertEqual(first, second)

    def test_strict_refresh_thresholds(self):
        row = dict(
            count=40,
            start=1,
            end=401,
            cpu_ms=20,
            hz=100,
            actions=[{"action": a} for a in ["down"] * 20 + ["up"] * 20],
            frames=[10] * 36 + [11, 20, 21],
        )
        result = timings(row)
        self.assertEqual(result["over_one"], 3)
        self.assertEqual(result["over_two"], 1)
        self.assertEqual(result["median_ms"], 10)
        self.assertEqual(result["p95_ms"], 20)
        row["frames"].pop()
        with self.assertRaises(ValueError):
            timings(row)
