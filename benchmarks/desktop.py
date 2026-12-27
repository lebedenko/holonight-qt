# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Measure the installed examples. Run from the component root."""

import argparse
import json
import os
import select
import shlex
import subprocess
import time
from contextlib import ExitStack, contextmanager
from datetime import datetime
from pathlib import Path

from desktop_report import APPS, CASES, PLAN, metrics, regenerate, schedule
from probe import BASE, BUILD, PREFIX, memory, prepare, threads
from run import capture, metadata

PROBES = BUILD / "benchmarks/desktop"


def environment(directory, case, scale):
    _, env, config = prepare(
        directory, "platform", "", CASES[case], "", False, scale is None
    )
    config.chmod(0o400)
    env.pop("QT_QPA_GENERIC_PLUGINS", None)
    env["QT_STYLE_OVERRIDE"] = "Holonight" if case == "C" else "Fusion"
    if scale is not None:
        env["QT_SCALE_FACTOR"] = str(scale)
    elif env["QT_QPA_PLATFORM"] != "wayland":
        raise RuntimeError("Native Wayland required")
    return env


def plugins(root):
    paths = {
        line.split(maxsplit=5)[-1]
        for line in (root / "maps").read_text().splitlines()
        if "/libholonight" in line.lower() or "/libqholonight" in line.lower()
    }
    return sorted(paths)


def mapped(process, launch):
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline and process.poll() is None:
        clients = json.loads(
            subprocess.check_output(["hyprctl", "-j", "clients"], timeout=2)
        )
        for c in clients:
            if c["pid"] == process.pid and c["mapped"]:
                return time.monotonic() * 1000 - launch
        time.sleep(0.005)
    raise TimeoutError("No mapped Hyprland window")


@contextmanager
def application(app, env, job=None, prefix=PREFIX, *, wrapper=(), stderr=None, executable=None):
    options = env.copy()
    if job:
        kind = "widgets" if app == "widgets" else "quick"
        options.update(
            QT_PLUGIN_PATH=str(PROBES) + ":" + env["QT_PLUGIN_PATH"],
            QT_QPA_GENERIC_PLUGINS="desktop_" + kind,
            DESKTOP_SCENARIO=job["scenario"],
            DESKTOP_COUNT=str(job["count"]),
            DESKTOP_APP=app,
        )
    binary = executable or prefix.parent / "bin" / ("holonight_" + APPS[app])
    launch = time.monotonic() * 1000
    with subprocess.Popen(
        [*wrapper, binary], env=options, stderr=stderr, stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as proc:
        try:
            yield proc, Path(f"/proc/{proc.pid}"), launch
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=2)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()


class InteractionError(RuntimeError):
    """The application never reached the requested state."""


def receive(proc, timeout):
    if not select.select([proc.stdout], [], [], timeout)[0]:
        raise TimeoutError("Desktop probe timed out")
    line = proc.stdout.readline()
    if not line:
        raise RuntimeError(f"Probe exited before completion ({proc.poll()})")
    result = json.loads(line)
    if "error" in result:
        raise InteractionError("Failed interaction " + result["error"])
    return result


def collect(job, env, prefix=PREFIX):
    app = job["app"]
    if job["scenario"] == "W7":
        return idle(job, env)
    row = dict(job, points=[])
    startup = job["scenario"] == "W1"
    observe = (
        startup
        and env["QT_QPA_PLATFORM"] == "wayland"
        and env.get("HYPRLAND_INSTANCE_SIGNATURE")
        and not env.get("SWAYSOCK")
    )
    if startup:
        with application(app, env, prefix=prefix) as (proc, root, launch):
            plain = {}
            if observe:
                plain["mapped_ms"] = mapped(proc, launch)
            time.sleep(0.25 if observe else 1)
            row["plain"] = dict(plain, plugins=plugins(root), **memory(root))
    with application(app, env, job, prefix) as (proc, root, launch):
        row["launch"] = launch
        if observe:
            row["mapped_ms"] = mapped(proc, launch)
        while True:
            data = receive(proc, 30 + job["count"] * 3)
            if "cycle" not in data:
                break
            row["points"].append(data | memory(root))
            proc.stdin.write(b"+")
            proc.stdin.flush()
        row.update(data, plugins=plugins(root))
    return row


def wakeups(root):
    total = 0
    for task in (root / "task").iterdir():
        try:
            lines = (task / "sched").read_text().splitlines()
        except FileNotFoundError:
            continue
        for line in lines:
            if line.split(":")[0].strip() == "se.statistics.nr_wakeups":
                total += int(line.split(":")[1])
                break
        else:
            return None
    return total


def counters(root):
    # Linux process CPU clock includes all threads, including terminated ones.
    return (
        time.monotonic(),
        time.clock_gettime((~int(root.name) << 3) | 2),
        threads(root),
        wakeups(root),
    )


def rates(before, after):
    seconds = after[0] - before[0]
    cpu = (after[1] - before[1]) / seconds
    common = before[2].keys() & after[2].keys()
    slices = sum(after[2][tid][1] - before[2][tid][1] for tid in common)
    direct = None
    if before[2].keys() == after[2].keys() and None not in (before[3], after[3]):
        direct = (after[3] - before[3]) / seconds
    return {
        "seconds": seconds,
        "cpu_pct": 100 * cpu,
        "cpu_s_hour": 3600 * cpu,
        "timeslices_s": slices / seconds,
        "wakeups_s": direct,
    }


