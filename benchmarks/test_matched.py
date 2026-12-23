# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import itertools
import shutil
import tempfile
import unittest
from collections import Counter
from pathlib import Path
from unittest.mock import patch

import matched
import test_discovery
from matched_report import assess, distributions, metrics


class MatchedCompatibility(test_discovery.DiscoveryTests):
    matched = True

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        matched.stage(cls.output)


class MatchedTests(unittest.TestCase):
    def test_balanced(self):
        positions = Counter()
        orders = Counter()
        for i in range(30):
            for pos, triple in enumerate(itertools.batched(matched.ordered(i), 3)):
                case = triple[0][:3]
                self.assertTrue(all(item[:3] == case for item in triple))
                positions[case, pos] += 1
                orders[case, tuple(item[3] for item in triple)] += 1
        self.assertEqual(len(positions), 900)
        self.assertEqual(set(positions.values()), {1})
        self.assertEqual(len(orders), 180)
        self.assertEqual(set(orders.values()), {5})

    def test_inventory_and_identity(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for variant in ("plugins", *matched.VARIANTS):
                for item in (matched.THEME, matched.STYLE):
                    path = root / variant / item
                    path.parent.mkdir(parents=True)
                    path.write_bytes(b"installed")
            experiment = root / "experiment"
            experiment.write_bytes(b"trial")
            shutil.copy2(experiment, root / "trial" / matched.THEME)
            with patch(
                "matched.elf",
                return_value=[
                    "libQt6Quick.so",
                    "libQt6Qml.so",
                    "libQt6QuickControls2.so",
                ],
            ):
                self.assertEqual(len(matched.verify(root, experiment)), 3)
                for item in (matched.THEME, matched.STYLE, Path("extra")):
                    path = root / "prodB" / item
                    path.write_bytes(b"wrong")
                    with self.assertRaises(RuntimeError):
                        matched.verify(root, experiment)
                    if item != Path("extra"):
                        path.write_bytes(b"installed")

    def test_runpath(self):
        for value in ("", "(RPATH) [$ORIGIN/../../../]", "(RUNPATH) [/tmp]"):
            with (
                patch("matched.subprocess.check_output", return_value=value),
                self.assertRaises(RuntimeError),
            ):
                matched.elf("plugin")

    def test_wrong_origin(self):
        for item in (matched.THEME, matched.STYLE):
            plugins = [
                str(matched.QT / ("prodB" if p == item else "prodA") / p)
                for p in (matched.THEME, matched.STYLE)
            ]
            with self.assertRaisesRegex(RuntimeError, "Unexpected mappings"):
                matched.origins(
                    {"plugins": plugins}, "widgets", "Auto", "prodA", Path("/usr/lib")
                )

    def test_pairs(self):
        rows = []
        for i in range(3):
            for kind, style, layout, variant in matched.ordered(i):
                value = {"prodA": 100, "prodB": 102, "trial": 80}[variant] * (
                    10 if not i else 1
                )
                rows.append(
                    dict(
                        case=[kind, style, layout],
                        variant=variant,
                        iteration=i,
                        platform="offscreen",
                        qt="6",
                        qt_paths=["/usr/lib/libQt6Core.so"],
                        **dict.fromkeys(metrics(kind), value),
                    )
                )
        values = dict(distributions(iter(rows), 3))
        for pair, delta in (
            ("prodB-prodA", 2),
            ("trial-prodA", -20),
            ("trial-prodB", -22),
        ):
            self.assertEqual(
                values["quick", "Auto", "default", "app_us", pair][:3],
                [10 * delta, 2, delta],
            )
        with self.assertRaises(ValueError):
            list(distributions(iter(rows[:-1]), 3))

        rows[1]["qt_paths"] = ["/other/libQt6Core.so"]
        with self.assertRaisesRegex(ValueError, "Mixed"):
            list(distributions(iter(rows), 3))

    def test_files_stop_at_publication(self):
        from matched_diagnostics import file_counts

        log = """1 openat(AT_FDCWD, "/root/styles", O_RDONLY) = 3
1 getdents64(3</root/styles>, ...) = 80
1 getdents64(3</root/styles>, ...) = 0
1 write(1<pipe:[100]>, "{...", 200) = 200
1 openat(AT_FDCWD, "after", O_RDONLY) = 4"""
        self.assertEqual(
            file_counts(log, Path("/root")), {"files": 1, "plugin_scans": 1}
        )

    def test_thresholds(self):
        control = "gui/Fusion/environment/app_us/prodB-prodA"
        gain = "quick/Auto/default/app_us/trial-prodA"
        frame = "late/Auto/default/first_frame_us/trial-prodB"
        first = {control: -11, gain: -10, frame: 11}
        self.assertEqual(
            assess(first, first),
            {"inconclusive": [control], "missed_gain": [], "regression": [frame]},
        )
        self.assertEqual(
            assess(first, {control: 11, gain: -9, frame: 10}),
            {"inconclusive": [], "missed_gain": [gain], "regression": []},
        )
