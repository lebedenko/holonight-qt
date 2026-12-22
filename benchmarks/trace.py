# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Collect targeted diagnostics separately from timing samples."""

import argparse
import datetime
import subprocess
from pathlib import Path

import surfaces
from fixtures import fixtures
from probe import BASE, BUILD, PLATFORM_CASES, prepare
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
    choices=["explicit", "auto", "Fusion", *PLATFORM_CASES],
    default="explicit",
)
parser.add_argument(
    "--kind", choices=["gui", "widgets", "quick", "hybrid"], default="quick"
)
args = parser.parse_args()
directory = BASE / datetime.datetime.now().strftime("%Y%m%d-%H%M%S-%f")
directory.mkdir(parents=True)
print(directory, flush=True)
fixtures(directory)
if args.scene in surfaces.SCENES:
    surfaces.generate(directory)
mode = (
    "platform"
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
