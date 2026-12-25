# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Replay complete W1 rounds without access to the staged installations."""

import json
import math
from collections import defaultdict

from desktop_report import APPS, CASES, difference, distribution, sequence
from footprint_report import origins, validate_inventory

CONDITIONS = ("cold", "warm")


def schedule(smoke, builds, widgets_only=False):
    matched = len(builds) == 2
    cases = ["C"] if matched else list(CASES)
    for turn in range(1 if smoke else 2):
        for index in range(-1, 1 if smoke else 20):
            shift = index % len(cases)
            order = cases[shift:] + cases[:shift]
            for app in ("widgets",) if widgets_only else APPS:
                for cache in CONDITIONS:
                    if index == -1 and cache == "cold":
                        continue
                    for case in reversed(order) if turn else order:
                        for build in builds[::-1] if (index + turn) % 2 else builds:
                            yield dict(app=app, case=case, cache=cache, build=build,
                                       turn=turn + 1, index=index, scenario="W1", count=1)


def sample(meta, row, displays):
    app, case, build = row["app"], row["case"], row["build"]
    origins(row["plugins"], meta["prefixes"][build], app, case, meta["files"][build],
            split=meta.get("split_candidate", False) and build == "candidate")
    if row["style"].lower() != ("holonight" if case == "C" else "fusion"):
        raise ValueError("Wrong style")
    native = meta["platform"] == "wayland"
    if (row["platform"] != meta["platform"] or row["dpr"] != meta["scale"]
            or row["initialDpr"] != row["dpr"] or row["initialScreen"] != row["screen"]
            or not all(math.isfinite(row[k]) and row[k] > 0 for k in ("width", "height", "hz", "dpr"))):
        raise ValueError("Wrong or changing display")
    if native and (row["screen"] != meta["output"]["name"]
                   or not math.isclose(row["hz"], meta["output"]["refresh"], abs_tol=.05)
                   or (app != "widgets" and "GTX 1660 SUPER" not in row["renderer"])):
        raise ValueError("Unexpected output or renderer")
    key = app, case
    display = tuple(row[k] for k in ("renderer", "screen", "hz", "width", "height"))
    if key in displays and displays[key] != display:
        raise ValueError("Inconsistent renderer or geometry")
    if [a["action"] for a in row["actions"]] != sequence(app, "W1", 1):
        raise ValueError("Missing interaction")
    result = dict(usable_ms=row["end"] - row["launch"], first_ms=row["first"] - row["launch"],
                  interaction_ms=row["actions"][0]["ms"], cpu_ms=row["process_cpu_ms"],
                  private_kib=row["private_kib"], pss_kib=row["pss_kib"])
    if (not row["launch"] < row["first"] <= row["start"] < row["end"]
            or result["interaction_ms"] > row["end"] - row["start"]
            or not all(math.isfinite(v) and v > 0 for v in result.values())):
        raise ValueError("Invalid W1 accounting")
    displays[key] = display
    return result


def regenerate(directory):
    meta = json.loads((directory / "metadata.json").read_text())
    validate_inventory(meta["files"], meta["changed"])
    if set(meta["prefixes"]) != set(meta["files"]):
        raise ValueError("Missing build inventory")
    if not meta.get("complete"):
        raise ValueError("Unfinished measurement")
    jobs = list(schedule(meta["smoke"], list(meta["prefixes"]), meta.get("widgets_only", False)))
    rows = [json.loads(line) for line in (directory / "samples.jsonl").read_text().splitlines()]
    groups = defaultdict(lambda: defaultdict(list))
    displays = {}
    for job, row in zip(jobs, rows, strict=True):
        if any(row[k] != v for k, v in job.items()):
            raise ValueError("Unexpected sample order")
        values = sample(meta, row, displays)
        if job["index"] >= 0:
            group = (job["turn"], job["app"], job["cache"])
            name = job["case"] if job["build"] == "reference" else job["build"]
            groups[group][name].append(values)

    report = {}
    for group, runs in groups.items():
        summary = report["/".join(map(str, group))] = {}
        columns = {name: {k: [r[k] for r in rows] for k in rows[0]} for name, rows in runs.items()}
        for name, metrics in columns.items():
            summary[name] = {k: distribution(v) for k, v in metrics.items()}
        pairs = [("B", "A"), ("C", "B"), ("C", "A")] if "A" in runs else [("candidate", "baseline")]
        for left, right in pairs:
            summary[left + "-" + right] = {
                k: difference(v, columns[right][k]) for k, v in columns[left].items()
            }
    (directory / "report.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    return report
