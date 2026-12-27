# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
import io
import json
import signal
import subprocess
import sys
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch

from idle_desktop import matched, schedule
from idle_diagnostics import bindings, matrix, page, validate
from idle_report import paired, report
from idle_scheduler import (
    launch,
    calibrate,
    deltas,
    identity,
    parse_sched,
    wait_ready,
    window,
)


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

    @patch("idle_scheduler.subprocess.Popen")
    def test_service_command(self, popen):
        launch(720)
        (args,), options = popen.call_args
        self.assertEqual(args[0], "/usr/bin/systemd-run")
        self.assertEqual(args[-1], "/usr/bin/cat")
        self.assertEqual(options["stdin"], subprocess.PIPE)
        for option in (
            "--system",
            "--pipe",
            "--wait",
            "--property=RuntimeMaxSec=720",
            "--property=ExecStartPre=/usr/bin/sysctl -w kernel.sched_schedstats=1",
            "--property=ExecStopPost=/usr/bin/sysctl -w kernel.sched_schedstats=0",
        ):
            self.assertIn(option, args)


class Service(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / "setting"
        self.path.write_text("0")
        self.enterContext(patch("idle_scheduler.SETTING", self.path))
        self.enterContext(patch("idle_scheduler.unit_state", self.state))
        self.launch = self.enterContext(
            patch("idle_scheduler.launch", side_effect=self.substitute)
        )

    def state(self):
        return (
            "active"
            if self.path.read_text() == "1" and self.launch.called
            else "inactive"
        )

    def substitute(self, seconds):
        # Real inherited stdin pipe, with a disposable file as the sysctl.
        return subprocess.Popen(
            [
                sys.executable,
                "-c",
                """
import sys
from pathlib import Path
path = Path(sys.argv[1])
path.write_text("1")
sys.stdin.buffer.read()
path.write_text("0")
""",
                str(self.path),
            ],
            stdin=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )

    def test_restoration(self):
        for error in (
            None,
            ValueError(),
            KeyboardInterrupt(),
            signal.SIGTERM,
            signal.SIGALRM,
        ):
            record = {}
            try:
                with window(record, lambda: None, True):
                    self.assertEqual(self.path.read_text(), "1")
                    if isinstance(error, signal.Signals):
                        signal.raise_signal(error)
                    elif error:
                        raise error
            except (ValueError, KeyboardInterrupt, InterruptedError) as caught:
                self.assertIsInstance(
                    caught,
                    (
                        InterruptedError
                        if isinstance(error, signal.Signals)
                        else type(error)
                    ),
                )
            self.assertEqual(self.path.read_text(), "0")
            self.assertEqual(record["termination"] == "completed", error is None)
            self.assertTrue(record["restored"])

    def test_requires_approval(self):
        for value in ("0", "1"):
            self.path.write_text(value)
            with self.assertRaises(PermissionError), window({}, lambda: None, False):
                self.fail()
        self.launch.assert_not_called()

    def test_startup_failure(self):
        self.launch.side_effect = lambda seconds: subprocess.Popen(
            ["/usr/bin/false"], stdin=subprocess.PIPE, stderr=subprocess.PIPE
        )
        record = {}
        with self.assertRaises(PermissionError), window(record, lambda: None, True):
            self.fail()
        self.assertTrue(record["restored"])
        self.assertNotIn("enabled", record)
        self.assertEqual(record["authorization"], "startup failed")

    def test_readiness_timeout(self):
        record = {}
        with patch(
            "idle_scheduler.wait_ready", lambda process: wait_ready(process, timeout=0)
        ):
            with self.assertRaises(TimeoutError), window(record, lambda: None, True):
                self.fail()
        self.assertTrue(record["restored"])
        self.assertEqual(record["service_exit"], 0)

    def test_verifies_restoration_after_failure(self):
        for final in ("1", OSError()):
            record = {}
            with patch(
                "idle_scheduler.setting", side_effect=["0", "1", "1", "1", final]
            ):
                with self.assertRaisesRegex(RuntimeError, "restoration failed"), window(
                    record, lambda: None, True
                ):
                    pass
            self.assertFalse(record["restored"])

    def test_preexisting_stats_and_lock(self):
        self.path.write_text("1")
        record = {}
        with window(record, lambda: None, True):
            with self.assertRaises(BlockingIOError), window({}, lambda: None, True):
                self.fail()
        self.launch.assert_not_called()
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
            meta = dict(
                mode="desktop",
                completed=True,
                approved=True,
                enabled=True,
                termination="completed",
                authorization="already enabled",
                original="1",
                final="1",
                restored=True,
                calibration=dict(sleeping=0, synchronized=20, expected=20),
            )
            (root / "environment.json").write_text(json.dumps(meta))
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

            for change in (
                dict(completed=False),
                dict(restored=False),
                dict(final="0"),
                dict(calibration=None),
                dict(calibration=dict(sleeping=1, synchronized=20, expected=20)),
                dict(verification_error="unknown"),
                dict(authorization="startup failed"),
                dict(termination="timeout"),
                dict(approved=False),
            ):
                (root / "environment.json").write_text(json.dumps(meta | change))
                report(root)
                result = json.loads((root / "summary.json").read_text())
                self.assertFalse(result["eligible"])
                self.assertFalse(result["paired"])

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
