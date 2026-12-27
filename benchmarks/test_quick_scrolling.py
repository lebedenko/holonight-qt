# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

import quick_scrolling_report as q
from quick_scrolling import fixture, settings
from test_presentation import sample


class Scrolling(unittest.TestCase):
    def test_schedule(self):
        screening = q.schedule("desktop", [])[1:]
        self.assertEqual([len(g) for g in screening], [18] * 3)
        self.assertEqual(len({g[0]["case"] + g[0]["geometry"] for g in screening}), 3)
        with self.assertRaises(ValueError):
            q.schedule("desktop", ["V2"])
        for candidates in (["V1"], ["V3", "V4"], ["optimized"]):
            groups = q.schedule("desktop", candidates)[1:]
            self.assertEqual(len(groups), 36)
            for i in range(6):
                for j in range(3):
                    self.assertEqual(
                        [dict(job, run=2) for job in reversed(groups[i * 3 + j])],
                        groups[18 + i * 3 + 2 - j],
                    )

    def test_normalization(self):
        native = {
            k: dict(
                delegate=h, points=12, family="Inter", list_cacheBuffer=320, range=583.7
            )
            for k, h in zip("ABC", (26, 32, 36))
        }
        props, delegate = settings(dict(case="A", variant="V4", geometry="G3"), native)
        self.assertEqual(props, {"cacheBuffer": 584})
        self.assertEqual(
            delegate, {"height": 36, "font.family": "Inter", "font.pointSize": 12}
        )
        self.assertEqual(
            settings(dict(case="C", variant="V5", geometry="G0"), native),
            ({"cacheBuffer": 640, "reuseItems": True}, {}),
        )

    def test_fixture_restores_default(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "Main.qml"
            job = q.schedule("smoke", [], default_fixture=True)[0][0]
            self.assertTrue(job["fixture"])
            fixture(path, job, {})
            self.assertNotIn(
                "cacheBuffer:", path.read_text().split("id: navItemDelegate")[0]
            )
            fixture(
                path,
                dict(job, variant="V3"),
                {"A": dict(range=374, list_cacheBuffer=320)},
            )
            self.assertEqual(path.read_text().count("cacheBuffer: 640"), 1)
        diagnostic = q.schedule("diagnostics", ["optimized"], default_fixture=True)
        self.assertEqual(len(diagnostic), 19)
        self.assertTrue(all(not j["fixture"] for g in diagnostic[1:] for j in g))

    def test_cache_edges(self):
        row = dict(origin=7, delegate=36, list_height=172, list_count=21)
        self.assertEqual(q.intersecting(row, 7, 320), list(range(14)))
        self.assertEqual(q.intersecting(row, 7 + 12, 320), list(range(14)))
        self.assertEqual(q.intersecting(row, 7 + 13, 320), list(range(15)))
        self.assertEqual(q.intersecting(row, 7 + 584, 584), list(range(21)))
        self.assertEqual(q.intersecting(row, 7 + 36), list(range(1, 6)))

    def test_reassignment(self):
        snap = dict(visible=[0], instantiated=[0], events=[["created", 1, 0]])
        end = dict(
            visible=[1],
            instantiated=[1],
            events=[["pooled", 1, 0], ["reassigned", 1, 1], ["reused", 1, 1]],
        )
        row = dict(variant="V1", initial=snap, steps=[dict(snapshot=end)])
        self.assertEqual(q.lifecycle(row)["peak"], 1)
        with self.assertRaises(ValueError):
            q.lifecycle(dict(row, variant="V4"))
        end["events"].append(["destroyed", 2, 1])
        with self.assertRaises(ValueError):
            q.lifecycle(row)

    def test_pairing(self):
        left = [dict(ms=i + 10) for i in range(6)]
        right = [dict(ms=i + 12) for i in range(6)]
        self.assertEqual(q.compare(left, right)["ms"]["ci95"], [-2, -2])
        with self.assertRaises(ValueError):
            q.compare(left, right[:-1])

    def test_offline(self):
        groups = q.schedule("desktop", ["V1"])
        rows = []
        for group in groups:
            for job in group:
                row = sample(job) | dict(
                    list_count=21,
                    delegate=12,
                    list_width=200,
                    list_height=172,
                    startup_ms=1,
                    open_ms=2,
                    list_cacheBuffer=320,
                    list_reuseItems=job["variant"] == "V1",
                    family="Inter",
                    points=12,
                )
                for s in row["steps"]:
                    s.update(
                        sync_start=s["request"],
                        sync_end=s["request"] + 1,
                        render_start=s["request"] + 2,
                        render_end=s["request"] + 3,
                    )
                    s["received"] += 100 * q.MS
                rows.append(row)
        with TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "schedule.json").write_text(json.dumps(groups))
            (path / "session.json").write_text(
                json.dumps(dict(mode="desktop", variants=["V1"], prefix="/lib"))
            )
            (path / "samples.jsonl").write_text("\n".join(map(json.dumps, rows)))
            q.report(path)
            result = json.loads((path / "report.json").read_text())
            positions = result["positions"]["2 C G0 V1"]
            self.assertEqual(positions[20]["direction"], "back")
            self.assertEqual(positions[0]["samples"], 18)
            self.assertEqual(positions[0]["slow"], 0)
            self.assertIn("paired differences", (path / "report.md").read_text())
