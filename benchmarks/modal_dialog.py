# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Measure Widgets message boxes and popups in the staged demo."""

import argparse
import json
import math
from collections import defaultdict
from datetime import datetime
from statistics import median

from desktop import collect, environment
from desktop_report import CASES, validate_plugins
from probe import BASE, PREFIX
from report import summarize

WARMUPS = 3
PHASES = ["setup", "paint", "dismiss"]


def schedule(smoke, popups=False):
    for run in range(1 if smoke else 2):
        for index in range(1 if smoke else 3):
            order = "ABC"[index:] + "ABC"[:index]
            for scenario in (("popup-menu", "popup-combo") if popups else ("modal",)):
                for case in order[::-1] if run else order:
                    yield dict(
                        run=run + 1,
                        round=index,
                        case=case,
                        scenario=scenario,
                        app="widgets",
                        count=WARMUPS + (2 if smoke else 20),
                    )


def timings(row):
    popups = row.get("scenario") in ("popup-menu", "popup-combo")
    phases = ["open", "down", "up", "dismiss", "restore"] if popups else PHASES
    prefix = [] if popups else ["tab-3"]
    actions = row["actions"]
    if (
        row["count"] <= WARMUPS
        or [a["action"] for a in actions] != prefix + phases * row["count"]
    ):
        raise ValueError("Incomplete dialog or popup sequence")
    result = {}
    for index, phase in enumerate(phases):
        samples = actions[len(prefix) + index :: len(phases)]
        for key in ("ms", "cpu_ms"):
            values = [a[key] for a in samples]
            if not all(math.isfinite(v) and v >= 0 for v in values):
                raise ValueError(f"Invalid {phase} {key}")
            name = f"{phase}_{key}"
            if popups:
                result["first_" + name] = values[0]
            _, result[name], result["p95_" + name], *_ = summarize(values[WARMUPS:])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="offscreen at 1.25x")
    parser.add_argument(
        "--popups", action="store_true", help="measure File and combo popups"
    )
    args = parser.parse_args()
    workload = "popup" if args.popups else "modal"
    directory = BASE / datetime.now().strftime(f"{workload}-%Y%m%d-%H%M%S-%f")
    directory.mkdir(mode=0o700)
    print(directory, flush=True)
    environments = {}
    for case in CASES:
        (directory / case).mkdir()
        environments[case] = environment(
            directory / case, case, 1.25 if args.smoke else None
        )
    display = None
    groups = defaultdict(list)
    with (directory / "samples.jsonl").open("x") as output:
        for job in schedule(args.smoke, args.popups):
            case = job["case"]
            env = environments[case]
            row = collect(job, env)
            validate_plugins(row["plugins"], PREFIX, "widgets", case)
            if row["style"].lower() != env["QT_STYLE_OVERRIDE"].lower():
                raise ValueError("Unexpected Widgets style")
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
            if current["platform"] != env["QT_QPA_PLATFORM"] or current["dpr"] != (
                1.25 if args.smoke else 1
            ):
                raise ValueError(f"Unexpected platform or scale: {current}")
            if display is not None and current != display:
                raise ValueError(f"Display changed from {display} to {current}")
            display = current
            row[workload] = timings(row)
            print(json.dumps(row), file=output, flush=True)
            group = (
                (job["run"], job["scenario"], case)
                if args.popups
                else (job["run"], case)
            )
            groups[group].append(row[workload])
    for group, rows in sorted(groups.items()):
        print(*group, {key: median(r[key] for r in rows) for key in rows[0]})


if __name__ == "__main__":
    main()
