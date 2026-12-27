# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest

from scrolling import comparison, resize_timings, schedule, timings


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

    def test_resize_rotations(self):
        jobs = list(schedule(False, resize=True))
        self.assertEqual(len(jobs), 72)
        for start, page in [(0, "resize-input"), (18, "resize-navigation")]:
            for offset, order in [(0, "ABCBCACAB"), (36, "CBAACBBAC")]:
                batch = jobs[start + offset : start + offset + 18]
                self.assertEqual("".join(j["case"] for j in batch), order * 2)
                self.assertTrue(
                    all(j["scenario"] == page and j["count"] == 120 for j in batch)
                )

    def test_resize_measurements(self):
        row = dict(
            width=900,
            height=680,
            count=120,
            start=1,
            end=1201,
            cpu_ms=200,
            hz=100,
            actions=[
                {"action": a, "ms": i + 1}
                for i, a in enumerate(["shrink"] * 20 + ["grow"] * 20)
            ]
            * 3,
            sizes=[
                [900 - 6 * i, 680 - 4 * i] for i in (*range(1, 21), *range(19, -1, -1))
            ]
            * 3,
            frames=[10] * 116 + [11, 20, 21],
        )
        result = resize_timings(row)
        self.assertEqual(result["latency_median_ms"], 20.5)
        self.assertEqual(result["latency_p95_ms"], 38)
        self.assertEqual(result["over_one"], 3)
        self.assertEqual(result["over_two"], 1)
        for key in ("frames", "actions", "sizes"):
            with self.assertRaises(ValueError):
                resize_timings(dict(row, **{key: row[key][:-1]}))
        row["sizes"][19] = [781, 600]
        with self.assertRaises(ValueError):
            resize_timings(row)

    def test_visible_item_interaction(self):
        jobs = list(schedule(False, interaction=True))
        self.assertEqual(len(jobs), 108)
        for start, view in enumerate(("list", "tree", "table")):
            for offset, order in [(0, "ABCBCACAB"), (54, "CBAACBBAC")]:
                index = offset + start * 18
                batch = jobs[index : index + 18]
                self.assertEqual("".join(j["case"] for j in batch), order * 2)
                self.assertTrue(
                    all(j["scenario"] == f"interaction-{view}" for j in batch)
                )

        row = dict(
            next(schedule(True, interaction=True)),
            start=1,
            end=401,
            cpu_ms=20,
            hz=100,
            actions=[
                {"action": name, "ms": i + 1}
                for i, name in enumerate(
                    ["down", "up", "click-next", "click-back"] * 10
                )
            ],
            frames=[10] * 39,
        )
        result = timings(row)
        self.assertEqual(result["latency_median_ms"], 20.5)
        self.assertEqual(result["latency_p95_ms"], 38)
        self.assertEqual(result["p95_ms"], 10)
        for change in ({"action": "up"}, {"ms": 0}, {"ms": float("nan")}):
            with self.assertRaises(ValueError):
                timings(
                    dict(row, actions=[row["actions"][0] | change, *row["actions"][1:]])
                )
