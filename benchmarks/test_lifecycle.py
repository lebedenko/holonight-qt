# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

import io
import json
import tempfile
import unittest
from pathlib import Path

from lifecycle import checkpoints, expected, matched, schedule, validate
from lifecycle_diagnostics import assess, cache_check
from lifecycle_report import analyze, paired, regenerate


def example(count=250, case="C"):
    points = [
        dict(
            cycle=n,
            idle=idle,
            windows=2,
            hidden=1,
            objects=100,
            descriptors=4,
            threads=3,
            watches=2,
            inotify=1,
            private_kib=1200 + min(n, 5) * 500,
            rss_kib=8000,
            pss_kib=5200,
            private_clean_kib=400,
            private_dirty_kib=800 + min(n, 5) * 500,
            anonymous_kib=700,
        )
        for n, idle in [(i, 0) for i in checkpoints(count)] + [(count, 1), (count, 5)]
    ]
    steps = [
        [dict(action=a, ms=1, cpu_ms=0.5) for a in expected("quick")]
        for _ in range(count)
    ]
    return dict(
        count=count,
        points=points,
        steps=steps,
        app="quick",
        case=case,
        integration=case,
        pass_id=1,
        round=0,
        launch=4,
        first=6,
        exit=0,
        qt="6.12",
        width=840,
        height=700,
        hz=60,
        dpr=1.5,
        platform="wayland",
        screen="HEADLESS-1",
        renderer="software",
        style="Holonight" if case == "C" else "Fusion",
    )


class Lifecycle(unittest.TestCase):
    def test_rotations(self):
        self.assertEqual(
            [o for _, _, o in schedule()], ["ABC", "BCA", "CAB", "CBA", "ACB", "BAC"]
        )
        self.assertEqual(len(schedule(True)), 12)
        self.assertEqual(checkpoints(1000)[-4:], [375, 500, 750, 1000])

    def test_retry_every_case(self):
        def run(p, i, attempt, order, rows):
            rows.append(dict(case="A", attempt=attempt))
            if attempt == 1:
                raise RuntimeError("crash")
            rows.extend(dict(case=c, attempt=attempt) for c in order[1:])

        result = []
        rejected = io.StringIO()
        matched(schedule()[:1], run, result.append, rejected)
        self.assertEqual([r["attempt"] for r in result], [2] * 3)
        self.assertIn("crash", rejected.getvalue())

    def test_checkpoint_and_actions(self):
        row = example()
        validate(row)
        row["points"].pop(2)
        with self.assertRaises(ValueError):
            validate(row)
        row = example()
        row["steps"][-1].pop()
        with self.assertRaises(ValueError):
            validate(row)
        row = example()
        row["points"][0]["watches"] = -1
        with self.assertRaises(ValueError):
            validate(row)
        with self.assertRaises(ValueError):
            validate(example() | dict(exit=1))

    def test_plateau_and_growth(self):
        row = example(1000)
        self.assertFalse(analyze(row)["flags"])
        for p in row["points"]:
            p["private_kib"] += 3 * p["cycle"]
            p["descriptors"] += p["cycle"] // 100
        report = analyze(row)
        self.assertEqual(report["metrics"]["slope_250_1000"], 300)
        self.assertEqual(report["metrics"]["descriptors_50_250"], 2)
        self.assertEqual(report["flags"], ["descriptors", "memory"])

    def test_destruction(self):
        def sample(n, phase, objects):
            return dict(
                cycle=n,
                phase=phase,
                created={"row": n},
                destroyed={"row": n - objects},
                live=objects,
                timers={},
                windows=0,
                descriptors=2,
                threads=1,
                watches=0,
            )

        for name in ("retain", "bounded"):
            points = [sample(0, "start", 0)] + [
                sample(i, "cycle", i if name == "retain" else 1) for i in (1, 5, 25)
            ]
            points.extend(
                sample(25, k, 0) for k in ("unloaded", "gc", "teardown", "trim")
            )
            row = dict(count=25, scenario=name, points=points)
            self.assertEqual(assess(row), ["live"] if name == "retain" else [])
            points[-2]["destroyed"]["row"] -= 1
            with self.assertRaises(ValueError):
                assess(row)

    def test_cache_eviction(self):
        lines = ["ASSETS 250 204 33493434 33554432", "IMAGES 50 16588800"]
        self.assertEqual(cache_check(lines)["images"][0], 50)
        for line in (
            "ASSETS 250 250 33493434 33554432",
            "ASSETS 250 204 33554433 33554432",
        ):
            with self.assertRaises(ValueError):
                cache_check([line, lines[1]])

    def test_paired_savings(self):
        self.assertEqual(paired([(i + 10, i) for i in range(6)])["ci95"], [10, 10])

    def test_offline(self):
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            (directory / "metadata.json").write_text(
                json.dumps(
                    dict(mode="smoke", apps=["quick"], count=1, schedule=schedule()[:1])
                )
            )
            raw = directory / "raw.jsonl"
            raw.write_text("".join(json.dumps(example(1, c)) + "\n" for c in "ABC"))
            report = regenerate(directory)
            self.assertEqual(
                report, json.loads((directory / "summary.json").read_text())
            )
            self.assertEqual(report["contrasts"]["quick/1/C-B"]["peak"], 0)
            raw.write_text(json.dumps(example(1)))
            with self.assertRaises(ValueError):
                regenerate(directory)
