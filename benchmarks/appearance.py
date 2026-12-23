# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""Fresh-process live appearance matrix. Run from the component root."""

import argparse
import datetime
import itertools
import json
import os
import subprocess
from pathlib import Path

from probe import BASE, BUILD, line, memory, prepare, process_stats, validate_plugins
from run import metadata

CHANGES = {
    "unchanged": (False, False),
    "palette": (True, False),
    "shape": (False, True),
    "combined": (True, True),
}
FIXTURES = ("reader", "bindings", "surfaces", "icons", "populated")
CASES = list(itertools.product(FIXTURES, CHANGES))
PLATFORMS = ("offscreen", "wayland")


def configuration(change):
    palette, shape = CHANGES[change]
    scheme = "light" if palette else "dark"
    scale = 1.5 if shape else 1.0
    return (
        f"version = 2\n[theme]\nscheme='holonight-{scheme}'\n[shape]\nscale={scale}\n"
    )


def order(run, index):
    cases = CASES if run == 1 else CASES[::-1]
    start = index % len(cases)
    return cases[start:] + cases[:start]


def fixture(name):
    if name not in FIXTURES:
        raise ValueError(name)
    cell = "HnSurfaceFrame" if name in ("surfaces", "populated") else "Item"
    content = ""
    if name in ("bindings", "populated"):
        content = "readonly property color sample: HoloniightPalette.primary"
    if name in ("icons", "populated"):
        content = f"""HnIconButton {{
                    anchors.centerIn: parent
                    icon.source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg"
                    {content}
                }}"""
    grid = ""
    if name != "reader":
        grid = f"""Grid {{
        columns: 10
        Repeater {{
            model: 100
            {cell} {{
                width: 80
                height: 60
                {content}
            }}
        }}
    }}"""
    return f"""pragma ComponentBehavior: Bound
import QtQuick
import Holonight.Core
import Holonight.Controls

Window {{
    width: 800
    height: 600
    readonly property int revision: HnAppearance.revision
    readonly property real shapeScale: HnAppearance.shapeScale
    function reload(): void {{ HnAppearance.reload() }}
    {grid}
}}
"""


def validate(row, name, change, platform):
    palette, shape = CHANGES[change]
    icons = 100 if name in ("icons", "populated") else 0
    expected = {
        "platform": platform,
        "readers": 1,
        "watches": 1,
        "style": "Holonight",
        "initialScale": 1.0,
        "shapeScale": 1.5 if shape else 1.0,
        "appearanceChanged": int(palette or shape),
        "paletteChanged": int(palette),
        "themeChanged": int(palette),
        "shapeChanged": int(shape),
        "after": row["before"] + int(palette or shape),
    }
    if platform == "offscreen":
        expected["backend"] = 1  # QSGRendererInterface::Software
    for key, value in expected.items():
        if row[key] != value:
            raise ValueError((key, value, row))
    for key, count in {
        "sample": 100 if name in ("bindings", "populated") else 0,
        "pathData": 100 if name in ("surfaces", "populated") else 0,
        "_request": icons,
        "semanticRadius": icons,
    }.items():
        if row.get(key, 0) != count:
            raise ValueError((key, count, row))


def command_for(directory, name, change, platform):
    command, env, config = prepare(
        directory,
        "appearanceProfile",
        name,
        "explicit",
        "quick",
        False,
        platform == "wayland",
    )
    for key in ("PERF_COUNTERS", "PERF_CAPTURE"):
        env.pop(key, None)
    env.update(QT_QPA_PLATFORM=platform, PERF_TARGET=configuration(change))
    if platform == "wayland":
        env.pop("QT_QUICK_BACKEND", None)
    return command, env, config


def measure(
    directory,
    name,
    change,
    platform,
    *,
    counters=False,
    capture=None,
    scale=1,
    reference=False,
):
    command, env, config = command_for(directory, name, change, platform)
    if counters:
        env["PERF_COUNTERS"] = "1"
    if capture:
        env.update(PERF_CAPTURE=str(capture), QT_SCALE_FACTOR=str(scale))
    if reference:
        config.write_text(configuration(change))
    with subprocess.Popen(
        command, env=env, text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE
    ) as proc:
        try:
            row = json.loads(line(proc))
            root = Path(f"/proc/{proc.pid}")
            row.update(process_stats(root, config))
            row.update(memory(root))
            validate_plugins(
                root,
                row,
                "explicit",
                "quick",
                "shared" if name in ("icons", "populated") else "empty",
            )
            proc.communicate("x", timeout=10)
            if proc.returncode:
                raise RuntimeError(command)
        finally:
            if proc.poll() is None:
                proc.kill()
    if reference:
        if row["readers"] != 1 or row["watches"] != 1 or row["backend"] != 1:
            raise ValueError("Unexpected reference runtime")
    else:
        validate(row, name, change, platform)
    return row


def collect(directory, smoke):
    with (directory / "appearance.jsonl").open("x") as output:
        for run in (1, 2):
            for platform in PLATFORMS:
                for index in range(-1, 1 if smoke else len(CASES)):
                    print(run, platform, index, flush=True)
                    for position, (name, change) in enumerate(order(run, index)):
                        row = measure(directory, name, change, platform)
                        row.update(
                            run=run,
                            fixture=name,
                            change=change,
                            round=index,
                            position=position,
                        )
                        print(json.dumps(row), file=output, flush=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--report", type=Path, help="Reanalyze a saved directory")
    parser.add_argument(
        "--profiles", action="store_true", help="Also capture QML and Callgrind traces"
    )
    args = parser.parse_args()
    from appearance_diagnostics import diagnostics, profiles
    from appearance_report import report

    if args.report:
        report(args.report)
        return
    if not os.environ.get("WAYLAND_DISPLAY"):
        parser.error("This matrix requires a Wayland desktop")
    directory = BASE / datetime.datetime.now().strftime("appearance-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    metadata(directory, BUILD, args.smoke, True, False)
    (directory / "affinity.json").write_text(
        json.dumps(sorted(os.sched_getaffinity(0)))
    )
    for name in FIXTURES:
        (directory / f"{name}.qml").write_text(fixture(name))
    collect(directory, args.smoke)
    report(directory)
    diagnostics(directory)
    if args.profiles:
        profiles(directory)


if __name__ == "__main__":
    main()
