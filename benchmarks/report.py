# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Summarize process-level and frame-level distributions without mixing backends."""

import json
import math
import statistics
from collections import defaultdict

from probe import (
    BASE,
    DISCOVERY_CASES,
    DISCOVERY_PAIRS,
    PLATFORM_CASES,
    SPLIT_CASES,
    SPLIT_PAIRS,
)


def summarize(values):
    ordered = sorted(values)

    def percentile(p):
        return ordered[math.ceil(len(values) * p / 100) - 1]

    return [
        len(values),
        statistics.median(values),
        percentile(95),
        percentile(99) if len(values) >= 100 else None,
        max(values),
        statistics.pstdev(values),
    ]


PAIRS = [
    ("core", "none"),
    ("linked", "core"),
    ("engine", "linked"),
    ("productionFusion", "linked"),
    ("productionAuto", "productionExplicit"),
]


def read(path):
    meta = json.loads((path / "metadata.json").read_text())
    metrics = defaultdict(list)
    rounds = defaultdict(dict)
    for line in (path / "samples.jsonl").read_text().splitlines():
        row = json.loads(line)
        if row["key"].startswith(
            ("platform/", "platform-split/", "platform-discovery/")
        ):
            group, case = row["key"].rsplit("/", 1)
            cases = rounds[group, row["iteration"]]
            if case in cases:
                raise ValueError(f"Duplicate platform sample {case}")
            cases[case] = row
        for name, value in row.items():
            if name in ("iteration", "backend", "hz", "scale"):
                continue
            if name in ("frame_us", "step_us"):
                metrics[row["key"], "initial_action_" + name].append(value[0])
                metrics[row["key"], "warm_action_" + name].extend(value[1:])
                if row["key"].startswith("surfaces/"):
                    metrics[row["key"], "first_traversal_" + name].extend(value[:60])
                    if len(value) > 60:
                        metrics[row["key"], "repeat_traversal_" + name].extend(
                            value[60:]
                        )
                values = value
            elif isinstance(value, (int, float)):
                values = [value]
            else:
                continue
            metrics[row["key"], name].extend(values)
            if row["key"].startswith(("platform-split/", "platform-discovery/")) or (
                row["key"].startswith(("startup/", "platform/"))
                and name.endswith("_us")
            ):
                phase = "initial_process_" if row["iteration"] == 0 else "repeat_"
                metrics[row["key"], phase + name].extend(values)
        if "platform" in row:
            meta.update({k: row[k] for k in ["platform", "hz", "scale"]})
        if "backend" in row:
            meta["backend"] = row["backend"]
    for (group, iteration), cases in rounds.items():
        workload, kind, _ = group.split("/")
        expected, pairs = {
            "platform": (PLATFORM_CASES, PAIRS),
            "platform-split": (SPLIT_CASES, SPLIT_PAIRS),
            "platform-discovery": (DISCOVERY_CASES, DISCOVERY_PAIRS),
        }[workload]
        missing = expected.keys() - cases.keys()
        if missing:
            raise ValueError(
                f"Incomplete {group} round {iteration}, missing {sorted(missing)}"
            )
        timings = ["app_us"]
        if kind in ("quick", "hybrid", "late"):
            timings.append("first_frame_us")
        if workload != "platform":
            timings.extend(["private_kib", "pss_kib"])
            if "first_frame_us" in timings:
                timings.extend(["engine_us", "compile_us", "create_us"])
            if kind == "late":
                timings.extend(["load_us", "late_us"])
        for left, right in pairs:
            key = f"{group}/{left}-{right}"
            for name in timings:
                delta = cases[left][name] - cases[right][name]
                metrics[key, name].append(delta)
                phase = "initial_process_" if iteration == 0 else "repeat_"
                metrics[key, phase + name].append(delta)
    if not metrics:
        raise ValueError(f"No samples in {path}")
    return meta, {key: summarize(values) for key, values in metrics.items()}


def fmt(value):
    return "—" if value is None else f"{value:.5g}"


def generate(paths, compare):
    if not paths:
        paths = sorted(
            p.parent for p in BASE.glob("*/samples.jsonl") if p.stat().st_size
        )[-2 if compare else -1 :]
    if len(paths) != (2 if compare else 1):
        raise ValueError("Supply two runs for compare or one for report")
    paths = [p if p.is_dir() else BASE / p for p in paths]
    meta, stats = read(paths[-1])
    lines = [
        "# HoloNight local profile",
        "",
        f"Run {paths[-1].name}",
        "",
        "```json",
        json.dumps(meta, indent=2),
        "```",
        "",
    ]
    if compare:
        previous, baseline = read(paths[0])
        for k in ["desktop", "smoke", "platform", "backend", "scale", "hz"]:
            if previous.get(k) != meta.get(k):
                raise ValueError(f"Incompatible {k}")
        lines.extend(
            [
                f"Baseline {paths[0].name} at {previous['revision']}",
                "",
                "| Workload | Metric | Baseline median | Current median | Change |",
                "|---|---|---:|---:|---:|",
            ]
        )
        common = sorted(stats.keys() & baseline.keys())
        if not common:
            raise ValueError("No matching workloads")
        for key in common:
            old, new = baseline[key][1], stats[key][1]
            delta = 100 * (new - old) / old if old > 0 else None
            change = f"{delta:+.2f}%" if delta is not None else "—"
            if delta and delta > 10 and key[1].endswith(("_us", "_ms")):
                change += " investigate"
            lines.append(
                f"| {key[0]} | {key[1]} | {fmt(old)} | {fmt(new)} | {change} |"
            )
        name = f"compare-{paths[0].name}.md"
    else:
        lines.extend(
            [
                "| Workload | Metric | n | Median | p95 | p99 | Max | σ |",
                "|---|---|---:|---:|---:|---:|---:|---:|",
            ]
        )
        for (workload, metric), values in sorted(stats.items()):
            lines.append(
                f"| {workload} | {metric} | " + " | ".join(map(fmt, values)) + " |"
            )
        for item in sorted(paths[-1].glob("*-files.json")):
            lines.extend(["", "File operations", "```", item.read_text(), "```"])
        for log in sorted(paths[-1].glob("trace-*/counts.txt")):
            lines.extend(["", "```", log.read_text(), "```"])
        name = "report.md"
    destination = paths[-1] / name
    destination.write_text("\n".join(lines) + "\n")
    print(destination)
