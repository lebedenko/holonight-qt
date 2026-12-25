# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Offline analysis. Each independent process or concurrent group gets one vote."""

import json
import math
import statistics
from collections import defaultdict
from pathlib import Path

import numpy as np
from report import summarize

APPS = {"widgets": "widgets_demo", "quick": "demo", "gallery": "controls_gallery"}
CASES = {"A": "none", "B": "Fusion", "C": "explicit"}
# Fresh processes and sequences per process.
PLAN = {
    "W1": (20, 1),
    "W2": (5, 25),
    "W3": (5, 10),
    "W4": (5, 10),
    "W5": (5, 120),
    "W6": (5, 120),
    "W7": (3, 60),
    "W8": (3, 50),
}


def schedule(smoke, scenarios):
    jobs = []
    warmup = next((s for s in scenarios if s != "W7"), None)
    for run in range(1 if smoke else 2):
        for scenario in scenarios:
            rounds, count = PLAN[scenario]
            if smoke:
                rounds, count = 1, {"W5": 20, "W6": 2}.get(scenario, 1)
            for app in ["group"] if scenario == "W7" else APPS:
                for index in range(
                    -1 if not smoke and scenario == warmup else 0, rounds
                ):
                    offset = index % 3
                    order = "ABC"[offset:] + "ABC"[:offset]
                    for case in order[::-1] if run else order:
                        jobs.append(
                            {
                                "run": run + 1,
                                "scenario": scenario,
                                "app": app,
                                "round": index,
                                "case": case,
                                "count": count,
                            }
                        )
    return jobs


def validate_plugins(paths, prefix, app, case, *, split=False):
    root = Path(prefix)
    wanted = set()
    if split:
        wanted.add(root / "qt6/split/platformthemes/libqholonight.so")
    if case != "A" and (not split or app != "widgets"):
        wanted.add(root / "qt6/plugins/platformthemes/libqholonight.so")
    if app != "widgets":
        wanted.update(
            root / f"qt6/qml/Holonight/{name}/libholonight_{name.lower()}_qml.so"
            for name in ("Controls", "Core")
        )
    if case == "C":
        wanted.add(
            root
            / (
                "qt6/plugins/styles/libholonight.so"
                if app == "widgets"
                else "qt6/qml/Holonight/libholonight_qml.so"
            )
        )
    actual = {Path(p) for p in paths}
    relevant = {
        p
        for p in actual
        if p.name
        in {
            "libqholonight.so",
            "libholonight.so",
            "libholonight_qml.so",
            "libholonight_controls_qml.so",
            "libholonight_core_qml.so",
        }
    }
    if relevant != wanted or any(
        not p.is_relative_to(root) and not p.name.startswith("libholonight_config.so")
        for p in actual
    ):
        raise ValueError(f"Unexpected plugin origins {actual}, required {wanted}")


def budgets(frames, hz):
    if not frames or hz <= 0 or any(not math.isfinite(t) or t <= 0 for t in frames):
        raise ValueError("Invalid frame observations")
    return {
        f"over_{k}_pct": 100 * sum(t > k * 1000 / hz + 1 for t in frames) / len(frames)
        for k in (1, 2)
    }


def aggregate(rows):
    return {
        key: sum(r[key] for r in rows)
        if all(r.get(key) is not None for r in rows)
        else None
        for key in rows[0]
    }


def retention(points, cycles):
    if [p["cycle"] for p in points] != cycles:
        raise ValueError("Missing checkpoint")
    return {
        f"growth_{p['cycle']}_{key}": p[key] - points[0][key]
        for p in points[1:]
        for key in ("private_kib", "pss_kib", "objects", "windows", "threads", "fds")
    }


def sequence(app, scenario, count):
    pages = 6 if app == "gallery" else 5
    prefix = "tab-" if app == "widgets" else "page-"
    navigation = [prefix + str(i % pages) for i in range(1, pages + 1)]
    lifecycle = {
        "widgets": "menu dismiss tab-3 dialog tab-0",
        "quick": "window popup dismiss close",
        "gallery": "palette dismiss",
    }[app].split()
    controls = {
        "widgets": "checkbox selection tab-1 edit focus tab-0",
        "quick": "toggle-Unchecked toggle-Off page-1 edit focus selection page-0",
        "gallery": "page-5 toggle-Enabled page-2 edit focus selection page-0",
    }[app].split()
    if scenario == "W5" and app == "widgets":
        return ["list" if i % 4 < 2 else "table" for i in range(count)]
    return {
        "W1": navigation[:1],
        "W2": lifecycle,
        "W3": navigation,
        "W4": controls,
        "W5": ["scroll"],
        "W6": ["resize"],
        "W8": navigation + lifecycle,
    }[scenario] * count


