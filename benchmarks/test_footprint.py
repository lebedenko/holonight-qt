# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import Mock, patch

import footprint as driver
import footprint_report as report
from test_desktop import paths


def mapping(path=""):
    return f"""abcd-ef00 r-xp 00001000 08:11 123   {path}
Rss: 12 kB
Pss: 8 kB
Shared_Clean: 8 kB
Shared_Dirty: 0 kB
Private_Clean: 1 kB
Private_Dirty: 3 kB
Anonymous: 3 kB
AnonHugePages: 0 kB
Swap: 2 kB
"""


class Footprint(unittest.TestCase):
    def test_maps(self):
        for path, expected in [
            ("/a b/file: two  spaces.ttf (deleted)", "assets"),
            ("/lib/libQt6Qml.so.6", "quick"),
            ("/memfd:JSGCHeap:QtQml (deleted)", "quick"),
            ("/lib/libQt6Widgets.so", "qt"),
            ("/lib/libqholonight.so (deleted)", "provider"),
            ("/dev/dri/renderD128", "graphics"),
            ("", "anonymous"),
            ("[heap]", "anonymous"),
            ("[anon:malloc arena]", "anonymous"),
            ("[stack:1]", "stack"),
            ("/usr/lib/libglib.so", "other"),
        ]:
            (row,) = report.parse(mapping(path))
            self.assertEqual((row["path"], row["category"]), (path, expected))
        with self.assertRaises(ValueError):
            report.parse("abc-def rw-s 0 00:00 0\nRss: 10 kB")

    def test_reconciliation(self):
        rows = report.parse(mapping() + mapping("[stack]"))
        total = {k: 2 * rows[0][k] for k in [*report.FIELDS, "Private"]}
        total["Pss"] += 1
        fields, gaps = report.account(total, rows)
        self.assertEqual(gaps, {})
        self.assertEqual(fields["Pss"], 17)
        self.assertEqual(fields["Private"], 8)
        self.assertEqual(fields["anonymous.Shared_Clean"], 8)
        self.assertEqual(fields["stack.Private_Dirty"], 3)
        total["Rss"] += 100
        self.assertEqual(report.account(total, rows)[1], {"Rss": 100})

    def test_inventory(self):
        files = {"bin/app": "same", "lib/style.so": "1"}
        staged = {"baseline": files, "candidate": files | {"lib/style.so": "2"}}
        report.validate_inventory(staged, ["lib/style.so"])
        with self.assertRaises(ValueError):
            report.validate_inventory(staged, [])
        staged["candidate"]["bin/app"] = "changed"
        with self.assertRaises(ValueError):
            report.validate_inventory(staged, ["lib/style.so", "bin/app"])
        with self.assertRaises(ValueError):
            report.origins(
                ["/baseline/lib/libholonight_appearance_runtime.so"],
                "/candidate/lib",
                "widgets",
                "A",
                {},
            )

    def test_order(self):
        jobs = [j for j in report.schedule(False, True) if j["scope"] == "group"]
        for i in range(2):
            block = jobs[i * 18 : i * 18 + 18]
            self.assertEqual([j["round"] for j in block[:2]], [-1, -1])
            self.assertEqual(sum(j["build"] == "baseline" for j in block[2::2]), 4)
        self.assertTrue(
            all(a["build"] != b["build"] for a, b in zip(jobs[:18], jobs[18:]))
        )

    def test_gate(self):
        stats = report.difference([4096] * 8, [2048] * 8)
        self.assertEqual(stats["ci95"], [2048, 2048])
        self.assertEqual(stats, report.difference([4096] * 8, [2048] * 8))
        group = {"Private": stats, "Pss": stats.copy(), "cpu_pct": {"median": 0}}
        run = dict.fromkeys(
            ["group", *report.APPS, *("group/" + a for a in report.APPS)], group
        )
        self.assertTrue(report.gate([run, run], []))
        self.assertFalse(report.gate([run, run], ["flag"]))
        group["Pss"]["median"] = 2047
        self.assertFalse(report.gate([run, run], []))
        group["Pss"].update(median=2048, ci95=[0, 3000])
        self.assertFalse(report.gate([run, run], []))

    def test_interactions(self):
        rows = list(report.interaction_jobs())
        startup = [j for j in rows if j["scenario"] == "W1" and j["round"] >= 0]
        self.assertEqual(len(startup), 20 * 3 * 2 * 2)
        for key, before, limit in (
            ("action_ms", 100, 110),
            ("over_1_pct", 5, 7),
            ("growth_50_objects", 0, 0),
        ):
            group = {
                "baseline": {key: {"median": before}},
                "candidate": {key: {"median": limit}},
            }
            self.assertFalse(report.regression(group, key))
            group["candidate"][key]["median"] += 1
            self.assertTrue(report.regression(group, key))

    def test_prefixes(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            for name in report.BUILDS:
                prefix = root / name / "lib"
                env = driver.launch_env(root, name, "C", 1.25, prefix)
                for key in ("LD_LIBRARY_PATH", "QT_PLUGIN_PATH", "QML_IMPORT_PATH"):
                    self.assertTrue(Path(env[key]).is_relative_to(prefix))
                with self.assertRaises(ValueError):
                    driver.inventory(prefix.parent)

    def test_process_exit(self):
        with TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ("smaps", "smaps_rollup"):
                (root / name).write_text(mapping())
            with self.assertRaises(RuntimeError):
                driver.snapshot({"widgets": (Mock(), root, None)}, [], root, {}, {})
        with self.assertRaises(ValueError):
            driver.window(1, [{"id": 1}], [])

    def test_replay(self):
        meta = {
            "smoke": True,
            "matched": False,
            "changed": [],
            "prefixes": {"reference": "/lib"},
            "environment": {},
            "platform": "offscreen",
        }
        jobs = report.schedule(True, False)
        samples = []
        maps = []
        files = {}
        records = report.parse(mapping())
        for i, job in enumerate(jobs):
            apps = report.APPS if job["scope"] == "group" else [job["scope"]]
            members = {}
            for app in apps:
                plugins = paths(app, job["case"])
                files.update(dict.fromkeys((p[1:] for p in plugins), "hash"))
                members[app] = {
                    "pid": 3 * i + list(report.APPS).index(app),
                    "window": {},
                    "plugins": plugins,
                    "total": records[0],
                    "seconds": 1,
                    "cpu_pct": 0,
                    "timeslices_s": 1,
                    "wakeups_s": None,
                }
            for phase in ("settled", "idle"):
                maps.extend({"key": [i, phase, a], "records": records} for a in apps)
            samples.append(
                {
                    "job": job,
                    "id": i,
                    "environment": {},
                    "settled": members,
                    "idle": members,
                }
            )
        inv = {"reference": files}
        with (
            TemporaryDirectory() as folder,
            patch("subprocess.Popen", side_effect=AssertionError),
        ):
            root = Path(folder)
            for name, value in (
                ("metadata", meta),
                ("schedule", jobs),
                ("inventory", inv),
            ):
                driver.write(root / (name + ".json"), value)
            for name, rows in (("samples", samples), ("mappings", maps)):
                (root / (name + ".jsonl")).write_text(
                    "".join(json.dumps(r) + "\n" for r in rows)
                )
            report.regenerate(root)
            result = (root / "report.json").read_bytes()
            group = json.loads(result)["groups"]["1 idle group"]["A"]
            self.assertEqual(group["Pss"]["median"], 24)
            self.assertEqual(group["Private"]["median"], 12)
            report.regenerate(root)
            self.assertEqual(result, (root / "report.json").read_bytes())
        for rows in (samples[:-1], samples + [samples[0]], [samples[1]] + samples[1:]):
            with self.assertRaises(ValueError):
                report.analyze(meta, inv, jobs, rows, maps)
        with self.assertRaises(ValueError):
            report.analyze(meta, inv, jobs, samples, maps[:-1])
        samples[1]["idle"]["quick"]["window"] = {"size": [1, 2]}
        with self.assertRaises(ValueError):
            report.analyze(meta, inv, jobs, samples, maps)
