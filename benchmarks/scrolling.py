# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Measure item interaction, incremental scrolling or resizing in the Widgets demo."""

import argparse
import json
import math
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from statistics import median

from desktop import collect, environment
from desktop_report import validate_plugins
from probe import BASE, PREFIX
from report import summarize


def schedule(smoke, resize=False, interaction=False):
    prefix = "interaction" if interaction else "scroll"
    scenarios = (
        ("resize-input", "resize-navigation")
        if resize
        else tuple(f"{prefix}-{view}" for view in ("list", "tree", "table"))
    )
    for run in range(1 if smoke else 2):
        for scenario in scenarios:
            for index in range(1 if smoke else 6):
                offset = index % 3
                order = "ABC"[offset:] + "ABC"[:offset]
                for case in order[::-1] if run else order:
                    yield dict(
                        run=run + 1,
                        round=index,
                        scenario=scenario,
                        app="widgets",
                        case=case,
                        count=40 if smoke and not resize else 120,
                    )


def comparison(smoke):
    for run in range(1, 2 if smoke else 3):
        for index in range(1 if smoke else 10):
            for case in "BC" if (run + index) % 2 else "CB":
                builds = ("before", "after")
                if (run + index + (case == "C")) % 2 == 0:
                    builds = builds[::-1]
                for build in builds:
                    yield dict(
                        run=run,
                        round=index,
                        case=case,
                        build=build,
                        app="widgets",
                        scenario="scroll-list",
                        count=40 if smoke else 400,
                    )


def resize_timings(row):
    depths = [*range(1, 21), *range(19, -1, -1)] * 3
    sizes = [[900 - 6 * depth, 680 - 4 * depth] for depth in depths]
    if (row["width"], row["height"]) != (900, 680) or row["sizes"] != sizes:
        raise ValueError("Unexpected resize geometry")
    return timings(row, resize=True)


def timings(row, resize=False):
    frames = row["frames"]
    expected = (["down"] * 20 + ["up"] * 20) * (row["count"] // 40)
    if resize:
        expected = (["shrink"] * 20 + ["grow"] * 20) * 3
    interaction = row.get("scenario", "").startswith("interaction-")
    if interaction:
        expected = ["down", "up", "click-next", "click-back"] * (row["count"] // 4)
    actions = [a["action"] for a in row["actions"]]
    if (
        actions != expected
        or len(actions) != row["count"]
        or len(frames) != row["count"] - 1
    ):
        raise ValueError("Incomplete action sequence or unexpected paint count")
    elapsed = row["end"] - row["start"]
    latency = [a["ms"] for a in row["actions"]] if resize or interaction else []
    values = [*frames, *latency, elapsed, row["cpu_ms"], row["hz"]]
    if not all(math.isfinite(v) and v > 0 for v in values):
        raise ValueError("Invalid timing measurement")
    _, middle, p95, *_ = summarize(frames)
    period = 1000 / row["hz"]
    result = dict(
        cpu_ms=row["cpu_ms"],
        elapsed_ms=elapsed,
        median_ms=middle,
        p95_ms=p95,
        over_one=sum(t > period for t in frames),
        over_two=sum(t > 2 * period for t in frames),
    )
    if latency:
        _, mid, tail, *_ = summarize(latency)
        result.update(latency_median_ms=mid, latency_p95_ms=tail)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="offscreen at 1.25x")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--resize", action="store_true", help="resize Input and Navigation"
    )
    mode.add_argument(
        "--interaction",
        action="store_true",
        help="select visible items by keyboard and pointer",
    )
    mode.add_argument(
        "--before",
        type=Path,
        help="compare list scrolling against this staged install root",
    )
    args = parser.parse_args()
    jobs = (
        comparison(args.smoke)
        if args.before
        else schedule(args.smoke, args.resize, args.interaction)
    )
    workload = (
        "resize" if args.resize else "interaction" if args.interaction else "scroll"
    )
    directory = BASE / datetime.now().strftime(f"{workload}-%Y%m%d-%H%M%S-%f")
    directory.mkdir(mode=0o700, parents=True)
    print(directory, flush=True)
    environments = {}
    for case in "ABC":
        path = directory / case
        path.mkdir()
        environments[case] = environment(path, case, 1.25 if args.smoke else None)
    display = None
    groups = defaultdict(list)
    with (directory / "samples.jsonl").open("x") as output:
        for job in jobs:
            case = job["case"]
            env = environments[case]
            prefix = PREFIX
            if job.get("build") == "before":
                prefix = args.before.resolve() / "lib"
                env = dict(
                    env,
                    LD_LIBRARY_PATH=str(prefix),
                    QT_PLUGIN_PATH=str(prefix / "qt6/plugins"),
                    QML_IMPORT_PATH=str(prefix / "qt6/qml"),
                )
            row = collect(job, env, prefix)
            validate_plugins(row["plugins"], prefix, "widgets", case)
            if args.smoke and row["dpr"] != 1.25:
                raise ValueError("Expected fractional scale")
            if (
                row["style"].lower() != env["QT_STYLE_OVERRIDE"].lower()
                or row["platform"] != env["QT_QPA_PLATFORM"]
            ):
                raise ValueError("Unexpected style or platform")
            current = [
                row[k] for k in ("screen", "hz", "dpr", "width", "height", "renderer")
            ]
            if display is not None and current != display:
                raise ValueError(f"Display changed from {display} to {current}")
            display = current
            row[workload] = resize_timings(row) if args.resize else timings(row)
            print(json.dumps(row), file=output, flush=True)
            groups[
                job["run"], job["scenario"], case, job.get("build", "current")
            ].append(row[workload])
    for group, rows in sorted(groups.items()):
        print(*group, {key: median(r[key] for r in rows) for key in rows[0]})
        if group[-1] == "before":
            after = groups[(*group[:3], "after")]
            changes = {
                key: median(
                    100 * (b[key] / a[key] - 1)
                    for a, b in zip(rows, after, strict=True)
                )
                for key in rows[0]
                if key.endswith("_ms")
            }
            print(*group[:3], "paired change (%)", changes)


if __name__ == "__main__":
    main()
