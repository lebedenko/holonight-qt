# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Offline accounting for installed application groups. All memory units are KiB."""

import json
import re
from collections import defaultdict
from pathlib import Path

from desktop_report import (
    APPS,
    CASES,
    aggregate,
    difference,
    distribution,
    validate_plugins,
)

FIELDS = [
    "Rss",
    "Pss",
    "Private_Clean",
    "Private_Dirty",
    "Shared_Clean",
    "Shared_Dirty",
    "Anonymous",
    "AnonHugePages",
    "Swap",
]
CATEGORIES = [
    "provider",
    "quick",
    "qt",
    "graphics",
    "assets",
    "anonymous",
    "stack",
    "other",
]
HEADER = re.compile(r"^[0-9a-f]+-[0-9a-f]+ ")
BUILDS = ["baseline", "candidate"]


def category(path):
    path = path.removesuffix(" (deleted)")
    name = path.rsplit("/", 1)[-1].lower()
    if not path or path == "[heap]" or path.startswith("[anon"):
        return "anonymous"
    if path.startswith("[stack"):
        return "stack"
    if name.startswith(("libholonight", "libqholonight")) or name in {
        "holonight_" + app for app in APPS.values()
    }:
        return "provider"
    if (
        name.endswith((":qtqml", ".qmlc", ".jsc"))
        or name.startswith(("libqt6quick", "libqt6qml"))
        or "/qt6/qml/" in path
    ):
        return "quick"
    if name.startswith("libqt6") or "/qt6/plugins/" in path:
        return "qt"
    if (
        path.startswith(("/dev/dri/", "/dev/nvidia", "/dmabuf", "/memfd:wayland"))
        or (
            name.startswith(
                (
                    "libgl",
                    "libegl",
                    "libvulkan",
                    "libdrm",
                    "libgbm",
                    "libnvidia",
                    "libgallium",
                    "libmesa",
                )
            )
            and not name.startswith("libglib")
        )
        or name.endswith("_dri.so")
    ):
        return "graphics"
    if name.endswith(
        (".ttf", ".otf", ".ttc", ".svg", ".png", ".rcc", ".woff", ".woff2")
    ) or any(part in path for part in ("/icons/", "/fonts/", "/fontconfig/")):
        return "assets"
    return "other"


def parse(data):
    records = []
    for line in data.splitlines():
        if HEADER.match(line):
            parts = line.split(maxsplit=5)
            path = parts[5] if len(parts) == 6 else ""
            row = {
                "header": " ".join(parts[:5]),
                "path": path,
                "category": category(path),
            }
            records.append(row)
        elif (field := line.partition(":")[0]) in FIELDS:
            if not records or field in row or not line.endswith(" kB"):
                raise ValueError("Malformed memory fields")
            row[field] = int(line.split()[1])
    if not records:
        raise ValueError("Missing mappings")
    for row in records:
        if not set(FIELDS[:-2]) <= row.keys():
            raise ValueError("Incomplete memory fields")
        row["Private"] = row["Private_Clean"] + row["Private_Dirty"]
    return records


def account(total, records):
    values = {key: total[key] for key in [*FIELDS, "Private"] if key in total}
    for group in CATEGORIES:
        for key in [*FIELDS, "Private"]:
            if key in total:
                values[group + "." + key] = 0
    for row in records:
        for field in [*FIELDS, "Private"]:
            if field in total:
                values[row["category"] + "." + field] += row[field]
    gaps = {}
    for field in FIELDS:
        if field in total:
            gap = total[field] - sum(values[g + "." + field] for g in CATEGORIES)
            # smaps truncates each mapping's PSS before summation. Allow
            # another 64 KiB for activity between consecutive procfs reads.
            rounding = sum(r["Rss"] > 0 for r in records) if field == "Pss" else 0
            if not -64 <= gap <= rounding + 64:
                gaps[field] = gap
    return values, gaps


def schedule(smoke, matched):
    jobs = []
    for run in range(1, 2 if smoke else 3):
        for scope in ["group", *APPS]:
            rounds = 1 if smoke else 8 if matched else 3
            for index in range(-int(matched and not smoke), rounds):
                order = BUILDS if matched else list(CASES)
                offset = index % len(order)
                order = order[offset:] + order[:offset]
                for label in order[::-1] if run == 2 else order:
                    jobs.append(
                        {
                            "run": run,
                            "scope": scope,
                            "round": index,
                            "build": label if matched else "reference",
                            "case": "C" if matched else label,
                        }
                    )
    return jobs


def validate_inventory(inventory, allowed):
    if set(inventory) == {"reference"}:
        return
    if set(inventory) != set(BUILDS):
        raise ValueError("Expected two installations")
    a, b = (inventory[k] for k in BUILDS)
    if a.keys() != b.keys():
        raise ValueError("Different installation layouts")
    changes = {k for k in a if a[k] != b[k]}
    if changes != set(allowed) or any(not k.startswith("lib/") for k in changes):
        raise ValueError(
            f"Review staged differences and specify --changed for each: {sorted(changes)}"
        )


