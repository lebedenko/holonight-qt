# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import io
import json
import signal
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from idle_desktop import matched, schedule
from idle_diagnostics import bindings, matrix, page, validate
from idle_report import paired, report
from idle_scheduler import calibrate, deltas, identity, parse_sched, window


def sample(n):
    return {
        "7": dict(
            start=100,
            name="thread",
            voluntary=n,
            involuntary=n,
            timeslices=n,
            cpu_ns=n,
            wakeups=n,
        )
    }


class Scheduler(unittest.TestCase):
    def test_parse(self):
        text = "nr_voluntary_switches : 12\nnr_involuntary_switches : 4\nse.statistics.nr_wakeups_local : 8\n"
        self.assertIsNone(parse_sched(text)["wakeups"])
        self.assertEqual(
            parse_sched(text + "se.statistics.nr_wakeups : 11"),
            dict(voluntary=12, involuntary=4, wakeups=11),
        )
        with self.assertRaises(ValueError):
            parse_sched(text + "nr_wakeups : -1")
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "stat").write_text("7 (worker ) name) S " + "0 " * 18 + "433 999")
            self.assertEqual(identity(root), 433)

    def test_invalid_threads(self):
        self.assertEqual(deltas(sample(3), sample(4))["7"]["wakeups"], 1)
        for change in (
            dict(start=101),
            dict(wakeups=None),
            dict(cpu_ns=2),
            dict(wakeups=1),
        ):
            last = sample(4)
            last["7"].update(change)
            with self.assertRaises(ValueError):
                deltas(sample(3), last)
        with self.assertRaises(ValueError):
            deltas(sample(1), {})

    @patch("idle_scheduler.snapshot")
    def test_calibration(self, snapshot):
        # Use the actual pipe handshake with synthetic scheduler counters.
        for counts in ([0, 0, 1, 2], [0, 1, 2, 3], [0, 0, 0, 0]):
            values = iter(counts)
            snapshot.side_effect = lambda root: {root.name: sample(next(values))["7"]}
            if counts[-1] == 2:
                self.assertEqual(calibrate(2)["synchronized"], 2)
            else:
                with self.assertRaises(ValueError):
                    calibrate(2)

    def test_restoration(self):
        for error in (None, ValueError(), KeyboardInterrupt(), InterruptedError()):
            state = ["0"]
            record = {}
            with patch("idle_scheduler.setting", lambda: state[-1]), patch(
                "idle_scheduler.set_stats", state.append
            ):
                try:
                    with window(record, lambda: None, True):
                        if isinstance(error, InterruptedError):
                            signal.raise_signal(signal.SIGTERM)
                        if error:
                            raise error
                except (ValueError, KeyboardInterrupt, InterruptedError) as caught:
                    self.assertIsInstance(caught, type(error))
            self.assertEqual(state, ["0", "1", "0"])
            self.assertTrue(record["restored"])

    @patch("idle_scheduler.set_stats")
    @patch("idle_scheduler.setting", return_value="0")
    def test_requires_approval(self, setting, set_stats):
        with self.assertRaises(PermissionError), window({}, lambda: None, False):
            self.fail()
        set_stats.assert_not_called()

    def test_verifies_restoration_after_failure(self):
        record = {}
        with patch("idle_scheduler.setting", side_effect=["0", "1", "1"]), patch(
            "idle_scheduler.set_stats"
        ) as setter:
            with self.assertRaisesRegex(RuntimeError, "restoration failed"), window(
                record, lambda: None, True
            ):
                pass
            setter.assert_called_with("0")
            self.assertFalse(record["restored"])

    def test_preexisting_stats_unchanged(self):
        record = {}
        with patch("idle_scheduler.setting", return_value="1"), patch(
            "idle_scheduler.set_stats"
        ) as setter:
            with window(record, lambda: None, False):
                pass
            setter.assert_not_called()
            self.assertTrue(record["restored"])


class Driver(unittest.TestCase):
    def test_schedule(self):
        for compare, count in [(True, 6), (False, 3)]:
            groups = schedule(compare)
            self.assertEqual(len(groups), 2 * count)
            for first, second in zip(groups, groups[count:]):
                self.assertEqual(first[2], second[2][::-1])
        self.assertEqual([s[2] for s in schedule()[:3]], ["ABC", "BCA", "CAB"])

    def test_rejection(self):
        rejected = io.StringIO()
        accepted = []

        def run(p, i, attempt, order, rows):
            for case in order:
                rows.append(dict(case=case, attempt=attempt))
                if attempt == 1 and case == "B":
                    raise ValueError("interaction")

        matched(schedule()[:1], run, accepted.append, rejected)
        self.assertEqual(len(json.loads(rejected.getvalue())["rows"]), 2)
        self.assertEqual([r["attempt"] for r in accepted], [2] * 3)

    def test_paired(self):
        pairs = [(i + 1, i) for i in range(6)]
        self.assertEqual(paired(pairs)["ci95"], [1, 1])
        self.assertIsNone(paired([(0, 0)] * 6)["percent"])

    def test_regeneration(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "environment.json").write_text(
                '{"mode":"desktop","completed":true}'
            )
            (root / "rejected.jsonl").touch()
            with (root / "samples.jsonl").open("w") as out:
                for p, i, order in schedule(True):
                    for case in order:
                        print(
                            json.dumps(
                                dict(
                                    pass_id=p,
                                    round=i,
                                    case=case,
                                    apps={},
                                    cpu_s_hour=2,
                                    wakeups_s=5 if case == "O" else p,
                                )
                            ),
                            file=out,
                        )
            report(root)
            original = (root / "report.md").read_text()
            report(root)
            self.assertEqual(original, (root / "report.md").read_text())
            stats = json.loads((root / "summary.json").read_text())["paired"]
            self.assertEqual(stats["1"]["wakeups_s"]["saving"], 4)
            self.assertEqual(stats["2"]["wakeups_s"]["saving"], 3)

    def test_boundaries(self):
        with TemporaryDirectory() as tmp:
            path = Path(tmp) / "trace.qtd"
            path.write_text("""<trace><eventData>
            <event index="0"><details>idleBegin</details></event>
            <event index="1"><details>idleEnd</details></event>
            <event index="2"><type>Binding</type><details>width</details></event></eventData>
            <range startTime="9" eventIndex="2"/><range startTime="10" eventIndex="0"/>
            <range startTime="10" eventIndex="2"/><range startTime="11" eventIndex="1"/>
            <range startTime="11" eventIndex="2"/></trace>""")
            self.assertEqual(sum(bindings(path).values()), 1)
        self.assertIn("running: true", page("active", 1))
        self.assertIn("running: false", page("inactive", 1))
        self.assertIn(("engines", 1, True), list(matrix()))

    def test_timer_owner(self):
        row = dict(
            start_ms=1,
            end_ms=201,
            polls=1,
            timers={"QTimer parent=HnIconProvider 200ms": 1},
        )
        validate("provider", row, False)
        with self.assertRaises(ValueError):
            validate("provider", row, True)
        with self.assertRaises(ValueError):
            validate("provider", dict(row, timers={"QTimer 200ms": 1}), False)
