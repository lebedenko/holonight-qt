# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import unittest
from unittest.mock import patch
from pathlib import Path
from tempfile import TemporaryDirectory

import presentation_report as p
from presentation import check_trace, collect
from test_desktop import paths


def frame(i):
    return dict(
        id=i,
        request=i * 16667500 + 1,
        call=20,
        visual=i * 16667500 + 200,
        paced=i * 16667500 + 400,
        received=i * 16667500 + 2000,
        surface=8,
        output=3,
        feedback=i + 22,
        seconds_hi=0,
        seconds_lo=(i * 16667500 + 1000) // 10**9,
        ns=(i * 16667500 + 1000) % 10**9,
        seq_hi=0,
        seq_lo=i + 1,
        flags=5,
        refresh=16667500,
        discarded=False,
    )


def sample(job):
    app = job["app"]
    w, h = p.APPS[app]
    row = dict(
        job,
        width=w,
        height=h,
        api="OpenGL ES 3.2",
        renderer="raster" if app == "widgets" else "NVIDIA GeForce GTX 1660 SUPER",
        qt="6.12.1",
        plugins=paths(app, job["case"]),
        style="Fusion" if job["case"] != "C" else "Holonight",
        platform="wayland",
        dpr=1.5,
        hz=60,
        screen="DP-1",
        cpu=123,
        elapsed=321,
        process_cpu=12345,
        idle=0.9,
        origin=0,
        range=80,
    )
    if job["workload"] == "input":
        s = frame(1)
        s.update(width=w, height=h, page="Text", request=200 + job["count"] * p.MS)
        row["steps"] = [frame(0), s]
    else:
        row["steps"] = []
        for i in range(1, job["count"] + 1):
            d = 20 - abs(20 - i % 40)
            step = frame(i)
            step.update(position=d * 4, width=w, height=h)
            if app == "gallery":
                step.update(width=1000 - d * 10, height=660 - d * 4)
            row["steps"].append(step)
    return row


class Presentation(unittest.TestCase):
    def test_order(self):
        groups = p.schedule("desktop")
        self.assertEqual(len(groups), 60)
        self.assertEqual(sum(j["count"] == 160 for g in groups for j in g), 108)
        for i, g in enumerate(groups[:30]):
            self.assertEqual(
                [j["case"] for j in g],
                list("ABC BCA CAB".split()[i % 3]) if i < 18 else list("CCC"),
            )
            self.assertEqual([dict(j, run=2) for j in reversed(g)], groups[i + 30])
        self.assertEqual({j["scale"] for g in p.schedule("smoke") for j in g}, {1, 1.5})

    def test_wire(self):
        a, b, c = map(frame, range(1, 4))
        a.update(seq_lo=2**32 - 1, seconds_hi=1)
        b.update(seq_hi=1, seq_lo=1, seconds_hi=1, refresh=10000000)
        c.update(seq_lo=0, seconds_hi=1)
        self.assertEqual(p.timestamp(a), 2**32 * 10**9 + a["ns"])
        self.assertEqual(p.intervals([a, b, c])[1:], ([1], [1]))
        b.update(refresh=16667000)
        self.assertEqual(p.intervals([b, c])[2], [0])
        with self.assertRaises(ValueError):
            p.intervals([c, b])

    def test_evidence(self):
        job = p.schedule("preflight")[1][0]
        row = sample(job)
        row["steps"][1] = {
            "discarded": True,
            **{
                k: v
                for k, v in row["steps"][1].items()
                if k not in ("discarded", "ns", "seq_lo", "flags")
            },
        }
        p.validate(row, "/lib")
        stats = p.metrics(row)
        self.assertEqual([stats[k] for k in p.FLAGS], [1, 0, 1, 0])
        self.assertEqual(
            (stats["discarded"], stats["presented"], stats["sequence_gaps"]), (1, 39, 1)
        )
        for field, value in (
            ("id", 1),
            ("surface", 99),
            ("output", 5),
            ("position", 666),
            ("discarded", None),
        ):
            bad = sample(job)
            bad["steps"][1][field] = value
            with self.assertRaises(ValueError):
                p.validate(bad, "/lib")
        for bad in (dict(row, renderer="llvmpipe"), dict(row, steps=row["steps"][:-1])):
            with self.assertRaises(ValueError):
                p.validate(bad, "/lib")

    def test_paired_decision_and_delayed_reply(self):
        rows = [sample(job) for group in p.schedule("desktop") for job in group]
        for row in rows:
            row["steps"][0]["received"] += 100000000
            if row["workload"] == "widgets" and row["case"] == "B":
                for step in row["steps"][40:]:
                    step["ns"] += 100
        result = p.analyze("desktop", rows, "/lib")
        self.assertIn("widgets B-A presentation_median_ms", result["investigate"])
        self.assertEqual(result["processes"][0]["presented"], 120)
        self.assertEqual(
            result["paired"]["widgets pass 2"]["B-A"]["presentation_p95_ms"]["n"], 6
        )
        with self.assertRaises(ValueError):
            p.analyze("desktop", rows[::-1], "/lib")

    def test_trace(self):
        trace = "wp_presentation#5.feedback(wl_surface#8, new id wp_presentation_feedback#23)\nwl_surface#8.attach(wl_buffer#3, 0, 0)\nwl_surface#8.commit()"
        check_trace(trace, [frame(1)])
        for bad in (
            trace.replace("attach", "damage"),
            trace + "\n" + trace,
            trace.replace("#8", "#9"),
        ):
            with self.assertRaises(ValueError):
                check_trace(bad, [frame(1)])

    def test_retry_whole_round(self):
        group = p.schedule("smoke")[0]
        with TemporaryDirectory() as d, patch("presentation.launch") as launch, patch(
            "presentation.PREFIX", Path("/lib")
        ):
            root = Path(d)
            rows = [sample(job) | dict(platform="offscreen", dpr=1) for job in group]
            launch.side_effect = [rows[0], TimeoutError("missing feedback"), *rows]
            collect(root, "smoke", [group])
            self.assertEqual(
                [call.args[0]["case"] for call in launch.call_args_list], list("ABABC")
            )
            self.assertEqual(len((root / "samples.jsonl").read_text().splitlines()), 3)
            rejected = json.loads((root / "attempts.jsonl").read_text().splitlines()[0])
            self.assertEqual(rejected["error"], "missing feedback")
            self.assertEqual(len(rejected["rows"]), 1)

    def test_regenerate(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            groups = p.schedule("preflight")
            (root / "session.json").write_text(
                json.dumps(dict(prefix="/lib", mode="preflight"))
            )
            (root / "schedule.json").write_text(json.dumps(groups))
            (root / "samples.jsonl").write_text(
                "\n".join(json.dumps(sample(j)) for g in groups for j in g)
            )
            p.report(root)
            before = (root / "report.json").read_text()
            p.report(root)
            self.assertEqual((root / "report.json").read_text(), before)
            self.assertIn("presentation_p95_ms", (root / "report.md").read_text())
