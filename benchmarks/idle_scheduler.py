# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Linux thread counters and one explicitly approved runtime setting."""

import fcntl
import os
import select
import signal
import subprocess
import sys
import time
from contextlib import contextmanager
from pathlib import Path

UNIT = "holonight-idle-schedstats.service"
SETTING = Path("/proc/sys/kernel/sched_schedstats")


def setting():
    return SETTING.read_text().strip() if SETTING.exists() else None


def unit_state(unit=UNIT):
    return subprocess.check_output(
        [
            "/usr/bin/systemctl",
            "--system",
            "show",
            "-p",
            "ActiveState",
            "--value",
            unit,
        ],
        text=True,
        timeout=5,
    ).strip()


def prerequisites():
    agent = subprocess.run(
        ["pgrep", "-u", str(os.getuid()), "-fx", "/usr/libexec/holonight-polkit-agent"],
        capture_output=True,
        timeout=5,
    )
    return dict(
        manager=unit_state("basic.target") == "active",
        polkit=unit_state("polkit.service") == "active",
        graphical_agent=agent.returncode == 0,
        service_idle=unit_state() == "inactive",
        executables=all(
            os.access("/usr/bin/" + name, os.X_OK)
            for name in ("systemd-run", "cat", "sysctl")
        ),
    )


def launch(seconds):
    return subprocess.Popen(
        [
            "/usr/bin/systemd-run",
            "--system",
            "--quiet",
            "--pipe",
            "--wait",
            "--collect",
            "--unit=" + UNIT,
            "--service-type=exec",
            "--property=RuntimeMaxSec=" + str(seconds),
            "--property=TimeoutStartSec=10",
            "--property=TimeoutStopSec=5",
            "--property=ExecStartPre=/usr/bin/sysctl -w kernel.sched_schedstats=1",
            "--property=ExecStopPost=/usr/bin/sysctl -w kernel.sched_schedstats=0",
            "/usr/bin/cat",
        ],
        stdin=subprocess.PIPE,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        start_new_session=True,
    )


def wait_ready(process, timeout=90):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise PermissionError("Transient service failed to start")
        if unit_state() == "active" and setting() == "1":
            return
        time.sleep(0.25)
    raise TimeoutError("Transient service authorization or startup timed out")


def finish(process, record):
    # Only this collector holds the write end. EOF also works after SIGKILL.
    process.stdin.close()
    try:
        process.wait(timeout=15)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
        record["verification_error"] = "Service shutdown not confirmed"
    record["service_exit"] = process.returncode
    with process.stderr:
        if select.select([process.stderr], [], [], 0)[0]:
            record["service_message"] = os.read(process.stderr.fileno(), 4096).decode(
                errors="replace"
            )
    if unit_state() != "inactive":
        record["verification_error"] = "Transient service still present"


@contextmanager
def window(record, save, approved, seconds=720):
    record["approved"] = approved
    if not approved:
        record["termination"] = "declined"
        save()
        raise PermissionError("Collection declined")
    with SETTING.open() as lock:
        # Lock the shared proc inode across checkouts, including already-on runs.
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if unit_state() != "inactive":
            raise RuntimeError("Scheduler service already in use")
        original = setting()
        if original not in ("0", "1"):
            raise RuntimeError("No scheduler statistics setting")
        record.update(
            original=original,
            budget_seconds=seconds,
            restored=False,
            service=UNIT if original == "0" else None,
            authorization="requested" if original == "0" else "already enabled",
            termination="interrupted or incomplete",
        )
        save()
        with guarded(record, save, seconds):
            yield


@contextmanager
def guarded(record, save, seconds):
    def interrupt(signum, frame):
        raise InterruptedError(signal.Signals(signum).name)

    handlers = {
        sig: signal.signal(sig, interrupt)
        for sig in (signal.SIGTERM, signal.SIGHUP, signal.SIGALRM)
    }
    process = None
    try:
        if record["service"]:
            # Keep the pipe handle reachable if interrupted during Popen.
            mask = signal.pthread_sigmask(signal.SIG_BLOCK, {*handlers, signal.SIGINT})
            try:
                process = launch(seconds)
            finally:
                signal.pthread_sigmask(signal.SIG_SETMASK, mask)
            wait_ready(process)
            record["authorization"] = "systemd"
        signal.alarm(seconds)
        if setting() != "1":
            raise RuntimeError("Scheduler statistics unavailable")
        record["enabled"] = True
        save()
        yield
        if setting() != "1" or (process and process.poll() is not None):
            raise RuntimeError("Scheduler window ended early")
        record["termination"] = "completed"
    except BaseException as error:
        if record["authorization"] == "requested":
            record["authorization"] = "startup failed"
        record["termination"] = repr(error)
        raise
    finally:
        mask = signal.pthread_sigmask(signal.SIG_BLOCK, {*handlers, signal.SIGINT})
        signal.alarm(0)
        try:
            try:
                if process:
                    finish(process, record)
            except (OSError, subprocess.SubprocessError) as error:
                record["verification_error"] = str(error)
            record["final"] = None
            try:
                record["final"] = setting()
            except OSError as error:
                record["verification_error"] = str(error)
            record["restored"] = (
                record["final"] == record["original"]
                and "verification_error" not in record
            )
            save()
            if not record["restored"]:
                raise RuntimeError(
                    "CRITICAL: scheduler setting restoration failed or unverified"
                )
            if record.get("service_exit") and record.get("enabled"):
                raise RuntimeError("Scheduler service failed during collection")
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
            tid = str(child.pid)
            quiet = deltas(first, asleep)[tid]["wakeups"]
            previous = asleep
            for _ in range(n):
                child.stdin.write(b"x")
                child.stdin.flush()
                if (
                    not select.select([child.stdout], [], [], 2)[0]
                    or child.stdout.read(1) != b"x"
                ):
                    raise TimeoutError("Missing response")
                last = blocked()
                step = deltas(previous, last)[tid]["wakeups"]
                if step != 1:
                    raise ValueError(
                        f"Expected one synchronized wakeup, observed {step}"
                    )
                previous = last
            active = deltas(asleep, last)[tid]["wakeups"]
            if (quiet, active) != (0, n):
                raise ValueError(f"Calibration failed: {quiet}, {active} versus 0, {n}")
            return dict(sleeping=quiet, synchronized=active, expected=n)
        finally:
            child.terminate()