def metrics(row, meta):
    app, case, s, n = (row[k] for k in ("app", "case", "scenario", "count"))
    if s == "W7":
        group = row["idle"]
        if set(group) != set(APPS):
            raise ValueError("Incomplete idle group")
        members = {}
        for name, member in group.items():
            validate_plugins(member["plugins"], meta["prefix"], name, case)
            if member["seconds"] < n:
                raise ValueError("Short idle sample")
            members[name] = {
                k: member[k]
                for k in (
                    "private_kib",
                    "pss_kib",
                    "cpu_pct",
                    "cpu_s_hour",
                    "timeslices_s",
                    "wakeups_s",
                )
            }
        members["combined"] = aggregate(list(members.values()))
        return {
            f"{name}_{k}": v
            for name, m in members.items()
            for k, v in m.items()
            if v is not None
        }
    validate_plugins(row["plugins"], meta["prefix"], app, case)
    if row["style"].lower() != ("holonight" if case == "C" else "fusion"):
        raise ValueError("Wrong style")
    if row["platform"] != meta["platform"] or (
        meta["scale"] and row["dpr"] != meta["scale"]
    ):
        raise ValueError("Wrong display")
    if (
        meta["platform"] == "wayland"
        and app != "widgets"
        and any(
            x in row["renderer"].lower()
            for x in ("software", "raster", "llvmpipe", "softpipe", "swrast")
        )
    ):
        raise ValueError("Hardware renderer required")
    expected = sequence(app, s, n)
    actions = row["actions"]
    if [a["action"] for a in actions] != expected or any(
        a["ms"] < 0 or a["cpu_ms"] < 0 for a in actions
    ):
        raise ValueError("Incomplete interaction sequence")
    if s == "W6" and row["sizes"] != [
        [row["width"] + 16 * (1 - i % 2), row["height"] + 12 * (1 - i % 2)]
        for i in range(n)
    ]:
        raise ValueError("Resize geometry mismatch")
    elapsed = row["end"] - row["start"]
    if elapsed <= 0 or row["cpu_ms"] < 0:
        raise ValueError("Invalid process accounting")
    result = {
        "cpu_ms_sequence": row["cpu_ms"] / n,
        "cpu_pct": 100 * row["cpu_ms"] / elapsed,
        "action_ms": statistics.mean(a["ms"] for a in actions),
    }
    by_name = defaultdict(list)
    for a in actions:
        by_name[a["action"]].append(a)
    for name, items in by_name.items():
        for key in ("ms", "cpu_ms"):
            result[name + "_" + key] = statistics.median(a[key] for a in items)
        result[name + "_p95_ms"] = summarize([a["ms"] for a in items])[2]
        result[name + "_per_sequence"] = len(items) / n
    if s == "W1":
        validate_plugins(row["plain"]["plugins"], meta["prefix"], app, case)
        if not row["launch"] <= row["first"] <= row["start"] <= row["end"]:
            raise ValueError("Invalid launch clock")
        result.update(
            first_ms=row["first"] - row["launch"],
            usable_ms=row["end"] - row["launch"],
            launch_cpu_ms=row["process_cpu_ms"],
            plain_private_kib=row["plain"]["private_kib"],
            plain_pss_kib=row["plain"]["pss_kib"],
        )
        if "mapped_ms" in row:
            result.update(
                plain_mapped_ms=row["plain"]["mapped_ms"],
                probe_mapping_delta_ms=row["mapped_ms"] - row["plain"]["mapped_ms"],
            )
    if s in ("W2", "W8"):
        result.update(
            retention(
                row["points"], [0, 5, 25, 50] if s == "W8" and n == 50 else [0, n]
            )
        )
    if s in ("W3", "W4", "W5", "W6"):
        frames = row["frames"]
        if s in ("W5", "W6"):
            if len(frames) < n - 1:
                raise ValueError("Missing frame intervals")
            result.update(budgets(frames, row["hz"]))
        endpoint = "paint" if app == "widgets" else "swap"
        for stat, value in distribution(frames).items():
            if stat in ("median", "p95", "max", "sd"):
                result[f"{endpoint}_{stat}_ms"] = value
    return result


