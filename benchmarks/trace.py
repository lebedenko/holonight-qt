# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Collect targeted diagnostics separately from timing samples."""

import argparse
import datetime
import subprocess
from pathlib import Path

import surfaces
from fixtures import fixtures
from probe import BASE, BUILD, DISCOVERY_CASES, PLATFORM_CASES, SPLIT_CASES, prepare
from run import metadata

parser = argparse.ArgumentParser()
parser.add_argument(
    "tool",
    choices=["loader", "perf", "qml", "callgrind", "massif", "timing", "overdraw"],
)
parser.add_argument("scene")
parser.add_argument("--desktop", action="store_true")
parser.add_argument(
    "--style",
    choices=[
        "explicit",
        "auto",
        "Fusion",
        *dict.fromkeys([*PLATFORM_CASES, *SPLIT_CASES, *DISCOVERY_CASES]),
    ],
    default="explicit",
)
parser.add_argument(
    "--kind", choices=["gui", "widgets", "quick", "hybrid", "late"], default="quick"
)
args = parser.parse_args()
discovery = args.scene in ("environment", "default")
if discovery and args.style not in DISCOVERY_CASES:
    parser.error("Select a production or enginefree variant for discovery")
if args.style.startswith("enginefree") and not discovery:
    parser.error("Select environment or default for discovery")
if (
    args.kind == "late" and not discovery or args.style.startswith("split")
) and args.scene != "controls":
    parser.error("Use the controls scene for split probes")
if args.scene == "controls" and args.style not in SPLIT_CASES:
    parser.error("Select a production or split variant for the controls scene")
directory = BASE / datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
directory.mkdir(parents=True)
print(directory, flush=True)
fixtures(directory)
if args.scene in surfaces.SCENES:
    surfaces.generate(directory)
mode = (
    "platform-discovery"
    if discovery
    else "platform-split"
    if args.style in SPLIT_CASES and args.scene == "controls"
    else "platform"
    if args.style in PLATFORM_CASES and args.scene == "button"
    else "rendering"
    if args.scene in surfaces.SCENES
    or args.scene in ("buttonsFocus", "surface", "list", "resize", "delegate")
    else "memory"
    if args.tool == "massif"
    else "controls"
)
command, env, _ = prepare(
    directory, mode, args.scene, args.style, args.kind, False, args.desktop
)
tool = args.tool
metadata(
    directory,
    Path("build/profile-qml") if tool == "qml" else BUILD,
    False,
    args.desktop,
    False,
)
env["PERF_DIAGNOSTIC"] = "1"
if tool == "loader":
    env["LD_DEBUG"] = "statistics"
elif tool == "perf":
    command = [
        "perf",
        "record",
        "-e",
        "cycles:u",
        "--user-callchains",
        "-F",
        "997",
        "--call-graph",
        "dwarf",
        "-o",
        directory / "perf.data",
        "--",
        *command,
    ]
elif tool == "qml":
    command[0] = Path("build/profile-qml/benchmarks") / command[0].name
    command = ["qmlprofiler", "-o", directory / "profile.qtd", *command]
elif tool in ("callgrind", "massif"):
    command = [
        "valgrind",
        "--tool=" + tool,
        f"--{tool}-out-file={directory}/{tool}.out",
        *command,
    ]
elif tool == "timing":
    env.update(
        QSG_INFO="1",
        QSG_RENDER_TIMING="1",
        QT_FORCE_STDERR_LOGGING="1",
        QT_LOGGING_RULES="qt.scenegraph.*=true",
    )
else:
    env.update(QSG_VISUALIZE="overdraw")
with (directory / "diagnostic.log").open("w") as log:
    print(f"{args.kind} {args.style} {tool}", file=log)
    print(*command, file=log, flush=True)
    subprocess.run(
        command,
        env=env,
        stdin=subprocess.DEVNULL,
        stdout=log,
        stderr=log,
        timeout=300,
        check=True,
    )
if tool == "perf":
    with (directory / "symbols.txt").open("w") as report:
        subprocess.run(
            [
                "perf",
                "report",
                "--stdio",
                "--no-children",
                "-g",
                "none",
                "-i",
                directory / "perf.data",
            ],
            stdout=report,
            check=True,
            timeout=120,
        )