def origins(paths, prefix, app, case, inventory, *, split=False):
    validate_plugins(paths, prefix, app, case, split=split)
    for path in paths:
        if path == "/usr/lib/libholonight_config.so":
            continue
        relative = Path(path).relative_to(Path(prefix).parent)
        if str(relative) not in inventory or not (
            (split and str(relative) == "lib/qt6/split/platformthemes/libqholonight.so")
            or relative.parent == Path("lib")
            or str(relative).startswith(("lib/qt6/qml/Holonight/", "lib/qt6/plugins/"))
        ):
            raise ValueError(f"Unexpected library {path}")


def gate(passes, warnings):
    if len(passes) != 2 or warnings:
        return False
    for field in ("Private", "Pss"):
        if any(
            p["group"][field]["median"] < 2048 or p["group"][field]["ci95"][0] <= 0
            for p in passes
        ):
            return False
        for scope in [*APPS, *("group/" + a for a in APPS)]:
            if all(p[scope][field]["median"] < -1024 for p in passes):
                return False
    return not all(p["group"]["cpu_pct"]["median"] < -0.1 for p in passes)


def compare(groups, matched):
    report = {}
    pairs = [BUILDS] if matched else ["BA", "CB", "CA"]
    for key, cases in groups.items():
        report[key] = {
            label: {k: distribution(v) for k, v in fields.items()}
            for label, fields in cases.items()
        }
        for left, right in pairs:
            a, b = cases[left], cases[right]
            delta = {}
            for k in sorted(a.keys() & b.keys()):
                if k not in ("cpu_pct", "Pss", "Private") and not any(a[k] + b[k]):
                    continue
                stats = difference(a[k], b[k])
                if matched and all(a[k]):
                    stats["paired_pct"] = -difference(b[k], a[k])["paired_pct"]
                delta[k] = stats
            report[key][left + "-" + right] = delta
    return report


def analyze(meta, inventory, jobs, samples, mappings):
    matched = meta["matched"]
    mappings = iter(mappings)
    validate_inventory(inventory, meta["changed"])
    if matched != (set(inventory) == set(BUILDS)) or jobs != schedule(
        meta["smoke"], matched
    ):
        raise ValueError("Invalid schedule")
    if set(meta["prefixes"]) != set(inventory) or len(
        set(meta["prefixes"].values())
    ) != len(inventory):
        raise ValueError("Incompatible prefixes")
    displays = {}
    groups = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    warnings = []
    for i, (job, row) in enumerate(zip(jobs, samples, strict=True)):
        if (
            row["job"] != job
            or row["id"] != i
            or row["environment"] != meta["environment"]
        ):
            raise ValueError("Mismatched observation or environment")
        apps = list(APPS) if job["scope"] == "group" else [job["scope"]]
        for phase in ("settled", "idle"):
            members = row[phase]
            if list(members) != apps or len(
                {m["pid"] for m in members.values()}
            ) != len(apps):
                raise ValueError("Incomplete idle group")
            values = {}
            for app, member in members.items():
                item = next(mappings, None)
                if not item or item["key"] != [i, phase, app] or not item["records"]:
                    raise ValueError("Missing or duplicate mapping")
                build = job["build"]
                origins(
                    member["plugins"],
                    meta["prefixes"][build],
                    app,
                    job["case"],
                    inventory[build],
                )
                display = member["window"]
                if meta["platform"] == "wayland":
                    calibrated = meta["displays"][app]
                    if (
                        display["output"] != calibrated["screen"]
                        or display["scale"] != calibrated["dpr"]
                    ):
                        raise ValueError("Window differs from calibrated output")
                if member["pid"] != row["settled"][app]["pid"]:
                    raise ValueError("Process changed during observation")
                key = (job["scope"], app)
                if display != displays.setdefault(key, display):
                    raise ValueError(
                        f"Incompatible display {key}: {display} vs {displays[key]}"
                    )
                v, gaps = account(member["total"], item["records"])
                if gaps and job["round"] >= 0:
                    warnings.append([i, phase, app, gaps])
                if phase == "idle":
                    if member["seconds"] < (1 if meta["smoke"] else 60):
                        raise ValueError("Short idle sample")
                    for k in ("cpu_pct", "timeslices_s", "wakeups_s"):
                        if member[k] is not None:
                            v[k] = member[k]
                values[app] = v
            if job["round"] < 0:
                continue
            if len(apps) > 1:
                values = {"group/" + app: v for app, v in values.items()} | {
                    "group": aggregate(list(values.values()))
                }
            for scope, v in values.items():
                group = groups[f"{job['run']} {phase} {scope}"][
                    build if matched else job["case"]
                ]
                for k, n in v.items():
                    if n is not None:
                        group[k].append(n)
    if next(mappings, None) is not None:
        raise ValueError("Extra mapping")
    for cases in groups.values():
        for fields in cases.values():
            if len(fields.get("wakeups_s", [])) != len(fields["Pss"]):
                fields.pop("wakeups_s", None)
    result = compare(groups, matched)
    report = {"groups": result, "discrepancies": warnings}
    if matched and not meta["smoke"]:
        passes = [
            {
                scope: result[f"{run} idle {scope}"]["baseline-candidate"]
                for scope in ["group", *APPS, *("group/" + a for a in APPS)]
            }
            for run in (1, 2)
        ]
        report["memory_idle_gate"] = gate(passes, warnings)
    return report


