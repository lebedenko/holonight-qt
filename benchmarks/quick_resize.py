# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P4.8 incremental window and content resizing."""

import argparse
import json
import math
import os
import subprocess
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from statistics import median

from desktop import collect, environment, plugins, receive
from desktop_report import validate_plugins
from probe import BASE, BUILD, PREFIX

PAGES = dict(input="quick", text="quick", surfaces="gallery", settings="gallery")
FIXTURES = ("anchors", "standard", "forms", "settings")


def schedule(smoke):
    for app, pages, cases in (("installed", PAGES, "ABC"), ("fixture", FIXTURES, "BC")):
        for run in range(1 if smoke else 2):
            for page in pages:
                for index in range(1 if smoke else 6):
                    offset = index % len(cases)
                    order = cases[offset:] + cases[:offset]
                    for case in order[::-1] if run else order:
                        yield dict(
                            app=PAGES[page] if app == "installed" else app,
                            page=page,
                            case=case,
                            run=run + 1,
                            round=index + 1,
                        )


def metrics(row, smoke):
    case = row["case"]
    validate_plugins(row["plugins"], PREFIX, row["app"], case)
    if (
        row["style"] != ("Holonight" if case == "C" else "Fusion")
        or row["platform"] != ("offscreen" if smoke else "wayland")
        or row["renderer"] != "software"
        or row["hz"] != 60
        or row["dpr"] != 1
    ):
        raise ValueError("Unexpected integration or display")
    steps = row["steps"]
    result = {k: row[k] for k in ("cpu_ms", "elapsed_ms")}
    if len(steps) != 120 or not all(
        math.isfinite(v) and v > 0 for v in result.values()
    ):
        raise ValueError("Invalid resize totals")
    for i, step in enumerate(steps, 1):
        d = 20 - abs(20 - i % 40)
        size = (
            (760 - 20 * d, 600)
            if row["app"] == "fixture"
            else (1000 - 10 * d, 660 - 4 * d)
        )
        if (step["width"], step["height"]) != size:
            raise ValueError("Wrong trajectory")
        if not 0 < step["call"] <= step["latency"] <= step["interval"] < math.inf:
            raise ValueError("Invalid resize timing")
    if not math.isclose(sum(s["interval"] for s in steps), row["elapsed_ms"]):
        raise ValueError("Inconsistent elapsed time")
    for direction in ("all", "shrink", "grow"):
        group = [
            s
            for i, s in enumerate(steps)
            if direction == "all" or (i % 40 < 20) == (direction == "shrink")
        ]
        for key in ("call", "latency", "interval"):
            values = sorted(s[key] for s in group)
            result[f"{direction}_{key}_median"] = median(values)
            result[f"{direction}_{key}_p95"] = values[math.ceil(0.95 * len(values)) - 1]
        for periods in (1, 2):
            result[f"{direction}_over_{periods}"] = sum(
                step["interval"] > periods * 1000 / row["hz"] for step in group
            )
    return result


def sample(job, env, directory):
    if job["app"] != "fixture":
        return collect(
            dict(job, scenario="quick-resize-" + job["page"], count=120), env
        )
    path = directory / (job["page"] + ".qml")
    source = Path(__file__).with_name("QuickResize.qml").read_text()
    path.write_text(
        source.replace('workload: "settings"', f'workload: "{job["page"]}"')
    )
    command = [BUILD / "benchmarks/profile_quick", "quick-resize", path]
    with subprocess.Popen(
        command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as proc:
        try:
            row = receive(proc, 60)
            row["plugins"] = plugins(Path(f"/proc/{proc.pid}"))
            proc.communicate(b"+", timeout=5)
            if proc.returncode:
                raise RuntimeError("Fixture teardown failed")
            return job | row
        finally:
            if proc.poll() is None:
                proc.kill()


def main():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--smoke", action="store_true")
    mode.add_argument("--desktop", action="store_true")
    parser.add_argument(
        "--diagnostics", action="store_true", help="separate counter and capture pass"
    )
    args = parser.parse_args()
    if args.desktop and len(os.sched_getaffinity(0)) != 1:
        parser.error("Pin the desktop run to one CPU with taskset")
    directory = BASE / datetime.now().strftime("quick-resize-%Y%m%d-%H%M%S")
    directory.mkdir(parents=True)
    (directory / "session.json").write_text(
        json.dumps(
            dict(
                smoke=args.smoke,
                diagnostics=args.diagnostics,
                cpus=sorted(os.sched_getaffinity(0)),
                wayland_display=os.getenv("WAYLAND_DISPLAY") if args.desktop else None,
            ),
            indent=2,
        )
    )
    print(directory, flush=True)
    environments = {}
    for case in "ABC":
        config = directory / case
        config.mkdir()
        env = environment(config, case, 1 if args.smoke else None)
        env.update(
            QT_QUICK_BACKEND="software",
            QSG_RENDER_LOOP="basic",
            QT_SCALE_FACTOR="1",
            XDG_CURRENT_DESKTOP="generic",
        )
        env.pop("RESIZE_DIAGNOSTICS", None)
        env.pop("RESIZE_CAPTURE", None)
        environments[case] = env
    if args.diagnostics:
        with (directory / "diagnostics.jsonl").open("w") as out:
            for job in schedule(True):
                prefix = directory / "-".join(
                    [job["app"], job["page"], job["case"], ""]
                )
                env = dict(
                    environments[job["case"]],
                    RESIZE_DIAGNOSTICS="1",
                    RESIZE_CAPTURE=str(prefix),
                )
                row = sample(job, env, directory)
                metrics(row, args.smoke)
                print(json.dumps(job | row["diagnostics"]), file=out, flush=True)
        return
    groups = defaultdict(list)
    screen = None
    with (directory / "raw.jsonl").open("w") as out:
        for job in schedule(args.smoke):
            row = sample(job, environments[job["case"]], directory)
            if screen is not None and row["screen"] != screen:
                raise ValueError("Output changed")
            screen = row["screen"]
            key = "/".join(str(job[k]) for k in ("app", "page", "case", "run"))
            groups[key].append(metrics(row, args.smoke))
            print(json.dumps(row), file=out, flush=True)
    summary = {
        key: {k: median(r[k] for r in rows) for k in rows[0]}
        for key, rows in groups.items()
    }
    (directory / "summary.json").write_text(json.dumps(summary, indent=2))


if __name__ == "__main__":
    main()
