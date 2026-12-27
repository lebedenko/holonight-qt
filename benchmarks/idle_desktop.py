# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Concurrent groups with external sampling and whole-round rejection."""

import json
import os
import select
import subprocess
import time
from collections import Counter
from contextlib import ExitStack, contextmanager
from pathlib import Path

from desktop import application, environment, plugins
from desktop_report import APPS
from idle_scheduler import calibrate, deltas, setting, snapshot, window
from presentation import counters, hardware, idle
from probe import BUILD, PREFIX, memory


def schedule(compare=False):
    orders = ["ABC", "BCA", "CAB"] if not compare else ["OC", "CO"] * 3
    return [
        (p, i, order if p == 1 else order[::-1])
        for p in (1, 2)
        for i, order in enumerate(orders)
    ]


def power():
    states = Counter()
    for path in Path("/sys/devices/system/cpu").glob("cpu[0-9]*/cpuidle/state*"):
        name = (path / "name").read_text().strip()
        for key in ("time", "usage"):
            states[name + ("_us" if key == "time" else "_entries")] += int(
                (path / key).read_text()
            )
    energy = {}
    for path in Path("/sys/class/powercap").glob("*:*/energy_uj"):
        if path.parent.name.count(":") == 1:
            try:
                energy[path.parent.name] = int(path.read_text())
            except PermissionError:
                energy[path.parent.name] = None
    return dict(cpuidle=states, package_uj=energy)


def resources(root):
    files = list((root / "fdinfo").iterdir())
    return dict(
        memory(root),
        descriptors=len(files),
        watches=sum(f.read_text().count("inotify wd:") for f in files),
        threads=len(list((root / "task").iterdir())),
    )


def sample(root):
    cpu = time.clock_gettime_ns((~int(root.name) << 3) | 2)
    return dict(cpu=cpu, threads=snapshot(root))


def rates(first, last, seconds, direct):
    changes = deltas(first["threads"], last["threads"], direct)
    cpu = (last["cpu"] - first["cpu"]) / 1e9
    if cpu < 0 or seconds <= 0:
        raise ValueError("Invalid CPU or elapsed time")
    totals = {
        key: sum(t[key] for t in changes.values())
        for key in ("voluntary", "involuntary", "timeslices")
    }
    wakeups = sum(t["wakeups"] for t in changes.values()) if direct else None
    return dict(
        **totals,
        threads=changes,
        cpu_s=cpu,
        cpu_pct=100 * cpu / seconds,
        cpu_s_hour=3600 * cpu / seconds,
        wakeups=wakeups,
        wakeups_s=wakeups / seconds if direct else None,
    )


@contextmanager
def seat_monitor():
    with subprocess.Popen(
        [BUILD / "benchmarks/idle_seat"], stdout=subprocess.PIPE, bufsize=0
    ) as seat:
        try:
            if (
                not select.select([seat.stdout], [], [], 5)[0]
                or seat.stdout.readline() != b"idle\n"
            ):
                raise RuntimeError("Wayland seat did not become idle")
            yield
            if select.select([seat.stdout], [], [], 0)[0]:
                raise RuntimeError("Interaction or lost Wayland seat")
        finally:
            seat.terminate()


def physical():
    return hardware() | dict(
        affinity=sorted(os.sched_getaffinity(0)),
        governors=[
            p.read_text().strip()
            for p in sorted(
                Path("/sys/devices/system/cpu").glob("cpu*/cpufreq/scaling_governor")
            )
        ],
    )


