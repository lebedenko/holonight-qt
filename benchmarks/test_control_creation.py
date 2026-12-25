# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

from control_creation import BUILDS, cache_path, regenerate, sample, schedule
from test_desktop import paths


def observation(job):
    baseline = job["build"] == "baseline"
    memory = dict(pss_kib=100, private_kib=90)
    create = 100 if baseline else 90
    if job["index"] == -1:
        create = 500
    cycle = dict(create_us=create, create_cpu_us=10, items=140, controls=7, images=11,
                 deferred=0, distinct=7, destroy_us=5, drain_us=4, destroyed=True,
                 remaining=2, retained=memory)
    return dict(job, plugins=["/" + job["build"] + p for p in paths("quick", job["case"])], platform="wayland", screen="DP-1",
                hz=59.997, scale=1.25, renderer="NVIDIA GeForce GTX 1660 SUPER",
                qt="6.12.1", style="Holonight" if job["case"] == "C" else "Fusion",
                engine_us=11, compile_us=23, first_us=600, ready_us=620, cpu_us=100,
                live=memory, cycles=[cycle, dict(cycle, create_us=30)])


class Creation(unittest.TestCase):
    def setUp(self):
        self.jobs = list(schedule(True, ["mixed"]))
        files = {p[1:]: "hash" for j in self.jobs for p in paths("quick", j["case"])}
        self.meta = dict(complete=True, files=dict.fromkeys(BUILDS, files), changed=[], smoke=True,
                         qt="6.12.1", prefixes={k: f"/{k}/lib" for k in BUILDS}, platform="wayland", scale=1.25,
                         scenes=["mixed"], output={"name": "DP-1", "refresh": 59.997})

    def test_order_and_isolation(self):
        jobs = list(schedule(False, ["mixed", "sync"]))
        self.assertEqual(len(jobs), 2 * 2 * 2 * 21 * 2)
        self.assertEqual(len({cache_path(Path("/run"), j) for j in jobs}), 16)
        for turn in (1, 2):
            first = [j["build"] for j in jobs if j["turn"] == turn and j["case"] == "C"
                     and j["scene"] == "mixed" and j["index"] >= 0][::2]
            self.assertEqual(first, (BUILDS if turn == 1 else BUILDS[::-1]) * 10)

    def test_rejects_missing_work_and_wrong_origin(self):
        row = observation(self.jobs[0])
        sample(self.meta, row)
        for edit in (dict(controls=0), dict(images=10), dict(destroyed=False), dict(create_us=float("nan"))):
            with self.assertRaises(ValueError):
                sample(self.meta, dict(row, cycles=[row["cycles"][0], dict(row["cycles"][1], **edit)]))
        for edit in (dict(plugins=["/host/libqholonight.so"]), dict(scale=1), dict(cycles=[]),
                     dict(ready_us=599), dict(renderer="software"), dict(scene="async")):
            with self.assertRaises(ValueError):
                sample(self.meta, dict(row, **edit))

    def test_offline_pairing(self):
        with TemporaryDirectory() as name:
            root = Path(name)
            (root / "metadata.json").write_text(json.dumps(self.meta))
            stream = root / "samples.jsonl"
            lines = [json.dumps(observation(job)) for job in self.jobs]
            stream.write_text("\n".join(lines))
            regenerate(root)
            report = (root / "report.json").read_text()
            regenerate(root)
            self.assertEqual(report, (root / "report.json").read_text())
            creation = json.loads(report)["pass1 C mixed"]["create_us"]
            self.assertEqual(creation["baseline"]["n"], 1)
            self.assertEqual(creation["improvement_pct"]["ci95"], [10, 10])
            for invalid in (lines[:-1], lines[::-1], lines + lines):
                stream.write_text("\n".join(invalid))
                with self.assertRaises(ValueError):
                    regenerate(root)
