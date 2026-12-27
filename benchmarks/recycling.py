# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Matched Quick ListView traversals in fresh processes."""

import argparse
import json
import os
from collections import defaultdict
from datetime import datetime
from pathlib import Path
from statistics import median

from probe import BASE, probe


def schedule(smoke):
    cases = [
        (name, style, reuse)
        for name in ("standard", "shared", "rich")
        for style in (("Fusion", "explicit") if name == "standard" else ("explicit",))
        for reuse in (False, True)
    ]
    for run in range(1 if smoke else 2):
        for rotation in range(1 if smoke else 6):
            order = cases[rotation:] + cases[:rotation]
            for case in reversed(order) if run else order:
                yield run + 1, rotation + 1, *case


def fixture(directory, name, reuse):
    scene = name + ("Reuse" if reuse else "Fresh")
    source = Path(__file__).with_name("Recycling.qml").read_text()
    (directory / (scene + ".qml")).write_text(
        source.replace('workload: "standard"', f'workload: "{name}"').replace(
            "recycling: false", f"recycling: {str(reuse).lower()}"
        )
    )
    return scene


def validate(data, reuse):
    if any(len(data[k]) != 120 or min(data[k]) < 0 for k in ("step_us", "frame_us")):
        raise ValueError("Incomplete traversal")
    if (
        min(data[k] for k in ("cpu_us", "elapsed_us", "initial", "live", "warm_live"))
        <= 0
    ):
        raise ValueError("Missing measurements")
    if not (
        0 < data["initial"] <= 32
        and 0 < data["warm_live"] <= data["peak"] <= 32
        and data["warm_live"] + data["created"] - data["destroyed"]
        == data["live"]
        <= data["peak"]
        and min(data["created"], data["destroyed"]) >= 0
    ):
        raise ValueError("Invalid delegate retention")
    if reuse:
        if (
            not 0 < data["reassigned"] <= data["reused"]
            or data["pooled"] <= 0
            or abs(data["pooled"] - data["reused"]) > data["peak"]
        ):
            raise ValueError("No recycling")
    elif (
        any(data[k] for k in ("reused", "pooled", "reassigned"))
        or min(data["created"], data["destroyed"]) <= 0
    ):
        raise ValueError("Invalid fresh lifecycle")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--desktop", action="store_true")
    parser.add_argument("--smoke", action="store_true")
    args = parser.parse_args()
    directory = BASE / datetime.now().strftime("recycling-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    groups = defaultdict(list)
    settings = set()
    with (directory / "samples.jsonl").open("w") as output:
        for run, rotation, name, style, reuse in schedule(args.smoke):
            scene = fixture(directory, name, reuse)
            data = probe(
                directory,
                "recycling",
                scene,
                style,
                "quick",
                args.smoke,
                args.desktop,
                scale=1,
            )
            if data["workload"] != name or data["reuse"] != reuse:
                raise ValueError("Unexpected delegate configuration")
            validate(data, reuse)
            settings.add((data["scale"], data["backend"]))
            if len(settings) != 1:
                raise RuntimeError("Renderer or scale changed")
            data.update(
                run=run,
                rotation=rotation,
                scene=scene,
                affinity=sorted(os.sched_getaffinity(0)),
                step_median=median(data["step_us"]),
                frame_median=median(data["frame_us"]),
                frame_p95=sorted(data["frame_us"])[113],
            )
            print(json.dumps(data), file=output, flush=True)
            groups[run, data["style"], scene].append(data)
    keys = "create_us initial cpu_us elapsed_us step_median frame_median frame_p95 created destroyed pooled reused peak live".split()
    print("pass style scene", *keys)
    for case, samples in groups.items():
        print(*case, *(median(s[k] for s in samples) for k in keys))


if __name__ == "__main__":
    main()
