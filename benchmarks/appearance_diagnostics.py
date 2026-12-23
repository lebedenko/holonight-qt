# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Untimed checks and traces for live appearance propagation."""

import json
import subprocess
from pathlib import Path

from appearance import CASES, CHANGES, command_for, configuration, measure


def compare(directory, name, change, scale):
    prefix = directory / f"{name}-{change}-{scale}"
    live = Path(f"{prefix}-live.png")
    fresh = Path(f"{prefix}-fresh.png")
    updated = measure(directory, name, change, "offscreen", scale=scale, capture=live)
    target = measure(
        directory, name, change, "offscreen", scale=scale, capture=fresh, reference=True
    )
    if (
        updated["scale"] != scale
        or target["scale"] != scale
        or target["initialScale"] != updated["shapeScale"]
        or target["appearanceChanged"]
        or target["before"] != target["after"]
        or target["state"] != updated["state"]
        or live.read_bytes() != fresh.read_bytes()
    ):
        raise ValueError(f"Reference mismatch at {prefix}")


def diagnostics(directory):
    with (directory / "diagnostics.jsonl").open("w") as output:
        for name, change in CASES:
            row = measure(directory, name, change, "offscreen", counters=True)
            palette, shape = CHANGES[change]
            counts = row["counts"]
            if (
                counts.get("sample", 0) != row.get("sample", 0) * palette
                or counts.get("resolvedShape", 0)
                != row.get("pathData", 0) * (palette or shape)
                or counts.get("pathData", 0) != row.get("pathData", 0) * shape
                or (row.get("_request") and palette and not counts["_request"])
            ):
                raise ValueError((name, change, counts))
            for scale in (1, 1.25):
                compare(directory, name, change, scale)
            print(
                json.dumps(
                    {
                        "fixture": name,
                        "change": change,
                        "counts": counts,
                        "matched": [1, 1.25],
                    }
                ),
                file=output,
                flush=True,
            )


def profiles(directory):
    summary = {}
    for name in ("populated", "surfaces", "icons"):
        command, env, config = command_for(directory, name, "combined", "offscreen")
        env["PERF_DIAGNOSTIC"] = "1"
        trace = directory / f"{name}.qtd"
        native = directory / f"{name}.callgrind"
        debug = Path("build/profile-qml/benchmarks/profile_quick")
        for tool, args in {
            "qml": ["qmlprofiler", "-o", trace, debug, *command[1:]],
            "native": [
                "valgrind",
                "--tool=callgrind",
                "--toggle-collect=Holonight::AppearanceReader::reload()",
                f"--callgrind-out-file={native}",
                *command,
            ],
        }.items():
            config.write_text(configuration("unchanged"))
            path = directory / f"{name}-{tool}.log"
            with path.open("w") as log:
                subprocess.run(
                    args,
                    env=env,
                    stdout=log,
                    stderr=log,
                    stdin=subprocess.DEVNULL,
                    timeout=300,
                    check=True,
                )
            rows = [
                json.loads(line)
                for line in path.read_text().splitlines()
                if line.startswith("{")
            ]
            if (
                len(rows) != 1
                or rows[0]["initialScale"] != 1
                or any(
                    rows[0][key] != 1
                    for key in (
                        "paletteChanged",
                        "shapeChanged",
                        "appearanceChanged",
                        "themeChanged",
                    )
                )
            ):
                raise ValueError(f"Missing combined transition in {path}")
        if not trace.stat().st_size or not any(
            line.startswith("summary: ") and int(line.split()[1]) > 0
            for line in native.read_text(errors="replace").splitlines()
        ):
            raise ValueError(f"Empty profile for {name}")
        with (directory / f"{name}-inclusive.txt").open("w") as log:
            subprocess.run(
                ["callgrind_annotate", "--inclusive=yes", "--auto=no", native],
                stdout=log,
                check=True,
            )
        summary[name] = summarize_qml(trace)
    (directory / "qml-counts.json").write_text(json.dumps(summary, indent=2) + "\n")


def summarize_qml(path):
    """Count binding starts only. Qt can export negative binding durations."""
    from xml.etree import ElementTree

    trace = ElementTree.parse(path)
    events = {
        event.get("index"): event.findtext("details")
        for event in trace.findall("eventData/event")
    }
    spans = list(trace.iter("range"))
    [reload_span] = [
        span for span in spans if events[span.get("eventIndex")] == "reload"
    ]
    start = int(reload_span.get("startTime"))
    end = start + int(reload_span.get("duration"))
    if end <= start:
        raise ValueError(f"Invalid reload span in {path}")
    requests = [
        span
        for span in spans
        if events[span.get("eventIndex")] == "expression for _request"
        and start <= int(span.get("startTime")) < end
    ]
    return {
        "request_starts": len(requests),
        "invalid_durations": sum(int(span.get("duration")) < 0 for span in requests),
    }
