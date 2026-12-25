# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>
"""P2 pages and isolated attribution runs."""

import json
import shutil
import subprocess
import xml.etree.ElementTree as ET
from collections import Counter
from pathlib import Path

from fixtures import HEADER, ICON, SHARED
from probe import BUILD

GRID = {
    "buttons100": 'C.Button { text: "Run"',
    "buttons1000": 'C.Button { text: "Run"',
    "tool": "C.ToolButton { " + ICON,
    "shared": "HnIconButton { " + ICON,
    "sync": 'HnIcon { source: "qrc:/qt/qml/Holonight/Controls/assets/edit.svg"',
    "async": 'HnIcon { asynchronous: true; source: "qrc:/qt/qml/Holonight/Controls/assets/edit.svg"',
    "named": 'HnIcon { name: "fixture-" + (index % 10)',
    "namedAsync": 'HnIcon { asynchronous: true; name: "fixture-" + (index % 10)',
    "delegate": 'C.ItemDelegate { text: "Row"',
    "delegateIcon": 'C.ItemDelegate { text: "Row"; ' + ICON,
    "list": 'HnListDelegate { text: "Row"',
    "listIcon": 'HnListDelegate { text: "Row"; leadingContent: HnIcon { source: "qrc:/qt/qml/Holonight/Controls/assets/folder.svg" }',
    "surface": "HnSurfaceFrame {",
    "rectangles": "Rectangle {",
}
POPUPS = {
    "menu": 'C.Menu { C.MenuItem { text: "Open" }',
    "dialog": 'C.Dialog { title: "Confirm"; standardButtons: C.Dialog.Ok | C.Dialog.Cancel',
    "card": 'HnPopupCard { contentItem: HnLabel { rawText: "Card" }',
}
SCENES = ["mixed", *GRID, *POPUPS, "empty"]
PROBE = BUILD / "benchmarks/profile_quick"


def fixtures(root):
    shutil.copyfile("examples/controls-gallery/pages/ButtonsPage.qml", root / "mixed.qml")
    theme = root / "Fixture"
    (theme / "actions").mkdir(parents=True)
    (theme / "index.theme").write_text(
        "[Icon Theme]\nName=Fixture\nDirectories=actions\n[actions]\nSize=24\nType=Scalable\nMinSize=1\nMaxSize=256\n"
    )
    for i, svg in enumerate(sorted(Path("qml/controls/assets").glob("*.svg"))[:10]):
        shutil.copyfile(svg, theme / f"actions/fixture-{i}.svg")
    for name in SCENES[1:]:
        body = ""
        if name in GRID:
            count = 1000 if name == "buttons1000" else 100
            extra = ""
            if name in ("shared", "tool"):
                extra = 'icon.color: index % 3 ? "transparent" : "orange"'
            if name in ("sync", "async", "named", "namedAsync"):
                extra = 'iconState: enabled ? HnIcon.Normal : HnIcon.Disabled; normalColor: index % 3 ? "cyan" : "orange"'
            body = f"""
    Grid {{
        columns: 10
        Repeater {{
            model: {count}
            {GRID[name]}
                required property int index
                objectName: "subject"
                enabled: index % 4 !== 0
                width: 96
                height: 68
                {extra}
            }}
        }}
    }}
"""
        if name in POPUPS:
            body = POPUPS[name] + """
        objectName: "popup"
        enter: Transition {}
        exit: Transition {}
    }
"""
        (root / f"{name}.qml").write_text(HEADER + SHARED + "Item {\n" + body + "}\n")


def diagnose(root, env, scene):
    command = [PROBE, "creation", root / f"{scene}.qml", "1"]
    debug = BUILD.parent / "profile-qml/benchmarks/profile_quick"
    for tool, args in {
        "callgrind": ["valgrind", "--tool=callgrind", f"--callgrind-out-file={root}/calls", *command],
        "files": ["strace", "-f", "-e", "trace=%file", "-o", root / "files", *command],
        "qml": ["qmlprofiler", "-o", root / "profile.qtd", debug, *command[1:]],
    }.items():
        options = dict(env, PERF_DIAGNOSTIC="1")
        options.pop("P2_CAPTURE", None)
        if tool == "files":
            options["HOLONIGHT_ICON_TRACE"] = str(root / "lookups")
        with (root / f"{tool}.log").open("w") as log:
            subprocess.run(args, env=options, stdout=log, stderr=log, timeout=300, check=True)
    with (root / "inclusive.txt").open("w") as report:
        subprocess.run(["callgrind_annotate", "--inclusive=yes", "--auto=no", "--threshold=100",
                        root / "calls"], stdout=report, check=True)
    trace = ET.parse(root / "profile.qtd")
    events = {e.attrib["index"]: e.findtext("type") for e in trace.iter("event")}
    counts = Counter(events[e.attrib["eventIndex"]] for e in trace.iter("range"))
    lookups = Counter()
    if (root / "lookups").exists():
        for line in (root / "lookups").read_text().splitlines():
            row = json.loads(line)
            lookups[row["outcome"] + ("_hit" if row["cached"] else "_miss")] += 1
    with (root / "files").open() as stream:
        fixture_lines = sum("Fixture/actions/" in line for line in stream)
    (root / "attribution.json").write_text(json.dumps(
        dict(qml_ranges=counts, lookups=lookups, fixture_file_lines=fixture_lines), indent=2) + "\n")
