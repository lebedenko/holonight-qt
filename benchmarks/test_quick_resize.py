# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest
from unittest.mock import patch

from quick_resize import metrics, schedule


class QuickResize(unittest.TestCase):
    def test_rotation(self):
        jobs = list(schedule(False))
        self.assertEqual(len(jobs), 240)
        self.assertEqual(sum(j["app"] != "fixture" for j in jobs), 144)
        self.assertEqual(len(list(schedule(True))), 20)
        for app, page, cases in (
            ("quick", "input", "ABC"),
            ("fixture", "settings", "BC"),
        ):
            for index in range(6):
                group = [
                    j
                    for j in jobs
                    if j["app"] == app and j["page"] == page and j["round"] == index + 1
                ]
                offset = index % len(cases)
                order = cases[offset:] + cases[:offset]
                self.assertEqual("".join(j["case"] for j in group), order + order[::-1])

    def setUp(self):
        steps = []
        for _ in range(3):
            for i in [*range(1, 21), *range(19, -1, -1)]:
                steps.append(
                    dict(
                        width=1000 - i * 10,
                        height=660 - i * 4,
                        call=0.1,
                        latency=1,
                        interval=2,
                    )
                )
        self.row = dict(
            app="quick",
            plugins=[],
            case="A",
            style="Fusion",
            platform="wayland",
            renderer="software",
            hz=60,
            dpr=1,
            steps=steps,
            cpu_ms=100,
            elapsed_ms=240,
        )

    @patch("quick_resize.validate_plugins")
    def test_direction(self, validate):
        self.row["steps"][0]["interval"] = 40
        self.row["elapsed_ms"] += 38
        result = metrics(self.row, False)
        validate.assert_called_once()
        self.assertEqual(result["shrink_over_2"], 1)
        self.assertEqual(result["grow_over_1"], 0)
        self.assertEqual(result["all_interval_p95"], 2)

    @patch("quick_resize.validate_plugins")
    def test_reject(self, _):
        for change in (
            dict(hz=59),
            dict(style="Holonight"),
            dict(dpr=2),
            dict(cpu_ms=float("nan")),
            dict(steps=self.row["steps"][:-1]),
            dict(elapsed_ms=241),
        ):
            with self.assertRaises(ValueError):
                metrics(self.row | change, False)
        for change in (
            dict(width=990),
            dict(call=0),
            dict(latency=3),
            dict(interval=float("inf")),
        ):
            steps = self.row["steps"].copy()
            steps[-1] = steps[-1] | change
            with self.assertRaises(ValueError):
                metrics(self.row | dict(steps=steps), False)
