# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Collect P4.9 feedback from staged applications on the physical desktop."""

import argparse
import json
import os
import re
import subprocess
import time
from datetime import datetime
from pathlib import Path

from desktop import application, environment, plugins, receive
from presentation_report import report, require, schedule, validate
from probe import BASE, BUILD, PREFIX
from run import metadata


def hardware():
    def output(*args):
        return subprocess.check_output(args, text=True, timeout=10).strip()

    gpu = output(
        "nvidia-smi", "--query-gpu=name,driver_version", "--format=csv,noheader"
    )
    require(gpu == "NVIDIA GeForce GTX 1660 SUPER, 620.85.02", "GPU or driver changed")
    (display,) = [d for d in json.loads(output("wlr-randr", "--json")) if d["enabled"]]
    (mode,) = [m for m in display["modes"] if m.get("current")]
    require(
        display["name"] == "DP-1"
        and display["scale"] == 1.5
        and not display["adaptive_sync"]
        and (mode["width"], mode["height"]) == (3840, 2160)
        and abs(mode["refresh"] - 59.997) < 0.001,
        "display configuration",
    )
    info = output("wayland-info")
    require(
        re.search(
            r"'wp_presentation',\s+version:\s+2,.*\n\s*presentation clock id: 1 \(CLOCK_MONOTONIC\)",
            info,
        ),
        "presentation clock",
    )
    require(
        "labwc" in os.environ.get("XDG_CURRENT_DESKTOP", "").lower()
        and output("pgrep", "-x", "labwc"),
        "expected Labwc",
    )
    require(output("pkg-config", "--modversion", "Qt6Core") == "6.12.1", "Qt version")
    return dict(
        gpu=gpu,
        output=display,
        protocol=2,
        clock="CLOCK_MONOTONIC",
        compositor="Labwc",
        display=os.environ["WAYLAND_DISPLAY"],
    )


def counters():
    with open("/proc/stat") as f:
        values = list(map(int, f.readline().split()[1:9]))
    return sum(values), values[3]


def idle(before):
    total, free = counters()
    return (free - before[1]) / max(1, total - before[0])


def check_trace(trace, steps):
    """Each request must lead to one buffer-bearing commit on its own surface."""
    pending = None
    commits = []
    attached = False
    target = steps[0]["surface"]
    for line in trace.splitlines():
        match = re.search(
            r"wp_presentation[#@]\d+\.feedback\(wl_surface[#@](\d+), new id wp_presentation_feedback[#@](\d+)",
            line,
        )
        if match:
            surface, feedback = map(int, match.groups())
            require(surface == target and pending is None, "ambiguous feedback")
            pending = feedback
        event = re.search(r"wl_surface[#@](\d+)\.(attach|commit)\((.*)\)", line)
        if not event or int(event[1]) != target:
            continue
        if event[2] == "attach":
            require(not (pending and attached), "multiple attaches")
            attached = "wl_buffer" in event[3]
        else:
            if pending:
                require(attached, "feedback on empty commit")
                commits.append(pending)
                pending = None
            attached = False
    require(
        pending is None and commits == [s["feedback"] for s in steps],
        "unmatched protocol trace",
    )


def launch(job, env, log):
    before = counters()
    with log.open("w") as stream, application(job["app"], env, job, stderr=stream) as (
        proc,
        root,
        _,
    ):
        data = receive(proc, 20)
        row = job | data | dict(idle=idle(before), plugins=plugins(root))
        proc.communicate(b"+", timeout=5)
        require(proc.returncode == 0, "teardown failed")
    return row


def collect(directory, mode, groups, *, runner=None, validator=None):
    runner = runner or launch
    validator = validator or validate
    envs = {}
    for group in groups:
        for job in group:
            case, scale = job["case"], job["scale"]
            if (case, scale) in envs:
                continue
            path = directory / f"{case}-{scale}"
            path.mkdir()
            env = environment(path, case, scale)
            for key in (
                "WAYLAND_DEBUG",
                "QSG_RENDER_LOOP",
                "QSG_NO_VSYNC",
                "DESKTOP_TRACE",
                "LIBGL_ALWAYS_SOFTWARE",
                "QSG_RHI_BACKEND",
            ):
                env.pop(key, None)
            if scale:
                env["QSG_RENDER_LOOP"] = "basic"
            if not scale:
                env.pop("QT_QUICK_BACKEND", None)
                env.pop("QT_SCALE_FACTOR", None)
            envs[case, scale] = env
    with (directory / "samples.jsonl").open("w") as out, (
        directory / "attempts.jsonl"
    ).open("w") as history:

        def batch(group, name, trace=False, warm=False):
            for attempt in range(1, 4):
                rows = []
                evidence = dict(batch=name, attempt=attempt, rows=rows)
                try:
                    if mode != "smoke":
                        before = counters()
                        time.sleep(0.5)
                        evidence["idle"] = idle(before)
                        require(evidence["idle"] >= 0.75, "busy before round")
                    for i, job in enumerate(group):
                        env = envs[job["case"], job["scale"]].copy()
                        if trace:
                            env["WAYLAND_DEBUG"] = "client"
                        log = directory / f"{name}-{attempt}-{i}.log"
                        row = runner(job, env, log)
                        rows.append(row)
                        validator(row, PREFIX)
                        if trace:
                            check_trace(log.read_text(), row["steps"])
                except (
                    RuntimeError,
                    ValueError,
                    TimeoutError,
                    subprocess.TimeoutExpired,
                    KeyError,
                ) as exc:
                    evidence["error"] = str(exc)
                    print(name, attempt, exc, flush=True)
                    if attempt == 3:
                        raise
                else:
                    if not (trace or warm):
                        for row in rows:
                            print(json.dumps(row), file=out, flush=True)
                    return
                finally:
                    print(json.dumps(evidence), file=history, flush=True)

        if mode == "preflight":
            for i, group in enumerate(groups):
                batch(group, f"trace-{i}", trace=True)
        for i, group in enumerate(groups):
            if group[0]["workload"] == "input" and group[0]["round"] == 0:
                batch(group[:1], f"warm-{i}", warm=True)
            print(f"Round {i+1}/{len(groups)}", flush=True)
            batch(group, f"round-{i}")


def main():
    parser = argparse.ArgumentParser()
    action = parser.add_mutually_exclusive_group(required=True)
    for name in ("smoke", "preflight", "desktop"):
        action.add_argument("--" + name, dest="mode", action="store_const", const=name)
    action.add_argument("--report", type=Path)
    args = parser.parse_args()
    if args.report:
        report(args.report)
        return
    mode = args.mode
    directory = BASE / datetime.now().strftime("presentation-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    metadata(directory, BUILD, mode == "smoke", mode != "smoke", False)
    session = dict(
        mode=mode, prefix=str(PREFIX), affinity=sorted(os.sched_getaffinity(0))
    )
    if mode != "smoke":
        session.update(hardware())
    (directory / "session.json").write_text(json.dumps(session, indent=2))
    groups = schedule(mode)
    (directory / "schedule.json").write_text(json.dumps(groups, indent=2))
    collect(directory, mode, groups)
    if mode != "smoke":
        require(hardware()["output"] == session["output"], "output changed")
    report(directory)


if __name__ == "__main__":
    main()
