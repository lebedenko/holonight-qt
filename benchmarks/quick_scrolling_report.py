# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Offline P4.10 analysis."""

import json
import math
from collections import Counter, defaultdict
from statistics import median

from desktop_report import difference
from presentation_report import (
    MS,
    metrics,
    require,
    timestamp,
    validate as validate_frames,
)


def schedule(mode, candidates, *, default_fixture=False):
    require(
        len(set(candidates)) == len(candidates) <= 2
        and (
            candidates == ["optimized"] or set(candidates) <= {"V1", "V3", "V4", "V5"}
        ),
        "invalid candidates",
    )
    groups = []

    def group(configs, index=0, run=1, count=160):
        order = configs[index % len(configs) :] + configs[: index % len(configs)]
        groups.append(
            [
                dict(
                    app="quick",
                    workload="quick",
                    scenario="presentation-scrolling",
                    run=run,
                    round=index,
                    case=case,
                    geometry=g,
                    variant=v,
                    detail=detail,
                    fixture=v.startswith("V") or g in ("G2", "G3"),
                    scale=1.5 if mode == "smoke" else None,
                    count=count,
                )
                for case, g, v, detail in (order[::-1] if run == 2 else order)
            ]
        )

    native = [(c, "G0", "native", False) for c in "ABC"]
    variants = [("C", "G0", f"V{i}", mode != "desktop") for i in range(6)]
    geometry = [(c, f"G{i}", "native", False) for i in range(4) for c in "ABC"]
    # Calibrate before rotating the measured configurations.
    group([(c, g, "calibration", d) for c, g, v, d in native], count=40)
    if default_fixture:
        for job in groups[0]:
            job["fixture"] = True
    if candidates:
        baseline = "original" if candidates == ["optimized"] else "V0"
        for run in ((1,) if mode == "diagnostics" else (1, 2)):
            for i in range(6):
                for case in ("ABC" if run == 1 else "CBA"):
                    group(
                        [(case, "G0", v, False) for v in [baseline, *candidates]],
                        i,
                        run,
                    )
    elif mode == "desktop":
        for i in range(3):
            group(geometry + variants, i * 5)
    elif mode == "diagnostics":
        for i in range(3):
            group(variants, i)
    elif mode == "preflight":
        group([variants[i] for i in (0, 1, 4)], count=40)
    else:
        group(geometry + variants, count=40)
    return groups


def lifecycle(row):
    live, pool = {}, set()
    peak = 0
    totals = Counter()
    for i, snap in enumerate([row["initial"], *(s["snapshot"] for s in row["steps"])]):
        for kind, serial, index in snap["events"]:
            totals[kind] += 1
            if kind in ("contentHeight", "height", "y"):
                continue
            if kind == "created":
                require(serial not in live, "duplicate identity")
                live[serial] = index
                peak = max(peak, len(live))
            else:
                require(serial in live, "unknown delegate")
                if kind == "destroyed":
                    del live[serial]
                    pool.discard(serial)
                elif kind == "pooled":
                    require(serial not in pool, "duplicate pool")
                    pool.add(serial)
                elif kind == "reused":
                    pool.remove(serial)
                    live[serial] = index
                elif kind == "reassigned":
                    live[serial] = index
                else:
                    raise ValueError(kind)
        require(
            snap["visible"] and set(snap["visible"]) <= set(snap["instantiated"]),
            "missing visible rows",
        )
        if row.get("stress") and i == row["count"]:
            totals["cycle_start"] = len(live)
        if row.get("stress") and i > row["count"]:
            require(len(live) == totals["cycle_start"], "unstable retention")
        if row["variant"] == "V4" and not row.get("large"):
            require(
                len(live) == 21 and sorted(snap["instantiated"]) == list(range(21)),
                "incomplete full cache",
            )
    return dict(totals, peak=peak, retained=len(live))


def intersecting(row, position, buffer=0):
    # Ideal uniform-row boundaries. Incubation and current-item retention can
    # move actual instantiation outside this interval.
    top = position - row["origin"]
    height = row["delegate"]
    return [
        i
        for i in range(row["list_count"])
        if i * height < top + row["list_height"] + buffer
        and (i + 1) * height > top - buffer
    ]


