# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest

from modal_dialog import schedule, timings


class ModalDialog(unittest.TestCase):
    def test_balanced_passes(self):
        jobs = list(schedule(False))
        self.assertEqual(len(jobs), 18)
        self.assertEqual({j["count"] for j in jobs}, {23})
        cases = "".join(j["case"] for j in jobs)
        self.assertEqual(cases[:9], "ABCBCACAB")
        for start in range(0, 9, 3):
            self.assertEqual(
                cases[start + 9 : start + 12], cases[start : start + 3][::-1]
            )
        self.assertEqual([j["count"] for j in schedule(True)], [5] * 3)

    def test_phases_exclude_warmups(self):
        actions = [dict(action="tab-3")]
        for value in [100, 100, 100, *range(1, 21)]:
            for offset, phase in enumerate(("setup", "paint", "dismiss")):
                actions.append(
                    dict(action=phase, ms=value + offset, cpu_ms=2 * value + offset)
                )
        row = dict(actions=actions, count=23)
        result = timings(row)
        self.assertEqual(result["setup_ms"], 10.5)
        self.assertEqual(result["p95_paint_ms"], 20)
        self.assertEqual(result["dismiss_cpu_ms"], 23)
        self.assertEqual(result["p95_setup_cpu_ms"], 38)
        actions[1]["cpu_ms"] = float("nan")
        with self.assertRaises(ValueError):
            timings(row)
        actions.pop()
        with self.assertRaises(ValueError):
            timings(row)

    def test_popup_schedule(self):
        jobs = list(schedule(False, popups=True))
        self.assertEqual(len(jobs), 36)
        for scenario in ("popup-menu", "popup-combo"):
            cases = "".join(j["case"] for j in jobs if j["scenario"] == scenario)
            self.assertEqual(cases, "ABCBCACABCBAACBBAC")
        self.assertEqual([j["count"] for j in schedule(True, popups=True)], [5] * 6)

    def test_popup_first_and_repeated_phases(self):
        phases = ("open", "down", "up", "dismiss", "restore")
        actions = [
            dict(action=phase, ms=value + offset, cpu_ms=value * 2 + offset)
            for value in (150, 120, 100, *range(1, 21))
            for offset, phase in enumerate(phases)
        ]
        row = dict(scenario="popup-combo", count=23, actions=actions)
        result = timings(row)
        self.assertEqual(result["first_open_ms"], 150)
        self.assertEqual(result["first_restore_cpu_ms"], 304)
        self.assertEqual(result["open_ms"], 10.5)
        self.assertEqual(result["p95_down_ms"], 20)
        self.assertEqual(result["p95_up_cpu_ms"], 40)
        self.assertEqual(result["dismiss_ms"], 13.5)
        self.assertEqual(result["restore_cpu_ms"], 25)
        for change in ({"action": "up"}, {"ms": -1}, {"cpu_ms": float("nan")}):
            with self.assertRaises(ValueError):
                timings(dict(row, actions=[actions[0] | change, *actions[1:]]))
        with self.assertRaises(ValueError):
            timings(dict(row, actions=actions[:-1]))
