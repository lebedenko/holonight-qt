# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Linux thread counters and one explicitly approved runtime setting."""

import select
import signal
import subprocess
import sys
import time
from contextlib import contextmanager
from pathlib import Path

SETTING = Path("/proc/sys/kernel/sched_schedstats")


def setting():
    return SETTING.read_text().strip() if SETTING.exists() else None


def set_stats(value):
    subprocess.run(
        ["sudo", "-n", "/usr/bin/sysctl", "-w", "kernel.sched_schedstats=" + value],
        check=True,
    )


@contextmanager
def window(record, save, approved):
    original = setting()
    if original not in ("0", "1"):
        raise RuntimeError("No scheduler statistics setting")
    if original == "0" and not approved:
        raise PermissionError("A separate scheduler statistics approval is required")
    record["original"] = original
    save()

    def interrupt(signum, frame):
        raise InterruptedError(signal.Signals(signum).name)

    handlers = {
        sig: signal.signal(sig, interrupt) for sig in (signal.SIGTERM, signal.SIGHUP)
    }
    try:
        if original == "0":
            set_stats("1")
        if setting() != "1":
            raise RuntimeError("Scheduler statistics unavailable")
        record["enabled"] = True
        save()
        yield
    finally:
        # Block catchable interruptions through restoration and its audit write.
        mask = signal.pthread_sigmask(signal.SIG_BLOCK, {*handlers, signal.SIGINT})
        try:
            try:
                if original == "0":
                    set_stats("0")
            finally:
                record["final"] = None
                try:
                    record["final"] = setting()
                except OSError as error:
                    record["verification_error"] = str(error)
                record["restored"] = record["final"] == original
                save()
            if not record["restored"]:
                raise RuntimeError("Scheduler setting restoration failed")
        finally:
            for sig, handler in handlers.items():
                signal.signal(sig, handler)
            signal.pthread_sigmask(signal.SIG_SETMASK, mask)


def parse_sched(text):
    fields = {}
    for line in text.splitlines():
        key, _, value = line.partition(":")
        key = key.strip().removeprefix("se.statistics.")
        if key in ("nr_wakeups", "nr_voluntary_switches", "nr_involuntary_switches"):
            if key in fields or not value.strip().isdigit():
                raise ValueError("Invalid scheduler field " + key)
            fields[key] = int(value)
    if not {"nr_voluntary_switches", "nr_involuntary_switches"} <= fields.keys():
        raise ValueError("Missing context-switch fields")
    return dict(
        voluntary=fields["nr_voluntary_switches"],
        involuntary=fields["nr_involuntary_switches"],
        wakeups=fields.get("nr_wakeups"),
    )


def identity(task):
    # Field 22 follows a comm which can contain spaces and closing parentheses.
    return int((task / "stat").read_text().rsplit(")", 1)[1].split()[19])


def snapshot(root):
    result = {}
    for task in (root / "task").iterdir():
        start = identity(task)
        fields = parse_sched((task / "sched").read_text())
        cpu, _, slices = map(int, (task / "schedstat").read_text().split())
        result[task.name] = dict(
            start=start,
            name=(task / "comm").read_text().strip(),
            cpu_ns=cpu,
            timeslices=slices,
            **fields,
        )
        if start != identity(task):
            raise ValueError("Replaced thread while sampling")
    if not result or result.keys() != {task.name for task in (root / "task").iterdir()}:
        raise ValueError("Thread set changed during snapshot")
    return result


def deltas(first, last, direct=True):
    if not first or first.keys() != last.keys():
        raise ValueError("Thread set changed")
    changes = {}
    for tid, before in first.items():
        after = last[tid]
        if before["start"] != after["start"]:
            raise ValueError("Thread identity changed")
        row = dict(start=before["start"], name=before["name"])
        for key in ("voluntary", "involuntary", "timeslices", "cpu_ns", "wakeups"):
            if key == "wakeups" and not direct:
                row[key] = None
                continue
            if (
                before.get(key) is None
                or after.get(key) is None
                or after[key] < before[key]
            ):
                raise ValueError("Missing or reset " + key)
            row[key] = after[key] - before[key]
        changes[tid] = row
    return changes


def calibrate(n=20):
    # Wait for blocking reads before every write, including both endpoints.
    script = "import os\nwhile os.read(0,1): os.write(1,b'x')"
    with subprocess.Popen(
        [sys.executable, "-S", "-c", script],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
    ) as child:
        root = Path("/proc") / str(child.pid)

        def blocked():
            end = time.monotonic() + 2
            while time.monotonic() < end:
                if (root / "stat").read_text().rsplit(")", 1)[1].split()[0] == "S":
                    return snapshot(root)
                time.sleep(0.002)
            raise TimeoutError("Child did not block")

        try:
            first = blocked()
            time.sleep(0.15)
            asleep = blocked()
            for _ in range(n):
                child.stdin.write(b"x")
                child.stdin.flush()
                if (
                    not select.select([child.stdout], [], [], 2)[0]
                    or child.stdout.read(1) != b"x"
                ):
                    raise TimeoutError("Missing response")
                last = blocked()
            tid = str(child.pid)
            quiet = deltas(first, asleep)[tid]["wakeups"]
            active = deltas(asleep, last)[tid]["wakeups"]
            if (quiet, active) != (0, n):
                raise ValueError(f"Calibration failed: {quiet}, {active} versus 0, {n}")
            return dict(sleeping=quiet, synchronized=active, expected=n)
        finally:
            child.terminate()