def idle(job, env):
    group = {}
    with ExitStack() as stack:
        roots = {}
        for app in APPS:
            proc, root, launch = stack.enter_context(application(app, env))
            roots[app] = root
            if (
                env["QT_QPA_PLATFORM"] == "wayland"
                and env.get("HYPRLAND_INSTANCE_SIGNATURE")
                and not env.get("SWAYSOCK")
            ):
                mapped(proc, launch)
        time.sleep(1 if job["count"] == 1 else 10)
        before = {app: counters(root) for app, root in roots.items()}
        time.sleep(job["count"])
        after = {app: counters(root) for app, root in roots.items()}
        for app, root in roots.items():
            group[app] = dict(
                plugins=plugins(root), **memory(root), **rates(before[app], after[app])
            )
    return dict(job, idle=group)


@contextmanager
def floating_display(directory, run):
    # A private nested compositor, with no changes to the user's window rules.
    output = directory / f"wayland-{run}"
    config = directory / f"sway-{run}.conf"
    config.write_text(
        "xwayland disable\nfor_window [all] floating enable\nexec printenv WAYLAND_DISPLAY > "
        + shlex.quote(str(output))
        + "\n"
    )
    with subprocess.Popen(
        ["sway", "-c", config],
        env=dict(os.environ, WLR_BACKENDS="wayland", WLR_WL_OUTPUTS="1"),
    ) as child:
        try:
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline and child.poll() is None:
                if output.exists() and output.read_text().strip():
                    display = output.read_text().strip()
                    if display == os.getenv("WAYLAND_DISPLAY"):
                        raise RuntimeError("Expected nested display")
                    yield display
                    return
                time.sleep(0.05)
            raise RuntimeError("Could not start nested floating Sway")
        finally:
            child.terminate()
            try:
                child.wait(timeout=3)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait()


def observation(job, env, smoke, log):
    try:
        return collect(job, env)
    except InteractionError as error:
        if smoke:
            raise
        # An unverified interaction has no timing endpoint. Preserve the failure
        # and repeat the whole process once, never selecting by measured latency.
        print(json.dumps(dict(job, rejected=str(error))), file=log, flush=True)
        return collect(job, env)


def collect_all(directory, meta, jobs, environments):
    with (
        (directory / "samples.jsonl").open("x") as samples,
        (directory / "diagnostics.jsonl").open("x") as log,
        ExitStack() as displays,
    ):
        nested = False
        current = None
        for job in jobs:
            try:
                env = environments[job["case"]]
                if job["scenario"] == "W6" and meta["desktop"]:
                    if current != job["run"]:
                        current = job["run"]
                        if not nested:
                            try:
                                trial = collect(dict(job, count=2), env)
                                print(json.dumps(trial), file=log, flush=True)
                            except RuntimeError as error:
                                if str(error) != "Failed interaction resize":
                                    raise
                                print(
                                    json.dumps(dict(job, error=str(error))),
                                    file=log,
                                    flush=True,
                                )
                                nested = True
                        if nested:
                            display = displays.enter_context(
                                floating_display(directory, current)
                            )
                    if nested:
                        env = dict(env, WAYLAND_DISPLAY=display)
                else:
                    displays.close()
                row = observation(job, env, meta["smoke"], log)
                row["display"] = (
                    "nested-sway"
                    if nested and job["scenario"] == "W6"
                    else meta["platform"]
                )
                print(json.dumps(row), file=samples, flush=True)
                metrics(row, meta)
                if job["round"] < 0:
                    print(json.dumps(row), file=log, flush=True)
            except Exception as error:
                print(json.dumps(dict(job, error=str(error))), file=log, flush=True)
                raise RuntimeError(job) from error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scenario", choices=PLAN, action="append")
    parser.add_argument(
        "--scale", type=float, help="offscreen software validation only"
    )
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--report", type=Path)
    args = parser.parse_args()
    if args.report:
        return regenerate(args.report)
    if args.scale is not None and not (args.smoke and 0 < args.scale <= 4):
        parser.error("--scale requires --smoke and a positive scale up to 4")
    directory = BASE / datetime.now().strftime("desktop-%Y%m%d-%H%M%S-%f")
    directory.mkdir(mode=0o700)
    print(directory, flush=True)
    native = args.scale is None
    metadata(directory, BUILD, args.smoke, native, False)
    path = directory / "metadata.json"
    meta = json.loads(path.read_text())
    meta.update(
        platform="wayland" if native else "offscreen",
        scale=args.scale,
        prefix=str(PREFIX),
        scenarios=list(dict.fromkeys(args.scenario or PLAN)),
        affinity=sorted(os.sched_getaffinity(0)),
        compositor=os.getenv("XDG_CURRENT_DESKTOP"),
        wayland_display=os.getenv("WAYLAND_DISPLAY"),
        governor=capture(
            "cat", "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"
        ),
        scheduler_wakeups="per-process sched nr_wakeups if available, otherwise null",
    )
    path.write_text(json.dumps(meta, indent=2))
    jobs = schedule(args.smoke, meta["scenarios"])
    (directory / "schedule.json").write_text(json.dumps(jobs, indent=2))
    environments = {}
    for case in CASES:
        root = directory / case
        root.mkdir()
        environments[case] = environment(root, case, args.scale)
    collect_all(directory, meta, jobs, environments)
    regenerate(directory)


if __name__ == "__main__":
    main()
