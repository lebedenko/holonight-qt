# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Analyze complete affinity and historical matched passes without pooling rounds."""

import json
import statistics
from collections import defaultdict

import affinity
import matched
import numpy as np
from matched_report import PAIRS, assess, metrics
from report import summarize

PRIMARY = ("app_us", "first_frame_us")


def distribution(values):
    return dict(zip(("n", "median", "p95", "p99", "max", "sd"), summarize(values)))


def compare(left, right):
    delta = [x - y for x, y in zip(left, right, strict=True)]
    result = {"paired": distribution(delta)}
    baseline = statistics.median(right)
    if baseline:
        result["change"] = 100 * (statistics.median(left) - baseline) / baseline
    if all(right):
        result["paired_pct"] = distribution([100 * d / y for d, y in zip(delta, right)])
    return result


def intervals(columns):
    # A single index matrix preserves all three observations in each drawn round.
    triples = np.array([columns[v] for v in matched.VARIANTS], dtype=float).T
    draws = np.random.default_rng(20261223).integers(
        len(triples), size=(10000, len(triples))
    )
    samples = triples[draws]
    medians = np.median(samples, axis=1)
    result = {}
    for a, b in PAIRS:
        i, j = matched.VARIANTS.index(a), matched.VARIANTS.index(b)
        x, y = samples[:, :, i], samples[:, :, j]
        result[a + "-" + b] = {
            key: np.percentile(values, [2.5, 97.5]).tolist()
            for key, values in {
                "change": 100 * (medians[:, i] - medians[:, j]) / medians[:, j],
                "paired": np.median(x - y, axis=1),
                "paired_pct": np.median(100 * (x - y) / y, axis=1),
            }.items()
        }
    return result


def schedule(offset, historical):
    if historical:
        for i in range(30):
            for kind, selection, layout, variant in matched.ordered(i):
                yield i, (kind, selection, layout), "historical", variant
    else:
        for i in range(-1, 30):
            for case, mode, variant in affinity.ordered(i, offset):
                yield i, case, mode, variant


