# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

import application_startup as driver
from desktop_report import sequence
from startup_diagnostics import verify_cache
from startup_report import regenerate, sample, schedule
from test_desktop import paths


def observation(job):
    app, case = job["app"], job["case"]
    return dict(job, plugins=paths(app, case), platform="wayland", screen="DP-1",
                initialScreen="DP-1", hz=59.997, dpr=1.25, initialDpr=1.25,
                width=800, height=600, renderer="NVIDIA GeForce GTX 1660 SUPER",
                style="Holonight" if case == "C" else "Fusion",
                actions=[dict(action=sequence(app, "W1", 1)[0], ms=4)],
                launch=10, first=20, start=21, end=30 + ord(case) - ord("A"),
                process_cpu_ms=25, private_kib=10, pss_kib=15)


class Startup(unittest.TestCase):
    def setUp(self):
        self.jobs = list(schedule(True, ["reference"]))
        files = {p[1:]: "hash" for j in self.jobs for p in paths(j["app"], j["case"])}
        self.meta = dict(complete=True, files={"reference": files}, changed=[], smoke=True,
                         prefixes={"reference": "/lib"}, platform="wayland", scale=1.25,
                         output={"name": "DP-1", "refresh": 59.997})

    def test_caches(self):
        with TemporaryDirectory() as d:
            base = Path(d)
            cold = driver.cache_env({}, base / "cold")
            warm = driver.cache_env({}, base / "warm")
            self.assertEqual(warm, driver.cache_env({}, base / "warm", True))
            for key in ("XDG_CACHE_HOME", "QML_DISK_CACHE_PATH", "__GL_SHADER_DISK_CACHE_PATH"):
                self.assertNotEqual(cold[key], warm[key])
            with self.assertRaises(FileExistsError):
                driver.cache_env({}, base / "cold")
            with self.assertRaises(ValueError):
                driver.cache_env({}, base / "absent", True)

    def test_schedule(self):
        for builds in (["reference"], ["baseline", "candidate"]):
            jobs = [j for j in schedule(False, builds) if j["index"] >= 0]
            n = 3 if len(builds) == 1 else 2
            self.assertEqual(len(jobs), 2 * 20 * 6 * n)
            key = "case" if n == 3 else "build"
            order = [j[key] for j in jobs]
            self.assertEqual(order[:n], order[len(order)//2:][:n][::-1])
            self.assertNotEqual(order[:n], order[6*n:7*n])

    @patch("application_startup.command")
    def test_labwc(self, command):
        screen = dict(name="DP-1", enabled=True, scale=1.25,
                      modes=[dict(current=True, refresh=59.997)])
        command.return_value = json.dumps([screen])
        self.assertEqual(driver.output()["name"], "DP-1")
        command.return_value = json.dumps([dict(screen, scale=1)])
        with self.assertRaises(ValueError):
            driver.output()

    def test_reject(self):
        row = observation(self.jobs[-1])
        sample(self.meta, row, {})
        for change in (dict(renderer="llvmpipe"), dict(first=9), dict(initialDpr=1),
                       dict(actions=[]), dict(pss_kib=float("nan")), dict(plugins=[]),
                       dict(plugins=row["plugins"] + ["/usr/lib/libholonight.so"])):
            with self.assertRaises(ValueError):
                sample(self.meta, row | change, {})

    def test_replay(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            (root / "metadata.json").write_text(json.dumps(self.meta))
            data = root / "samples.jsonl"
            data.write_text("".join(json.dumps(observation(j)) + "\n" for j in self.jobs))
            group = regenerate(root)["1/quick/warm"]
            self.assertEqual(group["A"]["usable_ms"]["n"], 1)
            self.assertEqual(group["C-A"]["usable_ms"]["ci95"], [2, 2])
            report = root / "report.json"
            first = report.read_bytes()
            regenerate(root)
            self.assertEqual(first, report.read_bytes())
            data.write_text(data.read_text().splitlines()[0])
            with self.assertRaises(ValueError):
                regenerate(root)

    def test_cache_trace(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            log = root / "files.log"
            log.write_text(f'open("{d}/probe/driver/GLCache/a")\n'
                           f'open("{d}/probe/app/qtpipelinecache-x86/b")')
            verify_cache(root, True)
            log.write_text('open("/home/user/.cache/app/qmlcache/a")')
            with self.assertRaises(ValueError):
                verify_cache(root, False)
            log.write_text("")
            with self.assertRaises(ValueError):
                verify_cache(root, True)

    def test_matched(self):
        with TemporaryDirectory() as d:
            root = Path(d)
            builds = ["baseline", "candidate"]
            files = {b: self.meta["files"]["reference"].copy() for b in builds}
            meta = dict(self.meta, files=files, prefixes=dict.fromkeys(builds, "/lib"))
            (root / "metadata.json").write_text(json.dumps(meta))
            with (root / "samples.jsonl").open("w") as stream:
                for job in schedule(True, builds):
                    row = observation(job)
                    if job["build"] == "candidate":
                        row["end"] -= 2
                    print(json.dumps(row), file=stream)
            result = regenerate(root)["1/widgets/cold"]["candidate-baseline"]
            self.assertEqual(result["usable_ms"]["ci95"], [-2, -2])
            files["candidate"]["bin/changed"] = "new"
            (root / "metadata.json").write_text(json.dumps(meta))
            with self.assertRaises(ValueError):
                regenerate(root)

    def test_split_origins(self):
        name = "/lib/qt6/split/platformthemes/libqholonight.so"
        files = dict(self.meta["files"]["reference"])
        files[name[1:]] = "split"
        meta = dict(self.meta, files={"candidate": files}, prefixes={"candidate": "/lib"},
                    split_candidate=True)
        for job in schedule(True, ["baseline", "candidate"]):
            if job["build"] != "candidate":
                continue
            row = observation(job)
            with self.assertRaises(ValueError):
                sample(meta, row, {})
            if job["app"] == "widgets":
                row["plugins"].remove("/lib/qt6/plugins/platformthemes/libqholonight.so")
            row["plugins"].append(name)
            sample(meta, row, {})