def validate(row, session, native):
    validate_frames(
        row, session["original" if row["variant"] == "original" else "prefix"]
    )
    require(
        row["list_count"] == 21 and row["delegate"] > 0 and row["startup_ms"] > 0,
        "Navigation setup",
    )
    for s in row["steps"]:
        stages = [
            s[k]
            for k in (
                "request",
                "sync_start",
                "sync_end",
                "render_start",
                "render_end",
                "visual",
            )
        ]
        require(stages == sorted(stages), "render order")
        if row["detail"]:
            require(
                sorted(s["snapshot"]["visible"]) == intersecting(row, s["position"]),
                "visible rows",
            )
            require(isinstance(s["polish"], bool), "polish state")
    if row["variant"] == "calibration":
        native[row["case"]] = row
        return
    ref = native[row["case"]]
    require(
        row["list_height"] == ref["list_height"]
        and row["list_width"]
        == (native["C"] if row["geometry"] in ("G2", "G3") else ref)["list_width"],
        "viewport",
    )
    expected = (
        max(r["delegate"] for r in native.values())
        if row["geometry"] in ("G2", "G3")
        else ref["delegate"]
    )
    require(row["delegate"] == expected, "delegate height")
    font = native["C"] if row["geometry"] == "G3" else ref
    require(
        row["family"] == font["family"] and abs(row["points"] - font["points"]) < 0.1,
        "font",
    )
    if row["geometry"] == "G1":
        require(row["range"] == 374 and ref["range"] >= 374, "short traversal")
    if row["variant"] in ("original", "optimized"):
        expected_buffer = (
            ref["list_cacheBuffer"] if row["variant"] == "original" else 640
        )
        require(
            row["list_cacheBuffer"] == expected_buffer and not row["list_reuseItems"],
            "installed cache policy",
        )
    if row["variant"].startswith("V"):
        default = ref["list_cacheBuffer"]
        buffer = {
            "V2": 0,
            "V3": 2 * default,
            "V4": math.ceil(ref["range"]),
            "V5": 2 * default,
        }.get(row["variant"], default)
        require(
            row["list_cacheBuffer"] == buffer
            and row["list_reuseItems"] == (row["variant"] in ("V1", "V5")),
            "cache policy",
        )
    if row["detail"]:
        require(lifecycle(row)["peak"] <= 21, "delegate limit")


def positions(rows):
    buckets = defaultdict(list)
    for row in rows:
        for step in row["steps"][40 if row["count"] == 160 else 0 :]:
            phase = (step["id"] - 1) % 40 + 1
            buckets[phase].append(step)
    result = []
    for phase, steps in sorted(buckets.items()):
        events = Counter(
            e[0] for s in steps for e in s.get("snapshot", {}).get("events", [])
        )
        presented = [s for s in steps if s.get("discarded") is False]
        slow = [s for s in presented if timestamp(s) - s["request"] > 40 * MS]
        entry = dict(
            phase=phase,
            direction="out" if phase <= 20 else "back",
            position=steps[0]["position"],
            samples=len(steps),
            presented=len(presented),
            slow=len(slow),
            events=events,
        )
        row = rows[0]
        entry["cache_indices"] = intersecting(
            row, entry["position"], row["list_cacheBuffer"]
        )
        if row["detail"]:
            entry["pending_polish"] = sum(s["polish"] for s in steps)
            entry["instantiated"] = [
                sorted(s["snapshot"]["instantiated"]) for s in steps
            ]
        for name, a, b in (
            ("gui", "request", "sync_start"),
            ("sync", "sync_start", "sync_end"),
            ("render", "render_start", "render_end"),
            ("swap_wait", "render_end", "visual"),
            ("swap", "request", "visual"),
        ):
            entry[name + "_ms"] = median((s[b] - s[a]) / MS for s in steps)
            if slow:
                entry["slow_" + name + "_ms"] = median((s[b] - s[a]) / MS for s in slow)
        result.append(entry)
    return result


def compare(left, right):
    require(len(left) == len(right) == 6, "incomplete matched pass")
    return {
        k: difference([r[k] for r in left], [r[k] for r in right])
        for k in sorted(set.intersection(*(set(r) for r in left + right)))
    }