def observe(directory, case, prefix, settle, duration, desktop, direct, row):
    directory.mkdir()
    env = environment(directory, "C" if case == "O" else case, None if desktop else 1)
    for key in ("LD_LIBRARY_PATH", "QML_IMPORT_PATH", "QT_PLUGIN_PATH"):
        env[key] = env[key].replace(str(PREFIX), str(prefix))
    if desktop:
        for key in (
            "QT_QUICK_BACKEND",
            "QSG_RHI_BACKEND",
            "QT_SCALE_FACTOR",
            "QT_SCREEN_SCALE_FACTORS",
            "LIBGL_ALWAYS_SOFTWARE",
        ):
            if env.get(key):
                raise ValueError("Rendering override: " + key)
    with ExitStack() as stack:
        processes = {}
        roots = {}
        for app in APPS:
            log = stack.enter_context((directory / (app + ".log")).open("w"))
            processes[app], roots[app], _ = stack.enter_context(
                application(app, env, prefix=prefix, stderr=log)
            )
        row["settling_idle"] = []
        for _ in range(settle):
            before = counters()
            time.sleep(1)
            row["settling_idle"].append(idle(before))
            if desktop and row["settling_idle"][-1] < 0.75:
                raise RuntimeError("Busy host during settling")
        row["plugins"] = {k: plugins(r) for k, r in roots.items()}
        for app, paths in row["plugins"].items():
            if any(
                not path.startswith(str(prefix) + "/")
                and Path(path).name != "libholonight_config.so"
                for path in paths
            ):
                raise RuntimeError(f"{app} loaded another installation")
            if any("/platformthemes/" in path for path in paths) != (case != "A"):
                raise RuntimeError(f"{app} platform integration mismatch")
            if app == "widgets" and any("/styles/" in path for path in paths) != (
                case in ("C", "O")
            ):
                raise RuntimeError("Widgets style mismatch")
            if (
                desktop
                and app != "widgets"
                and "libnvidia" not in (roots[app] / "maps").read_text()
            ):
                raise RuntimeError("No NVIDIA renderer")
        row["resources_before"] = {k: resources(r) for k, r in roots.items()}
        row["power_before"] = power()
        row["host_idle"] = []
        host = counters()
        start = row["start"] = time.monotonic()
        first = row["first"] = {k: sample(r) for k, r in roots.items()}
        for tick in range(1, duration + 1):
            time.sleep(max(0, start + tick - time.monotonic()))
            row["host_idle"].append(idle(host))
            host = counters()
            if any(p.poll() is not None for p in processes.values()):
                raise RuntimeError("Application exited")
            if desktop and row["host_idle"][-1] < 0.75:
                raise RuntimeError("Busy host")
            if direct and setting() != "1":
                raise RuntimeError("Scheduler statistics disabled")
        end = time.monotonic()
        last = row["last"] = {k: sample(r) for k, r in roots.items()}
        row["seconds"] = end - start
        if abs(end - start - duration) > 0.1:
            raise RuntimeError("Unstable timing")
        row["power_after"] = power()
        row["resources_after"] = {k: resources(r) for k, r in roots.items()}
        row["apps"] = {k: rates(first[k], last[k], end - start, direct) for k in roots}
        row["cpu_s_hour"] = sum(a["cpu_s_hour"] for a in row["apps"].values())
        row["wakeups_s"] = (
            sum(a["wakeups_s"] for a in row["apps"].values()) if direct else None
        )


def matched(groups, run, write, rejected, attempts=3):
    for p, i, order in groups:
        for attempt in range(1, attempts + 1):
            rows = []
            try:
                run(p, i, attempt, order, rows)
                if [r["case"] for r in rows] != list(order):
                    raise ValueError("Incomplete round")
            except (
                OSError,
                ValueError,
                RuntimeError,
                subprocess.SubprocessError,
            ) as error:
                if isinstance(error, InterruptedError):
                    raise
                print(
                    json.dumps(
                        dict(
                            pass_id=p,
                            round=i,
                            attempt=attempt,
                            reason=repr(error),
                            rows=rows,
                        )
                    ),
                    file=rejected,
                    flush=True,
                )
                if attempt == attempts:
                    raise
            else:
                for row in rows:
                    write(row)
                break


def collect(root, args, meta, save, write, rejected):
    groups = (
        schedule(bool(args.original))
        if args.desktop
        else [(0, 0, "ABC" if args.smoke else "C")]
    )
    (root / "groups.json").write_text(json.dumps(groups))
    meta["counter_present"] = all(
        t["wakeups"] is not None for t in snapshot(Path("/proc/self")).values()
    )
    if not args.smoke:
        meta["hardware"] = physical()
        if setting() == "0":
            meta["sudo_ready"] = all(
                subprocess.run(
                    [
                        "sudo",
                        "-n",
                        "-l",
                        "/usr/bin/sysctl",
                        "-w",
                        "kernel.sched_schedstats=" + v,
                    ],
                    capture_output=True,
                ).returncode
                == 0
                for v in ("0", "1")
            )
        save()
    settle, duration = (1, 1) if args.smoke else (10, 30 if args.original else 25)

    def run(p, i, attempt, order, rows):
        with ExitStack() as stack:
            if args.desktop:
                stack.enter_context(seat_monitor())
                before = counters()
                time.sleep(1)
                if idle(before) < 0.75:
                    raise RuntimeError("Busy before round")
            for case in order:
                prefix = args.original.resolve() / "lib" if case == "O" else PREFIX
                row = dict(
                    pass_id=p, round=i, attempt=attempt, case=case, prefix=str(prefix)
                )
                rows.append(row)
                observe(
                    root / f"{p}-{i}-{attempt}-{case}",
                    case,
                    prefix,
                    settle,
                    duration,
                    not args.smoke,
                    args.desktop or "calibration" in meta,
                    row,
                )
                if not args.smoke and physical() != meta["hardware"]:
                    raise RuntimeError("Desktop changed")

    if args.desktop:
        if setting() != "1" and not meta.get("sudo_ready"):
            raise PermissionError("Cannot guarantee noninteractive sysctl restoration")
        approved = (
            input(
                "Approve this quiet desktop window and temporary kernel.sched_schedstats=1 with restoration? Type yes: "
            )
            == "yes"
        )
        if not approved:
            raise PermissionError("Collection declined")
        with window(meta, save, approved):
            meta["calibration"] = calibrate()
            save()
            matched(groups, run, write, rejected)
    else:
        if setting() == "1":
            meta["calibration"] = calibrate()
        matched(groups, run, write, rejected, attempts=1)
