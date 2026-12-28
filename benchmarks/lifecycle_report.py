# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Process-level estimates before matched comparisons."""

import json
from collections import defaultdict
from itertools import combinations
from statistics import median

import numpy as np

from idle_report import paired


def slope(points):
    return median(
        100 * (b["private_kib"] - a["private_kib"]) / (b["cycle"] - a["cycle"])
        for a, b in combinations(points, 2)
    )


def analyze(row):
    points = {p["cycle"]: p for p in row["points"] if not p["idle"]}
    end = row["count"]
    last = row["points"][-1]
    metrics = dict(
        start_ms=row["first"] - row["launch"],
        retained=last["private_kib"] - points[0]["private_kib"],
        recovery=points[end]["private_kib"] - last["private_kib"],
        peak=max(p["private_kib"] for p in row["points"]) - points[0]["private_kib"],
    )
    flags = []
    for a, b in ((0, 5), (5, 50), (50, 250), (100, 250), (250, 1000)):
        if b > end:
            continue
        sample = [p for n, p in points.items() if a <= n <= b]
        metrics[f"slope_{a}_{b}"] = slope(sample)
        for key in (
            "private_kib",
            "objects",
            "windows",
            "hidden",
            "threads",
            "descriptors",
            "watches",
            "inotify",
        ):
            delta = points[b][key] - points[a][key]
            metrics[f"{key}_{a}_{b}"] = delta
            if a >= 50 and key != "private_kib" and delta > 0:
                flags.append(key)
        if a >= 50 and (
            metrics[f"slope_{a}_{b}"] >= 256 or metrics[f"private_kib_{a}_{b}"] >= 1024
        ):
            flags.append("memory")
    for i, action in enumerate(row["steps"][0]):
        label = str(i) + "_" + action["action"]
        for clock in ("ms", "cpu_ms"):
            times = [step[i][clock] for step in row["steps"]]
            metrics[label + "_first_" + clock] = times[0]
            for name, part in (("early", times[:50]), ("late", times[-50:])):
                for stat, val in zip(("median", "p95"), np.percentile(part, [50, 95])):
                    metrics[f"{label}_{stat}_{clock}_{name}"] = float(val)
    return dict(
        metrics=metrics,
        flags=sorted(set(flags)),
        trajectory=[p["private_kib"] for p in row["points"]],
    )


def regenerate(directory):
    from lifecycle import validate, schedule
    from desktop_report import validate_plugins

    meta = json.loads((directory / "metadata.json").read_text())
    rows = [
        json.loads(line) for line in (directory / "raw.jsonl").read_text().splitlines()
    ]
    comparison = meta["mode"] == "original"
    groups = schedule(comparison)
    if meta["mode"] in ("smoke", "preflight"):
        groups = groups[:1]
    if meta["schedule"] != [list(g) for g in groups]:
        raise ValueError("Invalid schedule")
    expected = [
        (app, p, i, c, integration or c)
        for app in meta["apps"]
        for integration in ("ABC" if comparison else [None])
        for p, i, order in meta["schedule"]
        for c in order
    ]
    if [
        (r["app"], r["pass_id"], r["round"], r["case"], r["integration"]) for r in rows
    ] != expected:
        raise ValueError("Incomplete schedule")
    processes = []
    groups = defaultdict(list)
    pairs = defaultdict(dict)
    extend = set()
    for row in rows:
        if row["count"] != meta["count"]:
            raise ValueError("Unexpected cycle count")
        validate(row)
        if "prefixes" in meta:
            validate_plugins(
                row["plugins"],
                meta["prefixes"][row["case"] if comparison else "C"],
                row["app"],
                row["integration"],
            )
        result = analyze(row)
        app = row["app"]
        if result["flags"]:
            extend.add(app)
        processes.append(
            {k: row[k] for k in ("app", "pass_id", "round", "case", "integration")}
            | result
        )
        key = f'{app}/{row["pass_id"]}'
        if comparison:
            key += "/" + row["integration"]
        groups[key + "/" + row["case"]].append(result["metrics"])
        pairs[key, row["round"]][row["case"]] = result["metrics"]
    summary = {}
    for key, items in groups.items():
        summary[key] = {k: median(v[k] for v in items) for k in items[0]}
    differences = defaultdict(list)
    for (key, _), cases in pairs.items():
        for left, right in (["OC"] if comparison else ["BA", "CB", "CA"]):
            differences[key + "/" + left + "-" + right].append(
                (cases[left], cases[right])
            )
    contrasts = {}
    for key, items in differences.items():
        contrasts[key] = {
            k: (
                paired([(l[k], r[k]) for l, r in items])
                if comparison
                else median(l[k] - r[k] for l, r in items)
            )
            for k in items[0][0]
        }
    slowdowns = []
    if not comparison and meta["count"] >= 250:
        for app in meta["apps"]:
            for case in "ABC":
                passes = [summary[f"{app}/{p}/{case}"] for p in (1, 2)]
                for metric in passes[0]:
                    if not metric.endswith("_early"):
                        continue
                    name = metric.removesuffix("_early")
                    if all(
                        m[metric] > 0 and m[name + "_late"] > 1.1 * m[metric]
                        for m in passes
                    ):
                        slowdowns.append([app, case, name])
                        extend.add(app)
    report = dict(
        slowdowns=slowdowns,
        processes=processes,
        medians=summary,
        contrasts=contrasts,
        extend=sorted(extend),
    )
    (directory / "summary.json").write_text(json.dumps(report, indent=2) + "\n")
    return report