def report(directory):
    def load(name):
        return json.loads((directory / name).read_text())

    session = load("session.json")
    mode = session["mode"]
    candidates = session["variants"]
    groups = schedule(
        mode, candidates, default_fixture=session.get("default_fixture", False)
    )
    require(load("schedule.json") == groups, "changed schedule")
    native = {}
    by_label = defaultdict(list)
    processes = defaultdict(list)
    jobs = [j for g in groups for j in g]
    with (directory / "samples.jsonl").open() as stream:
        for job, line in zip(jobs, stream, strict=True):
            row = json.loads(line)
            require(all(row[k] == v for k, v in job.items()), "unmatched schedule")
            validate(row, session, native)
            if row["variant"] == "calibration":
                continue
            label = f'{row["run"]} {row["case"]} {row["geometry"]} {row["variant"]}'
            by_label[label].append(row)
            values = metrics(row) | {
                k: row[k]
                for k in ("startup_ms", "open_ms", "private_kib", "pss_kib")
                if k in row
            }
            if row["detail"]:
                values.update(lifecycle(row))
            processes[label].append(values)
    summaries = {}
    pairs = {}
    breakdown = {}
    lines = [
        f"# Navigation scrolling · {mode}",
        "",
        "Process medians in ms. Only desktop confirmation and final comparisons support inference.",
        "Estimated multi-refresh fractions use timestamps when sequence counters are unavailable.",
        "Slow updates exceed 40 ms from request to presentation. Dashes indicate unavailable measurements.",
        "",
        "| Pass, case, geometry, policy | n | p50 | p95 | Estimated multi | Counter multi | Discards | CPU | Elapsed | Private KiB | Peak live |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for label, records in sorted(processes.items()):
        summary = summaries[label] = {
            k: median(r[k] for r in records if k in r)
            for k in sorted(set.union(*(set(r) for r in records)))
        }
        breakdown[label] = positions(by_label[label])
        fields = [
            "presentation_median_ms",
            "presentation_p95_ms",
            "estimated_multi_fraction",
            "sequence_multi_fraction",
            "discarded",
            "cpu_ms",
            "elapsed_ms",
            "private_kib",
            "peak",
        ]
        lines.append(
            f"| {label} | {len(records)} | "
            + " | ".join(f"{summary[k]:.4f}" if k in summary else "–" for k in fields)
            + " |"
        )
        if label.split()[-1] in candidates:
            baseline = "original" if candidates == ["optimized"] else "V0"
            pairs[label] = compare(
                records, processes[label.rsplit(" ", 1)[0] + " " + baseline]
            )
    for label, values in pairs.items():
        lines.extend(
            [
                "",
                f"## {label} paired differences",
                "",
                "| Metric | Median | 95% interval | Paired % |",
                "|---|---:|---:|---:|",
            ]
        )
        for k, v in values.items():
            pct = f'{v["paired_pct"]:.2f}' if "paired_pct" in v else "–"
            lines.append(
                f'| {k} | {v["median"]:.4f} | {v["ci95"][0]:.4f} to {v["ci95"][1]:.4f} | {pct} |'
            )
    for label, entries in breakdown.items():
        lines.extend(
            [
                "",
                f"## {label} by position",
                "",
                "| Step | Direction | y | Slow / presented | Request to sync | Sync | Render | Render end to swap | Events |",
                "|---:|---|---:|---:|---:|---:|---:|---:|---|",
            ]
        )
        for e in entries:
            lines.append(
                f'| {e["phase"]} | {e["direction"]} | {e["position"]:.1f} | {e["slow"]} / {e["presented"]} | '
                f'{e["gui_ms"]:.3f} | {e["sync_ms"]:.3f} | {e["render_ms"]:.3f} | {e["swap_wait_ms"]:.3f} | '
                + ", ".join(f"{k} {v}" for k, v in sorted(e["events"].items()))
                + " |"
            )
    result = dict(
        processes=processes, medians=summaries, pairs=pairs, positions=breakdown
    )
    (directory / "report.json").write_text(
        json.dumps(result, indent=2, allow_nan=False)
    )
    (directory / "report.md").write_text("\n".join(lines) + "\n")
