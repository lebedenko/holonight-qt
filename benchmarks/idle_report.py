# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Rebuild P5 evidence solely from a saved run."""

import json
from collections import defaultdict
from statistics import median

import numpy as np


def paired(pairs):
    values = np.asarray(pairs, dtype=float)
    differences = values[:, 0] - values[:, 1]
    draws = np.random.default_rng(20261224).choice(differences, (5000, len(pairs)))
    before, after = np.median(values, axis=0)
    return dict(
        original=float(before),
        candidate=float(after),
        saving=float(np.median(differences)),
        percent=None if before == 0 else float(100 * np.median(differences) / before),
        ci95=np.quantile(np.median(draws, axis=1), [0.025, 0.975]).tolist(),
    )


def eligible(meta, rows):
    from idle_desktop import schedule
    from idle_scheduler import UNIT

    compare = any(r.get("case") == "O" for r in rows)
    expected = [(p, i, case) for p, i, order in schedule(compare) for case in order]
    original = meta.get("original")
    return (
        meta.get("mode") == "desktop"
        and meta.get("completed") is True
        and meta.get("approved") is True
        and meta.get("enabled") is True
        and meta.get("termination") == "completed"
        and not {"error", "verification_error"}.intersection(meta)
        and meta.get("restored") is True
        and meta.get("final") == original
        and (
            (
                original == "1"
                and meta.get("authorization") == "already enabled"
                and meta.get("service") is None
            )
            or (
                original == "0"
                and meta.get("authorization") == "systemd"
                and meta.get("service") == UNIT
                and meta.get("service_exit") == 0
            )
        )
        and meta.get("calibration") == dict(sleeping=0, synchronized=20, expected=20)
        and [(r.get("pass_id"), r.get("round"), r.get("case")) for r in rows]
        == expected
        and all(r.get("wakeups_s") is not None for r in rows)
    )


def summarize(rows, allow_pairs=False):
    events = defaultdict(list)
    groups = defaultdict(list)
    tools = []
    for row in rows:
        if row.get("tool") == "events":
            name = f"{row['scene']} × {row['count']}" + (
                " suppressed" if row["suppressed"] else ""
            )
            events[name].append(row)
        elif "tool" in row:
            tools.append(row)
        else:
            groups[row["pass_id"], row["case"]].append(row)
    diagnostics = {
        name: dict(
            n=len(items),
            **{
                key: median(r[key] for r in items)
                for key in (
                    "providers",
                    "polls",
                    "revisions",
                    "awake",
                    "updates",
                    "swaps",
                    "paints",
                    "animations",
                    "effectiveChanges",
                )
            },
        )
        for name, items in events.items()
    }
    results = {}
    comparisons = {}
    for (p, case), items in groups.items():
        cpu = median(r["cpu_s_hour"] for r in items)
        wake = [r["wakeups_s"] for r in items]
        hourly = None if None in wake else median(wake) * 3600
        results[f"{p}/{case}"] = dict(
            n=len(items),
            cpu_s_hour=cpu,
            cpu_s_8h=cpu * 8,
            wakeups_hour=hourly,
            wakeups_8h=hourly * 8 if hourly is not None else None,
            private_kib={
                app: median(r["resources_after"][app]["private_kib"] for r in items)
                for app in items[0]["apps"]
            },
        )
        if case != "O" or not allow_pairs:
            continue
        original = {r["round"]: r for r in items}
        candidate = {r["round"]: r for r in groups.get((p, "C"), [])}
        if (
            set(original) != set(range(6))
            or candidate.keys() != original.keys()
            or len(items) != 6
            or len(groups[p, "C"]) != 6
        ):
            comparisons[p] = {}
            continue
        stats = {}
        for key in ("cpu_s_hour", "wakeups_s"):
            s = paired([(original[i][key], candidate[i][key]) for i in range(6)])
            stats[key] = s
            s["saving_8h"] = s["saving"] * (8 if key == "cpu_s_hour" else 28800)
            floor, percent = (0.5, 10) if key == "cpu_s_hour" else (1, 20)
            s["regression_over_limit"] = s["saving"] < -floor and (
                s["percent"] is None or s["percent"] < -5
            )
            s["target_met"] = (
                s["ci95"][0] > 0
                and s["saving"] >= floor
                and (s["percent"] or 0) >= percent
            )
        for app in items[0]["apps"]:
            s = paired(
                [
                    (
                        original[i]["resources_after"][app]["private_kib"],
                        candidate[i]["resources_after"][app]["private_kib"],
                    )
                    for i in range(6)
                ]
            )
            s["growth_over_1_mib"] = s["candidate"] - s["original"] > 1024
            stats[app + "_private_kib"] = s
        comparisons[p] = stats
    return dict(
        diagnostics=diagnostics, traces=tools, groups=results, paired=comparisons
    )


