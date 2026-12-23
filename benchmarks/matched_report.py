# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Per-pass distributions and repeated threshold crossings."""

import json
from collections import defaultdict

from matched import CASES, QUICK, VARIANTS, ordered
from report import summarize

PAIRS = (("prodB", "prodA"), ("trial", "prodA"), ("trial", "prodB"))


def metrics(kind):
    yield from ("app_us", "private_kib", "pss_kib", "watches")
    if kind in QUICK:
        yield from ("engine_us", "compile_us", "create_us", "first_frame_us")
    if kind == "late":
        yield from ("load_us", "late_us")


def distributions(rows, rounds):
    groups = defaultdict(list)
    environments = {}
    for i in range(rounds):
        for kind, selection, layout, variant in ordered(i):
            row = next(rows, None)
            case = [kind, selection, layout]
            if not row or (row["case"], row["variant"], row["iteration"]) != (
                case,
                variant,
                i,
            ):
                raise ValueError(f"Missing or out-of-order sample {case} {variant} {i}")
            environment = (
                row["platform"],
                row["qt"],
                row.get("backend"),
                row["qt_paths"],
            )
            if environments.setdefault(tuple(case), environment) != environment:
                raise ValueError(f"Mixed backends or Qt mappings for {case}")
            for metric in metrics(kind):
                groups[(*case, metric, variant)].append(row[metric])
    if next(rows, None) is not None:
        raise ValueError("Extra samples")
    for case in CASES:
        for metric in metrics(case[0]):
            key = (*case, metric)
            for a, b in PAIRS:
                groups[(*key, a + "-" + b)] = [
                    x - y
                    for x, y in zip(groups[(*key, a)], groups[(*key, b)], strict=True)
                ]
    for key, values in sorted(groups.items()):
        yield key, [values[0], *(summarize(values[1:]) if rounds > 1 else [])]


def report(directory):
    meta = json.loads((directory / "metadata.json").read_text())
    medians = {}
    with (
        (directory / "samples.jsonl").open() as stream,
        (directory / "report.md").open("w") as out,
    ):
        print(
            "# Matched discovery on",
            "Wayland" if meta["desktop"] else "offscreen",
            file=out,
        )
        print(
            "\nPaired rows subtract within rounds. Statistics exclude the initial observation.\n",
            file=out,
        )
        print(
            "|Case / metric / variant|Initial|N|Median|p95|p99|Max|Population SD|",
            file=out,
        )
        print("|---|---:|---:|---:|---:|---:|---:|---:|", file=out)
        for key, stats in distributions(
            map(json.loads, stream), 1 if meta["smoke"] else 30
        ):
            if meta["smoke"]:
                stats.extend([None] * 6)
            print(
                "|"
                + "/".join(key)
                + "|"
                + "|".join("" if x is None else f"{x:.2f}" for x in stats)
                + "|",
                file=out,
            )
            if not meta["smoke"] and key[-1] in VARIANTS:
                medians[key] = stats[2]
    changes = {}
    for *case, variant in medians:
        if variant != "prodA" or case[-1] not in ("app_us", "first_frame_us"):
            continue
        for a, b in PAIRS:
            changes["/".join([*case, a + "-" + b])] = (
                100 * (medians[(*case, a)] - medians[(*case, b)]) / medians[(*case, b)]
            )
    (directory / "changes.json").write_text(json.dumps(changes, indent=2))
    return changes


def assess(first, second):
    if not first or first.keys() != second.keys():
        raise ValueError("Expected two complete passes")
    findings = {"inconclusive": [], "missed_gain": [], "regression": []}
    for key, x in first.items():
        kind, selection, _layout, metric, pair = key.split("/")
        if metric not in ("app_us", "first_frame_us"):
            continue
        y = second[key]
        if pair == "prodB-prodA":
            if min(x, y) > 10 or max(x, y) < -10:
                findings["inconclusive"].append(key)
        elif metric == "app_us" and selection == "Auto" and kind in ("quick", "hybrid"):
            if max(x, y) > -10:
                findings["missed_gain"].append(key)
        elif (
            metric == "first_frame_us"
            or selection != "Auto"
            or kind in ("gui", "widgets")
        ) and min(x, y) > 10:
            findings["regression"].append(key)
    return findings