def distribution(values):
    return dict(zip(("n", "median", "p95", "p99", "max", "sd"), summarize(values)))


def difference(left, right):
    delta = np.array(left) - np.array(right)
    draws = np.random.default_rng(20261224).choice(delta, size=(5000, len(delta)))
    result = distribution(delta.tolist())
    result["ci95"] = np.percentile(np.median(draws, axis=1), [2.5, 97.5]).tolist()
    if all(right):
        result["paired_pct"] = statistics.median(
            100 * d / b for d, b in zip(delta.tolist(), right)
        )
    return result


def analyze(meta, jobs, rows):
    if jobs != schedule(meta["smoke"], meta["scenarios"]) or len(rows) != len(jobs):
        raise ValueError("Incomplete schedule")
    groups = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    displays = {}
    outputs = {}
    for job, row in zip(jobs, rows, strict=True):
        if any(row.get(k) != v for k, v in job.items()):
            raise ValueError("Mismatched or duplicate sample")
        values = metrics(row, meta)
        key = f"pass{row['run']} {row['scenario']} {row['app']} {row['display']}"
        if row["display"] != meta["platform"] and not (
            row["display"] == "nested-sway"
            and row["scenario"] == "W6"
            and meta["platform"] == "wayland"
        ):
            raise ValueError("Unexpected display backend")
        if row["scenario"] != "W7":
            display = tuple(
                row[k] for k in ("screen", "dpr", "hz", "renderer", "width", "height")
            )
            if outputs.setdefault(row["display"], display[:3]) != display[:3]:
                raise ValueError(f"Output changed during collection at {job}")
            if displays.setdefault(key, display) != display:
                raise ValueError(
                    f"Incompatible displays {key} {display} vs {displays[key]}"
                )
        if row["round"] < 0:
            continue
        for metric, value in values.items():
            if not math.isfinite(value):
                raise ValueError("Invalid measurement")
            groups[key][metric][row["case"]].append(value)
    report = {}
    for key, columns in groups.items():
        report[key] = {}
        for metric, cases in columns.items():
            if len(cases) != 3 or any(
                len(v) != (1 if meta["smoke"] else PLAN[key.split()[1]][0])
                for v in cases.values()
            ):
                if metric.endswith("wakeups_s"):
                    continue
                raise ValueError(f"Missing {metric} for {key}")
            stats = {c: distribution(v) for c, v in cases.items()}
            if not meta["smoke"]:
                for a, b in ("BA", "CB", "CA"):
                    stats[a + "-" + b] = difference(cases[a], cases[b])
            report[key][metric] = stats
    return report


def regenerate(directory):
    meta = json.loads((directory / "metadata.json").read_text())
    jobs = json.loads((directory / "schedule.json").read_text())
    rows = [
        json.loads(line)
        for line in (directory / "samples.jsonl").read_text().splitlines()
    ]
    report = analyze(meta, jobs, rows)
    (directory / "report.json").write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n"
    )
    lines = [
        "# Desktop validation" if meta["smoke"] else "# Desktop baseline",
        f"{meta['platform']} · {meta['revision']} · Qt {meta['qt']}",
        "Medians by process round. Differences show paired medians and 95% bootstrap intervals. See JSON for p95, maxima, SD and relative differences.",
        "Timeslices are scheduler proxies. Missing wakeups indicate unavailable counters. Quick Fusion retains shared controls. Paint and swap intervals do not measure presentation.",
    ]
    for key, columns in report.items():
        lines.extend(
            [
                "",
                f"## {key}",
                "",
                "|Metric|A|B|C|B−A|C−B|C−A|",
                "|---|---:|---:|---:|---:|---:|---:|",
            ]
        )
        for metric, stats in columns.items():
            cells = [f"{stats[c]['median']:.3f}" for c in CASES]
            for pair in ("B-A", "C-B", "C-A"):
                if pair not in stats:
                    cells.append("—")
                    continue
                low, high = stats[pair]["ci95"]
                cells.append(f"{stats[pair]['median']:.3f} [{low:.3f}, {high:.3f}]")
            lines.append("|" + "|".join([metric] + cells) + "|")
    (directory / "report.md").write_text("\n".join(lines) + "\n")