def report(root):
    meta = json.loads((root / "environment.json").read_text())
    rows = [
        json.loads(line) for line in (root / "samples.jsonl").read_text().splitlines()
    ]
    rejected = len((root / "rejected.jsonl").read_text().splitlines())
    valid = eligible(meta, rows)
    result = summarize(rows, valid)
    result["eligible"] = valid
    result.update(environment=meta, rejected=rejected)
    result["system_context"] = [
        dict(
            pass_id=r["pass_id"],
            round=r["round"],
            case=r["case"],
            cpuidle_delta={
                k: v - r["power_before"]["cpuidle"][k]
                for k, v in r["power_after"]["cpuidle"].items()
            },
            package_uj_before=r["power_before"]["package_uj"],
            package_uj_after=r["power_after"]["package_uj"],
        )
        for r in rows
        if "power_before" in r
    ]
    (root / "summary.json").write_text(json.dumps(result, indent=2) + "\n")
    lines = [
        "# Idle resources",
        "",
        f"Mode {meta['mode']}. Rejected rounds {rejected}.",
        "Dispatcher signals include the observation boundary and are distinct from scheduler wakeups.",
        "Hourly and eight-hour values extrapolate idle rates. System idle states and package counters cannot predict battery life.",
        "",
    ]
    if meta["mode"] == "desktop" and not valid:
        lines.append("Ineligible physical run. No acceptance decision.")
    if not meta.get("completed"):
        lines.append("Incomplete run. " + meta.get("error", "Collection in progress."))
    if "calibration" not in meta:
        lines.append(
            "Direct scheduler wakeups unavailable or uncalibrated. P5 remains open."
        )
    if "restored" in meta:
        lines.append(f"Scheduler setting restored — {meta['restored']}.")
    for key, title in [
        ("groups", "Concurrent groups by pass and case"),
        ("diagnostics", "Offscreen medians"),
    ]:
        if data := result[key]:
            columns = list(next(iter(data.values())))
            lines.extend(
                [
                    "",
                    "## " + title,
                    "",
                    "| Case | " + " | ".join(columns) + " |",
                    "|---|" + "---|" * len(columns),
                ]
            )
            for name, row in data.items():
                lines.append(
                    "| "
                    + name
                    + " | "
                    + " | ".join(
                        (
                            "—"
                            if v is None
                            else f"{v:.5g}" if isinstance(v, float) else str(v)
                        )
                        for v in row.values()
                    )
                    + " |"
                )
    for p, stats in result["paired"].items():
        lines.extend(["", f"## Pass {p} paired savings", ""])
        if not stats:
            lines.append("Incomplete or duplicate matched pairs. No estimate.")
        for key, s in stats.items():
            projection = (
                f", projected eight-hour saving {s['saving_8h']:.5g}"
                if "saving_8h" in s
                else ""
            )
            lines.append(
                f"- {key} {s['saving']:.5g}, 95% interval {s['ci95']}{projection}."
            )
    refresh = defaultdict(list)
    for row in result["traces"]:
        if row["tool"] == "refresh":
            refresh[row["scene"], row["deferred"]].append(row["latency_ms"])
            continue
        lines.append(
            f"\n- {row['scene']} {row['tool']} run {row['rep']+1} {row.get('bindings',row.get('filesystem',row.get('calls')))}"
        )
    for (name, deferred), values in refresh.items():
        lines.append(
            f"\n- {name} deferred={deferred}, median {median(values):.2f} ms across {len(values)} processes"
        )
    (root / "report.md").write_text("\n".join(lines) + "\n")
