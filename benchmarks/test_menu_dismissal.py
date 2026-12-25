# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest

from menu_dismissal import schedule, timings


class MenuDismissal(unittest.TestCase):
    def test_counterbalanced_processes(self):
        jobs = list(schedule(False))
        self.assertEqual(len(jobs), 32)
        self.assertEqual({job["count"] for job in jobs}, {50})
        cells = [(job["build"], job["scenario"]) for job in jobs]
        for start in range(0, 16, 4):
            block = cells[start : start + 4]
            self.assertEqual(len(set(block)), 4)
            self.assertEqual(cells[16 + start : 20 + start], block[::-1])
        for position in range(4):
            self.assertEqual(len(set(cells[position:16:4])), 4)

    def test_only_forward_transition_contributes(self):
        for path in ("direct", "dismiss"):
            actions = []
            for i in range(1, 51):
                if path == "dismiss":
                    actions.extend([dict(action="menu"), dict(action="dismiss")])
                actions.extend(
                    [dict(action="tab-3", ms=i, cpu_ms=2 * i), dict(action="tab-0")]
                )
            row = dict(scenario=path, count=50, actions=actions)
            self.assertEqual(
                timings(row), dict(ms=25.5, p95_ms=48, cpu_ms=51, p95_cpu_ms=96)
            )
            actions[0], actions[1] = actions[1], actions[0]
            with self.assertRaises(ValueError):
                timings(row)

    def test_incomplete_cycle(self):
        with self.assertRaises(ValueError):
            timings(
                dict(
                    scenario="dismiss",
                    count=1,
                    actions=[dict(action="tab-3"), dict(action="tab-0")],
                )
            )
