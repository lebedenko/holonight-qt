# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P4.9. Keep independent launches as the unit of inference."""

import json
import math
from collections import defaultdict
from itertools import pairwise

from desktop_report import difference, distribution, validate_plugins

APPS = {"widgets": (900, 740), "quick": (840, 700), "gallery": (1000, 760)}
FLAGS = ("vsync", "hw_clock", "hw_completion", "zero_copy")
MS = 1_000_000


def require(ok, message):
    if not ok:
        raise ValueError(message)


def schedule(mode):
    rounds = []
    full = mode == "desktop"
    for run in ([1, 2] if full else [1]):
        for scale in ([1, 1.5] if mode == "smoke" else [None]):
            for workload in [*APPS, "input"]:
                input_case = workload == "input"
                options = [8, 12, 16] if input_case else list("ABC")
                for index in range((12 if input_case else 6) if full else 1):
                    order = options[index % 3 :] + options[: index % 3]
                    rounds.append(
                        [
                            dict(
                                run=run,
                                scale=scale,
                                workload=workload,
                                round=index,
                                app="quick" if input_case else workload,
                                case="C" if input_case else option,
                                count=option if input_case else (160 if full else 40),
                                scenario=(
                                    "presentation-input"
                                    if input_case
                                    else "presentation-list"
                                ),
                            )
                            for option in (order[::-1] if run == 2 else order)
                        ]
                    )
    return rounds


def join(hi, lo):
    require(
        all(type(n) is int and 0 <= n < 2**32 for n in (hi, lo)), "invalid wire integer"
    )
    return (hi << 32) | lo


def timestamp(s):
    require(0 <= s["ns"] < 1000000000, "invalid nanoseconds")
    return join(s["seconds_hi"], s["seconds_lo"]) * 1000000000 + s["ns"]


def sequence(s):
    return join(s["seq_hi"], s["seq_lo"])


def intervals(frames):
    gaps, estimates, times = [], [], []
    for a, b in pairwise(frames):
        dt = timestamp(b) - timestamp(a)
        require(dt > 0, "out-of-order presentation")
        times.append(dt / MS)
        if sequence(a) and sequence(b):
            diff = sequence(b) - sequence(a)
            require(diff > 0, "non-increasing sequence")
            gaps.append(diff - 1)
        elif a["refresh"]:
            estimates.append(max(0, round(dt / a["refresh"]) - 1))
    return times, gaps, estimates