def regenerate(directory):
    def read(name):
        return json.loads((directory / (name + ".json")).read_text())

    meta = read("metadata")
    with (
        (directory / "samples.jsonl").open() as samples,
        (directory / "mappings.jsonl").open() as mappings,
    ):
        report = analyze(
            meta,
            read("inventory"),
            read("schedule"),
            map(json.loads, samples),
            map(json.loads, mappings),
        )
    if meta["matched"] and not meta["smoke"]:
        with (directory / "interactions.jsonl").open() as rows:
            report["interactions"] = interactions(
                meta, read("inventory"), map(json.loads, rows)
            )
    lines = [
        "# Desktop footprint (KiB)",
        "",
        "Smoke only" if meta["smoke"] else "Paired medians",
        "",
        "| Pass, checkpoint, scope | Difference | Private | Clean | Dirty | PSS | Anonymous |",
        "|---|---|---:|---:|---:|---:|---:|",
    ]
    for key, group in report["groups"].items():
        for label, values in group.items():
            if "-" in label:
                lines.append(
                    f"| {key} | {label} | "
                    + " | ".join(
                        str(values.get(k, {}).get("median", 0))
                        for k in (
                            "Private",
                            "Private_Clean",
                            "Private_Dirty",
                            "Pss",
                            "Anonymous",
                        )
                    )
                    + " |"
                )
    lines.extend(
        [
            "",
            f"Reconciliation flags: {len(report['discrepancies'])}. See report.json for category statistics and flags.",
        ]
    )
    if "memory_idle_gate" in report:
        lines.append(
            f"Memory and idle gate passed: {report['memory_idle_gate']}. Interaction flags for review: {report['interactions']['review']}. Check retention trajectories and compatibility separately."
        )
    (directory / "report.json").write_text(
        json.dumps(report, sort_keys=True, indent=2) + "\n"
    )
    (directory / "report.md").write_text("\n".join(lines) + "\n")


def interaction_jobs():
    """Matched production-style P0 probes, excluding idle and unrelated resizing."""
    from desktop_report import PLAN

    for run in (1, 2):
        for scenario in ("W1", "W4", "W2", "W3", "W5", "W8"):
            rounds, count = PLAN[scenario]
            for app in APPS:
                for index in range(-int(scenario == "W1"), rounds):
                    for build in BUILDS if (run + index) % 2 else reversed(BUILDS):
                        yield {
                            "run": run,
                            "scenario": scenario,
                            "app": app,
                            "round": index,
                            "case": "C",
                            "count": count,
                            "build": build,
                        }


def interactions(meta, inventory, rows):
    from desktop_report import metrics

    groups = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    displays = {}
    for job, row in zip(interaction_jobs(), rows, strict=True):
        if any(row[k] != v for k, v in job.items()):
            raise ValueError("Mismatched interaction")
        label = job["build"]
        prefix = meta["prefixes"][label]
        app = job["app"]
        for item in (row, row["plain"]) if "plain" in row else (row,):
            origins(item["plugins"], prefix, app, "C", inventory[label])
        values = metrics(row, dict(meta, prefix=prefix))
        display = tuple(
            row[k] for k in ("screen", "dpr", "hz", "renderer", "width", "height")
        )
        key = (app, job["scenario"])
        if displays.setdefault(key, display) != display:
            raise ValueError(f"Incompatible interaction geometry at {job}")
        if job["round"] < 0:
            continue
        group = groups[f"{job['run']} {job['scenario']} {app}"][label]
        for k, v in values.items():
            group[k].append(v)
    result = compare(groups, True)
    flags = []
    for key, first in result.items():
        if not key.startswith("1 "):
            continue
        second = result["2 " + key[2:]]
        for k in first["baseline"]:
            if regression(first, k) and regression(second, k):
                flags.append([key[2:], k])
    return {"measurements": result, "review": flags}


def regression(group, k):
    a, b = (group[label][k]["median"] for label in BUILDS)
    if k.startswith("over_"):
        return b - a > 2
    if k.startswith("growth_") and k.endswith(("objects", "windows", "threads", "fds")):
        return b > max(0, a)
    return (
        k
        in (
            "first_ms",
            "usable_ms",
            "action_ms",
            "cpu_ms_sequence",
            "launch_cpu_ms",
        )
        and b > 1.1 * a
    )