def collect(rows, backend, offset, historical, masks):
    groups = defaultdict(lambda: defaultdict(list))
    positions = defaultdict(list)
    environments = {}
    for index, (i, case, mode, variant) in enumerate(schedule(offset, historical)):
        row = next(rows, None)
        if not row or (
            row["iteration"],
            tuple(row["case"]),
            row.get("mode", "historical"),
            row["variant"],
        ) != (i, case, mode, variant):
            raise ValueError(
                f"Missing or out-of-order sample {i} {case} {mode} {variant}"
            )
        if not historical:
            affinity.verify(row, masks[mode], False)
        env = (row["qt"], row.get("backend"), row["qt_paths"])
        if row["platform"] != backend or environments.setdefault(case, env) != env:
            raise ValueError(f"Mixed platforms or Qt mappings for {case}")
        for metric in metrics(case[0]):
            groups[mode, case, metric][variant].append(row[metric])
        if i >= (1 if historical else 0):
            width = 3 if historical else 6
            count = len(matched.CASES if historical else affinity.CASES)
            for axis, position in (
                ("case", index // width % count),
                ("variant", index % 3),
            ):
                positions[mode, case, axis, position].append(row["app_us"])
    if next(rows, None) is not None:
        raise ValueError("Extra samples")
    return groups, positions


def analyze(path, backend, offset, historical):
    system = json.loads((path / "system.json").read_text())
    with (path / "samples.jsonl").open() as stream:
        groups, positions = collect(
            map(json.loads, stream), backend, offset, historical, system.get("masks")
        )
    output = {"metrics": {}, "construction_by_position": {}, "load": system["load"]}
    for (mode, case, axis, pos), values in positions.items():
        output["construction_by_position"]["/".join((mode, *case, axis, str(pos)))] = (
            distribution(values)
        )
    changes = defaultdict(dict)
    paired = defaultdict(dict)
    for (mode, case, metric), values in groups.items():
        key = "/".join((*case, metric))
        columns = {v: series[1:] for v, series in values.items()}
        data = {
            v: dict(initial=values[v][0], **distribution(series))
            for v, series in columns.items()
        }
        ci = intervals(columns) if metric in PRIMARY else {}
        for a, b in PAIRS:
            pair = a + "-" + b
            stats = compare(columns[a], columns[b])
            data[pair] = stats
            if metric in PRIMARY:
                stats["ci95"] = ci[pair]
                changes[mode][key + "/" + pair] = stats["change"]
                paired[mode][key + "/" + pair] = stats["paired_pct"]["median"]
        output["metrics"][mode + "/" + key] = data
    if not historical:
        output["placement_change_pct"] = placement_changes(output)
        output["scheduling"] = diagnostics(path, system["masks"], offset)
    return output, changes, paired


def placement_changes(output):
    """Compare the same case and variant or position across the two masks."""
    result = {}
    for section in ("metrics", "construction_by_position"):
        data = output[section]
        for key, before in data.items():
            if not key.startswith("unrestricted/"):
                continue
            suffix = key.split("/", 1)[1]
            after = data["performance/" + suffix]
            if section == "metrics":
                if not key.endswith("/app_us"):
                    continue
                for variant in matched.VARIANTS:
                    result[suffix + "/" + variant] = relative(
                        before[variant], after[variant]
                    )
            else:
                result[suffix] = relative(before, after)
    return result


def relative(before, after):
    return {
        key: 100 * (after[key] - before[key]) / before[key]
        for key in ("median", "p95", "max", "sd")
        if before[key]
    }


def diagnostics(path, masks, offset):
    groups = defaultdict(list)
    with (path / "diagnostics.jsonl").open() as stream:
        for i in range(6):
            for case, mode, variant in affinity.ordered(i, offset):
                line = next(stream, None)
                if not line:
                    raise ValueError("Missing scheduling sample")
                row = json.loads(line)
                if (
                    row["iteration"],
                    tuple(row["case"]),
                    row["mode"],
                    row["variant"],
                ) != (i, case, mode, variant):
                    raise ValueError("Invalid scheduling sample")
                affinity.verify(row, masks[mode], True)
                start, end = row["schedule_start"], row["schedule_end"]
                for key in ("thread_ns", "voluntary", "involuntary"):
                    groups[mode + "/" + key].append(end[key] - start[key])
                groups[mode + "/different_cpu"].append(int(start["cpu"] != end["cpu"]))
                for label, boundary in (("start", start), ("end", end)):
                    groups[f"{mode}/{label}_performance"].append(
                        int(boundary["cpu"] in masks["performance"])
                    )
        if next(stream, None) is not None:
            raise ValueError("Extra diagnostics")
    return {
        key: dict(total=sum(values), **distribution(values))
        for key, values in groups.items()
    }


def controls(passes, metric):
    values = [
        abs(x)
        for changes in passes
        for k, x in changes.items()
        if k.endswith(metric + "/prodB-prodA")
    ]
    return {
        "median_abs": statistics.median(values),
        "crossings": sum(x > 10 for x in values),
        "n": len(values),
    }


def improved(before, after):
    return all(after[key] < before[key] for key in ("median_abs", "crossings"))


def report(root, historical=None):
    summary = {}
    for backend in affinity.BACKENDS:
        attempts = (1, 2) if historical and backend == "wayland" else (1,)
        for attempt in attempts:
            name = f"{backend}-{attempt}" if historical else backend
            passes = defaultdict(list)
            pairs = defaultdict(list)
            for offset in (0, 1):
                label = f"{name}-{offset + 1}"
                output, changes, paired = analyze(
                    (historical or root) / label, backend, offset, bool(historical)
                )
                (root / f"{label}.json").write_text(json.dumps(output, indent=2))
                for mode in changes:
                    passes[mode].append(changes[mode])
                    pairs[mode].append(paired[mode])
            findings = summary[name] = {}
            for mode, runs in passes.items():
                findings[mode] = dict(
                    assess(*runs),
                    independent={m: controls(runs, m) for m in PRIMARY},
                    paired={m: controls(pairs[mode], m) for m in PRIMARY},
                )
            if not historical:
                findings["improved"] = improved(
                    *(findings[m]["independent"]["app_us"] for m in affinity.MODES)
                )
    (root / "summary.json").write_text(json.dumps(summary, indent=2))
    markdown(root, summary, historical or root)
    print(json.dumps(summary, indent=2))


def markdown(root, summary, source):
    with (root / "report.md").open("w") as out:
        print("# Discovery construction and cumulative frame timing\n", file=out)
        print(
            f"Source: `{source}`. Changes use independent medians. Paired percentages use the median of within-round changes. Intervals resample triples 10,000 times. Initial observations are excluded.\n",
            file=out,
        )
        print(
            "|Backend / attempt|Placement|Metric|B vs A median absolute %|Over 10%|Paired median absolute %|Paired over 10%|",
            file=out,
        )
        print("|---|---|---|---:|---:|---:|---:|", file=out)
        for backend, findings in summary.items():
            for mode, result in findings.items():
                if mode == "improved":
                    continue
                for metric in PRIMARY:
                    a, b = (result[k][metric] for k in ("independent", "paired"))
                    print(
                        f"|{backend}|{mode}|{metric}|{a['median_abs']:.2f}|{a['crossings']}/{a['n']}|{b['median_abs']:.2f}|{b['crossings']}/{b['n']}|",
                        file=out,
                    )
        for backend, findings in summary.items():
            print(f"\n## {backend}\n", file=out)
            if "improved" in findings:
                print(
                    "Both construction reliability measures improved."
                    if findings["improved"]
                    else "Construction reliability criterion failed.",
                    file=out,
                )
            for mode, result in findings.items():
                if mode == "improved":
                    continue
                for reason in ("inconclusive", "missed_gain", "regression"):
                    print(
                        f"\n{mode} {reason} — {', '.join(result[reason]) or 'none'}",
                        file=out,
                    )
            for n in (1, 2):
                data = json.loads((root / f"{backend}-{n}.json").read_text())
                print(f"\n### Pass {n}\n", file=out)
                print(
                    "|Placement / case / metric|A median|B median|Trial median|Comparison|Change % [95% CI]|Paired Δ µs|Paired % [95% CI]|",
                    file=out,
                )
                print("|---|---:|---:|---:|---|---:|---:|---:|", file=out)
                for key, values in data["metrics"].items():
                    if key.split("/")[-1] not in PRIMARY:
                        continue
                    medians = "|".join(
                        f"{values[v]['median']:.1f}" for v in matched.VARIANTS
                    )
                    for a, b in PAIRS:
                        pair = a + "-" + b
                        item = values[pair]
                        lo, hi = item["ci95"]["change"]
                        pl, ph = item["ci95"]["paired_pct"]
                        print(
                            f"|{key}|{medians}|{pair}|{item['change']:.2f} [{lo:.2f}, {hi:.2f}]|{item['paired']['median']:.1f}|{item['paired_pct']['median']:.2f} [{pl:.2f}, {ph:.2f}]|",
                            file=out,
                        )