def validate(row, prefix):
    app, case, scale = row["app"], row["case"], row["scale"]
    hardware = scale is None
    diagnostic = row["workload"] == "input"
    validate_plugins(row["plugins"], prefix, app, case)
    require(
        row["style"].lower() == ("holonight" if case == "C" else "fusion"),
        "wrong style",
    )
    require((row["width"], row["height"]) == APPS[app], "initial geometry")
    require(
        row["platform"] == ("wayland" if hardware else "offscreen")
        and row["dpr"] == (scale or 1.5),
        "platform/scale",
    )
    if hardware:
        require(
            row["qt"] == "6.12.1"
            and row["screen"] == "DP-1"
            and abs(row["hz"] - 59.997) < 0.01,
            "unexpected display or Qt",
        )
        require(row["idle"] >= 0.75, "busy host")
    if app == "widgets":
        require(row["renderer"] == "raster", "expected raster")
    elif hardware:
        require(
            row["renderer"].startswith("NVIDIA GeForce GTX 1660 SUPER")
            and row["api"].startswith("OpenGL ES 3.2"),
            "renderer fallback",
        )
    else:
        require(row["renderer"] == "software", "software smoke required")
    steps = row["steps"]
    ids = [0, 1] if diagnostic else list(range(1, row["count"] + 1))
    require([s["id"] for s in steps] == ids, "missing, duplicate or unordered steps")
    previous = 0
    for s in steps:
        if hardware:
            require(
                s["surface"]
                and s["output"]
                and s["feedback"]
                and (s["surface"], s["output"])
                == (steps[0]["surface"], steps[0]["output"]),
                "surface/output changed",
            )
            require(
                type(s.get("discarded")) is bool and s["received"] >= s["request"],
                "missing feedback",
            )
            if not s["discarded"]:
                require(
                    timestamp(s) >= s["request"]
                    and (not s["refresh"] or abs(s["refresh"] - 16667500) < 10000),
                    "invalid timestamp/refresh",
                )
                sequence(s)
                require(s["flags"] >= 0, "flags")
            if not diagnostic:
                require(s["paced"] >= s["request"], "frame callback")
        if not s["id"]:
            continue
        require(
            previous < s["request"] <= s["visual"] and s["call"] >= 0,
            "invalid callback",
        )
        previous = max(s["visual"], s.get("paced", 0))
        d = 20 - abs(20 - s["id"] % 40)
        target = (1000 - 10 * d, 660 - 4 * d) if app == "gallery" else APPS[app]
        require((s["width"], s["height"]) == target, "invalid geometry")
        if diagnostic:
            require(
                s["page"] == "Text"
                and (
                    not hardware
                    or abs(s["request"] - steps[0]["visual"] - row["count"] * MS) <= MS
                ),
                "input offset or page",
            )
        elif app == "widgets":
            require(s["position"] == 4 * d, "widgets scroll")
        elif app == "quick":
            require(
                row["range"] > 0
                and math.isclose(
                    s["position"], row["origin"] + row["range"] * d / 20, abs_tol=0.01
                ),
                "quick scroll",
            )
    if hardware:
        intervals([s for s in steps if not s["discarded"]])


def metrics(row):
    steps = row["steps"]
    diagnostic = row["workload"] == "input"
    sample = steps[1:] if diagnostic else steps[40:] if len(steps) == 160 else steps
    result = dict(cpu_ms=row["cpu"] / MS, elapsed_ms=row["elapsed"] / MS)

    def latency(name, values):
        if values:
            stats = distribution(values)
            for k in ("median", "p95"):
                result[f"{name}_{k}_ms"] = stats[k]

    latency(
        "paint" if row["app"] == "widgets" else "swap",
        [(s["visual"] - s["request"]) / MS for s in sample],
    )
    latency("call", [s["call"] / MS for s in sample])
    if diagnostic:
        result["offset_ms"] = (steps[1]["request"] - steps[0]["visual"]) / MS
        result["process_cpu_ms"] = row["process_cpu"] / MS
    if row["scale"] is not None:
        return result
    frames = [s for s in sample if not s["discarded"]]
    result.update(presented=len(frames), discarded=len(sample) - len(frames))
    latency("presentation", [(timestamp(s) - s["request"]) / MS for s in frames])
    if diagnostic:
        if frames:
            result["first_swap_to_text_ms"] = (
                timestamp(frames[0]) - steps[0]["visual"]
            ) / MS
        if not steps[0]["discarded"]:
            result["initial_swap_to_present_ms"] = (
                timestamp(steps[0]) - steps[0]["visual"]
            ) / MS
    if frames:
        for i, key in enumerate(FLAGS):
            result[key] = sum(bool(s["flags"] & (1 << i)) for s in frames) / len(frames)
    times, gaps, estimates = intervals(frames)
    latency("interval", times)
    for name, values in (("sequence", gaps), ("estimated", estimates)):
        result[name + "_intervals"] = len(values)
        if values:
            result[name + "_gaps"] = sum(values)
            result[name + "_multi_fraction"] = sum(v > 0 for v in values) / len(values)
    return result


