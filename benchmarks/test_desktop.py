# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import io
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

import desktop as driver
import desktop_report as report


def paths(app, case):
    plugins = []
    if case != "A":
        plugins.append("/lib/qt6/plugins/platformthemes/libqholonight.so")
    if app != "widgets":
        plugins.extend(
            [
                "/lib/qt6/qml/Holonight/Core/libholonight_core_qml.so",
                "/lib/qt6/qml/Holonight/Controls/libholonight_controls_qml.so",
            ]
        )
    if case == "C":
        plugins.append(
            "/lib/qt6/plugins/styles/libholonight.so"
            if app == "widgets"
            else "/lib/qt6/qml/Holonight/libholonight_qml.so"
        )
    return plugins


class Desktop(unittest.TestCase):
    def test_configurations(self):
        for case in report.CASES:
            with TemporaryDirectory() as d:
                env = driver.environment(Path(d), case, 1.25)
                self.assertEqual(
                    env["QT_QPA_PLATFORMTHEME"], "" if case == "A" else "holonight"
                )
                self.assertEqual(
                    env["QT_QUICK_CONTROLS_STYLE"],
                    "Holonight" if case == "C" else "Fusion",
                )
                self.assertNotIn("QT_QPA_GENERIC_PLUGINS", env)
                self.assertFalse(
                    Path(env["HOLONIGHT_APPEARANCE_FILE"]).stat().st_mode & 0o222
                )
            for app in report.APPS:
                report.validate_plugins(paths(app, case), "/lib", app, case)
                with self.assertRaises(ValueError):
                    report.validate_plugins(
                        paths(app, case) + ["/other/libholonight.so"], "/lib", app, case
                    )
        with self.assertRaises(ValueError):
            report.validate_plugins(paths("quick", "C"), "/lib", "quick", "B")
        with self.assertRaises(ValueError):
            report.validate_plugins([], "/lib", "quick", "A")

    def test_rotation(self):
        jobs = report.schedule(False, report.PLAN)
        for scenario, (rounds, count) in report.PLAN.items():
            subset = [j for j in jobs if j["scenario"] == scenario and j["round"] >= 0]
            self.assertEqual(len(subset), rounds * 6 * (1 if scenario == "W7" else 3))
            self.assertTrue(all(j["count"] == count for j in subset))
            halves = [[j["case"] for j in subset if j["run"] == run] for run in (1, 2)]
            self.assertEqual(halves[0][:9], list("ABCBCACAB"))
            for i in range(0, len(halves[0]), 3):
                self.assertEqual(halves[0][i : i + 3], halves[1][i : i + 3][::-1])

    @patch("desktop.select.select")
    def test_completion(self, select):
        proc = Mock()
        select.return_value = ([], [], [])
        with self.assertRaises(TimeoutError):
            driver.receive(proc, 1)
        select.return_value = ([proc.stdout], [], [])
        proc.stdout.readline.side_effect = [b'{"error":"resize"}', b"", b'{"cycle":5}']
        for _ in range(2):
            with self.assertRaises(RuntimeError):
                driver.receive(proc, 1)
        self.assertEqual(driver.receive(proc, 1), {"cycle": 5})

    @patch("desktop.collect")
    def test_rejected_process(self, collect):
        log = io.StringIO()
        failure = driver.InteractionError("menu")
        collect.side_effect = [failure, {"ms": 900}, failure, failure, failure]
        self.assertEqual(driver.observation({}, {}, False, log), {"ms": 900})
        self.assertEqual(json.loads(log.getvalue())["rejected"], "menu")
        with self.assertRaises(driver.InteractionError):
            driver.observation({}, {}, True, log)
        with self.assertRaises(driver.InteractionError):
            driver.observation({}, {}, False, log)
        self.assertEqual(collect.call_count, 5)

    def test_resources(self):
        before = (2, 0.2, {"1": [0, 2]}, None)
        after = (4, 0.7, {"1": [0, 8]}, None)
        rates = driver.rates(before, after)
        self.assertAlmostEqual(rates["cpu_pct"], 25)
        self.assertAlmostEqual(rates["cpu_s_hour"], 900)
        self.assertEqual(rates["timeslices_s"], 3)
        self.assertIsNone(rates["wakeups_s"])
        self.assertEqual(
            driver.rates(before[:3] + (4,), after[:3] + (10,))["wakeups_s"], 3
        )
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "smaps_rollup").write_text(
                "header\nPrivate_Clean: 3 kB\nPrivate_Dirty: 5 kB\nPss: 10 kB\nRss: 16 kB\n"
            )
            values = report.aggregate([driver.memory(root)] * 3)
            self.assertEqual(values["private_kib"], 24)
            self.assertEqual(values["pss_kib"], 30)
        self.assertIsNone(
            report.aggregate([{"wakeups": 1}, {"wakeups": None}])["wakeups"]
        )

    def test_intervals(self):
        self.assertEqual(
            report.budgets([10, 11, 12, 22], 100), {"over_1_pct": 50, "over_2_pct": 25}
        )
        with self.assertRaises(ValueError):
            report.budgets([], 60)
        points = [
            {
                "cycle": i,
                "objects": i,
                "threads": 1,
                "fds": 2,
                "windows": 1,
                "private_kib": 40 + i,
                "pss_kib": 80 - i,
            }
            for i in (0, 5, 25, 50)
        ]
        growth = report.retention(points, [0, 5, 25, 50])
        self.assertEqual(growth["growth_25_pss_kib"], -25)
        with self.assertRaises(ValueError):
            report.retention(points[:3], [0, 5, 25, 50])
        left, right = [4, 6, 9], [1, 3, 2]
        result = report.difference(left, right)
        self.assertEqual(result, report.difference(left, right))
        self.assertEqual((result["median"], result["p95"]), (3, 7))

    def test_offline(self):
        meta = {
            "smoke": True,
            "scenarios": ["W6"],
            "platform": "offscreen",
            "prefix": "/lib",
            "scale": 1.25,
            "revision": "test",
            "qt": "6",
        }
        jobs = report.schedule(True, ["W6"])
        rows = [
            dict(
                j,
                style="holonight" if j["case"] == "C" else "fusion",
                plugins=paths(j["app"], j["case"]),
                actions=[{"action": "resize", "ms": 1, "cpu_ms": 0.5}] * 2,
                start=1,
                end=3,
                cpu_ms=1,
                frames=[1],
                platform="offscreen",
                display="offscreen",
                screen="",
                renderer="software",
                hz=60,
                dpr=1.25,
                width=400,
                height=300,
                sizes=[[416, 312], [400, 300]],
            )
            for j in jobs
        ]
        with TemporaryDirectory() as d:
            root = Path(d)
            (root / "metadata.json").write_text(json.dumps(meta))
            (root / "schedule.json").write_text(json.dumps(jobs))
            (root / "samples.jsonl").write_text("\n".join(map(json.dumps, rows)))
            report.regenerate(root)
            output = (root / "report.json").read_text()
            report.regenerate(root)
            self.assertEqual(output, (root / "report.json").read_text())
            self.assertTrue((root / "report.md").exists())
        for invalid in (rows[:-1], rows + [rows[0]], [rows[1]] + rows[1:]):
            with self.assertRaises(ValueError):
                report.analyze(meta, jobs, invalid)
        for change in (
            {"style": "holonight"},
            {"actions": []},
            {"sizes": []},
            {"hz": 90},
            {"dpr": 1},
        ):
            with self.assertRaises(ValueError):
                report.analyze(meta, jobs, [rows[0] | change] + rows[1:])
