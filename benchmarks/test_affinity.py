# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import itertools
import tempfile
import unittest
from collections import Counter
from pathlib import Path

import affinity
import matched
from affinity_report import collect, compare, controls, improved, intervals
from matched_report import assess


class AffinityTests(unittest.TestCase):
    def test_sysfs_intersection(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "cpus"
            with self.assertRaisesRegex(RuntimeError, "topology"):
                affinity.masks({0, 1}, path)
            path.write_text("0-3,5,8-10\n")
            self.assertEqual(
                affinity.masks({2, 4, 5, 10}, path),
                {"unrestricted": [2, 4, 5, 10], "performance": [2, 5, 10]},
            )
            for permitted in ({4}, {0, 1}):
                with self.assertRaisesRegex(RuntimeError, "Allow both"):
                    affinity.masks(permitted, path)

    def test_effective_mask_and_boundaries(self):
        row = {
            "effective": [0, 1],
            "schedule_start": {"cpu": 0},
            "schedule_end": {"cpu": 1},
        }
        affinity.verify(row, [0, 1], True)
        with self.assertRaisesRegex(RuntimeError, "Expected CPUs"):
            affinity.verify(row, [0], False)
        for key in ("schedule_start", "schedule_end"):
            with self.assertRaisesRegex(RuntimeError, key):
                affinity.verify({**row, key: {"cpu": 2}}, [0, 1], True)

    def test_balance(self):
        for offset in range(2):
            positions, orders = Counter(), Counter()
            for i in range(30):
                groups = list(
                    itertools.batched(affinity.ordered(i, offset), 6, strict=True)
                )
                self.assertEqual(len(groups), 6)
                for pos, group in enumerate(groups):
                    case = group[0][0]
                    positions[case, pos] += 1
                    for j, triple in enumerate(itertools.batched(group, 3)):
                        mode = affinity.MODES[(i + offset + j) % 2]
                        self.assertTrue(all(row[:2] == (case, mode) for row in triple))
                        orders[case, mode, tuple(row[-1] for row in triple)] += 1
            self.assertEqual(
                positions,
                Counter({(c, p): 5 for c in affinity.CASES for p in range(6)}),
            )
            self.assertEqual(
                orders,
                Counter(
                    {
                        (c, m, o): 5
                        for c in affinity.CASES
                        for m in affinity.MODES
                        for o in matched.ORDERS
                    }
                ),
            )

    def test_missing_round(self):
        with self.assertRaisesRegex(ValueError, "Missing"):
            collect(iter([]), "offscreen", 0, False, {})

    def test_pair_before_summarizing(self):
        result = compare([20, 10, 44], [10, 20, 40])
        self.assertEqual(result["change"], 0)
        self.assertEqual(result["paired"]["median"], 4)
        self.assertEqual(result["paired_pct"]["median"], 10)
        self.assertNotIn("paired_pct", compare([1, 1], [0, 1]))

    def test_resample_triples(self):
        columns = {"prodA": [5, 20, 10], "prodB": [10, 40, 20], "trial": [6, 21, 11]}
        ci = intervals(columns)
        self.assertEqual(ci, intervals(columns))
        self.assertEqual(ci["prodB-prodA"]["change"], [100, 100])
        self.assertEqual(ci["trial-prodA"]["paired"], [1, 1])
        self.assertLess(*ci["trial-prodA"]["change"])

    def test_classification(self):
        key = "late/Auto/default/app_us/prodB-prodA"
        for x, y, repeat in (
            (11, 12, True),
            (-11, -12, True),
            (11, -12, False),
            (10, 12, False),
        ):
            self.assertEqual(bool(assess({key: x}, {key: y})["inconclusive"]), repeat)
        before = controls([{key: -11}, {key: 10}], "app_us")
        self.assertEqual(before, {"n": 2, "median_abs": 10.5, "crossings": 1})
        self.assertFalse(improved(before, controls([{key: 0}, {key: 11}], "app_us")))
        self.assertTrue(improved(before, controls([{key: 5}, {key: -5}], "app_us")))
