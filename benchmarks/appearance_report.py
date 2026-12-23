# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Paired contrasts and bootstrap intervals within each appearance pass."""

import json
from itertools import zip_longest

import numpy as np
from appearance import CASES, CHANGES, FIXTURES, PLATFORMS, order, validate
from report import summarize


def schedule(rounds):
    for run in (1, 2):
        for platform in PLATFORMS:
            for index in range(-1, rounds):
                for position, (name, change) in enumerate(order(run, index)):
                    yield run, platform, index, position, name, change


def read(rows, rounds):
    fields = ("run", "platform", "round", "position", "fixture", "change")
    samples = {}
    runtimes = {}
    for expected, row in zip_longest(schedule(rounds), rows):
        if row is None or tuple(row[k] for k in fields) != expected:
            raise ValueError(f"Incomplete or misordered matrix at {expected}")
        run, platform, index, _, name, change = expected
        validate(row, name, change, platform)
        runtime = (row["backend"], row["scale"], row["hz"])
        if runtimes.setdefault(platform, runtime) != runtime:
            raise ValueError(f"Mixed display settings on {platform}")
        if not 0 <= row["reload_us"] <= row["propagation_us"]:
            raise ValueError("Invalid cumulative timing")
        if index >= 0:
            samples.setdefault((platform, run, name, change), []).append(row)
    return samples


def effects(unchanged, palette, shape, combined):
    return {
        "palette_delta": palette - unchanged,
        "shape_delta": shape - unchanged,
        "combined_delta": combined - unchanged,
        "interaction": combined - palette - shape + unchanged,
    }


def distribution(column, draws):
    n, median, p95, _, maximum, sd = summarize(column.tolist())
    interval = np.percentile(np.median(column[draws], axis=1), [2.5, 97.5])
    return {
        "n": n,
        "median": median,
        "p95": p95,
        "maximum": maximum,
        "sd": sd,
        "median_ci95": interval.tolist(),
    }


def analyze(samples, rounds):
    # Every column shares the same sampled round indices, including all contrasts.
    draws = np.random.default_rng(20261223).integers(rounds, size=(10000, rounds))
    result = {}
    for platform in PLATFORMS:
        for run in (1, 2):
            block = result[f"{platform}-{run}"] = {}
            for name in FIXTURES:
                fixture = block[name] = {}
                for metric in (
                    "reload_us",
                    "propagation_us",
                    "pss_kib",
                    "rss_kib",
                    "private_kib",
                ):
                    columns = {
                        change: np.array(
                            [
                                row[metric]
                                for row in samples[platform, run, name, change]
                            ]
                        )
                        for change in CHANGES
                    }
                    if metric.endswith("_us"):
                        columns.update(effects(**columns))
                    fixture[metric] = {
                        key: distribution(values, draws)
                        for key, values in columns.items()
                    }
    return result


def report(directory):
    smoke = json.loads((directory / "metadata.json").read_text())["smoke"]
    rounds = 1 if smoke else len(CASES)
    with (directory / "appearance.jsonl").open() as data:
        samples = read(map(json.loads, data), rounds)
    results = analyze(samples, rounds)
    (directory / "report.json").write_text(
        json.dumps(results, indent=2, allow_nan=False) + "\n"
    )
    lines = ["# Appearance timings (µs)" + (" — smoke only" if smoke else "")]
    for block, fixtures in results.items():
        lines.extend(
            [
                "",
                f"## {block}",
                "",
                "| Fixture | Change | Reload median [95% CI] | Through swap median [95% CI] |",
                "|---|---|---:|---:|",
            ]
        )
        for name, fixture in fixtures.items():
            for change in fixture["reload_us"]:
                cells = [name, change]
                for metric in ("reload_us", "propagation_us"):
                    stats = fixture[metric][change]
                    low, high = stats["median_ci95"]
                    cells.append(f"{stats['median']:g} [{low:g}, {high:g}]")
                lines.append("| " + " | ".join(cells) + " |")
    (directory / "report.md").write_text("\n".join(lines) + "\n")
