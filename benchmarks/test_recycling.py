# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import unittest
from collections import Counter

from recycling import schedule, validate


class Recycling(unittest.TestCase):
    def test_rotations(self):
        smoke = [job[2:] for job in schedule(True)]
        self.assertEqual(len(set(smoke)), 8)
        jobs = list(schedule(False))
        self.assertEqual(len(jobs), 96)
        for run in (1, 2):
            cases = [job[2:] for job in jobs if job[0] == run]
            self.assertEqual(Counter(cases), Counter(smoke * 6))
            for i in range(6):
                order = smoke[i:] + smoke[:i]
                self.assertEqual(
                    cases[8 * i : 8 * i + 8], order if run == 1 else order[::-1]
                )

    def test_complete_traversal(self):
        sample = dict(
            step_us=[1] * 120,
            frame_us=[10] * 120,
            cpu_us=500,
            elapsed_us=1200,
            initial=13,
            live=16,
            warm_live=16,
            peak=16,
            created=0,
            destroyed=0,
            pooled=58,
            reused=58,
            reassigned=58,
        )
        validate(sample, True)
        with self.assertRaises(ValueError):
            validate(sample, False)
        for key, value in (
            ("step_us", [1] * 119),
            ("frame_us", [1] * 121),
            ("live", 17),
            ("peak", 100),
            ("created", 1),
            ("cpu_us", 0),
            ("reassigned", 0),
            ("reused", 0),
            ("pooled", 0),
            ("destroyed", -1),
        ):
            with self.subTest(key=key), self.assertRaises(ValueError):
                validate(sample | {key: value}, True)
        fresh = dict(sample, pooled=0, reused=0, reassigned=0, created=58, destroyed=58)
        validate(fresh, False)
        with self.assertRaises(ValueError):
            validate(fresh, True)
