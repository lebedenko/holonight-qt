# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from probe import (
    DISCOVERY_CASES,
    PLATFORM_CASES,
    SPLIT_CASES,
    check_quick,
    prepare,
    theme_plugin,
    validate_origins,
    validate_plugins,
    verify_dependencies,
)
from report import generate, read, summarize
from run import cases, ordered


class ReportTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)

    def sample(self, name, backend=1):
        path = self.root / name
        path.mkdir()
        (path / "metadata.json").write_text('{"revision":"test"}')
        row = {
            "key": "rendering/quick/list/explicit",
            "first_frame_us": 500,
            "frame_us": [100, 40, 60],
            "backend": backend,
        }
        (path / "samples.jsonl").write_text(json.dumps(row))
        return path

    def test_swap_and_action_timings_stay_separate(self):
        _, metrics = read(self.sample("first"))
        key = "rendering/quick/list/explicit"
        self.assertEqual(metrics[key, "first_frame_us"][:2], [1, 500])
        self.assertEqual(metrics[key, "initial_action_frame_us"][:2], [1, 100])
        self.assertEqual(metrics[key, "warm_action_frame_us"][:2], [2, 50])
        self.assertEqual(metrics[key, "frame_us"][:2], [3, 60])

    def test_surface_traversals(self):
        path = self.sample("surface")
        key = "surfaces/quick/surfaceProduction/explicit"
        row = {
            "key": key,
            "frame_us": list(range(120)),
            "step_us": list(range(120, 240)),
        }
        (path / "samples.jsonl").write_text(json.dumps(row))
        _, metrics = read(path)
        self.assertEqual(metrics[key, "first_traversal_frame_us"][:2], [60, 29.5])
        self.assertEqual(metrics[key, "repeat_traversal_frame_us"][:2], [60, 89.5])
        self.assertEqual(metrics[key, "repeat_traversal_step_us"][:2], [60, 209.5])
        self.assertEqual(metrics[key, "warm_action_step_us"][:2], [119, 180])
        row["frame_us"] = row["frame_us"][:6]
        (path / "samples.jsonl").write_text(json.dumps(row))
        self.assertNotIn((key, "repeat_traversal_frame_us"), read(path)[1])

    def test_platform_pairs_match_rounds(self):
        path = self.sample("pairs")
        key = "platform/quick/button/"
        rows = []
        for i, delta in enumerate([100, -3, 5]):
            for case in PLATFORM_CASES:
                value = 500 + i * 100 + (delta if case == "engine" else 0)
                rows.append(
                    json.dumps(
                        {
                            "key": key + case,
                            "iteration": i,
                            "app_us": value,
                            "first_frame_us": value * 2,
                        }
                    )
                )
        (path / "samples.jsonl").write_text("\n".join(reversed(rows)))
        _, metrics = read(path)
        pair = key + "engine-linked"
        self.assertEqual(metrics[pair, "initial_process_app_us"][:2], [1, 100])
        self.assertEqual(metrics[pair, "repeat_app_us"][:2], [2, 1])
        self.assertEqual(metrics[pair, "first_frame_us"][:2], [3, 10])

        (path / "samples.jsonl").write_text("\n".join(rows[:-1]))
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            read(path)

    def test_discovery_rejects_extra_dependency(self):
        def readelf(command, **kwargs):
            path = command[-1]
            libs = ["libQt6Core"]
            if path.name in ("libqholonight.so", "libsplit_scene.so"):
                libs.extend(("libQt6Quick", "libQt6QuickControls2", "libQt6Qml"))
            if path.name in ("split_quick", "split_hybrid"):
                libs.append("libsplit_scene")
            if path == theme_plugin("enginefree"):
                libs.append("libExtra")
            return "".join(f"(NEEDED) Shared library: [{lib}.so]\n" for lib in libs)

        with (
            patch("probe.subprocess.check_output", side_effect=readelf),
            self.assertRaisesRegex(RuntimeError, "enginefree dependencies differ"),
        ):
            verify_dependencies(self.root, discovery=True)

    def test_discovery_order(self):
        items = list(cases("platform-discovery"))
        self.assertEqual(len(set(items)), 60)
        rounds = [ordered(items, "platform-discovery", i) for i in range(30)]
        for i in range(0, 30, 2):
            self.assertEqual(rounds[i], rounds[i + 1][::-1])
        for scene in ("environment", "default"):
            blocks = [[row for row in order if row[1] == scene] for order in rounds]
            for position in zip(*blocks):
                self.assertEqual(len(set(position)), 30)

    def test_discovery_pairs_by_installation(self):
        path = self.sample("discovery")
        rows = []
        for scene, delta in (("environment", -51), ("default", 23)):
            for i in range(3):
                for case in DISCOVERY_CASES:
                    value = 500 + (delta + i if case == "enginefreeAuto" else 0)
                    rows.append(
                        json.dumps(
                            {
                                "key": f"platform-discovery/gui/{scene}/{case}",
                                "iteration": i,
                                "app_us": value,
                                "private_kib": value,
                                "pss_kib": value,
                            }
                        )
                    )
        samples = path / "samples.jsonl"
        samples.write_text("\n".join(rows))
        _, metrics = read(path)
        for scene, delta in (("environment", -51), ("default", 23)):
            key = f"platform-discovery/gui/{scene}/enginefreeAuto-productionAuto"
            self.assertEqual(metrics[key, "initial_process_app_us"][:2], [1, delta])
            self.assertEqual(metrics[key, "repeat_private_kib"][:2], [2, delta + 1.5])
        samples.write_text("\n".join(rows[:-1]))
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            read(path)

    def test_late_split_pairs(self):
        path = self.sample("split")
        key = "platform-split/late/controls/"
        rows = []
        for i, delta in enumerate([15, -8, 2]):
            for case in SPLIT_CASES:
                load = 100 + i + (delta if case == "splitAuto" else 0)
                rows.append(
                    json.dumps(
                        {
                            "key": key + case,
                            "iteration": i,
                            "app_us": 10,
                            "load_us": load,
                            "engine_us": 5,
                            "compile_us": 20,
                            "create_us": 30,
                            "late_us": load + 70,
                            "first_frame_us": load + 80,
                            "pss_kib": 11,
                            "private_kib": 10,
                        }
                    )
                )
        samples = path / "samples.jsonl"
        samples.write_text("\n".join(reversed(rows)))
        _, metrics = read(path)
        pair = key + "splitAuto-productionAuto"
        self.assertEqual(metrics[pair, "initial_process_load_us"][:2], [1, 15])
        self.assertEqual(metrics[pair, "repeat_late_us"][:2], [2, -3])
        self.assertEqual(metrics[pair, "repeat_first_frame_us"][:2], [2, -3])
        samples.write_text("\n".join(rows[:-1]))
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            read(path)

    def test_split_rejects_unexpected_delegate_and_mixed_origins(self):
        (self.root / "maps").write_text(
            "\n".join(str(theme_plugin(c)) for c in ("splitAuto", "productionAuto"))
        )
        with self.assertRaisesRegex(RuntimeError, "Unexpected platform"):
            validate_plugins(self.root, {}, "splitAuto", "late", "controls")
        with self.assertRaises(RuntimeError):
            validate_origins(
                {
                    "style": "Holonight",
                    "Button": "qrc:/qt/qml/Holonight/Button.qml",
                    "TextField": "qrc:/qt-project.org/imports/QtQuick/Controls/Fusion/TextField.qml",
                },
                "Holonight",
            )

    def test_platform_variants(self):
        for case in PLATFORM_CASES:
            _, env, _ = prepare(
                self.root, "platform", "button", case, "quick", False, False
            )
            expected = {"productionAuto": "", "productionExplicit": "Holonight"}.get(
                case, "Fusion"
            )
            self.assertEqual(env["QT_QUICK_CONTROLS_STYLE"], expected)
            self.assertEqual(
                env["QT_QPA_PLATFORMTHEME"], "" if case == "none" else "holonight"
            )

    def test_desktop_baseline_disables_desktop_name_fallback(self):
        for case in PLATFORM_CASES:
            _, env, _ = prepare(
                self.root, "platform", "button", case, "gui", False, True
            )
            self.assertEqual(env["XDG_CURRENT_DESKTOP"], "generic")

    def test_platform_rejects_fallback_and_wrong_style(self):
        (self.root / "maps").write_text(str(theme_plugin("productionAuto")))
        for case in (
            "core",
            "linked",
            "engine",
            "productionAuto",
            "productionExplicit",
        ):
            with self.assertRaises(RuntimeError):
                validate_plugins(
                    self.root, {"style": "Fusion"}, case, "quick", "button"
                )

    def test_platform_rejects_wrong_libraries(self):
        with self.assertRaises(RuntimeError):
            check_quick("gui", ["libQt6Qml.so.6"], False)
        with self.assertRaises(RuntimeError):
            check_quick("linked", ["libQt6Quick.so.6"], True)

    def test_tails(self):
        self.assertIsNone(summarize(range(99))[3])
        self.assertEqual(summarize(range(1, 101))[:5], [100, 50.5, 95, 99, 100])

    def test_incompatible_backends(self):
        with self.assertRaisesRegex(ValueError, "backend"):
            generate([self.sample("software"), self.sample("gl", 3)], True)


if __name__ == "__main__":
    unittest.main()
