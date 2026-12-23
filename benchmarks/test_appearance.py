# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import tempfile
import tomllib
import unittest
from pathlib import Path

from appearance import CASES, configuration, fixture, order, validate
from appearance_diagnostics import summarize_qml
from appearance_report import analyze, effects, read, schedule


def sample(run, platform, index, position, name, change):
    palette = int(change in ("palette", "combined"))
    shape = int(change in ("shape", "combined"))
    changed = int(change != "unchanged")
    icons = 100 if name in ("icons", "populated") else 0
    return {
        "run": run,
        "platform": platform,
        "style": "Holonight",
        "backend": 1,
        "scale": 1,
        "hz": 60,
        "round": index,
        "position": position,
        "fixture": name,
        "change": change,
        "readers": 1,
        "watches": 1,
        "before": 3,
        "after": 3 + changed,
        "appearanceChanged": changed,
        "paletteChanged": palette,
        "themeChanged": palette,
        "shapeChanged": shape,
        "initialScale": 1,
        "shapeScale": 1 + 0.5 * shape,
        "_request": icons,
        "semanticRadius": icons,
        "sample": 100 if name in ("bindings", "populated") else 0,
        "pathData": 100 if name in ("surfaces", "populated") else 0,
        "reload_us": 999 if index < 0 else 10 + index,
        "propagation_us": 1000,
        "pss_kib": 30,
        "rss_kib": 40,
        "private_kib": 20,
    }


class AppearanceTests(unittest.TestCase):
    def test_targets(self):
        for name, scheme, scale in (
            ("unchanged", "dark", 1.0),
            ("palette", "light", 1.0),
            ("shape", "dark", 1.5),
            ("combined", "light", 1.5),
        ):
            self.assertEqual(
                tomllib.loads(configuration(name)),
                {
                    "version": 2,
                    "theme": {"scheme": "holonight-" + scheme},
                    "shape": {"scale": scale},
                },
            )

    def test_balanced(self):
        self.assertEqual(len(CASES), 20)
        for run in (1, 2):
            for position in range(20):
                self.assertCountEqual(
                    [order(run, i)[position] for i in range(20)], CASES
                )
        self.assertNotEqual(order(1, 0), order(2, 0))
        self.assertEqual(sum(index < 0 for _, _, index, *_ in schedule(20)), 80)
        self.assertEqual(len(list(schedule(20))), 1680)

    def test_contracts(self):
        for name, change in CASES:
            row = sample(1, "offscreen", 0, 0, name, change)
            validate(row, name, change, "offscreen")
            qml = fixture(name)
            for token, key in (
                ("HnIconButton", "_request"),
                ("HnSurfaceFrame", "pathData"),
                ("color sample", "sample"),
            ):
                self.assertEqual(token in qml, bool(row[key]))
            for key in (
                "readers",
                "watches",
                "before",
                "after",
                "shapeScale",
                "sample",
                "pathData",
                "_request",
                "semanticRadius",
                "appearanceChanged",
                "paletteChanged",
                "themeChanged",
                "shapeChanged",
            ):
                with (
                    self.subTest(name=name, change=change, key=key),
                    self.assertRaises(ValueError),
                ):
                    validate(row | {key: row[key] + 1}, name, change, "offscreen")

    def test_incomplete_or_duplicate(self):
        rows = [sample(*case) for case in schedule(1)]
        for bad in (rows[1:], rows[:-1], rows + rows[:1], rows[:1] + rows):
            with self.assertRaises(ValueError):
                read(bad, 1)

    def test_interaction(self):
        self.assertEqual(
            effects(3, 10, 8, 13),
            {
                "palette_delta": 7,
                "shape_delta": 5,
                "combined_delta": 10,
                "interaction": -2,
            },
        )

    def test_trace_counts_only_reload_starts(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "profile.qtd"
            path.write_text("""<trace><eventData>
                <event index="0"><details>reload</details></event>
                <event index="1"><details>expression for _request</details></event>
                </eventData><profilerDataModel>
                <range eventIndex="1" startTime="0" duration="2"/>
                <range eventIndex="0" startTime="10" duration="20"/>
                <range eventIndex="1" startTime="11" duration="-1"/>
                <range eventIndex="1" startTime="15" duration="4"/>
                <range eventIndex="1" startTime="30" duration="4"/>
                </profilerDataModel></trace>""")
            self.assertEqual(
                summarize_qml(path), {"request_starts": 2, "invalid_durations": 1}
            )

    def test_deterministic(self):
        samples = read((sample(*case) for case in schedule(3)), 3)
        result = analyze(samples, 3)
        self.assertEqual(json.dumps(result), json.dumps(analyze(samples, 3)))
        stats = result["wayland-2"]["reader"]["reload_us"]["palette"]
        self.assertEqual(stats["n"], 3)
        self.assertEqual(stats["median"], 11)
        self.assertEqual(stats["median_ci95"], [10, 12])
        self.assertEqual(stats["p95"], 12)
        self.assertAlmostEqual(stats["sd"], (2 / 3) ** 0.5)
