# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Measure standard Widgets message boxes in the staged demo."""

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


def schedule(smoke):
    for run in range(1 if smoke else 2):
        for index in range(1 if smoke else 3):
            order = "ABC"[index:] + "ABC"[:index]
            for case in order[::-1] if run else order:
                yield dict(
                    run=run + 1,
                    round=index,
                    case=case,
                    scenario="modal",
                    app="widgets",
                    count=WARMUPS + (2 if smoke else 20),
                )


def timings(row):
    actions = row["actions"]
    if [a["action"] for a in actions] != ["tab-3"] + PHASES * row["count"]:
        raise ValueError("Incomplete modal sequence")
    result = {}
    for index, phase in enumerate(PHASES):
        samples = actions[1 + index :: len(PHASES)]
        for key in ("ms", "cpu_ms"):
            values = [a[key] for a in samples]
            if not all(math.isfinite(v) and v >= 0 for v in values):
                raise ValueError(f"Invalid {phase} {key}")
            name = f"{phase}_{key}"
            _, result[name], result["p95_" + name], *_ = summarize(values[WARMUPS:])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--smoke", action="store_true", help="offscreen at 1.25x")
    args = parser.parse_args()
    directory = BASE / datetime.now().strftime("modal-%Y%m%d-%H%M%S-%f")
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
        for job in schedule(args.smoke):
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
            row["modal"] = timings(row)
            print(json.dumps(row), file=output, flush=True)
            groups[job["run"], case].append(row["modal"])
    for group, rows in sorted(groups.items()):
        print(*group, {key: median(r[key] for r in rows) for key in rows[0]})


if __name__ == "__main__":
    main()