def analyze(mode, rows, prefix):
    jobs = [job for group in schedule(mode) for job in group]
    require(len(jobs) == len(rows), "incomplete schedule")
    groups = defaultdict(lambda: defaultdict(list))
    processes = []
    for job, row in zip(jobs, rows, strict=True):
        require(all(row[k] == v for k, v in job.items()), "unmatched schedule")
        validate(row, prefix)
        key = f'{job["workload"]} pass {job["run"]}'
        if job["scale"]:
            key += f' scale {job["scale"]}'
        label = str(job["count"]) if job["workload"] == "input" else job["case"]
        values = metrics(row)
        processes.append(job | values)
        groups[key][label].append(values)
    summaries, pairs = {}, {}
    signals = defaultdict(set)
    for group, cases in groups.items():
        summaries[group] = {}
        for label, records in cases.items():
            summaries[group][label] = {
                k: distribution([r[k] for r in records if k in r])
                for k in sorted(set.union(*(set(r) for r in records)))
            }
        if mode != "desktop":
            continue
        pairs[group] = {}
        for left, right in (
            [("B", "A"), ("C", "B"), ("C", "A")]
            if "A" in cases
            else [("12", "8"), ("16", "12"), ("16", "8")]
        ):
            a, b = cases[left], cases[right]
            comparison = left + "-" + right
            diff = pairs[group][comparison] = {}
            for k in sorted(set.intersection(*(set(r) for r in a + b))):
                stats = diff[k] = difference([r[k] for r in a], [r[k] for r in b])
                penalty = (
                    k in ("presentation_median_ms", "presentation_p95_ms")
                    and stats.get("paired_pct", 0) >= 5
                )
                if k == "sequence_gaps":
                    penalty = all(
                        r["sequence_intervals"] == r["presented"] - 1 for r in a + b
                    )
                if (
                    "A" in cases
                    and (penalty or k == "discarded")
                    and stats["ci95"][0] > 0
                ):
                    signals[(group.split()[0], comparison, k)].add(group)
    return dict(
        processes=processes,
        summary=summaries,
        paired=pairs,
        investigate=[" ".join(k) for k, runs in signals.items() if len(runs) == 2],
    )


def report(directory):
    load = lambda name: json.loads((directory / name).read_text())
    session = load("session.json")
    mode = session["mode"]
    require(load("schedule.json") == schedule(mode), "changed schedule")
    rows = [
        json.loads(line)
        for line in (directory / "samples.jsonl").read_text().splitlines()
    ]
    result = analyze(mode, rows, session["prefix"])
    (directory / "report.json").write_text(
        json.dumps(result, indent=2, allow_nan=False)
    )
    lines = [
        f"# Presentation · {mode}",
        "",
        "Each process has one vote. Flag coverage is a fraction of presented updates. Without hw_clock, timestamps may be compositor estimates. Estimated gaps are separate from refresh counters. No device or photon latency is measured.",
        "",
    ]
    if mode == "desktop":
        lines.append(
            "Investigate " + ", ".join(result["investigate"])
            if result["investigate"]
            else "No replicated penalty met the investigation rule. Missing metrics are inconclusive."
        )
    for name, cases in result["summary"].items():
        lines.extend(
            [
                "",
                f"## {name}",
                "",
                "| Case | Metric | n | Median | p95 |",
                "|---|---|---:|---:|---:|",
            ]
        )
        for label, values in cases.items():
            lines.extend(
                f'| {label} | {k} | {v["n"]} | {v["median"]:.5g} | {v["p95"]:.5g} |'
                for k, v in values.items()
            )
        if name in result["paired"]:
            lines.extend(
                [
                    "",
                    "| Pair | Metric | Median delta | 95% CI | Paired % |",
                    "|---|---|---:|---|---:|",
                ]
            )
            for pair, values in result["paired"][name].items():
                for k, v in values.items():
                    lo, hi = v["ci95"]
                    pct = f'{v["paired_pct"]:.3g}' if "paired_pct" in v else "—"
                    lines.append(
                        f'| {pair} | {k} | {v["median"]:.5g} | {lo:.5g} to {hi:.5g} | {pct} |'
                    )
    (directory / "report.md").write_text("\n".join(lines) + "\n")
