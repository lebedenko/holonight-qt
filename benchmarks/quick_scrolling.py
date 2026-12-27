# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P4.10 Navigation list experiments. Run from the component root."""

import argparse
import json
import math
import os
from datetime import datetime
from pathlib import Path

from desktop import application, plugins, receive
from presentation import collect, counters, hardware, idle
from presentation_report import require
from probe import BASE, BUILD, PREFIX, memory
from quick_scrolling_report import report, schedule, validate
from run import metadata


def settings(job, native):
    case = native[job["case"]]
    variant = job["variant"]
    default = case["list_cacheBuffer"]
    buffer = {
        "V2": 0,
        "V3": default * 2,
        "V4": math.ceil(case["range"]),
        "V5": default * 2,
    }.get(variant, default)
    props = {}
    if variant in ("V2", "V3", "V4", "V5"):
        props["cacheBuffer"] = buffer
    if variant in ("V1", "V5"):
        props["reuseItems"] = True
    delegate = {}
    if job["geometry"] in ("G2", "G3"):
        delegate["height"] = max(r["delegate"] for r in native.values())
    if job["geometry"] == "G3":
        delegate.update(
            {
                "font.family": native["C"]["family"],
                "font.pointSize": native["C"]["points"],
            }
        )
    return props, delegate


# Capture destruction even after ListView.view has been detached.
LIST = """
    id: observedList
    property var events: []
    property int serialCounter: 0
    onContentHeightChanged: events.push(["contentHeight", 0, contentHeight])
"""
ROW = """
    property int serial: 0
    property bool inPool: false
    function record(kind) {
        if (serial) observedList.events.push([kind, serial, index])
    }
    Component.onCompleted: {
        serial = ++observedList.serialCounter
        record("created")
    }
    Component.onDestruction: record("destroyed")
    ListView.onPooled: { inPool = true; record("pooled") }
    ListView.onReused: { inPool = false; record("reused") }
    onIndexChanged: record("reassigned")
    onYChanged: record("y")
    onHeightChanged: record("height")
"""


def fixture(path, job, native):
    source = Path("demo/Main.qml").read_text()
    # Retain a measured Qt-default reference after the demo adopts V3.
    if job["variant"] == "calibration" or job["variant"].startswith("V"):
        source = source.replace("                            cacheBuffer: 640\n", "", 1)
    props, delegate = (
        ({}, {}) if job["variant"] == "calibration" else settings(job, native)
    )
    if job["geometry"] in ("G2", "G3"):
        width = native["C"]["list_width"] + 8
        source = source.replace(
            "implicitHeight: 180",
            f"""implicitHeight: 180
                        Layout.minimumWidth: {width}
                        Layout.maximumWidth: {width}""",
            1,
        )
    if job.get("capture"):
        source = source.replace(
            "Controls.ScrollBar { policy:",
            'Controls.ScrollBar { objectName: "observedBar"; policy:',
            1,
        )
        if job.get("large"):
            delegate["font.pointSize"] = 18
    marker = source.index("id: navItemDelegate")
    start = source.rindex("ListView {", 0, marker) + len("ListView {")
    end = source.index("Controls.ItemDelegate {", marker) + len(
        "Controls.ItemDelegate {"
    )

    def bindings(values):
        return "".join(f"\n    {k}: {json.dumps(v)}\n" for k, v in values.items())

    detail = job["detail"]
    path.write_text(
        source[:start]
        + bindings(props)
        + (LIST if detail else "")
        + source[start:end]
        + bindings(delegate)
        + (ROW if detail else "")
        + source[end:]
    )


def runner(native, original, *, measure_memory=False):
    def launch(job, env, log):
        binary = None
        if job["fixture"]:
            path = log.with_suffix(".qml")
            fixture(path, job, native)
            env["SCROLL_FIXTURE"] = str(path)
            binary = BUILD / "benchmarks/scrolling_fixture"
        for key in ("SCROLL_DETAIL", "SCROLL_SHORT", "SCROLL_CAPTURE", "SCROLL_STRESS"):
            env.pop(key, None)
        if job.get("capture"):
            env["SCROLL_CAPTURE"] = job["capture"]
            if job.get("stress"):
                env["SCROLL_STRESS"] = "1"
        if job["detail"]:
            env["SCROLL_DETAIL"] = "1"
        if job["geometry"] == "G1":
            env["SCROLL_SHORT"] = "1"
        prefix = original if job["variant"] == "original" else PREFIX
        if prefix != PREFIX:
            for key in ("QT_PLUGIN_PATH", "LD_LIBRARY_PATH", "QML_IMPORT_PATH"):
                env[key] = env[key].replace(str(PREFIX), str(prefix))
        before = counters()
        with log.open("w") as stream, application(
            "quick", env, job, prefix, stderr=stream, executable=binary
        ) as (proc, root, start):
            row = (
                job
                | receive(proc, 180 if job.get("stress") else 25)
                | dict(idle=idle(before), plugins=plugins(root), prefix=str(prefix))
            )
            row["startup_ms"] = row["first"] - start
            if job["detail"] or measure_memory:
                row.update(memory(root))
            proc.communicate(b"+", timeout=5)
            require(proc.returncode == 0, "teardown failed")
        if job["variant"] == "calibration":
            native[job["case"]] = row
        return row

    return launch


def main():
    parser = argparse.ArgumentParser()
    action = parser.add_mutually_exclusive_group(required=True)
    for name in ("smoke", "preflight", "diagnostics", "desktop"):
        action.add_argument("--" + name, dest="mode", action="store_const", const=name)
    action.add_argument("--report", type=Path)
    parser.add_argument("--confirm", nargs="+", choices=("V1", "V3", "V4", "V5"))
    parser.add_argument(
        "--original", type=Path, help="saved baseline installation root"
    )
    args = parser.parse_args()
    if args.report:
        report(args.report)
        return
    mode = args.mode
    require(not args.confirm or mode == "desktop", "confirmation requires desktop mode")
    require(
        not args.original or mode in ("desktop", "diagnostics"),
        "hardware comparison only",
    )
    require(not (args.original and args.confirm), "choose one comparison")
    variants = args.confirm or []
    if args.original:
        variants = ["optimized"]
    groups = schedule(mode, variants, default_fixture=True)
    directory = BASE / datetime.now().strftime("quick-scrolling-%Y%m%d-%H%M%S-%f")
    directory.mkdir(parents=True)
    print(directory, flush=True)
    metadata(directory, BUILD, mode == "smoke", mode != "smoke", False)
    original = args.original.resolve() / "lib" if args.original else PREFIX
    session = dict(
        mode=mode,
        default_fixture=True,
        variants=variants,
        prefix=str(PREFIX),
        original=str(original),
        affinity=sorted(os.sched_getaffinity(0)),
    )
    if mode != "smoke":
        session.update(hardware())
    (directory / "session.json").write_text(json.dumps(session, indent=2))
    (directory / "schedule.json").write_text(json.dumps(groups, indent=2))
    native = {}
    collect(
        directory,
        mode,
        groups,
        runner=runner(native, original, measure_memory=mode == "diagnostics"),
        validator=lambda row, _: validate(row, session, native),
    )
    if mode != "smoke":
        require(hardware()["output"] == session["output"], "output changed")
    report(directory)


if __name__ == "__main__":
    main()
