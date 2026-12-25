# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Compare Widgets Input → Feedback across two staged HoloNight installs."""

import argparse
import json
import math
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from statistics import median

from desktop import collect, environment
from desktop_report import validate_plugins
from probe import BASE
from report import summarize


def schedule(smoke):
    cells = [
        (build, path) for build in ("before", "after") for path in ("direct", "dismiss")
    ]
    for run in range(1 if smoke else 2):
        for index in range(1 if smoke else 4):
            order = cells[index:] + cells[:index]
            for build, path in reversed(order) if run else order:
                yield dict(
                    run=run + 1,
                    round=index,
                    build=build,
                    scenario=path,
                    app="widgets",
                    case="C",
                    count=2 if smoke else 50,
                )


def timings(row):
    cycle = {"direct": [], "dismiss": ["menu", "dismiss"]}[row["scenario"]]
    cycle += ["tab-3", "tab-0"]
    if [a["action"] for a in row["actions"]] != cycle * row["count"]:
        raise ValueError("Unexpected Widgets action sequence")
    result = {}
    for key in ("ms", "cpu_ms"):
        values = [a[key] for a in row["actions"] if a["action"] == "tab-3"]
        if not all(math.isfinite(v) and v >= 0 for v in values):
            raise ValueError("Invalid Feedback timing")
        _, result[key], result["p95_" + key], *_ = summarize(values)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("--smoke", action="store_true", help="offscreen at 1.25x")
    args = parser.parse_args()
    directory = BASE / datetime.now().strftime("dismissal-%Y%m%d-%H%M%S-%f")
    directory.mkdir(mode=0o700)
    print(directory, flush=True)
    base = environment(directory, "C", 1.25 if args.smoke else None)
    display = None
    groups = defaultdict(list)
    with (directory / "samples.jsonl").open("x") as output:
        for job in schedule(args.smoke):
            lib = getattr(args, job["build"]).resolve() / "lib"
            env = dict(
                base,
                LD_LIBRARY_PATH=str(lib),
                QT_PLUGIN_PATH=str(lib / "qt6/plugins"),
                QML_IMPORT_PATH=str(lib / "qt6/qml"),
            )
            row = collect(job, env, lib)
            validate_plugins(row["plugins"], lib, "widgets", "C")
            current = {
                k: row[k]
                for k in (
                    "platform",
                    "screen",
                    "hz",
                    "dpr",
                    "width",
                    "height",
                    "renderer",
                )
            }
            if (
                row["style"].lower() != "holonight"
                or current["platform"] != env["QT_QPA_PLATFORM"]
            ):
                raise ValueError("Unexpected style or platform")
            if args.smoke and current["dpr"] != 1.25:
                raise ValueError("Expected fractional scale")
            if display is not None and current != display:
                raise ValueError(f"Display changed from {display} to {current}")
            display = current
            row["feedback"] = timings(row)
            print(json.dumps(row), file=output, flush=True)
            groups[job["run"], job["build"], job["scenario"]].append(row["feedback"])
    for group, rows in sorted(groups.items()):
        print(*group, {key: median(r[key] for r in rows) for key in rows[0]})


if __name__ == "__main__":
    main()
