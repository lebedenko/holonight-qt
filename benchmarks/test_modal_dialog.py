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
